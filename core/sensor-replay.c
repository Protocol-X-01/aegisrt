/*
 * AegisRT sensor-replay (Milestone 1)
 *
 * Producer process. Connects to the track-manager's well-known socket and
 * streams timestamped synthetic observations for a single moving target,
 * alternating EO/thermal to exercise multi-sensor association. This is the
 * worker the supervisor restarts; it is safe to kill at any time.
 *
 * Transport: Unix-domain sockets (see ipc-socket.h) - this QNX image does
 * not route Neutrino name/channel messages between processes.
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>

#include "observation.h"
#include "ipc-socket.h"

#ifndef TRACK_SOCK
#define TRACK_SOCK      "/data/aegisrt/track.sock"
#endif
#define SEND_INTERVAL_MS 50
#define CONNECT_RETRIES  50

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void ms_sleep(int ms)
{
    struct timespec d = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&d, NULL);
}

int main(void)
{
    int sid = ipc_client_connect(TRACK_SOCK, CONNECT_RETRIES);
    if (sid == -1) {
        fprintf(stderr, "[sensor-replay] cannot connect to %s: %s\n",
                TRACK_SOCK, strerror(errno));
        return 1;
    }
    printf("[sensor-replay] connected to %s (pid %d)\n", TRACK_SOCK, getpid());
    fflush(stdout);

    uint64_t obs_id = 1;
    double x = 0.0, y = 0.0;
    double vx = 0.01, vy = 0.005;
    int step = 0;

    for (;;) {
        x += vx;
        y += vy;
        if ((step++ % 50) == 0) { vx = -vx; vy = -vy; } /* bounce */

        ipc_msg_t m;
        memset(&m, 0, sizeof(m));
        m.type = MSG_OBSERVATION;
        m.length = sizeof(observation_t);
        observation_t *o = &m.payload.obs;
        o->observation_id = obs_id++;
        o->track_candidate_id = 0;
        o->timestamp_monotonic = now_ns();
        o->timestamp_source = o->timestamp_monotonic;
        o->sensor_id = 1;
        o->sensor_type = (step % 2) ? SENSOR_EO : SENSOR_THERMAL;
        o->position_estimate_x = x;
        o->position_estimate_y = y;
        o->position_uncertainty = 0.1;
        o->object_class_prob = 0.9;
        o->observation_confidence = 0.85;
        o->sensor_health = 0;
        strcpy(o->model_version, "synth-1");

        int sent = ipc_send(sid, &m, sizeof(m));
        if (sent == -1) {
            fprintf(stderr, "[sensor-replay] send failed: %s; reconnecting\n",
                    strerror(errno));
            close(sid);
            sid = ipc_client_connect(TRACK_SOCK, CONNECT_RETRIES);
            if (sid == -1) {
                fprintf(stderr, "[sensor-replay] lost track-manager; exiting "
                                "so the supervisor can restart me\n");
                return 1;
            }
        }
        ms_sleep(SEND_INTERVAL_MS);
    }
    return 0;
}
