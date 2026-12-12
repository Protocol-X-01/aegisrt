/* AegisRT Hackathon - sensor-capable vision core. See vision.h. */
#include "vision.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float angdist(float a, float b) {
    float d = fabsf(a - b);
    if (d > 360.0f) d -= 360.0f;
    return d < 360.0f - d ? d : 360.0f - d;
}

static int pixel_match(float Y, float U, float V, color_target_t t) {
    float du = U - 128.0f, dv = V - 128.0f;
    float sat = hypotf(du, dv);
    float ang = atan2f(dv, du) * 180.0f / (float)M_PI;
    if (ang < 0) ang += 360.0f;
    switch (t) {
        case COL_WHITE:   return sat < 20 && Y > 200;
        case COL_GRAY:    return sat < 20 && Y >= 60 && Y <= 200;
        case COL_BLACK:   return sat < 25 && Y < 60;
        case COL_BROWN:   return sat > 30 && angdist(ang, 139) < 30 && Y < 110;
        case COL_RED:     return sat > 60 && angdist(ang, 109) < 25 && Y > 60;
        case COL_ORANGE:  return sat > 50 && angdist(ang, 139) < 22 && Y > 110;
        case COL_YELLOW:  return sat > 50 && angdist(ang, 171) < 22 && Y > 120;
        case COL_GREEN:   return sat > 40 && angdist(ang, 232) < 30;
        case COL_CYAN:    return sat > 50 && angdist(ang, 289) < 25;
        case COL_BLUE:    return sat > 50 && angdist(ang, 351) < 25;
        case COL_PURPLE:  return sat > 40 && angdist(ang, 20) < 25;
        case COL_MAGENTA: return sat > 60 && angdist(ang, 52) < 20 && Y < 160;
        case COL_PINK:    return sat > 20 && sat < 90 && angdist(ang, 81) < 22 && Y > 140;
        default:          return 0;
    }
}

float vision_color_score(const uint8_t *Y, const uint8_t *U, const uint8_t *V,
                         int w, int h, int x0, int y0, int x1, int y1,
                         color_target_t t) {
    if (!Y || !U || !V || t == COL_OFF) return 0.0f;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) return 0.0f;
    long match = 0, cnt = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int p = y * w + x;
            match += pixel_match(Y[p], U[p], V[p], t);
            cnt++;
        }
    return cnt > 0 ? (float)match / (float)cnt : 0.0f;
}

float vision_scene_luma(const uint8_t *Y, int n) {
    if (!Y || n <= 0) return 0.0f;
    double s = 0;
    for (int i = 0; i < n; i++) s += Y[i];
    return (float)(s / n);
}

void vision_night_params(float mean_luma, float base_thresh,
                         float *gain, float *thresh) {
    float g = 1.0f, th = base_thresh;
    if (mean_luma < 120.0f) {
        float m = mean_luma < 15.0f ? 15.0f : mean_luma;
        g = 120.0f / m;
        if (g > 3.0f) g = 3.0f;
        th = base_thresh * (mean_luma / 120.0f);
        if (th < base_thresh * 0.4f) th = base_thresh * 0.4f;
    }
    if (gain) *gain = g;
    if (thresh) *thresh = th;
}

void vision_apply_gain(const uint8_t *in, uint8_t *out, int n, float gain) {
    if (!in || !out) return;
    for (int i = 0; i < n; i++) {
        float v = in[i] * gain;
        out[i] = (uint8_t)(v > 255.0f ? 255 : (v < 0 ? 0 : v));
    }
}

/* Ironbow control points: black -> purple -> red -> orange -> yellow -> white. */
static const float IB[][4] = {
    {0.00f,   0,   0,   0},
    {0.25f,  60,   0,  90},
    {0.50f, 180,   0,  90},
    {0.70f, 230,  80,   0},
    {0.85f, 250, 180,   0},
    {1.00f, 255, 255, 200},
};

void vision_ironbow(float t, uint8_t *r, uint8_t *g, uint8_t *b) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    int i = 0;
    while (i < 4 && t > IB[i + 1][0]) i++;
    float span = IB[i + 1][0] - IB[i][0];
    float f = span > 0 ? (t - IB[i][0]) / span : 0;
    if (r) *r = (uint8_t)(IB[i][1] + (IB[i + 1][1] - IB[i][1]) * f);
    if (g) *g = (uint8_t)(IB[i][2] + (IB[i + 1][2] - IB[i][2]) * f);
    if (b) *b = (uint8_t)(IB[i][3] + (IB[i + 1][3] - IB[i][3]) * f);
}

void vision_pseudo_thermal(const uint8_t *Y, uint8_t *rgb, int n,
                           uint8_t lo, uint8_t hi) {
    if (!Y || !rgb || hi <= lo) return;
    float span = (float)(hi - lo);
    for (int i = 0; i < n; i++) {
        float t = ((float)Y[i] - lo) / span;
        vision_ironbow(t, &rgb[3 * i], &rgb[3 * i + 1], &rgb[3 * i + 2]);
    }
}

thermal_src_t vision_thermal_source(const sensor_caps_t *c) {
    return (c && c->has_thermal) ? THERMAL_REAL : THERMAL_PSEUDO;
}

int vision_enumerate_sensors(sensor_caps_t *out, int max) {
    if (!out || max < 1) return 0;
#ifdef HAVE_QNX_CAMERA
    /* The QNX Camera adapter is not implemented in this tree. A platform binding
     * must provide this function before building with HAVE_QNX_CAMERA. */
    extern int qnx_camera_enumerate(sensor_caps_t *, int);
    return qnx_camera_enumerate(out, max);
#else
    /* Portable stub: a colour-only sensor (no thermal/depth). Honest default
     * for host/QEMU where no real sensor is attached. */
    memset(&out[0], 0, sizeof(out[0]));
    strncpy(out[0].name, "color-camera", sizeof(out[0].name) - 1);
    out[0].has_color = 1;
    return 1;
#endif
}
