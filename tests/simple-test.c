#include <stdio.h>
#include <stdlib.h>
#include "../core/grid-search.h"

int main() {
    printf("Testing enhanced grid search functions...\n");
    
    grid_dim_t grid = {5, 5};
    point_t target = {0.5, 0.5};
    point_t hint = {0.5, 0.5};
    point_t velocity = {0.01, 0.01};
    double sigma = 0.15;
    
    printf("Testing basic grid search...\n");
    int result1 = search_grid(&grid, &target, &hint, sigma);
    printf("Basic grid search result: %d\n", result1);
    
    printf("Testing enhanced grid search...\n");
    int result2 = search_grid_enhanced(&grid, &target, &hint, &velocity, sigma);
    printf("Enhanced grid search result: %d\n", result2);
    
    printf("Testing top cells...\n");
    int top_cells[3];
    int count = search_top_cells(&grid, &hint, sigma, top_cells, 3);
    printf("Top cells count: %d\n", count);
    for (int i = 0; i < count; i++) {
        printf("  Cell %d: %d\n", i, top_cells[i]);
    }
    
    printf("Simple test completed successfully!\n");
    return 0;
}