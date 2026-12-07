# Stretch a Sketch: project plan

*Draw a rough line. The AI stretches it into 90s pixel art.*

> [!NOTE]
> This is the original plan from October, kept as it was written. For what was actually built, see the [README](README.md).

PSAM 5600 B, Fall 2026. Device: TrimUI Brick Pro. Co-author: Claude Sonnet 5.5 (via Claude Code).

## Idea

An Etch A Sketch for a retro Linux handheld. Draw with the two joysticks, and the app turns every sketch into 90s video-game pixel art. The buttons let you customize the look.

The art stays true to what you drew: Claude colours in and shades your lines where you put them. It does not redraw your subject or add parts you did not draw. It may add a background.

The Brick Pro is a game handheld with no drawing tool and no AI. This project makes it do something it was never meant to do, using the two sticks the way an Etch A Sketch uses its two knobs. The output is the kind of art the handheld's own games are made of.

Like the toy, you draw one continuous line and can't lift the pen. Before the pen goes down you can move it anywhere to choose where the line starts, and either stick can move the pen in any direction, so diagonals are easy. The AI has to make sense of that single wiggly line, and that limit is part of the fun.

### What it looks like

<table>
<tr>
<td align="center"><img src="images/etch-taj-mahal.jpg" width="260" alt="A red Etch A Sketch with a detailed drawing of the Taj Mahal"></td>
<td align="center"><img src="images/banana-scribble.svg" width="260" alt="A rough single-line scribble of a banana on an Etch A Sketch-gray screen"></td>
<td align="center"><img src="images/banana-pixel.svg" width="260" alt="A clean bright yellow 16-bit style pixel banana on a black background"></td>
</tr>
<tr>
<td align="center"><b>1. The toy</b><br>Two knobs, one line</td>
<td align="center"><b>2. A rough scribble</b><br>What you draw</td>
<td align="center"><b>3. What the app makes</b><br>90s pixel art</td>
</tr>
</table>

These are illustrations of the idea, not output from this project. The scribble and the pixel banana are mock-ups made for this plan.

## Customizing with the buttons

The app always makes 90s-style pixel art, and the buttons change how it looks:

- **Color scheme.** Eight moods to rotate through or pick with a key: bright classic, dark gothic, grayscale, pastel, Game Boy green, synthwave, sepia and toxic neon. Left on random, each drawing gets a surprise.
- **Pixel size.** Chunky 32 by 24 or fine 64 by 48.
- **Outline and shading.** Turn the dark outline and the shading tones on or off.
- **Subject.** A single sprite, an item, or a small scene.
- **Background.** Black, a flat color, or transparent.

## How it works

```
 Brick Pro                 Oracle cloud node            Claude
 ---------                 -----------------            ------
 sticks draw a sketch --> receives the sketch  -->  looks at it and draws
 buttons pick options      asks Claude               it as a pixel grid
 shows the result     <--  renders the grid     <--
```

1. **Handheld app.** A small native app. Left stick moves the pen horizontally, right stick vertically. Buttons change the options, send the sketch, and clear the screen.
2. **Node server.** Runs on my Oracle cloud node. It receives the sketch and asks Claude Code, running on the node and signed in with my Claude Pro account, to look at it and reply with a pixel grid in the chosen color scheme. It is shown the sketch as a map of grid cells and told to trace it.
3. **Claude (Sonnet 5.5).** Looks at the sketch and draws it as a 64 by 48 grid of palette codes, like a sprite. A language model writes pixel art well because pixel art is just a small grid.
4. **Render.** The node checks that the picture still follows the player's lines and added nothing (retrying if not), fixes small counting slips (a row off by one pixel), retries if it is badly wrong, enforces the palette, and renders it as a crisp image with the same look every time, then sends it back to the handheld.
5. **Own language model (later).** Once the node hosts its own small model in Week 11, it can handle side jobs such as naming each picture.

The node side is built and tested with test sketches (banana, star, house, fish, flower, tree): each came back valid with its own colors and background, usually in one to three minutes at low effort. The server, the handheld app and the device deploy are now built too, and a hand-drawn apple has gone the whole way from the handheld to the node and back. I still need to try more sketches on the device. If my Pro plan's limits or terms get in the way, the node can use a pay-as-you-go API key instead without changing the rest of the design.

The node and the handheld are both arm64, so code built on the node runs on the handheld.

## What the node does

- **Relay.** The handheld sends the sketch to the node, the node asks Claude and returns the finished image. This keeps my login off the device and lets the node add the prompt, check the grid, cache results, and rate-limit requests.
- **Build machine.** The handheld app is written and compiled on the node.
- **Own model (later).** A small language model hosted on the node for side jobs.

## Build and deploy

1. Write and compile the app on the node (arm64).
2. Copy it to my laptop, then onto the handheld's SD card with `adb` over USB (Data mode). Wi-Fi scans and SSH never found the handheld, so USB is the way in.
3. Launch it from the Brick Pro's stock menu. I run this step myself.

Both machines are arm64, but the handheld runs an older Linux (glibc 2.33) than the node (2.39), so a program built normally on the node will not start there. The app is linked statically to avoid that. A tiny "hello world" went through the same pipeline first and worked, then the real app.

## Steps

1. ~~Drawing canvas prototype on my laptop.~~ Done.
2. ~~Node server that asks Claude to turn a sketch into a pixel grid, and renders it.~~ Done.
3. ~~Get the app running on the Brick Pro.~~ Done.
4. ~~Connect the handheld to the node, end to end.~~ Done: draw, send, wait, see the art on the handheld.
5. Add the button options, and the self-hosted model on the node for side jobs.
6. Documentation, license, and a tagged release.

## Prior art

Turning a sketch into an AI image is not new. Phone and web tools like [Krea](https://www.krea.ai/apps/sketch-to-image), [Scribble Diffusion](https://creati.ai/ai-tools/scribble-diffusion/), SketchAI and Canva already do it. I could not find one that runs on a retro Linux handheld, draws with two joysticks, or always outputs 90s pixel art.

Related work:

- [TekaSketch](https://www.yankodesign.com/2025/10/01/this-diy-raspberry-pi-camera-turns-your-photos-into-automated-etch-a-sketch-art/) turns photos into Etch A Sketch drawings, the opposite direction.
- [SandSketch](https://forum.v1e.com/t/sandtable-etch-a-sketch/42882) drives a sand table with the two sticks of a controller.
- [trimui-brick-chrome](https://github.com/vhu231/trimui-brick-chrome) runs Chrome on the Brick Pro. It is a foundation others could build on, not what this project does.

## Image credits

- The toy (Etch A Sketch with a Taj Mahal drawing): "Taj Mahal drawing on an Etch-A-Sketch" by Etcha, [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0), via [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Taj_Mahal_drawing_on_an_Etch-A-Sketch.jpg). Etch A Sketch is a trademark of its owner.
- Banana scribble and pixel banana: made for this project.

## Attribution

All work is co-authored with Claude Sonnet 5.5 (via Claude Code). Commits carry `Co-Authored-By:` trailers, and session transcripts are kept.
