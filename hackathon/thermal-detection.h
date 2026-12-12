/* Adapter from raw thermal sensor samples to the portable hot-blob detector. */
#ifndef AEGISRT_THERMAL_DETECTION_H
#define AEGISRT_THERMAL_DETECTION_H

#include <stddef.h>
#include <stdint.h>
#include "vision.h"
#include "../core/detector.h"

#define THERMAL_DETECT_INVALID     (-1)
#define THERMAL_DETECT_UNAVAILABLE (-2)
#define THERMAL_DETECT_NO_MEMORY   (-3)

/* Detect warm blobs in a raw 16-bit thermal frame supplied by a sensor adapter.
 * Larger sample values must correspond to warmer objects; colorized images,
 * visible-light luma and other formats must not be passed as thermal samples.
 * stride_samples is the number of uint16_t samples between rows; sample_count
 * is the available buffer length in samples. The caller owns the input/output.
 *
 * Both the source tag and capabilities come from the caller; they cannot prove
 * the sensor is real. The adapter must establish provenance and format. Width
 * and height are limited to FRAME_MAX_DIM to match the existing frame pipeline.
 * Returns a detection count, or a negative THERMAL_DETECT_* error. Detections
 * are hot-blob candidates, not validated person or temperature measurements. */
int vision_detect_thermal(thermal_src_t source, const sensor_caps_t *caps,
                          const uint16_t *pixels, size_t sample_count,
                          int width, int height, size_t stride_samples,
                          detection_t *out, int max_dets);

#endif
