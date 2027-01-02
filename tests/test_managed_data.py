"""Exercise both launch modes with a local ROM and disposable Windows/Linux files."""
import argparse
import configparser
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from test_merge_saves import extended_save, merge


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

    def run(directory, *args, status=0, window=False, paused=False, cwd=install):
        settings = env.copy()
        if directory is not None:
            settings["RECOMPLAUNCHER_DATA"] = str(directory)
        if paused:
            # Exit after drawing the menu without running a game frame.
            settings.update(SNESRECOMP_OPEN_OVERLAY="1", SNESRECOMP_MAX_PRESENTATIONS="2")
        if window:
            for key in ("SDL_VIDEODRIVER", "SNESRECOMP_MAX_FRAMES", "SNESRECOMP_PRESENTATION"):
                del settings[key]
            settings.update(SNESRECOMP_MAX_PRESENTATIONS="30", SNESRECOMP_AUDIO_MUTE="1",
                            LNG_SCRIPT="size:1100x880;wait:15;click:970,819;wait:30;quit")
        result = subprocess.run([exe, *args], cwd=cwd, env=settings,
                                timeout=30, capture_output=True)
        assert result.returncode == status, (result.returncode, result.stderr)
        return result.stderr

    # Quitting before the first game frame must leave the next boot clean.
    local = install / "saves/save.srm"
    run(None, rom, paused=True, cwd=root)
    assert not local.exists()
    run(None, rom, cwd=root)
    merge.parse_save(local.read_bytes())
    assert not list(local.parent.glob("*.recovery-*"))

    # An empty folder, unrelated data and an unverified ROM cache do not
    # claim a standalone installation, even when launched from elsewhere.
    shared = install / "recompdata"
    wrong = root / "wrong.sfc"
    wrong.write_bytes(bytes(524288))
    shared.mkdir()
    run(None, cwd=root)
    assert not list(shared.iterdir())
    (shared / "config.ini").write_bytes(b"[Settings]\nVolume=23\n")
    (shared / "saves").mkdir()
    shared_save = shared / "saves/save.srm"
    shared_save.write_bytes(bytes(2048))
    cache = shared / "rom.cfg"
    for value in ("", "relative.sfc", str(wrong), str(root / "missing.sfc"),
                  str(rom) + "\nextra", str(rom) + "\0junk", "x" * 4096):
        cache.write_text(value, encoding="utf-8")
        run(None, cwd=root)
        assert cache.read_text(encoding="utf-8") == value
        assert shared_save.read_bytes() == bytes(2048)
        assert not (shared / "keybinds.ini").exists()
    shutil.rmtree(shared)

    # Standalone can still import a legacy save when its destination is absent.
    records = merge.empty_records()
    records[3][1] = [[11789, 12001], [2179, 2198]]
    progress = extended_save(records)
    (root / "saves").mkdir()
    legacy = root / "saves/save.srm"
    legacy.write_bytes(progress)
    local.unlink()
    assert b"Copied existing save" in run(None, cwd=root)
    assert legacy.read_bytes() == local.read_bytes() == progress

    # Simulate an existing installation, a legacy save in its parent and a
    # stale custom folder setting. None may seed or receive managed saves.
    external = root / "custom"
    external.mkdir()
    for directory in (root, install):
        (directory / "saves/save.srm").write_bytes(b"old standalone save")
    for directory in (install, data):
        (directory / "config.ini").write_text(
            f"[Settings]\nFullscreen=0\nVolume=38\n[Save]\nFolder={external}\n",
            encoding="utf-8")
    (install / "rom.cfg").write_text(str(rom) + "\n", encoding="utf-8")
    (install / "keybinds.ini").write_bytes(b"# standalone\n")

    def outside(directory=data):
        return {f: f.read_bytes() for f in root.rglob("*")
                if f.is_file() and directory not in f.parents}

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

    # A verified cache alone suffices. Do not use the launch directory's
    # default ROM, standalone custom folder, settings, bindings or legacy save.
    shared.mkdir()
    moved = root / "headered.smc"
    moved.write_bytes(bytes(512) + rom.read_bytes())
    cache.write_text(str(moved) + "\n", encoding="utf-8")
    (root / "fzero_usa_reference.sfc").write_bytes(wrong.read_bytes())
    before = outside(shared)
    log = run(None, cwd=root)
    assert b"headered.smc" in log and b"Copied existing save" not in log
    assert shared_save.stat().st_size == 2048
    assert not list(shared_save.parent.glob("*.recovery-*"))
    bindings = shared / "keybinds.ini"
    assert b"[player1]" in bindings.read_bytes()
    assert outside(shared) == before

    # Explicit directories take priority, even if they fail. Neither path
    # may leak into the other, including when a positional ROM is supplied.
    shared_save.write_bytes(progress)
    bindings.write_bytes(b"[player1]\nstart = Space\n")
    config_path = shared / "config.ini"
    config_path.write_text(f"[Settings]\nFullscreen=0\nVolume=47\nSkipLauncher=0\n"
                           f"[Save]\nFolder={external}\n", encoding="utf-8")
    before = outside()
    run(data, rom, cwd=root)
    run("relative", rom, cwd=root, status=1)
    assert outside() == before and save.read_bytes() == saved
    if os.name == "posix" and os.getuid() != 0:
        shared.chmod(0o555)
        try:
            assert b"Cannot write" in run(None, cwd=root, status=1)
        finally:
            shared.chmod(0o755)
        assert outside() == before
    standalone = outside(shared)
    run(shared, rom, cwd=root)
    assert cache.read_text().strip() == str(rom)
    run("", moved, cwd=root)
    assert cache.read_text().strip() == str(moved)
    assert b"headered.smc" in run(shared, cwd=root)
    if desktop:
        log = run(None, window=True, cwd=root)
        assert b"launcher: action=0" in log and b"headered.smc" in log, log
        config = configparser.ConfigParser()
        config.read(config_path, encoding="utf-8")
        assert config.getint("Settings", "Volume") == 47
        log = run(shared, moved, window=True, cwd=root)
        assert b"launcher: action=" not in log and b"rom loaded:" in log, log
    config_path.write_text("[Settings]\nSkipLauncher=1\nFullscreen=0\n", encoding="utf-8")
    if desktop:
        log = run(None, window=True, cwd=root)
        assert b"launcher: action=" not in log and b"rom loaded:" in log, log

    # Losing the external ROM must keep both sets of records intact.
    moved.unlink()
    previous = outside()
    assert b"ROM verification failed" in run(None, cwd=root, status=1)
    if desktop:
        log = run(None, window=True, cwd=root)
        assert b"launcher: action=1" in log and b"rom loaded:" not in log, log
    assert outside() == previous
    run(None, rom, cwd=root)
    assert cache.read_text().strip() == str(rom)
    assert shared_save.read_bytes() == progress
    assert bindings.read_bytes() == b"[player1]\nstart = Space\n"
    del standalone[moved]
    assert outside(shared) == standalone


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
