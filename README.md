# Ricochet VR for Steam Frame

Valve's disc game from 2000 as a native Linux ARM64 game for the Steam Frame, with tracked hands, bots and online play between copies of this port.

You need Ricochet (Steam app 60) or a copy of its files. No game data is in this repo.

[docs/STEAM_FRAME.md](docs/STEAM_FRAME.md) has the build, the controls, the settings and what works online.

## Source and credits

- The game code in `game` is Valve's, from the [Half-Life SDK](https://github.com/ValveSoftware/halflife). Its [licence](game/LICENSE) allows free distribution only.
- The engine is [Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs) with Team Beef's VR code, from my Counter-Strike VR port.
- The bots come from Ricobot by Wei Mingzhi. Its licence is at the top of `game/ricochet/dlls/bot.cpp`.
- I started this repo from my Steam Frame port of [Team Beef's Lambda1VR](https://github.com/Team-Beef-Studios/Lambda1VR). The Quest project in `Projects`, `java`, `res` and `assets` is still theirs and this build doesn't use it.
