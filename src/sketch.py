"""Turn a list of pen points into a sketch PNG. Standard library only."""
import math
import re

from pixelgrid import GRID_H, GRID_W, png_from_raw

CANVAS_W, CANVAS_H = 640, 480  # 4:3, the same shape as the handheld's screen and the pixel grid
MAX_POINTS = 5000
BACKGROUND = (207, 210, 202)
INK = (43, 43, 43)


def clean_points(points):
    """Check client-supplied points. They are [x, y] pairs between 0 and 1 (a share of the canvas)."""
    if not isinstance(points, list) or not 2 <= len(points) <= MAX_POINTS:
        raise ValueError(f"points must be a list of 2 to {MAX_POINTS} pairs")
    cleaned = []
    for p in points:
        if not isinstance(p, (list, tuple)) or len(p) != 2:
            raise ValueError("each point must be [x, y]")
        x, y = p
        if isinstance(x, bool) or isinstance(y, bool) or not all(isinstance(v, (int, float)) for v in (x, y)):
            raise ValueError("point values must be numbers")
        if not (math.isfinite(x) and math.isfinite(y)):
            raise ValueError("point values must be finite")
        cleaned.append((min(max(float(x), 0.0), 1.0), min(max(float(y), 0.0), 1.0)))
    return cleaned


HEX = re.compile(r"^[0-9a-fA-F]{6}$")

# names for the handheld's pen colours (and anything near them), so the artist can be told in words
PEN_NAMES = {
    "black": (43, 43, 43), "red": (232, 48, 63), "orange": (255, 138, 31), "yellow": (242, 183, 5),
    "green": (46, 184, 74), "blue": (31, 123, 255), "purple": (138, 63, 252), "pink": (255, 79, 160),
}


def clean_colors(colors, count):
    """Check the optional pen colours: [[start index, "RRGGBB"], ...], the line has that colour from that point on.
    Returns a list of (index, (r, g, b)) starting at 0, or None when the drawing is all one default black pen."""
    if colors is None:
        return None
    if not isinstance(colors, list) or len(colors) > count:
        raise ValueError("colors must be a list of [index, \"RRGGBB\"] pairs, at most one per point")
    cleaned = []
    for c in colors:
        if not isinstance(c, (list, tuple)) or len(c) != 2:
            raise ValueError("each color must be [index, \"RRGGBB\"]")
        i, hexcode = c
        if isinstance(i, bool) or not isinstance(i, int) or not isinstance(hexcode, str) or not HEX.match(hexcode):
            raise ValueError("each color must be [index, \"RRGGBB\"]")
        if not 0 <= i < count or (cleaned and i <= cleaned[-1][0]):
            raise ValueError("color indexes must rise and point at a point")
        cleaned.append((i, tuple(int(hexcode[k:k + 2], 16) for k in (0, 2, 4))))
    if not cleaned:
        return None
    if cleaned[0][0] != 0:
        cleaned.insert(0, (0, INK))
    return cleaned


def point_colors(colors, count):
    """The colour of the line arriving at each point (point i is reached by the segment from i-1), as a list."""
    out = [INK] * count
    for k, (start, rgb) in enumerate(colors or []):
        end = colors[k + 1][0] if k + 1 < len(colors) else count
        out[start:end] = [rgb] * (end - start)
    return out


def pen_name(rgb):
    return min(PEN_NAMES, key=lambda n: sum((a - b) ** 2 for a, b in zip(PEN_NAMES[n], rgb)))


def describe_pens(points, colors):
    """A sentence for the artist about which parts of the line are in which pen colour, or None if it is all black."""
    if not colors or all(pen_name(rgb) == "black" for _, rgb in colors):
        return None
    per = point_colors(colors, len(points))
    length, middle = {}, {}
    for i in range(1, len(points)):
        (x0, y0), (x1, y1) = points[i - 1], points[i]
        d = math.hypot(x1 - x0, y1 - y0)
        name = pen_name(per[i])
        length[name] = length.get(name, 0) + d
        mx, my, w = middle.get(name, (0, 0, 0))
        middle[name] = (mx + d * (x0 + x1) / 2, my + d * (y0 + y1) / 2, w + d)
    total = sum(length.values()) or 1
    parts = []
    for name in sorted(length, key=length.get, reverse=True):
        mx, my, w = middle[name]
        if w <= 0:
            continue
        cx, cy = mx / w, my / w
        side = "left" if cx < 0.45 else "right" if cx > 0.55 else ""
        level = "top" if cy < 0.4 else "bottom" if cy > 0.6 else ""
        where = " ".join(p for p in (level, side) if p) or "centre"
        parts.append(f"{name} for {round(100 * length[name] / total)}% of the line, mostly at the {where}")
    return "; ".join(parts)


def points_to_png(points, width=CANVAS_W, height=CANVAS_H, radius=1.6, colors=None):
    buf = bytearray(bytes(BACKGROUND) * (width * height))
    per = point_colors(colors, len(points))
    ink = [INK]
    offsets = [
        (dx, dy)
        for dy in range(-2, 3)
        for dx in range(-2, 3)
        if dx * dx + dy * dy <= radius * radius + 0.5
    ]

    def stamp(cx, cy):
        ix, iy = int(round(cx)), int(round(cy))
        for dx, dy in offsets:
            x, y = ix + dx, iy + dy
            if 0 <= x < width and 0 <= y < height:
                i = (y * width + x) * 3
                buf[i:i + 3] = bytes(ink[0])

    pixels = [(x * (width - 1), y * (height - 1)) for x, y in points]
    ink[0] = per[0]
    stamp(*pixels[0])
    for k, ((x0, y0), (x1, y1)) in enumerate(zip(pixels, pixels[1:]), start=1):
        ink[0] = per[k]
        steps = max(1, int(max(abs(x1 - x0), abs(y1 - y0))))
        for i in range(1, steps + 1):
            t = i / steps
            stamp(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t)

    raw = bytearray()
    stride = width * 3
    for row in range(height):
        raw += b"\x00" + buf[row * stride:(row + 1) * stride]
    return png_from_raw(width, height, raw)


def ink_cells(points, width=GRID_W, height=GRID_H):
    """The grid cells the pen's path passes through. Points are 0 to 1 pairs from clean_points()."""
    cells = set()

    def add(x, y):
        cells.add((min(int(x * width), width - 1), min(int(y * height), height - 1)))

    add(*points[0])
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        steps = max(1, int(max(abs(x1 - x0) * width, abs(y1 - y0) * height) * 3))
        for i in range(1, steps + 1):
            t = i / steps
            add(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t)
    return cells
