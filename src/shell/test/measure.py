#!/usr/bin/env python3
"""Compares element positions in a rendered screen with docs/xmb-spec.md.

  measure.py SHELL_BINARY ASSETS WORK_DIR      (needs python-pillow)

Renders Settings, an option panel, a list of values, a dialog, the start-up and
the start of a game at 1920x1080 on a black background and finds each element's
outline. For icons the outline of the drawn part of the texture is taken into
account. Games and power come from the stand-ins in test/stub. Prints a table: element, spec, measured, difference (pixels).
"""
import json, os, subprocess, sys
from PIL import Image, ImageChops

shell, assets, work = (os.path.abspath(a) for a in sys.argv[1:4])
os.makedirs(work + "/config/zrn-xmb", exist_ok=True)
Image.new("RGB", (64, 36)).save(work + "/black.png")
open(work + "/config/zrn-xmb/shell.conf", "w").write(f"[shell]\nbackground={work}/black.png\n")
env = dict(os.environ, XDG_CONFIG_HOME=work + "/config", ZRN_STUB_STATE="/dev/null",
           PATH=os.path.dirname(os.path.abspath(__file__)) + "/stub:" + os.environ["PATH"])


def render(script, *more):
    subprocess.run([shell, "--assets", assets, "--render-frames", "0", "--out", work, "--time",
                    "2026-12-23 20:00", "--script", script, *more], env=env, check=True, stderr=subprocess.DEVNULL)


render("wait1500,left,left,left,left,wait3000,shot:m0,down,down,down,wait3000,shot:m1,enter,wait3000,shot:m2")
render("wait1500,enter,wait800,menu,wait3000,shot:options,back,back,wait500," + "left," * 5 +
       "wait800,enter,wait3000,shot:dialog")
render("wait1500," + "left," * 4 + "wait800,down,enter,wait800,enter,wait3000,shot:values")
render("nosync,wait4200,shot:boot", "--boot")
render("wait1500,enter,wait800,nosync,enter,wait1450,shot:gameboot")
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
# Text starts 116 right of the icon, its glyph a little later; baselines 5 and
# 35 below the row. The glow around the selected title is left out by its level.
b = box("m0", 672, 480, 1100, 512, 0.75)
row("selected title, left edge x", 681, b[0])
# only the first letter: round ones reach below the baseline
b = box("m1", 672, 470, 704, 518, 0.75)
row("selected title, baseline y", 510, b[3])
b = box("m1", 672, 520, 692, 550, 0.6)      # the "A" of "Adjusts"
row("second line, baseline y", 540, b[3])
for i, y in enumerate((680, 760, 840)):
    b = box("m1", 672, y - 36, 704, y + 34)
    row(f"row {i + 1} below, baseline y", y + 5, b[3])
for i, y in enumerate((120, 40)):
    b = box("m1", 672, y - 36, 704, y + 34)
    row(f"row {i + 1} above, baseline y", y + 5, b[3])
icon("selected item icon", "m0", "settings.system", 565, 505, 194, 100)
icon("unselected item icon", "m1", "settings.date_time", 565, 120, 81.48, 39)
icon("category icon after entering a level", "m2", "category.settings", 303, 280, 159, 78)
b = box("m0", 1560, 85, 1768, 130)
row("clock, right edge x", 1764, b[2])
row("clock, baseline y", 116, b[3])
b = box("m0", 1770, 84, 1812, 124)
row("round clock, centre x", 1790, (b[0] + b[2]) / 2)
row("round clock, centre y", 104, (b[1] + b[3]) / 2)
# The light line of the plate is the second texel of its picture.
im = Image.open(f"{work}/m0.png").convert("L")
peak = lambda pts: max(pts, key=lambda p: im.getpixel(p))
row("status plate, left line x", 1329, peak([(x, 104) for x in range(1320, 1350)])[0])
row("status plate, upper line y", 75, peak([(1560, y) for y in range(66, 90)])[1])
row("status plate, lower line y", 132, peak([(1560, y) for y in range(118, 142)])[1])

NEAR = 2700 / (2700 - 384)          # the panel's distance to the camera
near = lambda v: v * NEAR


def panel(what, shot, edge, first):
    """Left edge of the texts, and the middle of the capitals of three rows."""
    x = 960 + near(edge + 15)
    rows = [box(shot, int(x) - 8, int(first + i * near(40)) - 18, int(x) + 14, int(first + i * near(40)) + 18)
            for i in range(3)]
    row(what + ", left edge of the text x", x, min(r[0] for r in rows))
    row(what + ", first row, middle of capitals y", first, (rows[0][1] + rows[0][3]) / 2)
    row(what + ", row pitch", near(40), ((rows[2][1] + rows[2][3]) - (rows[0][1] + rows[0][3])) / 4)


panel("option panel", "options", 360, 540 + near(20))
panel("list of values", "values", 300, 540 + near(7) - near(40))
for y in (200, 880):
    b = box("dialog", 900, y - 20, 1020, y + 20)
    row("dialog, " + ("upper" if y < 540 else "lower") + " line, middle y", y, (b[1] + b[3]) / 2)
b = box("dialog", 200, 250, 1720, 540)
row("dialog, text, middle x", 960, (b[0] + b[2]) / 2)
im = Image.open(f"{work}/dialog.png").convert("L").crop((700, 545, 1220, 620))
lit = [x for x in range(im.width) if im.crop((x, 0, x + 1, im.height)).getextrema()[1] > 60]
gap, left = max((b - a - 1, a) for a, b in zip(lit, lit[1:]))
row("dialog, room between Yes and No", 120, gap)
row("dialog, Yes and No, middle x", 960, 700 + (lit[0] + lit[-1] + 1) / 2)


def plane(what, shot, names, cx, cy, width):
    t = None
    for role in names:
        a = Image.open(f"{assets}/{roles.get(role, role)}").convert("RGBA").getchannel("A")
        t = ImageChops.lighter(t, a) if t else a
    a = t.point(lambda v: 255 if v > 90 else 0).getbbox()
    k = width / t.width
    b = box(shot, int(cx - width / 2), int(cy - t.height * k / 2), int(cx + width / 2), int(cy + t.height * k / 2))
    row(what + ", left edge x", cx + (a[0] - t.width / 2) * k, b[0])
    row(what + ", right edge x", cx + (a[2] - t.width / 2) * k, b[2])
    row(what + ", top y", cy + (a[1] - t.height / 2) * k, b[1])
    row(what + ", bottom y", cy + (a[3] - t.height / 2) * k, b[3])


# A plane from -1.28 to 1.28 at x = 1.85; 4 units are the height of the screen.
plane("start-up logo", "boot", ["boot.logo", "boot.logo_footer"], 960 + 1.85 * 270, 540, 2.56 * 270)
plane("game start logo", "gameboot", ["icons/custom_render_plugin.tex_ps3logo.png"], 960, 540, 1200)
print(f"\nlargest difference {worst:.1f} px")
