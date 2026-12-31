#!/usr/bin/env python3
"""Draw the X Swatch app icon and write the suite-style sizes.

Outputs:
  resources/icons/icon.png       25x25  (menu icon embedded in the watchapp)
  store/icon_144x144.png        144x144 (app store)
  store/icon_80x80.png           80x80  (app store)
Requires Pillow.
"""
from __future__ import annotations

import math
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
PURPLE = (85, 85, 170, 255)
WHITE = (255, 255, 255, 255)
SILVER = (170, 170, 170, 255)
STEEL = (85, 85, 85, 255)


def render(size: int = 144) -> Image.Image:
    scale = 4
    big = size * scale
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    draw.rounded_rectangle([0, 0, big - 1, big - 1], radius=int(big * 30 / 144), fill=PURPLE)

    c = big // 2
    radius = int(big * 56 / 144)
    draw.ellipse([c - radius, c - radius, c + radius, c + radius], fill=WHITE)

    # X = two bars rotated 34 degrees from vertical, clipped flat at 0.75 R.
    x_layer = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    x_draw = ImageDraw.Draw(x_layer)
    hx = 0.23 * radius
    band = 0.75 * radius
    for sign in (1, -1):
        angle = math.radians(34.0) * sign
        ux, uy = math.sin(angle), math.cos(angle)
        px, py = math.cos(angle), -math.sin(angle)
        pts = [
            (c - ux * band + px * hx, c - uy * band + py * hx),
            (c - ux * band - px * hx, c - uy * band - py * hx),
            (c + ux * band - px * hx, c + uy * band - py * hx),
            (c + ux * band + px * hx, c + uy * band + py * hx),
        ]
        x_draw.polygon(pts, fill=PURPLE)
    mask = Image.new("L", (big, big), 0)
    ImageDraw.Draw(mask).ellipse([c - radius, c - radius, c + radius, c + radius], fill=255)
    img.paste(x_layer, (0, 0), Image.composite(x_layer.split()[3], Image.new("L", (big, big), 0), mask))

    # Hands frozen at 10:10.
    stroke = max(2, big * 2 // 144)
    for angle_deg, length, width in ((305, 0.64, 0.085), (60, 0.80, 0.065)):
        hand = Image.new("RGBA", (big, big), (0, 0, 0, 0))
        hd = ImageDraw.Draw(hand)
        ln = int(length * radius)
        wd = max(2, int(width * radius))
        hd.rounded_rectangle(
            [c - wd // 2, c - ln, c + wd // 2, c + int(0.08 * radius)],
            radius=wd // 2, fill=SILVER, outline=STEEL, width=stroke,
        )
        img.alpha_composite(hand.rotate(-angle_deg, center=(c, c), resample=Image.BICUBIC))

    draw = ImageDraw.Draw(img)
    hub = int(0.075 * radius)
    draw.ellipse([c - hub, c - hub, c + hub, c + hub], fill=SILVER, outline=STEEL, width=stroke)

    # Date window at 3 o'clock.
    bx = c + int(0.615 * radius)
    bw, bh = int(0.17 * radius), int(0.13 * radius)
    draw.rounded_rectangle(
        [bx - bw // 2, c - bh // 2, bx + bw // 2, c + bh // 2],
        radius=bh // 4, fill=WHITE, outline=STEEL, width=stroke,
    )
    return img.resize((size, size), Image.LANCZOS)


def main() -> None:
    icon = render(144)
    targets = [
        (ROOT / "resources/icons/icon.png", 25),
        (ROOT / "store/icon_144x144.png", 144),
        (ROOT / "store/icon_80x80.png", 80),
    ]
    for path, size in targets:
        path.parent.mkdir(parents=True, exist_ok=True)
        out = icon if size == 144 else icon.resize((size, size), Image.LANCZOS)
        out.save(path)
        print(f"wrote {path.relative_to(ROOT)} ({size}x{size})")


if __name__ == "__main__":
    main()
