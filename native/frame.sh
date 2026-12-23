#!/usr/bin/env bash
# Install and test Ricochet VR on a Steam Frame from WSL or Linux. See docs/STEAM_FRAME.md.
#
#   native/frame.sh install library PACKAGE   the library entry "Ricochet VR", added through the running client
#   native/frame.sh install test PACKAGE      the devkit title RicochetVRTest, with a data folder of its own
#   native/frame.sh install user PACKAGE      an ordinary shortcut that takes the library entry's place. A new one
#                                             RESTARTS STEAM, so it only goes ahead with FRAME_RESTART_STEAM=1
#   native/frame.sh update library|test PACKAGE
#                                             only the program files of an entry that's there already. The
#                                             Steam entry, its pictures and the data folder stay as they are
#   native/frame.sh remove test               take the test title and its data out again
#   native/frame.sh run SECONDS "ARGS" "OPTIONS" OUT ["COMMANDS"]
#                                          a short muted run of the test title: ARGS go to the engine (e.g.
#                                          "+map rc_deathmatch"), OPTIONS to RICOCHETVR_TEST (render,timing,
#                                          dump=N,exit=N) and COMMANDS to RICOCHETVR_TEST_COMMANDS
#                                          (FRAME:COMMAND|...); the log and eye dumps land in OUT.
#                                          FRAME_ENTRY=library runs the library entry instead
#   FRAME_ART=FOLDER with install library: its icon and library pictures (see make_art.py)
#
# FRAME_HELD=1: the booking is already held by FRAME_SESSION (a batch). Otherwise each command books
# the Frame with frame-lock.sh, checks nothing else is running, and releases the booking when it ends.
# A run records both speaker sinks' mute and volume, mutes them, and restores and checks them on any exit.
set -euo pipefail

host="${FRAME_HOST:-frame}"
lock="${FRAME_LOCK:-$HOME/.local/bin/frame-lock.sh}"
me="${FRAME_SESSION:-ricochet-vr}"
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
refresh=120
vrcmd=/opt/steamvr/bin/linuxarm64/vrcmd

kind() {
    case "${1:-}" in
        # The test title has its own data folder, so it never touches the real settings
        test) title=RicochetVRTest ;;
        library) title=RicochetVR ;;
        user) title="Ricochet VR" folder=Games/RicochetVR dir=/home/steamos/Games/RicochetVR data=.local/share/RicochetVR; return ;;
        *) echo "say test, library or user" >&2; exit 2 ;;
    esac
    folder="devkit-game/$title" dir="/home/steamos/devkit-game/$title" data=".local/share/$title"
}

remote() { ssh -n -o ConnectTimeout=10 "$host" "$@"; }
remote_script() { ssh -o ConnectTimeout=10 "$host" "bash -s -- $(printf '%q ' "$@")"; }

# FRAME_HELD=1: the caller already holds the booking for a batch (claim once, release once), so the
# commands only check it's still ours and has the time this one takes
held() {
    local status left
    status=$("$lock" status | head -n 1)
    if [[ ! "$status" =~ ^"HELD by $me for "(([0-9]+)m)?(([0-9]+)s)?\ more ]]; then
        echo "the Frame isn't booked by $me" >&2; exit 1
    fi
    left=$(( ${BASH_REMATCH[2]:-0} * 60 + ${BASH_REMATCH[4]:-0} ))
    if (( left < $1 )); then
        echo "only $left s of the booking left and this needs $1 s, so it isn't starting" >&2; exit 1
    fi
    booking_end=$(( $(date +%s) + left ))
}
release_lock() { [[ "${FRAME_HELD:-0}" == 1 ]] || "$lock" release "$me"; }

claim() {
    if [[ "${FRAME_HELD:-0}" == 1 ]]; then held "$3"; return; fi
    booking_end=$(( $(date +%s) + $1 * 60 ))
    local result
    if ! result=$("$lock" claim "$me" "Ricochet VR Frame port: $2" "$1"); then
        printf '%s\n' "$result" >&2; exit 1
    fi
    case "$result" in
        "CLAIMED by $me for"*) printf '%s\n' "$result" ;;
        *) printf '%s\n' "$result" >&2; exit 1 ;;
    esac
}

# Another app running (judged by the program), or our own previous run
guard() {
    local busy
    busy=$(remote "ps -eo comm=,args= | awk '(\$1 == \"reaper\" && / SteamLaunch /) || \$2 ~ /lepton-steamlaunch/ || \$2 ~ /\\/devkit-game\\// || \$1 == \"ricochetvr\" { print }'")
    if [[ -n "$busy" ]]; then
        echo "Something is running on the Frame:" >&2
        printf '%s\n' "$busy" >&2
        return 1
    fi
}

appid() { ssh -o ConnectTimeout=10 "$host" "python3 - '$folder'" < "$here/frame_appid.py"; }

stop_own() {
    local pids
    pids=$(remote "pgrep -x ricochetvr || true" | tr '\n' ' ')
    if [[ -n "${pids// /}" ]]; then
        # Only ours: the process's binary must be this title's ricochetvr (other titles may share the Frame)
        for p in $pids; do
            exe=$(remote "readlink /proc/$p/exe || true")
            [[ "$exe" == "$dir/ricochetvr" ]] || continue
            # SIGTERM leaves through the game's own exit path, which writes the config; give it a few
            # seconds before forcing it
            remote "kill $p; for i in 1 2 3 4 5 6 7 8; do kill -0 $p 2>/dev/null || exit 0; sleep 1; done; kill -9 $p; echo forced" \
                && echo "stopped our process $p ($exe)"
        done
        sleep 1
    fi
}

# Name and icon of an entry, the way Steam's own Properties dialog sets them
steam_js() { ssh -o ConnectTimeout=10 "$host" "python3 - $(printf %q "$1")" < "$here/steam_js.py"; }

check_copy() {
    remote "cd '$1' && sha256sum -c --quiet SHA256SUMS && echo 'installed copy: ok'"
}

# Installing the library title over an ordinary (non-devkit) entry that starts the same launcher would give
# Steam a second entry, so stop before anything is copied. Steam's shortcuts are only read.
no_ordinary_entry() {
    local found=0
    ssh -o ConnectTimeout=10 "$host" "python3 - '$1'" <<'PY' || found=$?
import glob, os, struct, sys

def parse(data, at):
    out = {}
    while True:
        kind = data[at]
        at += 1
        if kind == 8:
            return out, at
        end = data.index(0, at)
        key, at = data[at:end].decode("utf-8", "replace").lower(), end + 1
        if kind == 0:
            out[key], at = parse(data, at)
        elif kind == 1:
            end = data.index(0, at)
            out[key], at = data[at:end].decode("utf-8", "replace"), end + 1
        elif kind == 2:
            out[key], at = struct.unpack_from("<I", data, at)[0], at + 4
        else:
            raise ValueError("unknown field type")

launcher = os.path.realpath(sys.argv[1])
for path in glob.glob(os.path.expanduser("~/.local/share/Steam/userdata/[1-9]*/config/shortcuts.vdf")):
    with open(path, "rb") as f:
        data = f.read()
    for entry in parse(data, 0)[0].get("shortcuts", {}).values() if data else ():
        exe = entry.get("exe", "").strip()
        exe = exe[1:].split('"')[0] if exe.startswith('"') else exe
        if exe and not entry.get("devkit", 0) and os.path.realpath(exe) == launcher:
            sys.exit(3)
PY
    case $found in
        0) ;;
        3) echo "Steam on the Frame already has an ordinary entry that starts $1, so installing would add a second one. Update its files with: $2" >&2
            exit 1 ;;
        *) echo "couldn't read Steam's shortcuts on the Frame, so nothing was copied" >&2; exit 1 ;;
    esac
}

case "${1:-}" in
update)
    kind "${2:-}"
    package="${3:?package folder}"
    [[ -x "$package/ricochetvr" ]] || { echo "not a package: $package" >&2; exit 2; }
    (cd "$package" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
    claim 5 "update $title" 60
    trap 'release_lock' EXIT INT TERM
    guard
    remote "test -x '$dir/ricochetvr'" || { echo "$title isn't installed" >&2; exit 1; }
    rsync -az --delete --exclude /data-name --exclude /art --exclude /steam_shortcut.py "$package/" "$host:$dir/"
    check_copy "$dir"
    ;;
install)
    kind "${2:-}"
    package="${3:?package folder}"
    [[ -x "$package/ricochetvr" ]] || { echo "not a package: $package" >&2; exit 2; }
    (cd "$package" && find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS)
    claim 15 "install $title" 90
    trap 'release_lock' EXIT INT TERM
    guard
    if [[ "$2" == user && "${FRAME_RESTART_STEAM:-0}" != 1 ]]; then
        echo "a new ordinary shortcut restarts Steam: set FRAME_RESTART_STEAM=1 once that's agreed" >&2; exit 1
    fi
    [[ "$2" != library ]] || no_ordinary_entry "$dir/launch.sh" "native/frame.sh update library PACKAGE"
    remote "mkdir -p '$dir'"
    rsync -az --delete --exclude /data-name --exclude /art "$package/" "$host:$dir/"
    [[ "$2" != test ]] || remote "printf '%s\n' '$title' > '$dir/data-name'"
    check_copy "$dir"
    if [[ "$2" == user ]]; then
        rsync -a "$here/steam_shortcut.py" "$host:$dir/steam_shortcut.py"
        art=""
        if [[ -n "${FRAME_ART:-}" ]]; then
            rsync -a "$FRAME_ART/" "$host:$dir/art/"
            art="--icon '$dir/art/icon.png' --art '$dir/art'"
        fi
        remote "python3 '$dir/steam_shortcut.py' add '$title' '$dir/launch.sh' '$dir' --vr --compat SteamLinuxRuntime_4-arm64 --replace-devkit RicochetVR $art --refresh $refresh --eye 2160"
        exit
    fi
    # Steam starts native devkit titles on the SteamOS host. Registering again updates the settings.
    parms=$(printf '{"gameid":"%s","directory":"%s","force_appid":"","argv":["launch.sh"],"env":{},"settings":{"steam_play":"0","compat_tool":"SteamLinuxRuntime_4-arm64"},"lepton_args":""}' "$title" "$dir")
    remote "cd ~/devkit-utils && python3 steam-client-create-shortcut --parms '$parms'"
    sleep 3
    read -r id gameid < <(appid)
    if [[ "$2" == library ]]; then
        # The title's id can't have spaces, so the name you see is set afterwards
        steam_js "SteamClient.Apps.SetShortcutName($id, \"Ricochet VR\")"
        if [[ -n "${FRAME_ART:-}" ]]; then
            rsync -a "$FRAME_ART/" "$host:$dir/art/"
            remote_script "$dir/art" "$id" <<'EOS'
set -eu
for config in ~/.local/share/Steam/userdata/[1-9]*/config; do
    mkdir -p "$config/grid"
    cp "$1/header.jpg" "$config/grid/$2.jpg"; cp "$1/capsule.jpg" "$config/grid/$2p.jpg"; cp "$1/hero.jpg" "$config/grid/$2_hero.jpg"
done
EOS
            steam_js "SteamClient.Apps.SetShortcutIcon($id, \"$dir/art/icon.png\")"
        fi
    fi
    remote "$vrcmd --set-settings-float steam.app.$id.preferredRefreshRate $refresh"
    echo "app id $id: refresh $(remote "$vrcmd --settings-float steam.app.$id.preferredRefreshRate" || true)"
    ;;
remove)
    # Only the test title, by its exact name. steamos-delete would sync every devkit title on the Frame.
    [[ "${2:-}" == test ]] || { echo "only the test title goes this way" >&2; exit 2; }
    kind test
    claim 5 "remove $title" 60
    trap 'release_lock' EXIT INT TERM
    guard
    read -r id gameid < <(appid)
    echo "removing $title, app id $id"
    remote_script "$title" <<'EOS'
set -eu
title=$1
test "$title" = RicochetVRTest
cd ~/devkit-game
test -d "$title"
ls -ld "./$title" "./$title"-*.json ~/.local/share/"$title" 2>/dev/null || true
cd ~/devkit-utils
python3 - "$title" <<'PY'
import os, sys, tempfile
from urllib.parse import quote_plus
import devkit_utils
devkit_utils.validate_steam_client()
with tempfile.TemporaryDirectory(prefix="delete-shortcut") as folder:
    answer = os.path.join(folder, "shortcut-deleted")
    devkit_utils.execute_steam_client_command(f"delete-shortcut?response={quote_plus(answer)}&gameid={sys.argv[1]}")
    with devkit_utils.wait_on_file_response(answer) as text:
        print("Steam:", text.strip())
PY
rm -rf -- ~/devkit-game/RicochetVRTest ~/.local/share/RicochetVRTest
rm -f -- ~/devkit-game/RicochetVRTest-argv.json ~/devkit-game/RicochetVRTest-settings.json ~/devkit-game/RicochetVRTest-env.json
echo "removed $title"
EOS
    ;;
run)
    kind "${FRAME_ENTRY:-test}"
    seconds="${2:?seconds}" args="${3:-}" hooks="${4:-}" out="${5:?output folder}" commands="${6:-}"
    mkdir -p "$out"
    # Starting, stopping, the pictures and the log take up to 100 s more than the run
    claim $(( seconds / 60 + 6 )) "muted test run" $(( seconds + 130 ))
    audio=""
    cleanup() {
        stop_own || true
        if [[ -n "$audio" ]]; then
            # Restore each sink by name to what it was, then read back the real state
            remote_script $audio <<'EOS' | tee "$out/audio-restore.txt"
set -u
while [ $# -ge 3 ]; do
    pactl set-sink-volume "$1" "$3" || echo "volume restore failed for $1"
    pactl set-sink-mute "$1" "$2" || echo "mute restore failed for $1"
    echo "$1: $(pactl get-sink-mute "$1") $(pactl get-sink-volume "$1" | head -n 1)"
    shift 3
done
EOS
        fi
        release_lock
    }
    trap cleanup EXIT INT TERM
    guard
    read -r id gameid < <(appid)
    # Record both sinks (the default and the speaker EQ sink mute independently), then mute. A mute at the start is
    # another port's test that hasn't put it back yet, so give it 45 s, and always end unmuted.
    audio=$(remote_script <<'EOS'
set -eu
for i in $(seq 45); do
    { pactl get-sink-mute @DEFAULT_SINK@; pactl get-sink-mute frame-speaker-eq-sink; } 2>/dev/null | grep -q yes || break
    sleep 1
done
for s in "$(pactl get-default-sink)" frame-speaker-eq-sink; do
    pactl list short sinks | awk '{print $2}' | grep -qx "$s" || continue
    m=0
    v=$(pactl get-sink-volume "$s" | head -n 1 | grep -o '[0-9]*%' | head -n 1)
    printf '%s %s %s ' "$s" "$m" "$v"
done
EOS
)
    echo "audio before: $audio" | tee "$out/audio-before.txt"
    remote_script $audio <<'EOS'
set -u
while [ $# -ge 3 ]; do pactl set-sink-mute "$1" 1; shift 3; done
EOS
    remote "mkdir -p ~/$data && rm -f ~/$data/*.ppm && printf '%s\n%s\n%s\n' '$args' '$hooks' '$commands' > ~/$data/frame-test.txt"
    remote "printf 'steam://rungameid/%s\n' $gameid > ~/.steam/steam.pipe"
    for _ in $(seq 1 30); do
        sleep 2
        remote "test -f ~/$data/frame-test.txt" || break
    done
    if remote "test -f ~/$data/frame-test.txt"; then
        remote "rm -f ~/$data/frame-test.txt"
        echo "the launcher never read frame-test.txt: the launch didn't start (check console_log.txt)" >&2
        exit 1
    fi
    echo "launched $title ($id)"
    # launch.py copies and checks files before it starts the game
    for _ in $(seq 1 30); do
        [[ -n "$(remote "pgrep -x ricochetvr || true")" ]] && break
        sleep 1
    done
    start=$(date +%s)
    stats_done=0
    while (( $(date +%s) - start < seconds )); do
        sleep 2
        if [[ -z "$(remote "pgrep -x ricochetvr || true")" ]]; then echo "the game exited after $(( $(date +%s) - start )) s"; break; fi
        if (( $(date +%s) > booking_end - 60 )); then echo "the booking is ending: stopping" >&2; break; fi
        # Yield: another app starting means someone wants the headset
        if remote "ps -eo comm=,args= | awk '(\$1 == \"reaper\" && / SteamLaunch /) && !/RicochetVR/ {f=1} END {exit !f}'"; then
            echo "another app started: stopping ours" >&2; break
        fi
        # SteamVR's counters over a stationary window, from 25 s to 35 s after launch
        if (( stats_done == 0 && $(date +%s) - start >= 25 )); then
            remote "$vrcmd --stats" > "$out/stats-a.txt" 2>&1 || true; stats_done=1
        elif (( stats_done == 1 && $(date +%s) - start >= 35 )); then
            remote "$vrcmd --stats" > "$out/stats-b.txt" 2>&1 || true; stats_done=2
        fi
    done
    stop_own || true
    sleep 2
    scp -q "$host:$data/ricochetvr.log" "$out/ricochetvr.log" || true
    rsync -a --include '*.ppm' --exclude '*' "$host:$data/" "$out/" || true
    remote "rm -f ~/$data/*.ppm; ls -la ~/$data/ricochet" > "$out/data.txt" || true
    remote "grep -a 'Preferred refresh rate' ~/.local/share/Steam/logs/vrcompositor.txt | tail -n 2" > "$out/compositor.txt" 2>/dev/null || true
    echo "app $id" > "$out/appid.txt"
    grep -aE '^\[(frame|launch)\]|rror' "$out/ricochetvr.log" | head -120 || true
    ;;
*)
    sed -n '2,18p' "$0"; exit 2 ;;
esac
