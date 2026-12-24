# Third-party code

| Part | Version | Licence | Where it comes from |
| --- | --- | --- | --- |
| Half-Life SDK and Ricochet source | b1b5cf5 | Half-Life 1 SDK licence (`game/LICENSE`), free distribution only | [ValveSoftware/halflife](https://github.com/ValveSoftware/halflife) |
| Xash3D FWGS with Team Beef's VR code | 50a5e77d | GPLv3 | [Team-Beef-Studios/xash3d-fwgs](https://github.com/Team-Beef-Studios/xash3d-fwgs) |
| `cl_steam.c` in `engine.patch` | based on Xash3D FWGS's | GPLv3 | Alibek Omarov and SNMetamorph |
| mainui_cpp | cf2714b7 | GPLv2 or later | [Team-Beef-Studios/mainui_cpp](https://github.com/Team-Beef-Studios/mainui_cpp) |
| MiniUTL, inside mainui_cpp | 66bb8ce | BSD 3-clause | [FWGS/MiniUTL](https://github.com/FWGS/MiniUTL) |
| SDL | 2.32.2 | zlib | [libsdl-org/SDL](https://github.com/libsdl-org/SDL) |
| Ricobot, the basis for the bots | 2004 | BSD 3-clause, below | Wei Mingzhi |

The engine's own submodules bring in Opus, Ogg, Vorbis, Opusfile, bzip2, libbacktrace, MultiEmulator and xash-extras. The fonts in xash-extras keep their licences beside them in `extras-engine.pk3`. The package also has the OpenXR loader and JsonCpp from Ubuntu 24.04. `package.sh` puts all of these licences in the package's `licenses` folder.

`libsteam_api.so` isn't in the repo or the package. The Steam helper loads the copy that comes with SteamVR.

## Ricobot

```text
Ricobot (C) Copyright 2004, Wei Mingzhi
All rights reserved.

Redistribution and use in source and binary forms with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice,
this list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
this list of conditions and the following disclaimer in the documentation
and/or other materials provided with the distribution.

3. Neither the name of this project nor the names of its contributors may be
used to endorse or promote products derived from this software without
specific prior written permission.

THIS SOFTWARE IS PROVIDED BY WEI MINGZHI "AS IS" AND ANY EXPRESS OR IMPLIED
WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
EVENT SHALL THE CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
