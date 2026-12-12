/*
 * AegisRT detector host test (Milestone 3).
 *
 * Generates synthetic thermal frames with known hot blobs and checks the
 * thermal-blob detector finds them at the right place with sane confidence.
 * Reproducible (fixed seed). Run:
 *
 *   gcc -O2 -Wall -Wextra -std=c11 -I core tests/detector-test.c core/detector.c -lm \
 *       -o detector-test && ./detector-test
 */
#include "detector.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <limits.h>

#define W 64
#define H 64

static uint16_t frame[W * H];

static void add_blob(int cx, int cy, double peak, double sigma)
{
    int r = (int)(sigma * 3);
    for (int y = cy - r; y <= cy + r; y++)
        for (int x = cx - r; x <= cx + r; x++) {
            if (x < 0 || y < 0 || x >= W || y >= H) continue;
            double d2 = (double)(x - cx) * (x - cx) + (double)(y - cy) * (y - cy);
            double v = peak * exp(-d2 / (2.0 * sigma * sigma));
            int idx = y * W + x;
            if (v > frame[idx])
                frame[idx] = (uint16_t)v;
        }
}

static int check(const char *name, int expect_n, int expect_cx, int expect_cy)
{
    detection_t dets[DET_MAX];
    frame_t f = { W, H, frame };
    int n = detect_thermal(&f, dets, DET_MAX);

    printf("[%s] detections=%d (expected %d)", name, n, expect_n);
    int ok = (n == expect_n);
    if (n > 0) {
        detection_t *top = &dets[0];
        printf("  top: cx=%.1f cy=%.1f area=%.0f conf=%.2f bbox=(%d,%d)-(%d,%d)",
               top->cx, top->cy, top->area, top->confidence,
               top->x0, top->y0, top->x1, top->y1);
        if (expect_cx >= 0) {
            double dx = top->cx - expect_cx, dy = top->cy - expect_cy;
            int near = (sqrt(dx * dx + dy * dy) <= 3.0);
            int conf_ok = (top->confidence > 0.5);
            ok = ok && near && conf_ok;
            printf("  centroid-near(%d,%d)=%s conf>0.5=%s",
                   expect_cx, expect_cy, near ? "yes" : "NO",
                   conf_ok ? "yes" : "NO");
        }
    }
    printf("  => %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

int main(void)
{
    srand(12345);
    int all = 1;

    frame_t invalid = { INT_MAX, 2, frame };
    detection_t dets[DET_MAX];
    int invalid_rejected = detect_thermal_checked(&invalid, dets, DET_MAX) < 0 &&
                           detect_thermal(&invalid, dets, DET_MAX) == 0;
    printf("[invalid-frame] => %s\n", invalid_rejected ? "PASS" : "FAIL");
    all &= invalid_rejected;

    /* Case 1: single hot person-blob at (40, 20). */
    for (int i = 0; i < W * H; i++)
        frame[i] = 1000 + (uint16_t)(rand() % 101);   /* bg ~1000, noise +-50 */
    add_blob(40, 20, 6000, 3.0);
    all &= check("single-blob", 1, 40, 20);

    /* Case 2: empty scene (background + noise only) -> no detection. */
    for (int i = 0; i < W * H; i++)
        frame[i] = 1000 + (uint16_t)(rand() % 101);
    all &= check("empty", 0, -1, -1);

    /* Case 3: two blobs -> two detections. */
    for (int i = 0; i < W * H; i++)
        frame[i] = 1000 + (uint16_t)(rand() % 101);
    add_blob(15, 15, 6000, 3.0);
    add_blob(50, 48, 5500, 3.0);
    all &= check("two-blobs", 2, -1, -1);

    printf("\n%s\n", all ? "ALL PASS" : "SOME FAILED");
    return all ? 0 : 1;
}
