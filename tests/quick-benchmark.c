/*
 * Quick benchmark for enhanced grid search algorithms
 *
 * This benchmark runs a small number of tests to verify that our enhanced
 * algorithms are working and provide performance improvements.
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../core/grid-search.h"

#define QUICK_TEST_COUNT 10

static double rand_double() {
    return (double)rand() / (double)RAND_MAX;
}

int main() {
    printf("=== AegisRT Quick Grid Search Benchmark ===\n");
    printf("Running %d quick tests to verify enhanced algorithms\n\n", QUICK_TEST_COUNT);
    
    srand(time(NULL));
    
    grid_dim_t grid = {10, 10}; // Smaller grid for quick testing
    double sigma = 0.15;
    
    long long linear_total = 0;
    long long grid_total = 0;
    long long enhanced_total = 0;
    
    printf("Test #  Linear  Grid    Enhanced  Improvement\n");
    printf("-----   ------  ----    --------  -----------\n");
    
    for (int i = 0; i < QUICK_TEST_COUNT; i++) {
        point_t target = {rand_double(), rand_double()};
        point_t hint = {target.x + (rand_double() - 0.5) * 0.2, 
                        target.y + (rand_double() - 0.5) * 0.2};
        point_t velocity = {(rand_double() - 0.5) * 0.01, 
                            (rand_double() - 0.5) * 0.01};
        
        // Clamp hints to valid range
        if (hint.x < 0.0) hint.x = 0.0;
        if (hint.x > 1.0) hint.x = 1.0;
        if (hint.y < 0.0) hint.y = 0.0;
        if (hint.y > 1.0) hint.y = 1.0;
        
        int linear_result = search_linear(&grid, &target);
        int grid_result = search_grid(&grid, &target, &hint, sigma);
        int enhanced_result = search_grid_enhanced(&grid, &target, &hint, &velocity, sigma);
        
        linear_total += linear_result;
        grid_total += grid_result;
        enhanced_total += enhanced_result;
        
        printf("%3d     %4d    %4d    %4d      ", i+1, linear_result, grid_result, enhanced_result);
        
        // Show improvement
        if (grid_result < linear_result) {
            double improvement = (double)linear_result / grid_result;
            printf("%.1fx", improvement);
        } else {
            printf("----");
        }
        printf("\n");
    }
    
    printf("\n=== Summary ===\n");
    printf("Average cells visited:\n");
    printf("  Linear:     %.1f\n", (double)linear_total / QUICK_TEST_COUNT);
    printf("  Grid:       %.1f\n", (double)grid_total / QUICK_TEST_COUNT);
    printf("  Enhanced:   %.1f\n", (double)enhanced_total / QUICK_TEST_COUNT);
    
    double grid_speedup = (double)linear_total / grid_total;
    double enhanced_speedup = (double)linear_total / enhanced_total;
    
    printf("\nSpeedup vs Linear:\n");
    printf("  Grid:       %.1fx\n", grid_speedup);
    printf("  Enhanced:   %.1fx\n", enhanced_speedup);
    
    printf("\n=== Quick Benchmark Complete ===\n");
    
    return 0;
}