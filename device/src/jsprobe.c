/* Prints what the Brick Pro's sticks and buttons report: the starting values, then every change for 6 seconds. */
#include <fcntl.h>
#include <linux/joystick.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
    int secs = argc > 1 ? atoi(argv[1]) : 6;
    int js = open("/dev/input/js0", O_RDONLY | O_NONBLOCK);
    if (js < 0) { perror("js0"); return 1; }
    int lo[16], hi[16], n[16] = {0};
    for (int i = 0; i < 16; i++) { lo[i] = 99999; hi[i] = -99999; }
    time_t start = time(NULL); struct js_event e; int shown = 0;
    while (time(NULL) - start < secs) {
        while (read(js, &e, sizeof e) == sizeof e) {
            int init = e.type & JS_EVENT_INIT, type = e.type & ~JS_EVENT_INIT;
            if (type == JS_EVENT_AXIS && e.number < 16) {
                if (e.value < lo[e.number]) lo[e.number] = e.value;
                if (e.value > hi[e.number]) hi[e.number] = e.value;
                n[e.number]++;
                if (init || ((e.number == 2 || e.number == 5) && shown++ < 400 && (e.value > -30000 || e.value < -32000))) printf("%s axis %d = %d\n", init ? "start" : "move ", e.number, e.value);
            } else if (type == JS_EVENT_BUTTON && !init) printf("%2ld s: button %d = %d\n", (long)(time(NULL) - start), e.number, e.value);
        }
        usleep(5000);
    }
    for (int i = 0; i < 8; i++) if (n[i]) printf("axis %d: %d events, range %d to %d\n", i, n[i], lo[i], hi[i]);
    return 0;
}
