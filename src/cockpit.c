/* cockpit.c: instrument cluster and infotainment screens.
 *
 * Liquid-Glass design system (docs/brand/BRAND.md): deep gradient canvas,
 * frosted glass panels with a 1 px lit edge and a top sheen, one accent
 * (signal cyan), squircle radii, labels under every value. Everything is
 * opaque and deterministic — the same buffers are checked on the host and
 * read back from QNX Screen on the target. */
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

#define C_RED 0xffe8202au

static void panel(const struct tt_buf *b, int x, int y, int w, int h)
{
    tt_glass_panel(b, x, y, w, h, h / 8 > 6 ? h / 8 : 6,
                   TT_BR_PANEL_TOP, TT_BR_PANEL_BOT, TT_BR_EDGE);
}

/* round-capped arc end */
static void cap(const struct tt_buf *b, int cx, int cy, int r, double deg, int t, uint32_t c)
{
    double a = deg * M_PI / 180.0;
    tt_disc(b, cx + (int)lround(cos(a) * r), cy - (int)lround(sin(a) * r), t / 2, c);
}

static uint32_t status_color(const char *s)
{
    if (strstr(s, "FAULT") || strstr(s, "FAIL")) return TT_BR_BAD;
    if (strstr(s, "CHECK") || strstr(s, "START") || strstr(s, "OVERDRAW") ||
        strstr(s, "BLOCKED 1") || strstr(s, "BLOCKED 2"))
        return TT_BR_WARN;
    return TT_BR_OK;
}

void tt_cluster_render(const struct tt_buf *b, const struct tt_cluster_view *v)
{
    int W = b->w, H = b->h;
    tt_vgrad(b, 0, 0, W, H, 0xff0a1322u, 0xff05080fu);

    if (!v->ignition) {
        int s = H / 3 > 24 ? H / 3 : 24;
        tt_logo_mark(b, W / 2 - s / 2, H / 2 - s - 18, s);
        tt_text_spaced(b, W / 2 - tt_text_spaced_width(3, 4, "IGNITION OFF") / 2,
                       H / 2 + 12, 3, 4, "IGNITION OFF", TT_BR_MUTED);
        tt_text_c(b, W / 2, H / 2 + 56, 2, "TELLTALE STANDING BY", TT_BR_MUTED);
        return;
    }

    int gy = H * 53 / 100, gr = H * 29 / 100;
    int gx = W / 5, rx = W * 4 / 5;

    /* header: brand mark + wordmark; the state pill below carries the numbers */
    int ms = H / 7 > 18 ? H / 7 : 18;
    tt_logo_mark(b, 18, 12, ms);
    tt_text_spaced(b, 18 + ms + 12, 12 + ms / 2 - 7, 2, 3, "TELLTALE", TT_BR_TEXT);
    uint32_t sc = status_color(v->status);
    tt_text_spaced(b, W - 18 - tt_text_spaced_width(2, 2, "QNX 8.0 COCKPIT"), 12 + ms / 2 - 7,
                   2, 2, "QNX 8.0 COCKPIT", TT_BR_MUTED);

    /* RPM gauge, left glass panel */
    int pw = gr * 2 + 56, ph = gr * 2 + 56;
    panel(b, gx - pw / 2, gy - ph / 2, pw, ph);
    tt_arc(b, gx, gy, gr, 12, 315, 225, 0xff1b2942u);
    tt_arc(b, gx, gy, gr, 12, 315, 360, 0xff8a1d2du);        /* redline zone */
    double f = v->rpm / 8000.0; if (f < 0) f = 0; if (f > 1) f = 1;
    double a1 = 225 - f * 270;
    if (f > 0.001) {
        tt_arc(b, gx, gy, gr, 12, a1 < 0 ? a1 + 360 : a1, 225, f > 0.8 ? C_RED : TT_BR_ACCENT);
        cap(b, gx, gy, gr, a1 < 0 ? a1 + 360 : a1, 12, f > 0.8 ? C_RED : TT_BR_ACCENT);
    }
    char s[32];
    snprintf(s, sizeof s, "%d", (int)lround(v->rpm));
    tt_text_c(b, gx, gy - 16, 4, s, TT_BR_TEXT);
    tt_text_spaced(b, gx - tt_text_spaced_width(2, 2, "RPM") / 2, gy + 26, 2, 2,
                   "RPM", TT_BR_MUTED);

    /* speed, centre: big glass digits */
    int dh = H * 40 / 100, dw = dh * 3 / 5 * 3;
    int sx = W / 2 - dw / 2, sy = gy - dh / 2 - H / 20;
    panel(b, sx - 36, sy - 26, dw + 72, dh + 78);
    tt_seg_number(b, sx, sy, dw, dh, (int)lround(v->speed) > 999 ? 999 : (int)lround(v->speed),
                  3, TT_BR_TEXT, 0xff131f33u);
    tt_text_spaced(b, W / 2 - tt_text_spaced_width(2, 3, "KM/H") / 2, sy + dh + 18, 2, 3,
                   "KM/H", TT_BR_MUTED);

    /* gear, right glass tile */
    int tw = gr * 4 / 3;
    panel(b, rx - tw / 2, gy - tw / 2, tw, tw);
    tt_ring(b, rx, gy, tw / 3, 4, 0xff1b2942u);
    char g[12];
    if (v->gear < 0) strcpy(g, "R"); else if (v->gear == 0) strcpy(g, "N");
    else snprintf(g, sizeof g, "%d", v->gear);
    tt_text_c(b, rx, gy - 21 * (tw / 90 > 1 ? tw / 90 : 1), tw / 18 > 2 ? tw / 18 : 2, g, TT_BR_TEXT);
    tt_text_spaced(b, rx - tt_text_spaced_width(2, 2, "GEAR") / 2, gy + tw / 3 + 12, 2, 2,
                   "GEAR", TT_BR_MUTED);

    /* verified pill, bottom-left: state dot + frame accounting */
    int bw = tt_text_width(2, v->status) + 44, by = H - 34;
    tt_glass_panel(b, 14, by, bw + 18, 24, 12, 0xff0e1a2eu, 0xff080e1au, TT_BR_EDGE);
    tt_disc(b, 14 + 18, by + 12, 5, sc);
    tt_text(b, 14 + 32, by + 8, 2, v->status, TT_BR_MUTED);
}

void tt_ivi_render(const struct tt_buf *b, unsigned frame, enum tt_ivi_mode mode, const char *note)
{
    int W = b->w, H = b->h;
    tt_vgrad(b, 0, 0, W, H, 0xff0b1424u, 0xff060a13u);
    int top = H * 9 / 16;                  /* what shows below the cluster */
    int my = top + 22, mh = H - top - 44;

    /* navigation card: route line, moving dashes, destination */
    int mx = 22, mw = W / 2 - 36;
    panel(b, mx, my, mw, mh);
    tt_vgrad(b, mx + 10, my + 10, mw - 20, mh - 20, 0xff10202eu, 0xff0a1826u);
    int dx = mx + 44, dy = my + mh - 34, ax = mx + mw * 58 / 100, ay = my + mh / 4;
    for (int i = 0; i < 6; i++) {
        int yy = my + 16 + (int)(((unsigned)i * mh / 6 + frame * 2) % (unsigned)(mh - 32));
        tt_rect(b, mx + mw * 58 / 100 - 3, yy, 6, mh / 16, 0xff3d5a75u);
    }
    tt_line(b, dx, dy, ax, ay, 10, 0xff1d6f8fu);
    tt_line(b, dx, dy, ax, ay, 5, TT_BR_ACCENT);
    tt_disc(b, ax, ay, 13, tt_blend(0x4038bdf8u, 0xff0a1826u));
    tt_disc(b, ax, ay, 8, TT_BR_ACCENT);
    tt_disc(b, dx, dy, 6, TT_BR_TEXT);
    tt_text_spaced(b, mx + 18, my + 16, 2, 2, "NAVIGATION", TT_BR_TEXT);
    tt_text(b, mx + 18, my + 40, 2, "2.4 KM  ETA 09:41", TT_BR_MUTED);
    if (note && *note)
        tt_text(b, mx + 18, my + mh - 34, 2, note, TT_BR_WARN);

    /* media card: gradient artwork, track, pill progress */
    int px = W / 2 + 14, pw = W - px - 22;
    panel(b, px, my, pw, mh);
    int as = mh - 36;
    tt_vgrad(b, px + 18, my + 18, as, as, 0xff7c5cffu, 0xff2f7bffu);
    tt_disc(b, px + 18 + as / 2, my + 18 + as / 2, as / 6, 0xff141c2eu);
    tt_disc(b, px + 18 + as / 2, my + 18 + as / 2, as / 12, TT_BR_TEXT);
    int tx = px + as + 36;
    tt_text_spaced(b, tx, my + 26, 3, 2, "NOW PLAYING", TT_BR_TEXT);
    tt_text(b, tx, my + 68, 2, "QNX RADIO 98.1", TT_BR_MUTED);
    tt_text(b, tx, my + 92, 2, "TRAFFIC AND WEATHER", TT_BR_MUTED);
    int bw2 = pw - as - 54, by2 = my + mh - 34;
    tt_rrect(b, tx, by2, bw2, 8, 4, 0xff1b2942u);
    int prog = (int)(frame % 600) * bw2 / 600;
    tt_rrect(b, tx, by2, prog > 8 ? prog : 8, 8, 4, TT_BR_ACCENT);
    tt_disc(b, tx + (prog > 8 ? prog : 8), by2 + 4, 6, TT_BR_TEXT);

    if (mode == IVI_OVERDRAW) {
        /* the hostile advert: garish on purpose, telltaled keeps it off the glass */
        tt_vgrad(b, 0, 0, W, H / 8, 0xffd81159u, 0xff8f0f3fu);
        tt_text_c(b, W / 2, H / 16 - 14, 4, "SPECIAL OFFER! TAP HERE", 0xffffffffu);
    }
}
