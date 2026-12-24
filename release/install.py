#!/usr/bin/env python3
"""Install Ricochet VR on a Steam Frame from the extracted release ZIP. Settings and maps live outside the program."""
import argparse
import hashlib
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile
import time

from steam import add_pictures, app_id, register, set_refresh, stopped

ROOT = Path(__file__).resolve().parent
STEAM = Path.home() / ".local/share/Steam"
TARGET = Path.home() / "Games/RicochetVR"
TITLE = "Ricochet VR"
RICOCHET = 60
RUNTIME = "SteamLinuxRuntime_4-arm64"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def verify():
    found = set()
    for line in (ROOT / "files.sha256").read_text().splitlines():
        sha, name = line.split("  ", 1)
        path = ROOT / name
        require(path.resolve().is_relative_to(ROOT) and path.is_file() and not path.is_symlink()
                and digest(path) == sha, f"Damaged or missing file: {name}")
        found.add(name)
    for path in (ROOT / "package").rglob("*"):
        require(not path.is_symlink() and (path.is_dir() or str(path.relative_to(ROOT)) in found),
                f"Unexpected file in package: {path}")


def ricochet_installed():
    sys.path.insert(0, str(ROOT / "package"))
    import launch
    return any(launch.has_game(root) for root in launch.steam_installs(RICOCHET))


def install(shortcut):
    require(platform.system() == "Linux" and platform.machine() == "aarch64", "Run this in a terminal on the Steam Frame.")
    if shortcut:
        stopped()
    require(subprocess.run(["pgrep", "-x", "ricochetvr"], stdout=subprocess.DEVNULL).returncode == 1,
            "Close Ricochet VR first.")
    require(not TARGET.is_symlink(), f"{TARGET} is a link, so it's left alone.")
    marker = ".frame-install"
    if TARGET.exists():
        require((TARGET / marker).is_file(), f"{TARGET} wasn't made by this installer. Move it away first.")
    TARGET.parent.mkdir(parents=True, exist_ok=True)
    launcher = TARGET / "launch.sh"
    with tempfile.TemporaryDirectory(dir=TARGET.parent) as work:
        stage = Path(work) / "install"
        shutil.copytree(ROOT / "package", stage)
        (stage / marker).write_text(TITLE)
        for name in ("launch.sh", "launch.py", "ricochetvr", "steam-helper/steam-helper"):
            (stage / name).chmod(0o755)
        previous = TARGET.with_name(f"{TARGET.name}.previous-{time.time_ns()}")
        if TARGET.exists():
            TARGET.rename(previous)
        try:
            stage.rename(TARGET)
            if shortcut:
                register([(TITLE, launcher, RUNTIME)], STEAM)
        except BaseException:
            if TARGET.exists():
                TARGET.rename(stage)
            if previous.exists():
                previous.rename(TARGET)
            raise
    print("Installed in", TARGET)
    if previous.exists():
        print("The previous version is in", previous)
    if not shortcut:
        print(f"Add {launcher} to Steam as a non-Steam game, tick Include in VR Library and force {RUNTIME}.")
        return
    app = app_id(TITLE, launcher)
    try:
        add_pictures(app, STEAM, RICOCHET)
        set_refresh(app, 120)
    except (OSError, ValueError) as error:
        print("Installed, but the pictures or the 120 Hz setting didn't take:", error)
    if not ricochet_installed():
        print("Install Ricochet from Steam before you play.")
    print(f"Start Steam and open {TITLE} from your library.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="only check the download")
    parser.add_argument("--no-shortcut", action="store_true", help="leave Steam's files alone")
    options = parser.parse_args()
    try:
        verify()
        if options.check:
            print("The download is complete.")
        else:
            install(not options.no_shortcut)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
