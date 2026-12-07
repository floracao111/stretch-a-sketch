/* Stretch a Sketch, stage 5: draw with the stick, send the line to the node, show the pixel art that comes back.
 * Straight to /dev/fb0 and /dev/input/js0, so it needs no libraries (it is built static).
 *   A (right face button)  first press: put the pen down at the blue pointer. Second press: send the drawing.
 *   B (bottom face button) clear (after the art is shown, A or B starts a new drawing)
 *   Y (left face button)   with the art on screen: draw the same sketch again, a fresh picture (a new color scheme)
 *   X (top face button)    open the gallery. Every finished drawing is kept in gallery/ on the SD card, with the
 *     fun title Claude gave it. The art arrives by dissolving out of your sketch, cell by cell.
 *     gallery grid: D-pad or a stick moves the frame, L1/R1 turn the page, A opens a picture full size,
 *       X asks "delete this picture?" in a popup (A deletes, B or X keeps it), B goes back
 *     full size: the sketch dissolves into the art, and a small copy of the sketch stays in the corner;
 *       left/right (D-pad, stick, L1/R1) flips pictures, Y plays the dissolve again, X asks to delete, B goes back
 *   The game opens on a landing page (press A to start). Sound: a pencil scratch follows the pen, effects mark the
 *   buttons and the reveal, and cute elevator music plays on the landing page and while a drawing is being made.
 *   START (button 7) or MENU (8): open the menu: RESUME, CONTROLS (the buttons for this screen, then what the border
 *     colours mean), SOUND ON/OFF and QUIT GAME (asks first). A small bar along the bottom always says what the buttons do right now.
 *   hold L1 and R1 together for 1.5 seconds to quit
 * Sticks: left stick = axes 0,1; right stick = axes 3,4; D-pad = axes 6,7. Axes 2 and 5 are the L2/R2 triggers,
 * which rest at -32767, so they must never move the pointer.
 * The border shows the mode: blue = choose a start point, red = drawing, purple = waiting for the node, orange = error.
 * Sending is done by send.sh (curl): it writes points.json's reply into grid.txt and its progress into state.txt.
 * The server address and token live in server.conf, so they can change without rebuilding. */
#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/joystick.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "font.h"
#include "simplify.h"
#include "banana.h"      /* the picture on the landing page */
#include "synth.h"
#include "led.h"       /* the lights on the handheld */

#define MAX_POINTS 4500
#define MIN_STEP 3.0f
#define SPEED 144.0f       /* screen pixels per second: the simulator's 90 on a 640 wide pad, scaled to 1024 */
#define DEAD 0.25f
#define GALLERY_DIR "gallery"   /* one folder per finished drawing: gallery/0001/points.json and grid.txt */
#define MAX_GALLERY 512
/* js button numbers, measured on this handheld with the Button Test app (2026-12-02): B 0, A 1, Y 2, X 3, L1 4, R1 5,
 * START 7, MENU 8, left stick click 9, right stick click 10. There is no SELECT. L2 and R2 are axes 2 and 5, not buttons. */
#define BTN_PEN 1
#define BTN_CLEAR 0
#define BTN_GALLERY 3     /* X, the top face button */
#define BTN_VIEW 2        /* Y, the left face button */
#define BTN_L1 4
#define BTN_R1 5
#define BTN_HELP 7        /* START */
#define BTN_MENU 8        /* MENU: opens the help too */

/* the pen colours, picked with L1 and R1 while drawing. led is how each shows on the lights (black shows as white) */
static const struct { const char *name; int r, g, b; unsigned led; } INKS[] = {
    {"BLACK", 43, 43, 43, 0xFFFFFF}, {"RED", 232, 48, 63, 0xFF0010}, {"ORANGE", 255, 138, 31, 0xFF5000},
    {"YELLOW", 242, 183, 5, 0xFFC000}, {"GREEN", 46, 184, 74, 0x00FF20}, {"BLUE", 31, 123, 255, 0x0040FF},
    {"PURPLE", 138, 63, 252, 0x8000FF}, {"PINK", 255, 79, 160, 0xFF2080},
};
#define NINKS ((int)(sizeof INKS / sizeof INKS[0]))
static uint32_t inkCol[NINKS];                            /* the same colours, packed for the screen */

/* the pen colour nearest to an RRGGBB value (a saved drawing names its colours that way) */
static int ink_index(unsigned rgb) {
    int best = 0; long bestD = -1;
    for (int k = 0; k < NINKS; k++) {
        long dr = (long)(rgb >> 16 & 255) - INKS[k].r, dg = (long)(rgb >> 8 & 255) - INKS[k].g, db = (long)(rgb & 255) - INKS[k].b;
        long d = dr * dr + dg * dg + db * db;
        if (bestD < 0 || d < bestD) { bestD = d; best = k; }
    }
    return best;
}

static struct fb_var_screeninfo v;
static uint32_t *paper, *frame, *shown, *view, *viewSketch, *inset;   /* view is the art of the picture being looked at */
static unsigned W, H;

static uint32_t pack(int r, int g, int b) {
    return ((uint32_t)r >> (8 - v.red.length) << v.red.offset) |
           ((uint32_t)g >> (8 - v.green.length) << v.green.offset) |
           ((uint32_t)b >> (8 - v.blue.length) << v.blue.offset) |
           (v.transp.length ? (0xFFu >> (8 - v.transp.length) << v.transp.offset) : 0);
}

static double now(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static void fill_disc(uint32_t *buf, float cx, float cy, float r, uint32_t c) {
    int x0 = (int)floorf(cx - r), x1 = (int)ceilf(cx + r), y0 = (int)floorf(cy - r), y1 = (int)ceilf(cy + r);
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= (int)H) continue;
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= (int)W) continue;
            float dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= r * r) buf[y * W + x] = c;
        }
    }
}

static void ring(uint32_t *buf, float cx, float cy, float r, float w, uint32_t c) {
    int x0 = (int)(cx - r - w), x1 = (int)(cx + r + w), y0 = (int)(cy - r - w), y1 = (int)(cy + r + w);
    for (int y = y0; y <= y1; y++) {
        if (y < 0 || y >= (int)H) continue;
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || x >= (int)W) continue;
            float d = hypotf(x - cx, y - cy);
            if (fabsf(d - r) <= w / 2) buf[y * W + x] = c;
        }
    }
}

static void line(uint32_t *buf, float x0, float y0, float x1, float y1, float r, uint32_t c) {
    float len = hypotf(x1 - x0, y1 - y0);
    int n = (int)len + 1;
    for (int i = 0; i <= n; i++) fill_disc(buf, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, r, c);
}

static void border(uint32_t *buf, int w, uint32_t c) {
    for (unsigned y = 0; y < H; y++)
        for (unsigned x = 0; x < W; x++)
            if (x < (unsigned)w || y < (unsigned)w || x >= W - w || y >= H - w) buf[y * W + x] = c;
}

/* a stick's push (-1..1 per axis) with a round dead zone, so drift is ignored and any angle works */
static void stick(float ax, float ay, float *ox, float *oy) {
    float m = hypotf(ax, ay);
    if (m < DEAD) { *ox = *oy = 0; return; }
    float k = fminf(1.0f, (m - DEAD) / (1.0f - DEAD)) / m;
    *ox = ax * k; *oy = ay * k;
}

static float px[MAX_POINTS + 2], py[MAX_POINTS + 2];
static unsigned char pc[MAX_POINTS + 2];                 /* pen colour of each point: the line from point i-1 to i has colour pc[i] */
static int npts = 0;

/* the node's art as text ("P <code> <rrggbb>" and "R <64 codes>" lines), scaled up to fill the screen */
static int load_grid_sized(const char *path, uint32_t *out, unsigned ow, unsigned oh) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    uint32_t color[256] = {0};
    char row[48][96]; int nrows = 0; char text[160];
    while (fgets(text, sizeof text, f)) {
        unsigned rgb;
        if (text[0] == 'P' && text[1] == ' ' && text[2] && sscanf(text + 4, "%x", &rgb) == 1)
            color[(unsigned char)text[2]] = pack(rgb >> 16, (rgb >> 8) & 255, rgb & 255);
        else if (text[0] == 'R' && text[1] == ' ' && nrows < 48 && strlen(text + 2) >= 64) {
            memcpy(row[nrows], text + 2, 64); nrows++;
        }
    }
    fclose(f);
    if (nrows != 48) return -1;
    for (unsigned y = 0; y < oh; y++)
        for (unsigned x = 0; x < ow; x++)
            out[y * ow + x] = color[(unsigned char)row[y * 48 / oh][x * 64 / ow]];
    return 0;
}

static int load_grid(const char *path, uint32_t *out) { return load_grid_sized(path, out, W, H); }

#define THUMB_W 192            /* exactly 3x the 64 by 48 art, so thumbnails stay crisp */
#define THUMB_H 144
#define COLS 4
#define ROWS 3

static void frame_rect(uint32_t *buf, int x, int y, int w, int h, int t, uint32_t c) {
    for (int yy = y; yy < y + h; yy++) {
        if (yy < 0 || yy >= (int)H) continue;
        for (int xx = x; xx < x + w; xx++)
            if (xx >= 0 && xx < (int)W && (yy < y + t || yy >= y + h - t || xx < x + t || xx >= x + w - t)) buf[yy * W + xx] = c;
    }
}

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

/* The help screen (START). Page 1 lists the buttons for the screen you came from, page 2 explains the border colours.
 * phase is the app's phase: 0 drawing, 1 sending, 2 showing, 3 gallery grid, 4 full size. Only letters, digits and
 * ! ? . , ' - : & are in the font, so the wording sticks to those. */
static void help_row(uint32_t *buf, int y, const char *key, const char *text, uint32_t color) {
    uint32_t white = pack(255, 255, 255);
    fill_rect(buf, 60, y - 8, 200, 38, color);
    draw_text(buf, 60 + (200 - text_width(key, 3)) / 2, y, 3, white, key);
    if (text[0]) draw_text(buf, 290, y, 3, white, text);
}

/* a centred popup over a dimmed screen: a question, an optional line under it (orange), a grey warning, and two buttons */
static void draw_popup(uint32_t *buf, const char *ask, const char *detail, const char *warn, const char *yes, const char *no) {
    uint32_t bg = pack(22, 22, 30), white = pack(255, 255, 255), dim = pack(160, 160, 170);
    uint32_t red = pack(255, 46, 99), blue = pack(31, 143, 255), orange = pack(255, 138, 31);
    for (size_t i = 0; i < (size_t)W * H; i++) buf[i] = ((buf[i] >> 1) & 0x7F7F7F7Fu) | (buf[i] & 0xFF000000u);
    int bw = 760, bh = 320, bx = ((int)W - bw) / 2, by = ((int)H - bh) / 2;
    fill_rect(buf, bx, by, bw, bh, bg);
    frame_rect(buf, bx, by, bw, bh, 6, orange);
    draw_text(buf, ((int)W - text_width(ask, 4)) / 2, by + 36, 4, white, ask);
    if (detail[0]) draw_text(buf, ((int)W - text_width(detail, 3)) / 2, by + 106, 3, orange, detail);
    draw_text(buf, ((int)W - text_width(warn, 2)) / 2, by + 156, 2, dim, warn);
    fill_rect(buf, bx + 50, by + 218, 300, 56, red);
    draw_text(buf, bx + 50 + (300 - text_width(yes, 3)) / 2, by + 218 + 17, 3, white, yes);
    fill_rect(buf, bx + bw - 350, by + 218, 300, 56, blue);
    draw_text(buf, bx + bw - 350 + (300 - text_width(no, 3)) / 2, by + 218 + 17, 3, white, no);
}
static void draw_confirm(uint32_t *buf, const char *title) {
    draw_popup(buf, "DELETE THIS PICTURE?", title, "THIS CANNOT BE UNDONE", "A  YES, DELETE", "B  NO, KEEP IT");
}

static void draw_help(uint32_t *buf, int phase, int page) {
    if (phase > 4) phase = 0;                              /* from the landing page, show the drawing controls */
    uint32_t bg = pack(22, 22, 30), white = pack(255, 255, 255), dim = pack(130, 130, 130), grey = pack(70, 70, 90);
    uint32_t blue = pack(31, 143, 255), red = pack(255, 46, 99), purple = pack(138, 63, 252), orange = pack(255, 138, 31);
    static const char *names[] = {"DRAWING", "WAITING", "YOUR PICTURE", "THE GALLERY", "FULL SIZE"};
    for (size_t i = 0; i < (size_t)W * H; i++) buf[i] = bg;
    int y = 150, step = 54;
    if (page == 0) {
        char title[40]; snprintf(title, sizeof title, "CONTROLS - %s", names[phase]);
        draw_text(buf, 60, 48, 5, white, title);
        if (phase == 0) {
            help_row(buf, y, "STICKS", "MOVE THE PEN", grey); y += step;
            help_row(buf, y, "A", "PEN DOWN, A AGAIN TO SEND", blue); y += step;
            help_row(buf, y, "B", "CLEAR THE PAGE", blue); y += step;
            help_row(buf, y, "L1 R1", "CHANGE THE PEN COLOUR", grey); y += step;
            help_row(buf, y, "X", "OPEN THE GALLERY", blue); y += step;
            help_row(buf, y, "START", "OPEN THE MENU", grey);
        } else if (phase == 1) {
            help_row(buf, y, "WAIT", "THE ARTIST TAKES ABOUT A MINUTE", grey); y += step;
            help_row(buf, y, "B", "CANCEL AND GO BACK TO THE SKETCH", blue); y += step;
            help_row(buf, y, "", "YOUR DRAWING IS SAVED ON THE DEVICE", grey); y += step;
            help_row(buf, y, "START", "OPEN THE MENU", grey);
        } else if (phase == 2) {
            help_row(buf, y, "Y", "DRAW THE SAME SKETCH AGAIN", blue); y += step;
            help_row(buf, y, "A OR B", "START A NEW DRAWING", blue); y += step;
            help_row(buf, y, "X", "OPEN THE GALLERY", blue); y += step;
            help_row(buf, y, "START", "OPEN THE MENU", grey);
        } else if (phase == 3) {
            help_row(buf, y, "STICKS", "MOVE THE SELECTION", grey); y += step;
            help_row(buf, y, "A", "OPEN IT FULL SIZE", blue); y += step;
            help_row(buf, y, "L1 R1", "TURN THE PAGE", grey); y += step;
            help_row(buf, y, "X", "DELETE IT, THEN A TO CONFIRM", blue); y += step;
            help_row(buf, y, "B", "BACK TO YOUR DRAWING", blue); y += step;
            help_row(buf, y, "START", "OPEN THE MENU", grey);
        } else {
            help_row(buf, y, "STICKS", "FLIP THROUGH THE PICTURES", grey); y += step;
            help_row(buf, y, "Y", "REPLAY THE DISSOLVE", blue); y += step;
            help_row(buf, y, "X", "DELETE IT, THEN A TO CONFIRM", blue); y += step;
            help_row(buf, y, "B", "BACK TO THE GALLERY", blue); y += step;
            help_row(buf, y, "START", "OPEN THE MENU", grey);
        }
    } else {
        draw_text(buf, 60, 48, 5, white, "THE BORDER");
        help_row(buf, y, "BLUE", "PICK WHERE TO START", blue); y += step;
        help_row(buf, y, "RED", "THE PEN IS DOWN, DRAWING", red); y += step;
        help_row(buf, y, "PURPLE", "SENT, THE ARTIST IS WORKING", purple); y += step;
        help_row(buf, y, "ORANGE", "SOMETHING WENT WRONG, TRY AGAIN", orange); y += step + 24;
        draw_text(buf, 60, y, 3, dim, "YOUR DRAWING SAVES ITSELF EVERY FEW SECONDS"); y += 40;
        draw_text(buf, 60, y, 3, dim, "THE WI-FI MUST NOT ASK FOR A LOGIN"); y += 40;
        draw_text(buf, 60, y, 3, dim, "TO QUIT, HOLD L1 AND R1 TOGETHER");
    }
    char foot[24]; snprintf(foot, sizeof foot, "PAGE %d OF 2", page + 1);
    draw_text(buf, 60, (int)H - 110, 3, dim, foot);
    draw_text(buf, 60, (int)H - 70, 3, white, "A: NEXT PAGE   B: BACK TO THE MENU");
}

/* The menu (START or MENU): RESUME, CONTROLS (the two guide pages) and QUIT GAME, which asks first. */
static void draw_menu(uint32_t *buf, int sel, int quitAsk, int sound) {
    uint32_t bg = pack(22, 22, 30), white = pack(255, 255, 255), dim = pack(130, 130, 130);
    uint32_t blue = pack(31, 143, 255), slot = pack(52, 52, 68);
    const char *items[4] = {"RESUME", "CONTROLS", sound ? "SOUND: ON" : "SOUND: OFF", "QUIT GAME"};
    for (size_t i = 0; i < (size_t)W * H; i++) buf[i] = bg;
    draw_text(buf, ((int)W - text_width("MENU", 7)) / 2, 60, 7, white, "MENU");
    for (int i = 0; i < 4; i++) {
        int y = 190 + i * 92;
        fill_rect(buf, 262, y, 500, 76, i == sel ? blue : slot);
        draw_text(buf, ((int)W - text_width(items[i], 5)) / 2, y + 20, 5, i == sel ? white : dim, items[i]);
    }
    const char *foot = "UP DOWN: CHOOSE   A: SELECT   B: RESUME";
    draw_text(buf, ((int)W - text_width(foot, 3)) / 2, (int)H - 70, 3, dim, foot);
    if (quitAsk) draw_popup(buf, "QUIT THE GAME?", "", "YOUR DRAWING IS SAVED", "A  YES, QUIT", "B  NO, STAY");
}

/* The small bar along the bottom: what the buttons do right now. phase: 0 drawing, 1 sending, 2 showing, 3 grid, 4 full size.
 * While there is an error message to show, it takes the bar over in orange. */
static void draw_bar(uint32_t *buf, int phase, int penDown, int npts, const char *err, int pen) {
    uint32_t bg = pack(22, 22, 30), dim = pack(130, 130, 130), orange = pack(255, 138, 31), ink = pack(22, 22, 30);
    const char *text;
    if (err && err[0]) {
        fill_rect(buf, 0, (int)H - 34, (int)W, 34, orange);
        draw_text(buf, 24, (int)H - 28, 2, ink, err);
        return;
    }
    if (phase == 0) text = !penDown ? "A: PEN DOWN   B: CLEAR   X: GALLERY   START: MENU"
                         : npts < 20 ? "KEEP DRAWING, THEN A: SEND   B: CLEAR   START: MENU"
                         : "A: SEND   B: CLEAR   X: GALLERY   START: MENU";
    else if (phase == 1) text = "B: CANCEL   START: MENU";
    else if (phase == 2) text = "Y: DRAW IT AGAIN   A OR B: NEW DRAWING   X: GALLERY   START: MENU";
    else if (phase == 5) text = "A: START   X: GALLERY   START: MENU";
    else if (phase == 3) text = "STICK: MOVE   A: OPEN   X: DELETE   L1 R1: PAGE   B: BACK";
    else text = "LEFT RIGHT: FLIP   Y: REPLAY   X: DELETE   B: BACK";
    if (phase >= 2) fill_rect(buf, 0, (int)H - 34, (int)W, 34, bg);     /* a dark strip on the art and gallery screens */
    draw_text(buf, 24, (int)H - 28, 2, dim, text);
    if (phase == 0) {                                     /* the pen colours, as a row of pixel tiles: L1 [colours] R1 */
        int x = (int)W - 24 - (22 + 10 + NINKS * 26 + 6 + 22), yb = (int)H - 30;
        draw_text(buf, x, (int)H - 28, 2, dim, "L1"); x += 22 + 10;
        for (int k = 0; k < NINKS; k++, x += 26) {
            uint32_t c = pack(INKS[k].r, INKS[k].g, INKS[k].b);
            if (k == pen) { fill_rect(buf, x - 4, yb - 6, 28, 30, pack(255, 255, 255)); fill_rect(buf, x - 1, yb - 3, 22, 24, c); }
            else { fill_rect(buf, x, yb + 4, 20, 20, pack(43, 43, 43)); fill_rect(buf, x + 2, yb + 6, 16, 16, c); }
        }
        draw_text(buf, x + 6, (int)H - 28, 2, dim, "R1");
    }
}

/* turn send.sh's last words into something a person can act on */
static void friendly_error(const char *state, char *out, size_t n) {
    if (strstr(state, "cannot reach")) snprintf(out, n, "NO WI-FI, OR THE SERVER CAN'T BE REACHED. CHECK THE WI-FI, THEN A TO TRY AGAIN");
    else if (strstr(state, "login page")) snprintf(out, n, "THIS WI-FI WANTS A LOGIN PAGE. JOIN A NETWORK WITHOUT ONE");
    else if (strstr(state, "busy")) snprintf(out, n, "THE ARTIST IS BUSY. WAIT A MINUTE, THEN A TO TRY AGAIN");
    else if (strstr(state, "token")) snprintf(out, n, "THE SERVER REFUSED THE TOKEN. CHECK SERVER.CONF");
    else if (strstr(state, "timed out")) snprintf(out, n, "THE ARTIST TOOK TOO LONG. A TO TRY AGAIN");
    else snprintf(out, n, "SOMETHING WENT WRONG, A TO TRY AGAIN. %.40s", state + (strncmp(state, "error ", 6) == 0 ? 6 : 0));
    for (char *c = out; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
}

/* the title is the "T <title>" line at the top of the node's art file */
static void read_title(const char *path, char *out, size_t n) {
    out[0] = 0;
    FILE *f = fopen(path, "r");
    if (!f) return;
    char text[160];
    while (fgets(text, sizeof text, f))
        if (text[0] == 'T' && text[1] == ' ') {
            size_t len = strcspn(text + 2, "\r\n");
            if (len > n - 1) len = n - 1;
            memcpy(out, text + 2, len); out[len] = 0;
            break;
        }
    fclose(f);
}

/* The dissolve from the sketch to the art: every 16 pixel cell of the art has a moment it flips, mostly random,
 * but later further down the screen, so the colour spreads over the sketch from top to bottom. */
static void make_thresholds(float *thr, unsigned seed) {
    unsigned s = seed * 2654435761u + 12345u;
    for (int i = 0; i < 64 * 48; i++) {
        s = s * 1664525u + 1013904223u;
        thr[i] = 0.55f * ((s >> 8) / 16777216.0f) + 0.45f * ((i / 64) / 47.0f);
    }
}

static void compose_morph(uint32_t *dst, const uint32_t *from, const uint32_t *to, float p, const float *thr) {
    if (W % 64 || H % 48) { memcpy(dst, to, (size_t)W * H * 4); return; }
    int cw = W / 64, ch = H / 48;
    for (int cy = 0; cy < 48; cy++)
        for (int cx = 0; cx < 64; cx++) {
            const uint32_t *src = p > thr[cy * 64 + cx] ? to : from;
            for (int row = 0; row < ch; row++)
                memcpy(dst + (size_t)(cy * ch + row) * W + cx * cw, src + (size_t)(cy * ch + row) * W + cx * cw, (size_t)cw * 4);
        }
}

/* a small copy of a screen-sized picture, each pixel the average of the block it covers */
static void downscale_avg(const uint32_t *src, uint32_t *dst, int dw, int dh) {
    for (int dy = 0; dy < dh; dy++)
        for (int dx = 0; dx < dw; dx++) {
            int x0 = dx * W / dw, x1 = (dx + 1) * W / dw, y0 = dy * H / dh, y1 = (dy + 1) * H / dh;
            unsigned sum[4] = {0, 0, 0, 0}; int n = 0;
            for (int yy = y0; yy < y1; yy++)
                for (int xx = x0; xx < x1; xx++, n++)
                    for (int k = 0; k < 4; k++) sum[k] += (src[yy * W + xx] >> (8 * k)) & 255;
            uint32_t out = 0;
            for (int k = 0; k < 4; k++) out |= (n ? sum[k] / n : 0) << (8 * k);
            dst[dy * dw + dx] = out;
        }
}

/* where the selection goes: the grid reads like a page of text, the full-size view wraps around */
static int move_index(int viewing, int idx, int count, int dx, int dy) {
    if (viewing) return (idx + dx + count) % count;
    int n = idx + dx + dy * COLS;
    return (n < 0 || n >= count) ? idx : n;
}

/* +1 or -1 when a D-pad or stick axis is pushed past two thirds, else 0 */
static int flick(int a, int b, int c) {
    int v[3] = {a, b, c};
    for (int i = 0; i < 3; i++) if (v[i] > 20000) return 1; else if (v[i] < -20000) return -1;
    return 0;
}

static void read_state(char *buf, size_t n) {
    buf[0] = 0;
    FILE *f = fopen("state.txt", "r");
    if (!f) return;
    if (fgets(buf, n, f)) buf[strcspn(buf, "\r\n")] = 0;
    fclose(f);
}

static int copy_file(const char *from, const char *to) {
    FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
    if (!in || !out) { if (in) fclose(in); return -1; }
    char chunk[4096]; size_t n; int ok = 0;
    while ((n = fread(chunk, 1, sizeof chunk, in)) > 0) if (fwrite(chunk, 1, n, out) != n) ok = -1;
    fclose(in);
    return fclose(out) ? -1 : ok;
}

/* ---- sound: the synth in synth.h is streamed to the handheld's own "aplay" through a small pipe ---- */
static Synth synth;
static FILE *audioPipe;
static int audioFd = -1, soundOn = 1;
static double audioLast = 0;

static void audio_start(void) {
    signal(SIGPIPE, SIG_IGN);                              /* if aplay ever dies, carry on silently */
    syn_init(&synth);
    FILE *sf = fopen("sound.txt", "r");
    if (sf) { char b[8] = {0}; if (fgets(b, sizeof b, sf) && !strncmp(b, "off", 3)) soundOn = 0; fclose(sf); }
    audioPipe = popen("exec aplay -q -t raw -f S16_LE -r 22050 -c 1 -B 80000 -F 20000 -", "w");
    if (!audioPipe) { printf("no sound: could not start aplay\n"); return; }
    audioFd = fileno(audioPipe);
    fcntl(audioFd, F_SETFL, fcntl(audioFd, F_GETFL) | O_NONBLOCK);   /* never let the sound stall the game */
#ifndef F_SETPIPE_SZ
#define F_SETPIPE_SZ 1031
#endif
    fcntl(audioFd, F_SETPIPE_SZ, 4096);                    /* a small pipe, so the sound is never far behind the pen */
}
static void audio_save(void) { FILE *sf = fopen("sound.txt", "w"); if (sf) { fputs(soundOn ? "on\n" : "off\n", sf); fclose(sf); } }
static void snd(int type) { if (soundOn) syn_play(&synth, type); }

/* make the sound owed since last time. scratch is 0 to 1, how hard the pen is moving; music says whether the tune plays. */
static void audio_pump(double t, float scratch, int music) {
    if (audioFd < 0) return;
    if (audioLast == 0) { audioLast = t; return; }
    long n = (long)((t - audioLast) * SYN_RATE);
    if (n < 1) return;
    audioLast += n / (double)SYN_RATE;
    if (n > 2400) { n = 2400; audioLast = t; }
    syn_music(&synth, soundOn && music);
    static int16_t buf[2400];
    for (long i = 0; i < n; i++) buf[i] = (int16_t)(syn_next(&synth, soundOn ? scratch : 0) * 32000.0f);
    ssize_t w = write(audioFd, buf, (size_t)n * 2); (void)w;
}

/* ---- the landing page: shown when the game opens ---- */
static uint32_t rainbow(float h) {
    return pack((int)(100 + 155 * (0.5f + 0.5f * sinf(h))), (int)(100 + 155 * (0.5f + 0.5f * sinf(h + 2.094f))), (int)(100 + 155 * (0.5f + 0.5f * sinf(h + 4.188f))));
}
static void draw_landing(uint32_t *buf, double t) {
    uint32_t white = pack(255, 255, 255), shadow = pack(20, 8, 40);
    for (unsigned y = 0; y < H; y++) {                     /* a night-sky gradient */
        uint32_t c = pack(26 + (int)(34 * y / H), 6 + (int)(10 * y / H), 66 + (int)(70 * y / H));
        for (unsigned x = 0; x < W; x++) buf[y * W + x] = c;
    }
    for (int i = 0; i < 70; i++) {                         /* twinkling stars */
        unsigned h1 = (unsigned)(i + 1) * 2654435761u, h2 = (unsigned)(i + 91) * 2246822519u;
        int sx = (int)((h1 >> 8) % W), sy = (int)((h2 >> 9) % (H - 90)), sz = 2 + i % 3;
        int b = (int)(120 + 135 * (0.5f + 0.5f * sinf((float)t * 2.5f + i)));
        fill_rect(buf, sx, sy, sz, sz, pack(b, b, b));
    }
    const char *title = "STRETCH A SKETCH";                 /* the title: huge, bold, each letter its own colour, bouncing */
    int x0 = ((int)W - text_width(title, 10)) / 2;
    for (int i = 0; title[i]; i++) {
        char one[2] = {title[i], 0};
        int ox = x0 + i * 60, oy = 34 + (int)(12 * sinf((float)t * 4 + i * 0.55f));
        draw_text(buf, ox + 12, oy + 12, 10, shadow, one);                                /* drop shadow */
        for (int k = 0; k < 8; k++) {                                                      /* a thick dark outline */
            static const int ax[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, ay[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
            draw_text(buf, ox + ax[k] * 5, oy + ay[k] * 5, 10, shadow, one);
        }
        uint32_t c = rainbow((float)t * 2 + i * 0.5f);
        draw_text(buf, ox, oy, 10, c, one);
        draw_text(buf, ox + 3, oy, 10, c, one);                                            /* drawn twice, 3 px apart: bolder strokes */
        draw_text(buf, ox, oy + 3, 10, c, one);
    }
    const char *l1 = "DRAW A LINE ART.", *l2 = "SEE IT TURN INTO PIXEL ART!";
    draw_text(buf, ((int)W - text_width(l1, 4)) / 2, 138, 4, white, l1);
    draw_text(buf, ((int)W - text_width(l2, 4)) / 2, 180, 4, rainbow((float)t * 3), l2);
    static uint32_t bcol[256]; static int binit = 0;       /* the banana, as a framed picture that bobs up and down */
    if (!binit) { for (size_t i = 0; i < sizeof palette / sizeof palette[0]; i++) bcol[(unsigned char)palette[i].code] = pack(palette[i].r, palette[i].g, palette[i].b); binit = 1; }
    int sc = 6, bx = ((int)W - GRID_W * sc) / 2, by = 250 + (int)(10 * sinf((float)t * 2.4f));
    fill_rect(buf, bx - 6 + 12, by - 6 + 12, GRID_W * sc + 12, GRID_H * sc + 12, shadow);
    fill_rect(buf, bx - 6, by - 6, GRID_W * sc + 12, GRID_H * sc + 12, white);
    for (int gy = 0; gy < GRID_H; gy++)
        for (int gx = 0; gx < GRID_W; gx++) fill_rect(buf, bx + gx * sc, by + gy * sc, sc, sc, bcol[(unsigned char)grid[gy][gx]]);
    const char *go = "PRESS A TO START";
    int pulse = fmodf((float)t, 1.2f) < 0.8f;
    draw_text(buf, ((int)W - text_width(go, 5)) / 2, 595, 5, pulse ? white : pack(150, 140, 190), go);
}

/* ---- little helpers for the cute bits: outlined text, pills, and the title card ---- */
static void text_outlined(uint32_t *buf, int x, int y, int scale, uint32_t fg, uint32_t edge, const char *s) {
    for (int oy = -2; oy <= 2; oy += 2) for (int ox = -2; ox <= 2; ox += 2) if (ox || oy) draw_text(buf, x + ox, y + oy, scale, edge, s);
    draw_text(buf, x, y, scale, fg, s);
}
static void fill_round(uint32_t *buf, int x, int y, int w, int h, int r, uint32_t c) {      /* a rectangle with round corners */
    fill_rect(buf, x + r, y, w - 2 * r, h, c);
    fill_rect(buf, x, y + r, r, h - 2 * r, c);
    fill_rect(buf, x + w - r, y + r, r, h - 2 * r, c);
    fill_disc(buf, x + r, y + r, r, c); fill_disc(buf, x + w - r - 1, y + r, r, c);
    fill_disc(buf, x + r, y + h - r - 1, r, c); fill_disc(buf, x + w - r - 1, y + h - r - 1, r, c);
}
static void unpack(uint32_t c, int *r, int *g, int *b) {
    *r = ((c >> v.red.offset) & ((1u << v.red.length) - 1)) << (8 - v.red.length);
    *g = ((c >> v.green.offset) & ((1u << v.green.length) - 1)) << (8 - v.green.length);
    *b = ((c >> v.blue.offset) & ((1u << v.blue.length) - 1)) << (8 - v.blue.length);
}

/* ---- the waiting screen: three pixel-art steps (send it, the artist draws, the art arrives) joined by block bars ---- */
static const char *SPR_SEND[7] = {"#########", "##wwwww##", "#w#www#w#", "#ww#w#ww#", "#www#www#", "#wwwwwww#", "#########"};
static const char *SPR_DRAW[9] = {"......##.", ".....#pp#", "....#yy#.", "...#yy#..", "..#yy#...", ".#yy#....", "#tt#.....", "#t#......", "##......."};
static const char *SPR_STAR[9] = {"....#....", "...#y#...", "...#y#...", "###yyy###", "#yyyyyyy#", ".#yyyyy#.", "..#yyy#..", ".#yy#yy#.", ".##...##."};
static void draw_sprite(uint32_t *buf, int x, int y, int scale, const char **rows, int nrows, uint32_t flat) {
    for (int r = 0; r < nrows; r++) for (int c = 0; rows[r][c]; c++) {
        uint32_t col;
        switch (rows[r][c]) {
            case '#': col = pack(43, 43, 43); break;
            case 'w': col = pack(255, 255, 255); break;
            case 'p': col = pack(255, 110, 150); break;
            case 'y': col = pack(255, 214, 60); break;
            case 't': col = pack(240, 200, 150); break;
            default: continue;
        }
        fill_rect(buf, x + c * scale, y + r * scale, scale, scale, flat ? flat : col);
    }
}
static void draw_progress(uint32_t *buf, double t, int stage, int tries, int lost, double total, double working) {
    uint32_t ink = pack(43, 43, 43), white = pack(255, 255, 255), grey = pack(190, 190, 205), greyInk = pack(150, 150, 165), orange = pack(255, 138, 31), red = pack(230, 57, 70);
    uint32_t tileCol[3] = {pack(90, 170, 255), pack(255, 170, 60), pack(120, 220, 110)};
    int trouble = lost || (stage == 0 && tries > 1);
    const char *labels[3] = {"SEND IT", "ARTIST DRAWS", "ART ARRIVES"};
    int cxs[3] = {(int)W / 6, (int)W / 2, (int)W * 5 / 6}, TILE = 92, ty = 584, hop = ((int)(t * 4) & 1) ? 8 : 0;
    /* the block bars between the steps, like a health bar: lit blocks in the colour of the step they leave */
    for (int seg = 0; seg < 2; seg++) {
        int n = 9, lit;
        if (stage > seg + 0 && !(seg == 1 && stage < 2)) lit = n;
        else if (seg == 0 && stage == 0) lit = 0;
        else if (seg == 1 && stage == 1) { double f = working / 110.0; if (f > 0.95) f = 0.95; lit = (int)(f * n); }
        else lit = 0;
        if (seg == 0 && stage == 0) lit = 1 + ((int)(t * 6) % 3);                            /* marching while it uploads */
        if (seg == 0 && stage >= 1) lit = n;
        int x = cxs[seg] + TILE / 2 + 14;
        for (int i = 0; i < n; i++) {
            int bx = x + i * 24, by = ty + TILE / 2 - 9;
            fill_rect(buf, bx - 3, by - 3, 24, 24, ink);
            fill_rect(buf, bx, by, 18, 18, i < lit ? (trouble && seg == stage ? orange : tileCol[seg]) : pack(228, 226, 236));
        }
    }
    for (int i = 0; i < 3; i++) {
        int reached = stage >= i, active = stage == i, y = ty - (active ? hop : 0), x = cxs[i] - TILE / 2;
        uint32_t fill = !reached ? grey : (active && trouble) ? (hop ? orange : red) : tileCol[i];
        fill_rect(buf, x - 6 + 8, y - 6 + 8, TILE + 12, TILE + 12, pack(120, 120, 130));          /* a hard pixel shadow */
        fill_rect(buf, x - 6, y - 6, TILE + 12, TILE + 12, reached ? ink : greyInk);
        fill_rect(buf, x, y, TILE, TILE, fill);
        fill_rect(buf, x + 4, y + 4, TILE - 8, 6, white);                                          /* a little shine along the top */
        const char **spr = i == 0 ? SPR_SEND : i == 1 ? SPR_DRAW : SPR_STAR;
        int rows = i == 0 ? 7 : 9, sc = 6, sx = cxs[i] - 27, sy = y + (TILE - rows * sc) / 2;
        draw_sprite(buf, sx, sy, sc, spr, rows, reached ? 0 : greyInk);
        text_outlined(buf, cxs[i] - text_width(labels[i], 2) / 2, ty + TILE + 20, 2, reached ? ink : greyInk, white, labels[i]);
    }
    if (trouble) {
        const char *msg = lost ? "WI-FI LOST" : "WI-FI SLOW";
        text_outlined(buf, ((int)W - text_width(msg, 4)) / 2, ty - 56, 4, orange, white, msg);
    }
    char clock[16]; int sec = (int)total;
    snprintf(clock, sizeof clock, "%d:%02d", sec / 60, sec % 60);
    text_outlined(buf, (int)W - 40 - text_width(clock, 3), ty - 52, 3, ink, white, clock);
}

/* a small coloured card at the top of the screen that says what to do next */
static void draw_banner(uint32_t *buf, const char *text, int r, int g, int b, double t) {
    int scale = 4; while (scale > 2 && text_width(text, scale) + 56 > (int)W - 48) scale--;
    int tw = text_width(text, scale), cw = tw + 56, ch = 7 * scale + 36, x = ((int)W - cw) / 2, y = 24 + (((int)(t * 3) & 1) ? 4 : 0);
    fill_round(buf, x + 6, y + 6, cw, ch, 18, pack(r * 6 / 10, g * 6 / 10, b * 6 / 10));
    fill_round(buf, x, y, cw, ch, 18, pack(r, g, b));
    draw_text(buf, x + 28, y + 18, scale, pack(255, 255, 255), text);
}

/* ---- the title card: one solid colour taken from the picture, with white or dark letters, whichever reads better ---- */
static void card_colours_sized(const uint32_t *art, unsigned aw, unsigned ah, uint32_t *card, uint32_t *text) {
    uint32_t col[40]; int cnt[40], n = 0, lum[40];
    for (int cy = 0; cy < 48; cy++) for (int cx = 0; cx < 64; cx++) {
        uint32_t c = art[(cy * ah / 48 + ah / 96) * aw + cx * aw / 64 + aw / 128]; int k = 0;
        while (k < n && col[k] != c) k++;
        if (k == n && n < 40) { col[n] = c; cnt[n] = 0; int r, g, b; unpack(c, &r, &g, &b); lum[n] = (299 * r + 587 * g + 114 * b) / 1000; n++; }
        if (k < n) cnt[k]++;
    }
    int bg = 0, dark = 0;
    for (int k = 1; k < n; k++) { if (cnt[k] > cnt[bg]) bg = k; if (lum[k] < lum[dark]) dark = k; }
    int best = -1; double bestScore = -1;
    for (int k = 0; k < n; k++) {
        if (k == bg || (k == dark && lum[k] < 90)) continue;
        int r, g, b; unpack(col[k], &r, &g, &b);
        int hi = r > g ? (r > b ? r : b) : (g > b ? g : b), lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
        double score = cnt[k] * (1.0 + 3.0 * (hi - lo) / 255.0);
        if (score > bestScore) { bestScore = score; best = k; }
    }
    if (best < 0) { *card = pack(255, 120, 170); *text = pack(255, 255, 255); return; }
    *card = col[best];
    *text = lum[best] > 150 ? pack(43, 43, 43) : pack(255, 255, 255);
}
static void card_colours(const uint32_t *art, uint32_t *card, uint32_t *text) { card_colours_sized(art, W, H, card, text); }

/* the art's main colour (the one on its title card), made vivid for the lights */
static unsigned art_led(const uint32_t *art, unsigned aw, unsigned ah) {
    uint32_t card, ink; int r, g, b;
    card_colours_sized(art, aw, ah, &card, &ink);
    unpack(card, &r, &g, &b);
    return led_vivid(r, g, b);
}
static void draw_title_card(uint32_t *buf, const uint32_t *art, const char *title, double since) {
    if (!title[0]) return;
    uint32_t card, ink; card_colours(art, &card, &ink);
    int scale = 5; while (scale > 3 && text_width(title, scale) > (int)W - 140) scale--;
    int tw = text_width(title, scale), cw = tw + 64, ch = 7 * scale + 40;
    double e = since < 0 ? 0 : since > 0.45 ? 1 : since / 0.45;                        /* it drops in from above */
    int y = 22 - (int)((1 - e) * (1 - e) * (ch + 40));
    int r, g, b; unpack(card, &r, &g, &b);
    fill_round(buf, ((int)W - cw) / 2 + 6, y + 6, cw, ch, 22, pack(r * 6 / 10, g * 6 / 10, b * 6 / 10));
    fill_round(buf, ((int)W - cw) / 2, y, cw, ch, 22, card);
    draw_text(buf, ((int)W - tw) / 2, y + 20, scale, ink, title);
}

/* Start send.sh as the one current run. run.txt holds its id; a script left over from an earlier send sees that the
 * id changed and quits, so its art can never be filed under a newer drawing. */
static void start_send(void) {
    static int count = 0;
    char id[48], cmd[96];
    snprintf(id, sizeof id, "%ld-%d", (long)time(NULL), ++count);
    FILE *r = fopen("run.txt", "w"); if (r) { fputs(id, r); fclose(r); }
    snprintf(cmd, sizeof cmd, "sh ./send.sh %s > send.log 2>&1 &", id);
    if (system(cmd) != 0) printf("could not start send.sh\n");
}

static volatile sig_atomic_t stopAsked = 0;              /* the system asked the game to stop (SIGTERM and friends) */
static void ask_stop(int sig) { (void)sig; stopAsked = 1; }

static int by_number(const void *a, const void *b) { return *(const int *)b - *(const int *)a; }   /* newest (biggest number) first */

/* the numbers of the saved drawings, oldest first */
static int list_gallery(int *ids) {
    DIR *d = opendir(GALLERY_DIR);
    if (!d) return 0;
    int n = 0; struct dirent *e;
    while ((e = readdir(d)) && n < MAX_GALLERY)
        if (strlen(e->d_name) == 4 && strspn(e->d_name, "0123456789") == 4) ids[n++] = atoi(e->d_name);
    closedir(d);
    qsort(ids, n, sizeof ids[0], by_number);
    return n;
}

static void gallery_path(char *out, size_t n, int id, const char *file) { snprintf(out, n, GALLERY_DIR "/%04d/%s", id, file); }

/* keeps the drawing that just came back: its pen points and the node's pixel art */
static int save_to_gallery(int id) {
    char from[64], to[64];
    mkdir(GALLERY_DIR, 0777);
    snprintf(to, sizeof to, GALLERY_DIR "/%04d", id);
    if (mkdir(to, 0777)) return -1;
    gallery_path(to, sizeof to, id, "points.json");
    int a = copy_file("points.json", to);
    snprintf(from, sizeof from, "grid.txt"); gallery_path(to, sizeof to, id, "grid.txt");
    return a | copy_file(from, to);
}

static void delete_from_gallery(int id) {
    char p[64];
    gallery_path(p, sizeof p, id, "points.json"); remove(p);
    gallery_path(p, sizeof p, id, "grid.txt"); remove(p);
    snprintf(p, sizeof p, GALLERY_DIR "/%04d", id); rmdir(p);
}

/* reads a drawing file: {"points":[[x,y],...],"colors":[[i,"RRGGBB"],...]}. The colours are optional (drawings
 * from before pen colours have none, so they are all black); each one says the line has that colour from point i on. */
static int parse_drawing(const char *text, float *xs, float *ys, unsigned char *cs, int max) {
    const char *c = strstr(text, "\"points\"");
    if (!c) c = text;
    const char *stop = strstr(c, "]]");
    if (!stop) stop = c + strlen(c);
    double pair[2]; int which = 0, n = 0;
    while (c < stop) {
        if ((*c >= '0' && *c <= '9') || *c == '-' || *c == '.') {
            char *end; double value = strtod(c, &end);
            if (end == c) { c++; continue; }
            c = end; pair[which++] = value;
            if (which == 2) { which = 0; if (n < max) { xs[n] = (float)pair[0] * W; ys[n] = (float)pair[1] * H; cs[n] = 0; n++; } }
        } else c++;
    }
    const char *k = strstr(text, "\"colors\"");
    for (k = k ? strchr(k, '[') : NULL; k && *k; k++) {
        int from; unsigned rgb;
        if (*k == '[' && sscanf(k, "[%d,\"%6x\"]", &from, &rgb) == 2)
            for (int i = from < 0 ? 0 : from, ink = ink_index(rgb); i < n; i++) cs[i] = (unsigned char)ink;
    }
    return n;
}

static char *read_all(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long size = ftell(f); rewind(f);
    char *text = size >= 0 ? malloc(size + 1) : NULL;
    if (!text) { fclose(f); return NULL; }
    size = (long)fread(text, 1, size, f); text[size] = 0; fclose(f);
    return text;
}

/* redraws a saved sketch from its pen points, each part of the line in its pen colour */
static int render_sketch(const char *path, uint32_t *buf, uint32_t paperColor) {
    static float sx[MAX_POINTS + 2], sy[MAX_POINTS + 2]; static unsigned char sc[MAX_POINTS + 2];
    char *text = read_all(path);
    if (!text) return -1;
    int n = parse_drawing(text, sx, sy, sc, MAX_POINTS);
    free(text);
    for (size_t i = 0; i < (size_t)W * H; i++) buf[i] = paperColor;
    if (n) fill_disc(buf, sx[0], sy[0], 3.0f, inkCol[sc[0]]);
    for (int i = 1; i < n; i++) line(buf, sx[i - 1], sy[i - 1], sx[i], sy[i], 3.0f, inkCol[sc[i]]);
    return n ? 0 : -1;
}

/* writes the pen points as {"points":[[x,y],...]} with x and y from 0 to 1. With eps > 0 only the points that change
 * the line's direction are kept (within eps pixels), which is what gets sent to the node; the draft keeps every point. */
static int save_points(const char *path, float eps) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    char *keep = malloc((size_t)npts + 1); int *stack = malloc(sizeof(int) * 2 * ((size_t)npts + 1));
    if (!keep || !stack) { free(keep); free(stack); fclose(f); return -1; }
    if (eps > 0) simplify(px, py, npts, eps, keep, stack); else memset(keep, 1, (size_t)npts);
    int coloured = 0;
    for (int i = 0; i < npts; i++) {
        if (pc[i]) coloured = 1;
        if (i && pc[i] != pc[i - 1]) keep[i] = keep[i - 1] = 1;    /* where the colour changes, both sides stay */
    }
    fputs("{\"points\":[", f);
    for (int i = 0, first = 1; i < npts; i++) {
        if (!keep[i]) continue;
        fprintf(f, "%s[%.3f,%.3f]", first ? "" : ",", px[i] / W, py[i] / H); first = 0;
    }
    fputs("]", f);
    if (coloured) {                                       /* each change of colour: [the point it starts at, "RRGGBB"] */
        fputs(",\"colors\":[", f);
        for (int i = 0, out = 0, last = -1; i < npts; i++) {
            if (!keep[i]) continue;
            if (pc[i] != last) { fprintf(f, "%s[%d,\"%02X%02X%02X\"]", last < 0 ? "" : ",", out, INKS[pc[i]].r, INKS[pc[i]].g, INKS[pc[i]].b); last = pc[i]; }
            out++;
        }
        fputs("]", f);
    }
    fputs("}\n", f);
    free(keep); free(stack);
    return fclose(f) ? -1 : 0;
}

/* the drawing in progress is kept in draft.json, so quitting (to change Wi-Fi, say) loses nothing */
static int load_points(const char *path) {
    char *text = read_all(path);
    if (!text) return 0;
    int n = parse_drawing(text, px, py, pc, MAX_POINTS);
    free(text);
    return n;
}

int main(void) {
    int fb = open("/dev/fb0", O_RDWR);
    if (fb < 0) { perror("open /dev/fb0"); return 1; }
    struct fb_fix_screeninfo f;
    if (ioctl(fb, FBIOGET_VSCREENINFO, &v) || ioctl(fb, FBIOGET_FSCREENINFO, &f)) { perror("fb info"); return 1; }
    if (v.bits_per_pixel != 32) { fprintf(stderr, "expected 32 bits per pixel\n"); return 1; }
    W = v.xres; H = v.yres;
    size_t size = (size_t)f.line_length * v.yres_virtual;
    uint8_t *mem = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
    if (mem == MAP_FAILED) { perror("mmap"); return 1; }
    v.yoffset = 0; ioctl(fb, FBIOPAN_DISPLAY, &v);
    printf("screen %ux%u\n", W, H);

    paper = malloc((size_t)W * H * 4); frame = malloc((size_t)W * H * 4); shown = malloc((size_t)W * H * 4); view = malloc((size_t)W * H * 4); viewSketch = malloc((size_t)W * H * 4); inset = malloc((size_t)THUMB_W * THUMB_H * 4);
    uint32_t cPaper = pack(245, 243, 235), cInk = pack(43, 43, 43), cWhite = pack(255, 255, 255);
    uint32_t cBlue = pack(31, 143, 255), cRed = pack(255, 46, 99), cPurple = pack(138, 63, 252), cOrange = pack(255, 138, 31);
    for (size_t i = 0; i < (size_t)W * H; i++) paper[i] = cPaper;
    for (int k = 0; k < NINKS; k++) inkCol[k] = pack(INKS[k].r, INKS[k].g, INKS[k].b);

    int js = open("/dev/input/js0", O_RDONLY | O_NONBLOCK);
    printf("joystick: %s\n", js >= 0 ? "opened" : "not available");
    fflush(stdout);

    float x = W / 2, y = H / 2, aimx = 0, aimy = 0;
    int penDown = 0, axis[16] = {0}, held[16] = {0};
    unsigned axesSeen = 0, buttonsSeen = 0;
    enum { DRAWING, SENDING, SHOWING, GRID, VIEWING, LANDING } phase = LANDING, before = DRAWING;   /* LANDING is the start page */
    int gids[MAX_GALLERY], gcount = list_gallery(gids), gindex = 0, gdirty = 0;
    int confirmDelete = 0;                                /* the "delete this picture?" popup is open */
    int dirx = 0, diry = 0;
    int moving = 0, moveLogs = 0;
    int menuOpen = 0, menuSel = 0, menuView = 0, quitAsk = 0;   /* the START menu: view 0 the list, 1 and 2 the controls pages */
    char errMsg[100] = ""; double errUntil = 0;           /* a reason shown in the bottom bar after a failed send */
    uint32_t *thumbs[MAX_GALLERY] = {0};
    static char gtitle[MAX_GALLERY][32];
    char curTitle[32] = "";
    float thr[64 * 48];
    double mstart = 0;                                    /* when the dissolve on screen began */
    uint32_t cBg = pack(22, 22, 30), cSlot = pack(52, 52, 68), cDim = pack(130, 130, 130);
    printf("gallery: %d saved\n", gcount);
    char state[160] = "", lastState[160] = "";
    int stage = 0, tries = 1, lost = 0; double waitStart = 0;
    double penDownAt = -100, hintAt = -100; int hinted = 0;   /* for the hints at the top while drawing */   /* where the send has got to, for the timeline */
    double last = now(), start = last, flashUntil = 0, comboSince = 0, sentAt = 0, polledAt = 0, savedAt = 0;
    int savedPts = 0;
    int ink = 0; double inkAt = -100;                      /* the pen colour (an INKS index), and when it last changed */
    unsigned gled[MAX_GALLERY] = {0}, shownLed = 0xFFFFFF, viewLed = 0xFFFFFF;   /* the art's main colour, for the lights */
    double ledAt = 0, revealAt = -100;
    audio_start();
    led_init();
    atexit(led_restore);                                  /* every way out of the game puts the lights back */
    signal(SIGTERM, ask_stop); signal(SIGINT, ask_stop); signal(SIGHUP, ask_stop);
    { FILE *r = fopen("run.txt", "w"); if (r) { fputs("none", r); fclose(r); } }   /* any send.sh still running from before is now stale */
    if ((npts = load_points("draft.json")) >= 2) {            /* pick up where the last session stopped */
        for (int i = 1; i < npts; i++) line(paper, px[i - 1], py[i - 1], px[i], py[i], 3.0f, inkCol[pc[i]]);
        x = px[npts - 1]; y = py[npts - 1]; penDown = 1; savedPts = npts; ink = pc[npts - 1];
        printf("restored a drawing of %d points\n", npts);
    } else npts = 0;

    for (;;) {
        double t = now();
        if (stopAsked) { printf("asked to stop\n"); if (penDown && npts >= 2) save_points("draft.json", 0); return 0; }
        float dt = (float)(t - last); if (dt > 0.05f) dt = 0.05f;
        last = t;

        struct js_event e;
        int doDelete = 0;
        while (js >= 0 && read(js, &e, sizeof e) == sizeof e) {
            int type = e.type & ~JS_EVENT_INIT, init = e.type & JS_EVENT_INIT;
            if (type == JS_EVENT_AXIS && e.number < 16) {
                if (!(axesSeen & (1u << e.number))) { axesSeen |= 1u << e.number; printf("axis %d seen (value %d)\n", e.number, e.value); fflush(stdout); }
                axis[e.number] = e.value;
                int nx = flick(axis[6], axis[0], axis[3]), ny = flick(axis[7], axis[1], axis[4]);
                if (!init && gcount && !menuOpen && !confirmDelete && (phase == GRID || phase == VIEWING) && ((nx && nx != dirx) || (ny && ny != diry))) {
                    int to = move_index(phase == VIEWING, gindex, gcount, nx != dirx ? nx : 0, ny != diry ? ny : 0);
                    if (to != gindex) { gindex = to; gdirty = 1; snd(SFX_TICK); }
                }
                if (!init && menuOpen && menuView == 0 && !quitAsk && ny && ny != diry) { menuSel = (menuSel + (ny > 0 ? 1 : 3)) % 4; snd(SFX_TICK); }
                dirx = nx; diry = ny;
            } else if (type == JS_EVENT_BUTTON && e.number < 16) {
                held[e.number] = e.value;
                if (init || e.value != 1) continue;
                if (!(buttonsSeen & (1u << e.number))) { buttonsSeen |= 1u << e.number; }
                printf("button %d pressed\n", e.number); fflush(stdout);
                if (t - start < 1) continue;
                if (confirmDelete) {                            /* the popup takes every button until it is answered */
                    if (e.number == BTN_PEN) doDelete = 1;
                    if (e.number == BTN_PEN || e.number == BTN_CLEAR || e.number == BTN_GALLERY) confirmDelete = 0;
                    continue;
                }
                if (e.number == BTN_HELP || e.number == BTN_MENU) { menuOpen = !menuOpen; menuSel = 0; menuView = 0; quitAsk = 0; snd(SFX_TICK); continue; }
                if (menuOpen) {                                 /* the menu swallows every other button */
                    snd(SFX_TICK);
                    if (quitAsk) {
                        if (e.number == BTN_PEN) { printf("quit from the menu\n"); fflush(stdout); if (penDown && npts >= 2) save_points("draft.json", 0); return 0; }
                        if (e.number == BTN_CLEAR) quitAsk = 0;
                    } else if (menuView == 0) {
                        if (e.number == BTN_CLEAR) menuOpen = 0;
                        else if (e.number == BTN_PEN) { if (menuSel == 0) menuOpen = 0; else if (menuSel == 1) menuView = 1; else if (menuSel == 2) { soundOn = !soundOn; audio_save(); snd(SFX_TICK); } else quitAsk = 1; }
                    } else {
                        if (e.number == BTN_CLEAR) menuView = 0;
                        else if (e.number == BTN_PEN || e.number == BTN_L1 || e.number == BTN_R1) menuView = menuView == 1 ? 2 : 1;
                    }
                    continue;
                }
                if (phase == GRID || phase == VIEWING) snd(SFX_TICK);
                if (phase == GRID) {
                    if (e.number == BTN_PEN && gcount) { phase = VIEWING; gdirty = 1; }
                    else if (e.number == BTN_CLEAR) { phase = before; }
                    else if (e.number == BTN_GALLERY && gcount) confirmDelete = 1;
                    else if ((e.number == BTN_L1 || e.number == BTN_R1) && gcount) {
                        int to = gindex + (e.number == BTN_R1 ? 1 : -1) * COLS * ROWS;
                        gindex = to < 0 ? 0 : to >= gcount ? gcount - 1 : to;
                    }
                } else if (phase == VIEWING) {
                    if (e.number == BTN_CLEAR) { phase = GRID; }
                    else if (e.number == BTN_VIEW) { mstart = t; snd(SFX_REVEAL); }          /* play the dissolve again, with the big sound */
                    else if (e.number == BTN_GALLERY) confirmDelete = 1;
                    else if (e.number == BTN_L1 || e.number == BTN_R1) {
                        gindex = move_index(1, gindex, gcount, e.number == BTN_R1 ? 1 : -1, 0); gdirty = 1;
                    }
                } else if (phase == LANDING && e.number == BTN_PEN) {                 /* A on the start page */
                    phase = DRAWING; snd(SFX_CLICK); printf("started\n");
                } else if (e.number == BTN_GALLERY && (phase == DRAWING || phase == SHOWING || phase == LANDING)) {
                    snd(SFX_TICK); before = phase; phase = GRID;
                    if (before == SHOWING && gcount) gindex = 0;                  /* the one just made is first */
                    if (gindex >= gcount) gindex = gcount ? gcount - 1 : 0;
                } else if (phase == SHOWING && e.number == BTN_VIEW) {      /* same sketch (points.json is untouched), new job */
                    remove("grid.txt");
                    FILE *sf = fopen("state.txt", "w"); if (sf) { fputs("sending\n", sf); fclose(sf); }
                    start_send();
                    phase = SENDING; sentAt = t; lastState[0] = 0; stage = 0; tries = 1; lost = 0; waitStart = 0;
                    printf("drawing the same sketch again\n"); snd(SFX_SWOOSH);
                } else if (phase == SHOWING && (e.number == BTN_PEN || e.number == BTN_CLEAR)) {
                    for (size_t i = 0; i < (size_t)W * H; i++) paper[i] = cPaper;
                    penDown = 0; npts = 0; phase = DRAWING;
                    printf("new drawing\n"); snd(SFX_TICK);
                } else if (phase == DRAWING && (e.number == BTN_L1 || e.number == BTN_R1)) {   /* the next or previous pen colour */
                    if (penDown && npts > 0 && npts < MAX_POINTS && hypotf(x - px[npts - 1], y - py[npts - 1]) > 0.5f) {
                        px[npts] = x; py[npts] = y; pc[npts] = (unsigned char)ink; npts++;    /* the old colour ends exactly here */
                    }
                    ink = (ink + (e.number == BTN_R1 ? 1 : NINKS - 1)) % NINKS; inkAt = t;
                    printf("pen colour %s\n", INKS[ink].name); snd(SFX_TICK);
                } else if (phase == DRAWING && e.number == BTN_PEN && !penDown) {
                    penDown = 1; npts = 0; px[npts] = x; py[npts] = y; pc[npts] = (unsigned char)ink; npts++; penDownAt = t; hinted = 0;
                    printf("pen down at %.0f,%.0f\n", x, y); snd(SFX_CLICK);
                } else if (phase == DRAWING && e.number == BTN_PEN && penDown && npts >= 20) {
                    px[npts] = x; py[npts] = y; pc[npts] = (unsigned char)ink; npts++;
                    if (save_points("points.json", 2.0f)) { printf("could not write points.json\n"); }
                    else {
                        remove("grid.txt");
                        FILE *sf = fopen("state.txt", "w"); if (sf) { fputs("sending\n", sf); fclose(sf); }
                        start_send();
                        phase = SENDING; sentAt = t; lastState[0] = 0; stage = 0; tries = 1; lost = 0; waitStart = 0;
                        printf("sending %d points\n", npts); snd(SFX_SWOOSH);
                    }
                } else if (phase == SENDING && e.number == BTN_CLEAR) {      /* give up waiting: back to the sketch, which is kept */
                    FILE *r = fopen("run.txt", "w"); if (r) { fputs("none", r); fclose(r); }   /* the running send.sh sees this and quits */
                    phase = DRAWING; flashUntil = t + 0.6;
                    printf("send cancelled\n"); snd(SFX_TICK);
                } else if (phase == DRAWING && e.number == BTN_CLEAR) {
                    for (size_t i = 0; i < (size_t)W * H; i++) paper[i] = cPaper;
                    penDown = 0; npts = 0; savedPts = 0; remove("draft.json");
                    printf("cleared\n"); snd(SFX_TICK);
                }
                fflush(stdout);
            }
        }
        if (doDelete && gcount) {                           /* A on the popup */
            printf("deleting gallery/%04d\n", gids[gindex]); snd(SFX_THUD);
            delete_from_gallery(gids[gindex]);
            for (int i = 0; i < MAX_GALLERY; i++) { free(thumbs[i]); thumbs[i] = NULL; }
            gcount = list_gallery(gids);
            if (gindex >= gcount) gindex = gcount ? gcount - 1 : 0;
            if (gcount == 0) phase = GRID;
            gdirty = 1;
            fflush(stdout);
        }
        if (held[BTN_L1] && held[BTN_R1]) { if (!comboSince) comboSince = t; else if (t - comboSince > 1.5) { printf("combo: quitting\n"); if (penDown && npts >= 2) save_points("draft.json", 0); return 0; } }
        else comboSince = 0;
        if (t - start > 10800) { printf("3 hour limit, quitting\n"); if (penDown && npts >= 2) save_points("draft.json", 0); return 0; }

        if (phase == SENDING && t - polledAt > 0.5) {
            polledAt = t;
            read_state(state, sizeof state);
            if (strcmp(state, lastState)) { printf("state: %s\n", state); fflush(stdout); strcpy(lastState, state); }
            if (!strncmp(state, "sending", 7)) { stage = 0; lost = 0; if (!strncmp(state, "sending, try ", 13)) tries = atoi(state + 13); }
            else if (!strncmp(state, "waiting", 7)) { if (stage < 1) { stage = 1; waitStart = t; } lost = strstr(state, "lost") != NULL; }
            else if (!strncmp(state, "fetching", 8)) { stage = 2; lost = 0; }
            if (!strncmp(state, "done", 4)) {
                if (load_grid("grid.txt", shown) == 0) {
                    remove("draft.json"); savedPts = 0;
                    read_title("grid.txt", curTitle, sizeof curTitle);
                    make_thresholds(thr, (unsigned)(t * 1000)); mstart = t;
                    shownLed = art_led(shown, W, H); revealAt = t + 2.4;      /* the lights burst into its colour when the dissolve ends */
                    phase = SHOWING; printf("showing \"%s\" after %.0f s\n", curTitle, t - sentAt); snd(SFX_REVEAL);
                    int id = (gcount ? gids[0] : 0) + 1;
                    if (gcount < MAX_GALLERY && save_to_gallery(id) == 0) { for (int i = 0; i < MAX_GALLERY; i++) { free(thumbs[i]); thumbs[i] = NULL; } gcount = list_gallery(gids); gindex = 0; printf("kept as gallery/%04d\n", id); }
                    else printf("could not keep this one in the gallery\n");
                }
                else { printf("grid.txt was not readable\n"); phase = DRAWING; flashUntil = t + 3; snprintf(errMsg, sizeof errMsg, "THE PICTURE CAME BACK BROKEN. A TO TRY AGAIN"); errUntil = t + 8; snd(SFX_ERROR); }
                fflush(stdout);
            } else if (!strncmp(state, "error", 5)) { phase = DRAWING; flashUntil = t + 3; friendly_error(state, errMsg, sizeof errMsg); errUntil = t + 8; snd(SFX_ERROR); }
        }

        /* both sticks and the D-pad add together, and a diagonal is no faster than a straight line */
        float lx, ly, rx, ry, hx, hy;
        stick(axis[0] / 32767.0f, axis[1] / 32767.0f, &lx, &ly);
        stick(axis[3] / 32767.0f, axis[4] / 32767.0f, &rx, &ry);
        stick(axis[6] / 32767.0f, axis[7] / 32767.0f, &hx, &hy);
        float dx = lx + rx + hx, dy = ly + ry + hy, m = hypotf(dx, dy);
        if (m > 1) { dx /= m; dy /= m; }
        if ((dx != 0 || dy != 0) != moving) {                 /* note what starts and stops the pen, to trace odd movement */
            moving = dx != 0 || dy != 0;
            if (moveLogs < 300) {
                moveLogs++;
                printf("%s (phase %d): left %d,%d  right %d,%d  dpad %d,%d  at %.0f,%.0f\n", moving ? "pen starts moving" : "pen stops",
                       (int)phase, axis[0], axis[1], axis[3], axis[4], axis[6], axis[7], x, y);
                fflush(stdout);
            }
        }
        aimx = aimy = 0;
        if (phase == DRAWING && !menuOpen && (dx || dy) && (!penDown || npts < MAX_POINTS)) {
            aimx = dx; aimy = dy;
            float nx = fminf(fmaxf(x + dx * SPEED * dt, 0), W - 1), ny = fminf(fmaxf(y + dy * SPEED * dt, 0), H - 1);
            if (penDown) line(paper, x, y, nx, ny, 3.0f, inkCol[ink]);
            x = nx; y = ny;
            if (penDown && hypotf(x - px[npts - 1], y - py[npts - 1]) >= MIN_STEP) { px[npts] = x; py[npts] = y; pc[npts] = (unsigned char)ink; npts++; }
        }

        if ((phase == DRAWING || phase == SENDING) && penDown && npts >= 2 && npts != savedPts && t - savedAt > 3) {
            if (save_points("draft.json", 0) == 0) savedPts = npts;
            savedAt = t;
        }

        audio_pump(t, (phase == DRAWING && penDown && !menuOpen) ? fminf(m, 1.0f) : 0.0f, !quitAsk && (phase == LANDING || phase == SENDING));

        /* The lights. Stick rings = the pen colour, front pair = the mode (the border's colour), back pair = a glow on
         * the desk. The landing page throws a rainbow party; when art arrives, everything bursts into its main colour. */
        if (ledOk && t - ledAt > 0.04) {
            ledAt = t;
            unsigned inkLed = INKS[ink].led;
            float beat = 0.5f + 0.5f * sinf((float)t * 3.0f);                /* a slow breath */
            if (phase == LANDING) { led_brightness(50, 50, 50); led_party(t); }
            else if (phase == DRAWING) {
                led_brightness(28, 28, 45);
                int err = t < flashUntil;
                unsigned mode = err ? ((int)(t * 6) & 1 ? 0xFF5000 : 0) : penDown ? 0xFF0020 : 0x0060FF;
                led_set(LZ_F1, mode); led_set(LZ_F2, mode);
                unsigned rings = t - inkAt < 0.15 ? 0xFFFFFF : inkLed;           /* a white wink when the colour changes */
                led_set(LZ_L, rings); led_set(LZ_R, rings);
                led_set(LZ_M, led_dim(inkLed, 0.6f)); led_set(LZ_REAR, led_dim(inkLed, 0.6f));
            } else if (phase == SENDING) {                                     /* the artist is thinking: the fronts take turns */
                led_brightness(28, 28, 45);
                int side = (int)(t / 0.5) & 1;
                led_set(LZ_F1, side ? 0x8000FF : 0x100020); led_set(LZ_F2, side ? 0x100020 : 0x8000FF);
                led_set(LZ_L, led_dim(0x8000FF, 0.25f + 0.75f * beat)); led_set(LZ_R, led_dim(0x8000FF, 0.25f + 0.75f * beat));
                led_set(LZ_M, led_dim(0x8000FF, 0.2f + 0.8f * beat)); led_set(LZ_REAR, led_dim(0x8000FF, 0.2f + 0.8f * beat));
            } else if (phase == SHOWING) {
                led_brightness(30, 30, 50);
                if (t < revealAt) led_sparkle(t);                              /* sparkles while the art dissolves in */
                else {
                    double since = t - revealAt;
                    unsigned front = since < 1.2 && ((int)(since * 7) & 1) ? 0 : shownLed;   /* three quick blinks, then steady */
                    led_set(LZ_L, front); led_set(LZ_R, front); led_set(LZ_F1, front); led_set(LZ_F2, front);
                    led_set(LZ_M, led_dim(shownLed, (float)(since / 1.5))); led_set(LZ_REAR, led_dim(shownLed, (float)(since / 1.5)));   /* the desk fills with it */
                }
            } else if (phase == GRID || phase == VIEWING) {
                led_brightness(24, 24, 45);
                unsigned c = phase == VIEWING ? viewLed : gcount && thumbs[gindex] ? gled[gindex] : 0xFFFFFF;
                for (int z = 0; z < LZ_N; z++) led_set(z, z == LZ_M || z == LZ_REAR ? c : led_dim(c, 0.7f));
            }
        }
        if (menuOpen) {
            if (menuView == 0) draw_menu(frame, menuSel, quitAsk, soundOn); else draw_help(frame, (int)phase, menuView - 1);
            for (unsigned row = 0; row < H; row++)
                memcpy(mem + (size_t)row * f.line_length, frame + (size_t)row * W, (size_t)W * 4);
            usleep(30000);
            continue;
        }
        if (phase == LANDING) {
            draw_landing(frame, t);
            draw_bar(frame, 5, 0, 0, NULL, 0);
            for (unsigned row = 0; row < H; row++)
                memcpy(mem + (size_t)row * f.line_length, frame + (size_t)row * W, (size_t)W * 4);
            usleep(25000);
            continue;
        }
        if (phase == GRID) {
            for (size_t i = 0; i < (size_t)W * H; i++) frame[i] = cBg;
            int page = gindex / (COLS * ROWS), pages = (gcount + COLS * ROWS - 1) / (COLS * ROWS);
            int gap = ((int)W - COLS * THUMB_W) / (COLS + 1);
            for (int slot = 0; slot < COLS * ROWS; slot++) {
                int idx = page * COLS * ROWS + slot, x0 = gap + (slot % COLS) * (THUMB_W + gap), y0 = 56 + (slot / COLS) * (THUMB_H + 56);
                frame_rect(frame, x0 - 6, y0 - 6, THUMB_W + 12, THUMB_H + 12, 6, cSlot);
                if (idx >= gcount) continue;
                if (!thumbs[idx]) {
                    char p[64]; thumbs[idx] = malloc(THUMB_W * THUMB_H * 4);
                    gallery_path(p, sizeof p, gids[idx], "grid.txt");
                    if (thumbs[idx] && load_grid_sized(p, thumbs[idx], THUMB_W, THUMB_H))
                        for (int i = 0; i < THUMB_W * THUMB_H; i++) thumbs[idx][i] = cSlot;
                    gled[idx] = thumbs[idx] ? art_led(thumbs[idx], THUMB_W, THUMB_H) : 0xFFFFFF;
                    read_title(p, gtitle[idx], sizeof gtitle[idx]);
                }
                if (thumbs[idx])
                    for (int row = 0; row < THUMB_H; row++) memcpy(frame + (y0 + row) * W + x0, thumbs[idx] + row * THUMB_W, THUMB_W * 4);
                if (idx == gindex) {                         /* the selection: a white frame with a coloured edge */
                    frame_rect(frame, x0 - 14, y0 - 14, THUMB_W + 28, THUMB_H + 28, 4, cBlue);
                    frame_rect(frame, x0 - 10, y0 - 10, THUMB_W + 20, THUMB_H + 20, 4, cWhite);
                }
                char label[17]; snprintf(label, sizeof label, "%.16s", gtitle[idx]);
                draw_text(frame, x0 + (THUMB_W - text_width(label, 2)) / 2, y0 + THUMB_H + 20, 2, idx == gindex ? cWhite : cDim, label);
            }
            if (gcount) draw_text(frame, ((int)W - text_width(gtitle[gindex], 4)) / 2, 650, 4, cWhite, gtitle[gindex]);
            int left = (int)W / 2 - (pages < 12 ? pages : 12) * 12;   /* one dot per page */
            for (int i = 0; i < pages && i < 12; i++) fill_rect(frame, left + i * 24, H - 56, 14, 14, i == page ? cWhite : cDim);
            if (gcount == 0) fill_rect(frame, W / 2 - 40, H / 2 - 4, 80, 8, cSlot);   /* nothing saved yet */
            draw_bar(frame, 3, 0, 0, NULL, 0);
            if (confirmDelete) draw_confirm(frame, gtitle[gindex]);
            for (unsigned row = 0; row < H; row++)
                memcpy(mem + (size_t)row * f.line_length, frame + (size_t)row * W, (size_t)W * 4);
            usleep(20000);
            continue;
        }
        if (phase == VIEWING) {
            if (gdirty) {
                char p[64];
                gallery_path(p, sizeof p, gids[gindex], "grid.txt");
                if (load_grid(p, view)) { for (size_t i = 0; i < (size_t)W * H; i++) view[i] = cPaper; printf("could not read %s\n", p); }
                viewLed = art_led(view, W, H);
                read_title(p, gtitle[gindex], sizeof gtitle[gindex]);
                gallery_path(p, sizeof p, gids[gindex], "points.json");
                if (render_sketch(p, viewSketch, cPaper)) for (size_t i = 0; i < (size_t)W * H; i++) viewSketch[i] = cPaper;
                downscale_avg(viewSketch, inset, THUMB_W, THUMB_H);
                make_thresholds(thr, (unsigned)gids[gindex]);
                mstart = t; gdirty = 0;                       /* every picture opens with the dissolve */
            }
            float prog = (float)((t - mstart) / 2.4) * 1.02f;
            if (prog < 1.0f) compose_morph(frame, viewSketch, view, prog, thr); else memcpy(frame, view, (size_t)W * H * 4);
            if (prog >= 1.0f) {                               /* the art is all there: keep the sketch in the corner */
                int iy = (int)H - 58 - (THUMB_H + 12);                /* the sketch you drew sits in the bottom corner */
                frame_rect(frame, 18, iy, THUMB_W + 12, THUMB_H + 12, 6, cWhite);
                for (int row = 0; row < THUMB_H; row++) memcpy(frame + (iy + 6 + row) * W + 24, inset + row * THUMB_W, THUMB_W * 4);
                draw_title_card(frame, view, gtitle[gindex], (t - mstart) - 2.35);
            }
            int shownN = gcount < 24 ? gcount : 24;
            int first = gindex - 12 < 0 ? 0 : gindex - 12;
            if (first > gcount - shownN) first = gcount - shownN;
            int left = (int)W / 2 - shownN * 12;            /* one square per drawing, the current one lit */
            for (int i = 0; i < shownN; i++) {
                fill_rect(frame, left + i * 24, H - 50, 14, 14, cInk);
                fill_rect(frame, left + i * 24 + 3, H - 47, 8, 8, first + i == gindex ? cWhite : cDim);
            }
            draw_bar(frame, 4, 0, 0, NULL, 0);
            if (confirmDelete) draw_confirm(frame, gtitle[gindex]);
            for (unsigned row = 0; row < H; row++)
                memcpy(mem + (size_t)row * f.line_length, frame + (size_t)row * W, (size_t)W * 4);
            usleep(20000);
            continue;
        }
        if (phase == SHOWING) {
            float prog = (float)((t - mstart) / 2.4) * 1.02f;     /* the art dissolves in over the sketch */
            if (prog < 1.0f) compose_morph(frame, paper, shown, prog, thr); else memcpy(frame, shown, (size_t)W * H * 4);
            draw_bar(frame, 2, 0, 0, NULL, 0);
            if (prog >= 1.0f) {
                draw_title_card(frame, shown, curTitle, (t - mstart) - 2.35);
                float cx = W - 44, cy = H - 44;               /* a small "Y" badge: press Y to draw it again */
                fill_disc(frame, cx, cy, 30, cWhite);
                fill_disc(frame, cx, cy, 26, pack(30, 30, 40));
                line(frame, cx - 11, cy - 13, cx, cy, 2.5f, cWhite);
                line(frame, cx + 11, cy - 13, cx, cy, 2.5f, cWhite);
                line(frame, cx, cy, cx, cy + 13, 2.5f, cWhite);
            }
            for (unsigned row = 0; row < H; row++)
                memcpy(mem + (size_t)row * f.line_length, frame + (size_t)row * W, (size_t)W * 4);
            usleep(30000);
            continue;
        }
        memcpy(frame, paper, (size_t)W * H * 4);
        uint32_t mode = t < flashUntil ? cOrange : phase == SENDING ? cPurple : penDown ? cRed : cBlue;
        float pulse = 1.0f + 0.15f * sinf((float)(t * 6.5));
        for (int pass = 0; pass < 2; pass++) {        /* white outline first, then the colour on top */
            uint32_t c = pass ? mode : cWhite;
            float w = pass ? 4 : 9, arm = pass ? 0 : 3;
            ring(frame, x, y, 14 * pulse, w, c);
            for (int s = -1; s <= 1; s += 2) {
                line(frame, x + s * 8, y, x + s * 28, y, w / 2 + arm / 2, c);
                line(frame, x, y + s * 8, x, y + s * 28, w / 2 + arm / 2, c);
            }
            if (aimx || aimy) {
                float len = hypotf(aimx, aimy), ux = aimx / len, uy = aimy / len;
                float ex = x + ux * 64, ey = y + uy * 64;
                line(frame, x + ux * 32, y + uy * 32, ex, ey, w / 2, c);
                line(frame, ex, ey, ex - ux * 16 - uy * 10, ey - uy * 16 + ux * 10, w / 2, c);
                line(frame, ex, ey, ex - ux * 16 + uy * 10, ey - uy * 16 - ux * 10, w / 2, c);
            }
        }
        fill_disc(frame, x, y, 7, cWhite);                       /* the pen tip, in the pen colour */
        fill_disc(frame, x, y, 5, inkCol[ink]);
        border(frame, 8, mode);
        if (phase == DRAWING && t >= flashUntil && t - inkAt < 1.2) {   /* just changed colour: say which */
            char msg[24]; snprintf(msg, sizeof msg, "%s INK!", INKS[ink].name);
            draw_banner(frame, msg, INKS[ink].r, INKS[ink].g, INKS[ink].b, t);
        } else if (phase == DRAWING && t >= flashUntil) {            /* a hint at the top: what to do next */
            if (!penDown) draw_banner(frame, "PICK YOUR STARTING POINT, PRESS A TO PUT PEN DOWN", 31, 143, 255, t);
            else if (t - penDownAt < 3.5) draw_banner(frame, "PEN DOWN! READY TO SKETCH!", 255, 46, 99, t);
            else if (npts >= 20 && !hinted) { hinted = 1; hintAt = t; }
            if (penDown && t - penDownAt >= 3.5 && t - hintAt < 4) draw_banner(frame, "READY? PRESS A TO MAKE PIXEL ART!", 255, 46, 99, t);
        }
        draw_bar(frame, phase == SENDING ? 1 : 0, penDown, npts, t < errUntil ? errMsg : NULL, ink);
        if (phase == SENDING) draw_progress(frame, t, stage, tries, lost, t - sentAt, waitStart > 0 ? t - waitStart : 0);

        for (unsigned row = 0; row < H; row++)
            memcpy(mem + (size_t)row * f.line_length, frame + (size_t)row * W, (size_t)W * 4);
        usleep(10000);
    }
}
