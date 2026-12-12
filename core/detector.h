/*
 * AegisRT thermal-blob detector (Milestone 3) - portable core, no QNX dep.
 *
 * A real, deterministic thermal detection algorithm (not a black-box model):
 *   1. background statistics (mean/std) over the frame
 *   2. adaptive threshold = mean + k*std
 *   3. connected components (4-connected BFS) on the hot mask
 *   4. shape/area filters (person-likeness: compact, plausible aspect ratio)
 *   5. confidence from contrast + area
 *
 * This is the "replaceable service" detector: the architecture point is that it
 * is an isolated process behind a stable interface, so it can be swapped for a
 * learned model (e.g. a small YOLO) without touching the rest of the stack.
 */
#ifndef AEGISRT_DETECTOR_H
#define AEGISRT_DETECTOR_H

#include <stdint.h>

#define DET_MAX        16

typedef struct {
    int      x0, y0, x1, y1;   /* bounding box, inclusive, pixels */
    double   cx, cy;           /* centroid, pixels */
    double   area;             /* pixel count */
    double   peak;             /* peak intensity (raw) */
    double   confidence;       /* 0..1 */
    int      valid;
} detection_t;

typedef struct {
    int            width, height;
    const uint16_t *pixels;    /* row-major thermal intensities */
} frame_t;

/* As below, but returns -1 for invalid input or allocation failure. */
int detect_thermal_checked(const frame_t *f, detection_t *dets, int max_dets);

/* Run the thermal-blob person detector on a frame. Fills dets[0..n-1] sorted
 * by confidence (descending). Returns the number of detections (0..max_dets),
 * or 0 on invalid input/allocation failure for compatibility with old callers. */
int detect_thermal(const frame_t *f, detection_t *dets, int max_dets);

#endif /* AEGISRT_DETECTOR_H */
