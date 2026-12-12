/* Two-process IPC diagnostic: server attaches "iptest", client opens + sends.
 * Usage: name-ipc server | name-ipc client
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>

int main(int argc, char **argv)
{
    if (chdir("/tmp/aegisrt") == -1) {
        fprintf(stderr, "chdir: %s\n", strerror(errno));
        return 1;
    }
    if (argc > 1 && strcmp(argv[1], "server") == 0) {
        int chid = ChannelCreate(0);
        if (chid == -1) { perror("ChannelCreate"); return 1; }
        name_attach_t *a = name_attach(NULL, "iptest", 0);
        if (!a) { fprintf(stderr, "attach: %s\n", strerror(errno)); return 1; }
        printf("server: attached, waiting\n");
        fflush(stdout);
        char buf[128];
        int rcvid = MsgReceive(chid, buf, sizeof(buf), NULL);
        if (rcvid == -1) {
            fprintf(stderr, "server: MsgReceive: %s\n", strerror(errno));
            return 1;
        }
        printf("server: got %d bytes from client, replying\n", rcvid);
        fflush(stdout);
        MsgReply(rcvid, 0, "hi", 2);
        name_detach(a, 0);
        ChannelDestroy(chid);
        printf("server: done\n");
        return 0;
    } else {
        int tries = 0;
        int sid = -1;
        while (sid == -1 && tries++ < 50) {
            sid = name_open("iptest", 0);
            if (sid == -1) usleep(100000);
        }
        if (sid == -1) {
            fprintf(stderr, "client: name_open: %s\n", strerror(errno));
            return 1;
        }
        printf("client: connected (sid %d), sending\n", sid);
        fflush(stdout);
        char msg[] = "hello-from-client";
        char reply[32];
        int n = MsgSend(sid, msg, sizeof(msg), reply, sizeof(reply));
        if (n == -1) {
            fprintf(stderr, "client: MsgSend: %s\n", strerror(errno));
            return 1;
        }
        printf("client: reply (%d bytes): %.*s\n", n, n, reply);
        ConnectDetach(sid);
        return 0;
    }
}
