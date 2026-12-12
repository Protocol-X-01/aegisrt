/* AegisRT Hackathon - sensor-capable vision core (separate QNX module).
 *
 * Portable, host-testable vision processing for the hackathon submission:
 *   - colour gate   : isolate a target colour by chroma hue (no training)
 *   - night boost   : low-light gain + detection-sensitivity recommendation
 *   - thermal view  : ironbow colormap and pseudo-thermal luma rendering
 *   - sensor caps   : capability and source-selection interfaces; portable stub
 *
 * A lens/sensor capture binding has not yet been implemented. This core is
 * hardware-agnostic and builds on host and QNX independent of real sensors.
 */
#ifndef AEGIS_VISION_H
#define AEGIS_VISION_H

#include <stdint.h>

/* ---- colour gate ---- */
typedef enum {
    COL_OFF = 0, COL_RED, COL_ORANGE, COL_YELLOW, COL_GREEN, COL_CYAN,
    COL_BLUE, COL_PURPLE, COL_MAGENTA, COL_PINK, COL_BROWN,
    COL_WHITE, COL_GRAY, COL_BLACK
} color_target_t;

/* Fraction (0..1) of pixels in the window matching the target colour.
 * Y/U/V are full-resolution planes (caller upsamples chroma). COL_OFF -> 0. */
float vision_color_score(const uint8_t *Y, const uint8_t *U, const uint8_t *V,
                         int w, int h, int x0, int y0, int x1, int y1,
                         color_target_t t);

/* ---- night boost ---- */
/* Mean scene luma (0..255). */
float vision_scene_luma(const uint8_t *Y, int n);
/* Recommend low-light settings from mean luma: gain (>=1) and a lowered motion
 * threshold. Bright scenes -> gain 1, base threshold. */
void vision_night_params(float mean_luma, float base_thresh,
                         float *gain, float *thresh);
/* Apply gain to a luma frame in place-safe manner (out may equal in). */
void vision_apply_gain(const uint8_t *in, uint8_t *out, int n, float gain);

/* ---- thermal view ---- */
typedef enum { THERMAL_REAL = 0, THERMAL_PSEUDO } thermal_src_t;
/* Ironbow colormap: t in 0..1 -> RGB. */
void vision_ironbow(float t, uint8_t *r, uint8_t *g, uint8_t *b);
/* Render a pseudo-thermal RGB image from a luma frame (min..max normalised). */
void vision_pseudo_thermal(const uint8_t *Y, uint8_t *rgb, int n,
                           uint8_t lo, uint8_t hi);

/* ---- sensor capability abstraction ---- */
typedef struct {
    char name[32];
    int has_color;
    int has_thermal;   /* real thermal sensor present */
    int has_depth;
} sensor_caps_t;

/* Choose the thermal source: real when a thermal sensor exists, else pseudo. */
thermal_src_t vision_thermal_source(const sensor_caps_t *c);

/* Enumerate available sensors. The portable stub reports a colour-only sensor;
 * a QNX camera adapter must be provided for HAVE_QNX_CAMERA. Returns count. */
int vision_enumerate_sensors(sensor_caps_t *out, int max);

#endif /* AEGIS_VISION_H */
