/* replay: plays a recorded drive into /dev/vehicle in real time, in a loop.
 *
 *   replay [-p prio] [-1] drive.txt
 *
 * drive.txt: one step per line, "<time_ms> name=value name=value ...", with
 * times rising from 0. As a real vehicle bus does, replay also repeats the
 * current state of the safety signals every 100 ms, so that silence (replay
 * stopped or hung) is visible to the warning lights. -1 plays once. */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include "tt_qnx.h"

#define MAXSTEPS 4096

static struct step { uint32_t t_ms; char *text; } steps[MAXSTEPS];
static int nsteps;

static int load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return -1; }
    char line[512];
    while (fgets(line, sizeof line, f) && nsteps < MAXSTEPS) {
        char *s = line;
        if (*s == '#' || *s == '\n') continue;
        char *end;
        unsigned long t = strtoul(s, &end, 10);
        if (end == s) continue;
        steps[nsteps].t_ms = (uint32_t)t;
        steps[nsteps].text = strdup(end);
        nsteps++;
    }
    fclose(f);
    return nsteps;
}

static void sleep_until(uint64_t t)
{
    struct timespec ts = { (time_t)(t / 1000000000ull), (long)(t % 1000000000ull) };
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) { }
}

int main(int argc, char **argv)
{
    int prio = 40, once = 0, c;
    while ((c = getopt(argc, argv, "p:1")) != -1) {
        if (c == 'p') prio = atoi(optarg);
        else if (c == '1') once = 1;
    }
    if (optind >= argc) { fprintf(stderr, "usage: replay [-p prio] [-1] drive.txt\n"); return 2; }
    if (load(argv[optind]) <= 0) return 1;
    if (tt_set_prio(prio) != 0) TT_LOG("replay: could not set priority %d", prio);
    int fd;
    while ((fd = open(TT_VEHICLE_PATH, O_WRONLY)) < 0) usleep(100000);
    TT_LOG("replay: %d steps from %s, priority %d", nsteps, argv[optind], prio);

    struct tt_vehicle mirror;          /* what we last sent, for the heartbeat */
    memset(&mirror, 0, sizeof mirror);
    static const int safety[] = { SIG_BRAKE, SIG_ABS, SIG_AIRBAG, SIG_OIL };
    do {
        uint64_t t0 = tt_now_ns(), next_beat = t0;
        for (int i = 0; i < nsteps; i++) {
            uint64_t due = t0 + (uint64_t)steps[i].t_ms * 1000000ull;
            while (next_beat < due) {           /* heartbeats until this step */
                sleep_until(next_beat);
                char hb[128];
                size_t n = 0;
                for (unsigned k = 0; k < sizeof safety / sizeof safety[0]; k++)
                    n += (size_t)snprintf(hb + n, sizeof hb - n, "%s=%g ", tt_sig_name(safety[k]),
                                          mirror.s[safety[k]].value);
                if (write(fd, hb, n) < 0) TT_LOG("replay: heartbeat write: %s", strerror(errno));
                next_beat += 100000000ull;
            }
            sleep_until(due);
            size_t len = strlen(steps[i].text);
            if (write(fd, steps[i].text, len) < 0)
                TT_LOG("replay: step %d rejected: %s", i, strerror(errno));
            int ch; char err[96];
            tt_apply(&mirror, steps[i].text, len, 1, &ch, err, sizeof err);
        }
    } while (!once);
    return 0;
}
