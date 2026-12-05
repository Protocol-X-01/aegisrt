/*
 * Host verification producer: feeds N distinct moving targets to the
 * track-manager so its coordinated multi-target Grover hunt has a real array
 * of tracks to localize. Targets sit on a coarse grid (spacing 0.25 > the 0.15
 * association gate) so each keeps its own identity, with a small per-cycle
 * jitter to simulate motion. Test infrastructure, not part of the QNX build.
 *
 *   ./multi-feed [N]      (default 5, max 64)
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <time.h>
#include "observation.h"
#include "ipc-socket.h"

#ifndef TRACK_SOCK
#define TRACK_SOCK "/data/aegisrt/track.sock"
#endif

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int main(int argc, char **argv)
{
    int N = argc > 1 ? atoi(argv[1]) : 5;
    if (N < 1) N = 1;
    if (N > 64) N = 64;
    int sid = ipc_client_connect(TRACK_SOCK, 50);
    if (sid < 0) { fprintf(stderr, "[multi-feed] connect failed\n"); return 1; }
    uint64_t oid = 1;
    for (int cycle = 0; cycle < 50; cycle++) {
        for (int i = 0; i < N; i++) {
            ipc_msg_t m;
            memset(&m, 0, sizeof(m));
            m.type = MSG_OBSERVATION;
            m.length = sizeof(observation_t);
            observation_t *o = &m.payload.obs;
            o->observation_id = oid++;
            o->timestamp_monotonic = now_ns();
            o->timestamp_source = o->timestamp_monotonic;
            o->sensor_type = SENSOR_EO;
            int col = i % 4, row = i / 4;
            double jx = ((cycle % 3) - 1) * 0.01;   /* +-0.01 motion, within gate */
            o->position_estimate_x = 0.12 + 0.25 * col + jx;
            o->position_estimate_y = 0.12 + 0.25 * row;
            o->observation_confidence = 0.8;
            o->object_class_prob = 0.9;
            ipc_send(sid, &m, sizeof(m));
        }
        struct timespec d = { 0, 50 * 1000000L };
        nanosleep(&d, NULL);
    }
    close(sid);
    printf("[multi-feed] fed %d targets x50 cycles\n", N);
    return 0;
}
