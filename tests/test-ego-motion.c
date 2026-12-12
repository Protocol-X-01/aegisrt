/* Host test: ego-motion compensation cancels global platform motion.
 * Build: gcc -O2 -Wall -o test-ego-motion test-ego-motion.c ../core/ego-motion.c -lm
 * Measures residual motion fraction on a panning texture: ~1 without comp, ~0 with. */
#include "../core/ego-motion.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#define W 320
#define H 240
#define N (W*H)
#define THRESH 24

static int failures = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); failures++; } } while (0)

static void make_texture(uint8_t *tex) {
    /* Aperiodic, mildly-blurred noise: sharp enough that a 6px pan floods a
     * background-subtractor, structured enough for robust motion estimation. */
    float *t = malloc(N * sizeof(float));
    srand(7);
    for (int i = 0; i < N; i++) t[i] = 40 + rand() % 180;
    float *tmp = malloc(N * sizeof(float));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int xm = (x - 1 + W) % W, xp = (x + 1) % W;
            int ym = (y - 1 + H) % H, yp = (y + 1) % H;
            tmp[y*W+x] = (t[y*W+x] + t[y*W+xm] + t[y*W+xp] + t[ym*W+x] + t[yp*W+x]) / 5.0f;
        }
    for (int i = 0; i < N; i++) tex[i] = (uint8_t)tmp[i];
    free(t); free(tmp);
}

static void render_pan(const uint8_t *tex, uint8_t *out, int pan) {
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int sx = (x - pan) % W;
            if (sx < 0) sx += W;
            out[y*W+x] = tex[y*W+sx];
        }
}

/* Run T panning frames; return mean residual motion fraction (skip first 3). */
static float run(const uint8_t *tex, int comp) {
    float *bg = malloc(N * sizeof(float));
    uint8_t *prev = malloc(N), *cur = malloc(N);
    render_pan(tex, prev, 0);
    for (int i = 0; i < N; i++) bg[i] = prev[i];
    double sum = 0;
    int cnt = 0;
    for (int f = 1; f <= 40; f++) {
        render_pan(tex, cur, f * 6);
        int dx, dy;
        if (comp) ego_compensate(prev, cur, bg, W, H, &dx, &dy);
        long moved = 0;
        for (int i = 0; i < N; i++) {
            float d = fabsf((float)cur[i] - bg[i]);
            if (d > THRESH) moved++;
            else bg[i] = 0.95f * bg[i] + 0.05f * cur[i];
        }
        if (f > 3) { sum += (double)moved / N; cnt++; }
        memcpy(prev, cur, N);
    }
    free(bg); free(prev); free(cur);
    return cnt ? (float)(sum / cnt) : 0;
}

int main(void) {
    uint8_t *tex = malloc(N);
    make_texture(tex);

    /* estimate correctness: a known +6px pan */
    uint8_t *a = malloc(N), *b = malloc(N);
    render_pan(tex, a, 0);
    render_pan(tex, b, 6);
    int dx, dy;
    ego_estimate(a, b, W, H, &dx, &dy);
    CHECK(dx == 6 && dy == 0, "estimate recovers +6px pan");

    float without = run(tex, 0);
    float with = run(tex, 1);
    printf("residual motion fraction: without=%.3f  with=%.3f\n", without, with);
    CHECK(without > 0.3f, "without comp: platform motion floods detector");
    CHECK(with < 0.03f, "with comp: platform motion cancelled");

    free(tex); free(a); free(b);
    if (failures == 0) printf("ego-motion: ALL PASS\n");
    else printf("ego-motion: %d FAILURES\n", failures);
    return failures ? 1 : 0;
}
