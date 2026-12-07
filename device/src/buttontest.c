/* Button Test: asks you to press each button and push each stick, one at a time, and records which js button or
 * axis number the Brick Pro really sends for it. It writes the answers to result.txt next to the program, so the
 * mapping in sketch.c can be checked against the hardware instead of guessed.
 *   First:  it asks before starting, so opening it by accident never wipes the saved results: A starts a new test,
 *           B or MENU leaves without touching result.txt (and so does doing nothing for a minute).
 *   Step 0: hands off the pad for 3 seconds, so the resting value of every stick can be measured (this is what
 *           tells us how big the dead zone has to be).
 *   Then:   one prompt per control. A control that sends nothing for 15 seconds is marked NO SIGNAL.
 * Built static like the other apps. It draws straight to /dev/fb0 and reads /dev/input/js0. */
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/joystick.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include "font.h"

static struct fb_var_screeninfo v;
static unsigned W, H;

static uint32_t pack(int r, int g, int b) {
    return ((uint32_t)r >> (8 - v.red.length) << v.red.offset) |
           ((uint32_t)g >> (8 - v.green.length) << v.green.offset) |
           ((uint32_t)b >> (8 - v.blue.length) << v.blue.offset) |
           (v.transp.length ? (0xFFu >> (8 - v.transp.length) << v.transp.offset) : 0);
}
static double now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec / 1e9; }

static void fill_rect(uint32_t *buf, int x, int y, int w, int h, uint32_t c) {
    for (int yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= (int)H) continue;
        for (int xx = x; xx < x + w; xx++) if (xx >= 0 && xx < (int)W) buf[yy * W + xx] = c;
    }
}
static const unsigned char *glyph(char c) {
    for (size_t i = 0; i < sizeof FONT / sizeof FONT[0]; i++) if (FONT[i].c == c) return FONT[i].col;
    return NULL;
}
static int text_width(const char *s, int scale) { int n = (int)strlen(s); return n ? n * 6 * scale - scale : 0; }
static void draw_text(uint32_t *buf, int x, int y, int scale, uint32_t c, const char *s) {
    for (; *s; s++, x += 6 * scale) {
        const unsigned char *g = glyph(*s);
        if (!g) continue;
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if ((g[col] >> row) & 1) fill_rect(buf, x + col * scale, y + row * scale, scale, scale, c);
    }
}
static void centered(uint32_t *buf, int y, int scale, uint32_t c, const char *s) {
    draw_text(buf, ((int)W - text_width(s, scale)) / 2, y, scale, c, s);
}

/* what to ask for, in this order. verb is what goes above the big word. */
static const struct { const char *verb, *label; } STEPS[] = {
    {"PRESS", "A"}, {"PRESS", "B"}, {"PRESS", "X"}, {"PRESS", "Y"},
    {"PRESS", "L1"}, {"PRESS", "R1"}, {"PRESS", "L2"}, {"PRESS", "R2"},
    {"PRESS", "SELECT"}, {"PRESS", "START"}, {"PRESS", "MENU"},
    {"PUSH", "DPAD UP"}, {"PUSH", "DPAD DOWN"}, {"PUSH", "DPAD LEFT"}, {"PUSH", "DPAD RIGHT"},
    {"PUSH", "LEFT STICK UP"}, {"PUSH", "LEFT STICK DOWN"}, {"PUSH", "LEFT STICK LEFT"}, {"PUSH", "LEFT STICK RIGHT"},
    {"PUSH", "RIGHT STICK UP"}, {"PUSH", "RIGHT STICK DOWN"}, {"PUSH", "RIGHT STICK LEFT"}, {"PUSH", "RIGHT STICK RIGHT"},
    {"CLICK", "LEFT STICK IN"}, {"CLICK", "RIGHT STICK IN"},
};
#define NSTEPS ((int)(sizeof STEPS / sizeof STEPS[0]))

static char result[NSTEPS][40];                     /* what each step recorded, for the summary screen */
static int axis[16], held[16], seenLow[16];

/* the pad is "at rest": no button held, sticks and D-pad near the middle, triggers (axes 2 and 5) at their low end */
static int at_rest(void) {
    for (int i = 0; i < 16; i++) if (held[i]) return 0;
    for (int i = 0; i < 16; i++) {
        if (i == 2 || i == 5) { if (seenLow[i] && axis[i] > -20000) return 0; }
        else if (axis[i] > 8000 || axis[i] < -8000) return 0;
    }
    return 1;
}

int main(void) {
    int fb = open("/dev/fb0", O_RDWR);
    struct fb_fix_screeninfo f;
    if (fb < 0 || ioctl(fb, FBIOGET_VSCREENINFO, &v) || ioctl(fb, FBIOGET_FSCREENINFO, &f) || v.bits_per_pixel != 32) { perror("fb"); return 1; }
    W = v.xres; H = v.yres;
    uint8_t *mem = mmap(NULL, (size_t)f.line_length * v.yres_virtual, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
    if (mem == MAP_FAILED) { perror("mmap"); return 1; }
    v.yoffset = 0; ioctl(fb, FBIOPAN_DISPLAY, &v);
    uint32_t *frame = malloc((size_t)W * H * 4);
    int js = open("/dev/input/js0", O_RDONLY | O_NONBLOCK);
    FILE *out = NULL;                                     /* result.txt is only opened (and so emptied) once A is pressed */
    if (js < 0) return 1;

    uint32_t cBg = pack(22, 22, 30), cWhite = pack(255, 255, 255), cDim = pack(130, 130, 130);
    uint32_t cGreen = pack(70, 210, 120), cOrange = pack(255, 138, 31), cBlue = pack(31, 143, 255);
    int asking = 1;                                       /* the "start a new test?" question comes first */
    int step = -1, captured = 0, finished = 0;            /* step -1 is the 3 second "hands off" measurement */
    double begin = now(), stepStart = begin, capturedAt = 0, finishedAt = 0;
    int lo[16], hi[16], moves[16] = {0};
    for (int i = 0; i < 16; i++) { lo[i] = 99999; hi[i] = -99999; }
    char note[64] = "";

    for (;;) {
        double t = now();
        struct js_event e;
        while (read(js, &e, sizeof e) == sizeof e) {
            int type = e.type & ~JS_EVENT_INIT, init = e.type & JS_EVENT_INIT;
            if (e.number >= 16) continue;
            if (asking) {                                 /* only A (button 1) starts; B (0) or MENU (8) leaves */
                if (type == JS_EVENT_AXIS) { axis[e.number] = e.value; if (e.value < -20000) seenLow[e.number] = 1; }
                else if (type == JS_EVENT_BUTTON) {
                    held[e.number] = e.value;
                    if (!init && e.value == 1 && e.number == 1) {
                        out = fopen("result.txt", "w");
                        if (!out) return 1;
                        asking = 0; begin = stepStart = t;
                    } else if (!init && e.value == 1 && (e.number == 0 || e.number == 8)) return 0;
                }
                continue;
            }
            if (type == JS_EVENT_AXIS) {
                axis[e.number] = e.value;
                if (e.value < -20000) seenLow[e.number] = 1;
                if (step < 0) {                           /* hands off: keep the range of every axis */
                    if (e.value < lo[e.number]) lo[e.number] = e.value;
                    if (e.value > hi[e.number]) hi[e.number] = e.value;
                    if (!init) moves[e.number]++;
                } else if (!init && !captured && !finished) {
                    int n = e.number, q = (n == 2 || n == 5) ? e.value > -16000 : (e.value > 18000 || e.value < -18000);
                    if (q) {
                        snprintf(result[step], sizeof result[step], "AXIS %d %s", n, e.value > 0 ? "PLUS" : "MINUS");
                        fprintf(out, "%s %s -> axis %d, value %d\n", STEPS[step].verb, STEPS[step].label, n, e.value);
                        fflush(out); captured = 1; capturedAt = t;
                    }
                }
            } else if (type == JS_EVENT_BUTTON) {
                held[e.number] = e.value;
                if (!init && e.value == 1 && step >= 0 && !captured && !finished) {
                    snprintf(result[step], sizeof result[step], "BUTTON %d", e.number);
                    fprintf(out, "%s %s -> button %d\n", STEPS[step].verb, STEPS[step].label, e.number);
                    fflush(out); captured = 1; capturedAt = t;
                } else if (!init && e.value == 1 && finished && t - finishedAt > 2) return 0;   /* any button leaves the summary */
            }
        }

        if (asking && t - begin > 60) return 0;           /* nobody answered: leave the saved results alone */
        if (asking) {
        } else if (step < 0 && t - begin >= 3) {                 /* hands-off measurement done: log it, start the prompts */
            for (int i = 0; i < 8; i++)
                if (hi[i] > -99999) fprintf(out, "rest axis %d: range %d to %d, %d changes\n", i, lo[i], hi[i], moves[i]);
            fflush(out);
            step = 0; stepStart = t;
        } else if (step >= 0 && !finished) {
            if (!captured && t - stepStart > 15) {
                snprintf(result[step], sizeof result[step], "NO SIGNAL");
                fprintf(out, "%s %s -> NO SIGNAL\n", STEPS[step].verb, STEPS[step].label); fflush(out);
                captured = 1; capturedAt = t;
            }
            if (captured && t - capturedAt > 0.5 && (at_rest() || t - capturedAt > 5)) {
                snprintf(note, sizeof note, "%s", result[step]);
                captured = 0; step++; stepStart = t;
                if (step >= NSTEPS) { finished = 1; finishedAt = t; fputs("done\n", out); fflush(out); }
            }
        }
        if (!asking && t - begin > 600) return 0;
        if (finished && t - finishedAt > 120) return 0;

        for (size_t i = 0; i < (size_t)W * H; i++) frame[i] = cBg;
        if (asking) {
            centered(frame, 60, 4, cDim, "BUTTON TEST");
            centered(frame, 250, 6, cWhite, "START A NEW TEST?");
            centered(frame, 360, 3, cOrange, "THIS REPLACES THE SAVED RESULTS");
            centered(frame, 500, 4, cGreen, "A: START");
            centered(frame, 570, 4, cDim, "B: LEAVE");
        } else if (step < 0) {
            centered(frame, 60, 4, cDim, "BUTTON TEST");
            centered(frame, 280, 8, cWhite, "HANDS OFF");
            centered(frame, 400, 3, cDim, "LET GO OF EVERYTHING FOR 3 SECONDS");
            fill_rect(frame, 262, 520, (int)(500 * (t - begin) / 3), 20, cBlue);
        } else if (!finished) {
            char head[32]; snprintf(head, sizeof head, "STEP %d OF %d", step + 1, NSTEPS);
            centered(frame, 50, 3, cDim, head);
            centered(frame, 190, 5, cDim, STEPS[step].verb);
            centered(frame, 270, text_width(STEPS[step].label, 8) < 900 ? 8 : 6, captured ? cGreen : cWhite, STEPS[step].label);
            if (captured) {
                char got[64]; snprintf(got, sizeof got, "GOT: %s", result[step]);
                centered(frame, 430, 5, cGreen, got);
            } else {
                int w = (int)(500 * (15 - (t - stepStart)) / 15); if (w < 0) w = 0;
                fill_rect(frame, 262, 520, w, 14, cOrange);
                centered(frame, 560, 2, cDim, "NOTHING HAPPENING FOR 15 SECONDS SKIPS IT");
            }
            if (note[0]) { char last[64]; snprintf(last, sizeof last, "LAST: %s", note); draw_text(frame, 40, (int)H - 50, 3, cDim, last); }
        } else {
            centered(frame, 30, 5, cGreen, "ALL DONE");
            for (int i = 0; i < NSTEPS; i++) {
                int col = i / 13, row = i % 13;
                char line[128]; snprintf(line, sizeof line, "%s: %s", STEPS[i].label, result[i]);
                draw_text(frame, 40 + col * 500, 130 + row * 40, 2, strstr(result[i], "NO") == result[i] ? cOrange : cWhite, line);
            }
            centered(frame, (int)H - 50, 2, cDim, "PRESS ANY BUTTON TO LEAVE");
        }
        for (unsigned row = 0; row < H; row++) memcpy(mem + (size_t)row * f.line_length, frame + (size_t)row * W, (size_t)W * 4);
        usleep(30000);
    }
}
