/*
 * Grover scaling benchmark: probes vs classical probability ranking.
 *
 * Grover simulates the coherent target check a quantum device would apply in
 * superposition. Probe count (position measurements) is the metric that
 * matters when each probe is a sensor slew; wall time shows the compute price
 * of classical simulation. Misses are reported, never hidden.
 *
 * Build: gcc -O2 -Wall -Wextra -std=c11 -I core tests/bench-grover.c \
 *        core/grid-search.c -lm -o bench-grover
 */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "grid-search.h"

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}
static double urand(void) { return (double)rand() / RAND_MAX; }

int main(int argc, char **argv)
{
    int sizes[] = {10, 32, 64, 100, 200, 300, 500, 1000};
    int nsizes = (int)(sizeof(sizes) / sizeof(sizes[0]));
    int max_size = argc > 1 ? atoi(argv[1]) : 500;
    const int PROBES = 24;

    srand(12345);
    printf("Grover scaling (budget %d probes; ~pi/4*sqrt(N) coherent iterations/run)\n", PROBES);
    printf("probes = mean over FOUND runs; found=x/y shows misses.\n\n");
    printf("%-5s %5s %9s %8s | %5s %7s %9s | %7s\n",
           "scen", "N", "grid", "grid_ms", "found", "probes", "ms", "speedup");
    printf("---------------------------------------------------------------\n");

    for (int s = 0; s < nsizes; s++) {
        int n = sizes[s];
        if (n > max_size) break;
        grid_dim_t g = {n, n};
        int trials = n >= 1000 ? 2 : n >= 500 ? 6 : n >= 300 ? 10 : 20;

        for (int near = 0; near < 2; near++) {
            long grid_sum = 0;
            double g_ms = 0.0;
            int hit = 0;
            long p_sum = 0;
            double o_ms = 0.0;
            for (int i = 0; i < trials; i++) {
                point_t h = {urand(), urand()};
                point_t t;
                if (near) {
                    t.x = h.x + (urand() - 0.5) * 0.16;
                    t.y = h.y + (urand() - 0.5) * 0.16;
                    if (t.x < 0) t.x = 0;
                    if (t.x > 0.999) t.x = 0.999;
                    if (t.y < 0) t.y = 0;
                    if (t.y > 0.999) t.y = 0.999;
                } else {
                    t.x = urand();
                    t.y = urand();
                }
                double t0 = now_ms();
                grid_sum += search_grid(&g, &t, &h, 0.15);
                g_ms += now_ms() - t0;

                int f = 0;
                t0 = now_ms();
                int p = search_grover_ex(&g, &t, &h, 0.15, PROBES, &f);
                o_ms += now_ms() - t0;
                hit += f;
                if (f) p_sum += p;
            }
            double gr = (double)grid_sum / trials;
            double op = hit ? (double)p_sum / hit : 0.0;
            printf("%-5s %5d %9.1f %8.2f | %3d/%d %7.1f %9.1f |",
                   near ? "near" : "far", n, gr, g_ms / trials,
                   hit, trials, op, o_ms / trials);
            if (hit == trials && op > 0)
                printf(" %6.1fx", gr / op);
            else
                printf("     n/a");
            printf("\n");
            fflush(stdout);
        }
    }
    return 0;
}
