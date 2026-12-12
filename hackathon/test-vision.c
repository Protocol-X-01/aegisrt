/* Host unit test for the hackathon vision core.
 * Build: gcc -O2 -Wall -o test-vision test-vision.c vision.c -lm */
#include "vision.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); failures++; } } while (0)

#define W 32
#define H 32
#define N (W*H)

static void fill_rgb(uint8_t *Y, uint8_t *U, uint8_t *V, int r, int g, int b) {
    for (int i = 0; i < N; i++) {
        Y[i] = (uint8_t)(0.299*r + 0.587*g + 0.114*b);
        U[i] = (uint8_t)(128 + (-0.169*r - 0.331*g + 0.5*b));
        V[i] = (uint8_t)(128 + (0.5*r - 0.419*g - 0.081*b));
    }
}

static void test_color(void) {
    uint8_t *Y = malloc(N), *U = malloc(N), *V = malloc(N);
    struct { int r, g, b; color_target_t t; const char *name; } cases[] = {
        {255, 0, 0, COL_RED, "red"}, {255, 255, 0, COL_YELLOW, "yellow"},
        {0, 0, 255, COL_BLUE, "blue"}, {0, 200, 0, COL_GREEN, "green"},
        {0, 255, 255, COL_CYAN, "cyan"}, {255, 0, 255, COL_MAGENTA, "magenta"},
        {120, 60, 0, COL_BROWN, "brown"}, {255, 255, 255, COL_WHITE, "white"},
        {20, 20, 20, COL_BLACK, "black"},
    };
    for (unsigned k = 0; k < sizeof(cases)/sizeof(cases[0]); k++) {
        fill_rgb(Y, U, V, cases[k].r, cases[k].g, cases[k].b);
        float own = vision_color_score(Y, U, V, W, H, 0, 0, W, H, cases[k].t);
        CHECK(own > 0.9f, "colour matches its own target");
        /* a clearly different hue must not match */
        color_target_t other = (cases[k].t == COL_BLUE) ? COL_RED : COL_BLUE;
        float cross = vision_color_score(Y, U, V, W, H, 0, 0, W, H, other);
        CHECK(cross < 0.1f, "colour rejects a different hue");
    }
    CHECK(vision_color_score(Y, U, V, W, H, 0, 0, W, H, COL_OFF) == 0.0f, "OFF -> 0");
    free(Y); free(U); free(V);
}

static void test_night(void) {
    float g, th;
    vision_night_params(200, 24, &g, &th);
    CHECK(g == 1.0f && th == 24.0f, "bright scene: no boost");
    vision_night_params(30, 24, &g, &th);
    CHECK(g > 1.5f && th < 24.0f, "dark scene: gain up, threshold down");
    uint8_t in[4] = {10, 50, 100, 200}, out[4];
    vision_apply_gain(in, out, 4, 2.0f);
    CHECK(out[0] == 20 && out[1] == 100 && out[2] == 200 && out[3] == 255,
          "gain doubles and clamps");
}

static void test_thermal(void) {
    uint8_t r0, g0, b0, r1, g1, b1;
    vision_ironbow(0.0f, &r0, &g0, &b0);
    vision_ironbow(1.0f, &r1, &g1, &b1);
    CHECK(r0 + g0 + b0 < 30, "ironbow cold end dark");
    CHECK(r1 + g1 + b1 > 600, "ironbow hot end bright");
    uint8_t Y[4] = {0, 85, 170, 255}, rgb[12];
    vision_pseudo_thermal(Y, rgb, 4, 0, 255);
    CHECK(rgb[0] + rgb[1] + rgb[2] < rgb[9] + rgb[10] + rgb[11],
          "pseudo-thermal brightness rises with luma");
}

static void test_sensors(void) {
    sensor_caps_t caps[4];
    int n = vision_enumerate_sensors(caps, 4);
    CHECK(n >= 1, "enumerate returns a sensor");
    CHECK(vision_thermal_source(&caps[0]) == THERMAL_PSEUDO,
          "no thermal sensor -> pseudo fallback");
    sensor_caps_t thermal = {0};
    thermal.has_thermal = 1;
    CHECK(vision_thermal_source(&thermal) == THERMAL_REAL,
          "thermal sensor -> real source");
}

int main(void) {
    test_color();
    test_night();
    test_thermal();
    test_sensors();
    if (failures == 0) printf("vision: ALL PASS\n");
    else printf("vision: %d FAILURES\n", failures);
    return failures ? 1 : 0;
}
