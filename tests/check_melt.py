#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Looks at the pictures tests/melt_test.sh rendered. Exit status: failed checks."""
import sys
from pathlib import Path

from PIL import Image, ImageChops

out = Path(sys.argv[1])
BG = (0x20, 0x30, 0x60)
failed = 0


def check(ok, text):
    global failed
    if not ok:
        failed += 1
        print("FAIL:", text)


def frames(name):
    f = sorted((out / name).glob("*.png"))
    check(len(f) == 50, f"{name}: {len(f)} frames, expected 50")
    return [Image.open(p).convert("RGB") for p in f]


def is_bg(px):
    return all(abs(a - b) < 14 for a, b in zip(px, BG))


def differ(a, b):
    """Share of pixels that differ clearly between two frames."""
    h = ImageChops.difference(a, b).convert("L").point(lambda v: 255 if v > 40 else 0).histogram()
    return h[255] / (a.width * a.height)


f1, f8 = frames("files1"), frames("files8")
if f1 and f8:
    w, h = f1[0].size
    check(not is_bg(f1[0].getpixel((w // 2, h // 2))), "files: no strip in the middle of the frame")
    check(is_bg(f1[0].getpixel((w // 2, 5))), "files: the lower track does not show around the strip")
    for i in (0, 12, 25, 37):  # a file that cannot be read gives a frame of plain (150, 25, 25), shaded a little
        px = f1[i].getpixel((w // 2, h // 2))
        check(not (125 < px[0] < 155 and 14 < px[1] < 32 and 14 < px[2] < 32), f"files: frame {i} shows a missing file")
    check(differ(f1[0], f1[12]) > 0.1, "files: the strip does not scroll")
    worst = max(differ(a, b) for a, b in zip(f1, f8))
    check(worst < 0.001, f"files: 1 and 8 render threads give different pictures ({worst:.4f})")
f = frames("missing")
if f:
    px = f[0].getpixel((f[0].width // 2, f[0].height // 2))
    check(125 < px[0] < 155 and 14 < px[1] < 32 and 14 < px[2] < 32, f"missing file: {px} instead of a red frame")
for name in ("self", "grid", "ends"):
    f = frames(name)
    if f:
        check(differ(f[0], f[30]) > 0.02, f"{name}: nothing moves")
f = frames("ends")
if f:
    w, h = f[0].size
    check(is_bg(f[0].getpixel((w // 2, h // 2))), "ends: the film is already in the middle before its start")
    check(not is_bg(f[25].getpixel((w // 2, h // 2))), "ends: no film in the middle half-way")
    check(is_bg(f[49].getpixel((w // 2, h // 2))), "ends: the film has not left the middle at the end")
# every row Kdenlive shows must be a parameter the plugin has, and the other way round
import re
import xml.etree.ElementTree as ET
in_xml = {e.get("name") for e in ET.parse(sys.argv[2]).getroot().iter("{https://www.kdenlive.org}parameter")}
in_plugin = set(re.findall(r"^    title: (\S+)$", (out / "params.txt").read_text(), re.M))
check(in_xml == in_plugin and len(in_xml) == 23, f"XML and plugin parameters differ: {sorted(in_xml ^ in_plugin)}")
print(failed, "failed")
sys.exit(failed)
