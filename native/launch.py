#!/usr/bin/env python3
"""Start Ricochet VR on the Steam Frame.

Ricochet (Steam app 60) and the valve folder beside it are read where Steam installed them and are never
written to. The config and everything else the game writes go in $XDG_DATA_HOME/RicochetVR (normally
~/.local/share/RicochetVR). Without Ricochet in Steam, put copies of its ricochet and valve folders there.
Arguments after launch.py go to the engine.
"""
import os
from pathlib import Path
import re
import sys
import time

# Always these libraries, whatever the installed liblist.gam names. Bot packs change that file.
GAMEINFO = """title "Ricochet"
basedir "valve"
fallback_dir "valve"
startmap ""
version "1"
type "multiplayer_only"
gamemode "multiplayer_only"
mp_entity "info_ricochet"
nomodels "1"
gamedll "dlls/ricochet.dll"
gamedll_linux "dlls/ricochet.so"
render_picbutton_text "1"
"""

# What the menu's advanced options for a new match show, and what they start at
SETTINGS = """VERSION 1.0

DESCRIPTION SERVER_OPTIONS
{
	"bot_quota" { "Bots" { NUMBER 0 31 } { "3" } }
	"bot_skill" { "Bot skill" { LIST "Very easy" "1" "Easy" "2" "Normal" "3" "Hard" "4" "Very hard" "5" } { "3" } }
	"rc_arena" { "Arena rounds on arena maps" { BOOL } { "1" } }
	"rc_rounds" { "Rounds to win in an arena" { NUMBER 1 9 } { "3" } }
	"rc_playersperteam" { "Players on a side in an arena" { NUMBER 1 4 } { "1" } }
	"mp_fraglimit" { "Points to win, 0 for no limit" { NUMBER 0 -1 } { "0" } }
	"mp_timelimit" { "Minutes to play, 0 for no limit" { NUMBER 0 -1 } { "0" } }
}
"""


def data_dir(here):
    base = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
    # A test title can keep its own data folder: put its name in data-name beside launch.py
    name = "RicochetVR"
    marker = here / "data-name"
    if marker.is_file():
        wanted = marker.read_text().strip()
        if re.fullmatch(r"[A-Za-z0-9_.-]+", wanted) and wanted not in (".", ".."):
            name = wanted
    data = base / name
    (data / "ricochet").mkdir(parents=True, exist_ok=True)
    return data


def vdf_values(path, key):
    try:
        contents = path.read_text(errors="replace")
    except OSError:
        return []
    return [value.replace(r"\\", "\\") for value in
            re.findall(r'"' + key + r'"\s*"((?:\\.|[^"\\])*)"', contents, re.I)]


def steam_installs(appid):
    """Every folder Steam has this app in. Only the library paths come from libraryfolders.vdf: its list
    of apps can be behind, so each library's own manifest decides."""
    steam = Path(os.getenv("RICOCHETVR_STEAM") or Path.home() / ".local/share/Steam")
    seen = set()
    for root in [steam, *map(Path, vdf_values(steam / "steamapps/libraryfolders.vdf", "path"))]:
        apps = root / "steamapps"
        if apps in seen:
            continue
        seen.add(apps)
        for name in vdf_values(apps / f"appmanifest_{appid}.acf", "installdir"):
            yield apps / "common" / name


def has_game(root):
    return (root / "ricochet/maps/rc_deathmatch.bsp").is_file() and (root / "valve/halflife.wad").is_file()


def find_game(data):
    for root in steam_installs(60):
        if has_game(root):
            return root
    for root in (data, data.parent / "RicochetVR"):  # the test title finds the copy beside its own folder
        if has_game(root):
            return root
    sys.exit(f"Install Ricochet (Steam app 60), or copy its ricochet and valve folders to {data}.")


def write_if_changed(target, content):
    if target.is_file() and target.stat().st_size == len(content) and target.read_bytes() == content:
        return 0
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_name(target.name + ".new")
    tmp.write_bytes(content)
    os.replace(tmp, target)
    return 1


def install_files(here, data, root):
    game = data / "ricochet"
    count = 0
    for library in sorted((here / "game").glob("*.so")):
        folder = "dlls" if library.name.startswith("ricochet_") else "cl_dlls"
        count += write_if_changed(game / folder / library.name, library.read_bytes())
    info = game / "gameinfo.txt"
    count += write_if_changed(info, GAMEINFO.encode())
    # The engine takes whichever description of the game is newer
    newest = max([time.time()] + [p.stat().st_mtime + 2 for p in
                                  (root / "ricochet/liblist.gam", root / "ricochet/gameinfo.txt", game / "liblist.gam")
                                  if p.is_file() and p != info])
    os.utime(info, (newest, newest))
    # The menu keeps the choices in here, so only the first start or an installed copy writes it
    settings = game / "settings.scr"
    if not settings.is_file() or b"bot_quota" not in settings.read_bytes():
        count += write_if_changed(settings, SETTINGS.encode())
    return count


def first_config(data, root):
    """Start from the game's defaults, with the player's colours out of the desktop config. The name there is
    often the Steam account's, so it stays behind. Without a config of our own the engine would run the desktop one,
    with its mouse, video and rate settings."""
    config = data / "ricochet/config.cfg"
    if config.exists() or root == data:
        return
    colours = []
    try:
        for line in (root / "ricochet/config.cfg").read_text(errors="replace").splitlines():
            if re.fullmatch(r'\s*(topcolor|bottomcolor)\s+"[^";]*"\s*', line):
                colours.append(line.strip())
    except OSError:
        pass
    config.write_text("\n".join(colours) + "\n")


def open_log(data):
    # The headset shows no console: keep this run's output in ricochetvr.log and the one before in ricochetvr.old.log
    log = data / "ricochetvr.log"
    if log.exists():
        os.replace(log, data / "ricochetvr.old.log")
    fd = os.open(log, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o644)
    os.dup2(fd, 1)
    os.dup2(fd, 2)
    os.close(fd)


def main(args):
    here = Path(__file__).resolve().parent
    data = data_dir(here)
    open_log(data)
    root = find_game(data)
    print(f"[launch] data {data}, game {root}", flush=True)
    print(f"[launch] {install_files(here, data, root)} files updated in the data folder", flush=True)
    first_config(data, root)

    # A one-shot test file for unattended runs: line 1 is extra engine arguments, line 2 the RICOCHETVR_TEST
    # options (render,timing,dump=N,exit=N, and env=NAME=VALUE for driver variables), line 3 the
    # RICOCHETVR_TEST_COMMANDS. It's removed as it's read, so the next start is a normal one.
    test = data / "frame-test.txt"
    if test.is_file():
        lines = test.read_text().splitlines() + ["", "", ""]
        test.unlink()
        args = [*args, *lines[0].split()]
        if lines[1].strip():
            os.environ["RICOCHETVR_TEST"] = lines[1].strip()
            for option in lines[1].strip().split(","):
                m = re.fullmatch(r"env=((?:RICOCHETVR|MESA|ZINK|TU|GALLIUM|mesa)_[A-Za-z0-9_]+)=([A-Za-z0-9_.+-]*)", option)
                if m:
                    os.environ[m.group(1)] = m.group(2).replace("+", ",")
        if lines[2].strip():
            os.environ["RICOCHETVR_TEST_COMMANDS"] = lines[2].strip()
        print(f"[launch] test run: {' '.join(args)} / {lines[1].strip()} / {lines[2].strip()}", flush=True)

    # Steam starts devkit titles on the SteamOS host, which has no OpenXR loader; lib/host has one
    paths = [str(here / "lib")]
    if not Path("/run/host/container-manager").exists():
        paths.append(str(here / "lib/host"))
    if os.getenv("LD_LIBRARY_PATH"):
        paths.append(os.environ["LD_LIBRARY_PATH"])
    os.environ.update(LD_LIBRARY_PATH=os.pathsep.join(paths), XASH3D_BASEDIR=str(data),
                      XASH3D_GAME="ricochet", XASH3D_EXTRAS_PAK1=str(here / "extras-engine.pk3"),
                      SDL_VIDEODRIVER="x11")
    if root != data:
        os.environ["XASH3D_RODIR"] = str(root)
    # Turnip's tiled path can lose moving geometry on the Frame
    os.environ.setdefault("TU_DEBUG", "sysmem")
    os.environ.setdefault("ZINK_DEBUG", "flushsync")
    print(f"[launch] TU_DEBUG={os.environ['TU_DEBUG']}, ZINK_DEBUG={os.environ['ZINK_DEBUG']}", flush=True)
    os.chdir(data)
    binary = str(here / "ricochetvr")
    # Signs in to servers and lists them through the Steam client that's already running
    sys.path.insert(0, str(here / "steam-helper"))
    from steam_helper import start
    os.execv(binary, [binary, "-console", "-log", *start(60, "ricochet"), *args])


if __name__ == "__main__":
    main(sys.argv[1:])
