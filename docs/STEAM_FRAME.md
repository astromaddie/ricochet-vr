# Notes on the Frame build

It's a Linux ARM64 program that draws with desktop GL (Zink on Turnip) and talks to SteamVR over OpenXR. The [README](../README.md) has the build and install steps.

## Source layout

| Folder | What's there |
| --- | --- |
| `game` | Valve's Ricochet client and server with tracked hands, bots and a new HUD |
| `native` | The build scripts, the launcher and my patches for the engine and menu |
| `release` | The installer and the script that packs it |
| `steam-helper` | Steam sign-in and server lists |
| `3rdparty` | The engine, menu and SDL, as submodules |

`build.sh` copies the sources to the build folder and applies `native/patches` there, so the submodules stay as they are. The last step, `check_abi.py`, fails if a file needs a newer glibc or a library SteamOS doesn't have.

The desktop client draws its scoreboard and menus with VGUI, which only exists as a 32-bit x86 library. `disc_hud.cpp` draws them with the engine's own 2D calls.

## Files

The launcher looks for Ricochet (app 60) in each Steam library. If it isn't installed, you can put copies of its `ricochet` and `valve` folders in `~/.local/share/RicochetVR`. Custom maps in the game's own folders load too.

Everything the game writes goes in `$XDG_DATA_HOME/RicochetVR`, normally `~/.local/share/RicochetVR`. `ricochet/config.cfg` has the settings and `ricochetvr.log` is the last run's log. The first start takes your player colours from the desktop config and nothing else. Your name is Player until you set one under Customize.

`python3 native/make_art.py FOLDER OUT` makes library pictures and an icon from Steam's own art for the game. `FOLDER` is `appcache/librarycache/60` in your Steam folder. It needs Pillow.

## Throwing

By default the trigger throws straight away, along the hand. With `vr_throw_arm 1` ("Arm swing" in Options) the trigger holds the disc. Swing and let go to throw it the way your hand was moving. Letting go with a still hand keeps the disc.

Discs in Ricochet fly level and leave from the middle of the player, and that happens on the server. The client works out the direction that takes a level disc to where your hand points. A small dot shows the spot, and `vr_aim_dot 0` turns it off.

The right hand holds the next disc and the left hand has the rest. Power-ups float above the left hand. Your body turns with your right hand, since that's the direction you throw.

## Comfort and picture

| Setting | Default | What it does |
| --- | --- | --- |
| `vr_eye_size` | 2160 | Pixels across each eye. A new size waits for the next start |
| `vr_hud_size` | 0.35 | How much of the view the text and scoreboard fill |
| `vr_hud_distance` | 2 | How far away they are, in metres |
| `vr_vignette` | 0 | Darkens the edges while you fly off a jump pad |

The game's camera shake and view punch don't run in VR. Neither does the lift that raises the camera above a falling player. On maps like `rc_nebula_v4` you fall through the bottom of the sky and land outside the map, so the whole sky is always drawn behind everything.

The refresh rate comes from SteamVR's settings for the game.

There's a 4x antialiasing setting, `vr_msaa 1`, but it's off and not in the menu. It crashes inside Zink as soon as `rc_devil` starts. `rc_arena` runs with it, at 5 ms of GPU time instead of about 2.

## Bots

They're part of the game library. The console has `bot_quota` for how many to keep in the match, `bot_skill` from 1 to 5, `bot add` and `bot kick`.

## Network

Two copies of this port can play together. One starts a match and the other joins from the server list or with `connect`. The default port is 27015. To run two copies on one machine, start the host with `-port 27020`.

On an ordinary server, `steam-helper` asks the Steam client that's running for a ticket when you join. It stops with the game. I tested sign-in on Valve's dedicated server and on two public ones, at 118 to 120 fps. I took out the part of the engine that makes up tickets for people without Steam.

The VAC question comes before the engine asks for a ticket or sends your name. It also appears for addresses you type, `+connect` on the command line and servers that send you on to another one. Some servers run plugins that throw Xash3D players out as fake clients. That's the server's choice and not a VAC ban.

Steam's list takes several seconds, so it only loads again when you press Refresh. Xash servers come from `xash.su`.

Maps you already have in Steam's `ricochet`, `ricochet_downloads` and `ricochet/downloaded` folders aren't downloaded again. New ones go in `ricochet/downloaded` in the data folder. That folder is searched last, so a download can add files and never replace one of the game's. Programs, libraries, scripts, configs and archives are turned down.

The engine can't download from https addresses. It asks the game server for the file instead, which is slower and not always allowed.

## Testing

The launcher reads `frame-test.txt` in the data folder once and deletes it. The first line has arguments for the engine, the second has test options and the third has console commands with the frame to run them at, in order.

```text
+maxplayers 8 +bot_quota 3 +map rc_deathmatch
render,timing
300:dump a|600:+attack|603:-attack
```

`render` draws even while the headset is in standby. `timing` logs frame times every five seconds. `dump NAME` saves both eyes, and `eye_check.py` compares them.

`native/tests/fake_openxr.c` stands in for SteamVR in an x86-64 build on a PC. It reads head, hand and button positions from a script. The top of the file says how to build and use it.
