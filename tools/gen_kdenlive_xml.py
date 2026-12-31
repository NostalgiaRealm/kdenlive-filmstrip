#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Writes the Kdenlive descriptions (XML) for the film strip plugin.

    gen_kdenlive_xml.py <output dir> <kdenlive-cube3d/tools>

creates <output dir>/effects/*.xml. Parameter names and ranges must match
src/filmstrip.c. The row helpers, and the notes on how Kdenlive orders and
keyframes the rows, are in the 3D Cube generator.
"""
import sys
from pathlib import Path

sys.path.insert(0, sys.argv[2])
from gen_kdenlive_xml import AUTHOR, EFFECT_FILES, number, param, plist  # noqa: E402

GRIDS = [(3, 2), (4, 3)]

DESC = ("Shows several clips as a strip of film in 3D, with sprocket holes, that scrolls past. Set how many clips "
        "the strip holds and how fast it runs. The clips are files of your choice or the cells of this clip read "
        "as a grid; with no file set every frame shows this clip. The area around the strip is transparent.")


def anim(name, label, comment, value, lo, hi, suffix, first=False):
    return number(name, label, comment, value, lo, hi, suffix, True, False, first=first, wide=True)


def effect_xml():
    p = [
        param("constant", "count", "Clips in the strip",
              "How many clips the strip holds. With fewer files or grid cells than this, they are used again in "
              "the same order.", default=6, min=1, max=24, decimals=0),
        plist("source", "Clips come from", 0,
              [(0, "Files (this clip if none)")] + [(i + 1, f"This clip as a {c} x {r} grid") for i, (c, r) in enumerate(GRIDS)],
              "Files are chosen further down. For a grid, make a sequence, put the clips on separate tracks, give "
              "each the helper effect '3D Film Strip: grid cell' with a different cell, use that sequence as a clip "
              "and put this effect on it. Cells are counted left to right, top row first."),
        param("constant", "speed", "Speed (clips per second)",
              "How many clips pass the middle each second, without any keyframes; 0.5 is one clip every two "
              "seconds. Negative runs the other way. Added to Scroll; counted from the start of the clip's source.",
              default=0.5, min=-20, max=20, decimals=2, compact=1),
        param("bool", "repeat", "Endless strip",
              "After the last clip the first one follows again. Off: the film has a beginning and an end; keyframe "
              "Scroll from below 0 to above the number of clips to let it pass completely.", default=1),
        param("fixedcolor", "film_color", "Film colour", default="0x121212ff"),
    ]
    p += [param("url", name, f"File {i + 1}",
                "A video or image file (not a project file). It runs on the clip's own time and loops. No sound.")
          for i, name in enumerate(EFFECT_FILES)]
    p += [
        plist("quality", "Quality", 1, [(0, "Draft (fastest)"), (1, "Good"), (2, "Best")]),
        param("animated", "scroll", "Scroll",
              "Which clip is in the middle: 0 is the first, 1 the second, 1.5 halfway between the second and the "
              "third. Keyframe it for your own pace (set Speed to 0), or leave it and use Speed.",
              default=0, min=-1000, max=1000, decimals=2, compact=1, notintimeline=1),
        anim("rot_y", "Rotate Y (turn)", "Degrees. Positive brings the left end of the strip towards you.",
             35, -3600, 3600, "°", first=True),
        anim("rot_x", "Rotate X (tip)", "Degrees. Positive tips the top edge towards you.", 0, -3600, 3600, "°"),
        anim("rot_z", "Rotate Z (roll)", "Degrees, clockwise.", -8, -3600, 3600, "°"),
        anim("pos_x", "Position X", "Percent of the frame width; positive is right.", 0, -500, 500, "%"),
        anim("pos_y", "Position Y", "Percent of the frame height; positive is down.", 0, -500, 500, "%"),
        anim("pos_z", "Distance (Z)", "Percent of the frame height; positive moves the strip away from you.",
             0, -500, 2000, "%"),
        anim("size", "Size", "Height of the film in percent of the frame height.", 45, 1, 1000, "%"),
        number("fov", "Perspective", "Field of view in degrees. Small values look flat, large values exaggerate depth.",
               50, 1, 160, "", True, False),
        number("opacity", "Opacity", None, 100, 0, 100, "%", True, False),
        number("shading", "Shading", "How much the strip darkens as it turns away from you.", 30, 0, 100, "%", True, False),
    ]
    return f"""<?xml version="1.0"?>
<!DOCTYPE kpartgui>
<effect xmlns="https://www.kdenlive.org" LC_NUMERIC="C" tag="frei0r.filmstrip" id="frei0r.filmstrip">
    <name>3D Film Strip</name>
    <description>{DESC}</description>
    <author>{AUTHOR}</author>
{chr(10).join(p)}
</effect>
"""


def gridcell_xml(cols, rows):
    cells = [(f"{c * 100 / cols:.4f}% {r * 100 / rows:.4f}% {100 / cols:.4f}% {100 / rows:.4f}% 100%",
              f"Cell {r * cols + c + 1} (row {r + 1} column {c + 1})") for r in range(rows) for c in range(cols)]
    body = "        <paramlistdisplay>" + ",".join(t for _, t in cells) + "</paramlistdisplay>"
    cell = param("list", "rect", "Grid cell", f"Squeezes the clip into this cell of a {cols} x {rows} grid.",
                 body, default=cells[0][0], paramlist=";".join(v for v, _ in cells))
    return f"""<?xml version="1.0"?>
<!DOCTYPE kpartgui>
<effect xmlns="https://www.kdenlive.org" LC_NUMERIC="C" tag="qtblend" id="filmstrip_gridcell_{cols}x{rows}">
    <name>3D Film Strip: grid cell ({cols} x {rows})</name>
    <description>Helper for the 3D Film Strip effect: places a clip in one cell of a {cols} x {rows} grid so that several timeline clips can be fed to the strip through one sequence.</description>
    <author>{AUTHOR}</author>
{cell}
    <parameter type="fixed" name="distort" default="1"/>
    <parameter type="fixed" name="compositing" default="0"/>
    <parameter type="fixed" name="rotation" default="0"/>
</effect>
"""


def main():
    out = Path(sys.argv[1]) / "effects"
    out.mkdir(parents=True, exist_ok=True)
    (out / "frei0r_filmstrip.xml").write_text(effect_xml(), encoding="utf-8")
    for cols, rows in GRIDS:
        (out / f"filmstrip_gridcell_{cols}x{rows}.xml").write_text(gridcell_xml(cols, rows), encoding="utf-8")
    print("wrote", ", ".join(sorted(f.name for f in out.glob("*.xml"))))


if __name__ == "__main__":
    main()
