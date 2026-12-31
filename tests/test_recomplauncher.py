"""Check the launch contract in a release archive without extracting it."""
import json
from pathlib import Path, PurePosixPath
import plistlib
import sys
import tarfile
import zipfile


def check_manifest(data: bytes, program: str) -> None:
    manifest = json.loads(data)
    assert manifest["format"] == 1
    assert manifest["repo"] == "craigshaw/FZeroRecomp"
    assert not {"prepare", "game"} & manifest.keys()
    assert manifest["saves"] == ["{data}/saves/save.srm"]
    assert manifest["config"] == [{"format": "ini", "file": [{"path": "{data}/config.ini"}]}]
    # Keep the on-disk integer values and first-run defaults in sync with config.h.
    expected = {
        "Fullscreen": (1, range(2)), "Widescreen": (1, range(3)),
        "WindowScale": (3, range(1, 9)), "IgnoreAspect": (1, range(2)),
        "VisualStyle": (1, range(4)), "LinearFilter": (0, range(2)),
        "ShowFPS": (0, range(2)), "Volume": (100, range(101)),
    }
    assert len({row["id"] for row in manifest["settings"]}) == len(expected)
    for row in manifest["settings"]:
        (key,) = row["defaults"]
        name = key.removeprefix("Settings/")
        default, values = expected.pop(name)
        assert row["defaults"] == {"Settings/" + name: str(default)}
        assert row.get("in", "main") == "main"
        if name == "Volume":
            assert row["slider"] == {"key": key, "min": 0, "max": 100,
                                     "step": 1, "format": "%.0f"}
        else:
            assert [c["set"] for c in row["choices"]] == [{key: str(v)} for v in values]
        if name == "WindowScale":
            assert row["when"] == {"Settings/Fullscreen": "0"}
    assert not expected
    game, = manifest["inputs"]
    assert game["id"] == game["role"] == "game"
    assert game["label"].strip() and not game.get("optional", False)
    file_format, = game["formats"]
    assert file_format["type"] == "file"
    assert sorted(file_format["extensions"]) == ["sfc", "smc"]
    assert "sha256" not in game and "dumps" not in game
    start = manifest["start"]
    assert isinstance(start["program"], list) and program in start["program"]
    assert start["args"] == ["{input:game}"]
    assert start["opens"] == "game"


def check_contents(names: list[str], metadata: bytes, archive: Path) -> str:
    # A bundled cache or save could make a clean install select shared storage.
    for name in names:
        path = PurePosixPath(name.lower())
        assert not path.is_absolute() and ".." not in path.parts, name
        assert not {"recompdata", "saves", "screenshots", "generated", ".git", ".beads"}.intersection(path.parts), name
        assert not {".cfg", ".ini", ".sfc", ".smc", ".srm", ".sav", ".pdb", ".obj"}.intersection(path.suffixes), name
    version = json.loads(metadata)["version"]
    assert archive.name.startswith(f"FZeroRecomp-v{version}-")
    return version


def check_archive(path: Path) -> None:
    # RecompLauncher unwraps a single enclosing directory, except a Mac app.
    wrapper = "F-Zero Recomp/"
    manifest = "recomplauncher.json"
    if path.name.endswith("-Linux-x64.tar.gz"):
        with tarfile.open(path) as archive:
            assert all(name == wrapper.rstrip("/") or name.startswith(wrapper)
                       for name in archive.getnames())
            program = "fzero_recomp"
            assert archive.getmember(wrapper + program).isfile()
            with archive.extractfile(wrapper + "BuildInfo.json") as data:
                check_contents(archive.getnames(), data.read(), path)
            with archive.extractfile(wrapper + manifest) as data:
                check_manifest(data.read(), program)
        return

    with zipfile.ZipFile(path) as archive:
        if path.name.endswith("-macOS-arm64.zip"):
            program = "F-Zero Recomp.app"
            contents = program + "/Contents/"
            info = plistlib.loads(archive.read(contents + "Info.plist"))
            version = check_contents(archive.namelist(), archive.read(contents + "Resources/BuildInfo.json"), path)
            assert info["CFBundleVersion"] == info["CFBundleShortVersionString"] == version
            assert contents + "MacOS/" + info["CFBundleExecutable"] in archive.namelist()
            check_manifest(archive.read(manifest), program)
        else:
            assert path.name.endswith("-Windows-x64.zip")
            assert all(name.startswith(wrapper) for name in archive.namelist())
            program = "fzero_recomp.exe"
            check_contents(archive.namelist(), archive.read(wrapper + "BuildInfo.json"), path)
            assert wrapper + program in archive.namelist()
            check_manifest(archive.read(wrapper + manifest), program)


if __name__ == "__main__":
    check_archive(Path(sys.argv[1]))
    print("RecompLauncher archive layout and launch arguments: passed")
