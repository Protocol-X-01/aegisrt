/* AegisRT - ego-motion compensation core. See ego-motion.h. */
#include "ego-motion.h"
#include <stdlib.h>
#include <string.h>

#define EGO_DS 2
#define EGO_R 10

void ego_estimate(const uint8_t *prev, const uint8_t *cur, int w, int h,
                  int *dx, int *dy) {
    if (dx) *dx = 0;
    if (dy) *dy = 0;
    if (!prev || !cur) return;
    int dw = w / EGO_DS, dh = h / EGO_DS;
    if (dw <= 2 * EGO_R || dh <= 2 * EGO_R) return;
    unsigned char *sp = malloc((size_t)dw * dh);
    unsigned char *sc = malloc((size_t)dw * dh);
    if (!sp || !sc) { free(sp); free(sc); return; }
    for (int y = 0; y < dh; y++)
        for (int x = 0; x < dw; x++) {
            int ss = 0, cs = 0;
            for (int by = 0; by < EGO_DS; by++)
                for (int bx = 0; bx < EGO_DS; bx++) {
                    int p = (y * EGO_DS + by) * w + (x * EGO_DS + bx);
                    ss += prev[p];
                    cs += cur[p];
                }
            sp[y * dw + x] = (unsigned char)(ss / (EGO_DS * EGO_DS));
            sc[y * dw + x] = (unsigned char)(cs / (EGO_DS * EGO_DS));
        }
    long best = -1;
    int bdx = 0, bdy = 0;
    for (int ddy = -EGO_R; ddy <= EGO_R; ddy++) {
        for (int ddx = -EGO_R; ddx <= EGO_R; ddx++) {
            long sad = 0;
            int cnt = 0;
            for (int y = EGO_R; y < dh - EGO_R; y += 2) {
                int yy = y + ddy;
                if (yy < 0 || yy >= dh) continue;
                for (int x = EGO_R; x < dw - EGO_R; x += 2) {
                    int xx = x + ddx;
                    if (xx < 0 || xx >= dw) continue;
                    int d = sc[y * dw + x] - sp[yy * dw + xx];
                    sad += d < 0 ? -d : d;
                    cnt++;
                }
            }
            if (cnt > 0 && (best < 0 || sad < best ||
                (sad == best && ddx * ddx + ddy * ddy < bdx * bdx + bdy * bdy))) {
                best = sad; bdx = ddx; bdy = ddy;
            }
        }
    }
    free(sp);
    free(sc);
    /* SAD finds cur(x)=prev(x+bdx*DS); scene displacement dx = -bdx*DS. */
    if (dx) *dx = -bdx * EGO_DS;
    if (dy) *dy = -bdy * EGO_DS;
}

void ego_shift_bg(float *bg, const uint8_t *cur, int w, int h, int dx, int dy) {
    if (!bg || !cur || (dx == 0 && dy == 0)) return;
    int n = w * h;
    float *nb = malloc((size_t)n * sizeof(float));
    if (!nb) return;
    for (int y = 0; y < h; y++) {
        int srcy = y - dy;
        for (int x = 0; x < w; x++) {
            int srcx = x - dx;
            if (srcx >= 0 && srcx < w && srcy >= 0 && srcy < h)
                nb[y * w + x] = bg[srcy * w + srcx];
            else
                nb[y * w + x] = (float)cur[y * w + x];
        }
    }
    memcpy(bg, nb, (size_t)n * sizeof(float));
    free(nb);
}

int ego_compensate(const uint8_t *prev, const uint8_t *cur, float *bg,
                   int w, int h, int *dx, int *dy) {
    int ddx = 0, ddy = 0;
    ego_estimate(prev, cur, w, h, &ddx, &ddy);
    if (dx) *dx = ddx;
    if (dy) *dy = ddy;
    if (ddx == 0 && ddy == 0) return 0;
    ego_shift_bg(bg, cur, w, h, ddx, ddy);
    return 1;
}
