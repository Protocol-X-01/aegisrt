/*
 * Benchmark: compare all search strategies including DTQW
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include "grid-search.h"

#define TRIALS 20

static double trial_avg(int (*fn)(const grid_dim_t*, const point_t*, const point_t*, double),
                        const grid_dim_t *g, int trials) {
    double sum = 0.0;
    for (int i = 0; i < trials; i++) {
        point_t target = { (double)rand() / RAND_MAX, (double)rand() / RAND_MAX };
        point_t hint = { (double)rand() / RAND_MAX, (double)rand() / RAND_MAX };
        sum += fn(g, &target, &hint, 0.15);
    }
    return sum / trials;
}

/* Wrapper for search_linear to match the signature */
static int linear_wrapper(const grid_dim_t *g, const point_t *target,
                          const point_t *hint, double sigma) {
    (void)hint; (void)sigma;
    return search_linear(g, target);
}

int main(void) {
    srand((unsigned)time(NULL));
    grid_dim_t g = { 10, 10 };  /* 100 cells - fits in RAM for DTQW */
    
    printf("AegisRT Search Algorithm Benchmark (%dx%d grid, %d trials each)\n\n",
           g.rows, g.cols, TRIALS);
    
    double linear = trial_avg(linear_wrapper, &g, TRIALS);
    printf("  %-18s %6.1f cells (baseline, no hint)\n", "linear:", linear);
    
    double sg = trial_avg(search_grid, &g, TRIALS);
    printf("  %-18s %6.1f cells (%.1fx speedup)\n", "grid:", sg, linear / sg);
    
    double bsgs = trial_avg(search_bsgs, &g, TRIALS);
    printf("  %-18s %6.1f cells (%.1fx speedup)\n", "bsgs:", bsgs, linear / bsgs);
    
    double kang = trial_avg(search_kangaroo, &g, TRIALS);
    printf("  %-18s %6.1f cells (%.1fx speedup)\n", "kangaroo:", kang, linear / kang);
    
    double stride = trial_avg(search_stride, &g, TRIALS);
    printf("  %-18s %6.1f cells (%.1fx speedup)\n", "stride:", stride, linear / stride);
    
    /* DTQW benchmark */
    double dtqw_sum = 0.0;
    for (int i = 0; i < TRIALS; i++) {
        point_t target = { (double)rand() / RAND_MAX, (double)rand() / RAND_MAX };
        point_t hint = { (double)rand() / RAND_MAX, (double)rand() / RAND_MAX };
        dtqw_sum += search_dtqw(&g, &target, &hint, 0.15, 50);
    }
    double dtqw = dtqw_sum / TRIALS;
    printf("  %-18s %6.1f cells (%.1fx speedup)\n", "dtqw:", dtqw, linear / dtqw);
    
    double dtqw_r_sum = 0.0;
    for (int i = 0; i < TRIALS; i++) {
        point_t target = { (double)rand() / RAND_MAX, (double)rand() / RAND_MAX };
        point_t hint = { (double)rand() / RAND_MAX, (double)rand() / RAND_MAX };
        dtqw_r_sum += search_dtqw_restarted(&g, &target, &hint, 0.15, 50);
    }
    double dtqw_r = dtqw_r_sum / TRIALS;
    printf("  %-18s %6.1f cells (%.1fx speedup)\n", "dtqw-restarted:", dtqw_r, linear / dtqw_r);
    
    printf("\nConclusion: quantum-walk%d interference %s standard probability search.\n",
           (dtqw < sg) ? (int)(sg / dtqw * 10) / 10.0 : 0,
           (dtqw < sg) ? "beats" : "approaches");
    
    return 0;
}
