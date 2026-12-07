"""Ask Claude to colour a sketch in as pixel art, check it, and retry if it is wrong.

Runs on the node. It calls Claude Code in headless mode, signed in with my Claude account.
ANTHROPIC_API_KEY is removed from the environment so usage goes to the subscription.
"""
import argparse
import json
import os
import random
import re
import subprocess
import sys

from pixelgrid import (
    GRID_H, GRID_W, SCHEMES, clean_title, fit_to_sketch, parse_reply, pick_scheme, render_png, render_svg, repair, validate,
)
from sketch import clean_points, ink_cells

PROMPT = """Read the image at {path}. It is a rough single-line sketch drawn with a joystick on a toy-like gray screen, so it may be only a few simple lines.

{recognised}

Then colour it in as detailed 90s video-game pixel art on a grid that is exactly {w} columns wide and {h} rows tall. Colour the subject the way that thing really looks: a banana is yellow, an apple red or green, a tree has a brown trunk and green leaves, the sky is blue, grass is green, fire is orange and yellow. Use the palette colours closest to the real ones. The colour scheme sets the mood, but the subject's real-world colours come first, so a banana is never green or purple.

{fidelity}

Colour scheme: "{scheme}" ({description}). Let it set the whole mood of the picture.

Art direction:
- Use plenty of colour: the subject itself should use at least five different palette colours (fewer only if the scheme has fewer), with its main parts in clearly different hues, not one colour in several shades.
- Give each filled area two or three shading tones from the scheme.
- Choose the background color yourself, any color in the palette (not always black), one that makes the subject stand out. Fill the whole background with it.
- Give the picture a fun title, two to four words, playful and a little silly, like the name of a video game level or a pet. The title must say what the picture is: always include the name of the thing (for example "Sir Banana the Bold", "Captain Crunchy Apple", "Bow Bonanza", "Kitty Cat Crown"), never a title that could belong to anything. Plain letters and spaces only.

Use only these palette codes, one character per pixel:
{palette}

Reply with ONLY a JSON object and nothing else, in this form:
{{"title": "<the fun title>", "subject": "<one or two words>", "outline": "<one palette code>", "background": "<one palette code>", "rows": ["<{w} characters>", ... {h} strings in total ...]}}
"""

TRACE = """Stay true to the sketch. This map shows the {w} by {h} grid. # marks the cells the player's line passes through, and . is empty (row 0 is at the top, column 0 at the left):
{map}

Rules:
- Trace it. Keep every # cell as part of the outline, in the same position and size. Do not redraw, move, resize or re-compose what was drawn, and do not replace it with your own idea of the subject.
- Do not add any part to the subject that the sketch lacks: no stem, leaves, legs, face, arms, hat or anything else. Only colour in and shade what the lines show, filling the areas they enclose.
- You may add a background behind and around it (sky, ground, stars, a pattern) away from the lines. Background details have no outline, and must not touch the subject or look like part of it.
- Recognise what the lines show and give each part of it its natural colour. Tracing the lines means keeping their shape, not leaving the subject without its real colours.
- Pick one outline code and use it only on the # cells.
- Colour must follow the drawing. Where lines run side by side (the bands of a rainbow, stripes, rays, layers, waves), the gap between each pair of neighbouring lines is its own band: give every band a different colour, even when it is only one cell wide, and let each band curve exactly as its lines curve. Never fill a curved shape with flat horizontal stripes or one blob.
- The grid is small. Where lines run less than two cells apart (a rainbow's bands, hair, stripes), you cannot outline every one of them and still see colour between them. Outline only the outer edges of such a group, and let the coloured bands themselves be the stripes in between, each band in its own colour, side by side, following the curve. Colour matters more than the inner outline cells there.
- Inside a shape, put the shading in the direction of the shape's lines: a light tone on the side toward the light, a darker tone on the other side, and one highlight, never random patches."""

FREE = """Make the subject fill most of the grid and give it a dark outline. Pick one outline code and use it only for the outline."""

RETRY = """

Your previous reply had these problems:
{problems}
Fix them and reply again with ONLY the JSON object."""


RECOGNISE = """Read the image at {path}. It is a rough line drawing that a person made with a joystick, so the lines wobble and overshoot, and there may be scribbles where the pen stopped. Ignore the wobble and the scribbles and look at the whole outline: its overall shape, and how its parts sit together. What did the person most likely mean to draw? Think of the things people commonly draw: objects, clothes and accessories, animals, food, plants, buildings, vehicles, faces, symbols such as a heart, star, bow or cloud. Prefer the simplest everyday thing that fits the whole outline over an unusual or complicated scene.

Also say what colour each main part of that thing really is in real life (a banana is yellow with brown tips, a ribbon bow is usually red or pink, a tree has a brown trunk and green leaves, a cat can be white, orange or grey, an apple red or green), and what natural surroundings it belongs in (sky, grass, water, a table, none).

Reply with ONLY a JSON object: {{"best": "<two or three words>", "alternatives": ["<second guess>", "<third guess>"], "parts": "<what the main parts of the drawing are>", "colours": "<the real colour of each main part>", "setting": "<where it belongs>"}}"""

SEEN = """The person who drew this sketch was looking at it on its own, and the best reading of it is: {best}{maybe}. Its parts: {parts}. Its real colours: {colours}. It belongs in: {setting}. Draw that, colour each part with the palette colour closest to its real colour (this matters more than the mood of the scheme), put it in a fitting setting, and do not turn it into something else."""

PENS = """

The player drew with coloured pens, and these colours are their wishes: {pens}. Black lines carry no wish. Colour the part each coloured line draws (the area it outlines or encloses) with the palette colour closest to that pen colour, even where real life would differ: for those parts this comes before the advice below about real-world colours. Keep the parts drawn in black in their natural colours. The outline itself stays the dark outline colour."""

UNSEEN = """First work out what it shows. Use common sense about simple drawings: two long curves joined at their tips are a banana, a circle with a short stalk is an apple, a triangle on a stick is a tree, a big arch with parallel stripes is a rainbow, a circle with a smaller circle on top is a snowman, and so on. Name it in "subject" before you draw anything."""


class GridError(Exception):
    pass


def ink_map(ink, w=GRID_W, h=GRID_H):
    return "\n".join("".join("#" if (x, y) in ink else "." for x in range(w)) for y in range(h))


def build_prompt(path, problems=None, w=GRID_W, h=GRID_H, scheme="classic", ink=None, seen=None, pens=None):
    spec = SCHEMES[scheme]
    palette = "\n".join(f"{code} = {name} {color}" for code, (name, color) in spec["colors"].items())
    fidelity = TRACE.format(w=w, h=h, map=ink_map(ink, w, h)) if ink else FREE
    prompt = PROMPT.format(
        path=path, w=w, h=h, scheme=scheme, description=spec["description"], palette=palette, fidelity=fidelity,
        recognised=seen_text(seen) + (PENS.format(pens=pens) if pens else ""),
    )
    if problems:
        prompt += RETRY.format(problems="\n".join(f"- {p}" for p in problems))
    return prompt


def seen_text(seen):
    """The paragraph that tells the model what the sketch is: a recognised reading, or its own common-sense step."""
    if not seen:
        return UNSEEN
    others = [a for a in seen.get("alternatives", []) if isinstance(a, str) and a.strip()][:2]
    return SEEN.format(
        best=seen["best"], maybe=f" (less likely: {', '.join(others)})" if others else "", parts=seen.get("parts") or "see the picture",
        colours=seen.get("colours") or "its natural colours", setting=seen.get("setting") or "a fitting background",
    )


def run_claude(prompt, timeout=560, model=None, effort=None):
    env = {k: v for k, v in os.environ.items() if k != "ANTHROPIC_API_KEY"}
    cmd = ["claude", "-p", prompt, "--allowedTools", "Read", "--output-format", "text"]
    if model:
        cmd += ["--model", model]
    # Low effort drew a good 64x48 banana in about 78 s; the default took about 196 s.
    cmd += ["--effort", effort or os.environ.get("STRETCH_EFFORT", "low")]
    done = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout, env=env, stdin=subprocess.DEVNULL)
    if done.returncode != 0:
        raise GridError(f"claude exited with {done.returncode}: {done.stderr.strip()[:300]}")
    return done.stdout


def recognise_sketch(path, run=None):
    """A first, separate look at the sketch alone, so what it shows is decided before any colouring. It takes a few
    seconds and was much better than naming the subject in the same breath as drawing it (a bow stopped being a
    butterfly). Returns {"best", "alternatives", "parts"}, or None if the look failed: drawing carries on without it."""
    try:
        reply = (run or (lambda prompt: run_claude(prompt, timeout=90)))(RECOGNISE.format(path=path))
        data = json.loads(re.search(r"\{.*\}", reply.strip(), re.S).group(0))     # not parse_reply: this reply has no rows
        best = str(data.get("best", "")).strip()
        if not best:
            return None
        return {"best": best[:60], "alternatives": [str(a)[:60] for a in data.get("alternatives", []) if a][:2],
                "parts": str(data.get("parts", ""))[:300],
                "colours": str(data.get("colours", ""))[:300], "setting": str(data.get("setting", ""))[:100]}
    except Exception:  # whatever goes wrong, the drawing must still happen
        return None


def draw(path, run=run_claude, attempts=3, ink=None, scheme=None, recognise=None, pens=None):
    """Return {"subject", "rows", "attempts", "repaired", "scheme"}. Raises GridError if no attempt is valid."""
    scheme = scheme if scheme in SCHEMES else pick_scheme()
    palette = SCHEMES[scheme]["colors"]
    problems = None
    if recognise is None and run is run_claude:       # the real model: look first. A stand-in model asks for it by name.
        recognise = recognise_sketch
    seen = recognise(path) if recognise else None
    for attempt in range(1, attempts + 1):
        reply = run(build_prompt(path, problems, scheme=scheme, ink=ink, seen=seen, pens=pens))
        fixes = 0
        try:
            data = parse_reply(reply)
            data["rows"], fixes = repair(data["rows"])
            problems = validate(data["rows"], palette=palette)
            if not problems and ink:
                outline = data.get("outline")
                if outline not in palette:
                    problems = ["'outline' must be one of the palette codes"]
                else:
                    data["rows"], problems = fit_to_sketch(data["rows"], ink, outline)
        except ValueError as err:
            problems = [str(err)]
        if not problems:
            return {
                "subject": data.get("subject", ""), "title": clean_title(data.get("title"), data.get("subject", "")), "rows": data["rows"], "attempts": attempt,
                "repaired": fixes, "scheme": scheme,
            }
    raise GridError(f"no valid grid after {attempts} attempts: {problems}")


def main():
    parser = argparse.ArgumentParser(description="Colour a sketch in as pixel art.")
    parser.add_argument("sketch", help="path to a PNG sketch")
    parser.add_argument("-o", "--out", default="out", help="folder for the results")
    parser.add_argument("--points", help="JSON file of the pen points, to make the model trace the sketch")
    parser.add_argument("--scheme", help="color scheme: " + ", ".join(SCHEMES) + " (default: random)")
    args = parser.parse_args()
    ink = None
    if args.points:
        with open(args.points) as f:
            ink = ink_cells(clean_points(json.load(f)))
    result = draw(os.path.abspath(args.sketch), ink=ink, scheme=args.scheme)
    palette = SCHEMES[result["scheme"]]["colors"]
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "grid.json"), "w") as f:
        json.dump({"title": result["title"], "subject": result["subject"], "scheme": result["scheme"], "rows": result["rows"]}, f, indent=1)
    with open(os.path.join(args.out, "art.svg"), "w") as f:
        f.write(render_svg(result["rows"], palette))
    with open(os.path.join(args.out, "art.png"), "wb") as f:
        f.write(render_png(result["rows"], palette))
    print(f"title: {result['title']}  subject: {result['subject']}  scheme: {result['scheme']}  attempts: {result['attempts']}  saved to {args.out}/")


if __name__ == "__main__":
    sys.exit(main())
