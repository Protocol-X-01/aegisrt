/*
 * AegisRT socket IPC transport - implementation. See ipc-socket.h.
 */
#define _POSIX_C_SOURCE 200809L

#include "ipc-socket.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/un.h>

static int send_all(int fd, const void *buf, size_t len)
{
    const char *p = (const char *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, p + off, len - off, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR)
                continue;
            return -1;
        }
        off += (size_t)n;
    }
    return 0;
}

static int recv_all(int fd, void *buf, size_t len)
{
    char *p = (char *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = recv(fd, p + off, len - off, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR)
                continue;
            return (n == 0 && off > 0) ? (int)off : -1;
        }
        off += (size_t)n;
    }
    return (int)off;
}

int ipc_server_start(const char *path)
{
    unlink(path);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    strncpy(a.sun_path, path, sizeof(a.sun_path) - 1);
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0 ||
        listen(fd, 8) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

int ipc_server_accept(int listen_fd)
{
    return accept(listen_fd, NULL, NULL);
}

int ipc_client_connect(const char *path, int retries)
{
    for (int i = 0; i < retries; i++) {
        int fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0)
            return -1;
        struct sockaddr_un a;
        memset(&a, 0, sizeof(a));
        a.sun_family = AF_UNIX;
        strncpy(a.sun_path, path, sizeof(a.sun_path) - 1);
        if (connect(fd, (struct sockaddr *)&a, sizeof(a)) == 0)
            return fd;
        close(fd);
        struct timespec d = { 0, 100 * 1000000 };
        nanosleep(&d, NULL);
    }
    return -1;
}

int ipc_send(int fd, const void *msg, size_t len)
{
    uint32_t hdr = (uint32_t)len;
    if (send_all(fd, &hdr, sizeof(hdr)) < 0)
        return -1;
    if (len > 0 && send_all(fd, msg, len) < 0)
        return -1;
    return 0;
}

int ipc_recv(int fd, void *buf, size_t max_len)
{
    uint32_t hdr;
    if (recv_all(fd, &hdr, sizeof(hdr)) != (int)sizeof(hdr))
        return -1;
    if (hdr > max_len)
        return -1;
    if (hdr == 0)
        return 0;
    return recv_all(fd, buf, hdr);
}
