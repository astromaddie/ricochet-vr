# Ricochet VR on the Steam Frame

This is a native Linux ARM64 build. It draws with desktop GL (Zink on Turnip) and talks to SteamVR over OpenXR.

## The engine

I use Xash3D FWGS 0.21, at commit `3493c2ad` of my [Counter-Strike VR fork](https://github.com/astromaddie/cs-vr-xash3d), instead of Lambda1VR's Xash3D 0.19.3. The old engine can only talk to its own kind. The new one has the client for original Half-Life servers, a server list that still answers, current netcode and voice chat, and it already draws to the Frame through OpenXR.

What I changed in the engine and the menu is in `native/patches`, and `build.sh` applies it to a copy of the submodules. A few hunks in `engine.patch` are fixes from the Counter-Strike port that weren't in its pinned commit yet. They can go when the submodule moves up.

The game code in `game` is Valve's. The desktop client draws its scoreboard and menus with VGUI, which only exists as a 32-bit x86 library, so `disc_hud.cpp` draws them with the engine's own 2D calls.

## Build

I use Ubuntu 24.04 in WSL with `gcc-aarch64-linux-gnu`, `g++-aarch64-linux-gnu`, `cmake`, `ninja-build`, `python3`, `curl`, `unzip` and `rsync`.

```sh
git submodule update --init 3rdparty/xash3d-fwgs 3rdparty/mainui_cpp 3rdparty/miniutl 3rdparty/SDL
git -C 3rdparty/xash3d-fwgs submodule update --init --recursive
python3 native/sysroot_arm64.py
native/build.sh
```

On Windows, set `core.autocrlf` to false in the submodules first or the patches won't apply.

The package ends up in `~/build/ricochet-vr/frame/package`. The last step is `check_abi.py`, which fails if a file needs a newer glibc or a library SteamOS doesn't have.

## Game data

`launch.py` looks for Ricochet (app 60) in each Steam library from `libraryfolders.vdf` and checks the library's own `appmanifest_60.acf`. It reads the `ricochet` and `valve` folders in place and never writes there. If Ricochet isn't installed, put copies of the two folders in `~/.local/share/RicochetVR`.

The launcher writes its own `gameinfo.txt`, so a bot pack that changed `liblist.gam` doesn't matter. Custom maps in the game's folder load.

Everything the game writes goes in `$XDG_DATA_HOME/RicochetVR`, normally `~/.local/share/RicochetVR`. `ricochet/config.cfg` has the settings and `ricochetvr.log` is the last run's log. The first start takes the player colours from the desktop config and nothing else.

## Controls

The Frame profile is bound first, with Touch and Index as fallbacks.

| Frame controller | Default |
| --- | --- |
| Right trigger | Throw a disc |
| Right grip | Decapitate: throw all three discs as one that takes heads off |
| Left stick | Move |
| Right stick | Turn |
| Y | Scoreboard |
| Left grip | Voice |
| View or Menu | Game menu |

They can be changed in Options.

By default the trigger throws straight away, along the hand. Set "Throw a disc with" to "Arm swing" (`vr_throw_arm 1`) and the trigger holds the disc instead. Swing and let go to throw it the way your hand was moving. Letting go with a still hand keeps the disc.

Discs in Ricochet fly level and leave from the middle of the player, and that part happens on the server. I left the speeds and the rules alone so everyone in the match sees a normal game. The client works out the direction that takes a level disc to where the hand points. A small dot shows the spot, and `vr_aim_dot 0` turns it off.

The right hand holds the next disc and the left hand has the rest. Power-ups float above the left hand.

Turning is smooth or snap, and `vr_vignette 1` darkens the edges while you fly off a jump pad. It's off by default. The game's camera shake and view punch don't run in VR.

Text, kill notices and the scoreboard are drawn in a window straight ahead. `vr_hud_size` is how much of the picture it fills (0.35, a bit over 50 degrees across) and `vr_hud_distance` how far away it sits (2 m). Both are in Options, VR.

## Picture

The VR page in Options has the size of the eye pictures (`vr_eye_size`, 2160 pixels across) and the text settings. A new eye size waits for the next start, because SteamVR returned an error for a frame when it changed during play.

The refresh rate isn't in the game's menu. SteamVR only offers a game the rate that's set for it, so change it in SteamVR's settings for Ricochet VR. The install sets 120 Hz.

4x antialiasing (`vr_msaa 1`) is off and isn't in the menu. On the Frame it crashes in `rc_devil` as soon as the level starts, in the part of Zink that makes a special version of a shader. `rc_arena` runs with it, at 5 ms of GPU time instead of about 2.

What I know about the crash: the draw comes from `glBegin` and `glEnd`, and goes out at the next `glBindTexture`. `TU_DEBUG=gmem`, `ZINK_DEBUG=noshobj` and `ZINK_DEBUG=nobgc` don't avoid it. Mesa's own GL thread hides which part of the engine drew it, so the next try is `mesa_glthread=false` with `GALLIUM_THREAD=0`. Then the crash log should name the function.

Without antialiasing, `rc_devil` with 7 bots holds 120 fps at 2160 pixels an eye, with 2.2 ms of GPU time and 2.5 ms of CPU time.

The game window stays hidden, so the engine no longer sets its swap interval. On Zink that rebuilt the window's swapchain twice on every map change.

The whole sky is drawn behind everything, all the time. On maps like `rc_nebula_v4` a falling player goes through the bottom of the sky and lands outside the map, where nothing else is drawn. The original game lifts the camera above a falling player, which hides that. In VR the view stays with your head, so the lift is left out. Skies in 16-bit TGA files load too, which `rc_arena_broke` needs.

## Matches

New game in the menu starts a match with three bots. The advanced options there have the number of bots, their skill and the arena rules. The console has `bot_quota`, `bot_skill`, `bot add` and `bot kick`.

The bots are in the game library. I ported them from Ricobot, which was a separate 32-bit plugin.

Arena rounds depend on the map. `rc_arena` is a plain deathmatch map, and `rc_arena_tourney`, `rc_arena2` and `rc_teamarena` run rounds with a queue.

I also fixed a line in Valve's code that set the game clock to 1 second when a spectator changed targets.

While you watch a match the camera can end up inside a player: you can fly into one, and the chase camera stops at a wall right behind its player. From in there the body was a few loose pieces across the view. A player whose middle is within 24 units of your head sideways and 42 up or down isn't drawn while you watch (`SpectatorIsInside`). Both eyes use the head's own position, so they always agree. Nothing changes while you play.

## Online

Two copies of this port can play together over a network. One starts a match and the other joins it from the server list or with `connect ADDRESS:PORT`. The default port is 27015. Two copies on one PC need different ports, so start the host with `-port 27020`.

An ordinary Half-Life server checks each player with Steam. The launcher starts a small helper, `steam-helper`, that asks the Steam client already running on the headset for a ticket when you join one. It stops with the game. [steam-helper/README.md](../steam-helper/README.md) has the details and how to add it to another port. The ticket only comes from Steam. The engine I started from can make up tickets from old cracked clients, and I took that out.

The engine's side of it is `cl_steam.c` in `engine.patch`. It's based on Xash3D FWGS's own, by Alibek Omarov and SNMetamorph.

On 2026-12-24 I ran it on the Frame with the real Steam client. Valve's own server on my PC, which checks with Steam, logged "STEAM USERID validated" and let the player in. The helper also listed 19 public servers, and I joined an empty one without VAC for a minute, at 120 fps and 71 ms. Then I joined one with bots, which runs VAC, and it put the player into a two against two match at 118 to 120 fps and 63 ms. I haven't played against other people yet.

If a server keeps its maps on an https address, the engine can't download from there and asks the game server for the file instead, which is slower and not always allowed. A map that arrives damaged is thrown away with a message.

Maps, sprites and sounds you got with Valve's version load from Steam's `ricochet`, `ricochet/downloaded` and `ricochet_downloads` folders, and a server isn't asked for those again. The engine only knew the first one before.

`ricochet_downloads` is searched after `ricochet` and before `valve`, like in Valve's own engine. I checked that with a broken and a good map under one name on Valve's dedicated server. So a file in there can stand in for one from `valve`, as it does in Valve's version. Valve's engine doesn't read a `downloaded` folder, so both of those come last, after `valve` and the engine's own archives. They can add files and never replace one.

What a server sends goes in `ricochet/downloaded` in the data folder. Programs, libraries, scripts and configs are turned down, and so are `pak`, `pk3`, `gam` and `scr`. The engine opens archives in there at the next start, so one of those could have brought in anything. An old Xash server, protocol 48, used to skip that check. A file that's already in the game is ignored. The folder used to be searched before Steam's copy, and a broken `rc_deathmatch` in there kept the real one from loading.

Quitting tells the server that you've left. The engine I started from didn't, so the player stood there until the server gave up on it, about a minute later.

When joining fails, the menu says why: Steam isn't running or is offline, the account doesn't own Ricochet, the server is full or wants a password, or whatever the server said. The server list says it too when Steam or the helper isn't there.

The server browser gets ordinary servers from Steam through the helper, with Steam's own ping, and Xash servers from `http://xash.su/server-list/v1/servers/ricochet`. On 2026-12-23 that second list was empty. Steam needs several seconds for its list, so it only loads again when you press Refresh.

I've played arena rounds between two copies of this port on Valve's own dedicated server with Valve's own Ricochet library. Discs, hits, falls, the score and the round changes matched the server's log. Nothing in the client needs the changes in this repo's server library.

Other players see a normal player. Your name goes out as you typed it, and it's "Player" until you set one under Customize. The engine used to put `[Xash3D]` in front of it on original servers, and the first start used to copy the name from the desktop config, which is often the Steam account's. A name that's already saved stays. The rest of what the engine tells a server about itself is as before. Your body turns with your right hand rather than your head, since that's the direction you throw.

### Valve Anti-Cheat

The browser asks before it joins a server that runs VAC. An address you type can turn out to run it too, and a server can send you on to another one, so the engine looks at what the server says when it answers and asks there as well. That's before it gets a ticket or sends your name. `+connect` on the command line stops at the question too. `cl_vac_server` holds the address you said yes to.

This isn't Valve's program, and a VAC ban is permanent and covers every GoldSrc game on the account. I haven't found a report of Xash3D getting anyone VAC banned, and I haven't found Valve saying it's fine either. Some servers also run plugins that throw Xash3D players out as fake clients. That's the server's own doing and not a VAC ban.

## Install and test

`native/frame.sh install library PACKAGE` adds Ricochet VR to the library through the running Steam client, so Steam doesn't restart. `install user` makes an ordinary shortcut instead, which does need a restart. `native/make_art.py` makes its icon and pictures from Steam's own art for the game, and `FRAME_ART` points at the folder it wrote. Both kinds of install ask SteamVR for 120 Hz.

Once the library entry is an ordinary one, `native/frame.sh update library PACKAGE` updates its program files and nothing else. `install library` then refuses, because it would add a second entry.

`native/frame.sh install test PACKAGE` installs a devkit title called RicochetVRTest with its own settings in `~/.local/share/RicochetVRTest`, and `native/frame.sh remove test` takes it out again. `native/frame.sh run SECONDS "ARGS" "OPTIONS" OUT "COMMANDS"` starts it through Steam with both speaker sinks muted, stops it, copies the log and any pictures to `OUT` and unmutes the speakers. It won't start a run that the booking has no time for.

```sh
native/frame.sh run 45 "+maxplayers 8 +bot_quota 3 +map rc_deathmatch" "render,timing" out "300:dump a|600:+attack|603:-attack"
```

`render` draws even while the headset is in standby. `timing` logs frame times every five seconds. `dump NAME` saves both eyes before they go to SteamVR. The commands run at that many frames into the map and have to be in order. `+menu_internetgames` and the like open a menu page at the start.

`native/tests/fake_openxr.c` stands in for SteamVR on a PC. It reads head, hand and button positions from a script. I use it with an x86-64 build for everything that doesn't need the headset, and for the second player in network tests.
