/*
 * Sanity gate for the Grover amplitude-amplification search (search_grover_ex).
 *  1. Small grid (10x10): every target found within a 24-probe budget.
 *  2. Far hints, 64x64: high hit rate within the same budget.
 *  3. Near hints, 100x100: hit rate and mean probes beat classical ranking.
 *  4. Determinism under a fixed seed (sampling uses rand()).
 * Build: gcc -O2 -Wall -Wextra -std=c11 -I core tests/test-dtqw-oracle.c \
 *        core/grid-search.c -lm -o test-dtqw-oracle
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grid-search.h"

static double urand(void) { return (double)rand() / RAND_MAX; }

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

int main(void)
{
    /* 1. small grid: all found */
    srand(4242);
    grid_dim_t g10 = {10, 10};
    int hit = 0;
    for (int i = 0; i < 20; i++) {
        point_t t = {urand(), urand()}, h = {urand(), urand()};
        int f = 0;
        int p = search_grover_ex(&g10, &t, &h, 0.15, 24, &f);
        hit += f;
        CHECK(p >= 1 && p <= 24, "probe accounting: %d", p);
    }
    printf("10x10: found %d/20\n", hit);
    CHECK(hit == 20, "10x10 hit rate %d/20", hit);

    /* 2. far hints 64x64 */
    srand(4242);
    grid_dim_t g64 = {64, 64};
    hit = 0; long probes_sum = 0;
    for (int i = 0; i < 20; i++) {
        point_t t = {urand(), urand()}, h = {urand(), urand()};
        int f = 0;
        int p = search_grover_ex(&g64, &t, &h, 0.15, 24, &f);
        hit += f;
        if (f) probes_sum += p;
    }
    printf("far 64x64: found %d/20, mean probes %.1f\n", hit,
           hit ? (double)probes_sum / hit : 0.0);
    CHECK(hit >= 16, "far 64x64 hit rate %d/20 too low", hit);

    /* 3. near hints 100x100 vs classical */
    srand(99);
    grid_dim_t g100 = {100, 100};
    hit = 0; probes_sum = 0; long grid_sum = 0;
    for (int i = 0; i < 20; i++) {
        point_t h = {urand(), urand()};
        point_t t = {h.x + (urand() - 0.5) * 0.16, h.y + (urand() - 0.5) * 0.16};
        if (t.x < 0) t.x = 0;
        if (t.x > 0.999) t.x = 0.999;
        if (t.y < 0) t.y = 0;
        if (t.y > 0.999) t.y = 0.999;
        int f = 0;
        int p = search_grover_ex(&g100, &t, &h, 0.15, 24, &f);
        hit += f;
        if (f) probes_sum += p;
        grid_sum += search_grid(&g100, &t, &h, 0.15);
    }
    double op = hit ? (double)probes_sum / hit : 1e9;
    double gr = (double)grid_sum / 20;
    printf("near 100x100: found %d/20, mean probes %.1f vs grid rank %.1f (%.1fx)\n",
           hit, op, gr, gr / op);
    CHECK(hit >= 16, "near 100x100 hit rate %d/20 too low", hit);
    CHECK(op < gr, "near 100x100 probes %.1f not better than grid %.1f", op, gr);

    /* 4. determinism */
    long seq_a[40], seq_b[40];
    for (int pass = 0; pass < 2; pass++) {
        srand(31337);
        for (int i = 0; i < 40; i++) {
            point_t t = {urand(), urand()}, h = {urand(), urand()};
            int f = 0;
            int p = search_grover_ex(&g64, &t, &h, 0.15, 24, &f);
            (pass ? seq_b : seq_a)[i] = p * 2 + f;
        }
    }
    CHECK(memcmp(seq_a, seq_b, sizeof(seq_a)) == 0, "nondeterministic results");
    printf("determinism checked\n");

    printf(fails ? "GROVER TESTS: FAIL (%d)\n" : "GROVER TESTS: PASS\n", fails);
    return fails ? 1 : 0;
}
