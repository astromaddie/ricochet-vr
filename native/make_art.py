#!/usr/bin/env python3
"""Library pictures for the Frame's Steam entry: make_art.py FOLDER OUT

FOLDER is Steam's own art for the Ricochet you own, appcache/librarycache/60 in the Steam folder. OUT gets
header.jpg, capsule.jpg and hero.jpg from there, and icon.png with the R of the logo over the ring on the
capsule (256x256 and under 30 KB, or SteamVR shows a grey box). frame.sh takes OUT as FRAME_ART. Don't commit
the pictures.
"""
from pathlib import Path
import shutil
import sys

from PIL import Image

source, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
for name, original in {"header": "header.jpg", "capsule": "library_600x900.jpg", "hero": "library_hero.jpg"}.items():
    shutil.copyfile(next(source.rglob(original)), out / f"{name}.jpg")

capsule = Image.open(out / "capsule.jpg").convert("RGBA")
w, h = capsule.size
icon = capsule.crop((w * 2 // 5, h * 3 // 5, w, h * 3 // 5 + w * 3 // 5)).resize((256, 256), Image.LANCZOS)
logo = Image.open(next(source.rglob("logo.png"))).convert("RGBA")
w, h = logo.size
letter = logo.crop((w * 3 // 100, h * 30 // 100, w * 175 // 1000, h * 70 // 100))
letter = letter.resize((210, 210 * letter.height // letter.width), Image.LANCZOS)
icon.alpha_composite(letter, (20, (256 - letter.height) // 2))
for colours in (128, 96, 64, 48):
    icon.quantize(colours).save(out / "icon.png", optimize=True)
    size = (out / "icon.png").stat().st_size
    if size <= 30000:
        break
print(f"{out / 'icon.png'}: {colours} colours, {size} bytes")
