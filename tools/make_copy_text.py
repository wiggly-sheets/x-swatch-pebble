#!/usr/bin/env python3
"""Generate the curved "© PEBBLE 2027" top line for the round dials.

Writes resources/images/copy_260_{BLK,WHT}.png (gabbro) and copy_180_{BLK,WHT}.png
(chalk). The text sits close to the rim, inside the white top wedge between the X arms.
Requires Pillow and macOS Arial Bold.
"""
import math
import os
from PIL import Image, ImageDraw, ImageFont

TEXT = "\u00a9 PEBBLE 2027"
FONT_CANDIDATES = [
    "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
    "/System/Library/Fonts/Supplemental/Arial.ttf",
    "/System/Library/Fonts/Helvetica.ttc",
]
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "resources", "images")


def render(R, colour, out_name):
    N = R * 2
    S = 4
    W = N * S
    cx = cy = W / 2
    r = 0.940 * R * S
    arm = 0.195 * R * S
    margin = 0.032 * R * S
    half = math.radians(32.5) - math.asin((arm + margin) / r)
    arc_avail = 2 * r * half
    font_path = next(p for p in FONT_CANDIDATES if os.path.exists(p))
    size = 0.070 * R * S
    probe = ImageDraw.Draw(Image.new("RGBA", (4, 4)))
    for _ in range(12):
        font = ImageFont.truetype(font_path, max(6, int(round(size))))
        widths = [probe.textlength(ch, font=font) for ch in TEXT]
        spacing = (arc_avail * 0.88 - sum(widths)) / len(widths)
        if spacing >= 0.35 * S:
            break
        size *= 0.93
    spacing = max(spacing, 0.2 * S)
    total = sum(widths) + spacing * len(TEXT)
    pos = -total / 2 + spacing / 2
    rgb = tuple(int(colour[i:i + 2], 16) for i in (1, 3, 5))
    layer = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    pad = int(size * 2)
    for ch, adv in zip(TEXT, widths):
        theta = (pos + adv / 2) / r
        g = Image.new("RGBA", (int(adv) + 2 * pad, int(size) + 2 * pad), (0, 0, 0, 0))
        gd = ImageDraw.Draw(g)
        gd.text((pad, pad), ch, font=font, fill=(rgb[0], rgb[1], rgb[2], 255), anchor="la")
        bbox = g.getbbox()
        if bbox is None:
            pos += adv + spacing
            continue
        g = g.crop(bbox)
        g = g.rotate(-math.degrees(theta), resample=Image.BICUBIC, expand=True)
        x = cx + r * math.sin(theta)
        y = cy - r * math.cos(theta)
        layer.alpha_composite(g, (int(round(x - g.width / 2)), int(round(y - g.height / 2))))
        pos += adv + spacing
    final = layer.resize((N, N), Image.LANCZOS)
    final.save(os.path.join(OUT_DIR, out_name))
    print(out_name, final.size, final.getbbox())


def main():
    for R, tag in ((130, "260"), (90, "180")):
        render(R, "#000000", "copy_%s_BLK.png" % tag)
        render(R, "#FFFFFF", "copy_%s_WHT.png" % tag)


if __name__ == "__main__":
    main()
