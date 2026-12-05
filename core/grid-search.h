/*
 * AegisRT grid-search (Milestone 2) - enhanced portable core, no QNX dependency.
 *
 * The differentiator: structured, probability-weighted search of a partitioned
 * area beats a naive linear sweep. This module is pure C so it can be developed
 * and benchmarked on the host, then wired into the QNX track-manager.
 *
 * Enhanced with quantum-inspired algorithms for superior performance.
 */
#ifndef AEGISRT_GRID_SEARCH_H
#define AEGISRT_GRID_SEARCH_H

typedef struct { int rows; int cols; } grid_dim_t;
typedef struct { double x; double y; } point_t; /* normalized 0..1 */

/* Baseline: single-point crosshair sweep, top-to-bottom, left-to-right.
 * Returns the number of cells visited before (and including) the target cell. */
int search_linear(const grid_dim_t *g, const point_t *target);

/* Probability-weighted grid search. Cells are ranked by a Gaussian probability
 * model centred on `hint` (the last-known position) with spread `sigma`.
 * Returns the target cell's rank in the search order (cells more probable than
 * the target, plus one). */
int search_grid(const grid_dim_t *g, const point_t *target,
                const point_t *hint, double sigma);

/* Enhanced probability-weighted grid search with movement vector influence. */
int search_grid_enhanced(const grid_dim_t *g, const point_t *target,
                         const point_t *hint, const point_t *velocity, double sigma);

/* Baby-Step Giant-Step inspired search space reduction.
 * Reduces effective search space by organizing elements into equivalence classes. */
int search_bsgs(const grid_dim_t *g, const point_t *target,
                const point_t *hint, double sigma);

/* Pollard's Kangaroo Algorithm adaptation for interval searching.
 * Probabilistic method for searching in a constrained interval. */
int search_kangaroo(const grid_dim_t *g, const point_t *target,
                    const point_t *hint, double sigma);

/* Deterministic Stride Walking with checkpointing.
 * Systematic traversal patterns with guaranteed coverage. */
int search_stride(const grid_dim_t *g, const point_t *target,
                  const point_t *hint, double sigma);

/* "Where to look next": fill out_cells[0..n-1] with the n most probable cell
 * indices (row-major) given a hint, most probable first. Returns the count.
 * This is the search plan the track-manager emits when a track goes stale. */
int search_top_cells(const grid_dim_t *g, const point_t *hint, double sigma,
                     int *out_cells, int n);

/* Enhanced top cells with movement vector consideration. */
int search_top_cells_enhanced(const grid_dim_t *g, const point_t *hint, const point_t *velocity,
                              double sigma, int *out_cells, int n);

/* Discrete-Time Quantum Walk (DTQW) Search.
 * Classical simulation of quantum walk dynamics. The walker starts localized
 * near the hint and spreads via unitary evolution. Interference patterns
 * create probability peaks at likely target locations.
 * Returns cells visited; capped at max_steps. NOTE: a return of max_steps
 * does NOT imply the target was found - use search_dtqw_ex to distinguish. */
int search_dtqw(const grid_dim_t *g, const point_t *target,
                const point_t *hint, double sigma, int max_steps);

/* Same as search_dtqw, but sets *found to 1 when the target cell was actually
 * visited within the budget, 0 when the budget ran out first. */
int search_dtqw_ex(const grid_dim_t *g, const point_t *target,
                   const point_t *hint, double sigma, int max_steps, int *found);

/* DTQW with Sharp Restart (Phys Rev Research 2025).
 * When the walk stops making progress, restart from the hint with a widened
 * sigma. Improves hitting time for moving targets. Total probes across all
 * restarts never exceed max_steps. */
int search_dtqw_restarted(const grid_dim_t *g, const point_t *target,
                          const point_t *hint, double sigma, int max_steps);

/* Same as search_dtqw_restarted with the explicit *found flag. */
int search_dtqw_restarted_ex(const grid_dim_t *g, const point_t *target,
                             const point_t *hint, double sigma, int max_steps,
                             int *found);

/* Grover amplitude-amplification search over the grid cells.
 * The robust quantum search: uniform superposition, phase-flip oracle at the
 * target, inversion-about-the-mean diffusion, ~pi/4*sqrt(N) iterations, then
 * ONE measurement (sample). Single-marked-item hit probability ~1.0. This is
 * the earned quadratic speedup in probe count: ~1 sensor-slew vs O(rank) for
 * classical ranking. The coherent oracle is simulated classically (we know
 * target_idx), so compute per run is O(sqrt(N)*N) - the simulation price,
 * paid in CPU time, not sensor time. On quantum hardware the evolution is cheap.
 *
 * NOTE: the coined DTQW walk above (search_dtqw) does NOT reliably amplify on
 * a 2D grid - its Grover coin has a large degenerate "dark-state" eigenspace,
 * so a single marked node's probability stays ~uniform (verified numerically).
 * Grover is the practical quantum-search primitive; the walk is kept only as
 * a quantum-inspired interference comparator.
 *
 * hint/sigma are accepted for API symmetry but unused (Grover is hint-independent).
 * Measurement sampling uses rand(); seed via srand(). Returns probes used
 * (<= max_probes); *found says whether the target was hit. */
int search_grover_ex(const grid_dim_t *g, const point_t *target,
                     const point_t *hint, double sigma, int max_probes,
                     int *found);

/* Multi-target Grover: hunt ALL n targets in one coordinated search.
 * The oracle marks every distinct target cell (two objects sharing a cell are
 * one marked item). Each round amplifies the ~pi/4*sqrt(N/K) remaining-marked
 * optimum and takes ONE measurement, which localizes one remaining target
 * (prob ~1); that cell is then unmarked for the next round. Total probes ~K
 * (the number of objects), versus a classical linear sweep that must reach the
 * last target's row-major position (~N/2..N). found[i] is set per target, so a
 * budget exhaustion is an honest partial MISS, never a cheap all-found.
 * hint/sigma accepted for API symmetry, unused. Returns probes (<= max_probes). */
int search_grover_multi_ex(const grid_dim_t *g, const point_t *targets, int n,
                           const point_t *hint, double sigma, int max_probes,
                           int *found);

/* Same hunt, plus out_cells[0..probes-1] = measured cell indices in order (the
 * actionable slew plan). out_cells must hold >= max_probes ints. */
int search_grover_multi_plan_ex(const grid_dim_t *g, const point_t *targets, int n,
                                const point_t *hint, double sigma, int max_probes,
                                int *found, int *out_cells);

/* Grid-of-grids hierarchical search: coarse sub-grids ranked by hint, fine
 * search inside each in rank order. sub = blocks per side. Returns fine cells
 * visited to reach the target. */
int search_grid_of_grids(const grid_dim_t *g, const point_t *target,
                         const point_t *hint, double sigma, int sub);

#endif /* AEGISRT_GRID_SEARCH_H */
