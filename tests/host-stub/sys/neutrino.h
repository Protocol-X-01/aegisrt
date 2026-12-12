/*
 * AegisRT host-side stub of the QNX Neutrino IPC API.
 *
 * This is NOT the real QNX header. It exists so the same service source
 * (track-manager, sensor-replay, detector-service, frame-source) compiles and
 * runs on a Linux host, letting us verify the full pipeline end-to-end before
 * the QNX SDP build. Message passing is implemented over Unix domain sockets
 * with a length-prefixed protocol.
 *
 * Only the one-way API the services actually use is provided:
 *   ChannelCreate / NameAttach / MsgReceive   (server side)
 *   ConnectByName / MsgSend / Close           (client side)
 *
 * Build with:  -I tests/host-stub   so  #include <sys/neutrino.h>  resolves here.
 */
#ifndef AEGISRT_HOST_NEUTRINO_H
#define AEGISRT_HOST_NEUTRINO_H

#include <stdint.h>

#define BAD_CID        (-1)
#define BAD_SID        (-1)
#define EBADCH         52      /* returned by MsgReceive for an invalid channel */
#define _NTO_MSG_MAX   0

/* Mirrors the fields the services read: cm.c.msg points at the payload. */
typedef struct {
    struct {
        void    *msg;          /* points to the received payload (stub-owned) */
        int32_t  size;         /* payload size in bytes */
        int32_t  sender;       /* sender socket token (stub) */
    } c;
} conn_msg_t;

int  ChannelCreate(int options);
int  NameAttach(const char *name, int options, int nmsgs, int align,
                int *chid, int where);
int  ConnectByName(const char *name, int options);
int  MsgSend(int sid, const void *msg, int size);
int  MsgReceive(int chid, void *cm, int cm_size, void *msg, int flags);
int  Close(int id);

#endif /* AEGISRT_HOST_NEUTRINO_H */
