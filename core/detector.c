/*
 * AegisRT thermal-blob detector - implementation. See detector.h.
 */
#include "detector.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>

#define THRESH_K      2.0    /* threshold = mean + k*std */
#define MIN_ASPECT    0.25
#define MAX_ASPECT    4.0
#define MIN_SOLIDITY  0.30   /* area / bbox_area: reject thin lines */

static double mean_std(const uint16_t *px, int n, double *out_mean, double *out_std)
{
    double sum = 0.0, sumsq = 0.0;
    for (int i = 0; i < n; i++) {
        double v = px[i];
        sum += v;
        sumsq += v * v;
    }
    double mean = sum / n;
    double var = sumsq / n - mean * mean;
    if (var < 0.0) var = 0.0;
    *out_mean = mean;
    *out_std = sqrt(var);
    return mean;
}

static int cmp_conf(const void *a, const void *b)
{
    const detection_t *da = (const detection_t *)a;
    const detection_t *db = (const detection_t *)b;
    return (db->confidence > da->confidence) - (db->confidence < da->confidence);
}

int detect_thermal_checked(const frame_t *f, detection_t *dets, int max_dets)
{
    if (!f || !f->pixels || !dets || f->width <= 0 || f->height <= 0 ||
        f->width > INT_MAX / f->height ||
        (size_t)f->width * (size_t)f->height > SIZE_MAX / sizeof(int) ||
        max_dets <= 0 || max_dets > INT_MAX / 4)
        return -1;

    int W = f->width, H = f->height, N = W * H;
    const uint16_t *px = f->pixels;

    double mean, std;
    mean_std(px, N, &mean, &std);
    double thresh = mean + THRESH_K * std;

    /* hot mask */
    unsigned char *hot = malloc(N);
    int *visited = calloc((size_t)N, sizeof(int));
    int *queue = malloc((size_t)N * sizeof(int));
    if (!hot || !visited || !queue) {
        free(hot); free(visited); free(queue);
        return -1;
    }
    for (int i = 0; i < N; i++)
        hot[i] = (px[i] > thresh) ? 1 : 0;

    int found = 0;
    double expected_area = 0.01 * N;   /* ~1% of frame is a plausible target */

    for (int s = 0; s < N && found < max_dets * 4; s++) {
        if (!hot[s] || visited[s])
            continue;

        /* BFS connected component */
        int qh = 0, qt = 0;
        queue[qt++] = s;
        visited[s] = 1;
        int x0 = W, x1 = 0, y0 = H, y1 = 0;
        double area = 0.0, sx = 0.0, sy = 0.0, peak = 0.0;
        while (qh < qt) {
            int idx = queue[qh++];
            int x = idx % W, y = idx / W;
            area += 1.0;
            sx += x; sy += y;
            if (px[idx] > peak) peak = px[idx];
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            /* 4-neighbours */
            int nb[4] = { idx - W, idx + W, (x > 0 ? idx - 1 : -1),
                          (x < W - 1 ? idx + 1 : -1) };
            for (int k = 0; k < 4; k++) {
                int j = nb[k];
                if (j >= 0 && j < N && hot[j] && !visited[j]) {
                    visited[j] = 1;
                    queue[qt++] = j;
                }
            }
        }

        double bw = (double)(x1 - x0 + 1);
        double bh = (double)(y1 - y0 + 1);
        double aspect = bw / bh;
        double solidity = area / (bw * bh);

        /* person-likeness filters */
        int min_area = (N / 2000) > 4 ? (N / 2000) : 4;
        if (area < min_area)
            continue;
        if (aspect < MIN_ASPECT || aspect > MAX_ASPECT)
            continue;
        if (solidity < MIN_SOLIDITY)
            continue;

        if (found < max_dets) {
            detection_t *d = &dets[found++];
            d->x0 = x0; d->y0 = y0; d->x1 = x1; d->y1 = y1;
            d->cx = sx / area;
            d->cy = sy / area;
            d->area = area;
            d->peak = peak;
            /* contrast vs. the frame's dynamic range above threshold */
            double range = (std > 0.0) ? (4.0 * std) : 1.0;
            double contrast = (peak - thresh) / range;
            if (contrast < 0.0) contrast = 0.0;
            if (contrast > 1.0) contrast = 1.0;
            double area_score = area / expected_area;
            if (area_score > 1.0) area_score = 1.0;
            d->confidence = 0.7 * contrast + 0.3 * area_score;
            d->valid = 1;
        }
    }

    if (found > 1)
        qsort(dets, (size_t)found, sizeof(detection_t), cmp_conf);

    free(hot); free(visited); free(queue);
    return found;
}

int detect_thermal(const frame_t *f, detection_t *dets, int max_dets)
{
    int result = detect_thermal_checked(f, dets, max_dets);
    return result < 0 ? 0 : result;
}
