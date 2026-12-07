/* Ramer-Douglas-Peucker: keeps only the points a line needs, so it stays within eps pixels of the original.
 * A 2000 point joystick line becomes a few hundred points, which is a much smaller upload. */
#include <math.h>
#include <string.h>

static float seg_dist(float x, float y, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    if (len2 < 1e-6f) return hypotf(x - ax, y - ay);        /* a loop that came back to its start */
    float t = ((x - ax) * dx + (y - ay) * dy) / len2;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypotf(x - (ax + t * dx), y - (ay + t * dy));
}

/* keep[i] is set for every point worth keeping; the ends are always kept. stack needs room for 2 * n ints. */
static void simplify(const float *x, const float *y, int n, float eps, char *keep, int *stack) {
    memset(keep, 0, (size_t)n);
    if (n <= 0) return;
    keep[0] = keep[n - 1] = 1;
    int top = 0;
    stack[top++] = 0; stack[top++] = n - 1;
    while (top > 0) {
        int b = stack[--top], a = stack[--top], far = -1; float worst = eps;
        for (int i = a + 1; i < b; i++) {
            float d = seg_dist(x[i], y[i], x[a], y[a], x[b], y[b]);
            if (d > worst) { worst = d; far = i; }
        }
        if (far >= 0) { keep[far] = 1; stack[top++] = a; stack[top++] = far; stack[top++] = far; stack[top++] = b; }
    }
}
