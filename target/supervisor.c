/* supervisor: starts the cockpit programs and restarts any that die.
 *
 *   supervisor [-p prio] [-l log] -f programs.conf
 *
 * programs.conf: one program per line, "name command args...". Lines starting
 * with # are comments. Programs start in file order. When one exits for any
 * reason, it is started again at once; the log gets one line per event with
 * the time from noticing the death to the new process running. */
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include "tt_qnx.h"

#define MAXP 16
#define MAXA 16

extern char **environ;

static struct prog {
    char name[32];
    char *argv[MAXA + 1];
    pid_t pid;
    unsigned restarts;
    int uid, maxprio;                /* "@uid:maxprio": run untrusted */
    uint64_t started_ns;
} progs[MAXP];
static int nprogs;
static FILE *logf;

static void logline(const char *fmt, ...)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm;
    gmtime_r(&ts.tv_sec, &tm);
    char tbuf[32];
    strftime(tbuf, sizeof tbuf, "%H:%M:%S", &tm);
    va_list ap;
    va_start(ap, fmt);
    fprintf(logf, "%s.%03ld ", tbuf, ts.tv_nsec / 1000000);
    vfprintf(logf, fmt, ap);
    fputc('\n', logf);
    fflush(logf);
    va_end(ap);
}

static pid_t start(struct prog *p)
{
    pid_t pid;
    char out[64];
    snprintf(out, sizeof out, "/tmp/%s.log", p->name);
    if (p->uid > 0) {
        /* Untrusted: drop privileges in the child before exec, so the program
         * never runs unconfined. posix_spawn + procmgr_ability on the new pid
         * left a short window, and setgroupspid() on another uid's process
         * fails with EPERM, so a spawned child kept root's group 0. */
        int lfd = open(out, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (lfd >= 0) fchown(lfd, (uid_t)p->uid, (gid_t)p->uid);
        pid = fork();
        if (pid == 0) {
            int nfd = open("/dev/null", O_RDONLY);
            if (nfd >= 0 && nfd != 0) { dup2(nfd, 0); close(nfd); }
            if (lfd >= 0) { dup2(lfd, 1); dup2(lfd, 2); if (lfd > 2) close(lfd); }
            tt_set_prio(p->maxprio);
            if (tt_sandbox(getpid(), p->maxprio) != 0 || tt_drop_to((uid_t)p->uid) != 0) {
                perror("supervisor: sandbox");
                _exit(126);              /* fail closed: never run it unconfined */
            }
            execv(p->argv[0], p->argv);
            perror(p->argv[0]);
            _exit(127);
        }
        if (lfd >= 0) close(lfd);
        if (pid < 0) {
            logline("%s: could not start %s: %s", p->name, p->argv[0], strerror(errno));
            return -1;
        }
        p->pid = pid;
        p->started_ns = tt_now_ns();
        return pid;
    }
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, out, O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    int r = posix_spawn(&pid, p->argv[0], &fa, NULL, p->argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    if (r != 0) {
        logline("%s: could not start %s: %s", p->name, p->argv[0], strerror(r));
        return -1;
    }
    p->pid = pid;
    p->started_ns = tt_now_ns();
    return pid;
}

static int load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return -1; }
    char line[512];
    while (fgets(line, sizeof line, f) && nprogs < MAXP) {
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (*s == '#' || *s == '\n' || !*s) continue;
        struct prog *p = &progs[nprogs];
        char *tok = strtok(s, " \t\n");
        snprintf(p->name, sizeof p->name, "%s", tok);
        int a = 0;
        p->uid = p->maxprio = 0;
        char *rest = strtok(NULL, " \t\n");
        if (rest && rest[0] == '@') sscanf(rest + 1, "%d:%d", &p->uid, &p->maxprio);
        else if (rest) p->argv[a++] = strdup(rest);
        if (p->uid > 0 && p->maxprio <= 0) p->maxprio = TT_UNTRUSTED_MAXPRIO;
        while ((tok = strtok(NULL, " \t\n")) && a < MAXA)
            p->argv[a++] = strdup(tok);
        p->argv[a] = NULL;
        if (a) nprogs++;
    }
    fclose(f);
    return nprogs;
}

int main(int argc, char **argv)
{
    int prio = 50, c;
    const char *conf = NULL, *logpath = NULL;
    while ((c = getopt(argc, argv, "p:f:l:")) != -1) {
        if (c == 'p') prio = atoi(optarg);
        else if (c == 'f') conf = optarg;
        else if (c == 'l') logpath = optarg;
    }
    if (!conf) { fprintf(stderr, "usage: supervisor [-p prio] [-l log] -f programs.conf\n"); return 2; }
    logf = logpath ? fopen(logpath, "a") : stderr;
    if (!logf) logf = stderr;
    /* the untrusted program must not inherit a writable fd to this log and
     * forge restart lines in it (found re-testing the sandbox, finding D) */
    else if (logf != stderr) fcntl(fileno(logf), F_SETFD, FD_CLOEXEC);
    if (tt_set_prio(prio) != 0) logline("supervisor: could not set priority %d", prio);
    if (load(conf) <= 0) return 1;
    for (int i = 0; i < nprogs; i++) {
        if (start(&progs[i]) > 0)
            logline("%s: started, pid %d", progs[i].name, progs[i].pid);
        usleep(200000);      /* let each one attach before the next starts */
    }
    for (;;) {
        int status;
        pid_t pid = waitpid(-1, &status, 0);
        if (pid < 0) {
            if (errno == EINTR) continue;
            sleep(1);
            continue;
        }
        uint64_t t0 = tt_now_ns();
        for (int i = 0; i < nprogs; i++) {
            struct prog *p = &progs[i];
            if (p->pid != pid) continue;
            char why[48];
            if (WIFSIGNALED(status))
                snprintf(why, sizeof why, "killed by signal %d", WTERMSIG(status));
            else
                snprintf(why, sizeof why, "exited with status %d", WEXITSTATUS(status));
            p->pid = 0;
            /* one that dies within a second of starting is failing to start:
             * do not spin, try again in half a second */
            if (t0 - p->started_ns < 1000000000ull) {
                logline("%s: %s within 1 s of starting; retrying in 0.5 s", p->name, why);
                usleep(500000);
            }
            if (start(p) > 0) {
                p->restarts++;
                logline("%s: %s; restarted as pid %d in %llu us (restart %u)", p->name, why, p->pid,
                        (unsigned long long)((tt_now_ns() - t0) / 1000), p->restarts);
            } else {
                sleep(1);
            }
        }
    }
}
