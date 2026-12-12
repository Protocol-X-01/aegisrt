#include "flight-loop.h"
#include "thermal-detection.h"
#include "../core/ego-motion.h"
#include <math.h>
#include <string.h>

#define MOTION_THRESHOLD 24.0f
#define BACKGROUND_ALPHA 0.05f

void aegis_flight_init(aegis_flight_state_t *state)
{
    if (state) memset(state, 0, sizeof(*state));
}

static int valid_frame(const aegis_frame_t *f)
{
    if (!f->pixels || f->width <= 0 || f->height <= 0 ||
        f->width > FRAME_MAX_DIM || f->height > FRAME_MAX_DIM ||
        !f->timestamp_ns) return 0;
    size_t bpp = f->format == AEGIS_FRAME_LUMA8 ? 1 :
                 f->format == AEGIS_FRAME_THERMAL16 ? 2 : 0;
    if (!bpp) return 0;
    size_t row_bytes = (size_t)f->width * bpp;
    size_t rows = (size_t)f->height - 1;
    if (f->stride_bytes < row_bytes ||
        (rows && f->stride_bytes > (SIZE_MAX - row_bytes) / rows) ||
        f->bytes < rows * f->stride_bytes + row_bytes) return 0;
    if (bpp == 2 && (((uintptr_t)f->pixels % _Alignof(uint16_t)) ||
                     (f->stride_bytes % sizeof(uint16_t)))) return 0;
    return 1;
}

static void process_luma(aegis_flight_state_t *s, const aegis_frame_t *f,
                         const aegis_gyro_t *gyro, aegis_flight_result_t *r)
{
    uint8_t *current = s->current;
    int n = f->width * f->height;
    for (int y = 0; y < f->height; y++)
        memcpy(current + y * f->width,
               (const uint8_t *)f->pixels + (size_t)y * f->stride_bytes,
               (size_t)f->width);

    if (!s->initialized || s->width != f->width || s->height != f->height) {
        for (int i = 0; i < n; i++) s->background[i] = current[i];
        s->width = f->width; s->height = f->height; s->initialized = 1; s->ego_enabled = 0;
    } else {
        if (gyro && gyro->valid && isfinite(gyro->x) && isfinite(gyro->y) && isfinite(gyro->z)) {
            float speed = sqrtf(gyro->x * gyro->x + gyro->y * gyro->y + gyro->z * gyro->z);
            if (speed > 0.3f) s->ego_enabled = 1;
            else if (speed < 0.1f) s->ego_enabled = 0;
        } else {
            s->ego_enabled = 0; /* missing gyro is not proof of flight motion */
        }
        if (s->ego_enabled)
            ego_compensate(s->previous, current, s->background, f->width, f->height,
                           &r->shift_x, &r->shift_y);
        double sx = 0, sy = 0;
        for (int i = 0; i < n; i++) {
            float diff = fabsf((float)current[i] - s->background[i]);
            if (diff > MOTION_THRESHOLD) {
                r->motion_pixels++;
                sx += i % f->width; sy += i / f->width;
            }
            s->background[i] += BACKGROUND_ALPHA * ((float)current[i] - s->background[i]);
        }
        if (r->motion_pixels) {
            r->motion_x = sx / r->motion_pixels;
            r->motion_y = sy / r->motion_pixels;
        }
    }
    memcpy(s->previous, current, (size_t)n);
    r->ego_enabled = s->ego_enabled;
}

int aegis_flight_step(aegis_flight_state_t *s, aegis_frame_source_t *source,
                      const aegis_gyro_t *gyro, aegis_flight_result_t *out)
{
    if (!s || !source || !source->acquire || !source->release || !out) return -1;
    aegis_frame_t frame = {0};
    int got = source->acquire(source->context, &frame);
    if (got <= 0) return got == 0 ? 0 : -1;
    aegis_flight_result_t result = {0};
    int ok = valid_frame(&frame) && frame.timestamp_ns > s->last_timestamp_ns;
    if (ok) {
        result.timestamp_ns = frame.timestamp_ns;
        result.format = frame.format;
        if (frame.format == AEGIS_FRAME_LUMA8) {
            process_luma(s, &frame, gyro, &result);
        } else {
            sensor_caps_t caps = {0};
            caps.has_thermal = 1;
            result.thermal_count = vision_detect_thermal(THERMAL_REAL, &caps,
                frame.pixels, frame.bytes / sizeof(uint16_t), frame.width, frame.height,
                frame.stride_bytes / sizeof(uint16_t), result.thermal, DET_MAX);
            if (result.thermal_count < 0) ok = 0;
            /* Returning to visible-light input requires a fresh background. */
            s->initialized = 0; s->ego_enabled = 0;
        }
    }
    if (source->release(source->context) != 0) ok = 0;
    if (!ok) {
        /* Do not retain a potentially inconsistent background after a failure. */
        s->initialized = 0; s->ego_enabled = 0;
        return -1;
    }
    s->last_timestamp_ns = frame.timestamp_ns;
    *out = result;
    return 1;
}
