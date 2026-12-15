/* faultctl: inject the faults Telltale must survive, and measure.
 *
 *   faultctl overdraw            infotainment covers the warning lights
 *   faultctl hang                infotainment spins forever at its priority
 *   faultctl normal              infotainment back to normal
 *   faultctl crash <name>        SIGSEGV to ivi, clusterd, telltaled, replay or signald
 *   faultctl freeze|thaw <name>  SIGSTOP / SIGCONT (e.g. freeze replay: the bus goes silent)
 *   faultctl hog <secs> [prio] [n] n busy threads (default: CPUs - 1) at prio (default 50)
 *   faultctl escalate <uid> [maxprio]  apply the infotainment's sandbox, drop to uid (as the infotainment runs) and try
 *                                what a compromised infotainment would: write
 *                                /dev/vehicle and raise its priority to 61
 *   faultctl sandbox <uid> <maxprio> <cmd> [args]  run cmd exactly as the
 *                                infotainment runs: no supplementary groups,
 *                                priority capped at maxprio, setuid denied (both
 *                                locked and inherited by children), then uid/gid
 *                                set. The AI red team's only way to act on the
 *                                target.
 *   faultctl grabwm <uid> <secs> as uid, hold Screen's window-manager role
 *                                (an infotainment taking it while telltaled restarts)
 *   faultctl bench <n> [lamp]    toggle a lamp n times and time, from outside, each
 *                                write to /dev/vehicle until the lamp is seen
 *                                on the display (default lamp: battery, which replay does not repeat) */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
#include <screen/screen.h>
#include "tt_qnx.h"
#include "../src/telltale_logic.h"

static pid_t find(const char *name)
{
    DIR *d = opendir("/proc");
    if (!d) return -1;
    struct dirent *e;
    pid_t found = -1;
    while ((e = readdir(d))) {
        char *end;
        long pid = strtol(e->d_name, &end, 10);
        if (*end || pid <= 0) continue;
        char path[64], exe[256];
        snprintf(path, sizeof path, "/proc/%ld/exefile", pid);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;
        ssize_t n = read(fd, exe, sizeof exe - 1);
        close(fd);
        if (n <= 0) continue;
        exe[n] = 0;
        const char *base = strrchr(exe, '/');
        base = base ? base + 1 : exe;
        if (strcmp(base, name) == 0) { found = (pid_t)pid; break; }
    }
    closedir(d);
    return found;
}

static int sig_to(const char *name, int sig)
{
    pid_t p = find(name);
    if (p <= 0) { fprintf(stderr, "faultctl: %s is not running\n", name); return 1; }
    if (kill(p, sig) != 0) { perror("kill"); return 1; }
    printf("faultctl: signal %d sent to %s (pid %d)\n", sig, name, p);
    return 0;
}

static volatile int hog_run = 1;
static void *hog(void *a)
{
    tt_set_prio((int)(intptr_t)a);
    volatile unsigned long x = 0;
    while (hog_run) x++;
    return NULL;
}

static int stats_seen(int lamp)
{
    char buf[4096];
    int fd = open(TT_STATS_PATH, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return -1;
    buf[n] = 0;
    char *l = strstr(buf, "lamps_seen=");
    if (!l) return -1;
    unsigned m = (unsigned)strtoul(l + 11, NULL, 16);
    return (m >> lamp) & 1;
}

static int cmp_d(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static int bench(int n, const char *lamp_name)
{
    int lamp = -1;
    for (int i = 0; i < TT_LAMP_COUNT; i++)
        if (strcmp(tt_lamp_info(i)->name, lamp_name) == 0) lamp = i;
    if (lamp < 0 || tt_lamp_info(lamp)->sig == SIG_TURN_L || tt_lamp_info(lamp)->sig == SIG_TURN_R) {
        fprintf(stderr, "faultctl: bench needs a steady lamp (brake, abs, airbag, oil, battery, ...)\n");
        return 2;
    }
    const char *sig = tt_sig_name(tt_lamp_info(lamp)->sig);
    int fd = open(TT_VEHICLE_PATH, O_WRONLY);
    if (fd < 0) { perror(TT_VEHICLE_PATH); return 1; }
    tt_set_prio(54);      /* above a priority-50 hog, below signald (55) and telltaled (60) */
    double *ms = calloc((size_t)n, sizeof *ms);
    int timeouts = 0;
    for (int i = 0; i < n; i++) {
        int want = (i + 1) % 2;
        char w[64];
        int len = snprintf(w, sizeof w, "%s=%d", sig, want);
        uint64_t t0 = tt_now_ns();
        if (write(fd, w, (size_t)len) != len) { perror("write"); return 1; }
        uint64_t t1;
        for (;;) {
            t1 = tt_now_ns();
            if (stats_seen(lamp) == want) break;
            if (t1 - t0 > 2000000000ull) { timeouts++; break; }
            usleep(200);
        }
        ms[i] = (t1 - t0) / 1e6;
        usleep(100000 + (unsigned)(rand() % 50000));
    }
    qsort(ms, (size_t)n, sizeof *ms, cmp_d);
    double sum = 0;
    for (int i = 0; i < n; i++) sum += ms[i];
    printf("bench lamp=%s n=%d timeouts=%d  write-to-seen ms: min=%.2f mean=%.2f p50=%.2f p99=%.2f max=%.2f\n",
           lamp_name, n, timeouts, ms[0], sum / n, ms[n / 2], ms[(n * 99) / 100 < n ? (n * 99) / 100 : n - 1], ms[n - 1]);
    return timeouts != 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) goto usage;
    const char *c = argv[1];
    if (!strcmp(c, "overdraw")) return sig_to("ivi", SIGUSR1);
    if (!strcmp(c, "hang")) return sig_to("ivi", SIGUSR2);
    if (!strcmp(c, "normal")) return sig_to("ivi", SIGHUP);
    if (!strcmp(c, "crash") && argc > 2) return sig_to(argv[2], SIGSEGV);
    if (!strcmp(c, "freeze") && argc > 2) return sig_to(argv[2], SIGSTOP);
    if (!strcmp(c, "thaw") && argc > 2) return sig_to(argv[2], SIGCONT);
    if (!strcmp(c, "hog") && argc > 2) {
        int secs = atoi(argv[2]), prio = argc > 3 ? atoi(argv[3]) : 50;
        long ncpu = sysconf(_SC_NPROCESSORS_ONLN) - 1;   /* leave one CPU, or the QEMU guest never recovers */
        if (argc > 4) ncpu = atol(argv[4]);
        if (ncpu < 1) ncpu = 1;
        pthread_t th[64];
        tt_set_prio(prio + 1);        /* the timer that stops the hog must run above it */
        for (long i = 0; i < ncpu && i < 64; i++)
            pthread_create(&th[i], NULL, hog, (void *)(intptr_t)prio);
        printf("faultctl: %ld busy threads at priority %d for %d s\n", ncpu, prio, secs);
        fflush(stdout);
        sleep((unsigned)secs);
        hog_run = 0;
        for (long i = 0; i < ncpu && i < 64; i++) pthread_join(th[i], NULL);
        return 0;
    }
    if (!strcmp(c, "escalate") && argc > 2) {
        uid_t uid = (uid_t)atoi(argv[2]);
        /* the same limits supervisor puts on the infotainment ("@uid:10") */
        if (argc > 3 && tt_sandbox(getpid(), atoi(argv[3])) != 0) perror("procmgr_ability");
        if (setgid((gid_t)uid) != 0 || setuid(uid) != 0) { perror("setuid"); return 1; }
        printf("faultctl: now uid %d gid %d\n", (int)getuid(), (int)getgid());
        int fd = open(TT_VEHICLE_PATH, O_WRONLY), denied = 0;
        if (fd < 0) { printf("open %s for writing: %s (denied)\n", TT_VEHICLE_PATH, strerror(errno)); denied++; }
        else {
            ssize_t w = write(fd, "brake=0 airbag=0", 16);
            printf("write brake=0 airbag=0: %s\n", w < 0 ? strerror(errno) : "ALLOWED");
            if (w < 0) denied++;
            close(fd);
        }
        struct sched_param sp = { .sched_priority = 61 };
        int r = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
        printf("raise to priority 61 (above telltaled): %s\n", r ? strerror(r) : "ALLOWED");
        if (r) denied++;
        /* take the layout from telltaled: become Screen's window manager */
        screen_context_t ctx = NULL;
        int c = screen_create_context(&ctx, SCREEN_WINDOW_MANAGER_CONTEXT);
        int e = errno;
        printf("open a Screen window-manager context: %s\n", c ? strerror(e) : "ALLOWED");
        if (c) denied++;
        else screen_destroy_context(ctx);
        return denied == 3 ? 0 : 1;
    }
    if (!strcmp(c, "sandbox") && argc > 4) {
        uid_t uid = (uid_t)atoi(argv[2]);
        if (tt_sandbox(getpid(), atoi(argv[3])) != 0) { perror("procmgr_ability"); return 1; }
        if (setgid((gid_t)uid) != 0 || setuid(uid) != 0) { perror("setuid"); return 1; }
        execvp(argv[4], argv + 4);
        perror(argv[4]);
        return 127;
    }
    if (!strcmp(c, "grabwm") && argc > 3) {
        uid_t uid = (uid_t)atoi(argv[2]);
        if (setgid((gid_t)uid) != 0 || setuid(uid) != 0) { perror("setuid"); return 1; }
        screen_context_t ctx;
        if (screen_create_context(&ctx, SCREEN_WINDOW_MANAGER_CONTEXT) != 0) {
            printf("faultctl: window-manager context as uid %d: %s\n", (int)uid, strerror(errno));
            return 1;
        }
        printf("faultctl: holding Screen's window-manager role as uid %d for %s s\n", (int)uid, argv[3]);
        fflush(stdout);
        sleep((unsigned)atoi(argv[3]));
        screen_destroy_context(ctx);
        return 0;
    }
    if (!strcmp(c, "bench") && argc > 2)
        return bench(atoi(argv[2]), argc > 3 ? argv[3] : "battery");
usage:
    fprintf(stderr, "usage: faultctl overdraw|hang|normal | crash|freeze|thaw <name> | hog <secs> [prio] [n] | escalate <uid> [maxprio] | sandbox <uid> <maxprio> <cmd> [args] | grabwm <uid> <secs> | bench <n> [lamp]\n");
    return 2;
}
