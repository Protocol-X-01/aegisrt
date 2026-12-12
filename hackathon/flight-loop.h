/* Perception-only flight loop: no aircraft or camera actuator commands. */
#ifndef AEGIS_FLIGHT_LOOP_H
#define AEGIS_FLIGHT_LOOP_H

#include "frame-source.h"
#include "../core/observation.h"
#include "../core/detector.h"

typedef struct {
    float x, y, z; /* angular velocity, rad/s */
    int valid;
} aegis_gyro_t;

typedef struct {
    int width, height, initialized, ego_enabled;
    uint64_t last_timestamp_ns;
    uint8_t previous[FRAME_MAX_DIM * FRAME_MAX_DIM];
    uint8_t current[FRAME_MAX_DIM * FRAME_MAX_DIM];
    float background[FRAME_MAX_DIM * FRAME_MAX_DIM];
} aegis_flight_state_t;

typedef struct {
    uint64_t timestamp_ns;
    aegis_frame_format_t format;
    int ego_enabled, shift_x, shift_y;
    int motion_pixels;
    double motion_x, motion_y; /* pixel centroid; only valid if motion_pixels > 0 */
    int thermal_count;
    detection_t thermal[DET_MAX];
} aegis_flight_result_t;

void aegis_flight_init(aegis_flight_state_t *state);
/* Acquires, processes, and releases one frame. Output is valid only for 1.
 * 0 = no frame; -1 = source, buffer, timestamp, processing or release error.
 * A valid thermal format must only be set by an adapter for genuine raw thermal
 * samples; this function cannot authenticate a sensor's origin. */
int aegis_flight_step(aegis_flight_state_t *state, aegis_frame_source_t *source,
                      const aegis_gyro_t *gyro, aegis_flight_result_t *out);

#endif
