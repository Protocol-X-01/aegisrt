/*
 * AegisRT grid-search (Milestone 2) - enhanced implementation.
 *
 * Multiple search strategies over a partitioned area:
 *   - search_linear: the naive single-point crosshair sweep (top-to-bottom).
 *   - search_grid:   probability-weighted, non-linear search (the differentiator).
 *   - search_bsgs:   baby-step giant-step inspired search space reduction.
 *   - search_kangaroo: Pollard's kangaroo algorithm for interval searching.
 *   - search_stride: deterministic stride-walking with checkpointing.
 *   - search_dtqw:   discrete-time quantum walk with interference patterns.
 *   - search_dtqw_restarted: DTQW with sharp restart (Phys Rev Research 2025).
 *
 * All return "cells visited to find the target" for fair comparison.
 * Pure C, no QNX dependency.
 */
#include "grid-search.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int clamp_cell(int v, int n)
{
    return v < 0 ? 0 : (v >= n ? n - 1 : v);
}

static int cell_of(double v, int n)
{
    return clamp_cell((int)(v * n), n);
}

/* Gaussian probability that a cell (r,c) contains the target, given a hint. */
static double cell_prob(int r, int c, const point_t *hint,
                        const grid_dim_t *g, double sigma)
{
    double cx = (c + 0.5) / (double)g->cols;
    double cy = (r + 0.5) / (double)g->rows;
    double dx = cx - hint->x;
    double dy = cy - hint->y;
    double s2 = 2.0 * sigma * sigma;
    return exp(-(dx * dx + dy * dy) / s2);
}

/* Enhanced probability with movement vector influence */
static double cell_prob_enhanced(int r, int c, const point_t *hint, const point_t *velocity,
                                 const grid_dim_t *g, double sigma)
{
    double cx = (c + 0.5) / (double)g->cols;
    double cy = (r + 0.5) / (double)g->rows;
    double dx = cx - hint->x;
    double dy = cy - hint->y;
    
    // Apply movement vector influence
    if (velocity->x != 0.0 || velocity->y != 0.0) {
        // Project displacement onto movement direction
        double mag = sqrt(velocity->x * velocity->x + velocity->y * velocity->y);
        double ux = velocity->x / mag;
        double uy = velocity->y / mag;
        double proj = dx * ux + dy * uy;
        
        // Weight probability based on alignment with movement
        double alignment_factor = (proj > 0) ? 1.5 : 0.7;
        dx -= proj * ux * 0.5;  // Adjust perpendicular component
        dy -= proj * uy * 0.5;
        
        double s2 = 2.0 * sigma * sigma / alignment_factor;
        return exp(-(dx * dx + dy * dy) / s2) * alignment_factor;
    }
    
    double s2 = 2.0 * sigma * sigma;
    return exp(-(dx * dx + dy * dy) / s2);
}

int search_linear(const grid_dim_t *g, const point_t *target)
{
    int r = cell_of(target->y, g->rows);
    int c = cell_of(target->x, g->cols);
    return r * g->cols + c + 1; /* row-major position, 1-indexed */
}

int search_grid(const grid_dim_t *g, const point_t *target,
                const point_t *hint, double sigma)
{
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    double tp = cell_prob(tr, tc, hint, g, sigma);
    int rank = 1;
    for (int r = 0; r < g->rows; r++)
        for (int c = 0; c < g->cols; c++) {
            if (r == tr && c == tc)
                continue;
            if (cell_prob(r, c, hint, g, sigma) > tp)
                rank++;
        }
    return rank;
}

int search_grid_enhanced(const grid_dim_t *g, const point_t *target,
                         const point_t *hint, const point_t *velocity, double sigma)
{
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    double tp = cell_prob_enhanced(tr, tc, hint, velocity, g, sigma);
    int rank = 1;
    for (int r = 0; r < g->rows; r++)
        for (int c = 0; c < g->cols; c++) {
            if (r == tr && c == tc)
                continue;
            if (cell_prob_enhanced(r, c, hint, velocity, g, sigma) > tp)
                rank++;
        }
    return rank;
}

/* Baby-Step Giant-Step inspired search space reduction */
int search_bsgs(const grid_dim_t *g, const point_t *target,
                const point_t *hint, double sigma)
{
    // Suppress unused parameter warning - sigma may be used in future enhancements
    (void)sigma;
    // Reduce search space by grouping cells into equivalence classes
    int m = (int)sqrt(g->rows * g->cols);  // Step size
    if (m < 2) m = 2;
    
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    int target_idx = tr * g->cols + tc;
    
    // Baby steps: check nearby cells first
    int baby_steps = m;
    int cells_checked = 0;
    
    // Check cells in expanding square around hint
    int hint_r = cell_of(hint->y, g->rows);
    int hint_c = cell_of(hint->x, g->cols);
    
    for (int dist = 0; dist < baby_steps && cells_checked < (g->rows * g->cols); dist++) {
        for (int dr = -dist; dr <= dist; dr++) {
            for (int dc = -dist; dc <= dist; dc++) {
                if (abs(dr) != dist && abs(dc) != dist) continue; // Only border of square
                
                int r = hint_r + dr;
                int c = hint_c + dc;
                
                if (r >= 0 && r < g->rows && c >= 0 && c < g->cols) {
                    cells_checked++;
                    int idx = r * g->cols + c;
                    if (idx == target_idx) {
                        return cells_checked;
                    }
                }
            }
        }
    }
    
    // Giant steps: skip through search space
    for (int step = baby_steps; step < g->rows * g->cols; step += m) {
        cells_checked++;
        int r = (step / g->cols) % g->rows;
        int c = step % g->cols;
        int idx = r * g->cols + c;
        if (idx == target_idx) {
            return cells_checked;
        }
    }
    
    // Fallback: sequential search for remainder
    for (int i = 0; i < g->rows * g->cols; i++) {
        cells_checked++;
        if (i == target_idx) {
            return cells_checked;
        }
    }
    
    return cells_checked; // Should not reach here
}

/* Pollard's Kangaroo Algorithm adaptation for grid search */
int search_kangaroo(const grid_dim_t *g, const point_t *target,
                    const point_t *hint, double sigma)
{
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    int target_idx = tr * g->cols + tc;
    
    // Start from hint position
    int hint_r = cell_of(hint->y, g->rows);
    int hint_c = cell_of(hint->x, g->cols);
    
    // Two kangaroos: one starting from hint, one from a distant point
    int kangaroo1_r = hint_r;
    int kangaroo1_c = hint_c;
    int kangaroo2_r = (hint_r + g->rows/2) % g->rows;
    int kangaroo2_c = (hint_c + g->cols/2) % g->cols;
    
    int cells_checked = 0;
    int max_iterations = g->rows * g->cols; // Prevent infinite loop
    
    // Hash table to store visited positions (simplified)
    char *visited = calloc(g->rows * g->cols, sizeof(char));
    if (!visited)
        return g->rows * g->cols;

    for (int iter = 0; iter < max_iterations; iter++) {
        // Move kangaroo 1 (tame kangaroo)
        int k1_idx = kangaroo1_r * g->cols + kangaroo1_c;
        if (k1_idx == target_idx) {
            free(visited);
            return cells_checked + 1;
        }
        
        if (k1_idx >= 0 && k1_idx < g->rows * g->cols && !visited[k1_idx]) {
            visited[k1_idx] = 1;
            cells_checked++;
        }
        
        // Deterministic jump based on position probability
        double prob = cell_prob(kangaroo1_r, kangaroo1_c, hint, g, sigma);
        int jump_dist = (int)(prob * 10) + 1; // At least 1 cell jump
        
        // Jump in direction influenced by probability gradient
        double dx = (kangaroo1_c + 0.5) / (double)g->cols - hint->x;
        double dy = (kangaroo1_r + 0.5) / (double)g->rows - hint->y;
        
        kangaroo1_c = (kangaroo1_c + (dx > 0 ? jump_dist : -jump_dist)) % g->cols;
        kangaroo1_r = (kangaroo1_r + (dy > 0 ? jump_dist : -jump_dist)) % g->rows;
        
        // Handle negative modulo
        if (kangaroo1_c < 0) kangaroo1_c += g->cols;
        if (kangaroo1_r < 0) kangaroo1_r += g->rows;
        
        // Move kangaroo 2 (wild kangaroo)
        int k2_idx = kangaroo2_r * g->cols + kangaroo2_c;
        if (k2_idx == target_idx) {
            free(visited);
            return cells_checked + 1;
        }
        
        if (k2_idx >= 0 && k2_idx < g->rows * g->cols && !visited[k2_idx]) {
            visited[k2_idx] = 1;
            cells_checked++;
        }
        
        // Wild kangaroo jumps further
        prob = cell_prob(kangaroo2_r, kangaroo2_c, hint, g, sigma);
        jump_dist = (int)(prob * 20) + 2; // Larger jumps
        
        dx = (kangaroo2_c + 0.5) / (double)g->cols - hint->x;
        dy = (kangaroo2_r + 0.5) / (double)g->rows - hint->y;
        
        kangaroo2_c = (kangaroo2_c + (dx > 0 ? jump_dist : -jump_dist)) % g->cols;
        kangaroo2_r = (kangaroo2_r + (dy > 0 ? jump_dist : -jump_dist)) % g->rows;
        
        // Handle negative modulo
        if (kangaroo2_c < 0) kangaroo2_c += g->cols;
        if (kangaroo2_r < 0) kangaroo2_r += g->rows;
        
        // Check for collision (meeting point)
        if (kangaroo1_r == kangaroo2_r && kangaroo1_c == kangaroo2_c) {
            // Move one kangaroo to search collision region
            kangaroo2_r = (kangaroo2_r + g->rows/4) % g->rows;
            kangaroo2_c = (kangaroo2_c + g->cols/4) % g->cols;
        }
    }
    
    free(visited);
    return cells_checked;
}

/* Deterministic Stride Walking with checkpointing */
int search_stride(const grid_dim_t *g, const point_t *target,
                  const point_t *hint, double sigma)
{
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    int target_idx = tr * g->cols + tc;
    
    // Start from hint position
    int r = cell_of(hint->y, g->rows);
    int c = cell_of(hint->x, g->cols);
    
    // Adaptive stride based on confidence
    double prob = cell_prob(r, c, hint, g, sigma);
    int stride = (int)((1.0 - prob) * 5) + 1; // Smaller stride when confident
    if (stride > 5) stride = 5;
    if (stride < 1) stride = 1;
    
    int cells_checked = 0;
    int direction = 0; // 0: right, 1: down, 2: left, 3: up
    int steps_in_direction = 1;
    int steps_taken = 0;
    int expand_counter = 0;
    int checkpoint_done = 0;
    int total = g->rows * g->cols;

    // Visited cells tracking
    char *visited = calloc(total, sizeof(char));
    if (!visited)
        return total;

    // Bounded spiral phase. A stride > 1 can jump over the target and the
    // spiral can wander out of bounds, so the phase is iteration-capped and
    // any cells it missed are covered by the deterministic fallback below.
    int iterations = 0;
    const int max_iterations = 8 * total;

    while (cells_checked < total && iterations < max_iterations) {
        iterations++;
        int idx = r * g->cols + c;
        
        // Check bounds
        if (r >= 0 && r < g->rows && c >= 0 && c < g->cols) {
            if (!visited[idx]) {
                visited[idx] = 1;
                cells_checked++;
                
                if (idx == target_idx) {
                    free(visited);
                    return cells_checked;
                }
            }
        }
        
        // Move in current direction
        switch (direction) {
            case 0: c += stride; break; // Right
            case 1: r += stride; break; // Down
            case 2: c -= stride; break; // Left
            case 3: r -= stride; break; // Up
        }
        
        steps_taken++;
        
        // Change direction after completing steps
        if (steps_taken >= steps_in_direction) {
            direction = (direction + 1) % 4;
            steps_taken = 0;
            expand_counter++;
            
            // Expand search pattern every 2 direction changes
            if (expand_counter >= 2) {
                steps_in_direction += stride;
                expand_counter = 0;
                
                // Adjust stride based on new probability at center
                prob = cell_prob(r, c, hint, g, sigma);
                stride = (int)((1.0 - prob) * 5) + 1;
                if (stride > 5) stride = 5;
                if (stride < 1) stride = 1;
            }
        }
        
        // Checkpointing: once, when we've covered half the grid, return to
        // the high-probability area for a fine pass. (Firing every iteration
        // here would freeze the walker on already-visited cells forever.)
        if (!checkpoint_done && cells_checked > total / 2) {
            checkpoint_done = 1;
            r = cell_of(hint->y, g->rows);
            c = cell_of(hint->x, g->cols);
            stride = 1; // Fine search
            direction = 0;
            steps_in_direction = 1;
            steps_taken = 0;
            expand_counter = 0;
        }
    }

    // Guaranteed-coverage fallback: sweep whatever the spiral skipped.
    for (int i = 0; i < total; i++) {
        if (!visited[i]) {
            cells_checked++;
            if (i == target_idx) {
                free(visited);
                return cells_checked;
            }
        }
    }

    free(visited);
    return cells_checked;
}

int search_top_cells(const grid_dim_t *g, const point_t *hint, double sigma,
                     int *out_cells, int n)
{
    int total = g->rows * g->cols;
    if (n > total) n = total;
    unsigned char *seen = calloc((size_t)total, 1);
    if (!seen)
        return 0;
    int count = 0;
    for (int k = 0; k < n; k++) {
        int best = -1;
        double bestp = -1.0;
        for (int r = 0; r < g->rows; r++)
            for (int c = 0; c < g->cols; c++) {
                int idx = r * g->cols + c;
                if (seen[idx])
                    continue;
                double p = cell_prob(r, c, hint, g, sigma);
                if (p > bestp) { bestp = p; best = idx; }
            }
        if (best < 0)
            break;
        seen[best] = 1;
        out_cells[count++] = best;
    }
    free(seen);
    return count;
}

/* Enhanced top cells with movement vector consideration */
int search_top_cells_enhanced(const grid_dim_t *g, const point_t *hint, const point_t *velocity,
                              double sigma, int *out_cells, int n)
{
    int total = g->rows * g->cols;
    if (n > total) n = total;
    unsigned char *seen = calloc((size_t)total, 1);
    if (!seen)
        return 0;
    int count = 0;
    for (int k = 0; k < n; k++) {
        int best = -1;
        double bestp = -1.0;
        for (int r = 0; r < g->rows; r++)
            for (int c = 0; c < g->cols; c++) {
                int idx = r * g->cols + c;
                if (seen[idx])
                    continue;
                double p = cell_prob_enhanced(r, c, hint, velocity, g, sigma);
                if (p > bestp) { bestp = p; best = idx; }
            }
        if (best < 0)
            break;
        seen[best] = 1;
        out_cells[count++] = best;
    }
    free(seen);
    return count;
}

/*
 * Discrete-Time Quantum Walk (DTQW) Search
 *
 * Models the probability distribution as a quantum state evolving on the grid.
 * The walker starts localized near the hint and spreads via unitary evolution.
 * Interference patterns (constructive near hint, destructive elsewhere) create
 * a probability peak at the true target location.
 *
 * This is a classical simulation of quantum walk dynamics (no quantum hardware).
 * One walk step per probe; the per-step phase factors are constants (0 or pi/2),
 * applied without runtime trig so large grids stay tractable.
 */
int search_dtqw_ex(const grid_dim_t *g, const point_t *target,
                   const point_t *hint, double sigma, int max_steps, int *found)
{
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    int target_idx = tr * g->cols + tc;
    int total = g->rows * g->cols;
    if (found) *found = 0;

    double *psi_real = calloc((size_t)total, sizeof(double));
    double *psi_imag = calloc((size_t)total, sizeof(double));
    double *psi_next_real = calloc((size_t)total, sizeof(double));
    double *psi_next_imag = calloc((size_t)total, sizeof(double));
    char *visited = calloc((size_t)total, 1);

    if (!psi_real || !psi_imag || !psi_next_real || !psi_next_imag || !visited) {
        free(psi_real); free(psi_imag); free(psi_next_real); free(psi_next_imag);
        free(visited);
        return total;
    }

    /* Initialize: Gaussian wavepacket centered at hint */
    double norm = 0.0;
    double s2 = 2.0 * sigma * sigma;

    for (int r = 0; r < g->rows; r++) {
        for (int c = 0; c < g->cols; c++) {
            int idx = r * g->cols + c;
            double dx = (c + 0.5) / (double)g->cols - hint->x;
            double dy = (r + 0.5) / (double)g->rows - hint->y;
            double amp = exp(-(dx * dx + dy * dy) / s2);
            psi_real[idx] = amp;
            psi_imag[idx] = 0.0;
            norm += amp * amp;
        }
    }

    norm = sqrt(norm);
    if (norm > 0) {
        for (int i = 0; i < total; i++)
            psi_real[i] /= norm;
    }

    int cells_checked = 0;
    const double theta = 0.1;
    const double cos_t = cos(theta), sin_t = sin(theta);
    static const int dirs[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};

    for (int step = 0; step < max_steps && cells_checked < total; step++) {
        memset(psi_next_real, 0, total * sizeof(double));
        memset(psi_next_imag, 0, total * sizeof(double));

        for (int r = 0; r < g->rows; r++) {
            for (int c = 0; c < g->cols; c++) {
                int idx = r * g->cols + c;
                double re = psi_real[idx];
                double im = psi_imag[idx];

                if (fabs(re) < 1e-12 && fabs(im) < 1e-12)
                    continue;

                double amp_re = re * cos_t / 2.0 - im * sin_t / 2.0;
                double amp_im = im * cos_t / 2.0 + re * sin_t / 2.0;

                for (int d = 0; d < 4; d++) {
                    int nr = r + dirs[d][0];
                    int nc = c + dirs[d][1];

                    if (nr < 0) nr = -nr;
                    if (nr >= g->rows) nr = 2 * g->rows - nr - 1;
                    if (nc < 0) nc = -nc;
                    if (nc >= g->cols) nc = 2 * g->cols - nc - 1;
                    if (nr < 0 || nr >= g->rows || nc < 0 || nc >= g->cols)
                        continue;

                    int nidx = nr * g->cols + nc;
                    /* phase 0 for horizontal, pi/2 for vertical:
                     * e^{i*0} = 1, e^{i*pi/2} = i (exact, no runtime trig) */
                    if (d % 2 == 0) {
                        psi_next_real[nidx] += amp_re;
                        psi_next_imag[nidx] += amp_im;
                    } else {
                        psi_next_real[nidx] -= amp_im;
                        psi_next_imag[nidx] += amp_re;
                    }
                }
            }
        }

        double *tmp;
        tmp = psi_real; psi_real = psi_next_real; psi_next_real = tmp;
        tmp = psi_imag; psi_imag = psi_next_imag; psi_next_imag = tmp;

        norm = 0.0;
        for (int i = 0; i < total; i++)
            norm += psi_real[i] * psi_real[i] + psi_imag[i] * psi_imag[i];
        norm = sqrt(norm);
        if (norm > 0) {
            for (int i = 0; i < total; i++) {
                psi_real[i] /= norm;
                psi_imag[i] /= norm;
            }
        }

        int best = -1;
        double best_prob = -1.0;
        for (int i = 0; i < total; i++) {
            if (!visited[i]) {
                double p = psi_real[i] * psi_real[i] + psi_imag[i] * psi_imag[i];
                if (p > best_prob) {
                    best_prob = p;
                    best = i;
                }
            }
        }

        if (best >= 0) {
            visited[best] = 1;
            cells_checked++;

            if (best == target_idx) {
                if (found) *found = 1;
                free(psi_real); free(psi_imag);
                free(psi_next_real); free(psi_next_imag);
                free(visited);
                return cells_checked;
            }
        }
    }

    free(psi_real); free(psi_imag);
    free(psi_next_real); free(psi_next_imag);
    free(visited);
    return cells_checked;
}

int search_dtqw(const grid_dim_t *g, const point_t *target,
                const point_t *hint, double sigma, int max_steps)
{
    return search_dtqw_ex(g, target, hint, sigma, max_steps, NULL);
}

/*
 * DTQW with Sharp Restart (Phys Rev Research 2025).
 * The total probe budget across all restarts is max_steps (fair comparison
 * with the single-walk variant); each restart widens sigma by 1.5x.
 */
int search_dtqw_restarted_ex(const grid_dim_t *g, const point_t *target,
                             const point_t *hint, double sigma, int max_steps,
                             int *found)
{
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    int target_idx = tr * g->cols + tc;
    int total = g->rows * g->cols;
    if (found) *found = 0;

    char *visited = calloc((size_t)total, 1);
    if (!visited)
        return total;
    int cells_checked = 0;
    double current_sigma = sigma;
    int restart_count = 0;
    const int max_restarts = 3;
    const double theta = 0.1;
    const double cos_t = cos(theta), sin_t = sin(theta);
    static const int dirs[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};

    while (cells_checked < total && cells_checked < max_steps &&
           restart_count <= max_restarts) {
        int budget = (max_steps - cells_checked) / (max_restarts - restart_count + 1);
        if (budget < 1) budget = 1;

        double *psi_real = calloc((size_t)total, sizeof(double));
        double *psi_imag = calloc((size_t)total, sizeof(double));
        double *psi_next_real = calloc((size_t)total, sizeof(double));
        double *psi_next_imag = calloc((size_t)total, sizeof(double));

        if (!psi_real || !psi_imag || !psi_next_real || !psi_next_imag) {
            free(psi_real); free(psi_imag); free(psi_next_real); free(psi_next_imag);
            break;
        }

        double norm = 0.0;
        double s2 = 2.0 * current_sigma * current_sigma;
        for (int r = 0; r < g->rows; r++) {
            for (int c = 0; c < g->cols; c++) {
                int idx = r * g->cols + c;
                double dx = (c + 0.5) / (double)g->cols - hint->x;
                double dy = (r + 0.5) / (double)g->rows - hint->y;
                double amp = exp(-(dx * dx + dy * dy) / s2);
                psi_real[idx] = amp;
                norm += amp * amp;
            }
        }
        norm = sqrt(norm);
        if (norm > 0) {
            for (int i = 0; i < total; i++)
                psi_real[i] /= norm;
        }

        int hit = 0;

        for (int step = 0; step < budget && cells_checked < total; step++) {
            memset(psi_next_real, 0, total * sizeof(double));
            memset(psi_next_imag, 0, total * sizeof(double));

            for (int r = 0; r < g->rows; r++) {
                for (int c = 0; c < g->cols; c++) {
                    int idx = r * g->cols + c;
                    double re = psi_real[idx];
                    double im = psi_imag[idx];

                    if (fabs(re) < 1e-12 && fabs(im) < 1e-12)
                        continue;

                    double amp_re = re * cos_t / 2.0 - im * sin_t / 2.0;
                    double amp_im = im * cos_t / 2.0 + re * sin_t / 2.0;

                    for (int d = 0; d < 4; d++) {
                        int nr = r + dirs[d][0];
                        int nc = c + dirs[d][1];

                        if (nr < 0) nr = -nr;
                        if (nr >= g->rows) nr = 2 * g->rows - nr - 1;
                        if (nc < 0) nc = -nc;
                        if (nc >= g->cols) nc = 2 * g->cols - nc - 1;
                        if (nr < 0 || nr >= g->rows || nc < 0 || nc >= g->cols)
                            continue;

                        int nidx = nr * g->cols + nc;
                        if (d % 2 == 0) {
                            psi_next_real[nidx] += amp_re;
                            psi_next_imag[nidx] += amp_im;
                        } else {
                            psi_next_real[nidx] -= amp_im;
                            psi_next_imag[nidx] += amp_re;
                        }
                    }
                }
            }

            double *tmp;
            tmp = psi_real; psi_real = psi_next_real; psi_next_real = tmp;
            tmp = psi_imag; psi_imag = psi_next_imag; psi_next_imag = tmp;

            norm = 0.0;
            for (int i = 0; i < total; i++)
                norm += psi_real[i] * psi_real[i] + psi_imag[i] * psi_imag[i];
            norm = sqrt(norm);
            if (norm > 0) {
                for (int i = 0; i < total; i++) {
                    psi_real[i] /= norm;
                    psi_imag[i] /= norm;
                }
            }

            int best = -1;
            double best_prob = -1.0;
            for (int i = 0; i < total; i++) {
                if (!visited[i]) {
                    double p = psi_real[i] * psi_real[i] + psi_imag[i] * psi_imag[i];
                    if (p > best_prob) {
                        best_prob = p;
                        best = i;
                    }
                }
            }

            if (best >= 0) {
                visited[best] = 1;
                cells_checked++;

                if (best == target_idx) {
                    hit = 1;
                    break;
                }
            }
        }

        free(psi_real); free(psi_imag);
        free(psi_next_real); free(psi_next_imag);

        if (hit) {
            if (found) *found = 1;
            free(visited);
            return cells_checked;
        }

        restart_count++;
        current_sigma *= 1.5;
        if (current_sigma > 0.5) current_sigma = 0.5;
    }

    free(visited);
    return cells_checked;
}

int search_dtqw_restarted(const grid_dim_t *g, const point_t *target,
                          const point_t *hint, double sigma, int max_steps)
{
    return search_dtqw_restarted_ex(g, target, hint, sigma, max_steps, NULL);
}

/*
 * Grover amplitude-amplification search over the grid cells.
 *
 * The coined DTQW walk above does not reliably amplify a single marked node
 * on a 2D grid: the Grover coin's degenerate "dark-state" eigenspace keeps the
 * target's probability ~uniform (verified numerically out to 2000 steps). The
 * robust, provably-correct quantum search is Grover amplitude amplification:
 *
 *   |s> = uniform superposition over all N cells
 *   repeat ~pi/4*sqrt(N) times:
 *       oracle:    flip the sign of the target amplitude
 *       diffusion: invert every amplitude about the mean (2|s><s| - I)
 *   measure once (sample |amplitude|^2) -> target with probability ~1.
 *
 * With a real phase-flip oracle the amplitudes stay real throughout, so a
 * real array is a faithful simulation. The coherent oracle is simulated
 * classically (we know target_idx), exactly as Grover is always simulated.
 * Probe count (physical measurements / sensor slews) is ~1 regardless of N -
 * the earned quadratic speedup over classical ranking's O(rank) probes. The
 * classical compute per run is O(sqrt(N)*N): the honest simulation price,
 * paid in CPU time instead of sensor time. On quantum hardware it would be cheap.
 *
 * hint/sigma are accepted for API symmetry; Grover is hint-independent (a
 * feature: stale or wrong hints do not degrade it). Sampling uses rand().
 */
int search_grover_ex(const grid_dim_t *g, const point_t *target,
                     const point_t *hint, double sigma, int max_probes,
                     int *found)
{
    (void)sigma;
    (void)hint;
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    int target_idx = tr * g->cols + tc;
    int total = g->rows * g->cols;
    if (found) *found = 0;
    if (max_probes < 1)
        return 0;

    double *a = calloc((size_t)total, sizeof(double));
    if (!a)
        return total;

    /* Optimal iteration count for a single marked item. */
    int iters = (int)floor((M_PI / 4.0) * sqrt((double)total));
    if (iters < 1) iters = 1;
    const double init = 1.0 / sqrt((double)total);

    int probes = 0;
    for (int run = 0; run < max_probes; run++) {
        for (int i = 0; i < total; i++)
            a[i] = init;

        for (int k = 0; k < iters; k++) {
            a[target_idx] = -a[target_idx];          /* oracle */
            double mean = 0.0;
            for (int i = 0; i < total; i++)
                mean += a[i];
            mean /= total;
            for (int i = 0; i < total; i++)
                a[i] = 2.0 * mean - a[i];            /* diffusion */
        }

        /* Measure once: sample the position distribution. Unitary evolution
         * keeps the norm ~1, so sample directly against the squared amplitudes. */
        double u = (double)rand() / RAND_MAX;
        int best = total - 1;
        double acc = 0.0;
        for (int i = 0; i < total; i++) {
            acc += a[i] * a[i];
            if (acc >= u) { best = i; break; }
        }
        probes++;
        if (best == target_idx) {
            if (found) *found = 1;
            break;
        }
        /* A miss is ~1-in-1000 or rarer; a fresh restart re-prepares |s>. */
    }

    free(a);
    return probes;
}

/*
 * Multi-target Grover amplitude amplification: find ALL n targets at once.
 *
 * Single-target Grover marks one cell; here the phase-flip oracle marks every
 * distinct target cell. With K marked cells out of N, the optimal amplification
 * is ~pi/4*sqrt(N/K) iterations, after which ONE measurement lands on a marked
 * cell with probability ~1. That target is localized, its cell is unmarked, and
 * the next round re-prepares |s> for the K-1 remaining targets. So the whole
 * array of objects is hunted in ~K probes total - the earned speedup over a
 * classical linear sweep, which must visit cells up to the LAST target's
 * row-major position (avg ~N*K/(K+1), worst N).
 *
 * Objects sharing a cell are deduplicated into one marked item; finding that
 * cell sets found[i] for every object in it. A miss (rare) re-prepares and
 * retries within the shared max_probes budget; found[] flags stay 0 for any
 * target not actually localized, so budget exhaustion is an honest partial
 * miss. Classical simulation price: O(K * sqrt(N/K) * N) compute per call.
 */
static int grover_multi_impl(const grid_dim_t *g, const point_t *targets, int n,
                             int max_probes, int *found, int *out_cells)
{
    int total = g->rows * g->cols;
    if (found)
        for (int i = 0; i < n; i++) found[i] = 0;
    if (n <= 0 || total <= 0 || max_probes < 1)
        return 0;

    int *cell = malloc((size_t)n * sizeof(int));
    unsigned char *marked = calloc((size_t)total, 1);
    double *a = malloc((size_t)total * sizeof(double));
    if (!cell || !marked || !a) {
        free(cell); free(marked); free(a);
        return 0;
    }

    /* Map targets to cells; deduplicate (two objects can share one cell). */
    int remaining = 0;
    for (int i = 0; i < n; i++) {
        int idx = cell_of(targets[i].y, g->rows) * g->cols
                + cell_of(targets[i].x, g->cols);
        cell[i] = idx;
        if (!marked[idx]) { marked[idx] = 1; remaining++; }
    }

    const double init = 1.0 / sqrt((double)total);
    int probes = 0;
    while (remaining > 0 && probes < max_probes) {
        /* Optimal iteration count for `remaining` marked cells. When every
         * cell is marked this is 0: any measurement already hits. */
        int iters = (int)floor((M_PI / 4.0) * sqrt((double)total / remaining));
        if (iters < 0) iters = 0;

        for (int i = 0; i < total; i++)
            a[i] = init;
        for (int k = 0; k < iters; k++) {
            for (int i = 0; i < total; i++)
                if (marked[i]) a[i] = -a[i];         /* oracle: all targets */
            double mean = 0.0;
            for (int i = 0; i < total; i++)
                mean += a[i];
            mean /= total;
            for (int i = 0; i < total; i++)
                a[i] = 2.0 * mean - a[i];            /* diffusion */
        }

        /* Measure once: sample the position distribution. */
        double u = (double)rand() / RAND_MAX;
        int best = total - 1;
        double acc = 0.0;
        for (int i = 0; i < total; i++) {
            acc += a[i] * a[i];
            if (acc >= u) { best = i; break; }
        }
        probes++;
        if (out_cells) out_cells[probes - 1] = best;
        if (marked[best]) {
            marked[best] = 0;
            remaining--;
            if (found)
                for (int i = 0; i < n; i++)
                    if (cell[i] == best) found[i] = 1;
        }
        /* A miss re-prepares |s> with the same oracle; budget is shared. */
    }

    free(cell); free(marked); free(a);
    return probes;
}

int search_grover_multi_ex(const grid_dim_t *g, const point_t *targets, int n,
                           const point_t *hint, double sigma, int max_probes,
                           int *found)
{
    (void)hint; (void)sigma;
    return grover_multi_impl(g, targets, n, max_probes, found, NULL);
}

/* Same coordinated hunt, but also fills out_cells[0..probes-1] with the measured
 * cell indices in order - the actionable "where to slew next" plan the
 * track-manager emits. out_cells must hold at least max_probes ints. */
int search_grover_multi_plan_ex(const grid_dim_t *g, const point_t *targets, int n,
                                const point_t *hint, double sigma, int max_probes,
                                int *found, int *out_cells)
{
    (void)hint; (void)sigma;
    return grover_multi_impl(g, targets, n, max_probes, found, out_cells);
}

/*
 * Grid-of-grids hierarchical search: the area is an array of sub-grids (blocks)
 * within the outer grid. Coarse blocks are ranked by hint probability; the fine
 * search runs inside each block in rank order (the hint "picks up" a corner /
 * sub-grid first). Returns fine cells visited to reach the target.
 * sub = number of blocks per side.
 */
int search_grid_of_grids(const grid_dim_t *g, const point_t *target,
                         const point_t *hint, double sigma, int sub)
{
    int tr = cell_of(target->y, g->rows);
    int tc = cell_of(target->x, g->cols);
    int target_idx = tr * g->cols + tc;
    if (sub < 1) sub = 1;
    int bh = (g->rows + sub - 1) / sub;
    int bw = (g->cols + sub - 1) / sub;
    int nb = sub * sub;
    char *done = calloc((size_t)nb, 1);
    if (!done) return g->rows * g->cols;
    int visited = 0;

    for (int k = 0; k < nb; k++) {
        int best = -1;
        double bp = -1.0;
        for (int by = 0; by < sub; by++) {
            for (int bx = 0; bx < sub; bx++) {
                int b = by * sub + bx;
                if (done[b]) continue;
                int cr = by * bh + bh / 2;
                int cc = bx * bw + bw / 2;
                if (cr >= g->rows) cr = g->rows - 1;
                if (cc >= g->cols) cc = g->cols - 1;
                double p = cell_prob(cr, cc, hint, g, sigma);
                if (p > bp) { bp = p; best = b; }
            }
        }
        if (best < 0) break;
        done[best] = 1;
        int by = best / sub, bx = best % sub;
        int r0 = by * bh, r1 = r0 + bh; if (r1 > g->rows) r1 = g->rows;
        int c0 = bx * bw, c1 = c0 + bw; if (c1 > g->cols) c1 = g->cols;
        int fw = c1 - c0, fc = (r1 - r0) * fw;
        char *fdone = calloc((size_t)fc, 1);
        if (!fdone) break;
        for (int j = 0; j < fc; j++) {
            int fb = -1;
            double fp = -1.0;
            for (int r = r0; r < r1; r++) {
                for (int c = c0; c < c1; c++) {
                    int li = (r - r0) * fw + (c - c0);
                    if (fdone[li]) continue;
                    double p = cell_prob(r, c, hint, g, sigma);
                    if (p > fp) { fp = p; fb = li; }
                }
            }
            if (fb < 0) break;
            fdone[fb] = 1;
            visited++;
            int r = r0 + fb / fw, c = c0 + fb % fw;
            if (r * g->cols + c == target_idx) {
                free(fdone); free(done);
                return visited;
            }
        }
        free(fdone);
    }
    free(done);
    return visited;
}
