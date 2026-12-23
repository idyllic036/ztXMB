#!/usr/bin/env python3
"""Compares element positions in a rendered screen with docs/xmb-spec.md.

  measure.py SHELL_BINARY ASSETS WORK_DIR      (needs python-pillow)

Renders Settings at 1920x1080 on a black background and finds each element's
outline. For icons the outline of the drawn part of the texture is taken into
account. Prints a table: element, spec, measured, difference (pixels).
"""
import json, os, subprocess, sys
from PIL import Image

shell, assets, work = (os.path.abspath(a) for a in sys.argv[1:4])
os.makedirs(work + "/config/zrn-xmb", exist_ok=True)
Image.new("RGB", (64, 36)).save(work + "/black.png")
open(work + "/config/zrn-xmb/shell.conf", "w").write(f"[shell]\nbackground={work}/black.png\n")
subprocess.run([shell, "--assets", assets, "--render-frames", "0", "--out", work, "--time", "2026-12-23 20:00",
                "--script", "wait1500,left,left,left,left,wait3000,shot:m0,down,down,down,wait3000,shot:m1,"
                "enter,wait3000,shot:m2"], env=dict(os.environ, XDG_CONFIG_HOME=work + "/config"),
               check=True, stderr=subprocess.DEVNULL)
roles = json.load(open(assets + "/manifest.json"))["roles"]
worst = 0


def box(name, x0, y0, x1, y1, part=0.35):
    im = Image.open(f"{work}/{name}.png").convert("L").crop((x0, y0, x1, y1))
    top = im.getextrema()[1]
    b = im.point(lambda v: 255 if v > top * part else 0).getbbox()
    return (b[0] + x0, b[1] + y0, b[2] + x0, b[3] + y0) if b else (0, 0, 0, 0)


def row(what, spec, got):
    global worst
    worst = max(worst, abs(got - spec))
    print(f"| {what} | {spec:.0f} | {got:.1f} | {got - spec:+.1f} |")


def icon(what, shot, role, cx, cy, size, reach):
    """Size and centre of the texture square, from the outline of its opaque part."""
    t = Image.open(f"{assets}/{roles.get(role, role)}").convert("RGBA")
    flat = Image.new("RGBA", t.size, (0, 0, 0, 255))
    flat.alpha_composite(t)
    g = flat.convert("L")
    top = g.getextrema()[1]
    a = g.point(lambda v: 255 if v > top * 0.35 else 0).getbbox()
    b = box(shot, cx - reach, cy - reach, cx + reach, cy + reach)
    k = (b[2] - b[0]) / (a[2] - a[0])
    row(what + ", centre x", cx, (b[0] + b[2]) / 2 + (t.width / 2 - (a[0] + a[2]) / 2) * k)
    row(what + ", centre y", cy, (b[1] + b[3]) / 2 + (t.height / 2 - (a[1] + a[3]) / 2) * k)
    row(what + ", size", size, t.width * k)


print("| Element (px at 1920x1080) | Spec | Ours | Difference |\n|---|---|---|---|")
icon("selected category icon", "m0", "category.settings", 565, 280, 159, 60)
icon("category left of it", "m0", "category.users", 355, 290, 112, 60)
icon("category right of it", "m0", "category.photo", 775, 290, 112, 60)
icon("second category to the right", "m0", "category.music", 975, 290, 112, 60)
b = box("m0", 480, 335, 650, 359)
row("category label, middle x", 565, (b[0] + b[2]) / 2)
b = box("m0", 500, 338, 575, 380)   # "Setti", no descender
row("category label, baseline y", 359, b[3])
b = box("m0", 740, 440, 1100, 477)
row("selected title, left edge x", 752, b[0])
# only the "A" of "Accessory": round letters reach below the baseline
b = box("m1", 740, 440, 776, 490)
row("selected title, baseline y", 477, b[3])
for i, y in enumerate((680, 760, 840)):
    b = box("m1", 740, y - 36, 795, y + 34)
    row(f"row {i + 1} below, middle of capitals y", y - 5, (b[1] + b[3]) / 2)
for i, y in enumerate((120, 40)):
    b = box("m1", 740, y - 36, 775, y + 34)
    row(f"row {i + 1} above, middle of capitals y", y - 5, (b[1] + b[3]) / 2)
icon("selected item icon", "m0", "settings.system", 565, 505, 128, 75)
icon("unselected item icon", "m1", "settings.date_time", 565, 120, 53.76, 36)
icon("category icon after entering a level", "m2", "category.settings", 303, 280, 159, 78)
b = box("m0", 1560, 85, 1900, 130)
row("clock, right edge x", 1790, b[2])
row("clock, baseline y", 116, b[3])
print(f"\nlargest difference {worst:.1f} px")
