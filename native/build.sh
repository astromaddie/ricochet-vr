#!/bin/sh
# Build the Frame package: native/build.sh [build dir] [sysroot]
# Needs Ubuntu 24.04 (WSL is enough) with gcc-aarch64-linux-gnu, g++-aarch64-linux-gnu, cmake, ninja, python3,
# rsync, the submodules checked out, and the sysroot from native/sysroot_arm64.py.
# The sources are copied to the build folder first: waf writes beside its sources, and WSL is slow on /mnt.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
top=$(dirname "$here")
build=$(realpath -m "${1:-$HOME/build/ricochet-vr/frame}")
export FRAME_SYSROOT="$(realpath -m "${2:-$HOME/build/ricochet-vr/sysroot}")"
jobs=${JOBS:-8}
# pkg-config must only see the ARM64 packages
export PKG_CONFIG_LIBDIR="$FRAME_SYSROOT/usr/lib/aarch64-linux-gnu/pkgconfig" PKG_CONFIG_SYSROOT_DIR="$FRAME_SYSROOT"
libs=$FRAME_SYSROOT/usr/lib/aarch64-linux-gnu
[ -d "$libs" ] || { echo "run native/sysroot_arm64.py first" >&2; exit 1; }

src=$build/src
# Asserts name their source file, so leave the build folder out of it
map="-ffile-prefix-map=$src/="
package=$build/package
mkdir -p "$src"
cd "$build"
rsync -a --delete --exclude .git --include /game --include /3rdparty --include /steam-helper --exclude '/*' --exclude '/3rdparty/xash3d-fwgs/build*' \
  --exclude '.lock-waf*' --exclude '.waf3-*' --exclude __pycache__ "$top/" "$src/"
for p in "$here"/patches/*.patch; do
  [ -f "$p" ] || continue
  patch -d "$src" -p1 --no-backup-if-mismatch < "$p"
done

export CFLAGS="$map" CXXFLAGS="$map"

# SDL2 with X11 and PulseAudio only; the engine makes a small hidden GLX window with it
cmake -S "$src/3rdparty/SDL" -B "$build/sdl" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$here/frame-toolchain.cmake" -DCMAKE_INSTALL_PREFIX="$build/sdl-install" -DCMAKE_INSTALL_LIBDIR=lib \
  -DSDL_STATIC=OFF -DSDL_TEST=OFF -DSDL_WAYLAND=OFF -DSDL_KMSDRM=OFF -DSDL_ALSA=OFF -DSDL_PIPEWIRE=OFF -DSDL_JACK=OFF \
  -DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_OSS=OFF -DSDL_SNDIO=OFF -DSDL_VULKAN=OFF -DSDL_OPENGLES=OFF -DSDL_JOYSTICK=ON -DSDL_HIDAPI=OFF -DSDL_X11_XCURSOR=OFF \
  -DSDL_X11_XSCRNSAVER=OFF -DSDL_LIBSAMPLERATE=OFF -DSDL_PULSEAUDIO=ON -DSDL_X11=ON > "$build/sdl-configure.log"
grep -E 'SDL_(X11|PULSEAUDIO|OPENGL) ' "$build/sdl-configure.log" || true
cmake --build "$build/sdl" -j"$jobs"
cmake --install "$build/sdl" > /dev/null

# The engine, with its own waf build
flags="$map -isystem $FRAME_SYSROOT/usr/include -isystem $FRAME_SYSROOT/usr/include/aarch64-linux-gnu"
link="-L$libs -Wl,-rpath-link,$libs -Wl,--allow-shlib-undefined"
(
  cd "$src/3rdparty/xash3d-fwgs"
  export CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ AR=aarch64-linux-gnu-ar STRIP=aarch64-linux-gnu-strip
  export CFLAGS="$flags" CXXFLAGS="$flags" LINKFLAGS="$link"
  python3 ./waf configure -o "$build/engine" -T release --enable-poly-opt --enable-lto --enable-bundled-deps \
    --disable-soft --disable-vgui --disable-werror --enable-stbtt --enable-steam-frame --sdl2="$build/sdl-install"
  python3 ./waf build -j"$jobs"
  rm -rf "$build/engine-install"
  python3 ./waf install --strip --destdir="$build/engine-install"
)

# The game's client and server, and the menu
cmake -S "$src/game" -B "$build/game" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$here/frame-toolchain.cmake" -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build "$build/game" -j"$jobs"

# Steam sign-in and server lists. A program of its own, because Valve's library isn't GPL
aarch64-linux-gnu-gcc $flags -O2 -Wall -s "$src/steam-helper/steam_helper.c" -o "$build/steam-helper" $link -ldl

sh "$here/package.sh" "$build" "$package"
python3 "$here/check_abi.py" "$package"
