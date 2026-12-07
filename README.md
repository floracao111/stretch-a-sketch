# Stretch a Sketch

*Draw one line with the joysticks. Claude turns it into 90s pixel art.*

**Stretch a Sketch** is a drawing game for the **TrimUI Brick Pro**, a small retro game handheld. You draw one continuous line with the two sticks, like on an Etch A Sketch. The handheld sends it to my own cloud server, where Claude works out what you drew, colours it in as pixel art and gives it a silly title. About a minute later, the picture shows up on the handheld.

<p align="center">
<img src="images/device/01-start.jpg" width="620" alt="The Brick Pro on its start screen: the title STRETCH A SKETCH, a pixel-art banana, and PRESS A TO START. The stick rings glow blue and yellow and the front lights pink.">
</p>

> [!NOTE]
> **Finished, December 2026.** To run it you need a TrimUI Brick Pro, a small cloud server (mine is on Oracle Cloud) and a Claude account. See [What you need](#what-you-need).

- **Device**: TrimUI Brick Pro (Allwinner A133P, 1 GB RAM, 64 GB SD card)
- **Model**: Claude Sonnet 5.5, through Claude Code on my cloud node
- **Status**: finished and playable on the real handheld

**Jump to:** [How to play](#how-to-play) · [Features](#features) · [Controls](#controls) · [Lights](#the-lights) · [How Claude makes the art](#how-claude-makes-the-art) · [The cloud node](#the-cloud-node) · [Hacking the handheld](#hacking-the-handheld) · [How it grew](#how-it-grew)

## Why it's interesting

1. **A game handheld that was never meant to draw.** The Brick Pro plays old games. It has no drawing app and no AI, and it can't run an AI model (1 GB of memory). We got into it over USB, measured every button ourselves and wrote the app from scratch.
2. **The AI keeps *your* drawing.** Claude doesn't replace your wobbly line with its own picture. It traces your line where you drew it and colours it in, and the code checks that it really did.
3. **It thinks before it draws.** First Claude looks at the sketch on its own and decides what it is ("a bow, not a butterfly"). Only then does it draw.
4. **The whole handheld plays along.** The lights, sounds and music react to every moment of the game, and all of it is made in code, with no sound or image files.

## How to play

<table>
<tr>
<td align="center" width="25%"><img src="images/device/02-drawing.jpg" height="230" alt="Drawing an apple with a black pen on a white page; the border and the front lights are red, the stick rings white"></td>
<td align="center" width="25%"><img src="images/device/03-art.jpg" height="230" alt="The apple as pixel art titled CAPTAIN CRUNCHY APPLE, on a blue sky over green grass; the lights glow teal"></td>
<td align="center" width="25%"><img src="images/device/04-art-and-sketch.jpg" height="230" alt="The same art opened from the gallery, with the original sketch kept small in the bottom-left corner"></td>
<td align="center" width="25%"><img src="images/device/05-gallery.jpg" height="230" alt="The gallery: a grid of twelve pixel-art pictures, each with its title"></td>
</tr>
<tr>
<td align="center"><b>1. Draw</b><br>Press A on the start screen. Pick a starting point, press A to put the pen down, then draw <i>one</i> line. You can't lift the pen.</td>
<td align="center"><b>2. Send</b><br>Press A again. The artist takes about a minute, then your drawing dissolves into pixel art with a title.</td>
<td align="center"><b>3. Keep</b><br>Every picture is saved with your original sketch in the corner. Press Y to get a fresh version of the same sketch.</td>
<td align="center"><b>4. Look back</b><br>Press X for the gallery, which shows all your drawings, newest first.</td>
</tr>
</table>

The border tells you where you are: **blue** while you choose where to start, **red** while the pen is down, **purple** while the artist is working, and **orange** if something went wrong. Your sketch stays, so you can just send it again.

## Features

| Feature | What it does for you | Where you see it |
| --- | --- | --- |
| One-line drawing | Draw with either stick or the D-pad, at a smooth steady speed, diagonals included | the sketch page |
| Pen colours | Eight colours. Switch while drawing, and Claude uses them as wishes: a part drawn in blue comes out blue | L1 / R1 · the colour strip at the bottom |
| Claude as the artist | Works out what you drew, then colours it in as 64 × 48 pixel art and keeps your line | about a minute after you press A |
| Funny titles | Every picture gets a two-to-four-word name that says what it is, like "Captain Crunchy Apple" | the title card |
| Send timeline | Three pixel tiles (SEND IT → ARTIST DRAWS → ART ARRIVES), plus a warning if the Wi-Fi is slow | the waiting screen |
| The dissolve | Your sketch dissolves into the art cell by cell | when the art arrives · Y replays it in the gallery |
| Draw it again | The same sketch, drawn fresh, often in a new colour scheme | Y on the art screen |
| Gallery | Every picture kept on the SD card with its sketch and title. Flip, open and delete | X |
| Autosave | The drawing in progress saves itself every few seconds, so quitting loses nothing | automatic |
| Lights | The stick rings, the front pair and the glow on the back follow the game | [The lights](#the-lights) |
| Sound and music | A pencil scratch that follows the pen, effects for each moment, and elevator music while you wait | menu → SOUND ON/OFF |
| Menu and help | Resume, a controls page for every screen, sound on/off and quit. A bar at the bottom always says what the buttons do | START or MENU |
| Weak Wi-Fi friendly | Tiny uploads, automatic retries, never draws the same picture twice | behind the scenes |

## Controls

The face buttons follow the Nintendo layout: **A** on the right, **B** at the bottom, **Y** on the left, **X** at the top.

| Screen | Sticks / D-pad | A | B | X | Y | L1 / R1 | START / MENU |
| --- | --- | --- | --- | --- | --- | --- | --- |
| **Start** | | start drawing | | gallery | | | menu |
| **Drawing** | move the pen | pen down, then send | clear the page | gallery | | change pen colour | menu |
| **Waiting** | | | cancel, back to the sketch | | | | menu |
| **Your picture** | | new drawing | new drawing | gallery | draw it again | | menu |
| **Gallery** | move the frame | open full size | back | delete (A confirms) | | turn the page | menu |
| **Full size** | flip pictures | | back to the gallery | delete (A confirms) | replay the dissolve | flip pictures | menu |
| **Menu** | up / down to choose | select | resume | | | | |

To quit from anywhere, hold **L1 + R1** for 1.5 seconds or choose QUIT GAME in the menu. Both save your drawing.

## The lights

The Brick Pro has six LED zones: a ring around each stick, a pair on the front, and two on the back that throw a glow onto the desk. The game drives all six.

| Moment | Stick rings | Front pair | Back glow |
| --- | --- | --- | --- |
| **Start screen** | a rainbow chasing around all six lights, with a white strobe on the beat | | |
| **Choosing a start point** | the pen colour | blue | dim pen colour |
| **Drawing** | the pen colour (a white wink when you change it) | red | dim pen colour |
| **Something went wrong** | the pen colour | blinking orange | dim pen colour |
| **Artist working** | purple, breathing | purple, taking turns left and right | purple, breathing |
| **Art arrives** | sparkles while the art dissolves in, three blinks, then **the art's main colour** | same | the desk slowly fills with it |
| **Gallery** | the colour of the picture you're on | same | same |

When the game closes, it puts your own light settings back. They're saved in `leds.txt` as soon as the game starts, so even after a crash the next launch restores them first.

## By the numbers

| | |
| --- | --- |
| Time to recognise the sketch | about **6 s** |
| Time per drawing, from pressing A to seeing the art | about **1 minute** (62–67 s in my end-to-end tests) |
| Pixel art size | **64 × 48**, so each pixel is 16 × 16 on the 1024 × 768 screen and the picture fills it exactly |
| Tries Claude gets to produce a valid picture | up to **3** |
| Colour schemes | **8** (3 of them come up at random) |
| Pen colours | **8** |
| Light zones | **6** |
| Sound and music files | **0**: all synthesised in code |
| Libraries the handheld app needs | **0**: one 860 KB self-contained program |
| A drawing on the way up | about 2,000 pen points → a few hundred → a few hundred bytes gzipped |
| The art on the way down | about 3 KB of text → about 250 bytes gzipped |
| Automated tests | **72** |

## The big picture

```mermaid
flowchart LR
    H["🎮 Brick Pro<br/>draw one line"] -- "pen points<br/>(gzipped, with a secret token)" --> S["☁️ Oracle node<br/>small Python server"]
    S -- "1. what is it?" --> C1["Claude<br/>recognise (~6 s)"]
    C1 -- "a bow, red,<br/>on a table" --> S
    S -- "2. draw it" --> C2["Claude<br/>pixel art + title"]
    C2 -- "64×48 grid<br/>of letters" --> S
    S -- "checked, then<br/>sent back as text" --> H
```

The handheld does the drawing, lights, sound and display. The node does everything AI. Claude never runs on the handheld.

## How Claude makes the art

Each drawing is **two separate calls** to Claude, made through Claude Code on the node.

**Step 1: Recognise.** Claude sees only the sketch (a picture of your line) and answers one question: *what did the person most likely mean to draw?* It gives a best guess and two alternatives, the parts, **the real colours** of each part, and where the thing belongs (sky, grass, a table). This step was added late, and it made a big difference. Before it, Claude named the subject while drawing it, and a bow kept turning into a butterfly.

**Step 2: Draw.** Claude gets the sketch again, plus:
- **what step 1 found**, so it draws *that* and colours each part its real colour (a banana is never purple),
- **a map of your line**: a 64 × 48 grid where `#` marks every cell your line passes through,
- **your pen colours**, which beat real colours, so a blue apple stays blue,
- **a colour scheme** for the mood: classic arcade, synthwave or pastel at random. The others (gothic, mono, Game Boy green, sepia and toxic) can be picked by name.

The rules it must follow:
- **Trace it.** Keep every `#` cell as the outline, in the same place and size. Don't redraw, move or resize anything.
- **Add nothing.** No stem, leaves, face or legs that you didn't draw. It may add a background (sky, ground, stars) as long as it stays away from your line.
- **Colour follows the drawing.** Every band between two lines gets its own colour and curves with the lines, like a rainbow. Shading goes with the shape.
- **A title that names the thing:** "Captain Crunchy Apple", never one that could be anything.
- **Reply with only a JSON object:** a title, the subject, the outline and background colour, and 48 rows of 64 letters (one letter per pixel).

**Then the code checks it.** The grid must be exactly 64 × 48 and use only the scheme's colours. At least 60 % of your line must be covered by the outline, and only a few outline cells may stray from your line (no added parts). Small counting slips are repaired automatically. Anything else goes back to Claude with a list of what was wrong, up to three tries.

Finally, the title is made capitals-only so the handheld's own pixel font can draw it.

<details>
<summary><b>The exact prompts</b> (from <a href="src/artist.py"><code>src/artist.py</code></a>)</summary>

**Step 1, recognise:**

> Read the image at {path}. It is a rough line drawing that a person made with a joystick, so the lines wobble and overshoot, and there may be scribbles where the pen stopped. Ignore the wobble and the scribbles and look at the whole outline: its overall shape, and how its parts sit together. What did the person most likely mean to draw? Think of the things people commonly draw: objects, clothes and accessories, animals, food, plants, buildings, vehicles, faces, symbols such as a heart, star, bow or cloud. Prefer the simplest everyday thing that fits the whole outline over an unusual or complicated scene.
>
> Also say what colour each main part of that thing really is in real life (a banana is yellow with brown tips, a ribbon bow is usually red or pink, a tree has a brown trunk and green leaves, a cat can be white, orange or grey, an apple red or green), and what natural surroundings it belongs in (sky, grass, water, a table, none).
>
> Reply with ONLY a JSON object: {"best": "<two or three words>", "alternatives": ["<second guess>", "<third guess>"], "parts": "<what the main parts of the drawing are>", "colours": "<the real colour of each main part>", "setting": "<where it belongs>"}

**Step 2, draw** (the main prompt):

> Read the image at {path}. It is a rough single-line sketch drawn with a joystick on a toy-like gray screen, so it may be only a few simple lines.
>
> *[what step 1 found, and the pen colours]*
>
> Then colour it in as detailed 90s video-game pixel art on a grid that is exactly 64 columns wide and 48 rows tall. Colour the subject the way that thing really looks: a banana is yellow, an apple red or green, a tree has a brown trunk and green leaves, the sky is blue, grass is green, fire is orange and yellow. Use the palette colours closest to the real ones. The colour scheme sets the mood, but the subject's real-world colours come first, so a banana is never green or purple.
>
> *[the tracing rules and the map of your line]*
>
> Colour scheme: "{scheme}" ({description}). Let it set the whole mood of the picture.
>
> Art direction:
> - Use plenty of colour: the subject itself should use at least five different palette colours (fewer only if the scheme has fewer), with its main parts in clearly different hues, not one colour in several shades.
> - Give each filled area two or three shading tones from the scheme.
> - Choose the background color yourself, any color in the palette (not always black), one that makes the subject stand out. Fill the whole background with it.
> - Give the picture a fun title, two to four words, playful and a little silly, like the name of a video game level or a pet. The title must say what the picture is: always include the name of the thing (for example "Sir Banana the Bold", "Captain Crunchy Apple", "Bow Bonanza", "Kitty Cat Crown"), never a title that could belong to anything. Plain letters and spaces only.
>
> *[the palette codes, then the JSON reply format]*

**The tracing rules** (inserted above, with the map of your line):

> - Trace it. Keep every # cell as part of the outline, in the same position and size. Do not redraw, move, resize or re-compose what was drawn, and do not replace it with your own idea of the subject.
> - Do not add any part to the subject that the sketch lacks: no stem, leaves, legs, face, arms, hat or anything else. Only colour in and shade what the lines show, filling the areas they enclose.
> - You may add a background behind and around it (sky, ground, stars, a pattern) away from the lines. Background details have no outline, and must not touch the subject or look like part of it.
> - Recognise what the lines show and give each part of it its natural colour. Tracing the lines means keeping their shape, not leaving the subject without its real colours.
> - Pick one outline code and use it only on the # cells.
> - Colour must follow the drawing. Where lines run side by side (the bands of a rainbow, stripes, rays, layers, waves), the gap between each pair of neighbouring lines is its own band: give every band a different colour […]
> - Inside a shape, put the shading in the direction of the shape's lines: a light tone on the side toward the light, a darker tone on the other side, and one highlight, never random patches.

**The pen colours** (when you used them):

> The player drew with coloured pens, and these colours are their wishes: {pens}. Black lines carry no wish. Colour the part each coloured line draws (the area it outlines or encloses) with the palette colour closest to that pen colour, even where real life would differ […]

</details>

## The cloud node

**Why a server at all?** The Brick Pro has 1 GB of memory and a phone-class processor. That isn't enough to run an AI model, and it has no Python. So the handheld only draws and displays, and a server in the cloud does the thinking.

- **The machine:** an Oracle Cloud arm64 virtual machine with 2 cores and 12 GB of memory, running Ubuntu 24.04. It's sized to stay inside Oracle's free allowance.
- **Claude Code** is installed on it and signed in with my Claude Pro account. The server runs it in headless mode (`claude -p`), with only the "read a file" tool allowed, at low effort. Low effort drew a good banana in about 78 s, while the default took about 196 s.
- **The server** (`src/server.py`) is plain Python with no extra libraries. A drawing becomes a *job*. The handheld uploads the points, then waits on one long request that the node answers the moment the art is ready.
- **Security:** the server is open to the internet on one port but answers only requests that carry a secret token. The token and the node's address live in a settings file on the handheld and on the node, never in this repo.
- **Built for weak Wi-Fi:**
  - The pen line is simplified on the handheld, keeping only the points that change its shape.
  - Uploads and art are gzipped.
  - A stalled connection is retried after a few seconds.
  - Every upload carries a request ID, so a retry never starts the same drawing twice.

**The node that vanished.** In November, the original node (4 cores, 24 GB) disappeared after Oracle's free trial ended, because it was bigger than the free allowance. I moved the account to Pay As You Go to get past "out of capacity" errors and rebuilt the node at free-allowance size, with the same public address. The handheld didn't need any changes.

## Hacking the handheld

### Getting in

- **Wi-Fi didn't work.** We scanned the network for the handheld many times and never found it.
- **USB did.** In *System → USB mode → Data mode*, the Brick Pro shows up as "TRIMUI ADB", and `adb shell` gives a **root shell with no password**.
- **What we found inside:**
  - Tina Linux (based on OpenWrt), with BusyBox
  - a 4-core ARM processor and about 1 GB of memory
  - an older C library (glibc 2.33)
  - **no Python, no compiler and no bash**, but it does have `curl`
  - the screen as a raw framebuffer (`/dev/fb0`, 1024 × 768)
  - the sticks and buttons as `/dev/input/js0`
  - sound through ALSA
- **How we build for it:** every app is compiled on the node as a **static** program (`gcc -static`), which carries its own C library, so the handheld's older Linux can't get in the way. The app writes pixels straight to the screen and reads the sticks directly, with no game engine.
- **How it shows up in the menu:** an app is just a folder in `/mnt/SDCARD/Apps/<Name>/` with a `config.json`, a `launch.sh` and an `icon.png`. The handheld's menu finds it the next time the menu starts.
- **First proof (October 28):** a hello-world app that showed a pixel banana and moved a marker with the stick. The full drawing loop worked the same day.

### Mapping the buttons

The button numbers weren't documented anywhere, and guessing isn't good enough for a game. So we built a second app, **Button Test** (`device/src/buttontest.c`, installed as `Apps/ButtonTest`):
1. It asks before starting, so opening it by accident never wipes the old results.
2. It tells you to keep your hands off for 3 seconds and measures where each stick rests. That set the dead zone.
3. It asks you to press each control one at a time and records the number the handheld really sends. A control that sends nothing for 15 seconds is marked NO SIGNAL.
4. It saves everything to `result.txt` on the SD card.

What it found:

| Control | What the handheld sends |
| --- | --- |
| B (bottom) | button 0 |
| A (right) | button 1 |
| Y (left) | button 2 |
| X (top) | button 3 |
| L1 / R1 | buttons 4 / 5 |
| START | button 7 |
| MENU | button 8 |
| Left / right stick click | buttons 9 / 10 |
| SELECT | **doesn't exist** on this handheld |
| Left stick | axes 0 (left–right) and 1 (up–down) |
| Right stick | axes 3 and 4 |
| D-pad | axes 6 and 7 |
| L2 / R2 | **axes 2 and 5, not buttons**. They rest at −32767, so the game makes sure they never move the pen |

### Mapping the lights

The LEDs are controlled through files in `/sys/class/led_anim/`. We lit each zone one at a time and looked at which light came on:

| Zone | Where |
| --- | --- |
| `l`, `r` | the rings around the left and right sticks |
| `f1`, `f2` | the pair on the front, under the screen |
| `m`, `rear` | the back. They cast a coloured glow on the desk |

Each zone takes a colour (`RRGGBB`), an effect (off, fade, breathe, steady, blink) and a brightness. The game sets every zone to *steady* and makes its own fades, blinks and rainbows by changing the colour about 25 times a second. It only writes values that actually changed.

### Sound and music

There are no sound files. `device/src/synth.h` makes every sound from scratch, one sample at a time, and streams it to the handheld's own `aplay`:
- a **pencil-on-paper scratch** that gets louder the faster the pen moves,
- a tick (menus), a click (pen down), a whoosh (send), a thud (delete) and two falling notes (error),
- the **reveal**: a swelling rise, a boom and a chord as the art arrives,
- **elevator music**: a cute eight-bar loop in C major at 108 beats a minute, on the start screen and while the artist works.

## How it grew

| When | What happened |
| --- | --- |
| **Early October** | The idea: an Etch A Sketch on a game handheld, with AI as the artist. [PLAN.md](PLAN.md) is the original plan. |
| **October 21** | The node side: the pixel-grid checker, Claude as the artist with retries, and tests. |
| **October 22–25** | The server, a laptop simulator, the 64 × 48 grid, eight colour schemes, and tracing the player's line. |
| **October 28** | Got into the handheld over USB. The hello-world banana, then the full loop: draw → node → art, on the real device. |
| **November** | The gallery, autosave, the dissolve, titles and weak-Wi-Fi fixes. The node vanished and was rebuilt (November 18). |
| **Early December** | Button Test and the real button map, the start screen, menu, sound and music, the send timeline, the recognition step, pen colours and the lights. |

<details>
<summary><b>Early versions</b></summary>

**The first loop on the device (October 28).** The purple border meant the sketch was on its way to the node.

<table>
<tr>
<td align="center"><img src="images/device/apple-drawing.png" width="300" alt="The Brick Pro showing a hand-drawn apple on a white sketch pad"></td>
<td align="center"><img src="images/device/apple-pixel-art.png" width="300" alt="The same Brick Pro showing the apple as pink pixel art on a night-sky background"></td>
</tr>
</table>

**The laptop simulator** (`web/`) let me draw with the keyboard or a game controller before the handheld worked.

<table>
<tr>
<td align="center"><img src="images/results/web-tree-toxic.png" width="420" alt="The laptop simulator: a sketched tree and its toxic-scheme pixel art"></td>
<td align="center"><img src="images/results/web-tree-gothic.png" width="420" alt="The laptop simulator: the same tree sketch in the gothic scheme"></td>
</tr>
<tr><td align="center"><sub>toxic scheme</sub></td><td align="center"><sub>gothic scheme</sub></td></tr>
</table>

**Colour schemes on test sketches.** The sketches were made by a script to look like joystick lines.

<table>
<tr><td align="center"><img src="images/results/flower-sketch.png" width="150" alt="flower sketch"></td><td align="center"><img src="images/results/flower-sketch.png" width="150" alt="flower sketch"></td><td align="center"><img src="images/results/house-sketch.png" width="150" alt="house sketch"></td><td align="center"><img src="images/results/fish-sketch.png" width="150" alt="fish sketch"></td><td align="center"><img src="images/results/star-sketch.png" width="150" alt="star sketch"></td></tr>
<tr><td align="center"><img src="images/results/flower-gothic-art.png" width="150" alt="flower as pixel art in the gothic scheme"><br><sub>gothic</sub></td><td align="center"><img src="images/results/flower-pastel-art.png" width="150" alt="flower as pixel art in the pastel scheme"><br><sub>pastel</sub></td><td align="center"><img src="images/results/house-synthwave-art.png" width="150" alt="house as pixel art in the synthwave scheme"><br><sub>synthwave</sub></td><td align="center"><img src="images/results/fish-mono-art.png" width="150" alt="fish as pixel art in the mono scheme"><br><sub>mono</sub></td><td align="center"><img src="images/results/star-gameboy-art.png" width="150" alt="star as pixel art in the gameboy scheme"><br><sub>gameboy</sub></td></tr>
</table>

</details>

## What you need

| | |
| --- | --- |
| Handheld | TrimUI Brick Pro (stock system, with an SD card) on a Wi-Fi network that doesn't ask for a login page |
| Cloud node | any arm64 or x86 Linux server reachable from the internet. Mine: Oracle Cloud, Ubuntu 24.04, 2 cores, 12 GB |
| On the node | Python 3 (standard library only), `gcc` for building the handheld apps, and [Claude Code](https://claude.com/claude-code) signed in to a Claude account (no API key) |
| Laptop | `adb` and a USB cable to copy the app onto the handheld |

## Run it yourself

<details>
<summary><b>Commands</b></summary>

From the laptop:

```
scripts/forge.sh test               # copy the code to the node and run the tests there
scripts/forge.sh draw sketch.png    # redraw a sketch as pixel art; results land in out/
scripts/forge.sh serve              # run the server on the node, then open http://localhost:8765 for the simulator
scripts/build-device.sh sketch      # build the handheld app on the node (static, arm64) into device/bin/
scripts/build-device.sh buttontest  # the same for Button Test
```

On the node, make a token once and start the server for the handheld:

```
head -c 16 /dev/urandom | od -An -tx1 | tr -d ' \n' > ~/stretch-a-sketch/.token; chmod 600 ~/stretch-a-sketch/.token
setsid nohup sh scripts/start-server.sh > server.log 2>&1 < /dev/null &
```

Onto the handheld (USB, Data mode):
1. Copy `device/StretchSketch/` and the built `device/bin/sketch` to `/mnt/SDCARD/Apps/StretchSketch/`.
2. Put the node's address and the token in `server.conf` there.
3. Restart the handheld so its menu finds the app.

</details>

## Removing it

Delete `/mnt/SDCARD/Apps/StretchSketch/` (and `Apps/ButtonTest/` if you installed it). Your drawings live in that folder's `gallery/`, so copy it first if you want to keep them. The game doesn't change anything else on the handheld. Its lights go back to your own settings every time it closes.

## What's in each folder

| Folder | What's inside |
| --- | --- |
| `device/src/` | The handheld apps in C: `sketch.c` (the game), `led.h` (lights), `synth.h` (sound and music), `font.h` (the pixel font), `banana.h` (the start-screen banana), `simplify.h` (shrinks the pen line), `buttontest.c` (Button Test) |
| `device/StretchSketch/` | The app folder for the handheld: launcher, icon, `send.sh` (talks to the node with `curl`), and a blank `server.conf` |
| `device/ButtonTest/` | The Button Test app folder |
| `src/` | The node in Python: `server.py` (jobs), `artist.py` (the Claude prompts), `pixelgrid.py` (palettes, schemes, checks, rendering), `sketch.py` (pen points → sketch picture) |
| `tests/` | 72 tests for the node code |
| `scripts/` | Build, deploy and icon scripts |
| `web/` | The laptop simulator |
| `CLAUDE.md` | The briefing Claude Code reads before working on this repo |

## Credits

- **[Claude](https://claude.com)** by Anthropic: the artist inside the game, and the co-author of the code (see [AI disclosure](#ai-disclosure)).
- **[Oracle Cloud](https://www.oracle.com/cloud/)**: the node.
- **TrimUI**: the Brick Pro and its LED driver.
- The pixel font, the start-screen banana, every sound and the music were made for this project.
- Inspired by the Etch A Sketch: two knobs, one line.

## Legal notice

This is a student project, not a product. It isn't affiliated with or endorsed by TrimUI, Spin Master (owner of the Etch A Sketch trademark), Anthropic or Oracle. All names belong to their owners. Pictures made in the game are drawn by Claude from the player's own sketch.

## AI disclosure

Stretch a Sketch was made with **Claude Code (Claude Sonnet 5.5)** as co-author. I came up with the idea and the game design, made the decisions, and tested everything on the real handheld. Claude wrote most of the code, the tests and the drafts of this README, which I edited, and it worked out the hardware with me over USB. Every commit names the model in a `Co-Authored-By:` line, as the course requires.

Claude is also **part of the game**: every picture is drawn by Claude, live, through Claude Code on my node.

## License

[MIT](LICENSE). You can use, change and share the code, as long as you keep the copyright notice.

---

Semester project for **PSAM 5600 B: Small Linux Devices, Large Language Models** (Parsons School of Design, Fall 2026). Course index card: [mfadt/sld-fall-2026/projects/floracao111.md](https://github.com/mfadt/sld-fall-2026/blob/main/projects/floracao111.md)
