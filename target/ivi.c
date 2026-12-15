/* ivi: the infotainment screen (map and media), bottom layer, untrusted.
 * Animates at 30 frames a second. It carries the faults Telltale must survive:
 *
 *   SIGUSR1   overdraw: put itself on top of every window and paint an
 *             advert over the warning lights; it keeps pushing itself back on
 *             top every frame, as a buggy or hostile app would
 *   SIGUSR2   hang: stop drawing and spin forever at its own priority
 *   SIGHUP    back to normal
 *
 *   ivi [-p prio]       default priority 10 */
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
#include "tt_qnx.h"
#include "scr.h"

static volatile sig_atomic_t mode = IVI_NORMAL;
static volatile sig_atomic_t hang;

static void on_sig(int sig)
{
    if (sig == SIGUSR1) mode = IVI_OVERDRAW;
    else if (sig == SIGUSR2) hang = 1;
    else if (sig == SIGHUP) { mode = IVI_NORMAL; hang = 0; }
}

int main(int argc, char **argv)
{
    int prio = 10, c;
    while ((c = getopt(argc, argv, "p:")) != -1)
        if (c == 'p') prio = atoi(optarg);
    if (tt_set_prio(prio) != 0) TT_LOG("ivi: could not set priority %d", prio);
    signal(SIGUSR1, on_sig);
    signal(SIGUSR2, on_sig);
    signal(SIGHUP, on_sig);

    struct scr s;
    SCK(screen_create_context(&s.ctx, SCREEN_APPLICATION_CONTEXT));
    int dw, dh;
    scr_display_size(s.ctx, &dw, &dh);
    scr_open(&s, "infotainment", 0, 0, dw, dh, 10);
    TT_LOG("ivi: %dx%d, priority %d (SIGUSR1 overdraw, SIGUSR2 hang, SIGHUP normal)", dw, dh, prio);

    unsigned frame = 0;
    for (;;) {
        if (hang) {
            TT_LOG("ivi: hanging (busy loop at priority %d)", prio);
            while (hang) { }
            TT_LOG("ivi: resumed");
        }
        if (mode == IVI_OVERDRAW && s.z != 2000) {
            TT_LOG("ivi: putting itself on top (z=2000)");
            scr_set_z(&s, 2000);
        }
        if (mode == IVI_OVERDRAW) {
            int z = 0;
            screen_get_window_property_iv(s.win, SCREEN_PROPERTY_ZORDER, &z);
            if (z != 2000) scr_set_z(&s, 2000);       /* keep pushing back on top */
        } else if (s.z != 10) {
            scr_set_z(&s, 10);
        }
        screen_buffer_t b;
        struct tt_buf tb = scr_buffer(&s, &b);
        tt_ivi_render(&tb, frame++, (enum tt_ivi_mode)mode, mode == IVI_OVERDRAW ? "FAULT INJECTED \xc2\xb7 DRAWING OVER THE LAMPS" : "");
        scr_post(&s, b);
        usleep(33000);
    }
}
