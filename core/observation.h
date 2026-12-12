/*
 * AegisRT - observation and track schemas (Milestone 1)
 *
 * Mission-neutral data model shared across all QNX services.
 * Three values that must stay separate:
 *   - observation confidence: how sure one model is about one frame
 *   - track confidence:       how strongly an object is supported across time/sensors
 *   - review priority:        how urgently an operator should look at a track
 */
#ifndef AEGISRT_OBSERVATION_H
#define AEGISRT_OBSERVATION_H

#include <stdint.h>

/* Sensor types (bit positions used in track supporting/conflicting masks). */
#define SENSOR_EO         1u
#define SENSOR_THERMAL    2u
#define SENSOR_GEOSPATIAL 3u

/* An observation: one sensor's view of one candidate at one instant. */
typedef struct {
    uint64_t observation_id;       /* unique, monotonic per producer */
    uint64_t track_candidate_id;   /* 0 = unassigned */
    int64_t  timestamp_monotonic;  /* ns, CLOCK_MONOTONIC at capture */
    int64_t  timestamp_source;     /* ns, sensor's own clock */
    uint32_t sensor_id;
    uint32_t sensor_type;          /* SENSOR_* */
    double   position_estimate_x;
    double   position_estimate_y;
    double   position_uncertainty;
    double   object_class_prob;    /* 0..1 for the target class */
    double   observation_confidence;
    uint32_t sensor_health;        /* 0 = ok, nonzero = degraded */
    int64_t  observation_age;      /* ns, computed at ingest (recv - capture) */
    char     model_version[16];
} observation_t;

/* A fused track: persistent identity across time and sensors. */
typedef struct {
    uint64_t track_id;
    int64_t  created_at;
    int64_t  last_updated_at;
    double   estimated_position_x;
    double   estimated_position_y;
    double   estimated_velocity_x;
    double   estimated_velocity_y;
    double   classification_distribution;
    double   track_confidence;
    uint32_t review_priority;
    uint32_t supporting_sensors;   /* bitmask of SENSOR_* */
    uint32_t conflicting_sensors;  /* bitmask of SENSOR_* */
    uint32_t degradation_state;    /* 0 = nominal */
    int64_t  freshness;            /* ns, age of newest evidence */
    uint32_t update_count;
} track_t;

/* IPC message envelope carried over QNX native messaging. */
typedef struct {
    uint32_t type;
    uint32_t length;
    union {
        observation_t obs;
        uint64_t      heartbeat_seq;
    } payload;
} ipc_msg_t;

#define MSG_OBSERVATION 1u
#define MSG_HEARTBEAT   2u

/* A thermal frame carried from frame-source to detector-service over its own
 * channel. Fixed max dimension keeps the message a bounded, copyable blob. */
#define FRAME_MAX_DIM 128
typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t seq;
    uint16_t pixels[FRAME_MAX_DIM * FRAME_MAX_DIM];
} frame_msg_t;

#endif /* AEGISRT_OBSERVATION_H */
