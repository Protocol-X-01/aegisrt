/* Adapter for an already-configured video capture context and its buffers. */
#ifndef AEGIS_CAPTURE_ADAPTER_H
#define AEGIS_CAPTURE_ADAPTER_H

#include "frame-source.h"

typedef struct {
    int (*get)(void *capture_context, uint64_t timeout_ns);
    int (*release)(void *capture_context, unsigned index);
    uint64_t (*now)(void); /* nonzero monotonic nanoseconds */
} aegis_capture_ops_t;

typedef struct {
    void *capture_context;
    const aegis_capture_ops_t *ops;
    void *const *buffers;
    size_t n_buffers, bytes_per_buffer, stride_bytes;
    int width, height, held_index;
    aegis_frame_format_t format;
    uint64_t timeout_ns;
} aegis_capture_adapter_t;

/* The caller sets up and owns the capture context and buffers, including format,
 * dimensions, memory and driver lifetime. Thermal format MUST only be selected
 * for genuine raw, increasing-with-temperature uint16 samples. */
int aegis_capture_attach(aegis_capture_adapter_t *adapter,
                         void *context, const aegis_capture_ops_t *ops,
                         void *const *buffers, size_t n_buffers, size_t buffer_bytes,
                         int width, int height, size_t stride_bytes,
                         aegis_frame_format_t format, uint64_t timeout_ns);
void aegis_capture_source(aegis_capture_adapter_t *adapter, aegis_frame_source_t *source);
/* Release a still-held frame before destroying the caller-owned context. */
int aegis_capture_close(aegis_capture_adapter_t *adapter);

#endif
