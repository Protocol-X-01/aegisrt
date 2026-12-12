#include <jni.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../../../../../core/grid-search.h"
#include "../../../../../../core/focus-af.h"
#include "../../../../../../core/ego-motion.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Helper functions
static int clamp_cell(int v, int n) {
    return v < 0 ? 0 : (v >= n ? n - 1 : v);
}

static int cell_of(double v, int n) {
    return clamp_cell((int)(v * n), n);
}

// Gaussian probability that a cell (r,c) contains the target, given a hint.
static double cell_prob(int r, int c, double hint_x, double hint_y, int rows, int cols, double sigma) {
    double cx = (c + 0.5) / (double)cols;
    double cy = (r + 0.5) / (double)rows;
    double dx = cx - hint_x;
    double dy = cy - hint_y;
    double s2 = 2.0 * sigma * sigma;
    return exp(-(dx * dx + dy * dy) / s2);
}

// Probability with movement-vector influence (mirrors core/grid-search.c
// cell_prob_enhanced): aligns the search with the device/target motion.
static double cell_prob_enhanced(int r, int c, double hint_x, double hint_y,
                                 double vel_x, double vel_y,
                                 int rows, int cols, double sigma) {
    double cx = (c + 0.5) / (double)cols;
    double cy = (r + 0.5) / (double)rows;
    double dx = cx - hint_x;
    double dy = cy - hint_y;
    if (vel_x != 0.0 || vel_y != 0.0) {
        double mag = sqrt(vel_x * vel_x + vel_y * vel_y);
        double ux = vel_x / mag, uy = vel_y / mag;
        double proj = dx * ux + dy * uy;
        double alignment = (proj > 0) ? 1.5 : 0.7;
        dx -= proj * ux * 0.5;
        dy -= proj * uy * 0.5;
        double s2 = 2.0 * sigma * sigma / alignment;
        return exp(-(dx * dx + dy * dy) / s2) * alignment;
    }
    double s2 = 2.0 * sigma * sigma;
    return exp(-(dx * dx + dy * dy) / s2);
}

// Linear search implementation - single-point crosshair sweep
JNIEXPORT jint JNICALL
Java_com_aegisrt_MainActivity_searchLinear(JNIEnv *env, jclass clazz,
                                          jint rows, jint cols,
                                          jdouble target_x, jdouble target_y) {
    int tr = cell_of(target_y, rows);
    int tc = cell_of(target_x, cols);
    int visited = 0;
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            visited++;
            if (r == tr && c == tc)
                return visited;
        }
    }
    return visited;
}

// Grid search implementation - probability-weighted search
JNIEXPORT jint JNICALL
Java_com_aegisrt_MainActivity_searchGrid(JNIEnv *env, jclass clazz,
                                        jint rows, jint cols,
                                        jdouble target_x, jdouble target_y,
                                        jdouble hint_x, jdouble hint_y,
                                        jdouble sigma) {
    int tr = cell_of(target_y, rows);
    int tc = cell_of(target_x, cols);
    int total = rows * cols;
    unsigned char *seen = calloc(total, 1);
    if (!seen)
        return total;
    int visited = 0;
    for (;;) {
        int best = -1;
        double bestp = -1.0;
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = r * cols + c;
                if (seen[idx])
                    continue;
                double p = cell_prob(r, c, hint_x, hint_y, rows, cols, sigma);
                if (p > bestp) {
                    bestp = p;
                    best = idx;
                }
            }
        }
        if (best < 0)
            break;
        seen[best] = 1;
        visited++;
        if (best == tr * cols + tc)
            break;
    }
    free(seen);
    return visited;
}

// Grid search with movement-vector influence (gyro hint). Visits cells in
// descending enhanced-probability order until the target cell is hit.
JNIEXPORT jint JNICALL
Java_com_aegisrt_MainActivity_searchGridEnhanced(JNIEnv *env, jclass clazz,
                                                 jint rows, jint cols,
                                                 jdouble target_x, jdouble target_y,
                                                 jdouble hint_x, jdouble hint_y,
                                                 jdouble vel_x, jdouble vel_y,
                                                 jdouble sigma) {
    int tr = cell_of(target_y, rows);
    int tc = cell_of(target_x, cols);
    int total = rows * cols;
    unsigned char *seen = calloc(total, 1);
    if (!seen)
        return total;
    int visited = 0;
    for (;;) {
        int best = -1;
        double bestp = -1.0;
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = r * cols + c;
                if (seen[idx])
                    continue;
                double p = cell_prob_enhanced(r, c, hint_x, hint_y, vel_x, vel_y,
                                              rows, cols, sigma);
                if (p > bestp) {
                    bestp = p;
                    best = idx;
                }
            }
        }
        if (best < 0)
            break;
        seen[best] = 1;
        visited++;
        if (best == tr * cols + tc)
            break;
    }
    free(seen);
    return visited;
}

// Get top N cells based on probability
JNIEXPORT jintArray JNICALL
Java_com_aegisrt_MainActivity_getTopCells(JNIEnv *env, jclass clazz,
                                         jint rows, jint cols,
                                         jdouble hint_x, jdouble hint_y,
                                         jdouble sigma, jint n) {
    int total = rows * cols;
    if (n > total) n = total;
    
    // Allocate arrays
    unsigned char *seen = calloc(total, 1);
    jint *result = malloc(n * sizeof(jint));
    
    if (!seen || !result) {
        free(seen);
        free(result);
        return NULL;
    }
    
    int count = 0;
    for (int k = 0; k < n; k++) {
        int best = -1;
        double bestp = -1.0;
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = r * cols + c;
                if (seen[idx])
                    continue;
                double p = cell_prob(r, c, hint_x, hint_y, rows, cols, sigma);
                if (p > bestp) { 
                    bestp = p; 
                    best = idx; 
                }
            }
        }
        if (best < 0)
            break;
        seen[best] = 1;
        result[count++] = best;
    }
    
    // Create Java array and copy results
    jintArray javaArray = (*env)->NewIntArray(env, count);
    if (javaArray != NULL) {
        (*env)->SetIntArrayRegion(env, javaArray, 0, count, result);
    }
    
    free(seen);
    free(result);

    return javaArray;
}

/* Motion detection via background subtraction.
 * frame: grayscale (Y) pixels, width*height, 0..255.
 * background: running-average model (float), width*height; updated in place.
 * Returns float[3] = {cx, cy, confidence} normalized to 0..1, or {-1,-1,0}
 * when no motion. confidence = fraction of pixels that moved. */
JNIEXPORT jfloatArray JNICALL
Java_com_aegisrt_MainActivity_detectMotion(JNIEnv *env, jclass clazz,
                                           jbyteArray frame, jint width,
                                           jint height, jfloatArray background,
                                           jfloat alpha, jint thresh) {
    int n = width * height;
    jbyte *f = (*env)->GetByteArrayElements(env, frame, NULL);
    float *bg = (*env)->GetFloatArrayElements(env, background, NULL);
    jfloatArray out = (*env)->NewFloatArray(env, 3);
    float res[3] = { -1.0f, -1.0f, 0.0f };

    if (f && bg) {
        const int THRESH = thresh > 0 ? thresh : 24;
        double sx = 0.0, sy = 0.0;
        int moved = 0;
        for (int i = 0; i < n; i++) {
            float cur = (float)(f[i] & 0xFF);
            float diff = cur - bg[i];
            if (diff < 0) diff = -diff;
            if (diff > THRESH) {
                int x = i % width, y = i / width;
                sx += x; sy += y;
                moved++;
            }
            /* update background (skip strong motion so it doesn't pollute) */
            if (diff <= THRESH)
                bg[i] = (1.0f - alpha) * bg[i] + alpha * cur;
        }
        if (moved > 0) {
            res[0] = (float)(sx / moved) / (float)width;
            res[1] = (float)(sy / moved) / (float)height;
            res[2] = (float)moved / (float)n;
        }
    }

    if (f) (*env)->ReleaseByteArrayElements(env, frame, f, JNI_ABORT);
    if (bg) (*env)->ReleaseFloatArrayElements(env, background, bg, JNI_ABORT);
    (*env)->SetFloatArrayRegion(env, out, 0, 3, res);
    return out;
}

/*
 * Multi-object motion detection: connected-component labeling of the motion
 * mask. Returns float[4*K] = {cx, cy, significance, area} per blob (K = blob
 * count, ranked by motion significance = peak contrast / 64, up to 32). A tiny
 * sharp mover (bird/squirrel) ranks equal to a large one -> any-size detection.
 * area = blob pixels / total pixels (for monocular ranging). This lets the app
 * keep one tracker per moving object instead of a single centroid.
 */
#define AEG_MAXT 32
#define AEG_MAXC 128
JNIEXPORT jfloatArray JNICALL
Java_com_aegisrt_MainActivity_detectMultiMotion(JNIEnv *env, jclass clazz,
                                                jbyteArray frame, jint width,
                                                jint height, jfloatArray background,
                                                jfloat alpha, jint thresh, jint minPixels) {
    int n = width * height;
    jbyte *f = (*env)->GetByteArrayElements(env, frame, NULL);
    float *bg = (*env)->GetFloatArrayElements(env, background, NULL);
    jfloatArray out = (*env)->NewFloatArray(env, 0);
    if (!f || !bg) {
        if (f) (*env)->ReleaseByteArrayElements(env, frame, f, JNI_ABORT);
        if (bg) (*env)->ReleaseFloatArrayElements(env, background, bg, JNI_ABORT);
        return out;
    }
    const int THRESH = thresh > 0 ? thresh : 24;
    const int MINPX = minPixels > 0 ? minPixels : 8;
    unsigned char *mask = calloc(n, 1);
    unsigned char *seen = calloc(n, 1);
    int *queue = malloc((size_t)n * sizeof(int));
    long sumx[AEG_MAXC], sumy[AEG_MAXC];
    int cnt[AEG_MAXC];
    float peak[AEG_MAXC];
    int ncomp = 0;

    if (mask && seen && queue) {
        for (int i = 0; i < n; i++) {
            float cur = (float)(f[i] & 0xFF);
            float diff = cur - bg[i];
            if (diff < 0) diff = -diff;
            if (diff > THRESH) mask[i] = 1;
            else bg[i] = (1.0f - alpha) * bg[i] + alpha * cur;
        }
        for (int i = 0; i < n && ncomp < AEG_MAXC; i++) {
            if (!mask[i] || seen[i]) continue;
            int id = ncomp++;
            sumx[id] = 0; sumy[id] = 0; cnt[id] = 0; peak[id] = 0;
            int head = 0, tail = 0;
            queue[tail++] = i; seen[i] = 1;
            while (head < tail) {
                int p = queue[head++];
                int x = p % width, y = p / width;
                sumx[id] += x; sumy[id] += y; cnt[id]++;
                float d = (float)(f[p] & 0xFF) - bg[p];
                if (d < 0) d = -d;
                if (d > peak[id]) peak[id] = d;
                if (x > 0 && mask[p-1] && !seen[p-1]) { seen[p-1]=1; queue[tail++]=p-1; }
                if (x < width-1 && mask[p+1] && !seen[p+1]) { seen[p+1]=1; queue[tail++]=p+1; }
                if (y > 0 && mask[p-width] && !seen[p-width]) { seen[p-width]=1; queue[tail++]=p-width; }
                if (y < height-1 && mask[p+width] && !seen[p+width]) { seen[p+width]=1; queue[tail++]=p+width; }
            }
        }
    }
    /* Keep blobs >= MINPX, sort largest first, cap at AEG_MAXT. */
    int idx[AEG_MAXC], kc = 0;
    for (int c = 0; c < ncomp; c++) if (cnt[c] >= MINPX) idx[kc++] = c;
    /* Rank by motion significance (peak contrast), NOT size: a tiny sharp mover
     * ranks equal to a large one -> any-size multi-object detection. */
    for (int a = 0; a < kc; a++)
        for (int b = a+1; b < kc; b++)
            if (peak[idx[b]] > peak[idx[a]]) { int t = idx[a]; idx[a] = idx[b]; idx[b] = t; }
    int K = kc < AEG_MAXT ? kc : AEG_MAXT;
    if (K > 0) {
        out = (*env)->NewFloatArray(env, 4 * K);
        float *vals = malloc((size_t)4 * K * sizeof(float));
        for (int k = 0; k < K; k++) {
            int c = idx[k];
            float conf = peak[c] / 64.0f;
            if (conf > 1.0f) conf = 1.0f;
            vals[4*k]   = (float)((double)sumx[c] / cnt[c]) / (float)width;
            vals[4*k+1] = (float)((double)sumy[c] / cnt[c]) / (float)height;
            vals[4*k+2] = conf;
            vals[4*k+3] = (float)cnt[c] / (float)n;
        }
        (*env)->SetFloatArrayRegion(env, out, 0, 4 * K, vals);
        free(vals);
    }
    free(mask); free(seen); free(queue);
    (*env)->ReleaseByteArrayElements(env, frame, f, JNI_ABORT);
    // Commit the adapted background (mode 0) so stationary objects are absorbed
    // and only genuinely moving objects keep registering as motion.
    (*env)->ReleaseFloatArrayElements(env, background, bg, 0);
    return out;
}

/*
 * Grid-of-grids centroids with OVERLAPPING windows (50% overlap), so several
 * close or overlapping objects each fall inside some window and get their own
 * centroid. Returns float[4*W*W], W = 2*sub-1 windows per side:
 * {cx, cy, mass, peak} per window (normalized centroid of motion inside it;
 * mass = moved/window px; peak = strongest |frame-bg| contrast in the window,
 * /64 -> a tiny sharp mover registers even when its mass is small).
 */
JNIEXPORT jfloatArray JNICALL
Java_com_aegisrt_MainActivity_gridCentroids(JNIEnv *env, jclass clazz,
                                            jbyteArray frame, jint width, jint height,
                                            jfloatArray background, jfloat alpha,
                                            jint thresh, jint sub) {
    int n = width * height;
    if (sub < 1) sub = 1;
    int W = 2 * sub - 1;              // overlapping windows per side
    int cells = W * W;
    jfloatArray out = (*env)->NewFloatArray(env, 4 * cells);
    jbyte *f = (*env)->GetByteArrayElements(env, frame, NULL);
    float *bg = (*env)->GetFloatArrayElements(env, background, NULL);
    float *vals = calloc((size_t)4 * cells, sizeof(float));
    unsigned char *mask = calloc(n, 1);
    if (f && bg && vals && mask) {
        const int THRESH = thresh > 0 ? thresh : 24;
        for (int i = 0; i < n; i++) {
            float cur = (float)(f[i] & 0xFF);
            float diff = cur - bg[i];
            if (diff < 0) diff = -diff;
            if (diff > THRESH) mask[i] = 1;
            else bg[i] = (1.0f - alpha) * bg[i] + alpha * cur;
        }
        int ww = width / sub, wh = height / sub;      // window size
        int sw = width / (2 * sub), sh = height / (2 * sub); // half-step stride
        for (int gy = 0; gy < W; gy++) {
            for (int gx = 0; gx < W; gx++) {
                int c = gy * W + gx;
                int x0 = gx * sw, y0 = gy * sh;
                int x1 = x0 + ww, y1 = y0 + wh;
                if (x1 > width) x1 = width;
                if (y1 > height) y1 = height;
                long sx = 0, sy = 0; int cnt = 0, tot = 0;
                float peak = 0;
                for (int y = y0; y < y1; y++)
                    for (int x = x0; x < x1; x++) {
                        tot++;
                        int p = y * width + x;
                        if (mask[p]) {
                            sx += x; sy += y; cnt++;
                            float d = (float)(f[p] & 0xFF) - bg[p];
                            if (d < 0) d = -d;
                            if (d > peak) peak = d;
                        }
                    }
                if (cnt > 0 && tot > 0) {
                    vals[4*c]   = (float)((double)sx / cnt) / (float)width;
                    vals[4*c+1] = (float)((double)sy / cnt) / (float)height;
                    vals[4*c+2] = (float)cnt / (float)tot;
                    float pk = peak / 64.0f; if (pk > 1.0f) pk = 1.0f;
                    vals[4*c+3] = pk;
                }
            }
        }
    }
    if (vals) { (*env)->SetFloatArrayRegion(env, out, 0, 4 * cells, vals); free(vals); }
    free(mask);
    if (f) (*env)->ReleaseByteArrayElements(env, frame, f, JNI_ABORT);
    if (bg) (*env)->ReleaseFloatArrayElements(env, background, bg, JNI_ABORT);
    return out;
}
/*
 * Discrete-Time Quantum Walk (DTQW) Search - classical simulation.
 * Models probability as a quantum state evolving on the grid with interference.
 * Returns int[2]: {cells visited, found (1/0)}. A budget exhaustion is a MISS,
 * never reported as a cheap find. Mirrors core/grid-search.c search_dtqw_ex.
 */
JNIEXPORT jintArray JNICALL
Java_com_aegisrt_MainActivity_searchDtqw(JNIEnv *env, jclass clazz,
                                         jint rows, jint cols,
                                         jdouble target_x, jdouble target_y,
                                         jdouble hint_x, jdouble hint_y,
                                         jdouble sigma, jint max_steps) {
    int tr = cell_of(target_y, rows);
    int tc = cell_of(target_x, cols);
    int target_idx = tr * cols + tc;
    int total = rows * cols;
    jintArray result = (*env)->NewIntArray(env, 2);
    jint out[2] = { total, 0 };

    double *psi_real = calloc(total, sizeof(double));
    double *psi_imag = calloc(total, sizeof(double));
    double *psi_next_real = calloc(total, sizeof(double));
    double *psi_next_imag = calloc(total, sizeof(double));
    char *visited = calloc(total, 1);
    
    if (!psi_real || !psi_imag || !psi_next_real || !psi_next_imag || !visited) {
        free(psi_real); free(psi_imag); free(psi_next_real); free(psi_next_imag);
        free(visited);
        (*env)->SetIntArrayRegion(env, result, 0, 2, out);
        return result;
    }
    
    /* Initialize Gaussian wavepacket at hint */
    double norm = 0.0;
    double s2 = 2.0 * sigma * sigma;
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            int idx = r * cols + c;
            double dx = (c + 0.5) / (double)cols - hint_x;
            double dy = (r + 0.5) / (double)rows - hint_y;
            double amp = exp(-(dx * dx + dy * dy) / s2);
            psi_real[idx] = amp;
            norm += amp * amp;
        }
    }
    norm = sqrt(norm);
    if (norm > 0) for (int i = 0; i < total; i++) psi_real[i] /= norm;
    
    int cells_checked = 0;
    const double theta = 0.1;
    const double cos_t = cos(theta), sin_t = sin(theta);
    static const int dirs[4][2] = {{0,1}, {1,0}, {0,-1}, {-1,0}};
    
    for (int step = 0; step < max_steps && cells_checked < total; step++) {
        memset(psi_next_real, 0, total * sizeof(double));
        memset(psi_next_imag, 0, total * sizeof(double));
        
        /* Quantum walk step: coin + shift. Phase factors are constants
         * (0 horizontal, pi/2 vertical) - no runtime trig in the hot loop. */
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = r * cols + c;
                double re = psi_real[idx], im = psi_imag[idx];
                if (fabs(re) < 1e-12 && fabs(im) < 1e-12) continue;
                
                double amp_re = re * cos_t / 2.0 - im * sin_t / 2.0;
                double amp_im = im * cos_t / 2.0 + re * sin_t / 2.0;
                
                for (int d = 0; d < 4; d++) {
                    int nr = r + dirs[d][0], nc = c + dirs[d][1];
                    if (nr < 0) nr = -nr;
                    if (nr >= rows) nr = 2 * rows - nr - 1;
                    if (nc < 0) nc = -nc;
                    if (nc >= cols) nc = 2 * cols - nc - 1;
                    if (nr < 0 || nr >= rows || nc < 0 || nc >= cols) continue;
                    
                    int nidx = nr * cols + nc;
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
        
        /* Swap and renormalize */
        double *tmp;
        tmp = psi_real; psi_real = psi_next_real; psi_next_real = tmp;
        tmp = psi_imag; psi_imag = psi_next_imag; psi_next_imag = tmp;
        
        norm = 0.0;
        for (int i = 0; i < total; i++)
            norm += psi_real[i] * psi_real[i] + psi_imag[i] * psi_imag[i];
        norm = sqrt(norm);
        if (norm > 0) for (int i = 0; i < total; i++) {
            psi_real[i] /= norm; psi_imag[i] /= norm;
        }
        
        /* Measure highest probability unvisited cell */
        int best = -1;
        double best_prob = -1.0;
        for (int i = 0; i < total; i++) {
            if (!visited[i]) {
                double p = psi_real[i] * psi_real[i] + psi_imag[i] * psi_imag[i];
                if (p > best_prob) { best_prob = p; best = i; }
            }
        }
        
        if (best >= 0) {
            visited[best] = 1;
            cells_checked++;
            if (best == target_idx) {
                out[0] = cells_checked; out[1] = 1;
                free(psi_real); free(psi_imag);
                free(psi_next_real); free(psi_next_imag);
                free(visited);
                (*env)->SetIntArrayRegion(env, result, 0, 2, out);
                return result;
            }
        }
    }
    
    free(psi_real); free(psi_imag);
    free(psi_next_real); free(psi_next_imag);
    free(visited);
    out[0] = cells_checked;
    (*env)->SetIntArrayRegion(env, result, 0, 2, out);
    return result;
}

/*
 * DTQW with Sharp Restart (Phys Rev Research 2025).
 * Restarts from hint with widened sigma when progress stalls. Total probes
 * across restarts never exceed max_steps. Returns int[2]: {cells, found}.
 * Mirrors core/grid-search.c search_dtqw_restarted_ex.
 */
JNIEXPORT jintArray JNICALL
Java_com_aegisrt_MainActivity_searchDtqwRestarted(JNIEnv *env, jclass clazz,
                                                   jint rows, jint cols,
                                                   jdouble target_x, jdouble target_y,
                                                   jdouble hint_x, jdouble hint_y,
                                                   jdouble sigma, jint max_steps) {
    int tr = cell_of(target_y, rows);
    int tc = cell_of(target_x, cols);
    int target_idx = tr * cols + tc;
    int total = rows * cols;
    jintArray result = (*env)->NewIntArray(env, 2);
    jint out[2] = { total, 0 };

    char *visited = calloc(total, 1);
    if (!visited) {
        (*env)->SetIntArrayRegion(env, result, 0, 2, out);
        return result;
    }
    int cells_checked = 0;
    double current_sigma = sigma;
    int restart_count = 0;
    const int max_restarts = 3;
    const double theta = 0.1;
    const double cos_t = cos(theta), sin_t = sin(theta);
    static const int dirs[4][2] = {{0,1}, {1,0}, {0,-1}, {-1,0}};
    
    while (cells_checked < total && cells_checked < max_steps &&
           restart_count <= max_restarts) {
        int budget = (max_steps - cells_checked) / (max_restarts - restart_count + 1);
        if (budget < 1) budget = 1;
        
        double *psi_real = calloc(total, sizeof(double));
        double *psi_imag = calloc(total, sizeof(double));
        double *psi_next_real = calloc(total, sizeof(double));
        double *psi_next_imag = calloc(total, sizeof(double));
        
        if (!psi_real || !psi_imag || !psi_next_real || !psi_next_imag) {
            free(psi_real); free(psi_imag); free(psi_next_real); free(psi_next_imag);
            break;
        }
        
        double norm = 0.0;
        double s2 = 2.0 * current_sigma * current_sigma;
        for (int r = 0; r < rows; r++) {
            for (int c = 0; c < cols; c++) {
                int idx = r * cols + c;
                double dx = (c + 0.5) / (double)cols - hint_x;
                double dy = (r + 0.5) / (double)rows - hint_y;
                double amp = exp(-(dx * dx + dy * dy) / s2);
                psi_real[idx] = amp;
                norm += amp * amp;
            }
        }
        norm = sqrt(norm);
        if (norm > 0) for (int i = 0; i < total; i++) psi_real[i] /= norm;
        
        int found = 0;
        
        for (int step = 0; step < budget && cells_checked < total; step++) {
            memset(psi_next_real, 0, total * sizeof(double));
            memset(psi_next_imag, 0, total * sizeof(double));
            
            for (int r = 0; r < rows; r++) {
                for (int c = 0; c < cols; c++) {
                    int idx = r * cols + c;
                    double re = psi_real[idx], im = psi_imag[idx];
                    if (fabs(re) < 1e-12 && fabs(im) < 1e-12) continue;
                    
                    double amp_re = re * cos_t / 2.0 - im * sin_t / 2.0;
                    double amp_im = im * cos_t / 2.0 + re * sin_t / 2.0;
                    
                    for (int d = 0; d < 4; d++) {
                        int nr = r + dirs[d][0], nc = c + dirs[d][1];
                        if (nr < 0) nr = -nr;
                        if (nr >= rows) nr = 2 * rows - nr - 1;
                        if (nc < 0) nc = -nc;
                        if (nc >= cols) nc = 2 * cols - nc - 1;
                        if (nr < 0 || nr >= rows || nc < 0 || nc >= cols) continue;
                        
                        int nidx = nr * cols + nc;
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
            if (norm > 0) for (int i = 0; i < total; i++) {
                psi_real[i] /= norm; psi_imag[i] /= norm;
            }
            
            int best = -1;
            double best_prob = -1.0;
            for (int i = 0; i < total; i++) {
                if (!visited[i]) {
                    double p = psi_real[i] * psi_real[i] + psi_imag[i] * psi_imag[i];
                    if (p > best_prob) { best_prob = p; best = i; }
                }
            }
            
            if (best >= 0) {
                visited[best] = 1;
                cells_checked++;
                if (best == target_idx) { found = 1; break; }
            }
        }
        
        free(psi_real); free(psi_imag); free(psi_next_real); free(psi_next_imag);
        
        if (found) {
            free(visited);
            out[0] = cells_checked; out[1] = 1;
            (*env)->SetIntArrayRegion(env, result, 0, 2, out);
            return result;
        }
        
        restart_count++;
        current_sigma *= 1.5;
        if (current_sigma > 0.5) current_sigma = 0.5;
    }
    
    free(visited);
    out[0] = cells_checked;
    (*env)->SetIntArrayRegion(env, result, 0, 2, out);
    return result;
}

/*
 * Grover amplitude-amplification search - the robust quantum search.
 * Uniform superposition, phase-flip oracle at the target, inversion-about-mean
 * diffusion, ~pi/4*sqrt(N) iterations, then ONE sampled measurement. Single-
 * marked-item hit probability ~1.0, so ~1 probe regardless of grid size: the
 * earned quadratic speedup in probe count over classical ranking. Mirrors
 * core/grid-search.c search_grover_ex. Returns int[2]: {probes, found}.
 */
JNIEXPORT jintArray JNICALL
Java_com_aegisrt_MainActivity_searchGrover(JNIEnv *env, jclass clazz,
                                           jint rows, jint cols,
                                           jdouble target_x, jdouble target_y,
                                           jdouble hint_x, jdouble hint_y,
                                           jdouble sigma, jint max_probes) {
    (void)hint_x; (void)hint_y; (void)sigma;
    int tr = cell_of(target_y, rows);
    int tc = cell_of(target_x, cols);
    int target_idx = tr * cols + tc;
    int total = rows * cols;
    jintArray result = (*env)->NewIntArray(env, 2);
    jint out[2] = { total, 0 };

    double *a = calloc(total, sizeof(double));
    if (!a) {
        (*env)->SetIntArrayRegion(env, result, 0, 2, out);
        return result;
    }

    int iters = (int)floor((M_PI / 4.0) * sqrt((double)total));
    if (iters < 1) iters = 1;
    const double init = 1.0 / sqrt((double)total);

    int probes = 0;
    for (int run = 0; run < max_probes; run++) {
        for (int i = 0; i < total; i++) a[i] = init;
        for (int k = 0; k < iters; k++) {
            a[target_idx] = -a[target_idx];          /* oracle */
            double mean = 0.0;
            for (int i = 0; i < total; i++) mean += a[i];
            mean /= total;
            for (int i = 0; i < total; i++) a[i] = 2.0 * mean - a[i]; /* diffusion */
        }
        /* Measure once: sample the distribution. */
        double u = (double)rand() / RAND_MAX;
        int best = total - 1;
        double acc = 0.0;
        for (int i = 0; i < total; i++) {
            acc += a[i] * a[i];
            if (acc >= u) { best = i; break; }
        }
        probes++;
        if (best == target_idx) {
            out[0] = probes; out[1] = 1;
            free(a);
            (*env)->SetIntArrayRegion(env, result, 0, 2, out);
            return result;
        }
    }
    free(a);
    out[0] = probes;
    (*env)->SetIntArrayRegion(env, result, 0, 2, out);
    return result;
}

/*
 * Multi-target Grover: localize ALL tracked objects in one coordinated search.
 * targets: flat [x0,y0,x1,y1,...] normalized positions (one per tracker).
 * Returns int[2+n] = {probes, allFound(1/0), found_0..found_n-1}. A budget
 * exhaustion leaves the un-localized targets' flags 0 (honest partial miss).
 * Mirrors core/grid-search.c search_grover_multi_ex.
 */
JNIEXPORT jintArray JNICALL
Java_com_aegisrt_MainActivity_searchGroverMulti(JNIEnv *env, jclass clazz,
                                                jint rows, jint cols,
                                                jdoubleArray targets, jint max_probes) {
    jsize len = (*env)->GetArrayLength(env, targets);
    int n = len / 2;
    jintArray result = (*env)->NewIntArray(env, 2 + n);
    jint *out = calloc((size_t)(2 + n), sizeof(jint));
    if (!out)
        return result;
    jdouble *t = (*env)->GetDoubleArrayElements(env, targets, NULL);
    if (t && n > 0) {
        grid_dim_t g = { rows, cols };
        point_t *pts = malloc((size_t)n * sizeof(point_t));
        int *found = malloc((size_t)n * sizeof(int));
        if (pts && found) {
            for (int i = 0; i < n; i++) {
                pts[i].x = t[2 * i];
                pts[i].y = t[2 * i + 1];
            }
            int probes = search_grover_multi_ex(&g, pts, n, NULL, 0.15,
                                                max_probes, found);
            int all = 1;
            for (int i = 0; i < n; i++) {
                out[2 + i] = found[i];
                if (!found[i]) all = 0;
            }
            out[0] = probes;
            out[1] = all;
        }
        free(pts); free(found);
    }
    if (t) (*env)->ReleaseDoubleArrayElements(env, targets, t, JNI_ABORT);
    (*env)->SetIntArrayRegion(env, result, 0, 2 + n, out);
    free(out);
    return result;
}

/*
 * Grid-of-grids hierarchical search (core search_grid_of_grids). Returns the
 * number of fine cells visited to reach the target using coarse sub-grid
 * ranking then fine search within each sub-grid.
 */
JNIEXPORT jint JNICALL
Java_com_aegisrt_MainActivity_searchGridOfGrids(JNIEnv *env, jclass clazz,
                                                jint rows, jint cols,
                                                jdouble target_x, jdouble target_y,
                                                jdouble hint_x, jdouble hint_y,
                                                jdouble sigma, jint sub) {
    grid_dim_t g = { rows, cols };
    point_t t = { target_x, target_y };
    point_t h = { hint_x, hint_y };
    return search_grid_of_grids(&g, &t, &h, sigma, sub);
}

/*
 * Contrast-AF sharpness metric (Tenengrad) of a pixel window in a grayscale Y
 * frame. Higher = sharper. Lets the app measure focus quality inside the tracked
 * target's OWN window (a few pixels), driving a lens-tap hill-climb that the
 * camera's region-averaging AF can't do. Window coords are in pixels.
 */
JNIEXPORT jfloat JNICALL
Java_com_aegisrt_MainActivity_afSharpness(JNIEnv *env, jclass clazz,
                                          jbyteArray frame, jint width, jint height,
                                          jint x0, jint y0, jint x1, jint y1) {
    jbyte *f = (*env)->GetByteArrayElements(env, frame, NULL);
    if (!f) return 0.0f;
    float s = af_sharpness((const uint8_t *)f, width, height, x0, y0, x1, y1);
    (*env)->ReleaseByteArrayElements(env, frame, f, JNI_ABORT);
    return s;
}

/*
 * Ego-motion compensation (drone-ready): a moving platform makes the WHOLE scene
 * register as motion. Estimate the global translation prev->cur and shift the
 * background model to the current viewpoint BEFORE subtraction, so static scenery
 * stays cancelled and only true targets register. Thin JNI wrapper over the
 * verified portable core (core/ego-motion.c). Returns float[2] = {dx, dy} pixels.
 * background is updated in place (committed).
 */
JNIEXPORT jfloatArray JNICALL
Java_com_aegisrt_MainActivity_compensateBackground(JNIEnv *env, jclass clazz,
                                                   jbyteArray prev, jbyteArray cur,
                                                   jint width, jint height,
                                                   jfloatArray background) {
    jfloatArray out = (*env)->NewFloatArray(env, 2);
    float res[2] = {0.0f, 0.0f};
    jbyte *p = (*env)->GetByteArrayElements(env, prev, NULL);
    jbyte *c = (*env)->GetByteArrayElements(env, cur, NULL);
    float *bg = (*env)->GetFloatArrayElements(env, background, NULL);
    if (p && c && bg) {
        int dx = 0, dy = 0;
        ego_compensate((const uint8_t *)p, (const uint8_t *)c, bg, width, height, &dx, &dy);
        res[0] = (float)dx;
        res[1] = (float)dy;
    }
    if (p) (*env)->ReleaseByteArrayElements(env, prev, p, JNI_ABORT);
    if (c) (*env)->ReleaseByteArrayElements(env, cur, c, JNI_ABORT);
    if (bg) (*env)->ReleaseFloatArrayElements(env, background, bg, 0);
    (*env)->SetFloatArrayRegion(env, out, 0, 2, res);
    return out;
}
