/*
 * AegisRT frame-source (Milestone 3)
 *
 * Producer process: the sensor feed. Generates synthetic thermal frames with a
 * moving hot "person" blob and streams them to the detector-service over a
 * Unix-domain socket. It periodically loses the target (occlusion / out-of-FOV)
 * so the track-manager's stale-track search planner has something to react to.
 * This is the worker the supervisor restarts; it is safe to kill at any time.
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
#include <math.h>

#include "observation.h"
#include "ipc-socket.h"

#ifndef DETECT_SOCK
#define DETECT_SOCK  "/data/aegisrt/detect.sock"
#endif
#define FW           64
#define FH           64
#define FRAME_MS     100
#define HIDE_EVERY   50    /* every 50 frames (5 s) ... */
#define HIDE_LEN     20    /* ... hide the target for 20 frames (2 s) */
#define CONNECT_RETRIES 50
#define MAX_TARGETS  16    /* multi-target: N independent moving hot blobs */

static void ms_sleep(int ms)
{
    struct timespec d = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&d, NULL);
}

int main(int argc, char **argv)
{
    int sid = ipc_client_connect(DETECT_SOCK, CONNECT_RETRIES);
    if (sid == -1) {
        fprintf(stderr, "[frame-source] cannot connect to %s: %s\n",
                DETECT_SOCK, strerror(errno));
        return 1;
    }
    printf("[frame-source] connected to %s (pid %d)\n", DETECT_SOCK, getpid());
    fflush(stdout);

    /* N targets (argv[1], default 1 = original single-target behaviour). Each
     * multi-target sits in its own grid lane and oscillates within +-0.08 of
     * home, so blobs stay separated and the detector resolves N distinct ones. */
    int ntargets = argc > 1 ? atoi(argv[1]) : 1;
    if (ntargets < 1) ntargets = 1;
    if (ntargets > MAX_TARGETS) ntargets = MAX_TARGETS;
    double hx[MAX_TARGETS], hy[MAX_TARGETS];
    double tx[MAX_TARGETS], ty[MAX_TARGETS], tvx[MAX_TARGETS], tvy[MAX_TARGETS];
    srand(42);
    for (int i = 0; i < ntargets; i++) {
        if (ntargets == 1) {
            hx[i] = 0.6; hy[i] = 0.3; tvx[i] = 0.004; tvy[i] = 0.002;
        } else {
            int col = i % 4, row = i / 4;
            hx[i] = 0.16 + 0.22 * col;
            hy[i] = 0.16 + 0.22 * row;
            tvx[i] = 0.002 * ((i % 2) ? 1 : -1);
            tvy[i] = 0.0015 * ((i % 3) ? 1 : -1);
        }
        tx[i] = hx[i]; ty[i] = hy[i];
    }
    uint32_t seq = 0;
    int frame = 0;
    printf("[frame-source] %d target(s)\n", ntargets);
    fflush(stdout);

    for (;;) {
        int phase = frame % HIDE_EVERY;
        int hidden = (phase >= (HIDE_EVERY - HIDE_LEN));

        frame_msg_t fm;
        memset(&fm, 0, sizeof(fm));
        fm.width = FW;
        fm.height = FH;
        fm.seq = seq++;
        for (int yy = 0; yy < FH; yy++)
            for (int xx = 0; xx < FW; xx++)
                fm.pixels[yy * FW + xx] = 1000 + (uint16_t)(rand() % 101);

        if (!hidden) {
            int r = (ntargets == 1) ? 9 : 6;
            double sig = (ntargets == 1) ? 3.0 : 2.0;
            for (int t = 0; t < ntargets; t++) {
                int cx = (int)(tx[t] * FW), cy = (int)(ty[t] * FH);
                for (int yy = cy - r; yy <= cy + r; yy++)
                    for (int xx = cx - r; xx <= cx + r; xx++) {
                        if (xx < 0 || yy < 0 || xx >= FW || yy >= FH)
                            continue;
                        double d2 = (double)(xx - cx) * (xx - cx) +
                                    (double)(yy - cy) * (yy - cy);
                        double v = 6000.0 * exp(-d2 / (2.0 * sig * sig));
                        int idx = yy * FW + xx;
                        if (v > fm.pixels[idx])
                            fm.pixels[idx] = (uint16_t)v;
                    }
            }
        }

        int sent = ipc_send(sid, &fm, sizeof(fm));
        if (sent == -1) {
            fprintf(stderr, "[frame-source] send failed: %s; reconnecting\n",
                    strerror(errno));
            close(sid);
            sid = ipc_client_connect(DETECT_SOCK, CONNECT_RETRIES);
            if (sid == -1) {
                fprintf(stderr, "[frame-source] lost detector-service; exiting "
                                "so the supervisor can restart me\n");
                return 1;
            }
        }

        for (int t = 0; t < ntargets; t++) {
            tx[t] += tvx[t]; ty[t] += tvy[t];
            double lox = (ntargets == 1) ? 0.1 : hx[t] - 0.08;
            double hix = (ntargets == 1) ? 0.9 : hx[t] + 0.08;
            double loy = (ntargets == 1) ? 0.1 : hy[t] - 0.08;
            double hiy = (ntargets == 1) ? 0.9 : hy[t] + 0.08;
            if (tx[t] < lox || tx[t] > hix) tvx[t] = -tvx[t];
            if (ty[t] < loy || ty[t] > hiy) tvy[t] = -tvy[t];
        }
        frame++;
        ms_sleep(FRAME_MS);
    }
    return 0;
}
