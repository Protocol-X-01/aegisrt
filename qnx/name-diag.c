/* name_attach path diagnostic for QNX, round 2: chdir + relative names */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>

int main(void)
{
    if (chdir("/tmp/aegisrt") == -1) {
        printf("chdir /tmp/aegisrt: %s\n", strerror(errno));
        return 1;
    }
    printf("cwd now: /tmp/aegisrt\n");

    int chid = ChannelCreate(0);
    name_attach_t *a = name_attach(NULL, "diag5", 0);
    if (a == NULL)
        printf("attach diag5: FAIL %s\n", strerror(errno));
    else
        printf("attach diag5: OK\n");

    int sid = name_open("diag5", 0);
    if (sid == -1)
        printf("open diag5: FAIL %s\n", strerror(errno));
    else {
        printf("open diag5: OK (sid %d)\n", sid);
        ConnectDetach(sid);
    }

    if (a)
        name_detach(a, 0);
    ChannelDestroy(chid);
    return 0;
}
