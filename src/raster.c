/* raster.c: anti-aliased software renderer.
 *
 * Shapes become polygons; polygon edges are rasterised by signed-area
 * accumulation (the font-rs method): every edge adds its exact area
 * coverage to the cells it crosses, and a running sum along each row turns
 * that into per-pixel coverage. Coverage is then blended in the paint's
 * colour over the opaque buffer. No supersampling, no floating state kept
 * between calls, deterministic for a given input. */
#include "raster.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int ch(uint32_t c, int sh) { return (int)((c >> sh) & 0xff); }

void tt_rect(const struct tt_buf *b, int x, int y, int w, int h, uint32_t c)
{
    int x0 = clampi(x, 0, b->w), x1 = clampi(x + w, 0, b->w);
    int y0 = clampi(y, 0, b->h), y1 = clampi(y + h, 0, b->h);
    c |= 0xff000000u;
    for (int j = y0; j < y1; j++) {
        uint32_t *p = tt_at(b, 0, j);
        for (int i = x0; i < x1; i++)
            p[i] = c;
    }
}

void tt_fill(const struct tt_buf *b, uint32_t c) { tt_rect(b, 0, 0, b->w, b->h, c); }

uint32_t tt_lerp(uint32_t a, uint32_t b, int num, int den)
{
    if (den <= 0) return a;
    if (num < 0) num = 0;
    if (num > den) num = den;
    uint32_t o = 0;
    for (int sh = 24; sh >= 0; sh -= 8)
        o |= (uint32_t)(ch(a, sh) + (ch(b, sh) - ch(a, sh)) * num / den) << sh;
    return o;
}

/* fg over bg with coverage a (0..255); result opaque */
static inline uint32_t mix(uint32_t fg, uint32_t bg, int a)
{
    if (a >= 255) return fg | 0xff000000u;
    if (a <= 0) return bg | 0xff000000u;
    uint32_t o = 0xff000000u;
    for (int sh = 16; sh >= 0; sh -= 8)
        o |= (uint32_t)((ch(fg, sh) * a + ch(bg, sh) * (255 - a) + 127) / 255) << sh;
    return o;
}

uint32_t tt_blend(uint32_t fg, uint32_t bg) { return mix(fg, bg, ch(fg, 24)); }

void tt_vgrad(const struct tt_buf *b, int x, int y, int w, int h, uint32_t top, uint32_t bot)
{
    for (int j = 0; j < h; j++)
        tt_rect(b, x, y + j, w, 1, tt_lerp(top, bot, j, h > 1 ? h - 1 : 1));
}

void tt_mask_blend(const struct tt_buf *b, int x, int y, const uint8_t *m, int mw, int mh,
                   int ms, uint32_t c)
{
    int A = ch(c, 24);
    for (int j = 0; j < mh; j++) {
        int yy = y + j;
        if (yy < 0 || yy >= b->h) continue;
        uint32_t *p = tt_at(b, 0, yy);
        const uint8_t *r = m + (long)j * ms;
        for (int i = 0; i < mw; i++) {
            int xx = x + i;
            if (xx < 0 || xx >= b->w || !r[i]) continue;
            p[xx] = mix(c, p[xx], A == 255 ? r[i] : (r[i] * A + 127) / 255);
        }
    }
}

/* ---- path collection ---- */
struct seg { float x0, y0, x1, y1; };
static struct seg *segs;
static int nseg, capseg;
static float bx0, by0, bx1, by1;
static float *pts;
static int cappts;

void tt_aa_begin(void)
{
    nseg = 0;
    bx0 = by0 = 1e30f;
    bx1 = by1 = -1e30f;
}

static void add_seg(float x0, float y0, float x1, float y1)
{
    if (nseg == capseg) {
        capseg = capseg ? capseg * 2 : 1024;
        segs = realloc(segs, (size_t)capseg * sizeof *segs);
    }
    segs[nseg++] = (struct seg){ x0, y0, x1, y1 };
    bx0 = fminf(bx0, fminf(x0, x1)); bx1 = fmaxf(bx1, fmaxf(x0, x1));
    by0 = fminf(by0, fminf(y0, y1)); by1 = fmaxf(by1, fmaxf(y0, y1));
}

/* closed contour; sign +1 fills, -1 cuts (orientation is normalised) */
static void contour(const float *xy, int n, int sign)
{
    if (n < 3) return;
    double area = 0;
    for (int i = 0; i < n; i++) {
        int k = (i + 1) % n;
        area += (double)xy[2 * i] * xy[2 * k + 1] - (double)xy[2 * k] * xy[2 * i + 1];
    }
    int fwd = (area >= 0) == (sign > 0);
    for (int i = 0; i < n; i++) {
        int a = fwd ? i : n - 1 - i, k = fwd ? (a + 1) % n : (a + n - 1) % n;
        add_seg(xy[2 * a], xy[2 * a + 1], xy[2 * k], xy[2 * k + 1]);
    }
}

static float *scratch(int n)
{
    if (n * 2 > cappts) {
        cappts = n * 2 + 256;
        pts = realloc(pts, (size_t)cappts * sizeof *pts);
    }
    return pts;
}

static int steps_for(float r, float sweep_deg)
{
    int n = (int)ceilf(fabsf(sweep_deg) / 360.0f * 2.0f * (float)M_PI * r / 1.5f);
    return n < 6 ? 6 : n > 1440 ? 1440 : n;
}

void tt_aa_poly(const float *xy, int n) { contour(xy, n, 1); }

static void circle_sign(float cx, float cy, float r, int sign)
{
    if (r <= 0) return;
    int n = steps_for(r, 360);
    float *p = scratch(n);
    for (int i = 0; i < n; i++) {
        double a = 2 * M_PI * i / n;
        p[2 * i] = cx + r * (float)cos(a);
        p[2 * i + 1] = cy + r * (float)sin(a);
    }
    contour(p, n, sign);
}

void tt_aa_circle(float cx, float cy, float r) { circle_sign(cx, cy, r, 1); }

void tt_aa_ring(float cx, float cy, float r, float t)
{
    circle_sign(cx, cy, r, 1);
    circle_sign(cx, cy, r - t, -1);
}

static void rrect_sign(float x, float y, float w, float h, float r, int sign)
{
    if (w <= 0 || h <= 0) return;
    float rm = fminf(w, h) / 2;
    if (r > rm) r = rm;
    if (r < 0) r = 0;
    int q = r > 0.5f ? steps_for(r, 90) : 0, n = 4 * (q + 1);
    float *p = scratch(n);
    const float cx[4] = { x + w - r, x + r, x + r, x + w - r };
    const float cy[4] = { y + r, y + r, y + h - r, y + h - r };
    int k = 0;
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= q; i++) {
            double a = (c * 90.0 + (q ? 90.0 * i / q : 45.0)) * M_PI / 180.0;   /* y up */
            p[k++] = cx[c] + r * (float)cos(a);
            p[k++] = cy[c] - r * (float)sin(a);
        }
    contour(p, n, sign);
}

void tt_aa_rrect(float x, float y, float w, float h, float r) { rrect_sign(x, y, w, h, r, 1); }

void tt_aa_rrect_hole(float x, float y, float w, float h, float r) { rrect_sign(x, y, w, h, r, -1); }

void tt_aa_rrect_ring(float x, float y, float w, float h, float r, float t)
{
    rrect_sign(x, y, w, h, r, 1);
    rrect_sign(x + t, y + t, w - 2 * t, h - 2 * t, r - t, -1);
}

void tt_aa_capsule(float x0, float y0, float x1, float y1, float width)
{
    float R = width / 2, dx = x1 - x0, dy = y1 - y0;
    if (dx * dx + dy * dy < 1e-6f) { tt_aa_circle(x0, y0, R); return; }
    double phi = atan2(dy, dx);
    int m = steps_for(R, 180);
    float *p = scratch(2 * (m + 1));
    int k = 0;
    for (int i = 0; i <= m; i++) {               /* round end at p1, facing forward */
        double a = phi - M_PI / 2 + M_PI * i / m;
        p[k++] = x1 + R * (float)cos(a); p[k++] = y1 + R * (float)sin(a);
    }
    for (int i = 0; i <= m; i++) {               /* round end at p0, facing back */
        double a = phi + M_PI / 2 + M_PI * i / m;
        p[k++] = x0 + R * (float)cos(a); p[k++] = y0 + R * (float)sin(a);
    }
    contour(p, 2 * (m + 1), 1);
}

void tt_aa_polyline(const float *xy, int n, float width)
{
    float tmp[4];
    for (int i = 0; i + 1 < n; i++) {
        memcpy(tmp, xy + 2 * i, sizeof tmp);
        tt_aa_capsule(tmp[0], tmp[1], tmp[2], tmp[3], width);
    }
}

void tt_aa_arc(float cx, float cy, float r, float width, float a0, float a1, int caps)
{
    while (a1 < a0) a1 += 360;
    float sweep = a1 - a0, ro = r + width / 2, ri = r - width / 2;
    if (sweep >= 360) { tt_aa_ring(cx, cy, ro, width); return; }
    int m = steps_for(ro, sweep);
    float *p = scratch(2 * (m + 1));
    int k = 0;
    for (int i = 0; i <= m; i++) {
        double a = (a0 + sweep * i / m) * M_PI / 180;
        p[k++] = cx + ro * (float)cos(a); p[k++] = cy - ro * (float)sin(a);
    }
    for (int i = m; i >= 0; i--) {
        double a = (a0 + sweep * i / m) * M_PI / 180;
        p[k++] = cx + ri * (float)cos(a); p[k++] = cy - ri * (float)sin(a);
    }
    contour(p, 2 * (m + 1), 1);
    if (caps) {
        double e0 = a0 * M_PI / 180, e1 = a1 * M_PI / 180;
        tt_aa_circle(cx + r * (float)cos(e0), cy - r * (float)sin(e0), width / 2);
        tt_aa_circle(cx + r * (float)cos(e1), cy - r * (float)sin(e1), width / 2);
    }
}

/* ---- coverage ---- */
static float *acc;
static uint8_t *cov;
static size_t capacc, capcov;

/* signed-area accumulation of one edge into rows of stride S, width W */
static void acc_line(float *a, int W, int H, int S, float x0, float y0, float x1, float y1)
{
    if (fabsf(y0 - y1) < 1e-7f) return;
    float dir = 1;
    if (y0 > y1) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; dir = -1; }
    float dxdy = (x1 - x0) / (y1 - y0), x = x0;
    if (y0 < 0) x -= y0 * dxdy;
    int ys = y0 < 0 ? 0 : (int)y0, ye = (int)ceilf(y1);
    if (ye > H) ye = H;
    for (int y = ys; y < ye; y++) {
        float *row = a + (long)y * S;
        float dy = fminf((float)(y + 1), y1) - fmaxf((float)y, y0);
        float xn = x + dxdy * dy, d = dy * dir;
        float xa = fminf(x, xn), xb = fmaxf(x, xn);
        xa = fminf(fmaxf(xa, 0), (float)W);
        xb = fminf(fmaxf(xb, 0), (float)W);
        float xaf = floorf(xa);
        int x0i = (int)xaf, x1i = (int)ceilf(xb);
        if (x1i <= x0i + 1) {
            float xmf = 0.5f * (xa + xb) - xaf;
            row[x0i] += d - d * xmf;
            row[x0i + 1] += d * xmf;
        } else {
            float s = 1.0f / (xb - xa), x0f = xa - xaf;
            float a0 = 0.5f * s * (1 - x0f) * (1 - x0f);
            float x1f = xb - ceilf(xb) + 1, am = 0.5f * s * x1f * x1f;
            row[x0i] += d * a0;
            if (x1i == x0i + 2) {
                row[x0i + 1] += d * (1 - a0 - am);
            } else {
                float a1 = s * (1.5f - x0f);
                row[x0i + 1] += d * (a1 - a0);
                for (int xi = x0i + 2; xi < x1i - 1; xi++) row[xi] += d * s;
                float a2 = a1 + (float)(x1i - x0i - 3) * s;
                row[x1i - 1] += d * (1 - a2 - am);
            }
            row[x1i] += d * am;
        }
        x = xn;
    }
}

/* rasterise the collected path into cov[] over the box (ox,oy,W,H), which
 * is the path's bounds grown by pad and clipped to clip (w x h) */
static int resolve(int clipw, int cliph, int pad, int *ox, int *oy, int *W, int *H)
{
    if (!nseg) return 0;
    int x0 = (int)floorf(bx0) - pad, y0 = (int)floorf(by0) - pad;
    int x1 = (int)ceilf(bx1) + 1 + pad, y1 = (int)ceilf(by1) + 1 + pad;
    if (!pad) {
        x0 = clampi(x0, 0, clipw); x1 = clampi(x1, 0, clipw);
        y0 = clampi(y0, 0, cliph); y1 = clampi(y1, 0, cliph);
    }
    int w = x1 - x0, h = y1 - y0, S = w + 2;
    if (w <= 0 || h <= 0) return 0;
    size_t na = (size_t)S * h, nc = (size_t)w * h;
    if (na > capacc) { capacc = na; acc = realloc(acc, na * sizeof *acc); }
    if (nc > capcov) { capcov = nc; cov = realloc(cov, nc); }
    if (!acc || !cov) return 0;
    memset(acc, 0, na * sizeof *acc);
    for (int i = 0; i < nseg; i++)
        acc_line(acc, w, h, S, segs[i].x0 - x0, segs[i].y0 - y0, segs[i].x1 - x0, segs[i].y1 - y0);
    for (int j = 0; j < h; j++) {
        float s = 0;
        const float *r = acc + (long)j * S;
        uint8_t *o = cov + (long)j * w;
        for (int i = 0; i < w; i++) {
            s += r[i];
            float c = fabsf(s);
            o[i] = c >= 1 ? 255 : (uint8_t)(c * 255 + 0.5f);
        }
    }
    *ox = x0; *oy = y0; *W = w; *H = h;
    return 1;
}

static uint32_t paint_at(const struct tt_paint *p, float x, float y)
{
    if (p->kind == TT_PAINT_SOLID) return p->c0;
    float t;
    if (p->kind == TT_PAINT_LINEAR) {
        float dx = p->x1 - p->x0, dy = p->y1 - p->y0, l2 = dx * dx + dy * dy;
        t = l2 > 0 ? ((x - p->x0) * dx + (y - p->y0) * dy) / l2 : 0;
    } else {
        float dx = x - p->x0, dy = y - p->y0;
        t = p->x1 > 0 ? sqrtf(dx * dx + dy * dy) / p->x1 : 0;
    }
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return tt_lerp(p->c0, p->c1, (int)(t * 1024 + 0.5f), 1024);
}

void tt_aa_paint(const struct tt_buf *b, const struct tt_paint *p)
{
    int ox, oy, w, h;
    if (!resolve(b->w, b->h, 0, &ox, &oy, &w, &h)) return;
    for (int j = 0; j < h; j++) {
        uint32_t *row = tt_at(b, 0, oy + j);
        const uint8_t *c = cov + (long)j * w;
        for (int i = 0; i < w; i++) {
            if (!c[i]) continue;
            uint32_t col = paint_at(p, ox + i + 0.5f, oy + j + 0.5f);
            int A = ch(col, 24);
            row[ox + i] = mix(col, row[ox + i], A == 255 ? c[i] : (c[i] * A + 127) / 255);
        }
    }
}

void tt_aa_fill(const struct tt_buf *b, uint32_t c)
{
    struct tt_paint p = { TT_PAINT_SOLID, c, c, 0, 0, 0, 0 };
    tt_aa_paint(b, &p);
}

/* three box blurs approximate a gaussian; zero outside the mask */
void tt_blur(uint8_t *m, int w, int h, int r)
{
    if (r < 1 || w <= 0 || h <= 0) return;
    int n = 2 * r + 1;
    unsigned inv = (65536u + (unsigned)n / 2) / (unsigned)n;
    uint8_t *t = malloc((size_t)w * h);
    unsigned *acc = malloc((size_t)(w > h ? w : h) * sizeof *acc);
    if (!t || !acc) { free(t); free(acc); return; }
    for (int pass = 0; pass < 3; pass++) {
        for (int j = 0; j < h; j++) {           /* rows, m -> t */
            const uint8_t *row = m + (size_t)j * w;
            uint8_t *o = t + (size_t)j * w;
            unsigned s = 0;
            for (int i = 0; i < r && i < w; i++) s += row[i];
            for (int i = 0; i < w; i++) {
                if (i + r < w) s += row[i + r];
                o[i] = (uint8_t)((s * inv) >> 16);
                if (i - r >= 0) s -= row[i - r];
            }
        }
        memset(acc, 0, (size_t)w * sizeof *acc);  /* columns, t -> m */
        for (int j = 0; j < r && j < h; j++) {
            const uint8_t *row = t + (size_t)j * w;
            for (int i = 0; i < w; i++) acc[i] += row[i];
        }
        for (int j = 0; j < h; j++) {
            if (j + r < h) {
                const uint8_t *add = t + (size_t)(j + r) * w;
                for (int i = 0; i < w; i++) acc[i] += add[i];
            }
            uint8_t *o = m + (size_t)j * w;
            for (int i = 0; i < w; i++) o[i] = (uint8_t)((acc[i] * inv) >> 16);
            if (j - r >= 0) {
                const uint8_t *sub = t + (size_t)(j - r) * w;
                for (int i = 0; i < w; i++) acc[i] -= sub[i];
            }
        }
    }
    free(t);
    free(acc);
}

void tt_aa_glow(const struct tt_buf *b, uint32_t c, int radius)
{
    int ox, oy, w, h;
    if (!resolve(b->w, b->h, radius * 3, &ox, &oy, &w, &h)) return;
    tt_blur(cov, w, h, radius);
    tt_mask_blend(b, ox, oy, cov, w, h, w, c);
}

/* ---- conveniences ---- */
void tt_rrect_fill(const struct tt_buf *b, float x, float y, float w, float h, float r, uint32_t c)
{
    tt_aa_begin(); tt_aa_rrect(x, y, w, h, r); tt_aa_fill(b, c);
}

void tt_disc_fill(const struct tt_buf *b, float cx, float cy, float r, uint32_t c)
{
    tt_aa_begin(); tt_aa_circle(cx, cy, r); tt_aa_fill(b, c);
}

void tt_line_aa(const struct tt_buf *b, float x0, float y0, float x1, float y1, float w, uint32_t c)
{
    tt_aa_begin(); tt_aa_capsule(x0, y0, x1, y1, w); tt_aa_fill(b, c);
}

void tt_card(const struct tt_buf *b, int x, int y, int w, int h, int r)
{
    tt_aa_begin(); tt_aa_rrect(x, y + 8, w, h - 4, r);
    tt_aa_glow(b, 0x8c000000u, 10);                          /* drop shadow */
    struct tt_paint body = { TT_PAINT_LINEAR, 0xff141a22u, 0xff0e1218u, 0, y, 0, y + h };
    tt_aa_begin(); tt_aa_rrect(x, y, w, h, r); tt_aa_paint(b, &body);
    struct tt_paint edge = { TT_PAINT_LINEAR, 0xff2c3746u, 0xff19202au, 0, y, 0, y + h * 0.6f };
    tt_aa_begin(); tt_aa_rrect_ring(x, y, w, h, r, 1); tt_aa_paint(b, &edge);
}

void tt_logo_mark(const struct tt_buf *b, int x, int y, int s)
{
    if (s < 12) return;
    float k = s / 64.0f, r = 17.3f * k;
    struct tt_paint tile = { TT_PAINT_LINEAR, 0xff1a222du, 0xff0b0f14u, 0, y, 0, y + s };
    tt_aa_begin(); tt_aa_rrect(x, y, s, s, r); tt_aa_paint(b, &tile);
    struct tt_paint edge = { TT_PAINT_LINEAR, 0xff3a4757u, 0xff1a222cu, 0, y, 0, y + s };
    tt_aa_begin(); tt_aa_rrect_ring(x, y, s, s, r, s >= 40 ? 1.2f : 1); tt_aa_paint(b, &edge);
    float cx = x + 32 * k, cy = y + 33 * k;
    struct tt_paint glow = { TT_PAINT_RADIAL, 0x552de2c4u, 0x002de2c4u, cx, cy, 24 * k, 0 };
    tt_aa_begin(); tt_aa_circle(cx, cy, 24 * k); tt_aa_paint(b, &glow);
    /* one stroke: the tick, flowing into the lamp's ring */
    float sw = (s >= 32 ? 5.0f : 6.0f) * k;
    float tick[6] = { x + 22.5f * k, y + 33.5f * k, x + 29 * k, y + 40 * k, cx + 17 * k * 0.7071f, cy - 17 * k * 0.7071f };
    tt_aa_begin();
    tt_aa_polyline(tick, 3, sw);
    tt_aa_arc(cx, cy, 17 * k, sw, 95, 45, 1);
    if (s >= 40)                               /* the lamp's ray, in the ring's gap */
        tt_aa_capsule(x + 39.52f * k, y + 12.33f * k, x + 40.89f * k, y + 8.57f * k, sw);
    tt_aa_fill(b, TT_VERIFIED);
}
