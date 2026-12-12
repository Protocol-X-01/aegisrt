#include "thermal-detection.h"
#include "../core/observation.h"
#include <stdlib.h>
#include <string.h>

int vision_detect_thermal(thermal_src_t source, const sensor_caps_t *caps,
                          const uint16_t *pixels, size_t sample_count,
                          int width, int height, size_t stride_samples,
                          detection_t *out, int max_dets)
{
    if (!caps || !pixels || !out || width <= 0 || height <= 0 ||
        width > FRAME_MAX_DIM || height > FRAME_MAX_DIM ||
        max_dets <= 0 || max_dets > DET_MAX || stride_samples < (size_t)width)
        return THERMAL_DETECT_INVALID;

    if (source != THERMAL_REAL || !caps->has_thermal)
        return THERMAL_DETECT_UNAVAILABLE;

    size_t rows = (size_t)height - 1;
    if (rows && stride_samples > (SIZE_MAX - (size_t)width) / rows)
        return THERMAL_DETECT_INVALID;
    if (sample_count < rows * stride_samples + (size_t)width)
        return THERMAL_DETECT_INVALID;

    uint16_t *packed = NULL;
    if (stride_samples != (size_t)width) {
        packed = malloc((size_t)width * (size_t)height * sizeof(*packed));
        if (!packed) return THERMAL_DETECT_NO_MEMORY;
        for (int y = 0; y < height; y++)
            memcpy(packed + (size_t)y * (size_t)width,
                   pixels + (size_t)y * stride_samples,
                   (size_t)width * sizeof(*packed));
    }

    frame_t frame = { width, height, packed ? packed : pixels };
    int count = detect_thermal_checked(&frame, out, max_dets);
    free(packed);
    return count < 0 ? THERMAL_DETECT_NO_MEMORY : count;
}
