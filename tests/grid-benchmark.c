/*
 * AegisRT grid-search benchmark (host, portable core).
 *
 * Compares the naive linear sweep against the probability-weighted grid search
 * on the same metric: cells visited to find a moving target. The "hint" is a
 * last-known position that is slightly stale (the target has moved a little),
 * which is the realistic SAR case. Run:
 *
 *   gcc -O2 -Wall -Wextra -std=c11 -I core tests/grid-benchmark.c \
 *       core/grid-search.c -lm -o grid-benchmark && ./grid-benchmark
 */
#include "grid-search.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

int main(void)
{
    int rows = 100, cols = 100;
    int trials = 5000;
    double sigma = 0.08;      /* search uncertainty (normalized) */
    double per_cell_ms = 50.0; /* sensor dwell + processing per cell */

    grid_dim_t g = { rows, cols };
    srand((unsigned)time(NULL));

    long lin_sum = 0, grid_sum = 0;
    int lin_worst = 0, grid_worst = 0;

    for (int t = 0; t < trials; t++) {
        double tx = (double)rand() / (double)RAND_MAX;
        double ty = (double)rand() / (double)RAND_MAX;
        point_t target = { tx, ty };

        /* last-known position: the target moved a little since the hint */
        double ang = (double)rand() / (double)RAND_MAX * 2.0 * M_PI;
        double dist = 0.4 * sigma * ((double)rand() / (double)RAND_MAX);
        point_t hint = { clamp01(tx + cos(ang) * dist),
                         clamp01(ty + sin(ang) * dist) };

        int lin = search_linear(&g, &target);
        int grd = search_grid(&g, &target, &hint, sigma);
        lin_sum += lin;
        grid_sum += grd;
        if (lin > lin_worst) lin_worst = lin;
        if (grd > grid_worst) grid_worst = grd;
    }

    double lin_avg = (double)lin_sum / trials;
    double grid_avg = (double)grid_sum / trials;

    printf("AegisRT grid-search benchmark (host, portable core)\n");
    printf("  grid: %dx%d = %d cells\n", rows, cols, rows * cols);
    printf("  trials: %d   hint sigma: %.3f   assumed per-cell dwell: %.0f ms\n\n",
           trials, sigma, per_cell_ms);
    printf("  %-20s %12s %14s\n", "strategy", "avg cells", "modeled time");
    printf("  %-20s %12.0f %13.1f s\n", "linear sweep", lin_avg,
           lin_avg * per_cell_ms / 1000.0);
    printf("  %-20s %12.0f %13.1f s\n", "grid (weighted)", grid_avg,
           grid_avg * per_cell_ms / 1000.0);
    printf("\n  worst-case cells:  linear=%d   grid=%d\n", lin_worst, grid_worst);
    printf("  average cell-count ratio: %.1fx fewer cells for grid\n",
           lin_avg / grid_avg);
    return 0;
}
