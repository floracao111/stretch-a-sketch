"""Makes the Button Test app icon (240x240): the four face buttons in a diamond, as on the Brick Pro.

    python3 scripts/make_buttontest_icon.py        writes device/ButtonTest/icon.png

An 80x80 pixel canvas at 3 pixels per cell. Needs Pillow (PIL).
"""
import math
import os

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
S = 80
BG, BG2 = (112, 80, 220), (126, 94, 232)       # a purple that is not the banana's blue
INK, WHITE = (26, 16, 48), (255, 255, 255)
GLYPH = {
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
}
# letter -> (centre, body colour, shade, light, letter colour); X top, Y left, A right, B bottom
BUTTONS = {
    "X": ((40, 20), (47, 130, 255), (28, 84, 200), (140, 190, 255), WHITE),
    "Y": ((20, 40), (60, 190, 90), (32, 130, 60), (150, 230, 160), WHITE),
    "A": ((60, 40), (230, 57, 70), (160, 30, 46), (255, 150, 150), WHITE),
    "B": ((40, 60), (255, 214, 10), (214, 160, 0), (255, 240, 150), INK),
}

im = Image.new("RGB", (S, S), BG)
for y in range(S):                                  # a faint checker so the background is not dead flat
    for x in range(S):
        if (x // 4 + y // 4) % 2 == 0:
            im.putpixel((x, y), BG2)


def disc(cx, cy, r, colour):
    for y in range(S):
        for x in range(S):
            if math.hypot(x + 0.5 - cx, y + 0.5 - cy) <= r:
                im.putpixel((x, y), colour)


for letter, ((cx, cy), body, shade, light, ink) in BUTTONS.items():
    disc(cx + 1.2, cy + 1.6, 10.2, (70, 44, 150))                      # a hard drop shadow
    disc(cx, cy, 10.2, INK)                                            # outline
    disc(cx, cy, 8.6, shade)
    disc(cx - 0.9, cy - 1.0, 7.6, body)                                # the lit part, shifted to the top left
    for dx, dy in ((-4, -5), (-3, -5), (-5, -4), (-5, -3)):            # a little shine
        im.putpixel((cx + dx, cy + dy), light)
    for r, row in enumerate(GLYPH[letter]):                            # the letter
        for c, ch in enumerate(row):
            if ch == "#":
                im.putpixel((cx - 2 + c - 0, cy - 3 + r), ink)
for sx, sy, d in ((72, 31, (1, -1)), (74, 40, (1, 0)), (72, 49, (1, 1))):   # sparks: someone is pressing A
    for k in range(3):
        im.putpixel((sx + d[0] * k, sy + d[1] * k), (255, 240, 120))

icon = im.resize((240, 240), Image.NEAREST)
icon.save(os.path.join(ROOT, "device", "ButtonTest", "icon.png"))
icon.resize((480, 480), Image.NEAREST).save("/tmp/bow/buttontest-icon-preview.png")
print("ok")
