/* Borrowed camera frames. The provider owns the buffer until release(). */
#ifndef AEGIS_FRAME_SOURCE_H
#define AEGIS_FRAME_SOURCE_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    AEGIS_FRAME_LUMA8 = 1,
    AEGIS_FRAME_THERMAL16 = 2
} aegis_frame_format_t;

typedef struct {
    const void *pixels;
    size_t bytes;
    size_t stride_bytes;
    int width, height;
    aegis_frame_format_t format;
    uint64_t timestamp_ns; /* monotonic acquisition time, not exposure time */
} aegis_frame_t;

typedef struct {
    void *context;
    /* 1 = frame, 0 = temporarily unavailable, negative = error. */
    int (*acquire)(void *context, aegis_frame_t *frame);
    /* Called exactly once for every successful acquire. */
    int (*release)(void *context);
} aegis_frame_source_t;

#endif
