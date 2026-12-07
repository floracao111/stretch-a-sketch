"""Makes the app icon (240x240) from the banana picture in device/src/banana.h.

    python3 scripts/make_icon.py        writes device/StretchSketch/icon.png

The banana runs nearly edge to edge in its 64x48 picture, so it is placed on a square 80x80 canvas: the blue background
is extended up, down and to the sides (with a few more stars), so nothing is cut off. 80 cells at 3 pixels each is 240.
The corners are rounded like a phone app icon, in steps of whole cells so they stay pixel art, and are see-through.
Needs Pillow (PIL).
"""
import os
import random
import re

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
SIZE = 80

src = open(os.path.join(ROOT, "device", "src", "banana.h")).read()
pal = {m.group(1): tuple(int(m.group(i), 16) for i in (2, 3, 4)) for m in re.finditer(r"\{'(.)',\s*0x(\w\w),\s*0x(\w\w),\s*0x(\w\w)\}", src)}
rows = re.findall(r'"([^"]{64})"', src)
bg = pal[rows[0][0]]
canvas = Image.new("RGB", (SIZE, SIZE), bg)
ox, oy = (SIZE - 64) // 2, (SIZE - len(rows)) // 2
art = {}
for y, row in enumerate(rows):
    for x, c in enumerate(row):
        canvas.putpixel((ox + x, oy + y), pal[c])
        art[(ox + x, oy + y)] = pal[c]
rng = random.Random(7)
white, cyan = (255, 255, 255), (69, 214, 255)
placed = 0
while placed < 14:                                   # more stars, only on the new background around the banana
    x, y = rng.randrange(SIZE), rng.randrange(SIZE)
    if canvas.getpixel((x, y)) == bg and all(canvas.getpixel((min(max(x + dx, 0), SIZE - 1), min(max(y + dy, 0), SIZE - 1))) == bg for dx in (-2, 0, 2) for dy in (-2, 0, 2)):
        canvas.putpixel((x, y), white if placed % 3 else cyan)
        placed += 1
RADIUS = 17                                          # corner radius, in cells (about a fifth of the side, like app icons)
rgba = canvas.convert("RGBA")
for y in range(SIZE):
    for x in range(SIZE):
        dx = max(RADIUS - x - 0.5, x + 0.5 - (SIZE - RADIUS), 0)
        dy = max(RADIUS - y - 0.5, y + 0.5 - (SIZE - RADIUS), 0)
        if dx * dx + dy * dy > RADIUS * RADIUS:
            rgba.putpixel((x, y), (0, 0, 0, 0))
icon = rgba.resize((240, 240), Image.NEAREST)
icon.save(os.path.join(ROOT, "device", "StretchSketch", "icon.png"))
preview = Image.new("RGBA", (480, 480), (40, 40, 48, 255))       # shown on a dark grey, like the handheld's menu
big = icon.resize((480, 480), Image.NEAREST)
preview.alpha_composite(big)
preview.save("/tmp/bow/banana-icon-preview.png")
print("ok")
