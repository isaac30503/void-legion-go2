#!/usr/bin/env python3
"""
recolor-orchis-wingreen.py — Generates ~/.themes/Orchis-WinGreen-Dark-Compact from
~/.themes/Orchis-Green-Dark-Compact, replacing the default #66BB6A accent with the
Windows 10/11 official green accent (#498205, rgb(73, 130, 5)), and links GTK4.

  python3 common/xfce/recolor-orchis-wingreen.py            generates & links GTK4
  python3 common/xfce/recolor-orchis-wingreen.py --remove   removes & restores GTK4 links
"""

import os
import re
import shutil
import sys

THEMES_DIR = os.path.expanduser("~/.themes")
SRC_NAME = "Orchis-Green-Dark-Compact"
DST_NAME = "Orchis-WinGreen-Dark-Compact"
SRC = os.path.join(THEMES_DIR, SRC_NAME)
DST = os.path.join(THEMES_DIR, DST_NAME)
GTK4_CFG = os.path.expanduser("~/.config/gtk-4.0")

REPLS = [
    (re.compile(r"#66bb6a", re.I), "#498205"),
    (re.compile(r"102,\s*187,\s*106"), "73, 130, 5"),
    (re.compile(r"#81c784", re.I), "#5A9E08"),
    (re.compile(r"129,\s*199,\s*132"), "90, 158, 8"),
    (re.compile(r"#4caf50", re.I), "#3B6904"),
    (re.compile(r"76,\s*175,\s*80"), "59, 105, 4"),
]

TARGETS = [
    "gtk-2.0/gtkrc",
    "gtk-3.0/gtk.css",
    "gtk-3.0/gtk-dark.css",
    "gtk-4.0/gtk.css",
    "gtk-4.0/gtk-dark.css",
]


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


def main():
    if "--remove" in sys.argv:
        if os.path.exists(DST):
            shutil.rmtree(DST)
        if os.path.isdir(SRC):
            link_gtk4(SRC)
        print(f"Removed {DST_NAME}.")
        return 0

    if not os.path.isdir(SRC):
        print(f"Missing base theme: {SRC}", file=sys.stderr)
        return 1

    if os.path.exists(DST):
        shutil.rmtree(DST)
    shutil.copytree(SRC, DST)

    for rel in TARGETS:
        path = os.path.join(DST, rel)
        if not os.path.exists(path):
            continue
        with open(path, encoding="utf-8") as f:
            txt = f.read()
        new = txt
        for rx, rep in REPLS:
            new = rx.sub(rep, new)
        if new != txt:
            with open(path, "w", encoding="utf-8") as f:
                f.write(new)

    idx = os.path.join(DST, "index.theme")
    if os.path.exists(idx):
        with open(idx, encoding="utf-8") as f:
            txt = f.read().replace(SRC_NAME, DST_NAME)
        with open(idx, "w", encoding="utf-8") as f:
            f.write(txt)

    link_gtk4(DST)
    print(f"Generated {DST} and linked {GTK4_CFG}.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
