"""Fetch the arm64 libraries and headers the Frame build links against (run on Linux; WSL is enough).

  python3 native/sysroot_arm64.py [DIR]     # default ~/build/ricochet-vr/sysroot

Every package comes from Ubuntu 24.04's arm64 archive and is checked against the SHA-256 in Ubuntu's signed
package index. Ubuntu 24.04 has glibc 2.39, the same as SteamOS's host. The game links against X11, GL and the
OpenXR loader. SDL2 is built from 3rdparty/SDL and opens X11 and PulseAudio at run time, so it only needs headers.
"""
import hashlib
import lzma
import os
import shutil
import subprocess
import sys
import urllib.request
from pathlib import Path

PORTS = 'http://ports.ubuntu.com/ubuntu-ports'
SUITES = [('noble-updates', 'main'), ('noble-updates', 'universe'), ('noble', 'main'), ('noble', 'universe')]
PACKAGES = [
    # X11 and GLX (libglvnd)
    'libx11-6', 'libx11-dev', 'x11proto-dev', 'libxcb1', 'libxcb1-dev', 'libxau6', 'libxau-dev', 'libxdmcp6',
    'libxdmcp-dev', 'libgl1', 'libgl-dev', 'libglx0', 'libglx-dev', 'libglvnd0', 'libegl-dev', 'libegl1',
    # OpenXR loader and its JSON library
    'libopenxr-loader1', 'libjsoncpp25',
    # Headers for SDL's X11 and PulseAudio backends
    'libxext6', 'libxext-dev', 'libxrandr2', 'libxrandr-dev', 'libxrender1', 'libxrender-dev', 'libxfixes3',
    'libxfixes-dev', 'libxi6', 'libxi-dev', 'libpulse0', 'libpulse-dev',
]


def fetch(url, to):
    if not to.exists():
        to.parent.mkdir(parents=True, exist_ok=True)
        print('fetch', url, flush=True)
        with urllib.request.urlopen(url) as r, open(to.with_suffix('.part'), 'wb') as f:
            shutil.copyfileobj(r, f)
        to.with_suffix('.part').rename(to)
    return to


def index(cache, suite, component):
    text = lzma.decompress(fetch(f'{PORTS}/dists/{suite}/{component}/binary-arm64/Packages.xz',
                                 cache / f'Packages-{suite}-{component}.xz').read_bytes()).decode('utf-8', 'replace')
    out = {}
    for block in text.split('\n\n'):
        fields = dict(l.split(': ', 1) for l in block.splitlines() if ': ' in l and not l.startswith(' '))
        if 'Package' in fields:
            out.setdefault(fields['Package'], []).append(fields)
    return out


def newer(a, b):
    return subprocess.run(['dpkg', '--compare-versions', a['Version'], 'gt', b['Version']]).returncode == 0


def relink(root):
    """Absolute links (libfoo.so -> /lib/aarch64-linux-gnu/libfoo.so.1) point into the sysroot."""
    for path in root.rglob('*'):
        if path.is_symlink():
            target = os.readlink(path)
            if target.startswith('/'):
                path.unlink()
                path.symlink_to(os.path.relpath(root / target.lstrip('/'), path.parent))


def main():
    root = Path(sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser('~/build/ricochet-vr/sysroot'))
    cache = root.parent / 'sysroot-cache'
    if root.exists():
        shutil.rmtree(root)
    root.mkdir(parents=True)
    found = {}
    for suite, component in SUITES:
        for name, entries in index(cache, suite, component).items():
            if name in PACKAGES:
                found.setdefault(name, []).extend(entries)
    manifest = []
    for name in PACKAGES:
        if name not in found:
            sys.exit(f'{name} is in no index')
        best = found[name][0]
        for e in found[name][1:]:
            if newer(e, best):
                best = e
        deb = fetch(f'{PORTS}/{best["Filename"]}', cache / Path(best['Filename']).name)
        digest = hashlib.sha256(deb.read_bytes()).hexdigest()
        if digest != best['SHA256']:
            deb.unlink()
            sys.exit(f'{deb.name}: SHA-256 differs from the index')
        subprocess.run(['dpkg-deb', '-x', str(deb), str(root)], check=True)
        manifest.append(f'{name} {best["Version"]} {digest}')
        print(name, best['Version'])
    relink(root)
    # The loader's -dev package would bring its own headers; the engine has newer ones, so only the link name is needed
    (root / 'usr/lib/aarch64-linux-gnu/libopenxr_loader.so').symlink_to('libopenxr_loader.so.1')
    (root / 'MANIFEST').write_text('\n'.join(manifest) + '\n')


if __name__ == '__main__':
    main()
