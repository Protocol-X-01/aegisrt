/* Host unit test for the portable contrast-AF (lens-tap) controller.
 * Build: gcc -O2 -Wall -o test-focus-af test-focus-af.c ../core/focus-af.c -lm
 * Verifies: sharpness metric, hill-climb finds the focus peak (any position),
 * edge peaks, honest budget cap, invalid-config safety. */
#include "../core/focus-af.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

/* Synthetic sharpness-vs-focus curve: Gaussian peak at `true` position. */
typedef struct { int true_pos; double sigma; double peak; int calls; } curve_t;
static float curve_measure(int pos, void *user) {
    curve_t *c = (curve_t *)user;
    c->calls++;
    double d = pos - c->true_pos;
    return (float)(c->peak * exp(-(d * d) / (2 * c->sigma * c->sigma)));
}

static void test_sharpness(void) {
    int w = 64, h = 64;
    uint8_t *sharp = malloc(w * h);
    uint8_t *blur = malloc(w * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            sharp[y * w + x] = (x < w / 2) ? 0 : 255;   /* crisp vertical edge */
            blur[y * w + x] = (uint8_t)(128 + 40 * sin(x * 0.2)); /* soft */
        }
    float ss = af_sharpness(sharp, w, h, 1, 1, w - 1, h - 1);
    float sb = af_sharpness(blur, w, h, 1, 1, w - 1, h - 1);
    CHECK(ss > sb, "sharp edge scores higher than soft gradient");
    CHECK(af_sharpness(sharp, w, h, 10, 10, 10, 10) == 0.0f, "empty window -> 0");
    CHECK(af_sharpness(NULL, w, h, 0, 0, w, h) == 0.0f, "null frame -> 0");
    free(sharp); free(blur);
}

static void test_climb(int true_pos, int lo, int hi, const char *msg) {
    curve_t c = { true_pos, 40.0, 1000.0, 0 };
    af_config_t cfg = { lo, hi, 50, 5, 200 };
    int bp = -1; float bs = -1;
    int n = af_hill_climb(&cfg, curve_measure, &c, &bp, &bs);
    CHECK(n > 0 && n <= cfg.max_samples, "samples within budget");
    CHECK(n == c.calls, "sample count matches measure calls");
    CHECK(abs(bp - true_pos) <= cfg.fine_step, msg);
    CHECK(bs > 0.0f, "found positive sharpness");
}

int main(void) {
    test_sharpness();
    test_climb(635, 0, 1000, "finds interior focus peak within fine step");
    test_climb(120, 0, 1000, "finds early focus peak");
    test_climb(0, 0, 1000, "finds peak at min edge");
    test_climb(1000, 0, 1000, "finds peak at max edge");

    /* Honest budget cap: tiny budget must not overrun. */
    curve_t c = { 635, 40.0, 1000.0, 0 };
    af_config_t cfg = { 0, 1000, 50, 5, 3 };
    int bp; float bs;
    int n = af_hill_climb(&cfg, curve_measure, &c, &bp, &bs);
    CHECK(n <= 3, "budget cap respected");

    /* Invalid config -> 0 samples, no crash. */
    af_config_t bad = { 0, 0, 50, 5, 10 };
    CHECK(af_hill_climb(&bad, curve_measure, &c, &bp, &bs) == 0, "invalid range -> 0");
    CHECK(af_hill_climb(NULL, curve_measure, &c, &bp, &bs) == 0, "null cfg -> 0");

    if (failures == 0) printf("focus-af: ALL PASS\n");
    else printf("focus-af: %d FAILURES\n", failures);
    return failures ? 1 : 0;
}
