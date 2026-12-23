"""Start the Steam helper beside this file for a launcher that then turns into the game.

    args = steam_helper.start(60, "ricochet")   # engine arguments, or [] if it couldn't start
    os.execv(binary, [binary, *args, ...])

The helper stops when the game does, however that ends.
"""
from pathlib import Path
import select
import subprocess


def start(appid, gamedir):
    helper = Path(__file__).resolve().parent / "steam-helper"
    if not helper.is_file():
        print("[steam] no helper in this build, so no Steam sign-in", flush=True)
        return []
    try:
        process = subprocess.Popen([str(helper), str(appid), gamedir], stdin=subprocess.DEVNULL,
                                   stdout=subprocess.PIPE)
    except OSError as error:
        print(f"[steam] the helper didn't start: {error}", flush=True)
        return []
    line = process.stdout.readline().split() if select.select([process.stdout], [], [], 5)[0] else []
    if len(line) != 2 or line[0] != b"port":
        print("[steam] the helper gave no port, so no Steam sign-in", flush=True)
        process.kill()
        return []
    return ["+cl_steam_broker_addr", f"127.0.0.1:{int(line[1])}"]
