"""Exercise both launch modes with a local ROM and disposable Windows/Linux files."""
import argparse
import configparser
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def check(binary: Path, rom: Path, root: Path, desktop: bool) -> None:
    install = root / "game"
    install.mkdir()
    exe = install / binary.name
    shutil.copy2(binary, exe)
    for dll in binary.parent.glob("*.dll"):
        shutil.copy2(dll, install)
    if (binary.parent / "lib").is_dir():
        shutil.copytree(binary.parent / "lib", install / "lib")
    if desktop:
        shutil.copytree(binary.parent / "assets", install / "assets")
    data = install / "managed 日本"
    data.mkdir()
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("SNESRECOMP_", "RECOMPLAUNCHER", "LNG_"))}
    env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
               SNESRECOMP_PRESENTATION="legacy", SNESRECOMP_MAX_FRAMES="3")

    def run(directory, *args, status=0, window=False):
        settings = env.copy()
        if directory is not None:
            settings["RECOMPLAUNCHER_DATA"] = str(directory)
        if window:
            for key in ("SDL_VIDEODRIVER", "SNESRECOMP_MAX_FRAMES", "SNESRECOMP_PRESENTATION"):
                del settings[key]
            settings.update(SNESRECOMP_MAX_PRESENTATIONS="30", SNESRECOMP_AUDIO_MUTE="1",
                            LNG_SCRIPT="size:1100x880;wait:15;click:970,819;wait:30;quit")
        result = subprocess.run([exe, *args], cwd=install, env=settings,
                                timeout=30, capture_output=True)
        assert result.returncode == status, (result.returncode, result.stderr)
        return result.stderr

    # Simulate an existing installation, a legacy save in its parent and a
    # stale custom folder setting. None may seed or receive managed saves.
    external = root / "custom"
    external.mkdir()
    for directory in (root, install):
        (directory / "saves").mkdir()
        (directory / "saves/save.srm").write_bytes(b"old standalone save")
    for directory in (install, data):
        (directory / "config.ini").write_text(
            f"[Settings]\nFullscreen=0\nVolume=38\n[Save]\nFolder={external}\n",
            encoding="utf-8")
    (install / "rom.cfg").write_text(str(rom) + "\n", encoding="utf-8")
    (install / "keybinds.ini").write_bytes(b"# standalone\n")
    wrong = root / "wrong.sfc"
    wrong.write_bytes(bytes(4096))

    def outside():
        return {f: f.read_bytes() for f in root.rglob("*")
                if f.is_file() and data not in f.parents}

    before = outside()
    assert b"No ROM" in run(data, status=1)
    assert b"RECOMPLAUNCHER_DATA" in run("relative", rom, status=1)
    assert b"RECOMPLAUNCHER_DATA" in run(data / "config.ini", rom, status=1)
    assert b"ROM verification failed" in run(data, wrong, status=1)
    assert not (data / "rom.cfg").exists()
    run(data, rom)
    save = data / "saves/save.srm"
    assert save.stat().st_size == 2048
    assert not list(save.parent.glob("*.recovery-*"))
    assert (data / "keybinds.ini").stat().st_size > 0
    assert (data / "rom.cfg").read_text().strip() == str(rom)
    run(data)  # cached ROM, as when skipping setup
    if desktop:
        # No positional argument. Exercise the actual built-in launcher's Play
        # action and its settings write, with the managed ROM cache.
        log = run(data, window=True)
        assert b"launcher: action=0" in log and b"rom loaded:" in log, log
        config = configparser.ConfigParser()
        config.read(data / "config.ini", encoding="utf-8")
        assert config.getint("Settings", "Volume") == 38
        assert config.getint("Settings", "Fullscreen") == 0
    assert outside() == before
    saved = save.read_bytes()
    assert not list(external.iterdir())
    run(None, rom)
    assert (external / "save.srm").stat().st_size == 2048
    assert save.read_bytes() == saved
    assert (install / "saves/save.srm").read_bytes() == b"old standalone save"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("rom", type=Path)
    parser.add_argument("--desktop", action="store_true", help="also test the built-in Play button")
    args = parser.parse_args()
    if sys.platform == "darwin":
        parser.error("Use a disposable Mac user account for standalone app tests.")
    with tempfile.TemporaryDirectory(prefix="fzero-managed-") as directory:
        check(args.binary.resolve(strict=True), args.rom.resolve(strict=True), Path(directory),
              args.desktop)
    print("Managed data and standalone isolation passed")
