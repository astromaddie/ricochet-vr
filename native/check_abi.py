"""Check the package's ELF files against SteamLinuxRuntime_4-arm64: aarch64, nothing newer than glibc 2.39
and GLIBCXX 3.4.33 (SteamOS's host, below the runtime's 2.41), and only libraries the runtime or the package has.

  python3 native/check_abi.py PACKAGE_DIR
"""
import re
import subprocess
import sys
from pathlib import Path

GLIBC_MAX = (2, 39)
GLIBCXX_MAX = (3, 4, 33)
# Libraries the SteamOS host and SteamLinuxRuntime_4-arm64 both have. The OpenXR loader is only in the
# runtime, so lib/host carries a copy, with the libjsoncpp it needs.
RUNTIME = {'libc.so.6', 'libm.so.6', 'libstdc++.so.6', 'libgcc_s.so.1', 'ld-linux-aarch64.so.1', 'libdl.so.2',
           'libpthread.so.0', 'librt.so.1', 'libGL.so.1', 'libGLX.so.0', 'libX11.so.6'}


def version(s):
    return tuple(int(x) for x in s.split('.'))


def main():
    root = Path(sys.argv[1])
    ok = True
    elves = [p for p in root.rglob('*') if p.is_file() and p.read_bytes()[:4] == b'\x7fELF']
    own = {p.name for p in elves}
    for p in elves:
        header = subprocess.run(['readelf', '-h', str(p)], capture_output=True, text=True).stdout
        if 'AArch64' not in header:
            print(f'{p}: not AArch64'); ok = False
        dyn = subprocess.run(['readelf', '-d', str(p)], capture_output=True, text=True).stdout
        needed = re.findall(r'\(NEEDED\).*\[(.+?)\]', dyn)
        for n in needed:
            if n not in RUNTIME and n not in own:
                print(f'{p.name}: needs {n}, which neither the runtime nor the package has'); ok = False
        syms = subprocess.run(['objdump', '-T', str(p)], capture_output=True, text=True).stdout
        glibc = max((version(v) for v in re.findall(r'GLIBC_([0-9.]+)', syms)), default=(0,))
        glibcxx = max((version(v) for v in re.findall(r'GLIBCXX_([0-9.]+)', syms)), default=(0,))
        if glibc > GLIBC_MAX:
            print(f'{p.name}: needs GLIBC_{".".join(map(str, glibc))}'); ok = False
        if glibcxx > GLIBCXX_MAX:
            print(f'{p.name}: needs GLIBCXX_{".".join(map(str, glibcxx))}'); ok = False
        print(f'{p.relative_to(root)}: GLIBC_{".".join(map(str, glibc))} GLIBCXX_{".".join(map(str, glibcxx))} '
              f'needs {" ".join(needed)}')
    print('ABI check ok' if ok else 'ABI check FAILED')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
