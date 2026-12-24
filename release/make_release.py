#!/usr/bin/env python3
"""Make the release ZIP: release/make_release.py VERSION PACKAGE OUT

PACKAGE is what native/build.sh made. OUT gets the ZIP and SHA256SUMS.
"""
import hashlib
from pathlib import Path
import sys
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

HERE = Path(__file__).resolve().parent
PROGRAM = {"launch.py", "launch.sh", "ricochetvr", "extras-engine.pk3", "LICENSE", "THIRD-PARTY.md",
           "game/client_arm64.so", "game/menu_arm64.so", "game/ricochet_arm64.so", "lib/libSDL2-2.0.so.0",
           "lib/libxash.so", "lib/libref_gl.so", "lib/filesystem_stdio.so", "lib/host/libjsoncpp.so.25",
           "lib/host/libopenxr_loader.so.1", "steam-helper/steam-helper", "steam-helper/steam_helper.py"}
EXECUTABLE = (".sh", ".py", "ricochetvr", "steam-helper")


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    version, package, out = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
    files = {path.relative_to(package).as_posix() for path in package.rglob("*") if path.is_file()}
    files.discard("SHA256SUMS")
    extra = {name for name in files - PROGRAM if not name.startswith("licenses/")}
    if extra or PROGRAM - files:
        sys.exit(f"Not a clean package. Extra: {sorted(extra)}. Missing: {sorted(PROGRAM - files)}.")
    name = f"RicochetVR-v{version}-SteamFrame"
    contents = {file: (HERE / file).read_bytes() for file in ("install-ricochetvr.sh", "install.py", "steam.py")}
    contents["README.md"] = (HERE.parent / "README.md").read_bytes()
    contents.update({"package/" + file: (package / file).read_bytes() for file in sorted(files)})
    listing = "".join(f"{hashlib.sha256(data).hexdigest()}  {file}\n" for file, data in contents.items())
    contents["files.sha256"] = listing.encode()
    out.mkdir(parents=True, exist_ok=True)
    target = out / (name + "-install.zip")
    with ZipFile(target, "w") as archive:
        for file, data in contents.items():
            item = ZipInfo(f"{name}/{file}")
            item.create_system = 3
            item.external_attr = (0o100755 if file.endswith(EXECUTABLE) else 0o100644) << 16
            archive.writestr(item, data, compress_type=ZIP_DEFLATED)
    sha = hashlib.sha256(target.read_bytes()).hexdigest()
    (out / "SHA256SUMS").write_bytes(f"{sha}  {target.name}\n".encode())
    print(target, sha)


if __name__ == "__main__":
    main()
