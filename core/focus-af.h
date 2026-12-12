/* AegisRT - portable contrast-autofocus (lens-tap) controller.
 *
 * Hardware-agnostic focus core: maximises image sharpness inside a target
 * window by hill-climbing the lens focus actuator. Unlike the camera's built-in
 * AF (which averages over a metering region and is limited to N regions), this
 * chooses the window itself, so it can focus a few-pixel subject (spider/bird).
 *
 * The measurement callback binds to any lens: Android Camera2 (step focus +
 * grab a frame) or the QNX Camera API (camera_set_focus + capture). The core
 * algorithm is pure C, host-testable, and cross-compiles for QNX (qcc).
 */
#ifndef AEGIS_FOCUS_AF_H
#define AEGIS_FOCUS_AF_H

#include <stdint.h>

/* Sharpness of a grayscale window: Tenengrad (sum of squared Sobel gradient
 * magnitudes), normalised by pixel count. Higher = sharper. Returns 0 for an
 * empty/invalid window. */
float af_sharpness(const uint8_t *gray, int w, int h,
                   int x0, int y0, int x1, int y1);

/* Focus actuator search configuration. */
typedef struct {
    int pos_min;       /* minimum focus position (actuator units) */
    int pos_max;       /* maximum focus position */
    int coarse_step;   /* coarse sweep step (>0) */
    int fine_step;     /* fine refinement step (>0, <= coarse_step) */
    int max_samples;   /* hard budget on measure() calls (honest cap) */
} af_config_t;

/* Set focus to `pos`, then return the target window's sharpness (or <0 on
 * error). `user` is opaque caller state (camera handle, frame buffer, ...). */
typedef float (*af_measure_fn)(int pos, void *user);

/* Hill-climb to the sharpest focus position: coarse sweep for the basin, then
 * fine ±step refinement. Writes *best_pos / *best_sharp. Returns the number of
 * measure() samples used (<= cfg->max_samples). A budget exhaustion still
 * returns the best position found so far (never claims more than it measured).
 * Returns 0 samples on invalid config. */
int af_hill_climb(const af_config_t *cfg, af_measure_fn measure, void *user,
                  int *best_pos, float *best_sharp);

#endif /* AEGIS_FOCUS_AF_H */
