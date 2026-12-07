/* Checks simplify.h against a real drawing: how many points are left, and how far the dropped ones strayed.
 *   cc -O2 -o /tmp/simplify_test simplify_test.c -lm && /tmp/simplify_test draft.json 1024 768 */
#include <stdio.h>
#include <stdlib.h>
#include "simplify.h"

int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "r"); double w = atof(argv[2]), h = atof(argv[3]);
    static char text[400000]; size_t n = fread(text, 1, sizeof text - 1, f); text[n] = 0; fclose(f);
    static float x[5000], y[5000]; static char keep[5000]; static int stack[10000];
    int count = 0, which = 0; double pair[2];
    for (char *c = text; *c;) {
        if ((*c >= '0' && *c <= '9') || *c == '-' || *c == '.') {
            char *end; double v = strtod(c, &end); if (end == c) { c++; continue; }
            c = end; pair[which++] = v;
            if (which == 2) { which = 0; x[count] = pair[0] * w; y[count] = pair[1] * h; count++; }
        } else c++;
    }
    for (float eps = 1; eps <= 3; eps += 1) {
        simplify(x, y, count, eps, keep, stack);
        int kept = 0, last = 0; float worst = 0;
        for (int i = 0; i < count; i++) if (keep[i]) {
            kept++;
            for (int j = last + 1; j < i; j++) { float d = seg_dist(x[j], y[j], x[last], y[last], x[i], y[i]); if (d > worst) worst = d; }
            last = i;
        }
        printf("eps %.0f px: %d of %d points kept, farthest dropped point %.2f px from the simplified line\n", eps, kept, count, worst);
    }
    return 0;
}
