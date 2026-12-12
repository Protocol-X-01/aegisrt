/*
 * AegisRT socket IPC transport.
 *
 * The QNX 8.0 image on this host does not route Neutrino name/channel
 * messages between processes (channel IDs are process-local; name_open
 * returns a sid that never reaches the server's channel). POSIX
 * Unix-domain sockets do work cross-process, so this module provides the
 * transport. The message schemas (ipc_msg_t, frame_msg_t) are unchanged -
 * only the wire changes from MsgSend/MsgReceive to framed socket I/O.
 *
 * Framing: each message is [uint32_t payload_len][payload]. Host byte
 * order (both ends are the same QNX x86_64 build).
 */
#ifndef AEGISRT_IPC_SOCKET_H
#define AEGISRT_IPC_SOCKET_H

#include <stddef.h>

/* Start a listening server at `path` (a Unix socket path). Returns the
 * listening fd, or -1. Any stale socket file at `path` is removed first. */
int ipc_server_start(const char *path);

/* Accept one client connection (blocking). Returns the client fd or -1. */
int ipc_server_accept(int listen_fd);

/* Connect a client to `path`, retrying for up to `retries` x 100ms.
 * Returns the connected fd or -1. */
int ipc_client_connect(const char *path, int retries);

/* Send one framed message. Returns 0 on success, -1 on error/close. */
int ipc_send(int fd, const void *msg, size_t len);

/* Receive one framed message into buf (capacity max_len).
 * Returns payload bytes read (>0), 0 on clean close, -1 on error. */
int ipc_recv(int fd, void *buf, size_t max_len);

#endif /* AEGISRT_IPC_SOCKET_H */
