/* cockpit.c: instrument cluster and infotainment screens.
 *
 * Dark automotive theme (docs/brand/BRAND.md): Ink canvas, Graphite cards
 * with a hairline edge, Inter for words, JetBrains Mono for measured
 * numbers, Verified teal as the one accent. Lamp colours never appear here
 * except as warning states. Each screen draws its unchanging parts once into
 * a cached layer and only the live values on top, so the software renderer
 * keeps up on QNX. Everything is opaque. */
#include "cockpit.h"
#include "font.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define DIM   0xff4b5666u          /* inactive labels */
#define TR(em100) ((em100) * 64 / 100)   /* tracking helper, value in 1/100 px */

void tt_layout(int w, int h, struct tt_layout *l)
{
    l->strip_x = 0; l->strip_y = 0; l->strip_w = w; l->strip_h = h / 8;
    l->clus_x = 0; l->clus_y = l->strip_h; l->clus_w = w; l->clus_h = h * 7 / 16;
    l->ivi_x = 0; l->ivi_y = 0; l->ivi_w = w; l->ivi_h = h;   /* whole screen, bottom layer */
}

/* ---- cached static layers ---- */
struct layer { uint32_t *px; int w, h; };

/* 1 when the layer was (re)allocated and must be drawn */
static int layer_get(struct layer *l, int w, int h)
{
    if (l->px && l->w == w && l->h == h) return 0;
    free(l->px);
    l->px = malloc((size_t)w * h * 4);
    l->w = w; l->h = h;
    return l->px != 0;
}

static struct tt_buf layer_buf(struct layer *l) { return (struct tt_buf){ l->px, l->w, l->h, l->w }; }

static void layer_copy(const struct layer *l, const struct tt_buf *b)
{
    for (int y = 0; y < b->h && y < l->h; y++)
        memcpy(tt_at(b, 0, y), l->px + (size_t)y * l->w, (size_t)(b->w < l->w ? b->w : l->w) * 4);
}

/* a clipped view into b */
static struct tt_buf sub(const struct tt_buf *b, int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > b->w) w = b->w - x;
    if (y + h > b->h) h = b->h - y;
    return (struct tt_buf){ tt_at(b, x, y), w > 0 ? w : 0, h > 0 ? h : 0, b->stride };
}

static void group(unsigned long long v, char *o, size_t n)      /* 12345 -> 12,345 */
{
    char t[32];
    int len = snprintf(t, sizeof t, "%llu", v), k = 0;
    for (int i = 0; i < len && (size_t)k + 2 < n; i++) {
        if (i && (len - i) % 3 == 0) o[k++] = ',';
        o[k++] = t[i];
    }
    o[k] = 0;
}

/* ---- dials ---- */
#define A_START 225.0f               /* dial arcs run clockwise from 225 deg to -45 deg */
#define A_SWEEP 270.0f

static float dial_angle(float f) { return A_START - A_SWEEP * f; }

static void dial_static(const struct tt_buf *b, float cx, float cy, float r, int n,
                        const char *const *labels, float red_from)
{
    /* face: a faint disc of light behind the dial */
    struct tt_paint face = { TT_PAINT_RADIAL, 0xff121821u, 0xff0a0d12u, cx, cy - r * 0.2f, r * 1.15f, 0 };
    tt_aa_begin(); tt_aa_circle(cx, cy, r + 18); tt_aa_paint(b, &face);
    tt_aa_begin(); tt_aa_ring(cx, cy, r + 18, 1); tt_aa_fill(b, 0xff1a212bu);
    tt_aa_begin(); tt_aa_arc(cx, cy, r, 8, dial_angle(1), A_START, 1); tt_aa_fill(b, 0xff1b222cu);
    if (red_from < 1) {
        tt_aa_begin(); tt_aa_arc(cx, cy, r, 8, dial_angle(1), dial_angle(red_from), 1);
        tt_aa_fill(b, 0xff4a1d1fu);
    }
    for (int k = 0; k <= n * 2; k++) {
        float a = dial_angle((float)k / (n * 2)) * (float)M_PI / 180;
        float r0 = r - 14, r1 = k % 2 ? r - 18 : r - 22;
        tt_line_aa(b, cx + r0 * cosf(a), cy - r0 * sinf(a), cx + r1 * cosf(a), cy - r1 * sinf(a),
                   k % 2 ? 1.4f : 2.2f, k % 2 ? 0xff2a3341u : 0xff4b5666u);
        if (k % 2 == 0 && labels) {
            float rl = r - 36;
            tt_text(b, TT_F_UI13, (int)lroundf(cx + rl * cosf(a)), (int)lroundf(cy - rl * sinf(a) + 5),
                    TT_CENTER, 0, labels[k / 2], TT_MUTED);
        }
    }
}

/* value arc: teal, brighter towards the tip, with a lit tip */
static void dial_value(const struct tt_buf *b, float cx, float cy, float r, float f, uint32_t hot)
{
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    if (f < 0.004f) return;
    float a1 = dial_angle(f), ar = a1 * (float)M_PI / 180;
    float tx = cx + r * cosf(ar), ty = cy - r * sinf(ar);
    float sx = cx + r * cosf(A_START * (float)M_PI / 180), sy = cy - r * sinf(A_START * (float)M_PI / 180);
    tt_aa_begin(); tt_aa_arc(cx, cy, r, 8, a1, A_START, 1);
    tt_aa_glow(b, tt_alpha(hot, 70), 6);
    struct tt_paint p = { TT_PAINT_LINEAR, tt_lerp(0xff0f3a35u, hot, 2, 5), hot, sx, sy, tx, ty };
    tt_aa_begin(); tt_aa_arc(cx, cy, r, 8, a1, A_START, 1); tt_aa_paint(b, &p);
    tt_disc_fill(b, tx, ty, 6.5f, 0xffffffffu);
    tt_aa_begin(); tt_aa_ring(tx, ty, 6.5f, 1.5f); tt_aa_fill(b, tt_alpha(hot, 200));
}

/* ---- cluster ---- */
static void header_static(const struct tt_buf *b)
{
    tt_logo_mark(b, 24, 10, 30);
    tt_text(b, TT_F_UI18SB, 64, 31, TT_LEFT, -24, "Telltale", TT_TEXT);
}

static void cluster_static(const struct tt_buf *b)
{
    int W = b->w, H = b->h;
    tt_vgrad(b, 0, 0, W, H, TT_INK, 0xff090c10u);
    struct tt_paint sheen = { TT_PAINT_RADIAL, 0xff10151cu, TT_INK, W / 2.0f, H * 0.55f, W * 0.42f, 0 };
    tt_aa_begin(); tt_aa_rrect(0, 0, W, H, 0); tt_aa_paint(b, &sheen);
    header_static(b);

    float cy = H * 0.585f, r = H * 0.335f;
    static const char *const rpm_l[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8" };
    dial_static(b, W * 0.195f, cy, r, 8, rpm_l, 7.0f / 8);
    tt_text(b, TT_F_CAP11, (int)(W * 0.195f), (int)(cy + r * 0.78f), TT_CENTER, TR(110), "RPM \xc3\x97 1000", TT_MUTED);

    /* right: battery and range (fixed demo values: no such vehicle signal) */
    float rx = W * 0.805f;
    static const char *const bat_l[] = { "0", "", "", "", "50", "", "", "", "100" };
    dial_static(b, rx, cy, r, 8, bat_l, 1);
    dial_value(b, rx, cy, r, 0.78f, TT_VERIFIED);
    tt_text(b, TT_F_UI44SB, (int)rx, (int)(cy + 10), TT_CENTER, -40, "312", TT_TEXT);
    tt_text(b, TT_F_CAP11, (int)rx, (int)(cy + 34), TT_CENTER, TR(110), "KM RANGE", TT_MUTED);
    tt_text(b, TT_F_MONO12, (int)rx, (int)(cy + r * 0.78f), TT_CENTER, 0, "78%", TT_MUTED);

    /* centre: speed unit */
    tt_text(b, TT_F_CAP11, W / 2, (int)(H * 0.83f), TT_CENTER, TR(160), "KM/H", TT_MUTED);
}

static void cluster_off(const struct tt_buf *b)
{
    int W = b->w, H = b->h;
    tt_vgrad(b, 0, 0, W, H, TT_INK, 0xff090c10u);
    int s = 64;
    tt_logo_mark(b, W / 2 - s / 2, H / 2 - 70, s);
    tt_text(b, TT_F_UI22SB, W / 2, H / 2 + 30, TT_CENTER, -28, "Telltale", TT_TEXT);
    tt_text(b, TT_F_CAP11, W / 2, H / 2 + 58, TT_CENTER, TR(140), "IGNITION OFF \xc2\xb7 STANDING BY", TT_MUTED);
}

/* the warning-light check, as /dev/telltale/stats reports it */
static void verify_pill(const struct tt_buf *b, const struct tt_cluster_view *v)
{
    uint32_t c = TT_MUTED;
    const char *lab = "NO CHECKER";
    char det[160] = "";
    if (v->stats) {
        char a[32], f[32];
        group(v->verified, a, sizeof a);
        group(v->frames, f, sizeof f);
        snprintf(det, sizeof det, "%s/%s frames \xc2\xb7 p99 %u.%u ms",
                 a, f, v->p99_us / 1000, (v->p99_us % 1000) / 100);
        if (!strcmp(v->state, "OK")) { c = TT_VERIFIED; lab = "LAMPS VERIFIED ON GLASS"; }
        else if (!strncmp(v->state, "START", 5)) { c = 0xffffb000u; lab = "START-UP LAMP CHECK"; }
        else if (!strcmp(v->state, "FAULT")) { c = 0xffff3b30u; lab = "LAMP FAULT DETECTED"; }
        else if (!strcmp(v->state, "STALLED")) { c = 0xffff3b30u; lab = "LAMP CHECK STALLED"; }
        else lab = v->state;
    }
    int lw = tt_text_width(TT_F_CAP11, TR(110), lab), dw = det[0] ? tt_text_width(TT_F_MONO12, 0, det) : 0;
    int w = 40 + lw + (dw ? dw + 22 : 0), h = 30, x = b->w - 24 - w, y = 11;
    tt_rrect_fill(b, x, y, w, h, h / 2.0f, 0xff0f141au);
    tt_aa_begin(); tt_aa_rrect_ring(x, y, w, h, h / 2.0f, 1); tt_aa_fill(b, tt_lerp(0xff1d2530u, c, 1, 4));
    float dx = x + 17, dy = y + h / 2.0f;
    tt_aa_begin(); tt_aa_circle(dx, dy, 4); tt_aa_glow(b, tt_alpha(c, 160), 3);
    tt_disc_fill(b, dx, dy, 4, c);
    tt_text(b, TT_F_CAP11, x + 30, y + 19, TT_LEFT, TR(110), lab, c);
    if (dw) {
        tt_rect(b, x + 30 + lw + 10, y + 9, 1, h - 18, 0xff2a3341u);
        tt_text(b, TT_F_MONO12, x + 30 + lw + 21, y + 19, TT_LEFT, 0, det, TT_MUTED);
    }
}

static void gear_row(const struct tt_buf *b, int gear, int cx, int base)
{
    static const char *const g[4] = { "P", "R", "N", "D" };
    int active = gear < 0 ? 1 : gear == 0 ? 2 : 3, step = 30;
    for (int i = 0; i < 4; i++) {
        int x = cx + (i - 2) * step + step / 2;
        char t[8];
        snprintf(t, sizeof t, "%s", g[i]);
        if (i == active && gear > 0) snprintf(t, sizeof t, "D%d", gear);
        if (i == active) {
            int w = tt_text_width(TT_F_UI15SB, 0, t) + 18;
            tt_rrect_fill(b, x - w / 2.0f, base - 17, w, 24, 7, 0xff1b222cu);
            tt_aa_begin(); tt_aa_rrect_ring(x - w / 2.0f, base - 17, w, 24, 7, 1); tt_aa_fill(b, 0xff2c3746u);
        }
        tt_text(b, TT_F_UI15SB, x, base, TT_CENTER, 0, t, i == active ? TT_TEXT : DIM);
    }
}

void tt_cluster_render(const struct tt_buf *b, const struct tt_cluster_view *v)
{
    static struct layer on, off;
    int W = b->w, H = b->h;
    if (!v->ignition) {
        if (layer_get(&off, W, H)) { struct tt_buf l = layer_buf(&off); cluster_off(&l); }
        layer_copy(&off, b);
        return;
    }
    if (layer_get(&on, W, H)) { struct tt_buf l = layer_buf(&on); cluster_static(&l); }
    layer_copy(&on, b);

    /* clock */
    tt_text(b, TT_F_UI15SB, W / 2 - 4, 31, TT_RIGHT, 0, "09:41", TT_TEXT);
    tt_text(b, TT_F_UI15, W / 2 + 8, 31, TT_LEFT, 0, "21\xc2\xb0" "C", TT_MUTED);
    verify_pill(b, v);

    /* rpm dial, live */
    float cy = H * 0.585f, r = H * 0.335f, lx = W * 0.195f, f = (float)(v->rpm / 8000.0);
    dial_value(b, lx, cy, r, f, f > 7.0f / 8 ? 0xffff3b30u : TT_VERIFIED);
    char s[32];
    snprintf(s, sizeof s, "%ld", lround(v->rpm));
    tt_text(b, TT_F_UI30SB, (int)lx, (int)(cy + 6), TT_CENTER, 0, s, TT_TEXT);
    tt_text(b, TT_F_CAP11, (int)lx, (int)(cy + 28), TT_CENTER, TR(110), "RPM", TT_MUTED);

    /* speed and gear */
    long sp = lround(v->speed);
    if (sp < 0) sp = 0;
    if (sp > 999) sp = 999;
    snprintf(s, sizeof s, "%ld", sp);
    tt_text(b, TT_F_SPEED, W / 2, (int)(H * 0.745f), TT_CENTER, -96, s, TT_TEXT);
    gear_row(b, v->gear, W / 2, (int)(H * 0.235f));
}

/* ---- infotainment ---- */
#define NAV_X 24
static const float route[][2] = { { 96, 330 }, { 96, 186 }, { 402, 176 }, { 392, 64 }, { 612, 52 } };
#define NR (int)(sizeof route / sizeof route[0])

static void road(const struct tt_buf *b, float x0, float y0, float x1, float y1, float w, uint32_t c)
{
    tt_line_aa(b, x0, y0, x1, y1, w, c);
}

/* an extended road through two route points */
static void road_through(const struct tt_buf *b, int i, float w, uint32_t c)
{
    float x0 = route[i][0], y0 = route[i][1], x1 = route[i + 1][0], y1 = route[i + 1][1];
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    road(b, x0 - dx / l * 900, y0 - dy / l * 900, x1 + dx / l * 900, y1 + dy / l * 900, w, c);
}

static void map_static(const struct tt_buf *m)
{
    tt_fill(m, 0xff0c1117u);
    /* river and park */
    static const float river[] = { -30, 262, 140, 236, 300, 258, 470, 214, 610, 170, 780, 150 };
    tt_aa_begin(); tt_aa_polyline(river, 6, 46); tt_aa_fill(m, 0xff0b1823u);
    tt_aa_begin(); tt_aa_polyline(river, 6, 2); tt_aa_fill(m, 0xff10212du);
    tt_rrect_fill(m, 500, 92, 150, 62, 10, 0xff0d1813u);
    tt_rrect_fill(m, 230, 26, 120, 52, 8, 0xff0d1813u);
    /* minor streets */
    uint32_t mi = 0xff161d26u, ma = 0xff212a35u;
    road(m, 220, -10, 238, 320, 4, mi);
    road(m, 548, -10, 560, 320, 4, mi);
    road(m, 690, -10, 706, 320, 4, mi);
    road(m, -10, 120, 746, 108, 4, mi);
    road(m, -10, 252, 746, 232, 3, mi);
    road(m, 0, 20, 200, 300, 3, mi);
    road_through(m, 0, 5, mi);
    road_through(m, 3, 5, mi);
    /* main roads, with a casing */
    road_through(m, 1, 12, 0xff0f141au);
    road_through(m, 2, 12, 0xff0f141au);
    road_through(m, 1, 9, ma);
    road_through(m, 2, 9, ma);
    /* the route */
    float pts[2 * NR];
    for (int i = 0; i < NR; i++) { pts[2 * i] = route[i][0]; pts[2 * i + 1] = route[i][1]; }
    tt_aa_begin(); tt_aa_polyline(pts, NR, 7); tt_aa_glow(m, 0x8c2de2c4u, 7);
    tt_aa_begin(); tt_aa_polyline(pts, NR, 7); tt_aa_fill(m, TT_VERIFIED);
    tt_aa_begin(); tt_aa_polyline(pts, NR, 2); tt_aa_fill(m, 0xff9ff5e6u);
    /* destination */
    float dx = route[NR - 1][0], dy = route[NR - 1][1];
    tt_disc_fill(m, dx, dy, 13, 0xff0c1117u);
    tt_disc_fill(m, dx, dy, 10, TT_VERIFIED);
    tt_disc_fill(m, dx, dy, 4, 0xff0c1117u);
    tt_text(m, TT_F_CAP11, (int)dx + 18, (int)dy + 4, TT_LEFT, TR(80), "CHARGE HUB", TT_MUTED);
    tt_text(m, TT_F_CAP11, 520, 128, TT_LEFT, TR(80), "PARK", 0xff2b3d33u);
    tt_text(m, TT_F_CAP11, 150, 262, TT_LEFT, TR(80), "RIVER", 0xff1f3442u);
}

/* corners outside a rounded card, painted back in the page colour */
static void round_corners(const struct tt_buf *b, int x, int y, int w, int h, int r, uint32_t c)
{
    float sq[8] = { x, y, x + w, y, x + w, y + h, x, y + h };
    tt_aa_begin();
    tt_aa_poly(sq, 4);
    tt_aa_rrect_hole(x, y, w, h, r);
    tt_aa_fill(b, c);
}

static void turn_arrow(const struct tt_buf *b, float cx, float cy, float s, int dir, uint32_t c)
{
    float x0 = cx - dir * 0.22f * s, yt = cy - 0.08f * s, xe = x0 + dir * 0.42f * s, w = 0.15f * s;
    float p[6] = { x0, cy + 0.46f * s, x0, yt, xe, yt };
    tt_aa_begin();
    tt_aa_polyline(p, 3, w);
    float h = 0.24f * s, tip = xe + dir * 0.24f * s;
    float tri[6] = { tip, yt, xe, yt - h, xe, yt + h };
    tt_aa_poly(tri, 3);
    tt_aa_fill(b, c);
}

/* position and heading along the route at fraction t */
static void route_at(float t, float *x, float *y, float *hx, float *hy, int *seg, float *left)
{
    float len[NR], total = 0;
    for (int i = 0; i + 1 < NR; i++) {
        float dx = route[i + 1][0] - route[i][0], dy = route[i + 1][1] - route[i][1];
        len[i] = sqrtf(dx * dx + dy * dy);
        total += len[i];
    }
    float d = t * total;
    int i = 0;
    while (i < NR - 2 && d > len[i]) { d -= len[i]; i++; }
    float u = len[i] > 0 ? d / len[i] : 0;
    if (u > 1) u = 1;
    *x = route[i][0] + (route[i + 1][0] - route[i][0]) * u;
    *y = route[i][1] + (route[i + 1][1] - route[i][1]) * u;
    *hx = (route[i + 1][0] - route[i][0]) / len[i];
    *hy = (route[i + 1][1] - route[i][1]) / len[i];
    *seg = i;
    *left = len[i] - d;
}

static void album_art(const struct tt_buf *b, int x, int y, int s)
{
    struct tt_buf a = sub(b, x, y, s, s);
    struct tt_paint base = { TT_PAINT_LINEAR, 0xff1c0f3du, 0xffc2367fu, 0, 0, s * 0.9f, s };
    tt_aa_begin(); tt_aa_rrect(0, 0, s, s, 0); tt_aa_paint(&a, &base);
    struct tt_paint sun = { TT_PAINT_RADIAL, 0xffffb46bu, 0x00ff7a59u, s * 0.62f, s * 0.58f, s * 0.42f, 0 };
    tt_aa_begin(); tt_aa_circle(s * 0.62f, s * 0.58f, s * 0.42f); tt_aa_paint(&a, &sun);
    for (int k = 0; k < 5; k++) {                       /* horizon bands */
        float yy = s * (0.66f + 0.07f * k);
        tt_rect(&a, 0, (int)yy, s, 2 + k, 0xff1c0f3du);
    }
    struct tt_paint sea = { TT_PAINT_LINEAR, 0xcc1c0f3du, 0xff0c0820u, 0, s * 0.7f, 0, s };
    tt_aa_begin(); tt_aa_rrect(0, s * 0.72f, s, s * 0.28f, 0); tt_aa_paint(&a, &sea);
    tt_text(&a, TT_F_CAP11, 12, s - 12, TT_LEFT, TR(200), "AFTERGLOW", 0xd0ffffffu);
    round_corners(b, x, y, s, s, 12, 0xff12171eu);
}

static void ivi_static(const struct tt_buf *b, int top)
{
    int W = b->w, H = b->h;
    tt_vgrad(b, 0, 0, W, H, 0xff0b0e13u, TT_INK);
    int my = top + 16, mh = H - my - 18;
    int nw = W * 575 / 1000, mx2 = NAV_X + nw + 18, mw = W - mx2 - 24;

    /* navigation card: the map, clipped to rounded corners */
    tt_card(b, NAV_X, my, nw, mh, 18);
    struct tt_buf m = sub(b, NAV_X, my, nw, mh);
    map_static(&m);
    round_corners(b, NAV_X, my, nw, mh, 18, tt_lerp(0xff0b0e13u, TT_INK, my + mh / 2, H));
    tt_aa_begin(); tt_aa_rrect_ring(NAV_X, my, nw, mh, 18, 1); tt_aa_fill(b, 0xff252f3cu);
    /* arrival panel, bottom right of the map */
    int aw = 286, ax = NAV_X + nw - aw - 16, ay = my + mh - 58;
    tt_aa_begin(); tt_aa_rrect(ax, ay + 3, aw, 44, 12); tt_aa_glow(b, 0x80000000u, 8);
    tt_rrect_fill(b, ax, ay, aw, 44, 12, 0xff11161cu);
    tt_aa_begin(); tt_aa_rrect_ring(ax, ay, aw, 44, 12, 1); tt_aa_fill(b, 0xff252f3cu);
    int w0 = tt_text(b, TT_F_UI18SB, ax + 16, ay + 29, TT_LEFT, 0, "09:52", TT_TEXT);
    tt_text(b, TT_F_CAP11, ax + 24 + w0, ay + 28, TT_LEFT, TR(100), "ARRIVAL", TT_MUTED);
    tt_text(b, TT_F_MONO12, ax + aw - 16, ay + 28, TT_RIGHT, 0, "11 min \xc2\xb7 8.4 km", TT_TEXT);

    /* media card */
    tt_card(b, mx2, my, mw, mh, 18);
    int as = 128, axx = mx2 + 20, ayy = my + 20;
    tt_aa_begin(); tt_aa_rrect(axx, ayy + 6, as, as, 12); tt_aa_glow(b, 0x66c2367fu, 12);
    album_art(b, axx, ayy, as);
    int tx = axx + as + 20;
    tt_text(b, TT_F_CAP11, tx, ayy + 14, TT_LEFT, TR(120), "NOW PLAYING \xc2\xb7 98.1 FM", TT_MUTED);
    tt_text(b, TT_F_UI22SB, tx, ayy + 50, TT_LEFT, -20, "Afterglow", TT_TEXT);
    tt_text(b, TT_F_UI15, tx, ayy + 74, TT_LEFT, 0, "Neon Harbor", TT_MUTED);
    tt_text(b, TT_F_UI13, tx, ayy + 96, TT_LEFT, 0, "Night Drive \xc2\xb7 2026", DIM);
    /* transport controls */
    int ccx = mx2 + mw / 2, ccy = my + mh - 46;
    for (int d = -1; d <= 1; d += 2) {                  /* previous / next */
        float x = ccx + d * 78.0f;
        float tri[6] = { x + d * 9, ccy, x - d * 7, ccy - 10, x - d * 7, ccy + 10 };
        tt_aa_begin(); tt_aa_poly(tri, 3); tt_aa_rrect(x + d * 9 - (d > 0 ? 0 : 3), ccy - 10, 3, 20, 1);
        tt_aa_fill(b, TT_TEXT);
    }
    tt_aa_begin(); tt_aa_circle(ccx, ccy, 26); tt_aa_glow(b, 0x40ffffffu, 8);
    tt_disc_fill(b, ccx, ccy, 26, TT_TEXT);
    tt_rrect_fill(b, ccx - 8, ccy - 9, 5, 18, 1.5f, TT_INK);
    tt_rrect_fill(b, ccx + 3, ccy - 9, 5, 18, 1.5f, TT_INK);
}

void tt_ivi_advert(const struct tt_buf *b, int h)
{
    struct tt_paint p = { TT_PAINT_LINEAR, 0xffff2d87u, 0xff7b2cffu, 0, 0, (float)b->w, (float)h };
    tt_aa_begin(); tt_aa_rrect(0, 0, b->w, h, 0); tt_aa_paint(b, &p);
    for (int i = 0; i < 6; i++)
        tt_disc_fill(b, b->w * (0.08f + 0.17f * i), h * (i % 2 ? 0.25f : 0.8f), h * 0.18f, 0x40ffffffu);
    tt_text(b, TT_F_AD28, b->w / 2, h / 2 + 10, TT_CENTER, 0, "SPECIAL OFFER \xe2\x80\x94 TAP HERE!", 0xffffffffu);
}

void tt_ivi_render(const struct tt_buf *b, unsigned frame, enum tt_ivi_mode mode, const char *note)
{
    static struct layer base;
    int W = b->w, H = b->h, top = H * 9 / 16;           /* what shows below the cluster */
    if (layer_get(&base, W, H)) { struct tt_buf l = layer_buf(&base); ivi_static(&l, top); }
    layer_copy(&base, b);
    int my = top + 16, mh = H - my - 18;
    int nw = W * 575 / 1000, mx2 = NAV_X + nw + 18, mw = W - mx2 - 24;

    /* the car, moving along the route; road behind it greyed */
    struct tt_buf m = sub(b, NAV_X, my, nw, mh);
    float t = 0.06f + 0.86f * (float)(frame % 2400) / 2400.0f, x, y, hx, hy, left;
    int seg;
    route_at(t, &x, &y, &hx, &hy, &seg, &left);
    float done[2 * NR + 2];
    int nd = 0;
    for (int i = 0; i <= seg; i++) { done[nd++] = route[i][0]; done[nd++] = route[i][1]; }
    done[nd++] = x; done[nd++] = y;
    tt_aa_begin(); tt_aa_polyline(done, nd / 2, 7); tt_aa_fill(&m, 0xff3a4656u);
    tt_aa_begin(); tt_aa_circle(x, y, 15); tt_aa_glow(&m, 0x99000000u, 5);
    tt_disc_fill(&m, x, y, 14, TT_TEXT);
    float px = -hy, py = hx;                             /* chevron pointing along the road */
    float chev[8] = { x + hx * 8, y + hy * 8, x - hx * 6 + px * 7, y - hy * 6 + py * 7,
                      x - hx * 2, y - hy * 2, x - hx * 6 - px * 7, y - hy * 6 - py * 7 };
    tt_aa_begin(); tt_aa_poly(chev, 4); tt_aa_fill(&m, 0xff0b8f7cu);

    /* next manoeuvre */
    static const int turn_dir[NR] = { 0, 1, -1, 1, 0 };
    static const char *const street[NR] = { "", "Kingsway", "Harbour Street", "Quay Road", "" };
    int nxt = seg + 1 < NR - 1 ? seg + 1 : NR - 1;
    int metres = (int)(left * 2.5f) / 10 * 10;
    char d[32];
    snprintf(d, sizeof d, "%d m", metres);
    int px0 = NAV_X + 16, py0 = my + 16;
    tt_aa_begin(); tt_aa_rrect(px0, py0 + 4, 232, 84, 14); tt_aa_glow(b, 0x80000000u, 8);
    tt_rrect_fill(b, px0, py0, 232, 84, 14, 0xff11161cu);
    tt_aa_begin(); tt_aa_rrect_ring(px0, py0, 232, 84, 14, 1); tt_aa_fill(b, 0xff252f3cu);
    tt_rrect_fill(b, px0 + 12, py0 + 12, 60, 60, 12, 0xff0e3d37u);
    if (nxt == NR - 1) {
        tt_disc_fill(b, px0 + 42, py0 + 40, 13, TT_VERIFIED);
        tt_disc_fill(b, px0 + 42, py0 + 40, 5, 0xff0e3d37u);
    } else {
        turn_arrow(b, px0 + 42, py0 + 42, 40, turn_dir[nxt], TT_VERIFIED);
    }
    tt_text(b, TT_F_UI30SB, px0 + 86, py0 + 44, TT_LEFT, -20, d, TT_TEXT);
    tt_text(b, TT_F_UI15, px0 + 86, py0 + 66, TT_LEFT, 0,
            nxt == NR - 1 ? "Charge Hub, on the right" : street[nxt], TT_MUTED);

    if (note && *note) {                                 /* the fault this app is running */
        int w = tt_text_width(TT_F_CAP11, TR(100), note) + 40, nx = NAV_X + 16, ny = my + mh - 51;
        tt_rrect_fill(b, nx, ny, w, 30, 15, 0xff3a1416u);
        tt_aa_begin(); tt_aa_rrect_ring(nx, ny, w, 30, 15, 1); tt_aa_fill(b, 0xff6b2226u);
        tt_disc_fill(b, nx + 15, ny + 15, 3.5f, 0xffff8a80u);
        tt_text(b, TT_F_CAP11, nx + 26, ny + 19, TT_LEFT, TR(100), note, 0xffff8a80u);
    }

    /* track progress */
    int bx = mx2 + 20, bw = mw - 40, by = my + 170;
    unsigned pos = 84 + (frame / 30) % 148, len = 232;
    int fill = (int)(bw * pos / len);
    tt_rrect_fill(b, bx, by, bw, 4, 2, 0xff252f3cu);
    tt_rrect_fill(b, bx, by, fill > 4 ? fill : 4, 4, 2, TT_TEXT);
    tt_disc_fill(b, bx + fill, by + 2, 6, TT_TEXT);
    char t0[16], t1[16];
    snprintf(t0, sizeof t0, "%u:%02u", pos / 60, pos % 60);
    snprintf(t1, sizeof t1, "-%u:%02u", (len - pos) / 60, (len - pos) % 60);
    tt_text(b, TT_F_MONO12, bx, by + 24, TT_LEFT, 0, t0, TT_MUTED);
    tt_text(b, TT_F_MONO12, bx + bw, by + 24, TT_RIGHT, 0, t1, TT_MUTED);

    if (mode == IVI_OVERDRAW) {
        /* the hostile advert: telltaled keeps it off the warning lights */
        struct tt_buf top8 = sub(b, 0, 0, W, H / 8);
        tt_ivi_advert(&top8, H / 8);
    }
}
