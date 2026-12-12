/*
 * AegisRT GPU benchmark (CUDA) - hardware acceleration layer, Milestone 4.
 *
 * Compares the CPU reference (core/grid-search.c + core/detector.c math)
 * against a CUDA pipeline on the same workloads:
 *
 *   1. Planner: top-N cell ordering from a Gaussian hint field.
 *      CPU recomputes exp() for every cell on every pass (N x G^2 exps).
 *      GPU computes the field once (G^2 exps, parallel) then does N
 *      parallel argmax reductions over the cached field.
 *
 *   2. Frame stats + hot mask: mean/std over a 128x128 thermal frame and
 *      the adaptive threshold mask. GPU: block-reduction + parallel mask.
 *      BFS connected-components stays on the CPU in both (sequential by
 *      nature, small after masking) - the hybrid pipeline is the point.
 *
 *   3. Full pipeline: synthetic frame with a hot blob -> GPU stats/mask ->
 *      CPU BFS -> detections, verified identical to the pure-CPU detector.
 *
 * Build:  nvcc -O2 -arch=sm_89 -o gpu-bench gpu-bench.cu
 * Run:    ./gpu-bench [grid_dim] [top_n] [iters]
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <algorithm>
#include <vector>
#include <cuda_runtime.h>
#include <thrust/device_vector.h>
#include <thrust/sort.h>
#include <thrust/pair.h>

#define CHECK_CUDA(x) do { \
    cudaError_t e_ = (x); \
    if (e_ != cudaSuccess) { \
        fprintf(stderr, "CUDA error %s:%d: %s\n", __FILE__, __LINE__, \
                cudaGetErrorString(e_)); \
        exit(1); \
    } \
} while (0)

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

/* ================= CPU reference ================= */

static double cell_prob_cpu(int r, int c, double hx, double hy,
                            int rows, int cols, double sigma)
{
    double cx = (c + 0.5) / (double)cols;
    double cy = (r + 0.5) / (double)rows;
    double dx = cx - hx, dy = cy - hy;
    double s2 = 2.0 * sigma * sigma;
    return exp(-(dx * dx + dy * dy) / s2);
}

/* Mirrors search_top_cells in core/grid-search.c: N passes, exp per cell. */
static int cpu_top_n(int rows, int cols, double hx, double hy, double sigma,
                     int *out, int n)
{
    int total = rows * cols;
    std::vector<unsigned char> seen(total, 0);
    int count = 0;
    for (int k = 0; k < n; k++) {
        int best = -1;
        double bestp = -1.0;
        for (int r = 0; r < rows; r++)
            for (int c = 0; c < cols; c++) {
                int idx = r * cols + c;
                if (seen[idx])
                    continue;
                double p = cell_prob_cpu(r, c, hx, hy, rows, cols, sigma);
                if (p > bestp) { bestp = p; best = idx; }
            }
        if (best < 0)
            break;
        seen[best] = 1;
        out[count++] = best;
    }
    return count;
}

/* Mirrors detect_thermal in core/detector.c (stats + mask + BFS + filters). */
struct det {
    int x0, y0, x1, y1;
    double cx, cy, area, peak, confidence;
};

static int cpu_detect(const uint16_t *px, int W, int H, det *dets, int max_dets)
{
    const double THRESH_K = 2.0, MIN_ASPECT = 0.25, MAX_ASPECT = 4.0,
                 MIN_SOLIDITY = 0.30;
    int N = W * H;
    double sum = 0.0, sumsq = 0.0;
    for (int i = 0; i < N; i++) {
        double v = px[i];
        sum += v;
        sumsq += v * v;
    }
    double mean = sum / N;
    double var = sumsq / N - mean * mean;
    if (var < 0.0) var = 0.0;
    double std = sqrt(var);
    double thresh = mean + THRESH_K * std;

    std::vector<unsigned char> hot(N);
    for (int i = 0; i < N; i++)
        hot[i] = (px[i] > thresh) ? 1 : 0;

    std::vector<int> visited(N, 0), queue(N);
    int found = 0;
    double expected_area = 0.01 * N;
    int min_area = (N / 2000) > 4 ? (N / 2000) : 4;

    for (int s = 0; s < N && found < max_dets * 4; s++) {
        if (!hot[s] || visited[s])
            continue;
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
        if (area < min_area) continue;
        if (aspect < MIN_ASPECT || aspect > MAX_ASPECT) continue;
        if (solidity < MIN_SOLIDITY) continue;
        if (found < max_dets) {
            det *d = &dets[found++];
            d->x0 = x0; d->y0 = y0; d->x1 = x1; d->y1 = y1;
            d->cx = sx / area;
            d->cy = sy / area;
            d->area = area;
            d->peak = peak;
            double range = (std > 0.0) ? (4.0 * std) : 1.0;
            double contrast = (peak - thresh) / range;
            if (contrast < 0.0) contrast = 0.0;
            if (contrast > 1.0) contrast = 1.0;
            double area_score = area / expected_area;
            if (area_score > 1.0) area_score = 1.0;
            d->confidence = 0.7 * contrast + 0.3 * area_score;
        }
    }
    std::sort(dets, dets + found, [](const det &a, const det &b) {
        return a.confidence > b.confidence;
    });
    return found;
}

/* ================= CUDA kernels ================= */

__global__ void prob_field_kernel(int rows, int cols, double hx, double hy,
                                  double sigma, double *out)
{
    int c = blockIdx.x * blockDim.x + threadIdx.x;
    int r = blockIdx.y * blockDim.y + threadIdx.y;
    if (r < rows && c < cols) {
        double cx = (c + 0.5) / (double)cols;
        double cy = (r + 0.5) / (double)rows;
        double dx = cx - hx, dy = cy - hy;
        double s2 = 2.0 * sigma * sigma;
        out[r * cols + c] = exp(-(dx * dx + dy * dy) / s2);
    }
}

/* Per-block argmax over field, skipping seen cells. */
#define AM_BLOCKS 32
#define AM_THREADS 256

__global__ void argmax_block_kernel(const double *field,
                                    const unsigned char *seen, int n,
                                    double *blk_val, int *blk_idx)
{
    __shared__ double s_val[AM_THREADS];
    __shared__ int s_idx[AM_THREADS];
    int tid = threadIdx.x;
    double bv = -1.0;
    int bi = -1;
    for (int i = blockIdx.x * AM_THREADS + tid; i < n;
         i += AM_BLOCKS * AM_THREADS) {
        if (seen[i])
            continue;
        double p = field[i];
        if (p > bv) { bv = p; bi = i; }
    }
    s_val[tid] = bv;
    s_idx[tid] = bi;
    __syncthreads();
    for (int s = AM_THREADS / 2; s > 0; s >>= 1) {
        if (tid < s && s_val[tid + s] > s_val[tid]) {
            s_val[tid] = s_val[tid + s];
            s_idx[tid] = s_idx[tid + s];
        }
        __syncthreads();
    }
    if (tid == 0) {
        blk_val[blockIdx.x] = s_val[0];
        blk_idx[blockIdx.x] = s_idx[0];
    }
}

__global__ void argmax_final_kernel(const double *blk_val, const int *blk_idx,
                                    double *best_val, int *best_idx)
{
    __shared__ double s_val[AM_BLOCKS];
    __shared__ int s_idx[AM_BLOCKS];
    int tid = threadIdx.x;
    if (tid < AM_BLOCKS) {
        s_val[tid] = blk_val[tid];
        s_idx[tid] = blk_idx[tid];
    }
    __syncthreads();
    for (int s = AM_BLOCKS / 2; s > 0; s >>= 1) {
        if (tid < s && s_val[tid + s] > s_val[tid]) {
            s_val[tid] = s_val[tid + s];
            s_idx[tid] = s_idx[tid + s];
        }
        __syncthreads();
    }
    if (tid == 0) {
        *best_val = s_val[0];
        *best_idx = s_idx[0];
    }
}

__global__ void frame_stats_kernel(const uint16_t *px, int n,
                                   double *partial_sum, double *partial_sumsq)
{
    __shared__ double s_sum[AM_THREADS];
    __shared__ double s_sumsq[AM_THREADS];
    int tid = threadIdx.x;
    double sum = 0.0, sumsq = 0.0;
    for (int i = blockIdx.x * AM_THREADS + tid; i < n;
         i += gridDim.x * AM_THREADS) {
        double v = px[i];
        sum += v;
        sumsq += v * v;
    }
    s_sum[tid] = sum;
    s_sumsq[tid] = sumsq;
    __syncthreads();
    for (int s = AM_THREADS / 2; s > 0; s >>= 1) {
        if (tid < s) {
            s_sum[tid] += s_sum[tid + s];
            s_sumsq[tid] += s_sumsq[tid + s];
        }
        __syncthreads();
    }
    if (tid == 0) {
        partial_sum[blockIdx.x] = s_sum[0];
        partial_sumsq[blockIdx.x] = s_sumsq[0];
    }
}

__global__ void hotmask_kernel(const uint16_t *px, double thresh,
                               unsigned char *hot, int n)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n)
        hot[i] = (px[i] > thresh) ? 1 : 0;
}

__global__ void make_pairs_kernel(const double *field, int n,
                                  thrust::pair<double, int> *pairs)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i < n)
        pairs[i] = thrust::make_pair(field[i], i);
}

/* ================= GPU pipeline ================= */

struct GpuPlanner {
    double *d_field;
    unsigned char *d_seen;
    double *d_blk_val;
    int *d_blk_idx;
    double *d_best_val;
    int *d_best_idx;
    thrust::device_vector<thrust::pair<double, int> > d_pairs;
    int rows, cols, total;
};

static GpuPlanner planner_init(int rows, int cols)
{
    GpuPlanner p;
    p.rows = rows;
    p.cols = cols;
    p.total = rows * cols;
    CHECK_CUDA(cudaMalloc(&p.d_field, p.total * sizeof(double)));
    CHECK_CUDA(cudaMalloc(&p.d_seen, p.total * sizeof(unsigned char)));
    CHECK_CUDA(cudaMalloc(&p.d_blk_val, AM_BLOCKS * sizeof(double)));
    CHECK_CUDA(cudaMalloc(&p.d_blk_idx, AM_BLOCKS * sizeof(int)));
    CHECK_CUDA(cudaMalloc(&p.d_best_val, sizeof(double)));
    CHECK_CUDA(cudaMalloc(&p.d_best_idx, sizeof(int)));
    p.d_pairs.resize(p.total);
    return p;
}

static void planner_free(GpuPlanner *p)
{
    cudaFree(p->d_field);
    cudaFree(p->d_seen);
    cudaFree(p->d_blk_val);
    cudaFree(p->d_blk_idx);
    cudaFree(p->d_best_val);
    cudaFree(p->d_best_idx);
}

/* Field computed once; N argmax passes with device-side seen updates. */
static int gpu_top_n(GpuPlanner *p, double hx, double hy, double sigma,
                     int *out, int n)
{
    dim3 block(16, 16);
    dim3 grid((p->cols + 15) / 16, (p->rows + 15) / 16);
    CHECK_CUDA(cudaMemset(p->d_seen, 0, p->total));
    prob_field_kernel<<<grid, block>>>(p->rows, p->cols, hx, hy, sigma,
                                       p->d_field);
    CHECK_CUDA(cudaGetLastError());
    int count = 0;
    for (int k = 0; k < n; k++) {
        argmax_block_kernel<<<dim3(AM_BLOCKS), dim3(AM_THREADS)>>>(
            p->d_field, p->d_seen, p->total, p->d_blk_val, p->d_blk_idx);
        argmax_final_kernel<<<dim3(1), dim3(AM_BLOCKS)>>>(
            p->d_blk_val, p->d_blk_idx, p->d_best_val, p->d_best_idx);
        CHECK_CUDA(cudaGetLastError());
        int best;
        CHECK_CUDA(cudaMemcpy(&best, p->d_best_idx, sizeof(int),
                              cudaMemcpyDeviceToHost));
        if (best < 0)
            break;
        out[count++] = best;
        unsigned char one = 1;
        CHECK_CUDA(cudaMemcpy(p->d_seen + best, &one, 1,
                              cudaMemcpyHostToDevice));
    }
    return count;
}

/* Single-pass top-N via sort: (prob, index) pairs, descending. No sync
 * chain - one kernel for the field, one pair-build, one sort, one readback
 * of N indices. */
static int gpu_top_n_sort(GpuPlanner *p, double hx, double hy, double sigma,
                          int *out, int n)
{
    int total = p->total;
    if (n > total) n = total;
    dim3 block(16, 16);
    dim3 grid((p->cols + 15) / 16, (p->rows + 15) / 16);
    prob_field_kernel<<<grid, block>>>(p->rows, p->cols, hx, hy, sigma,
                                       p->d_field);
    CHECK_CUDA(cudaGetLastError());
    int pblocks = (total + 255) / 256;
    make_pairs_kernel<<<dim3(pblocks), dim3(256)>>>(p->d_field, total,
                                                    p->d_pairs.data().get());
    CHECK_CUDA(cudaGetLastError());
    thrust::sort(p->d_pairs.begin(), p->d_pairs.end(),
                 thrust::greater<thrust::pair<double, int> >());
    std::vector<thrust::pair<double, int> > top(n);
    CHECK_CUDA(cudaMemcpy(top.data(), p->d_pairs.data().get(),
                          n * sizeof(thrust::pair<double, int>),
                          cudaMemcpyDeviceToHost));
    for (int i = 0; i < n; i++)
        out[i] = top[i].second;
    return n;
}

/* Frame stats + hot mask on GPU; returns mean/std. */
static void gpu_frame_stats(const uint16_t *h_px, int n, uint16_t *d_px,
                            unsigned char *d_hot, double *partial_sum,
                            double *partial_sumsq, int nblocks,
                            double *out_mean, double *out_std,
                            double *out_thresh)
{
    CHECK_CUDA(cudaMemcpy(d_px, h_px, n * sizeof(uint16_t),
                          cudaMemcpyHostToDevice));
    frame_stats_kernel<<<dim3(nblocks), dim3(AM_THREADS)>>>(
        d_px, n, partial_sum, partial_sumsq);
    CHECK_CUDA(cudaGetLastError());
    std::vector<double> ps(nblocks), pss(nblocks);
    CHECK_CUDA(cudaMemcpy(ps.data(), partial_sum, nblocks * sizeof(double),
                          cudaMemcpyDeviceToHost));
    CHECK_CUDA(cudaMemcpy(pss.data(), partial_sumsq,
                          nblocks * sizeof(double), cudaMemcpyDeviceToHost));
    double sum = 0.0, sumsq = 0.0;
    for (int i = 0; i < nblocks; i++) {
        sum += ps[i];
        sumsq += pss[i];
    }
    double mean = sum / n;
    double var = sumsq / n - mean * mean;
    if (var < 0.0) var = 0.0;
    double std = sqrt(var);
    double thresh = mean + 2.0 * std;
    *out_mean = mean;
    *out_std = std;
    *out_thresh = thresh;
    int blocks = (n + 255) / 256;
    hotmask_kernel<<<dim3(blocks), dim3(256)>>>(d_px, thresh, d_hot, n);
    CHECK_CUDA(cudaGetLastError());
}

/* ================= synthetic frame ================= */

static void make_frame(uint16_t *px, int W, int H, int seed,
                       int *blob_x, int *blob_y)
{
    srand(seed);
    for (int i = 0; i < W * H; i++)
        px[i] = (uint16_t)(250 + rand() % 120); /* cool background 250..369 */
    int bx = 20 + rand() % (W - 40);
    int by = 20 + rand() % (H - 40);
    *blob_x = bx;
    *blob_y = by;
    for (int dy = -8; dy <= 8; dy++)
        for (int dx = -4; dx <= 4; dx++) {
            double e = ((double)dx * dx) / 16.0 + ((double)dy * dy) / 64.0;
            if (e > 1.0)
                continue;
            int x = bx + dx, y = by + dy;
            if (x < 0 || x >= W || y < 0 || y >= H)
                continue;
            px[y * W + x] = (uint16_t)(1400 + (int)(400.0 * (1.0 - e)) +
                                       rand() % 50);
        }
}

/* ================= main ================= */

/* Verify a GPU top-N order against the CPU reference: same set of cells,
 * and each order non-increasing in CPU probability within fp tolerance
 * (CUDA double exp() can differ from glibc by <1 ulp, flipping exact ties). */
static int verify_order(int G, double hx, double hy, double sigma,
                       const int *cpu_order, const int *gpu_order, int n)
{
    std::vector<int> cs(cpu_order, cpu_order + n), gs(gpu_order, gpu_order + n);
    std::sort(cs.begin(), cs.end());
    std::sort(gs.begin(), gs.end());
    if (cs != gs)
        return 0;
    for (int i = 1; i < n; i++) {
        double pa = cell_prob_cpu((gpu_order[i - 1] / G),
                                  (gpu_order[i - 1] % G), hx, hy, G, G, sigma);
        double pb = cell_prob_cpu((gpu_order[i] / G), (gpu_order[i] % G),
                                  hx, hy, G, G, sigma);
        if (pa + 1e-12 < pb)
            return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    int N = (argc > 1) ? atoi(argv[1]) : 16;
    int R = (argc > 2) ? atoi(argv[2]) : 200;
    const double SIGMA = 0.15;
    const int FW = 128, FH = 128, FN = FW * FH;

    int dev;
    CHECK_CUDA(cudaGetDevice(&dev));
    cudaDeviceProp prop;
    CHECK_CUDA(cudaGetDeviceProperties(&prop, dev));
    printf("Device: %s (sm_%d%d)\n", prop.name, prop.major, prop.minor);

    cudaEvent_t ev0, ev1;
    CHECK_CUDA(cudaEventCreate(&ev0));
    CHECK_CUDA(cudaEventCreate(&ev1));
    float gpu_ms_f;

    int all_ok = 1;

    /* ---- 1. Planner: verify + benchmark across grid sizes ---- */
    double hx = 0.31, hy = 0.67;
    int sizes[] = { 100, 500, 1000 };
    for (int s = 0; s < 3; s++) {
        int G = sizes[s];
        int *cpu_order = (int *)malloc(N * sizeof(int));
        int *gpu_order = (int *)malloc(N * sizeof(int));
        int *gpu_order2 = (int *)malloc(N * sizeof(int));
        int nc = cpu_top_n(G, G, hx, hy, SIGMA, cpu_order, N);

        GpuPlanner pl = planner_init(G, G);
        int ng = gpu_top_n(&pl, hx, hy, SIGMA, gpu_order, N);
        int ng2 = gpu_top_n_sort(&pl, hx, hy, SIGMA, gpu_order2, N);

        int ok1 = verify_order(G, hx, hy, SIGMA, cpu_order, gpu_order, nc);
        int ok2 = verify_order(G, hx, hy, SIGMA, cpu_order, gpu_order2, nc);
        all_ok &= ok1 && ok2;
        printf("Planner G=%d: top-%d set+monotone  argmax-chain %s, sort %s\n",
               G, N, ok1 ? "OK" : "FAIL", ok2 ? "OK" : "FAIL");

        /* warmup */
        for (int i = 0; i < 3; i++) {
            gpu_top_n(&pl, hx, hy, SIGMA, gpu_order, N);
            gpu_top_n_sort(&pl, hx, hy, SIGMA, gpu_order2, N);
        }
        CHECK_CUDA(cudaDeviceSynchronize());

        int Rc = (G >= 1000) ? 20 : R;
        double t0 = now_ms();
        for (int i = 0; i < Rc; i++)
            cpu_top_n(G, G, hx, hy, SIGMA, cpu_order, N);
        double cpu_ms = (now_ms() - t0) / Rc;

        CHECK_CUDA(cudaEventRecord(ev0));
        for (int i = 0; i < Rc; i++)
            gpu_top_n(&pl, hx, hy, SIGMA, gpu_order, N);
        CHECK_CUDA(cudaEventRecord(ev1));
        CHECK_CUDA(cudaEventSynchronize(ev1));
        CHECK_CUDA(cudaEventElapsedTime(&gpu_ms_f, ev0, ev1));
        double g1_ms = gpu_ms_f / Rc;

        CHECK_CUDA(cudaEventRecord(ev0));
        for (int i = 0; i < Rc; i++)
            gpu_top_n_sort(&pl, hx, hy, SIGMA, gpu_order2, N);
        CHECK_CUDA(cudaEventRecord(ev1));
        CHECK_CUDA(cudaEventSynchronize(ev1));
        CHECK_CUDA(cudaEventElapsedTime(&gpu_ms_f, ev0, ev1));
        double g2_ms = gpu_ms_f / Rc;

        printf("  G=%d N=%d: CPU %.3f ms | GPU argmax %.4f ms (%.1fx) | "
               "GPU sort %.4f ms (%.1fx)\n",
               G, N, cpu_ms, g1_ms, cpu_ms / g1_ms, g2_ms, cpu_ms / g2_ms);

        planner_free(&pl);
        free(cpu_order);
        free(gpu_order);
        free(gpu_order2);
    }

    /* ---- 2. Frame stats + mask verification + benchmark ---- */
    uint16_t *px = (uint16_t *)malloc(FN * sizeof(uint16_t));
    int blob_x, blob_y;
    make_frame(px, FW, FH, 42, &blob_x, &blob_y);

    det cdet[16], gdet[16];
    int nc_det = cpu_detect(px, FW, FH, cdet, 16);

    uint16_t *d_px;
    unsigned char *d_hot;
    double *d_psum, *d_pssum;
    CHECK_CUDA(cudaMalloc(&d_px, FN * sizeof(uint16_t)));
    CHECK_CUDA(cudaMalloc(&d_hot, FN * sizeof(unsigned char)));
    int nblocks = 8;
    CHECK_CUDA(cudaMalloc(&d_psum, nblocks * sizeof(double)));
    CHECK_CUDA(cudaMalloc(&d_pssum, nblocks * sizeof(double)));

    double gmean, gstd, gthresh;
    gpu_frame_stats(px, FN, d_px, d_hot, d_psum, d_pssum, nblocks,
                    &gmean, &gstd, &gthresh);

    /* CPU stats for comparison */
    double csum = 0, csumsq = 0;
    for (int i = 0; i < FN; i++) {
        double v = px[i];
        csum += v;
        csumsq += v * v;
    }
    double cmean = csum / FN;
    double cvar = csumsq / FN - cmean * cmean;
    double cstd = sqrt(cvar < 0 ? 0 : cvar);
    double cthresh = cmean + 2.0 * cstd;

    unsigned char *h_hot = (unsigned char *)malloc(FN);
    CHECK_CUDA(cudaMemcpy(h_hot, d_hot, FN, cudaMemcpyDeviceToHost));
    int mask_ok = 1;
    for (int i = 0; i < FN; i++)
        if (h_hot[i] != (px[i] > cthresh ? 1 : 0))
            mask_ok = 0;
    printf("Frame stats: mean %.6f vs %.6f, std %.6f vs %.6f, mask %s\n",
           gmean, cmean, gstd, cstd, mask_ok ? "MATCH" : "MISMATCH");

    /* GPU hot mask -> CPU BFS (hybrid pipeline) */
    std::vector<int> visited(FN, 0), queue(FN);
    int gfound = 0;
    double expected_area = 0.01 * FN;
    int min_area = (FN / 2000) > 4 ? (FN / 2000) : 4;
    for (int s = 0; s < FN && gfound < 64; s++) {
        if (!h_hot[s] || visited[s])
            continue;
        int qh = 0, qt = 0;
        queue[qt++] = s;
        visited[s] = 1;
        int x0 = FW, x1 = 0, y0 = FH, y1 = 0;
        double area = 0, sx = 0, sy = 0, peak = 0;
        while (qh < qt) {
            int idx = queue[qh++];
            int x = idx % FW, y = idx / FW;
            area += 1;
            sx += x; sy += y;
            if (px[idx] > peak) peak = px[idx];
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
            int nb[4] = { idx - FW, idx + FW, (x > 0 ? idx - 1 : -1),
                          (x < FW - 1 ? idx + 1 : -1) };
            for (int k = 0; k < 4; k++) {
                int j = nb[k];
                if (j >= 0 && j < FN && h_hot[j] && !visited[j]) {
                    visited[j] = 1;
                    queue[qt++] = j;
                }
            }
        }
        double bw = x1 - x0 + 1.0, bh = y1 - y0 + 1.0;
        double aspect = bw / bh, solidity = area / (bw * bh);
        if (area < min_area) continue;
        if (aspect < 0.25 || aspect > 4.0) continue;
        if (solidity < 0.30) continue;
        if (gfound < 16) {
            det *d = &gdet[gfound++];
            d->x0 = x0; d->y0 = y0; d->x1 = x1; d->y1 = y1;
            d->cx = sx / area;
            d->cy = sy / area;
            d->area = area;
            d->peak = peak;
            double range = (gstd > 0.0) ? 4.0 * gstd : 1.0;
            double contrast = (peak - gthresh) / range;
            if (contrast < 0.0) contrast = 0.0;
            if (contrast > 1.0) contrast = 1.0;
            double area_score = area / expected_area;
            if (area_score > 1.0) area_score = 1.0;
            d->confidence = 0.7 * contrast + 0.3 * area_score;
        }
    }
    std::sort(gdet, gdet + gfound, [](const det &a, const det &b) {
        return a.confidence > b.confidence;
    });

    int det_ok = (nc_det == gfound);
    for (int i = 0; det_ok && i < nc_det; i++) {
        det &a = cdet[i], &b = gdet[i];
        det_ok = (a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 &&
                  a.y1 == b.y1 && a.area == b.area &&
                  fabs(a.cx - b.cx) < 1e-9 && fabs(a.cy - b.cy) < 1e-9 &&
                  fabs(a.confidence - b.confidence) < 1e-9);
    }
    printf("Detections: CPU %d, GPU-hybrid %d, %s (blob at %d,%d)\n",
           nc_det, gfound, det_ok ? "MATCH" : "MISMATCH", blob_x, blob_y);

    all_ok &= mask_ok && det_ok;

    /* frame benchmark across sizes: CPU stats+mask vs GPU stats+mask */
    double t0;
    int fsizes[] = { 128, 512, 1024 };
    for (int s = 0; s < 3; s++) {
        int F = fsizes[s];
        int FN2 = F * F;
        uint16_t *px2 = (uint16_t *)malloc(FN2 * sizeof(uint16_t));
        unsigned char *hot2 = (unsigned char *)malloc(FN2);
        int bx2, by2;
        make_frame(px2, F, F, 7 + s, &bx2, &by2);

        uint16_t *d_px2;
        unsigned char *d_hot2;
        CHECK_CUDA(cudaMalloc(&d_px2, FN2 * sizeof(uint16_t)));
        CHECK_CUDA(cudaMalloc(&d_hot2, FN2));

        int Rc2 = (F >= 1024) ? 50 : R;
        t0 = now_ms();
        for (int i = 0; i < Rc2; i++) {
            double sum = 0, sumsq = 0;
            for (int j = 0; j < FN2; j++) {
                double v = px2[j];
                sum += v;
                sumsq += v * v;
            }
            double m = sum / FN2, v2 = sumsq / FN2 - m * m;
            double th = m + 2.0 * sqrt(v2 < 0 ? 0 : v2);
            for (int j = 0; j < FN2; j++)
                hot2[j] = (px2[j] > th) ? 1 : 0;
        }
        double fcpu_ms = (now_ms() - t0) / Rc2;

        CHECK_CUDA(cudaEventRecord(ev0));
        for (int i = 0; i < Rc2; i++)
            gpu_frame_stats(px2, FN2, d_px2, d_hot2, d_psum, d_pssum,
                            nblocks, &gmean, &gstd, &gthresh);
        CHECK_CUDA(cudaEventRecord(ev1));
        CHECK_CUDA(cudaEventSynchronize(ev1));
        CHECK_CUDA(cudaEventElapsedTime(&gpu_ms_f, ev0, ev1));
        double fgpu_ms = gpu_ms_f / Rc2;
        printf("Frame stats+mask %dx%d: CPU %.4f ms  GPU %.4f ms  -> %.2fx\n",
               F, F, fcpu_ms, fgpu_ms, fcpu_ms / fgpu_ms);

        cudaFree(d_px2);
        cudaFree(d_hot2);
        free(px2);
        free(hot2);
    }

    /* ---- 3. Full pipeline: CPU detect vs GPU stats/mask + CPU BFS ---- */
    t0 = now_ms();
    for (int i = 0; i < R; i++)
        cpu_detect(px, FW, FH, cdet, 16);
    double pcpu_ms = (now_ms() - t0) / R;
    printf("Full pipeline 128x128 (stats+mask+BFS): CPU %.4f ms\n", pcpu_ms);

    cudaFree(d_px);
    cudaFree(d_hot);
    cudaFree(d_psum);
    cudaFree(d_pssum);
    free(px);
    free(h_hot);

    printf("ALL CHECKS: %s\n", all_ok ? "PASS" : "FAIL");
    return all_ok ? 0 : 1;
}
