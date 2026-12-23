#!/usr/bin/env python3
"""Turn a run's eye dumps (eye_left.ppm, eye_right.ppm) into PNGs and compare the eyes.

  python3 native/eye_check.py RUN_FOLDER

Prints each eye's size and mean colour, the share of pixels that differ between the eyes, and for
the top, middle and bottom thirds of the image the horizontal shift that best lines the eyes up:
how far left the content sits in the right eye compared with the left. Each eye has its own
off-centre field of view on the Frame, so far content already sits a few hundred pixels apart.
Nearer content should sit further apart than that, never closer.
"""
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageStat


def best_shift(left, right, third, limit=600):
    # Compare a downscaled band (one third of the height, the middle 40% of the width) at each
    # horizontal shift; returns (left x minus right x, mean error)
    w, h = left.size
    scale = 4
    l = left.convert("L").resize((w // scale, h // scale))
    r = right.convert("L").resize((w // scale, h // scale))
    lw, lh = l.size
    band = (3 * lw // 10, third * lh // 3, 7 * lw // 10, (third + 1) * lh // 3)
    lc = l.crop(band)
    best = None
    for dx in range(-limit // scale, limit // scale + 1):
        rc = r.crop((band[0] - dx, band[1], band[2] - dx, band[3]))
        diff = ImageStat.Stat(ImageChops.difference(lc, rc)).mean[0]
        if best is None or diff < best[1]:
            best = (dx * scale, diff)
    return best


def main():
    run = Path(sys.argv[1])
    for left_path in sorted(run.glob("eye_left*.ppm")):
        right_path = run / left_path.name.replace("eye_left", "eye_right")
        left, right = Image.open(left_path).convert("RGB"), Image.open(right_path).convert("RGB")
        for path, img in ((left_path, left), (right_path, right)):
            img.save(path.with_suffix(".png"))
            print(f"{path.with_suffix('.png').name}: {img.size[0]}x{img.size[1]}, mean RGB "
                  f"{[round(c, 1) for c in ImageStat.Stat(img).mean]}")
        diff = ImageChops.difference(left, right).convert("L").point(lambda v: 255 if v > 8 else 0)
        share = ImageStat.Stat(diff).mean[0] / 255
        shifts = ", ".join(f"{name} {dx:+d} px (error {err:.1f})" for name, (dx, err) in
                           zip(("top", "middle", "bottom"), (best_shift(left, right, t) for t in range(3))))
        print(f"{left_path.stem}: {share:.1%} of pixels differ by more than 8/255; "
              f"left minus right: {shifts}")


if __name__ == "__main__":
    main()
