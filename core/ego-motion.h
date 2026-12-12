/* AegisRT - ego-motion compensation core (drone-ready, portable).
 *
 * A moving platform makes the whole scene register as motion. Estimate the global
 * translation prev->cur (downsampled SAD) and shift the background model to the
 * current viewpoint so static scenery cancels and only true targets remain.
 * Hardware-agnostic: host-testable and cross-compiles for QNX.
 */
#ifndef AEGIS_EGO_MOTION_H
#define AEGIS_EGO_MOTION_H

#include <stdint.h>

/* Estimate global translation prev->cur in pixels (downsampled SAD search).
 * Writes *dx,*dy (scene displacement sign convention: cur(x)=prev(x-dx)). */
void ego_estimate(const uint8_t *prev, const uint8_t *cur, int w, int h,
                  int *dx, int *dy);

/* Shift background model by the estimated motion to align with cur. Newly
 * exposed edges are seeded from cur. dx,dy are the ego_estimate outputs. */
void ego_shift_bg(float *bg, const uint8_t *cur, int w, int h, int dx, int dy);

/* Combined: estimate + shift. Returns 1 if a shift was applied, 0 otherwise. */
int ego_compensate(const uint8_t *prev, const uint8_t *cur, float *bg,
                   int w, int h, int *dx, int *dy);

#endif /* AEGIS_EGO_MOTION_H */
