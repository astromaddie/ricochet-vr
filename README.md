# Ricochet VR for Steam Frame

Ricochet is Valve's disc game from 2000. I ported it to run directly on the Steam Frame in VR, as a native ARM64 Linux game. You hold the discs in your hands and throw them where you point, against bots or on ordinary Ricochet servers.

You'll need [Ricochet](https://store.steampowered.com/app/60/) from Steam. This repo has no game files.

## Install

1. Install Ricochet from Steam on the Frame.
2. Exit Steam fully.
3. Download the [installer ZIP](https://github.com/astromaddie/ricochet-vr/releases), extract it on the Frame and open a terminal in the extracted folder. Run `bash install-ricochetvr.sh`.
4. Start Steam and open Ricochet VR from your library.

The program goes in `~/Games/RicochetVR` and runs at 120 Hz. Your settings and downloaded maps are in `~/.local/share/RicochetVR`. The game only reads Steam's copy of Ricochet and never writes to it.

To update, run the installer from a newer ZIP. It keeps the previous version beside the new one and backs up the Steam files it changes. Use `--check` to only check the download, or `--no-shortcut` to leave Steam's files alone and add the game yourself. To uninstall, remove the shortcut and the program folder.

## Controls

| Frame controller | Default |
| --- | --- |
| Right trigger | Throw a disc |
| Right grip | Decapitate: all three discs as one that takes heads off |
| Left stick | Move |
| Right stick | Turn |
| Y | Scoreboard |
| Left grip | Voice |
| View or Menu | Game menu |

You can change them in Options. The VR page there has smooth or snap turning, arm-swing throws, the eye size and the text.

## Bots

New Game starts a match with three bots. Its advanced options have the number of bots, their skill and the arena rules. `rc_arena_tourney`, `rc_arena2` and `rc_teamarena` run arena rounds with a queue, and the other maps are deathmatch.

## Playing online

The server browser lists the public Ricochet servers and shows bots, ping and VAC. You can also type `connect ADDRESS:PORT` in the console. Other people see a normal player, and the speeds and rules are the server's.

Ordinary servers check each player with Steam. A small helper asks the Steam client on your Frame for that, so you need to be signed in there and own Ricochet. It never asks for a password. If a server turns you down, the menu says why.

Some servers run Valve Anti-Cheat, and the game asks before it joins one. This isn't Valve's program. A VAC ban is permanent and covers every GoldSrc game on the account. I haven't found a report of this engine getting anyone banned, and I haven't found Valve saying it's fine either. It's your call.

## How it runs

With 7 bots in `rc_devil` I get a steady 120 fps at 2160 × 2160 per eye. A frame takes about 2.2 ms of GPU time and 2.5 ms of CPU time.

[The Frame notes](docs/STEAM_FRAME.md) have the settings, how the throwing and the network parts work, and how to test it without a headset. If you're porting another Half-Life engine game, [the Steam helper](steam-helper/README.md) is written so you can reuse it.

## Build

I use Ubuntu 24.04 in WSL. Clone it on the Linux side, because Windows line endings stop the patches from applying.

```sh
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu cmake ninja-build python3 curl unzip rsync git
git clone https://github.com/astromaddie/ricochet-vr.git
cd ricochet-vr
git submodule update --init --recursive
python3 native/sysroot_arm64.py
sh native/build.sh
```

`sysroot_arm64.py` downloads the ARM64 libraries it links against from Ubuntu and checks them. The finished game ends up in `~/build/ricochet-vr/frame/package`. To pack it with the installer, run `python3 release/make_release.py VERSION PACKAGE OUT`.

## Credits and licences

- Valve made Ricochet. The code in `game` is theirs from the [Half-Life SDK](https://github.com/ValveSoftware/halflife), with my changes. Its [licence](game/LICENSE) lets you share it for free only.
- The engine is [Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs) with [Team Beef's VR code](https://github.com/Team-Beef-Studios/xash3d-fwgs). My changes are in `native/patches`.
- The bots are based on Ricobot by Wei Mingzhi.
- The Steam sign-in in the engine is based on work by Alibek Omarov and SNMetamorph.
- This started from my port of Team Beef's [Lambda1VR](https://github.com/Team-Beef-Studios/Lambda1VR), so the older history has their Quest project in it.

The engine, the menu and my own scripts are under the [GPLv3](LICENSE). [THIRD-PARTY.md](THIRD-PARTY.md) lists the rest. I'm not affiliated with Valve or Team Beef.
