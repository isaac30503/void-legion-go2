#!/usr/bin/env python3
"""Recolor /usr/share/backgrounds/xfce/* into themed wallpaper sets.

Generates vector SVGs (keeping them vector) and JPEG without touching the
system package's files in /usr/share/backgrounds/xfce/:
  - pea-green -> ~/.local/share/backgrounds/xfce-terminal/ (Super Game Bro)
  - crt-green -> ~/.local/share/backgrounds/xfce-crt/      (CRT phosphor + WinGreen #498205)

Also fixes the upstream +3.375 px offset in xfce-light.svg that exposed thin
straight lines along the top and left edges.

Usage:
  python3 common/xfce/recolor-xfce-backgrounds.py                  # generate all themes
  python3 common/xfce/recolor-xfce-backgrounds.py --theme crt-green
"""

import argparse
import colorsys
import glob
import math
import os
import re
from PIL import Image

SRC_DIR = "/usr/share/backgrounds/xfce"

THEMES = {
    "pea-green": {
        "dst": os.path.expanduser("~/.local/share/backgrounds/xfce-terminal"),
        "cool": [
            (0.00, "#071A10"),
            (0.10, "#0D2A1A"),
            (0.22, "#214130"),
            (0.34, "#2E5B38"),
            (0.45, "#396840"),
            (0.56, "#468050"),
            (0.68, "#5A9030"),
            (0.78, "#88A827"),
            (0.89, "#B8D432"),
            (1.00, "#D4F060"),
        ],
        "warm": [
            (0.00, "#071A10"),
            (0.10, "#0D2A1A"),
            (0.22, "#214130"),
            (0.34, "#345929"),
            (0.45, "#4A7828"),
            (0.56, "#648820"),
            (0.68, "#7AAE20"),
            (0.78, "#9CB827"),
            (0.89, "#B8D432"),
            (1.00, "#D4F060"),
        ],
    },
    "crt-green": {
        "dst": os.path.expanduser("~/.local/share/backgrounds/xfce-crt"),
        "cool": [
            (0.00, "#050C05"),
            (0.12, "#0B170B"),
            (0.24, "#102010"),
            (0.36, "#1E3812"),
            (0.48, "#2E520A"),
            (0.58, "#3B6904"),
            (0.68, "#498205"),
            (0.79, "#6FA818"),
            (0.90, "#B4DE54"),
            (1.00, "#F4FFD1"),
        ],
        "warm": [
            (0.00, "#050C05"),
            (0.12, "#0B170B"),
            (0.24, "#102010"),
            (0.36, "#213B0C"),
            (0.48, "#355E06"),
            (0.58, "#498205"),
            (0.68, "#5A9E08"),
            (0.79, "#88A827"),
            (0.90, "#C0E86A"),
            (1.00, "#F4FFD1"),
        ],
    },
}

HEX_RE = re.compile(r"(?<![a-zA-Z0-9_-])(#(?:[0-9a-fA-F]{6}|[0-9a-fA-F]{3}))(?![0-9a-fA-F])")
NAMED_WHITE_RE = re.compile(r"((?:fill|stroke|stop-color)\s*[:=]\s*\"?)white\b", re.IGNORECASE)


def hex_to_rgb(h: str):
    h = h.lstrip("#")
    if len(h) == 3:
        h = "".join(c * 2 for c in h)
    return int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)


def rgb_to_hex(r: int, g: int, b: int) -> str:
    return f"#{r:02x}{g:02x}{b:02x}"


def srgb_to_linear(c: float) -> float:
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def linear_to_srgb(c: float) -> float:
    c = max(0.0, min(1.0, c))
    return 12.92 * c if c <= 0.0031308 else 1.055 * (c ** (1.0 / 2.4)) - 0.055


def perceptual_luma(r: int, g: int, b: int) -> float:
    rl, gl, bl = srgb_to_linear(r / 255.0), srgb_to_linear(g / 255.0), srgb_to_linear(b / 255.0)
    y = 0.2126 * rl + 0.7152 * gl + 0.0722 * bl
    lstar = 903.3 * y if y <= 0.008856 else 116.0 * (y ** (1.0 / 3.0)) - 16.0
    return max(0.0, min(1.0, lstar / 100.0))


def sample_ramp(stops, t: float):
    t = max(0.0, min(1.0, t))
    for i in range(len(stops) - 1):
        t0, c0 = stops[i]
        t1, c1 = stops[i + 1]
        if t0 <= t <= t1:
            f = (t - t0) / (t1 - t0) if t1 > t0 else 0.0
            r0, g0, b0 = hex_to_rgb(c0)
            r1, g1, b1 = hex_to_rgb(c1)
            rl = srgb_to_linear(r0 / 255.0) * (1 - f) + srgb_to_linear(r1 / 255.0) * f
            gl = srgb_to_linear(g0 / 255.0) * (1 - f) + srgb_to_linear(g1 / 255.0) * f
            bl = srgb_to_linear(b0 / 255.0) * (1 - f) + srgb_to_linear(b1 / 255.0) * f
            return (
                int(round(linear_to_srgb(rl) * 255)),
                int(round(linear_to_srgb(gl) * 255)),
                int(round(linear_to_srgb(bl) * 255)),
            )
    return hex_to_rgb(stops[-1][1])


def map_rgb(r: int, g: int, b: int, cool_stops, warm_stops):
    t = perceptual_luma(r, g, b)
    h, s, _ = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
    hue_warm = 0.5 + 0.5 * math.cos(2.0 * math.pi * (h - 0.16))
    warmth = 0.5 * (1.0 - s) + hue_warm * s

    rc, gc, bc = sample_ramp(cool_stops, t)
    rw, gw, bw = sample_ramp(warm_stops, t)
    return (
        int(round(rc * (1.0 - warmth) + rw * warmth)),
        int(round(gc * (1.0 - warmth) + gw * warmth)),
        int(round(bc * (1.0 - warmth) + bw * warmth)),
    )


def recolor_svg(src: str, dst: str, cool_stops, warm_stops):
    with open(src, "r", encoding="utf-8", errors="ignore") as f:
        data = f.read()

    data = HEX_RE.sub(
        lambda m: rgb_to_hex(*map_rgb(*hex_to_rgb(m.group(1)), cool_stops, warm_stops)),
        data,
    )
    white_mapped = rgb_to_hex(*map_rgb(255, 255, 255, cool_stops, warm_stops))
    data = NAMED_WHITE_RE.sub(rf"\g<1>{white_mapped}", data)

    if os.path.basename(src) == "xfce-light.svg":
        data = data.replace(
            '<g clip-path="url(#clip0_201_2)">',
            '<g clip-path="url(#clip0_201_2)"><g transform="translate(-4 -4) scale(1.001)">',
            1,
        )
        data = data.replace("</g>\n<defs>", "</g>\n</g>\n<defs>", 1)

    with open(dst, "w", encoding="utf-8") as f:
        f.write(data)


def recolor_jpg(src: str, dst: str, cool_stops):
    img = Image.open(src).convert("RGB")
    lut_r, lut_g, lut_b = [], [], []
    for i in range(256):
        r, g, b = sample_ramp(cool_stops, perceptual_luma(i, i, i))
        lut_r.append(r)
        lut_g.append(g)
        lut_b.append(b)

    gray = img.convert("L")
    out = Image.merge("RGB", (gray.point(lut_r), gray.point(lut_g), gray.point(lut_b)))
    out.save(dst, "JPEG", quality=94, optimize=True, progressive=True)


def generate_theme(name: str):
    spec = THEMES[name]
    dst_dir = spec["dst"]
    os.makedirs(dst_dir, exist_ok=True)
    for src in sorted(glob.glob(os.path.join(SRC_DIR, "*"))):
        dst = os.path.join(dst_dir, os.path.basename(src))
        if src.endswith(".svg"):
            recolor_svg(src, dst, spec["cool"], spec["warm"])
        elif src.endswith(".jpg"):
            recolor_jpg(src, dst, spec["cool"])


def main():
    ap = argparse.ArgumentParser(description="Recolor Xfce backgrounds for desktop themes.")
    ap.add_argument("--theme", choices=sorted(THEMES.keys()), help="Generate only one theme.")
    args = ap.parse_args()
    targets = [args.theme] if args.theme else list(THEMES.keys())
    for name in targets:
        generate_theme(name)


if __name__ == "__main__":
    main()
