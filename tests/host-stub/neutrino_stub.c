/*
 * AegisRT host-side Neutrino IPC stub - implementation.
 *
 * Real message passing over Unix domain sockets so the QNX services run on a
 * Linux host. Protocol: each MsgSend writes [uint32 len][payload]; MsgReceive
 * reads the same. A server (NameAttach) listens on a path derived from the
 * channel name; a client (ConnectByName) connects to it.
 *
 * This is test infrastructure, not part of the QNX build.
 */
#define _GNU_SOURCE
#include <sys/neutrino.h>

#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>

#define MAX_CHANNELS 16
#define BUF_SZ       65536
#define STUB_DIR     "/tmp/aegisrt-stub"

static int  g_listen[MAX_CHANNELS];
static int  g_active[MAX_CHANNELS];
static char g_buf[MAX_CHANNELS][BUF_SZ];
static int  g_nch = 0;
static int  g_next_chid = 1;

static void ensure_dir(void)
{
    if (mkdir(STUB_DIR, 0755) != 0 && errno != EEXIST)
        perror("mkdir " STUB_DIR);
}

/* /dev/aegisrt/track -> /tmp/aegisrt-stub/dev.aegisrt.track */
static char *path_for(const char *name)
{
    static char path[256];
    const char *n = name;
    while (*n == '/') n++;
    snprintf(path, sizeof(path), STUB_DIR "/%s", n);
    for (char *p = path; *p; p++)
        if (*p == '/') *p = '.';
    return path;
}

static void copy_sun_path(struct sockaddr_un *sa, const char *path)
{
    size_t n = strlen(path);
    if (n >= sizeof(sa->sun_path))
        n = sizeof(sa->sun_path) - 1;
    memcpy(sa->sun_path, path, n);
    sa->sun_path[n] = '\0';
}

int ChannelCreate(int options)
{
    (void)options;
    if (g_next_chid - 1 >= MAX_CHANNELS)
        return BAD_CID;
    int chid = g_next_chid++;
    g_listen[chid - 1] = -1;
    g_active[chid - 1] = -1;
    if (chid > g_nch) g_nch = chid;
    return chid;
}

int NameAttach(const char *name, int options, int nmsgs, int align,
               int *chid, int where)
{
    (void)options; (void)nmsgs; (void)align; (void)where;
    int c = *chid;
    if (c < 1 || c > g_nch)
        return -1;
    ensure_dir();
    char *path = path_for(name);
    unlink(path);
    int ls = socket(AF_UNIX, SOCK_STREAM, 0);
    if (ls < 0) { perror("socket"); return -1; }
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    copy_sun_path(&sa, path);
    if (bind(ls, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        perror("bind"); close(ls); return -1;
    }
    if (listen(ls, 8) != 0) { perror("listen"); close(ls); return -1; }
    g_listen[c - 1] = ls;
    return 0;
}

int ConnectByName(const char *name, int options)
{
    (void)options;
    char *path = path_for(name);
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0) { errno = ECONNREFUSED; return BAD_SID; }
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    copy_sun_path(&sa, path);
    if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        close(s);
        errno = ECONNREFUSED;
        return BAD_SID;
    }
    return s;
}

int MsgSend(int sid, const void *msg, int size)
{
    uint32_t len = (uint32_t)size;
    if (write(sid, &len, sizeof(len)) != (ssize_t)sizeof(len))
        return -1;
    if (write(sid, msg, size) != size)
        return -1;
    return size;
}

int MsgReceive(int chid, void *cm, int cm_size, void *msg, int flags)
{
    (void)cm_size; (void)msg; (void)flags;
    if (chid < 1 || chid > g_nch || g_listen[chid - 1] < 0)
        return EBADCH;
    int *active = &g_active[chid - 1];
    for (;;) {
        if (*active < 0) {
            int c = accept(g_listen[chid - 1], NULL, NULL);
            if (c < 0) {
                if (errno == EINTR) continue;
                return -1;
            }
            *active = c;
        }
        uint32_t len = 0;
        ssize_t r = read(*active, &len, sizeof(len));
        if (r == 0) { close(*active); *active = -1; continue; } /* client gone */
        if (r < 0)  { if (errno == EINTR) continue; close(*active); *active = -1; continue; }
        if (len > BUF_SZ) { close(*active); *active = -1; continue; }
        size_t got = 0;
        while (got < len) {
            ssize_t rr = read(*active, g_buf[chid - 1] + got, len - got);
            if (rr <= 0) { close(*active); *active = -1; break; }
            got += (size_t)rr;
        }
        if (got < len)
            continue;
        conn_msg_t *out = (conn_msg_t *)cm;
        out->c.msg = g_buf[chid - 1];
        out->c.size = (int32_t)len;
        out->c.sender = *active;
        return (int)len;
    }
}

int Close(int id)
{
    if (id > 0)
        close(id);
    return 0;
}
