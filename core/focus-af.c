/* AegisRT - portable contrast-autofocus (lens-tap) controller. See focus-af.h. */
#include "focus-af.h"
#include <stdlib.h>

float af_sharpness(const uint8_t *gray, int w, int h,
                   int x0, int y0, int x1, int y1) {
    if (!gray || w <= 2 || h <= 2) return 0.0f;
    if (x0 < 1) x0 = 1;
    if (y0 < 1) y0 = 1;
    if (x1 > w - 1) x1 = w - 1;
    if (y1 > h - 1) y1 = h - 1;
    if (x1 <= x0 || y1 <= y0) return 0.0f;
    double sum = 0.0;
    long cnt = 0;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            const uint8_t *r0 = gray + (y - 1) * w;
            const uint8_t *r1 = gray + y * w;
            const uint8_t *r2 = gray + (y + 1) * w;
            /* Sobel gradients */
            int gx = (r0[x + 1] + 2 * r1[x + 1] + r2[x + 1])
                   - (r0[x - 1] + 2 * r1[x - 1] + r2[x - 1]);
            int gy = (r2[x - 1] + 2 * r2[x] + r2[x + 1])
                   - (r0[x - 1] + 2 * r0[x] + r0[x + 1]);
            sum += (double)gx * gx + (double)gy * gy;
            cnt++;
        }
    }
    return cnt > 0 ? (float)(sum / cnt) : 0.0f;
}

int af_hill_climb(const af_config_t *cfg, af_measure_fn measure, void *user,
                  int *best_pos, float *best_sharp) {
    if (!cfg || !measure || !best_pos || !best_sharp) return 0;
    int lo = cfg->pos_min, hi = cfg->pos_max;
    int coarse = cfg->coarse_step, fine = cfg->fine_step;
    int budget = cfg->max_samples;
    if (hi <= lo || coarse < 1 || budget < 1) return 0;
    if (fine < 1) fine = 1;

    int samples = 0;
    int bpos = lo;
    float bsharp = -1.0f;

    /* Coarse sweep: find the sharpest basin across the whole actuator range. */
    for (int p = lo; p <= hi && samples < budget; p += coarse) {
        float s = measure(p, user);
        samples++;
        if (s > bsharp) { bsharp = s; bpos = p; }
    }
    /* Ensure the far end is sampled even if the step skipped it. */
    if (samples < budget && (hi - lo) % coarse != 0) {
        float s = measure(hi, user);
        samples++;
        if (s > bsharp) { bsharp = s; bpos = hi; }
    }

    /* Fine hill-climb around the best coarse position: step ±fine toward
     * higher sharpness until neither neighbour improves (local optimum). */
    int cur = bpos;
    float cursharp = bsharp;
    while (samples < budget) {
        int improved = 0;
        for (int d = -1; d <= 1 && samples < budget; d += 2) {
            int p = cur + d * fine;
            if (p < lo) p = lo;
            if (p > hi) p = hi;
            if (p == cur) continue;
            float s = measure(p, user);
            samples++;
            if (s > bsharp) { bsharp = s; bpos = p; }
            if (s > cursharp) { cur = p; cursharp = s; improved = 1; break; }
        }
        if (!improved) break;
    }

    *best_pos = bpos;
    *best_sharp = bsharp;
    return samples;
}
