/* spike-readback: can a QNX 8.0 process read back what is on the composed
 * display? Draws a known pattern in a top-layer window, then reads that
 * rectangle back from the display with screen_read_display() (display manager
 * context) and compares pixels. Prints PASS/FAIL and the timings. */
#include <screen/screen.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

#define CK(x) do { if ((x) != 0) { perror(#x); return 1; } } while (0)

static double ms(struct timespec a, struct timespec b)
{ return (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6; }

int main(int argc, char **argv)
{
    int W = 240, H = 120, X = 100, Y = 80;
    uint32_t col = argc > 1 ? strtoul(argv[1], 0, 16) : 0xffff2020;
    screen_context_t app, dm;
    CK(screen_create_context(&app, SCREEN_APPLICATION_CONTEXT));
    screen_window_t win;
    CK(screen_create_window(&win, app));
    int fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE;
    int sz[2] = { W, H }, pos[2] = { X, Y }, z = 1000;
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, sz));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, sz));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos));
    CK(screen_set_window_property_iv(win, SCREEN_PROPERTY_ZORDER, &z));
    CK(screen_create_window_buffers(win, 2));
    screen_buffer_t bufs[2];
    CK(screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs));
    uint8_t *p; int stride;
    CK(screen_get_buffer_property_pv(bufs[0], SCREEN_PROPERTY_POINTER, (void **)&p));
    CK(screen_get_buffer_property_iv(bufs[0], SCREEN_PROPERTY_STRIDE, &stride));
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            ((uint32_t *)(p + y * stride))[x] = (x < W / 2) ? col : 0xff20ff20;
    struct timespec t0, t1, t2;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    CK(screen_post_window(win, bufs[0], 0, NULL, SCREEN_WAIT_IDLE));
    clock_gettime(CLOCK_MONOTONIC, &t1);

    CK(screen_create_context(&dm, SCREEN_DISPLAY_MANAGER_CONTEXT));
    int nd = 0;
    CK(screen_get_context_property_iv(dm, SCREEN_PROPERTY_DISPLAY_COUNT, &nd));
    screen_display_t disps[8];
    CK(screen_get_context_property_pv(dm, SCREEN_PROPERTY_DISPLAYS, (void **)disps));
    int dsz[2];
    screen_get_display_property_iv(disps[0], SCREEN_PROPERTY_SIZE, dsz);
    printf("displays=%d size=%dx%d\n", nd, dsz[0], dsz[1]);

    screen_pixmap_t pm;
    CK(screen_create_pixmap(&pm, dm));
    int pu = SCREEN_USAGE_READ | SCREEN_USAGE_NATIVE;
    CK(screen_set_pixmap_property_iv(pm, SCREEN_PROPERTY_FORMAT, &fmt));
    CK(screen_set_pixmap_property_iv(pm, SCREEN_PROPERTY_USAGE, &pu));
    CK(screen_set_pixmap_property_iv(pm, SCREEN_PROPERTY_BUFFER_SIZE, sz));
    CK(screen_create_pixmap_buffer(pm));
    screen_buffer_t pb;
    CK(screen_get_pixmap_property_pv(pm, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&pb));
    int rect[4] = { X, Y, W, H };
    int iters = argc > 2 ? atoi(argv[2]) : 20, bad = 0;
    double worst = 0, sum = 0;
    uint8_t *q; int qs;
    screen_get_buffer_property_pv(pb, SCREEN_PROPERTY_POINTER, (void **)&q);
    screen_get_buffer_property_iv(pb, SCREEN_PROPERTY_STRIDE, &qs);
    for (int i = 0; i < iters; i++) {
        memset(q, 0, qs * H);
        struct timespec a, b;
        clock_gettime(CLOCK_MONOTONIC, &a);
        CK(screen_read_display(disps[0], pb, 1, rect, 0));
        clock_gettime(CLOCK_MONOTONIC, &b);
        double d = ms(a, b); sum += d; if (d > worst) worst = d;
        uint32_t l = ((uint32_t *)(q + (H / 2) * qs))[W / 4];
        uint32_t r = ((uint32_t *)(q + (H / 2) * qs))[3 * W / 4];
        if (i == 0) printf("left=%08x (want %08x) right=%08x (want ff20ff20)\n", l, col, r);
        if ((l & 0xffffff) != (col & 0xffffff) || (r & 0xffffff) != 0x20ff20) bad++;
    }
    clock_gettime(CLOCK_MONOTONIC, &t2);
    printf("post=%.3f ms readback mean=%.3f ms worst=%.3f ms mismatches=%d/%d\n",
           ms(t0, t1), sum / iters, worst, bad, iters);
    printf("%s\n", bad ? "FAIL" : "PASS");
    if (argc > 3) sleep(atoi(argv[3]));
    return bad != 0;
}
