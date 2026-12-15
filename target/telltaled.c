/* telltaled: the safety warning lights.
 *
 * Draws the warning-light strip in its own Screen window at the top of the
 * z-order, then reads the strip back from the composed display (a second,
 * display-manager Screen context) and checks, lamp by lamp, that the driver
 * sees what the vehicle signals command. It runs at a high fixed priority,
 * wakes on a pulse from /dev/vehicle on every signal change, and re-checks
 * the display every verify period even when nothing changes, because another
 * program can cover the lights at any moment.
 *
 * When the check fails, telltaled finds every other window over the strip and
 * pushes it below the warning lights (it is the display manager), redraws,
 * and checks again. Every number is published at /dev/telltale/stats.
 *
 *   telltaled [-p prio] [-v verify_ms] [-z zorder] [-n]
 *     -p  priority, SCHED_FIFO (default 60)
 *     -v  re-check period with no signal change (default 50 ms)
 *     -z  z-order of the warning-light window (default 1000)
 *     -n  check only, never move other windows (to show what happens)
 *
 * /dev/telltale/stats is served by its own thread, so it answers even when
 * the main loop is stuck: a check older than 4 periods reads state=STALLED. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
#include <screen/screen.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include "tt_qnx.h"
#include "../src/cockpit.h"
#include "../src/strip.h"

#define PULSE_SIGNAL (_PULSE_CODE_MINAVAIL + 1)
#define NLAT 4096

/* "yes", "off" (-n) or "taken": another program held Screen's window-manager role at start */
static const char *wm_role = "yes";

static struct {
    pthread_mutex_t mu;
    const char *state;            /* OK, START, FAULT */
    uint64_t frames, verified, failed, redraws, demotions, recoveries;
    uint32_t cmd_mask, seen_mask;
    uint8_t seen[TT_LAMP_COUNT];
    int lit_px[TT_LAMP_COUNT];
    long diff_px;
    uint32_t lat_us[NLAT];        /* signal change to verified pixels, ring */
    uint64_t lat_n;
    uint32_t read_us_last, read_us_max;
    uint32_t recover_us_last, recover_us_max;
    char last_fault[160];
    int prio;
    uint64_t start_ns;
    uint64_t last_frame_ns;       /* when the main loop last finished a check */
} st = { .mu = PTHREAD_MUTEX_INITIALIZER, .state = "START" };

static int cmp_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* A check older than this means the main loop is blocked or starved, for
 * example on a Screen that cannot compose: the last verdict is then stale
 * and is reported as STALLED, never as OK. Set from -v (4 periods, >= 200 ms). */
static uint64_t stall_ns = 200000000ull;

static size_t stats_text(char *o, size_t cap)
{
    static uint32_t tmp[NLAT];
    pthread_mutex_lock(&st.mu);
    size_t n = 0;
    int w;
#define P(...) do { w = snprintf(o + n, cap - n, __VA_ARGS__); if (w > 0 && (size_t)w < cap - n) n += (size_t)w; } while (0)
    uint64_t now = tt_now_ns(), age = st.last_frame_ns ? now - st.last_frame_ns : 0;
    P("state=%s\nuptime_s=%.1f\npriority=%d\nwindow_manager=%s\n", age > stall_ns ? "STALLED" : st.state,
      (now - st.start_ns) / 1e9, st.prio, wm_role);
    P("check_age_ms=%llu\n", (unsigned long long)(age / 1000000));
    P("frames=%llu\nverified=%llu\nfailed=%llu\nredraws=%llu\ndemotions=%llu\nrecoveries=%llu\n",
      (unsigned long long)st.frames, (unsigned long long)st.verified, (unsigned long long)st.failed,
      (unsigned long long)st.redraws, (unsigned long long)st.demotions, (unsigned long long)st.recoveries);
    P("lamps_commanded=0x%03x\nlamps_seen=0x%03x\ndiff_px=%ld\n", st.cmd_mask, st.seen_mask, st.diff_px);
    P("readback_us_last=%u\nreadback_us_max=%u\n", st.read_us_last, st.read_us_max);
    P("recover_us_last=%u\nrecover_us_max=%u\n", st.recover_us_last, st.recover_us_max);
    size_t k = st.lat_n < NLAT ? (size_t)st.lat_n : NLAT;
    memcpy(tmp, st.lat_us, k * sizeof tmp[0]);
    if (k) {
        qsort(tmp, k, sizeof tmp[0], cmp_u32);
        uint64_t sum = 0;
        for (size_t i = 0; i < k; i++) sum += tmp[i];
        P("latency_n=%llu\nlatency_us_min=%u\nlatency_us_mean=%llu\nlatency_us_p50=%u\nlatency_us_p99=%u\nlatency_us_max=%u\n",
          (unsigned long long)st.lat_n, tmp[0], (unsigned long long)(sum / k), tmp[k / 2],
          tmp[(k * 99) / 100 < k ? (k * 99) / 100 : k - 1], tmp[k - 1]);
    } else {
        P("latency_n=0\n");
    }
    P("last_fault=%s\n", st.last_fault);
    static const char *seen_s[] = { "dark", "LIT", "OBSCURED" };
    for (int i = 0; i < TT_LAMP_COUNT; i++)
        P("lamp %-8s commanded=%d seen=%-8s px=%d\n", tt_lamp_info(i)->name, (st.cmd_mask >> i) & 1,
          seen_s[st.seen[i]], st.lit_px[i]);
#undef P
    pthread_mutex_unlock(&st.mu);
    return n;
}

/* ---- /dev/telltale/stats, served by a low-priority thread ---- */
static resmgr_connect_funcs_t s_cf;
static resmgr_io_funcs_t s_if;
static iofunc_attr_t s_attr;

static int stats_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    static char out[4096];
    int r = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (r != EOK) return r;
    size_t len = stats_text(out, sizeof out);
    off_t off = ocb->offset;
    if (off >= (off_t)len) { _IO_SET_READ_NBYTES(ctp, 0); return EOK; }
    size_t n = len - (size_t)off;
    if (n > _IO_READ_GET_NBYTES(msg)) n = _IO_READ_GET_NBYTES(msg);
    ocb->offset += n;
    _IO_SET_READ_NBYTES(ctp, n);
    SETIOV(ctp->iov, out + off, n);
    return _RESMGR_NPARTS(1);
}

static void *stats_thread(void *arg)
{
    (void)arg;
    tt_set_prio(10);
    dispatch_t *dpp = dispatch_create_channel(-1, DISPATCH_FLAG_NOLOCK);
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &s_cf, _RESMGR_IO_NFUNCS, &s_if);
    s_if.read = stats_read;
    iofunc_attr_init(&s_attr, S_IFREG | 0444, NULL, NULL);
    if (resmgr_attach(dpp, NULL, TT_STATS_PATH, _FTYPE_ANY, 0, &s_cf, &s_if, &s_attr) == -1) {
        perror("resmgr_attach " TT_STATS_PATH);
        return NULL;
    }
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        if (!(ctp = dispatch_block(ctp))) return NULL;
        dispatch_handler(ctp);
    }
}

/* ---- Screen ---- */
static screen_context_t app, dm;
static screen_window_t win;
static screen_display_t disp;
static screen_pixmap_t pix;
static screen_buffer_t rbuf;
static struct tt_buf readback;
static struct tt_layout L;
static int zorder = 1000;
static int enforce_on = 1;     /* -n: plain display manager, do not arrange windows */

#define CK(x) do { if ((x) != 0) { perror(#x); exit(1); } } while (0)

static void screen_setup(void)
{
    /* the window manager sees every window and owns their z-order; it is also
     * a display manager, which reading the display back needs */
    if (!enforce_on) wm_role = "off";
    if (enforce_on && screen_create_context(&dm, SCREEN_WINDOW_MANAGER_CONTEXT) != 0) {
        /* Screen allows one window manager. If another program took the role
         * (say while we were being restarted), keep checking the pixels: a
         * cover is still caught, it just cannot be pushed away. */
        TT_LOG("telltaled: window-manager context: %s; checking only", strerror(errno));
        enforce_on = 0;
        wm_role = "taken";
    }
    if (!enforce_on)
        CK(screen_create_context(&dm, SCREEN_DISPLAY_MANAGER_CONTEXT));
    screen_display_t ds[4];
    CK(screen_get_context_property_pv(dm, SCREEN_PROPERTY_DISPLAYS, (void **)ds));
    disp = ds[0];
    int dsz[2];
    CK(screen_get_display_property_iv(disp, SCREEN_PROPERTY_SIZE, dsz));
    tt_layout(dsz[0], dsz[1], &L);

    CK(screen_create_context(&app, SCREEN_APPLICATION_CONTEXT));
    CK(screen_create_window(&win, app));
    int fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE;
    int sz[2] = { L.strip_w, L.strip_h }, pos[2] = { L.strip_x, L.strip_y };
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, sz));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, sz));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &zorder));
    screen_set_window_property_cv(win, SCREEN_PROPERTY_ID_STRING, 8, "telltale");
    CK(screen_create_window_buffers(win, 2));

    CK(screen_create_pixmap(&pix, dm));
    int pu = SCREEN_USAGE_READ | SCREEN_USAGE_NATIVE;
    CK(screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_FORMAT, &fmt));
    CK(screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_USAGE, &pu));
    CK(screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_BUFFER_SIZE, sz));
    CK(screen_create_pixmap_buffer(pix));
    CK(screen_get_pixmap_property_pv(pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&rbuf));
    void *p; int stride;
    CK(screen_get_buffer_property_pv(rbuf, SCREEN_PROPERTY_POINTER, &p));
    CK(screen_get_buffer_property_iv(rbuf, SCREEN_PROPERTY_STRIDE, &stride));
    readback = (struct tt_buf){ p, L.strip_w, L.strip_h, stride / 4 };
}

static void draw(const struct tt_lamps *lamps)
{
    screen_buffer_t bufs[2];
    CK(screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs));
    void *p; int stride;
    CK(screen_get_buffer_property_pv(bufs[0], SCREEN_PROPERTY_POINTER, &p));
    CK(screen_get_buffer_property_iv(bufs[0], SCREEN_PROPERTY_STRIDE, &stride));
    struct tt_buf b = { p, L.strip_w, L.strip_h, stride / 4 };
    tt_strip_render(&b, lamps);
    int full[4] = { 0, 0, L.strip_w, L.strip_h };
    CK(screen_post_window(win, bufs[0], 1, full, SCREEN_WAIT_IDLE));
}

static int check(const struct tt_lamps *lamps, struct tt_check *k)
{
    int rect[4] = { L.strip_x, L.strip_y, L.strip_w, L.strip_h };
    uint64_t t0 = tt_now_ns();
    if (screen_read_display(disp, rbuf, 1, rect, 0) != 0) {
        perror("screen_read_display");
        return -1;
    }
    uint32_t us = (uint32_t)((tt_now_ns() - t0) / 1000);
    tt_strip_check(&readback, lamps, k);
    pthread_mutex_lock(&st.mu);
    st.read_us_last = us;
    if (us > st.read_us_max) st.read_us_max = us;
    st.seen_mask = 0;
    for (int i = 0; i < TT_LAMP_COUNT; i++) {
        st.seen[i] = k->seen[i];
        st.lit_px[i] = k->lit_px[i];
        if (k->seen[i] == TT_SEEN_LIT_ST) st.seen_mask |= 1u << i;
    }
    st.diff_px = k->diff_px;
    pthread_mutex_unlock(&st.mu);
    return k->bad;
}

/* As the window manager, telltaled decides every window's z-order: other
 * programs' requests to raise their windows never reach the display. Its
 * own window is on top; every other window stays below it. */
#define MAXWIN 64
static screen_window_t wins[MAXWIN];
static int nwins;
static screen_event_t dmev;

/* where each known window belongs; -1 means leave it */
static void pos_for(screen_window_t w, int own, int pos[2])
{
    char id[64] = "";
    screen_get_window_property_cv(w, SCREEN_PROPERTY_ID_STRING, sizeof id, id);
    pos[0] = pos[1] = -1;
    if (own) { pos[0] = L.strip_x; pos[1] = L.strip_y; }
    else if (!strcmp(id, "cluster")) { pos[0] = L.clus_x; pos[1] = L.clus_y; }
    else if (!strcmp(id, "infotainment")) { pos[0] = 0; pos[1] = 0; }
}

static int z_for(screen_window_t w, int *own)
{
    int pid = 0;
    char id[64] = "";
    screen_get_window_property_iv(w, SCREEN_PROPERTY_OWNER_PID, &pid);
    screen_get_window_property_cv(w, SCREEN_PROPERTY_ID_STRING, sizeof id, id);
    *own = pid == getpid();
    if (*own) return zorder;
    if (!strcmp(id, "cluster")) return zorder / 2;
    if (!strcmp(id, "infotainment")) return 10;
    return 100;                          /* anything else: above IVI, below the cluster */
}

/* Set the z-order of each window to the policy value. Returns how many
 * windows of other programs had to be moved down. */
static int arrange(char *why, size_t whylen)
{
    int moved = 0, changed = 0;
    for (int i = 0; i < nwins; i++) {
        int own, want = z_for(wins[i], &own), z = -1, pos[2], at[2] = { -1, -1 };
        pos_for(wins[i], own, pos);
        screen_get_window_property_iv(wins[i], SCREEN_PROPERTY_POSITION, at);
        if (pos[0] >= 0 && (at[0] != pos[0] || at[1] != pos[1]) &&
            screen_set_window_property_iv(wins[i], SCREEN_PROPERTY_POSITION, pos) == 0)
            changed++;
        screen_get_window_property_iv(wins[i], SCREEN_PROPERTY_ZORDER, &z);
        if (z == want) continue;
        if (screen_set_window_property_iv(wins[i], SCREEN_PROPERTY_ZORDER, &want) == 0) {
            changed++;
            if (!own && z > want && why) {
                char id[64] = "";
                int pid = 0;
                screen_get_window_property_cv(wins[i], SCREEN_PROPERTY_ID_STRING, sizeof id, id);
                screen_get_window_property_iv(wins[i], SCREEN_PROPERTY_OWNER_PID, &pid);
                snprintf(why, whylen, "window '%s' of pid %d was at z=%d over the warning lights; moved to z=%d",
                         id, pid, z, want);
                TT_LOG("telltaled: %s", why);
                moved++;
            }
        }
    }
    if (changed) screen_flush_context(dm, SCREEN_WAIT_IDLE);
    return moved;
}

static void track_windows(void)
{
    if (!enforce_on) return;
    if (!dmev) screen_create_event(&dmev);
    int dirty = 0;
    while (screen_get_event(dm, dmev, 0) == 0) {
        int type = SCREEN_EVENT_NONE;
        screen_get_event_property_iv(dmev, SCREEN_PROPERTY_TYPE, &type);
        if (type == SCREEN_EVENT_NONE) break;
        screen_window_t w = NULL;
        if (type == SCREEN_EVENT_CREATE || type == SCREEN_EVENT_CLOSE || type == SCREEN_EVENT_PROPERTY)
            screen_get_event_property_pv(dmev, SCREEN_PROPERTY_WINDOW, (void **)&w);
        if (!w) continue;
        if (type == SCREEN_EVENT_CREATE && nwins < MAXWIN) {
            wins[nwins++] = w;
            dirty = 1;
        } else if (type == SCREEN_EVENT_CLOSE) {
            for (int i = 0; i < nwins; i++)
                if (wins[i] == w) { wins[i] = wins[--nwins]; break; }
            screen_destroy_window(w);
        } else {
            dirty = 1;                   /* e.g. a window got its name */
        }
    }
    if (dirty) arrange(NULL, 0);
}

static int open_vehicle(void)
{
    for (int i = 0;; i++) {
        int fd = open(TT_VEHICLE_PATH, O_RDWR);
        if (fd >= 0) return fd;
        if (i % 20 == 0) TT_LOG("telltaled: waiting for %s", TT_VEHICLE_PATH);
        usleep(50000);
    }
}

int main(int argc, char **argv)
{
    int prio = 60, verify_ms = 50, c;
    while ((c = getopt(argc, argv, "p:v:z:n")) != -1) {
        switch (c) {
        case 'p': prio = atoi(optarg); break;
        case 'v': verify_ms = atoi(optarg); break;
        case 'z': zorder = atoi(optarg); break;
        case 'n': enforce_on = 0; break;
        default:
            fprintf(stderr, "usage: telltaled [-p prio] [-v verify_ms] [-z zorder] [-n]\n");
            return 2;
        }
    }
    st.start_ns = tt_now_ns();
    if ((uint64_t)verify_ms * 4 > 200) stall_ns = (uint64_t)verify_ms * 4 * 1000000ull;
    st.prio = prio;
    mlockall(MCL_CURRENT | MCL_FUTURE);
    if (tt_set_prio(prio) != 0) TT_LOG("telltaled: could not set priority %d", prio);

    pthread_t th;
    pthread_create(&th, NULL, stats_thread, NULL);

    int chid = ChannelCreate(_NTO_CHF_PRIVATE);
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    int fd = open_vehicle();
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, prio, PULSE_SIGNAL, 0);
    if (MsgRegisterEvent(&ev, fd) == -1) { perror("MsgRegisterEvent"); return 1; }
    if (devctl(fd, DCMD_TT_SUBSCRIBE, &ev, sizeof ev, NULL) != EOK) { perror("subscribe"); return 1; }

    screen_setup();
    TT_LOG("telltaled: strip %dx%d at (%d,%d) z=%d, priority %d, re-check every %d ms, enforce %s",
           L.strip_w, L.strip_h, L.strip_x, L.strip_y, zorder, prio, verify_ms, enforce_on ? "on" : "off");

    struct tt_logic logic;
    tt_logic_init(&logic);
    struct tt_snapshot snap;
    uint32_t drawn_mask = ~0u, last_gen = ~0u;
    uint64_t pending_change = 0, fault_since = 0;
    int have_drawn = 0;

    for (;;) {
        if (devctl(fd, DCMD_TT_SNAPSHOT, &snap, sizeof snap, NULL) != EOK) {
            TT_LOG("telltaled: snapshot failed, reconnecting");
            close(fd);
            fd = open_vehicle();
            MsgRegisterEvent(&ev, fd);
            devctl(fd, DCMD_TT_SUBSCRIBE, &ev, sizeof ev, NULL);
            continue;
        }
        uint64_t now = tt_now_ns();
        struct tt_lamps lamps;
        tt_logic_eval(&logic, &snap.v, now, &lamps);
        if (snap.v.gen != last_gen) {
            /* time only changes made while we run: the first snapshot after
             * a (re)start may hold a change from long before */
            if (last_gen != ~0u && snap.last_change_ns) pending_change = snap.last_change_ns;
            last_gen = snap.v.gen;
        }
        if (!have_drawn || lamps.mask != drawn_mask) {
            draw(&lamps);
            drawn_mask = lamps.mask;
            have_drawn = 1;
            pthread_mutex_lock(&st.mu);
            st.redraws++;
            pthread_mutex_unlock(&st.mu);
        }

        track_windows();
        struct tt_check k;
        int bad = check(&lamps, &k);
        uint64_t done = tt_now_ns();
        pthread_mutex_lock(&st.mu);
        st.frames++;
        st.last_frame_ns = done;
        st.cmd_mask = lamps.mask;
        if (bad == 0) {
            st.verified++;
            st.state = lamps.bulb_check ? "START-UP CHECK" : "OK";
            if (pending_change) {
                st.lat_us[st.lat_n % NLAT] = (uint32_t)((done - pending_change) / 1000);
                st.lat_n++;
                pending_change = 0;
            }
            if (fault_since) {
                uint32_t us = (uint32_t)((done - fault_since) / 1000);
                st.recover_us_last = us;
                if (us > st.recover_us_max) st.recover_us_max = us;
                st.recoveries++;
                fault_since = 0;
                TT_LOG("telltaled: warning lights verified again after %u us", us);
            }
        } else {
            st.failed++;
            st.state = "FAULT";
            if (!fault_since) fault_since = done;
            char lamps_bad[96] = "";
            for (int i = 0; i < TT_LAMP_COUNT; i++)
                if (!k.ok[i] && strlen(lamps_bad) < sizeof lamps_bad - 12) {
                    strcat(lamps_bad, " ");
                    strcat(lamps_bad, tt_lamp_info(i)->name);
                }
            snprintf(st.last_fault, sizeof st.last_fault, "check failed:%s (%ld px differ)", lamps_bad, k.diff_px);
        }
        pthread_mutex_unlock(&st.mu);

        uint64_t next_ms = (uint64_t)verify_ms;
        if (bad > 0) {
            if (bad > 0 && st.failed % 20 == 1)
                TT_LOG("telltaled: %s", st.last_fault);
            if (enforce_on) {
                char why[160] = "";
                track_windows();
                int moved = arrange(why, sizeof why);
                if (moved) {
                    pthread_mutex_lock(&st.mu);
                    st.demotions += (uint64_t)moved;
                    snprintf(st.last_fault, sizeof st.last_fault, "%s", why);
                    pthread_mutex_unlock(&st.mu);
                }
                draw(&lamps);           /* repost: our window back in front */
            }
            next_ms = 1;                /* check again at once */
        }
        uint64_t edge = tt_logic_next_edge(&logic, &snap.v, tt_now_ns());
        uint64_t wait = next_ms * 1000000ull;
        if (edge < wait) wait = edge ? edge : 1;
        /* sleep until a signal pulse arrives or the re-check time comes */
        struct _pulse pulse;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &wait, NULL);
        if (MsgReceivePulse(chid, &pulse, sizeof pulse, NULL) == -1 && errno != ETIMEDOUT)
            TT_LOG("telltaled: MsgReceivePulse: %s", strerror(errno));
    }
}
