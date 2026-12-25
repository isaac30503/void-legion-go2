#!/usr/bin/env python3
"""
recolor-oreo-cursors.py — Generates recolored Oreo cursor variants from
~/.local/share/icons/oreo_spark_lime_cursors (keeping the original untouched):

  - oreo_wingreen_cursors: Windows green #498205 (for crt-green)
  - oreo_peagreen_cursors: Super Game Bro #B8D432 (for pea-green)

Recolors Xcursor binary files in pure Python (premultiplied BGRA), preserving
hotspots, animation frames, drop shadows, anti-aliasing and symlinks.

  python3 common/xfce/recolor-oreo-cursors.py            generates variants
  python3 common/xfce/recolor-oreo-cursors.py --remove   removes variants
"""

import colorsys
import os
import shutil
import struct
import sys

ICONS_DIR = os.path.expanduser("~/.local/share/icons")
LEGACY_ICONS_DIR = os.path.expanduser("~/.icons")
SRC_NAME = "oreo_spark_lime_cursors"
SRC = os.path.join(ICONS_DIR, SRC_NAME)

# Original Oreo Spark Lime main body: #E7EC00 (v = 236/255)
ORIG_V = 236.0 / 255.0

VARIANTS = [
    ("oreo_wingreen_cursors", "Oreo WinGreen Cursors", (0x49, 0x82, 0x05)),
    ("oreo_peagreen_cursors", "Oreo PeaGreen Cursors", (0xB8, 0xD4, 0x32)),
]


def recolor_xcursor(path: str, target_rgb: tuple[int, int, int]):
    with open(path, "rb") as f:
        buf = bytearray(f.read())

    if len(buf) < 16 or buf[0:4] != b"Xcur":
        return

    _magic, hdr, _ver, ntoc = struct.unpack_from("<4sIII", buf, 0)
    th, ts, tv = colorsys.rgb_to_hsv(
        target_rgb[0] / 255.0, target_rgb[1] / 255.0, target_rgb[2] / 255.0
    )

    for i in range(ntoc):
        ctype, _sub, pos = struct.unpack_from("<III", buf, hdr + i * 12)
        if ctype != 0xFFFD0002:  # XCURSOR_IMAGE_TYPE
            continue
        ch, _ct, _cs, _cv, w, h, _xh, _yh, _delay = struct.unpack_from("<9I", buf, pos)
        pix_off = pos + ch
        n = w * h
        for p in range(n):
            idx = pix_off + p * 4
            b, g, r, a = buf[idx], buf[idx + 1], buf[idx + 2], buf[idx + 3]
            if a == 0:
                continue
            inv_a = 255.0 / a
            ur = min(255.0, r * inv_a) / 255.0
            ug = min(255.0, g * inv_a) / 255.0
            ub = min(255.0, b * inv_a) / 255.0
            h_px, s_px, v_px = colorsys.rgb_to_hsv(ur, ug, ub)

            # Only recolor lime-yellow cursor body; leave neutral shadows/white symbols intact.
            if 0.10 <= h_px <= 0.35 and s_px > 0.20:
                # Smooth blend weight for anti-aliased lime<->white/gray transitions
                w_lime = min(1.0, (s_px - 0.20) / 0.65)
                new_v = v_px * (1.0 - w_lime) + min(1.0, v_px / ORIG_V) * tv * w_lime
                new_s = s_px * ts
                nr, ng, nb = colorsys.hsv_to_rgb(th, new_s, new_v)
                pa = a / 255.0
                buf[idx] = min(a, max(0, int(round(nb * 255.0 * pa))))
                buf[idx + 1] = min(a, max(0, int(round(ng * 255.0 * pa))))
                buf[idx + 2] = min(a, max(0, int(round(nr * 255.0 * pa))))

    with open(path, "wb") as f:
        f.write(buf)


def generate_variant(dir_name: str, display_name: str, target_rgb: tuple[int, int, int]):
    dst = os.path.join(ICONS_DIR, dir_name)
    if os.path.exists(dst):
        shutil.rmtree(dst)
    shutil.copytree(SRC, dst, symlinks=True)

    cursors_dir = os.path.join(dst, "cursors")
    for entry in os.listdir(cursors_dir):
        full = os.path.join(cursors_dir, entry)
        if os.path.isfile(full) and not os.path.islink(full):
            recolor_xcursor(full, target_rgb)

    idx_path = os.path.join(dst, "index.theme")
    with open(idx_path, "w", encoding="utf-8") as f:
        f.write(f"[Icon Theme]\nName={display_name}\nComment=Recolored from {SRC_NAME}\n")

    ct_path = os.path.join(dst, "cursor.theme")
    with open(ct_path, "w", encoding="utf-8") as f:
        f.write(f"[Icon Theme]\nName={display_name}\nInherits={dir_name}\n")

    # Expose in ~/.icons for older libXcursor builds (e.g. Steam Runtime) that
    # do not search ~/.local/share/icons.
    os.makedirs(LEGACY_ICONS_DIR, exist_ok=True)
    legacy_link = os.path.join(LEGACY_ICONS_DIR, dir_name)
    if os.path.islink(legacy_link):
        os.unlink(legacy_link)
    if not os.path.exists(legacy_link):
        os.symlink(dst, legacy_link)

    return dst


def main():
    if "--remove" in sys.argv:
        for dir_name, _, _ in VARIANTS:
            dst = os.path.join(ICONS_DIR, dir_name)
            if os.path.exists(dst):
                shutil.rmtree(dst)
                print(f"Removed {dir_name}.")
            legacy_link = os.path.join(LEGACY_ICONS_DIR, dir_name)
            if os.path.islink(legacy_link):
                os.unlink(legacy_link)
        return 0

    if not os.path.isdir(SRC):
        print(f"Missing base cursor theme: {SRC}", file=sys.stderr)
        return 1

    out = [generate_variant(d, n, rgb) for d, n, rgb in VARIANTS]
    print("Generated:", ", ".join(out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
