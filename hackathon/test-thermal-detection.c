/* Synthetic raw frames exercise the adapter; this is not a physical-sensor test. */
#include "thermal-detection.h"
#include "../core/observation.h"
#include <stdint.h>
#include <stdio.h>

#define W 32
#define H 32
#define STRIDE 40

static uint16_t samples[H * STRIDE];
static uint16_t packed[H * W];
static detection_t detections[DET_MAX];
static int failures;

#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

static void background(void)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < STRIDE; x++)
            samples[y * STRIDE + x] = x < W ? 1000 : 65535;
}

static void hot_box(int x0, int y0)
{
    for (int y = y0; y < y0 + 5; y++)
        for (int x = x0; x < x0 + 5; x++)
            samples[y * STRIDE + x] = 6000;
}

int main(void)
{
    sensor_caps_t thermal = {0}, colour = {0};
    thermal.has_thermal = 1;
    colour.has_color = 1;
    background();
    hot_box(5, 6);
    hot_box(22, 20);

    int count = vision_detect_thermal(THERMAL_REAL, &thermal, samples, H * STRIDE,
                                      W, H, STRIDE, detections, DET_MAX);
    CHECK(count == 2, "two hot blobs in padded raw frame");
    if (count == 2) {
        CHECK(detections[0].cx == 7 && detections[0].cy == 8, "first centroid");
        CHECK(detections[1].cx == 24 && detections[1].cy == 22, "second centroid");
    }
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            packed[y * W + x] = samples[y * STRIDE + x];
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, packed, H * W,
                               W, H, W, detections, DET_MAX) == 2,
          "two hot blobs in packed raw frame");
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, packed, H * W,
                               W, H, W, detections, 1) == 1,
          "output capacity is respected");
    CHECK(vision_detect_thermal(THERMAL_PSEUDO, &thermal, samples, H * STRIDE,
                               W, H, STRIDE, detections, DET_MAX) == THERMAL_DETECT_UNAVAILABLE,
          "pseudo-thermal is never accepted as a thermal sensor frame");
    CHECK(vision_detect_thermal(THERMAL_REAL, &colour, samples, H * STRIDE,
                               W, H, STRIDE, detections, DET_MAX) == THERMAL_DETECT_UNAVAILABLE,
          "colour-only capability is unavailable");
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, samples, (H - 1) * STRIDE + W - 1,
                               W, H, STRIDE, detections, DET_MAX) == THERMAL_DETECT_INVALID,
          "short buffer rejected");
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, samples, SIZE_MAX,
                               W, H, SIZE_MAX, detections, DET_MAX) == THERMAL_DETECT_INVALID,
          "overflowing stride rejected");
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, samples, H * STRIDE,
                               FRAME_MAX_DIM + 1, H, STRIDE, detections, DET_MAX) == THERMAL_DETECT_INVALID,
          "oversized frame rejected");
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, samples, H * STRIDE,
                               W, H, STRIDE, NULL, DET_MAX) == THERMAL_DETECT_INVALID,
          "missing output rejected");
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, samples, H * STRIDE,
                               W, H, STRIDE, detections, DET_MAX + 1) == THERMAL_DETECT_INVALID,
          "excessive detection capacity rejected");
    background();
    CHECK(vision_detect_thermal(THERMAL_REAL, &thermal, samples, H * STRIDE,
                               W, H, STRIDE, detections, DET_MAX) == 0,
          "uniform frame has no hot blobs");

    printf("thermal detection: %s\n", failures ? "FAILED" : "ALL PASS");
    return failures ? 1 : 0;
}
