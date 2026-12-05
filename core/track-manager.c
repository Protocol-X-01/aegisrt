/*
 * AegisRT track-manager (Milestone 1)
 *
 * Long-lived QNX service. Listens on a well-known Unix socket, receives
 * timestamped observations from the sensor producers, associates them into
 * persistent tracks, and records timing. It is the process that must
 * survive worker churn: it is never restarted by the demo.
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
#include <sys/select.h>

#include "observation.h"
#include "grid-search.h"
#include "ipc-socket.h"

#ifndef TRACK_SOCK
#define TRACK_SOCK   "/data/aegisrt/track.sock"
#endif
#define MAX_CLIENTS  8
#define MAX_TRACKS   64
#define ASSOC_RADIUS 0.15  /* position units; nearest-track gate (multi-object) */

/* Stale-track search planning (Milestone 2 differentiator): when a track has no
 * fresh evidence, compute where to look next with the probability-weighted grid
 * instead of a linear sweep. */
#define STALE_NS         (1000000000LL)  /* 1.0 s without evidence = stale */
#define SEARCH_GRID      20              /* 20x20 search-plan grid */
#define SEARCH_SIGMA     0.15
#define PLAN_TOP_N       5
#define PLAN_INTERVAL_NS (800000000LL)   /* re-plan a stale track at most /0.8 s */

/* Coordinated multi-target quantum hunt: ONE Grover search localizes ALL active
 * tracks at once (~N probes vs a classical sweep that must reach the last
 * object). Runs on a global interval over every track, fresh or stale. */
#define QMULTI_GRID         32           /* 32x32 realtime search grid */
#define QMULTI_INTERVAL_NS  (800000000LL)

static track_t  tracks[MAX_TRACKS];
static int       ntracks = 0;
static uint64_t  next_track_id = 1;
static uint64_t  obs_count = 0;
static int64_t   last_plan_at[MAX_TRACKS];
static int64_t   last_multi_at = 0;

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/* Nearest-track association within the gate; create a track if none. */
static track_t *find_or_create(double x, double y)
{
    int best = -1;
    double best_d2 = ASSOC_RADIUS * ASSOC_RADIUS;
    for (int i = 0; i < ntracks; i++) {
        double dx = tracks[i].estimated_position_x - x;
        double dy = tracks[i].estimated_position_y - y;
        double d2 = dx * dx + dy * dy;
        if (d2 < best_d2) { best_d2 = d2; best = i; }
    }
    if (best >= 0)
        return &tracks[best];
    if (ntracks < MAX_TRACKS) {
        track_t *t = &tracks[ntracks++];
        memset(t, 0, sizeof(*t));
        t->track_id = next_track_id++;
        t->created_at = now_ns();
        return t;
    }
    return NULL;
}

/* Emit a grid search plan for a stale track: the top-N cells to look next,
 * ranked by the probability model centred on the last-known position. */
static void emit_search_plan(int i, int64_t now)
{
    track_t *t = &tracks[i];
    grid_dim_t g = { SEARCH_GRID, SEARCH_GRID };
    point_t hint = { t->estimated_position_x, t->estimated_position_y };
    int cells[PLAN_TOP_N];
    int n = search_top_cells(&g, &hint, SEARCH_SIGMA, cells, PLAN_TOP_N);
    printf("[search-plan] track=%llu stale (%lld ms since evidence); look next:",
           (unsigned long long)t->track_id,
           (long long)((now - t->last_updated_at) / 1000000));
    for (int k = 0; k < n; k++) {
        int r = cells[k] / SEARCH_GRID, c = cells[k] % SEARCH_GRID;
        printf(" (%d,%d)", c, r);
    }
    printf("\n");
    fflush(stdout);
    last_plan_at[i] = now;
}

/* Coordinated multi-target Grover hunt: localize ALL active tracks in one
 * quantum search and emit the measured cell sequence as the slew plan. The
 * classical comparator is a single linear sweep that must reach the LAST
 * object's row-major cell (max position among the tracks). */
static void emit_quantum_multi_plan(int64_t now)
{
    grid_dim_t g = { QMULTI_GRID, QMULTI_GRID };
    point_t targets[MAX_TRACKS];
    int found[MAX_TRACKS];
    int cells[2 * MAX_TRACKS + 4];
    int budget = 2 * ntracks + 4;
    for (int i = 0; i < ntracks; i++) {
        targets[i].x = tracks[i].estimated_position_x;
        targets[i].y = tracks[i].estimated_position_y;
    }
    int probes = search_grover_multi_plan_ex(&g, targets, ntracks, NULL,
                                             SEARCH_SIGMA, budget, found, cells);
    int localized = 0, maxlin = 0;
    for (int i = 0; i < ntracks; i++) {
        localized += found[i];
        int lp = search_linear(&g, &targets[i]);
        if (lp > maxlin) maxlin = lp;
    }
    printf("[quantum-multi] tracks=%d localized=%d/%d probes=%d grid=%dx%d "
           "vs classical-sweep=%d (%.1fx); plan:",
           ntracks, localized, ntracks, probes, QMULTI_GRID, QMULTI_GRID,
           maxlin, (double)maxlin / (probes > 0 ? probes : 1));
    int show = probes < 16 ? probes : 16;
    for (int k = 0; k < show; k++) {
        int r = cells[k] / QMULTI_GRID, c = cells[k] % QMULTI_GRID;
        printf(" (%d,%d)", c, r);
    }
    if (probes > show) printf(" ...");
    printf("\n");
    fflush(stdout);
    last_multi_at = now;
}

/* Run the stale-track planner over all tracks. Called on every received message
 * (observation or heartbeat) so it also fires while the target is lost. */
static void run_planner(int64_t now)
{
    for (int i = 0; i < ntracks; i++) {
        int64_t age = now - tracks[i].last_updated_at;
        if (age > STALE_NS && (now - last_plan_at[i]) > PLAN_INTERVAL_NS)
            emit_search_plan(i, now);
    }
    /* Coordinated quantum hunt over the whole track array, on a global interval. */
    if (ntracks > 0 && (now - last_multi_at) > QMULTI_INTERVAL_NS)
        emit_quantum_multi_plan(now);
}

int main(void)
{
    int listen_fd = ipc_server_start(TRACK_SOCK);
    if (listen_fd == -1) {
        fprintf(stderr, "[track-manager] cannot listen on %s: %s\n",
                TRACK_SOCK, strerror(errno));
        return 1;
    }
    printf("[track-manager] ready on %s (pid %d)\n", TRACK_SOCK, getpid());
    fflush(stdout);

    int clients[MAX_CLIENTS];
    int nclients = 0;
    ipc_msg_t m;

    for (;;) {
        fd_set readset;
        FD_ZERO(&readset);
        FD_SET(listen_fd, &readset);
        int maxfd = listen_fd;
        for (int i = 0; i < nclients; i++) {
            FD_SET(clients[i], &readset);
            if (clients[i] > maxfd)
                maxfd = clients[i];
        }
        if (select(maxfd + 1, &readset, NULL, NULL, NULL) == -1) {
            if (errno == EINTR)
                continue;
            break;
        }

        if (FD_ISSET(listen_fd, &readset)) {
            int c = ipc_server_accept(listen_fd);
            if (c >= 0) {
                if (nclients < MAX_CLIENTS)
                    clients[nclients++] = c;
                else
                    close(c);
            }
        }

        for (int i = 0; i < nclients; i++) {
            if (!FD_ISSET(clients[i], &readset))
                continue;
            int n = ipc_recv(clients[i], &m, sizeof(m));
            if (n <= 0) {
                close(clients[i]);
                clients[i] = clients[--nclients];
                continue;
            }

            int64_t t_recv = now_ns();

            if (m.type == MSG_OBSERVATION) {
                observation_t o = m.payload.obs;
                o.observation_age = t_recv - o.timestamp_monotonic;
                obs_count++;

                track_t *t = find_or_create(o.position_estimate_x,
                                            o.position_estimate_y);
                if (t) {
                    t->estimated_position_x = o.position_estimate_x;
                    t->estimated_position_y = o.position_estimate_y;
                    t->last_updated_at = t_recv;
                    t->freshness = o.observation_age;
                    t->track_confidence = o.observation_confidence;
                    t->supporting_sensors |= (1u << (o.sensor_type & 0x1Fu));
                    t->update_count++;

                    if (obs_count % 20 == 0) {
                        printf("[track] id=%llu x=%.2f y=%.2f conf=%.2f "
                               "sensors=0x%02x updates=%u age=%lldms\n",
                               (unsigned long long)t->track_id,
                               t->estimated_position_x,
                               t->estimated_position_y,
                               t->track_confidence,
                               t->supporting_sensors,
                               t->update_count,
                               (long long)(o.observation_age / 1000000));
                        fflush(stdout);
                    }
                }
            } else if (m.type == MSG_HEARTBEAT) {
                /* Heartbeats keep the planner alive while the target is lost. */
            }

            run_planner(t_recv);
        }
    }

    for (int i = 0; i < nclients; i++)
        close(clients[i]);
    close(listen_fd);
    printf("[track-manager] shutting down after %llu observations, %d tracks\n",
           (unsigned long long)obs_count, ntracks);
    return 0;
}
