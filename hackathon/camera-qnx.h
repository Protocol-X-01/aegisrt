#ifndef AEGIS_CAMERA_QNX_H
#define AEGIS_CAMERA_QNX_H

#include "capture-adapter.h"
#include <vcapture/capture.h>

/* Bind an already-enabled QNX Video Capture context and its configured buffers.
 * Context setup, format negotiation, sensor provenance, and ownership remain
 * platform-specific responsibilities of the board integration. */
int aegis_camera_qnx_attach(aegis_capture_adapter_t *adapter,
                            capture_context_t context, void *const *buffers,
                            size_t n_buffers, size_t buffer_bytes, int width, int height,
                            size_t stride_bytes, aegis_frame_format_t format,
                            uint64_t timeout_ns);

#endif
