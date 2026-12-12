/*
 * AegisRT health-supervisor (Milestone 1)
 *
 * Owns the sensor-replay worker: spawns it, waits, and restarts it on any
 * exit (clean or by signal), logging detection and recovery timing. The
 * track-manager is started separately and is deliberately NOT managed here,
 * so the demo shows the service surviving worker churn with zero platform
 * reboots.
 *
 * Usage: supervisor [path-to-worker]
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <unistd.h>
#include <time.h>
#include <sys/wait.h>

static int64_t now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int main(int argc, char **argv)
{
    const char *worker = (argc > 1) ? argv[1] : "./sensor-replay";
    int restarts = 0;

    printf("[supervisor] managing worker '%s' (pid %d)\n", worker, getpid());
    fflush(stdout);

    for (;;) {
        int64_t t0 = now_ns();
        pid_t pid = fork();
        if (pid < 0) {
            perror("[supervisor] fork");
            struct timespec d = {0, 500 * 1000000L};
            nanosleep(&d, NULL);
            continue;
        }
        if (pid == 0) {
            /* child: become the worker */
            execl(worker, worker, (char *)NULL);
            perror("[supervisor] execl");
            _exit(127);
        }

        int status = 0;
        waitpid(pid, &status, 0);
        int64_t up_ms = (now_ns() - t0) / 1000000;

        if (WIFEXITED(status))
            printf("[supervisor] worker pid=%d exited status=%d after %lld ms; "
                   "restart #%d in 200 ms\n",
                   pid, WEXITSTATUS(status), (long long)up_ms, restarts);
        else if (WIFSIGNALED(status))
            printf("[supervisor] worker pid=%d killed by signal %d after %lld ms; "
                   "restart #%d in 200 ms\n",
                   pid, WTERMSIG(status), (long long)up_ms, restarts);
        fflush(stdout);

        restarts++;
        struct timespec d = {0, 200 * 1000000L};
        nanosleep(&d, NULL);
    }
    return 0;
}
