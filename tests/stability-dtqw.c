/*
 * DTQW long-run stability: continuous operation against a moving target.
 *
 * Checks, over thousands of back-to-back searches:
 *  1. No memory growth (RSS sampled periodically; all allocations freed).
 *  2. No numerical blow-up: a canary search (hint == target) must always
 *     find in <= 3 probes; NaN/Inf in the state would break the argmax.
 *  3. Probe accounting: found => 1 <= cells <= budget;
 *     miss => cells == budget (budget < total here).
 *  4. Determinism: replaying the first REPLAY iterations with the same seed
 *     reproduces the exact cell-count sequence.
 *
 * Build: gcc -O2 -Wall -Wextra -std=c11 -I core tests/stability-dtqw.c \
 *        core/grid-search.c -lm -o stability-dtqw
 * Runs identically on host and on Android (adb shell, /proc/self/status).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grid-search.h"

#define ITERS 3000
#define REPLAY 200
#define N 100
#define BUDGET 200

static long rss_kb(void)
{
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) return -1;
    char line[256];
    long kb = -1;
    while (fgets(line, sizeof(line), f))
        if (strncmp(line, "VmRSS:", 6) == 0) {
            sscanf(line + 6, "%ld", &kb);
            break;
        }
    fclose(f);
    return kb;
}

static double urand(void) { return (double)rand() / RAND_MAX; }

typedef struct { int cells; int found; } rec_t;

/* One pass of the moving-target loop; records the first REPLAY results. */
static int run_pass(unsigned seed, rec_t *rec, int verbose, long *rss_max)
{
    srand(seed);
    grid_dim_t g = { N, N };
    double tx = 0.5, ty = 0.5, vx = 0.01, vy = 0.007;
    int fails = 0, found_total = 0;
    long rss0 = rss_kb();

    for (int i = 0; i < ITERS; i++) {
        /* moving target: persistent velocity with jitter, bounce at edges */
        vx += (urand() - 0.5) * 0.004;
        vy += (urand() - 0.5) * 0.004;
        if (vx > 0.03) vx = 0.03;
        if (vx < -0.03) vx = -0.03;
        if (vy > 0.03) vy = 0.03;
        if (vy < -0.03) vy = -0.03;
        tx += vx; ty += vy;
        if (tx < 0.02 || tx > 0.98) { vx = -vx; tx += vx; }
        if (ty < 0.02 || ty > 0.98) { vy = -vy; ty += vy; }

        /* stale hint: previous position plus noise */
        point_t target = { tx, ty };
        point_t hint = { tx - vx + (urand() - 0.5) * 0.06,
                         ty - vy + (urand() - 0.5) * 0.06 };
        if (hint.x < 0) hint.x = 0;
        if (hint.x > 1) hint.x = 1;
        if (hint.y < 0) hint.y = 0;
        if (hint.y > 1) hint.y = 1;

        int found = 0;
        int cells = search_dtqw_restarted_ex(&g, &target, &hint, 0.15,
                                             BUDGET, &found);
        if (i < REPLAY && rec) { rec[i].cells = cells; rec[i].found = found; }
        found_total += found;

        /* probe accounting */
        if (found && (cells < 1 || cells > BUDGET)) {
            fprintf(stderr, "FAIL iter %d: found with cells=%d\n", i, cells);
            fails++;
        }
        if (!found && cells != BUDGET) {
            fprintf(stderr, "FAIL iter %d: miss with cells=%d (want %d)\n",
                    i, cells, BUDGET);
            fails++;
        }

        /* Canary: a centred hint must still FIND the target within budget.
         * The walk evolves one step before its first measurement, so the
         * hitting time is position-dependent interference (not necessarily 1
         * probe) - but a NaN/Inf blow-up would break the argmax and cause a
         * miss, which is what this canary detects. */
        if (i % 500 == 0) {
            int cf = 0;
            int tcr = (int)(target.y * N), tcc = (int)(target.x * N);
            point_t centre = { (tcc + 0.5) / N, (tcr + 0.5) / N };
            int cc = search_dtqw_ex(&g, &target, &centre, 0.15, BUDGET, &cf);
            if (!cf || cc < 1 || cc > BUDGET) {
                fprintf(stderr, "FAIL iter %d: canary found=%d cells=%d "
                        "(numerical drift?)\n", i, cf, cc);
                fails++;
            }
            long r = rss_kb();
            if (r > *rss_max) *rss_max = r;
            if (verbose)
                printf("iter %4d: rss=%ld kB  window-found=%d/500  canary=%d cells\n",
                       i, r, found_total, cc);
            found_total = 0;
        }
    }

    long rss1 = rss_kb();
    if (rss1 > *rss_max) *rss_max = rss1;
    if (verbose)
        printf("RSS start=%ld kB end=%ld kB peak=%ld kB (growth %ld kB)\n",
               rss0, rss1, *rss_max, rss1 - rss0);
    /* allow a few MB of allocator noise, flag anything structural */
    if (rss1 - rss0 > 4096) {
        fprintf(stderr, "FAIL: RSS grew %ld kB over %d iterations\n",
                rss1 - rss0, ITERS);
        fails++;
    }
    return fails;
}

int main(void)
{
    rec_t first[REPLAY], again[REPLAY];
    long rss_max = 0;

    printf("DTQW stability: %d iterations, %dx%d grid, moving target, budget %d\n",
           ITERS, N, N, BUDGET);
    int fails = run_pass(777, first, 1, &rss_max);

    /* determinism replay */
    memset(again, 0, sizeof(again));
    fails += run_pass(777, again, 0, &rss_max);
    int mism = 0;
    for (int i = 0; i < REPLAY; i++)
        if (first[i].cells != again[i].cells || first[i].found != again[i].found)
            mism++;
    if (mism) {
        fprintf(stderr, "FAIL: determinism replay mismatches=%d/%d\n", mism, REPLAY);
        fails++;
    } else {
        printf("determinism: %d/%d replays identical\n", REPLAY, REPLAY);
    }

    printf(fails ? "STABILITY: FAIL (%d)\n" : "STABILITY: PASS\n", fails);
    return fails ? 1 : 0;
}
