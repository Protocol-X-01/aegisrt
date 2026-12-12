#define _POSIX_C_SOURCE 200809L
#include "camera-qnx.h"
#include <errno.h>
#include <time.h>

static int qnx_get(void *context, uint64_t timeout_ns)
{
    int index = capture_get_frame((capture_context_t)context, timeout_ns,
                                  CAPTURE_FLAG_LATEST_FRAME);
    if (index >= 0) return index;
    return errno == ETIMEDOUT || errno == EAGAIN ? -1 : -2;
}

static int qnx_release(void *context, unsigned index)
{
    return capture_release_frame((capture_context_t)context, index);
}

static uint64_t monotonic_now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0 || ts.tv_sec < 0) return 0;
    return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + (uint64_t)ts.tv_nsec;
}

int aegis_camera_qnx_attach(aegis_capture_adapter_t *adapter,
                            capture_context_t context, void *const *buffers,
                            size_t n_buffers, size_t buffer_bytes, int width, int height,
                            size_t stride_bytes, aegis_frame_format_t format,
                            uint64_t timeout_ns)
{
    static const aegis_capture_ops_t ops = {qnx_get, qnx_release, monotonic_now};
    return aegis_capture_attach(adapter, context, &ops, buffers, n_buffers, buffer_bytes,
                                width, height, stride_bytes, format, timeout_ns);
}
