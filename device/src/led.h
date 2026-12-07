/* The handheld's lights, driven through TrimUI's LED driver in /sys/class/led_anim.
 * Zones (checked on the handheld on 2026-12-07): l and r are the rings round the two sticks, f1 and f2 the front
 * pair, m and rear sit on the back and throw a glow on the desk.
 * The driver has effects (0 off, 1 fade, 2 breathe, 4 steady, 5 blink); the game only uses 4, steady, and makes its
 * own fades and blinks. A zone's colour is written first and its effect last, because writing the effect starts it.
 * Only values that changed are written. The lights as they were before the game are kept in leds.txt while it runs,
 * so if the game ever crashes, the next start puts them back first. */
#define LED_DIR "/sys/class/led_anim/"
enum { LZ_L, LZ_R, LZ_F1, LZ_F2, LZ_M, LZ_REAR, LZ_N };
static const char *LZ_NAME[LZ_N] = {"l", "r", "f1", "f2", "m", "rear"};
static int ledOk = 0;
static unsigned ledRgb[LZ_N]; static int ledEffect[LZ_N], ledDur[LZ_N], ledBright[4] = {-1, -1, -1, -1};

static int led_write(const char *name, const char *value) {
    char path[96]; snprintf(path, sizeof path, LED_DIR "%s", name);
    int fd = open(path, O_WRONLY);
    if (fd < 0) return -1;
    ssize_t n = write(fd, value, strlen(value));
    close(fd);
    return n < 0 ? -1 : 0;
}

static int led_read(const char *name, char *out, size_t n) {
    char path[96]; snprintf(path, sizeof path, LED_DIR "%s", name);
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (!f) return -1;
    if (!fgets(out, (int)n, f)) out[0] = 0;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    for (size_t k = strlen(out); k && out[k - 1] == ' '; k--) out[k - 1] = 0;   /* colours read back as "FFFFFF " */
    return 0;
}

/* every setting the game touches, in the order to put it back: brightness, then per zone colour, loops, speed, effect */
static int led_names(char names[][32]) {
    static const char *bright[] = {"max_scale", "max_scale_lr", "max_scale_f1f2", "max_scale_rear"};
    int n = 0;
    for (int i = 0; i < 4; i++) snprintf(names[n++], 32, "%s", bright[i]);
    for (int z = 0; z < LZ_N; z++) {
        snprintf(names[n++], 32, "effect_rgb_hex_%s", LZ_NAME[z]);
        snprintf(names[n++], 32, "effect_cycles_%s", LZ_NAME[z]);
        snprintf(names[n++], 32, "effect_duration_%s", LZ_NAME[z]);
        snprintf(names[n++], 32, "effect_%s", LZ_NAME[z]);
    }
    return n;
}

/* put the lights back from leds.txt ("name=value" lines) and forget the file */
static void led_restore(void) {
    FILE *f = fopen("leds.txt", "r");
    if (!f) return;
    char text[96];
    while (fgets(text, sizeof text, f)) {
        text[strcspn(text, "\r\n")] = 0;
        char *eq = strchr(text, '=');
        if (!eq || !eq[1]) continue;
        *eq = 0;
        char value[48]; snprintf(value, sizeof value, "%s%s", eq + 1, strncmp(text, "effect_rgb_hex_", 15) ? "" : " ");
        led_write(text, value);
    }
    fclose(f);
    remove("leds.txt");
    printf("lights put back\n"); fflush(stdout);
}

static void led_init(void) {
    char probe[48];
    if (led_read("effect_enable", probe, sizeof probe)) { printf("no LED driver, lights stay as they are\n"); return; }
    led_restore();                                        /* a leds.txt left by a crash: put those lights back first */
    char names[4 + 4 * LZ_N][32]; int n = led_names(names);
    FILE *f = fopen("leds.txt", "w");
    if (!f) { printf("could not write leds.txt, lights stay as they are\n"); return; }
    for (int i = 0; i < n; i++) { char value[48]; led_read(names[i], value, sizeof value); fprintf(f, "%s=%s\n", names[i], value); }
    if (fclose(f)) { remove("leds.txt"); return; }
    for (int z = 0; z < LZ_N; z++) { ledRgb[z] = 0xFFFFFFFFu; ledEffect[z] = -1; ledDur[z] = -1; }
    ledOk = 1;
}

/* one zone to one steady colour (0xRRGGBB). Fades, breathing and blinks are made by the game calling this again
 * and again, so they look the same every time instead of depending on the driver's own effects. */
static void led_set(int z, unsigned rgb) {
    rgb &= 0xFFFFFF;
    if (!ledOk || ledRgb[z] == rgb) return;
    char name[32], value[16];
    snprintf(name, sizeof name, "effect_rgb_hex_%s", LZ_NAME[z]); snprintf(value, sizeof value, "%06X ", rgb); led_write(name, value);
    if (ledEffect[z] != 4) {
        snprintf(name, sizeof name, "effect_cycles_%s", LZ_NAME[z]); led_write(name, "-1");
        snprintf(name, sizeof name, "effect_duration_%s", LZ_NAME[z]); led_write(name, "100");
    }
    snprintf(name, sizeof name, "effect_%s", LZ_NAME[z]); led_write(name, "4");
    ledRgb[z] = rgb; ledEffect[z] = 4; ledDur[z] = 100;
}

/* a colour at a share of its strength (0 to 1), in 16 steps so a slow fade does not write on every frame */
static unsigned led_dim(unsigned rgb, float k) {
    if (k <= 0) return 0;
    if (k > 1) k = 1;
    int s = (int)(k * 16 + 0.5f);
    return ((rgb >> 16 & 255) * s / 16) << 16 | ((rgb >> 8 & 255) * s / 16) << 8 | (rgb & 255) * s / 16;
}

/* brightness of the stick rings, the front pair and the back pair (the driver's limit is 60) */
static void led_brightness(int rings, int front, int back) {
    int want[4] = {rings > front ? (rings > back ? rings : back) : (front > back ? front : back), rings, front, back};
    static const char *names[4] = {"max_scale", "max_scale_lr", "max_scale_f1f2", "max_scale_rear"};
    for (int i = 0; i < 4 && ledOk; i++) {
        if (want[i] > 60) want[i] = 60;
        if (want[i] == ledBright[i]) continue;
        char value[16]; snprintf(value, sizeof value, "%d", want[i]); led_write(names[i], value);
        ledBright[i] = want[i];
    }
}

/* a colour from a hue (0 to 1, round the colour wheel), fully bright */
static unsigned led_hue(float h) {
    h -= floorf(h); h *= 6;
    int i = (int)h; float f = h - i; int up = (int)(255 * f), down = 255 - up;
    switch (i) {
        case 0: return 0xFF0000u | (unsigned)up << 8;
        case 1: return (unsigned)down << 16 | 0x00FF00u;
        case 2: return 0x00FF00u | (unsigned)up;
        case 3: return (unsigned)down << 8 | 0x0000FFu;
        case 4: return (unsigned)up << 16 | 0x0000FFu;
        default: return 0xFF0000u | (unsigned)down;
    }
}

/* the landing page's party: a rainbow chasing round all six lights, with a white strobe on the beat */
static void led_party(double t) {
    static const int order[LZ_N] = {LZ_L, LZ_F1, LZ_F2, LZ_R, LZ_REAR, LZ_M};   /* round the handheld */
    int tick = (int)(t * 11);                             /* about 11 changes a second */
    for (int k = 0; k < LZ_N; k++) {
        unsigned c = led_hue(tick * 0.07f + k / (float)LZ_N);
        if (tick % 8 == 0 || (tick % 8 == 4 && (k & 1))) c = 0xFFFFFF;        /* the strobe */
        if (tick % 8 == 2 && !(k & 1)) c = 0x000000;                          /* and a blink off */
        led_set(order[k], c);
    }
}

/* a sparkle: every light a different bright colour, changing quickly (while the art dissolves in) */
static void led_sparkle(double t) {
    int tick = (int)(t * 14);
    for (int z = 0; z < LZ_N; z++) {
        unsigned s = (unsigned)(tick * 6 + z) * 2654435761u;
        led_set(z, led_hue((s >> 8) / 16777216.0f));
    }
}

/* the strongest version of a screen colour, so the lights show it clearly (dark or pale colours look washed out) */
static unsigned led_vivid(int r, int g, int b) {
    int hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
    if (hi < 8) return 0xFFFFFF;                          /* black: show white */
    int lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
    if (hi - lo < 24) return 0xFFFFFF;                    /* grey or white: white */
    r = (r - lo) * 255 / (hi - lo); g = (g - lo) * 255 / (hi - lo); b = (b - lo) * 255 / (hi - lo);
    return (unsigned)r << 16 | (unsigned)g << 8 | (unsigned)b;
}
