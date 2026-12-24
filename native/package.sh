#!/bin/sh
# Put a build together as the Frame package: native/package.sh BUILD_DIR PACKAGE_DIR (build.sh runs this)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
build=$1
out=$2
: "${FRAME_SYSROOT:?}"
libs="$FRAME_SYSROOT/usr/lib/aarch64-linux-gnu"

rm -rf "$out.new"
mkdir -p "$out.new/lib/host" "$out.new/game" "$out.new/steam-helper"
find_one() {
    found=$(find "$1" -name "$2" -type f | head -n 1)
    [ -n "$found" ] || { echo "$2 isn't in $1" >&2; exit 1; }
    printf '%s\n' "$found"
}
engine="$build/engine-install"
game="$build/game"
cp "$(find_one "$engine" xash3d)" "$out.new/ricochetvr"
for name in libxash.so libref_gl.so filesystem_stdio.so; do
    cp "$(find_one "$engine" "$name")" "$out.new/lib/$name"
done
cp "$(find_one "$engine" extras.pk3)" "$out.new/extras-engine.pk3"
for name in client_arm64.so menu_arm64.so ricochet_arm64.so; do
    cp "$(find_one "$game" "$name")" "$out.new/game/$name"
done
cp -L "$build/sdl-install/lib/libSDL2-2.0.so.0" "$out.new/lib/"
aarch64-linux-gnu-strip --strip-unneeded "$out.new/ricochetvr" "$out.new"/lib/*.so* "$out.new"/game/*.so
cp -L "$libs/libopenxr_loader.so.1" "$libs"/libjsoncpp.so.25 "$out.new/lib/host/"
cp "$here/launch.py" "$here/launch.sh" "$here/../LICENSE" "$here/../THIRD-PARTY.md" "$out.new/"
# Licences of everything in the package
third="$here/../3rdparty"
xash="$third/xash3d-fwgs/3rdparty"
mkdir "$out.new/licenses"
cp "$here/../game/LICENSE" "$out.new/licenses/Half-Life-SDK.txt"
cp "$third/mainui_cpp/miniutl/LICENSE" "$out.new/licenses/MiniUTL.txt"
cp "$third/SDL/LICENSE.txt" "$out.new/licenses/SDL.txt"
cp "$xash/opus/opus/COPYING" "$out.new/licenses/Opus.txt"
cp "$xash/opusfile/opusfile/COPYING" "$out.new/licenses/Opusfile.txt"
cp "$xash/libogg/libogg/COPYING" "$out.new/licenses/Ogg.txt"
cp "$xash/vorbis/vorbis-src/COPYING" "$out.new/licenses/Vorbis.txt"
cp "$xash/bzip2/bzip2/COPYING" "$out.new/licenses/bzip2.txt"
cp "$xash/libbacktrace/libbacktrace/LICENSE" "$out.new/licenses/libbacktrace.txt"
cp "$xash/MultiEmulator/LICENSE" "$out.new/licenses/MultiEmulator.txt"
cp "$FRAME_SYSROOT/usr/share/doc/libopenxr-loader1/copyright" "$out.new/licenses/OpenXR-loader.txt"
cp "$FRAME_SYSROOT/usr/share/doc/libjsoncpp25/copyright" "$out.new/licenses/JsonCpp.txt"
cp "$build/steam-helper" "$here/../steam-helper/steam_helper.py" "$out.new/steam-helper/"
chmod +x "$out.new/launch.sh" "$out.new/launch.py" "$out.new/ricochetvr"
[ ! -d "$out" ] || rm -rf "$out"
mv "$out.new" "$out"
