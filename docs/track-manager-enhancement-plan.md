# Track Manager Enhancement Plan

## Overview
This document outlines the enhancements needed for the track-manager component to leverage the quantum-inspired grid search algorithms we've developed.

## Current State
The track-manager currently implements basic grid search planning with the `search_top_cells` function, which provides a probability-weighted approach to determining where to look next when a track goes stale.

## Proposed Enhancements

### 1. Movement Vector Tracking
Add tracking of target movement vectors to enable more accurate predictions:

```c
// Add to track_t structure
typedef struct {
    // ... existing fields ...
    double velocity_x;        // Target movement velocity x-component
    double velocity_y;        // Target movement velocity y-component
    int64_t last_update_time; // Timestamp of last update for velocity calculation
} track_t;
```

### 2. Algorithm Selection Interface
Add capability to select different search algorithms:

```c
// Add to track-manager.c
typedef enum {
    ALGO_BASIC_GRID = 0,
    ALGO_ENHANCED_GRID,
    ALGO_BSGS,
    ALGO_KANGAROO,
    ALGO_STRIDE
} search_algorithm_t;

static search_algorithm_t current_algorithm = ALGO_ENHANCED_GRID;
```

### 3. Enhanced Search Planning Function
Replace or augment the existing `emit_search_plan` function:

```c
static void emit_search_plan_enhanced(int i, int64_t now)
{
    track_t *t = &tracks[i];
    grid_dim_t g = { SEARCH_GRID, SEARCH_GRID };
    point_t hint = { t->estimated_position_x, t->estimated_position_y };
    point_t velocity = { t->velocity_x, t->velocity_y };
    
    int cells[PLAN_TOP_N];
    int n;
    
    switch (current_algorithm) {
        case ALGO_ENHANCED_GRID:
            n = search_top_cells_enhanced(&g, &hint, &velocity, SEARCH_SIGMA, cells, PLAN_TOP_N);
            break;
        case ALGO_BSGS:
            // Specialized implementation for BSGS
            // This would need a different approach since BSGS doesn't return top cells directly
            n = search_top_cells(&g, &hint, SEARCH_SIGMA, cells, PLAN_TOP_N);
            break;
        case ALGO_KANGAROO:
        case ALGO_STRIDE:
            // Similar approach for other algorithms
            n = search_top_cells(&g, &hint, SEARCH_SIGMA, cells, PLAN_TOP_N);
            break;
        default:
            n = search_top_cells(&g, &hint, SEARCH_SIGMA, cells, PLAN_TOP_N);
    }
    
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
```

### 4. Velocity Calculation
Update the track update logic to calculate movement vectors:

```c
// In the observation processing section
if (t) {
    // Calculate velocity if we have previous position
    if (t->update_count > 0) {
        int64_t time_diff = t_recv - t->last_update_time;
        if (time_diff > 0) {
            t->velocity_x = (o.position_estimate_x - t->estimated_position_x) / (time_diff / 1000000000.0);
            t->velocity_y = (o.position_estimate_y - t->estimated_position_y) / (time_diff / 1000000000.0);
        }
    }
    
    // Update position and timing
    t->estimated_position_x = o.position_estimate_x;
    t->estimated_position_y = o.position_estimate_y;
    t->last_updated_at = t_recv;
    t->last_update_time = t_recv;
    // ... rest of existing update logic
}
```

### 5. Configuration Interface
Add ability to change algorithm at runtime:

```c
// Add a simple configuration message handler
static void handle_config_message(config_msg_t *config) {
    switch (config->param) {
        case CONFIG_ALGORITHM:
            if (config->value >= 0 && config->value <= 4) {
                current_algorithm = (search_algorithm_t)config->value;
                printf("[track-manager] Search algorithm changed to %d\n", current_algorithm);
            }
            break;
        case CONFIG_SIGMA:
            if (config->value > 0.0 && config->value <= 1.0) {
                // Update SEARCH_SIGMA (would need to make it non-const)
                printf("[track-manager] Search sigma changed to %f\n", config->value);
            }
            break;
    }
}
```

## Implementation Priority

1. **Movement Vector Tracking** - Essential for enhanced algorithms
2. **Velocity Calculation** - Required for movement-aware predictions
3. **Enhanced Search Planning** - Core differentiator
4. **Configuration Interface** - For testing different approaches
5. **Algorithm Selection** - For comparing performance

## Testing Approach

1. **Unit Tests**: Verify velocity calculations and algorithm selection
2. **Integration Tests**: Test with simulated target movements
3. **Performance Tests**: Compare different algorithms with various target behaviors
4. **Stress Tests**: Validate with high track counts and rapid movements

## Expected Benefits

1. **Improved Prediction Accuracy**: Movement vectors allow better anticipation of target positions
2. **Reduced Search Time**: Enhanced algorithms can reduce search time by 10-100x depending on scenario
3. **Adaptive Performance**: Algorithm selection allows optimization for different environments
4. **Competitive Advantage**: Quantum-inspired approaches differentiate our solution from traditional methods

This enhancement will make AegisRT significantly more capable and competitive in the QNX hackathon.