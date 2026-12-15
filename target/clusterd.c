/* clusterd: the instrument cluster (speed, rpm, gear), middle layer.
 * Redraws on every signal change and at 10 Hz for its status line, which
 * shows the warning-light check from /dev/telltale/stats.
 *
 *   clusterd [-p prio]      default priority 30 */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include "tt_qnx.h"
#include "scr.h"

#define PULSE_SIGNAL (_PULSE_CODE_MINAVAIL + 1)

/* the warning-light check figures, from /dev/telltale/stats */
static void read_status(struct tt_cluster_view *v)
{
    char buf[4096];
    int fd = open(TT_STATS_PATH, O_RDONLY);
    if (fd < 0) return;                       /* v->stats stays 0: no checker */
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return;
    buf[n] = 0;
    char *l;
    snprintf(v->state, sizeof v->state, "?");
    if ((l = strstr(buf, "state="))) sscanf(l, "state=%23[^\n]", v->state);
    if ((l = strstr(buf, "verified="))) sscanf(l, "verified=%llu", &v->verified);
    if ((l = strstr(buf, "frames="))) sscanf(l, "frames=%llu", &v->frames);
    if ((l = strstr(buf, "demotions="))) sscanf(l, "demotions=%llu", &v->blocked);
    if ((l = strstr(buf, "latency_us_p99="))) sscanf(l, "latency_us_p99=%u", &v->p99_us);
    v->stats = 1;
}

int main(int argc, char **argv)
{
    int prio = 30, c;
    while ((c = getopt(argc, argv, "p:")) != -1)
        if (c == 'p') prio = atoi(optarg);
    if (tt_set_prio(prio) != 0) TT_LOG("clusterd: could not set priority %d", prio);

    struct scr s;
    SCK(screen_create_context(&s.ctx, SCREEN_APPLICATION_CONTEXT));
    int dw, dh;
    scr_display_size(s.ctx, &dw, &dh);
    struct tt_layout L;
    tt_layout(dw, dh, &L);
    scr_open(&s, "cluster", L.clus_x, L.clus_y, L.clus_w, L.clus_h, 500);

    int chid = ChannelCreate(_NTO_CHF_PRIVATE);
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    int fd;
    while ((fd = open(TT_VEHICLE_PATH, O_RDWR)) < 0) usleep(100000);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, prio, PULSE_SIGNAL, 0);
    MsgRegisterEvent(&ev, fd);
    devctl(fd, DCMD_TT_SUBSCRIBE, &ev, sizeof ev, NULL);
    TT_LOG("clusterd: %dx%d at (%d,%d), priority %d", L.clus_w, L.clus_h, L.clus_x, L.clus_y, prio);

    unsigned frame = 0;
    for (;;) {
        struct tt_snapshot snap;
        if (devctl(fd, DCMD_TT_SNAPSHOT, &snap, sizeof snap, NULL) != EOK) {
            close(fd);
            while ((fd = open(TT_VEHICLE_PATH, O_RDWR)) < 0) usleep(100000);
            MsgRegisterEvent(&ev, fd);
            devctl(fd, DCMD_TT_SUBSCRIBE, &ev, sizeof ev, NULL);
            continue;
        }
        struct tt_cluster_view v;
        memset(&v, 0, sizeof v);
        v.speed = snap.v.s[SIG_SPEED].value;
        v.rpm = snap.v.s[SIG_RPM].value;
        v.gear = (int)snap.v.s[SIG_GEAR].value;
        v.ignition = snap.v.s[SIG_IGNITION].value >= 1;
        v.frame = frame++;
        read_status(&v);
        screen_buffer_t b;
        struct tt_buf tb = scr_buffer(&s, &b);
        tt_cluster_render(&tb, &v);
        scr_post(&s, b);

        uint64_t wait = 100000000ull;
        struct _pulse p;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &wait, NULL);
        MsgReceivePulse(chid, &p, sizeof p, NULL);
    }
}
