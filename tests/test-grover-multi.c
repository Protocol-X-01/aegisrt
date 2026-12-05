/*
 * Sanity + benchmark gate for multi-target Grover (search_grover_multi_ex).
 *  1. 10x10, K=1..16 objects: every target found, probes ~K, budget respected.
 *  2. Duplicate cells: two objects sharing a cell are both localized.
 *  3. Budget exhaustion is an honest partial MISS, never a cheap all-found.
 *  4. Determinism under a fixed seed (sampling uses rand()).
 *  5. Speedup vs the classical linear sweep-to-cover-all on 32/64/128 grids.
 * Build: gcc -O2 -Wall -Wextra -std=c11 -I core tests/test-grover-multi.c \
 *        core/grid-search.c -lm -o /tmp/test-grover-multi
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "grid-search.h"

static double urand(void) { return (double)rand() / RAND_MAX; }

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* Classical cost to find ALL targets with one linear sweep: the sweep must
 * reach the last target's row-major position. */
static int classical_cover_all(const grid_dim_t *g, const point_t *t, int n)
{
    int max = 0;
    for (int i = 0; i < n; i++) {
        int p = search_linear(g, &t[i]);
        if (p > max) max = p;
    }
    return max;
}

int main(void)
{
    /* 1. small grid, every object count: all found, probes ~K */
    grid_dim_t g10 = {10, 10};
    for (int K = 1; K <= 16; K++) {
        srand(4242 + K);
        int all_ok = 1;
        long probes_sum = 0;
        for (int trial = 0; trial < 20; trial++) {
            point_t t[16];
            int found[16];
            for (int i = 0; i < K; i++) { t[i].x = urand(); t[i].y = urand(); }
            int budget = 2 * K + 4;
            int p = search_grover_multi_ex(&g10, t, K, NULL, 0.15, budget, found);
            CHECK(p >= 1 && p <= budget, "K=%d probe accounting: %d (budget %d)", K, p, budget);
            for (int i = 0; i < K; i++)
                if (!found[i]) all_ok = 0;
            probes_sum += p;
        }
        double mean = probes_sum / 20.0;
        printf("10x10 K=%2d: all-found %s, mean probes %.1f\n",
               K, all_ok ? "yes" : "NO", mean);
        CHECK(all_ok, "K=%d: not all targets found in 20 trials", K);
        CHECK(mean <= K + 3, "K=%d: mean probes %.1f too far above K", K, mean);
    }

    /* 2. duplicate cells: two objects in one cell + one elsewhere */
    {
        srand(7);
        grid_dim_t g = {10, 10};
        point_t t[3] = {{0.31, 0.72}, {0.33, 0.74}, {0.85, 0.15}};
        int found[3] = {0, 0, 0};
        int p = search_grover_multi_ex(&g, t, 3, NULL, 0.15, 10, found);
        CHECK(found[0] && found[1] && found[2], "duplicate-cell targets not all found");
        CHECK(p <= 4, "duplicate-cell probes %d (expected ~2 distinct cells)", p);
        printf("duplicate cells: probes=%d found=%d%d%d\n", p, found[0], found[1], found[2]);
    }

    /* 3. budget exhaustion: honest partial miss */
    {
        srand(11);
        grid_dim_t g = {10, 10};
        point_t t[5];
        int found[5];
        for (int i = 0; i < 5; i++) { t[i].x = 0.1 + 0.18 * i; t[i].y = 0.9 - 0.15 * i; }
        int p = search_grover_multi_ex(&g, t, 5, NULL, 0.15, 1, found);
        int nf = 0;
        for (int i = 0; i < 5; i++) nf += found[i];
        CHECK(p == 1, "budget-1 probes %d != 1", p);
        CHECK(nf <= 1, "budget-1 localized %d targets (must be <= 1)", nf);
        printf("budget exhaustion: probes=%d found=%d/5 (partial, honest)\n", p, nf);
    }

    /* 4. determinism */
    {
        long seq_a[30], seq_b[30];
        grid_dim_t g = {32, 32};
        for (int pass = 0; pass < 2; pass++) {
            srand(31337);
            for (int i = 0; i < 30; i++) {
                point_t t[6];
                int found[6];
                for (int k = 0; k < 6; k++) { t[k].x = urand(); t[k].y = urand(); }
                int p = search_grover_multi_ex(&g, t, 6, NULL, 0.15, 16, found);
                int nf = 0;
                for (int k = 0; k < 6; k++) nf += found[k];
                (pass ? seq_b : seq_a)[i] = p * 100 + nf;
            }
        }
        CHECK(memcmp(seq_a, seq_b, sizeof(seq_a)) == 0, "nondeterministic results");
        printf("determinism checked\n");
    }

    /* 5. benchmark: quantum probes vs classical sweep-to-cover-all */
    printf("\n%-10s %4s %10s %10s %9s %10s\n",
           "grid", "K", "q-probes", "classical", "speedup", "q-time_ms");
    int sizes[3] = {32, 64, 128};
    for (int s = 0; s < 3; s++) {
        grid_dim_t g = {sizes[s], sizes[s]};
        int Ks[2] = {8, 12};
        for (int ki = 0; ki < 2; ki++) {
            int K = Ks[ki];
            srand(99 + s * 10 + ki);
            long q_sum = 0, c_sum = 0;
            int all_ok = 1;
            clock_t t0 = clock();
            for (int trial = 0; trial < 10; trial++) {
                point_t t[12];
                int found[12];
                for (int i = 0; i < K; i++) { t[i].x = urand(); t[i].y = urand(); }
                int p = search_grover_multi_ex(&g, t, K, NULL, 0.15, 2 * K + 4, found);
                for (int i = 0; i < K; i++) if (!found[i]) all_ok = 0;
                q_sum += p;
                c_sum += classical_cover_all(&g, t, K);
            }
            double ms = (double)(clock() - t0) / CLOCKS_PER_SEC * 1000.0 / 10;
            double q = q_sum / 10.0, c = c_sum / 10.0;
            printf("%dx%-6d %4d %10.1f %10.1f %8.1fx %10.2f\n",
                   sizes[s], sizes[s], K, q, c, c / q, ms);
            CHECK(all_ok, "%dx%d K=%d: not all found", sizes[s], sizes[s], K);
            CHECK(c / q >= 1.2, "%dx%d K=%d speedup %.1fx below 1.2x gate",
                  sizes[s], sizes[s], K, c / q);
        }
    }

    printf(fails ? "\nGROVER-MULTI TESTS: FAIL (%d)\n" : "\nGROVER-MULTI TESTS: PASS\n", fails);
    return fails ? 1 : 0;
}
