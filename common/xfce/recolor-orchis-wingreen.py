#!/usr/bin/env python3
"""
recolor-orchis-wingreen.py — Generates custom Orchis dark-compact accent variants
from ~/.themes/Orchis-Green-Dark-Compact (keeping the original untouched):

  - Orchis-WinGreen-Dark-Compact: Windows green accent #498205 (for crt-green)
  - Orchis-PeaGreen-Dark-Compact: Super Game Bro accent #B8D432 with #214130
    selected foreground for contrast (for pea-green, matching mango focus_color)

  python3 common/xfce/recolor-orchis-wingreen.py            generates variants & links GTK4
  python3 common/xfce/recolor-orchis-wingreen.py --remove   removes variants & restores GTK4 links
"""

import os
import re
import shutil
import sys

THEMES_DIR = os.path.expanduser("~/.themes")
SRC_NAME = "Orchis-Green-Dark-Compact"
SRC = os.path.join(THEMES_DIR, SRC_NAME)
GTK4_CFG = os.path.expanduser("~/.config/gtk-4.0")

SURFACE_REPLS = [
    (re.compile(r"#030303\b", re.I), "#020202"),
    (re.compile(r"#0f0f0f\b", re.I), "#070707"),
    (re.compile(r"15,\s*15,\s*15"), "7, 7, 7"),
    (re.compile(r"#121212\b", re.I), "#0A0A0A"),
    (re.compile(r"18,\s*18,\s*18"), "10, 10, 10"),
    (re.compile(r"#1f1f1f\b", re.I), "#111111"),
    (re.compile(r"31,\s*31,\s*31"), "17, 17, 17"),
]

VARIANTS = [
    {
        "name": "Orchis-WinGreen-Dark-Compact",
        "repls": [
            (re.compile(r"#66bb6a", re.I), "#498205"),
            (re.compile(r"102,\s*187,\s*106"), "73, 130, 5"),
            (re.compile(r"#81c784", re.I), "#5A9E08"),
            (re.compile(r"129,\s*199,\s*132"), "90, 158, 8"),
            (re.compile(r"#4caf50", re.I), "#3B6904"),
            (re.compile(r"76,\s*175,\s*80"), "59, 105, 4"),
        ],
        "selected_fg": None,
    },
    {
        "name": "Orchis-PeaGreen-Dark-Compact",
        "repls": [
            (re.compile(r"#66bb6a", re.I), "#B8D432"),
            (re.compile(r"102,\s*187,\s*106"), "184, 212, 50"),
            (re.compile(r"#81c784", re.I), "#D4F060"),
            (re.compile(r"129,\s*199,\s*132"), "212, 240, 96"),
            (re.compile(r"#4caf50", re.I), "#88A827"),
            (re.compile(r"76,\s*175,\s*80"), "136, 168, 39"),
        ],
        # #B8D432 is bright lime-yellow (~0.58 luma); dark #214130 text keeps ~7.5:1 contrast.
        "selected_fg": "#214130",
    },
]

TARGETS = [
    "gtk-2.0/gtkrc",
    "gtk-3.0/gtk.css",
    "gtk-3.0/gtk-dark.css",
    "gtk-4.0/gtk.css",
    "gtk-4.0/gtk-dark.css",
]

CSS_BLOCK_RE = re.compile(r"\{[^{}]*\}")


def fix_selected_fg(css: str, accent_hex: str, fg_hex: str) -> str:
    css = re.sub(
        r"(@define-color\s+theme_selected_fg_color\s+)white\s*;",
        rf"\g<1>{fg_hex};",
        css,
        flags=re.I,
    )
    accent_re = re.compile(rf"background(?:-color)?\s*:\s*{re.escape(accent_hex)}\b", re.I)
    white_color_re = re.compile(r"(\bcolor\s*:\s*)(?:white|#fff(?:fff)?)\b", re.I)

    def _patch_block(m):
        blk = m.group(0)
        if accent_re.search(blk):
            blk = white_color_re.sub(rf"\g<1>{fg_hex}", blk)
        return blk

    return CSS_BLOCK_RE.sub(_patch_block, css)


def link_gtk4(theme_dir):
    gtk4_src = os.path.join(theme_dir, "gtk-4.0")
    if not os.path.isdir(gtk4_src):
        return
    os.makedirs(GTK4_CFG, exist_ok=True)
    for item in ("gtk.css", "gtk-dark.css", "assets"):
        target = os.path.join(gtk4_src, item)
        link_path = os.path.join(GTK4_CFG, item)
        if not os.path.exists(target):
            continue
        if os.path.islink(link_path) or os.path.isfile(link_path):
            os.unlink(link_path)
        elif os.path.isdir(link_path):
            shutil.rmtree(link_path)
        os.symlink(target, link_path)


def generate_variant(variant):
    dst_name = variant["name"]
    dst = os.path.join(THEMES_DIR, dst_name)
    if os.path.exists(dst):
        shutil.rmtree(dst)
    shutil.copytree(SRC, dst)

    accent_hex = variant["repls"][0][1]
    selected_fg = variant["selected_fg"]

    for rel in TARGETS:
        path = os.path.join(dst, rel)
        if not os.path.exists(path):
            continue
        with open(path, encoding="utf-8") as f:
            txt = f.read()
        new = txt
        for rx, rep in SURFACE_REPLS:
            new = rx.sub(rep, new)
        for rx, rep in variant["repls"]:
            new = rx.sub(rep, new)
        if selected_fg and rel.endswith(".css"):
            new = fix_selected_fg(new, accent_hex, selected_fg)
        if new != txt:
            with open(path, "w", encoding="utf-8") as f:
                f.write(new)

    idx = os.path.join(dst, "index.theme")
    if os.path.exists(idx):
        with open(idx, encoding="utf-8") as f:
            txt = f.read().replace(SRC_NAME, dst_name)
        with open(idx, "w", encoding="utf-8") as f:
            f.write(txt)
    return dst


def main():
    if "--remove" in sys.argv:
        for v in VARIANTS:
            dst = os.path.join(THEMES_DIR, v["name"])
            if os.path.exists(dst):
                shutil.rmtree(dst)
                print(f"Removed {v['name']}.")
        if os.path.isdir(SRC):
            link_gtk4(SRC)
        return 0

    if not os.path.isdir(SRC):
        print(f"Missing base theme: {SRC}", file=sys.stderr)
        return 1

    generated = [generate_variant(v) for v in VARIANTS]
    link_gtk4(generated[0])
    print("Generated:", ", ".join(generated))
    return 0


if __name__ == "__main__":
    sys.exit(main())
