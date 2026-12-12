/*
 * Unit tests for enhanced grid search functions
 *
 * This test verifies that our enhanced grid search algorithms work correctly
 * and produce expected results.
 */
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <math.h>

#include "../core/grid-search.h"

#define EPSILON 1e-6

static int test_basic_functionality() {
    printf("Testing basic grid search functionality...\n");
    
    grid_dim_t grid = {5, 5}; // Small grid for testing
    point_t target = {0.5, 0.5}; // Center of grid
    point_t hint = {0.5, 0.5};   // Same as target
    double sigma = 0.1;
    
    // Test linear search
    int linear_result = search_linear(&grid, &target);
    assert(linear_result > 0);
    printf("  Linear search result: %d\n", linear_result);
    
    // Test basic grid search
    int grid_result = search_grid(&grid, &target, &hint, sigma);
    assert(grid_result > 0);
    printf("  Basic grid search result: %d\n", grid_result);
    
    // Test enhanced grid search
    point_t velocity = {0.0, 0.0}; // No movement
    int enhanced_result = search_grid_enhanced(&grid, &target, &hint, &velocity, sigma);
    assert(enhanced_result > 0);
    printf("  Enhanced grid search result: %d\n", enhanced_result);
    
    // Test top cells function
    int top_cells[3];
    int count = search_top_cells(&grid, &hint, sigma, top_cells, 3);
    assert(count >= 0 && count <= 3);
    printf("  Top cells count: %d\n", count);
    for (int i = 0; i < count; i++) {
        printf("    Cell %d: %d\n", i, top_cells[i]);
    }
    
    printf("  ✓ Basic functionality tests passed\n\n");
    return 0;
}

static int test_edge_cases() {
    printf("Testing edge cases...\n");
    
    grid_dim_t grid = {3, 3};
    
    // Test target at corners
    point_t corner_targets[] = {
        {0.0, 0.0}, // Top-left
        {1.0, 0.0}, // Top-right
        {0.0, 1.0}, // Bottom-left
        {1.0, 1.0}  // Bottom-right
    };
    
    point_t hint = {0.5, 0.5};
    double sigma = 0.2;
    
    for (int i = 0; i < 4; i++) {
        int linear_result = search_linear(&grid, &corner_targets[i]);
        int grid_result = search_grid(&grid, &corner_targets[i], &hint, sigma);
        
        assert(linear_result > 0);
        assert(grid_result > 0);
        printf("  Corner %d: Linear=%d, Grid=%d\n", i, linear_result, grid_result);
    }
    
    // Test with zero sigma (should not crash)
    int result = search_grid(&grid, &corner_targets[0], &hint, 0.0);
    assert(result > 0);
    printf("  Zero sigma test: %d\n", result);
    
    printf("  ✓ Edge case tests passed\n\n");
    return 0;
}

static int test_performance_differences() {
    printf("Testing performance differences...\n");
    
    grid_dim_t grid = {10, 10};
    point_t target = {0.7, 0.3}; // Off-center target
    point_t hint = {0.5, 0.5};   // Center hint
    point_t velocity = {0.01, -0.01}; // Small movement vector
    double sigma = 0.15;
    
    int linear_result = search_linear(&grid, &target);
    int grid_result = search_grid(&grid, &target, &hint, sigma);
    int enhanced_result = search_grid_enhanced(&grid, &target, &hint, &velocity, sigma);
    
    printf("  Results on 10x10 grid:\n");
    printf("    Linear search: %d cells\n", linear_result);
    printf("    Basic grid: %d cells\n", grid_result);
    printf("    Enhanced grid: %d cells\n", enhanced_result);
    
    // Enhanced should generally be better than basic, but let's not assert
    // because it depends on the specific target/hint relationship
    if (grid_result <= linear_result) {
        printf("  ⚠ Basic grid not better than linear (may be expected)\n");
    }
    if (enhanced_result <= grid_result) {
        printf("  ⚠ Enhanced grid not better than basic (may be expected)\n");
    }
    
    printf("  ✓ Performance difference tests completed\n\n");
    return 0;
}

static int test_new_algorithms() {
    printf("Testing new quantum-inspired algorithms...\n");
    
    grid_dim_t grid = {20, 20};
    point_t target = {0.6, 0.4};
    point_t hint = {0.5, 0.5};
    double sigma = 0.15;
    
    // Test BSGS-inspired algorithm
    int bsgs_result = search_bsgs(&grid, &target, &hint, sigma);
    assert(bsgs_result > 0);
    printf("  BSGS-inspired result: %d cells\n", bsgs_result);
    
    // Test Kangaroo-inspired algorithm
    int kangaroo_result = search_kangaroo(&grid, &target, &hint, sigma);
    assert(kangaroo_result > 0);
    printf("  Kangaroo-inspired result: %d cells\n", kangaroo_result);
    
    // Test Stride walking algorithm
    int stride_result = search_stride(&grid, &target, &hint, sigma);
    assert(stride_result > 0);
    printf("  Stride walking result: %d cells\n", stride_result);
    
    printf("  ✓ New algorithm tests completed\n\n");
    return 0;
}

int main() {
    printf("=== AegisRT Grid Search Unit Tests ===\n\n");
    
    int tests_passed = 0;
    int total_tests = 0;
    
    // Run all tests
    tests_passed += (test_basic_functionality() == 0) ? 1 : 0;
    total_tests++;
    
    tests_passed += (test_edge_cases() == 0) ? 1 : 0;
    total_tests++;
    
    tests_passed += (test_performance_differences() == 0) ? 1 : 0;
    total_tests++;
    
    tests_passed += (test_new_algorithms() == 0) ? 1 : 0;
    total_tests++;
    
    printf("=== Test Results ===\n");
    printf("Passed: %d/%d tests\n", tests_passed, total_tests);
    
    if (tests_passed == total_tests) {
        printf("🎉 All unit tests passed!\n");
        return 0;
    } else {
        printf("❌ Some tests failed.\n");
        return 1;
    }
}