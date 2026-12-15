/* tt_qnx.h: shared by the QNX programs. The /dev/vehicle devctl interface,
 * time and scheduling helpers. */
#ifndef TT_QNX_H
#define TT_QNX_H
#include <devctl.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/procmgr.h>
#include <time.h>
#include <unistd.h>
#include "../src/signals.h"

#define TT_VEHICLE_PATH  "/dev/vehicle"
#define TT_STATS_PATH    "/dev/telltale/stats"

/* Snapshot of every signal, plus when anything last changed. */
struct tt_snapshot {
    struct tt_vehicle v;
    uint64_t last_change_ns;     /* CLOCK_MONOTONIC when a value last changed */
    uint32_t writes;
    uint32_t rejects;
};

/* devctl commands on /dev/vehicle */
#define DCMD_TT_SNAPSHOT   __DIOF(_DCMD_MISC, 0x71, struct tt_snapshot)
#define DCMD_TT_SUBSCRIBE  __DIOT(_DCMD_MISC, 0x72, struct sigevent)

static inline uint64_t tt_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

/* Run the calling thread at a fixed SCHED_FIFO priority. */
static inline int tt_set_prio(int prio)
{
    struct sched_param sp = { .sched_priority = prio };
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
}

/* Who may write vehicle signals: root and this group. Untrusted programs
 * run as TT_UNTRUSTED_UID, outside it. */
#define TT_VEHICLE_GID      77
#define TT_UNTRUSTED_UID    1000
/* The cap must sit below Screen's composition thread (priority 15 on QNX 8.0):
 * at 20, an infotainment spinning every CPU starved composition, and with it
 * telltaled's read-back, for as long as it spun (found by the AI red team,
 * docs/evidence/qnx-redteam.txt). At 10 it can only share the CPU with
 * other priority-10 work. */
#define TT_UNTRUSTED_MAXPRIO 10

/* Limit a process's scheduling priority to 1..maxprio, locked so it cannot
 * be undone (call it as root, on the process itself, before dropping to
 * the untrusted uid), and inherited
 * by every process it spawns: without PROCMGR_AOP_INHERIT_YES a child of the
 * sandboxed infotainment ran at priority 61, above telltaled (red team). */
static inline int tt_sandbox(pid_t pid, int maxprio)
{
    return procmgr_ability(pid,
        PROCMGR_ADN_NONROOT | PROCMGR_AOP_ALLOW | PROCMGR_AOP_SUBRANGE | PROCMGR_AOP_LOCK | PROCMGR_AOP_INHERIT_YES |
            PROCMGR_AID_PRIORITY,
        (uint64_t)1, (uint64_t)maxprio,
        PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AOP_INHERIT_YES | PROCMGR_AID_SETUID,
        PROCMGR_AID_EOL);
}

/* Become uid:uid with no supplementary groups. A root process that only
 * calls setuid() keeps root's group list, group 0 included (red team).
 * supervisor and faultctl call it in the process that is about to run the
 * untrusted code, after tt_sandbox(getpid(), ...). */
static inline int tt_drop_to(uid_t uid)
{
    if (setgroups(0, NULL) != 0) return -1;
    if (setgid((gid_t)uid) != 0) return -1;
    return setuid(uid);
}

#define TT_LOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)

#endif
