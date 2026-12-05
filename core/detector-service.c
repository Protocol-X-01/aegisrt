/*
 * AegisRT detector-service (Milestone 3)
 *
 * The isolated perception service. Listens on /data/aegisrt/detect.sock,
 * receives thermal frames from the frame-source, runs the thermal-blob
 * detector, and forwards detections (as observations) to the track-manager
 * over /data/aegisrt/track.sock. When a frame yields no detection it sends a
 * heartbeat so the track-manager can still run its stale-track search planner.
 *
 * This is the "replaceable service": the detector sits behind a stable IPC
 * interface, so it can be swapped for a learned model without touching the rest
 * of the stack.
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
#include "detector.h"
#include "ipc-socket.h"

#ifndef DETECT_SOCK
#define DETECT_SOCK "/data/aegisrt/detect.sock"
#endif
#ifndef TRACK_SOCK
#define TRACK_SOCK  "/data/aegisrt/track.sock"
#endif
#define CONNECT_RETRIES 50

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int main(void)
{
    int listen_fd = ipc_server_start(DETECT_SOCK);
    if (listen_fd == -1) {
        fprintf(stderr, "[detector-service] cannot listen on %s: %s\n",
                DETECT_SOCK, strerror(errno));
        return 1;
    }

    int tsid = ipc_client_connect(TRACK_SOCK, CONNECT_RETRIES);
    if (tsid == -1) {
        fprintf(stderr, "[detector-service] cannot connect to %s\n", TRACK_SOCK);
        return 1;
    }

    int fid = ipc_server_accept(listen_fd);
    if (fid == -1) {
        fprintf(stderr, "[detector-service] accept: %s\n", strerror(errno));
        return 1;
    }
    printf("[detector-service] ready on %s -> %s (pid %d)\n",
           DETECT_SOCK, TRACK_SOCK, getpid());
    fflush(stdout);

    uint64_t obs_id = 1;
    uint64_t hb_seq = 0;
    uint32_t frames = 0;

    for (;;) {
        frame_msg_t fm;
        int n = ipc_recv(fid, &fm, sizeof(fm));
        if (n <= 0) {
            /* frame-source went away; wait for the next one. */
            close(fid);
            fid = ipc_server_accept(listen_fd);
            if (fid == -1)
                continue;
            continue;
        }
        frames++;

        frame_t f = { (int)fm.width, (int)fm.height, fm.pixels };
        detection_t dets[DET_MAX];
        int nd = detect_thermal(&f, dets, DET_MAX);

        if (nd > 0) {
            for (int i = 0; i < nd; i++) {
                detection_t *d = &dets[i];
                ipc_msg_t m;
                memset(&m, 0, sizeof(m));
                m.type = MSG_OBSERVATION;
                m.length = sizeof(observation_t);
                observation_t *o = &m.payload.obs;
                o->observation_id = obs_id++;
                o->track_candidate_id = 0;
                o->timestamp_monotonic = now_ns();
                o->timestamp_source = o->timestamp_monotonic;
                o->sensor_id = 2;
                o->sensor_type = SENSOR_THERMAL;
                o->position_estimate_x = d->cx / (double)fm.width;
                o->position_estimate_y = d->cy / (double)fm.height;
                o->position_uncertainty = 0.05;
                o->object_class_prob = d->confidence;
                o->observation_confidence = d->confidence;
                o->sensor_health = 0;
                strcpy(o->model_version, "thermal-blob-1");

                int sent = ipc_send(tsid, &m, sizeof(m));
                if (sent == -1) {
                    fprintf(stderr, "[detector-service] send to track failed: "
                                    "%s; reconnecting\n", strerror(errno));
                    close(tsid);
                    tsid = ipc_client_connect(TRACK_SOCK, CONNECT_RETRIES);
                    if (tsid == -1) {
                        fprintf(stderr, "[detector-service] lost track-manager; "
                                        "exiting\n");
                        return 1;
                    }
                }
            }
        } else {
            /* No target this frame: heartbeat so the planner can run. */
            ipc_msg_t m;
            memset(&m, 0, sizeof(m));
            m.type = MSG_HEARTBEAT;
            m.length = sizeof(uint64_t);
            m.payload.heartbeat_seq = ++hb_seq;
            ipc_send(tsid, &m, sizeof(m));
        }

        if (frames % 25 == 0) {
            printf("[detector-service] frame %u: %d detection(s)\n", frames, nd);
            fflush(stdout);
        }
    }

    close(fid);
    close(tsid);
    close(listen_fd);
    return 0;
}
