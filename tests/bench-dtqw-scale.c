/*
 * DTQW scaling benchmark: does the quantum-walk search keep its advantage
 * as the grid grows, and at what compute cost?
 *
 * Honesty rules:
 *  - DTQW probes are capped by a budget; "found" is tracked explicitly.
 *    A run that exhausts its budget is a MISS, never counted as a cheap find.
 *  - Cells-averages for DTQW are over successful finds only; the miss rate
 *    is reported next to them so the numbers cannot flatter the walker.
 *  - Wall time per call is measured for every strategy: DTQW trades compute
 *    for fewer probes, which only pays when a probe is expensive (sensor
 *    slew, UAV repositioning) rather than free (memory read).
 *
 * Scenarios:
 *  - far:  hint and target independent uniform random (worst case).
 *  - near: target within ~0.08 of the hint (realistic stale-track case).
 *
 * Build: gcc -O2 -Wall -Wextra -std=c11 -I core tests/bench-dtqw-scale.c \
 *        core/grid-search.c -lm -o bench-dtqw-scale
 */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include "grid-search.h"

#define MAX_TRIALS 20

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static double urand(void) { return (double)rand() / RAND_MAX; }

typedef struct {
    long cells;
    int found;
    double ms;
} run_t;

static void bench_one(const grid_dim_t *g, int trials, int near,
                      double *lin_avg, double *grid_avg, double *grid_ms,
                      run_t *dtqw, run_t *dtqw_r)
{
    int total = g->rows * g->cols;
    int budget = g->rows + g->cols;
    if (budget < 50) budget = 50;
    double sigma = 0.15;

    long lin_sum = 0, grid_sum = 0;
    double g_ms = 0.0;
    memset(dtqw, 0, sizeof(*dtqw));
    memset(dtqw_r, 0, sizeof(*dtqw_r));

    for (int i = 0; i < trials; i++) {
        point_t hint = { urand(), urand() };
        point_t target;
        if (near) {
            target.x = hint.x + (urand() - 0.5) * 0.16;
            target.y = hint.y + (urand() - 0.5) * 0.16;
            if (target.x < 0) target.x = 0;
            if (target.x > 0.999) target.x = 0.999;
            if (target.y < 0) target.y = 0;
            if (target.y > 0.999) target.y = 0.999;
        } else {
            target.x = urand(); target.y = urand();
        }

        lin_sum += search_linear(g, &target);

        double t0 = now_ms();
        grid_sum += search_grid(g, &target, &hint, sigma);
        g_ms += now_ms() - t0;

        int found = 0;
        t0 = now_ms();
        int cells = search_dtqw_ex(g, &target, &hint, sigma, budget, &found);
        dtqw->ms += now_ms() - t0;
        dtqw->found += found;
        if (found) dtqw->cells += cells;

        found = 0;
        t0 = now_ms();
        cells = search_dtqw_restarted_ex(g, &target, &hint, sigma, budget, &found);
        dtqw_r->ms += now_ms() - t0;
        dtqw_r->found += found;
        if (found) dtqw_r->cells += cells;
    }

    *lin_avg = (double)lin_sum / trials;
    *grid_avg = (double)grid_sum / trials;
    *grid_ms = g_ms / trials;
    dtqw->ms /= trials;
    dtqw_r->ms /= trials;
    (void)total;
}

static void print_row(const char *scen, int n, double lin, double grid,
                      double grid_ms, const run_t *d, const run_t *r, int trials)
{
    double d_avg = d->found ? (double)d->cells / d->found : 0.0;
    double r_avg = r->found ? (double)r->cells / r->found : 0.0;
    printf("%-5s %5d %8.1f %8.1f %7.2f | %3d/%d %7.1f %8.2f | %3d/%d %7.1f %8.2f",
           scen, n, lin, grid, grid_ms,
           d->found, trials, d_avg, d->ms,
           r->found, trials, r_avg, r->ms);
    if (d->found == trials && d_avg > 0)
        printf(" | %5.1fx", grid / d_avg);
    else
        printf(" |   n/a");
    printf("\n");
}

static void peak_rss_kb(void)
{
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f))
        if (strncmp(line, "VmHWM:", 6) == 0)
            printf("peak RSS: %s", line + 6);
    fclose(f);
}

int main(int argc, char **argv)
{
    int sizes[] = {10, 32, 64, 100, 200, 300, 500, 1000};
    int nsizes = (int)(sizeof(sizes) / sizeof(sizes[0]));
    int max_size = argc > 1 ? atoi(argv[1]) : 1000;

    srand(12345);
    printf("DTQW scaling benchmark (sigma=0.15, budget=max(50,rows+cols) probes)\n");
    printf("DTQW cells = mean over FOUND runs only; found=x/y shows misses.\n");
    printf("speedup = grid-cells / dtqw-cells, only when DTQW found every target.\n\n");
    printf("%-5s %5s %8s %8s %7s | %5s %7s %8s | %5s %7s %8s | %6s\n",
           "scen", "N", "linear", "grid", "grid_ms",
           "found", "cells", "ms", "found", "cells", "ms", "vs grid");
    printf("---------------------------------------------------------------------"
           "------------------\n");

    for (int s = 0; s < nsizes; s++) {
        int n = sizes[s];
        if (n > max_size) break;
        grid_dim_t g = { n, n };
        int trials = n >= 1000 ? 6 : MAX_TRIALS;
        double lin, grid, g_ms;
        run_t d, r;

        bench_one(&g, trials, 0, &lin, &grid, &g_ms, &d, &r);
        print_row("far", n, lin, grid, g_ms, &d, &r, trials);
        bench_one(&g, trials, 1, &lin, &grid, &g_ms, &d, &r);
        print_row("near", n, lin, grid, g_ms, &d, &r, trials);
        fflush(stdout);
    }

    printf("\n");
    peak_rss_kb();
    return 0;
}
