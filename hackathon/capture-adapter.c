#include "capture-adapter.h"
#include "../core/observation.h"
#include <limits.h>
#include <string.h>

static int adapter_release(void *context)
{
    aegis_capture_adapter_t *a = context;
    if (!a || a->held_index < 0) return -1;
    if (a->ops->release(a->capture_context, (unsigned)a->held_index) != 0) return -1;
    a->held_index = -1;
    return 0;
}

static int adapter_acquire(void *context, aegis_frame_t *frame)
{
    aegis_capture_adapter_t *a = context;
    if (!a || !frame || a->held_index >= 0) return -1;
    int i = a->ops->get(a->capture_context, a->timeout_ns);
    /* The driver-specific get wrapper distinguishes timeout from error. */
    if (i == -1) return 0;
    if (i < -1) return -1;
    a->held_index = i;
    if ((size_t)i >= a->n_buffers || !a->buffers[i]) {
        adapter_release(a);
        return -1;
    }
    uint64_t now = a->ops->now();
    if (!now) { adapter_release(a); return -1; }
    *frame = (aegis_frame_t){a->buffers[i], a->bytes_per_buffer, a->stride_bytes,
                             a->width, a->height, a->format, now};
    return 1;
}

int aegis_capture_attach(aegis_capture_adapter_t *a, void *context,
                         const aegis_capture_ops_t *ops, void *const *buffers,
                         size_t n_buffers, size_t buffer_bytes, int width, int height,
                         size_t stride_bytes, aegis_frame_format_t format, uint64_t timeout_ns)
{
    if (!a || !context || !ops || !ops->get || !ops->release || !ops->now || !buffers ||
        !n_buffers || n_buffers > INT_MAX || width <= 0 || height <= 0 ||
        width > FRAME_MAX_DIM || height > FRAME_MAX_DIM) return -1;
    size_t bpp = format == AEGIS_FRAME_LUMA8 ? 1 : format == AEGIS_FRAME_THERMAL16 ? 2 : 0;
    size_t row = (size_t)width * bpp, rows = (size_t)height - 1;
    if (!bpp || stride_bytes < row || (bpp == 2 && stride_bytes % 2) ||
        (rows && stride_bytes > (SIZE_MAX - row) / rows) ||
        buffer_bytes < rows * stride_bytes + row) return -1;
    for (size_t i = 0; i < n_buffers; i++)
        if (!buffers[i] || (bpp == 2 && (uintptr_t)buffers[i] % _Alignof(uint16_t))) return -1;
    *a = (aegis_capture_adapter_t){context, ops, buffers, n_buffers, buffer_bytes,
                                   stride_bytes, width, height, -1, format, timeout_ns};
    return 0;
}

void aegis_capture_source(aegis_capture_adapter_t *a, aegis_frame_source_t *source)
{
    if (source) *source = (aegis_frame_source_t){a, adapter_acquire, adapter_release};
}

int aegis_capture_close(aegis_capture_adapter_t *a)
{
    if (!a || !a->ops) return -1;
    if (a->held_index >= 0 && adapter_release(a) != 0) return -1;
    memset(a, 0, sizeof(*a));
    a->held_index = -1;
    return 0;
}
