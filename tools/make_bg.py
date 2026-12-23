#!/usr/bin/env python3
"""Convert a background picture into the raw RGB565 image the panel expects.

Output: 480x854 little-endian RGB565 (819840 bytes), aspect-fill ("cover") from the source.
Paste it on the panel as /tuya/data/ui/bg.bin; the app loads it at start and draws it as the
screen background (full opacity in the dark theme, ~15% in the light theme).

usage: make_bg.py INPUT output.bin [--darken 0.82] [--png preview.png]
"""
import argparse
import struct
from PIL import Image

W, H = 480, 854


def fit(im: Image.Image) -> Image.Image:
    im = im.convert("RGB")
    s = max(W / im.width, H / im.height)
    nw, nh = max(W, round(im.width * s)), max(H, round(im.height * s))
    im = im.resize((nw, nh), Image.LANCZOS)
    x = (nw - W) // 2
    y = (nh - H) // 2
    return im.crop((x, y, x + W, y + H))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--darken", type=float, default=1.0, help="multiply RGB by this (e.g. 0.82)")
    ap.add_argument("--png", help="also save the fitted image as PNG (for preview)")
    a = ap.parse_args()
    im = fit(Image.open(a.input))
    px = im.load()
    if a.darken != 1.0:
        k = a.darken
        for y in range(H):
            for x in range(W):
                r, g, b = px[x, y]
                px[x, y] = (int(r * k + 0.5), int(g * k + 0.5), int(b * k + 0.5))
    if a.png:
        im.save(a.png)
    raw = bytearray(W * H * 2)
    off = 0
    for y in range(H):
        for x in range(W):
            r, g, b = px[x, y]
            struct.pack_into("<H", raw, off, ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
            off += 2
    with open(a.output, "wb") as f:
        f.write(raw)
    print(f"{a.output}: {len(raw)} bytes ({W}x{H} RGB565)")


if __name__ == "__main__":
    main()
