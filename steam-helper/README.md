# Steam helper

A small program that lets a GPL game join ordinary Half-Life servers with the Steam account that's already signed in on the machine, and get Steam's own server list. It was made for Ricochet VR on the Steam Frame and takes the game as arguments, so other ports can use it.

It's a program of its own because the engine is GPL and Valve's library isn't. Nothing of Valve's is in this folder. The helper loads `libsteam_api.so` from SteamVR, which every Frame has at `/opt/steamvr/bin/linuxarm64`.

It only listens on this machine, it takes one game at a time, and it never prints a ticket or a SteamID. It never signs in by itself or asks for a password. The tickets come from Steam or not at all.

```sh
steam-helper 60 ricochet          # prints "port N" and serves that game until its parent exits
steam-helper 60 ricochet list     # prints the public servers
steam-helper 60 ricochet check    # ok, or why it can't: nosteam, offline, notowned, library, init
```

Steam shows you as playing the game from the moment the helper needs it. That's the first join or server list, not the start of the game. `list` and `check` do it too.

## Protocol

It speaks the protocol from Xash3D FWGS's [steam-broker](https://github.com/FWGS/xash3d-fwgs/blob/master/Documentation/extensions/steam-broker.md). I wrote this from that document. Each message is `SBRK`, a 16-bit little-endian length and the payload. These are my additions:

| Message | Meaning |
| --- | --- |
| `sb_servers` | The game asks for the public servers. |
| `sb_server\n` and nine lines | One server: address, ping, players, most players, bots, password, VAC, map, name. |
| `sb_serversdone\nCOUNT` | The list is complete. |
| `sb_error\nCHALLENGE REASON` | No ticket, or no list when the challenge is 0. |

## Add it to another port

The engine needs to be Xash3D FWGS 0.21 or newer, which is where the client for original Half-Life servers comes from.

1. Copy this folder and build `steam_helper.c` with `-ldl` for the target. Put `steam-helper` and `steam_helper.py` in one folder in the package.
2. In the launcher, add `steam_helper.start(APPID, "GAMEDIR")` to the engine's arguments just before it turns into the engine with `os.execv`. Counter-Strike is `start(10, "cstrike")` and Half-Life is `start(70, "valve")`.
3. In the engine, take `engine/client/cl_steam.c` from `native/patches/engine.patch`, with the parts of that patch in `cl_main.c`, `cl_parse_gs.c` and `client.h` that mention `SteamBroker`, `broker_wait`, `CL_JoinProblem`, `CL_ShowProblem` or `CL_ServerRefused`. Nothing in them is about Ricochet.
4. In the menu, take the changes to `menus/ServerBrowser.cpp` from `native/patches/menu.patch`. They use Steam's own ping, so listing servers sends them nothing, and ask before joining a server that runs Valve Anti-Cheat.

Steam's own server list is matched on the game folder, so use the name servers announce.

## Tests

`tests/fake_steam_api.c` stands in for Valve's library. `STEAM_HELPER_LIBRARY` points the helper at it, and `FAKE_STEAM` picks what goes wrong. Its ticket is plain text, and a server that checks turns it down.

`tests/udp_over_ssh.py` connects a headset to a server on the PC through ssh. I use it with Valve's dedicated server (app 90, free, no account needed) started with `-insecure -nomaster`, so it isn't in any list. With `+sv_lan 0` it checks tickets with Steam and with `+sv_lan 1` it lets anyone in.
