#include "cockpit.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void tt_layout(int w, int h, struct tt_layout *l)
{
    l->strip_x = 0; l->strip_y = 0; l->strip_w = w; l->strip_h = h / 8;
    l->clus_x = 0; l->clus_y = l->strip_h; l->clus_w = w; l->clus_h = h * 7 / 16;
    l->ivi_x = 0; l->ivi_y = 0; l->ivi_w = w; l->ivi_h = h;   /* whole screen, bottom layer */
}

#define C_BG     0xff0b0f16u
#define C_DIM    0xff1c2430u
#define C_TEXT   0xffd8e1ecu
#define C_MUTED  0xff6b7a8cu
#define C_ACCENT 0xff4cc3ffu
#define C_RED    0xffe8202au

void tt_cluster_render(const struct tt_buf *b, const struct tt_cluster_view *v)
{
    tt_fill(b, C_BG);
    int W = b->w, H = b->h;
    tt_rect(b, 0, H - 2, W, 2, C_DIM);
    if (!v->ignition) {
        tt_text(b, W / 2 - tt_text_width(3, "IGNITION OFF") / 2, H / 2 - 10, 3, "IGNITION OFF", C_MUTED);
        return;
    }
    /* speed, big 7-segment, centre */
    int dh = H * 45 / 100, dw = dh * 3 / 5 * 3;
    int sx = W / 2 - dw / 2, sy = H / 8;
    int sp = (int)lround(v->speed);
    tt_seg_number(b, sx, sy, dw, dh, sp > 999 ? 999 : sp, 3, C_TEXT, 0xff141a22);
    tt_text(b, W / 2 - tt_text_width(3, "KM/H") / 2, sy + dh + 12, 3, "KM/H", C_MUTED);

    /* rpm: arc gauge on the left */
    int gx = W / 5, gy = H / 2, gr = H * 38 / 100;
    tt_arc(b, gx, gy, gr, 10, 315, 225, C_DIM);
    double f = v->rpm / 8000.0; if (f < 0) f = 0; if (f > 1) f = 1;
    double a1 = 225 - f * 270;
    if (f > 0.001)
        tt_arc(b, gx, gy, gr, 10, a1 < 0 ? a1 + 360 : a1, 225, f > 0.8 ? C_RED : C_ACCENT);
    char s[32];
    snprintf(s, sizeof s, "%d", (int)lround(v->rpm));
    tt_text(b, gx - tt_text_width(4, s) / 2, gy - 14, 4, s, C_TEXT);
    tt_text(b, gx - tt_text_width(2, "RPM") / 2, gy + 24, 2, "RPM", C_MUTED);

    /* gear on the right */
    int rx = W * 4 / 5;
    char g[12];
    if (v->gear < 0) strcpy(g, "R"); else if (v->gear == 0) strcpy(g, "N"); else snprintf(g, sizeof g, "%d", v->gear);
    tt_ring(b, rx, gy, gr * 2 / 3, 6, C_DIM);
    tt_text(b, rx - tt_text_width(10, g) / 2, gy - 35, 10, g, C_TEXT);
    tt_text(b, rx - tt_text_width(2, "GEAR") / 2, gy + gr * 2 / 3 + 10, 2, "GEAR", C_MUTED);

    /* status line */
    tt_text(b, 16, H - 26, 2, v->status, C_MUTED);
}

void tt_ivi_render(const struct tt_buf *b, unsigned frame, enum tt_ivi_mode mode, const char *note)
{
    int W = b->w, H = b->h;
    tt_fill(b, 0xff101820);
    int top = H * 9 / 16;                  /* what shows below the cluster */
    /* map tile: moving road lines */
    int mx = 24, my = top + 24, mw = W / 2 - 36, mh = H - top - 48;
    tt_rect(b, mx, my, mw, mh, 0xff1d2b24);
    for (int i = 0; i < 6; i++) {
        int y = my + ((i * mh / 6 + (int)(frame * 3)) % mh);
        tt_rect(b, mx + mw / 2 - 3, y, 6, mh / 14, 0xffc9d3c9);
    }
    tt_line(b, mx + 40, my + mh - 20, mx + mw / 2, my + 30, 8, 0xff4cc3ff);
    tt_disc(b, mx + mw / 2, my + 30, 10, 0xff4cc3ff);
    tt_text(b, mx + 12, my + 12, 2, "NAV  2.4 KM", 0xffd8e1ec);
    /* media card */
    int px = W / 2 + 12, pw = W / 2 - 36;
    tt_rect(b, px, my, pw, mh, 0xff1a1f2e);
    tt_rect(b, px + 16, my + 16, mh - 32, mh - 32, 0xff6a3df0);
    tt_text(b, px + mh, my + 24, 3, "NOW PLAYING", 0xffd8e1ec);
    tt_text(b, px + mh, my + 60, 2, "QNX RADIO 98.1", 0xff6b7a8c);
    int prog = (int)(frame % 600) * (pw - mh - 24) / 600;
    tt_rect(b, px + mh, my + mh - 40, pw - mh - 24, 6, 0xff2a3142);
    tt_rect(b, px + mh, my + mh - 40, prog, 6, 0xff4cc3ff);
    if (note && *note)
        tt_text(b, px + mh, my + 100, 2, note, 0xffffa400);
    if (mode == IVI_OVERDRAW) {
        /* what a misbehaving app draws when it puts itself on top */
        tt_rect(b, 0, 0, W, H / 8, 0xff3a1d5c);
        tt_text(b, 24, H / 16 - 14, 4, "SPECIAL OFFER! TAP HERE", 0xffffffff);
    }
}
