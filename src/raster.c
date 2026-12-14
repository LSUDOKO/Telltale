#include "raster.h"
#include <math.h>
#include <string.h>

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void tt_fill(const struct tt_buf *b, uint32_t c)
{
    tt_rect(b, 0, 0, b->w, b->h, c);
}

void tt_rect(const struct tt_buf *b, int x, int y, int w, int h, uint32_t c)
{
    int x0 = clampi(x, 0, b->w), x1 = clampi(x + w, 0, b->w);
    int y0 = clampi(y, 0, b->h), y1 = clampi(y + h, 0, b->h);
    for (int j = y0; j < y1; j++) {
        uint32_t *p = tt_at(b, 0, j);
        for (int i = x0; i < x1; i++)
            p[i] = c;
    }
}

void tt_frame(const struct tt_buf *b, int x, int y, int w, int h, int t, uint32_t c)
{
    tt_rect(b, x, y, w, t, c);
    tt_rect(b, x, y + h - t, w, t, c);
    tt_rect(b, x, y, t, h, c);
    tt_rect(b, x + w - t, y, t, h, c);
}

void tt_disc(const struct tt_buf *b, int cx, int cy, int r, uint32_t c)
{
    for (int j = -r; j <= r; j++) {
        int y = cy + j;
        if (y < 0 || y >= b->h) continue;
        int dx = (int)sqrt((double)r * r - (double)j * j);
        int x0 = clampi(cx - dx, 0, b->w), x1 = clampi(cx + dx + 1, 0, b->w);
        uint32_t *p = tt_at(b, 0, y);
        for (int i = x0; i < x1; i++) p[i] = c;
    }
}

void tt_arc(const struct tt_buf *b, int cx, int cy, int r, int t, double a0, double a1, uint32_t c)
{
    int ri = r - t;
    for (int j = -r; j <= r; j++) {
        int y = cy + j;
        if (y < 0 || y >= b->h) continue;
        for (int i = -r; i <= r; i++) {
            int x = cx + i;
            if (x < 0 || x >= b->w) continue;
            int d2 = i * i + j * j;
            if (d2 > r * r || d2 < ri * ri) continue;
            double a = atan2(-j, i) * 180.0 / M_PI;
            if (a < 0) a += 360;
            int in = a0 <= a1 ? (a >= a0 && a <= a1) : (a >= a0 || a <= a1);
            if (in) *tt_at(b, x, y) = c;
        }
    }
}

void tt_ring(const struct tt_buf *b, int cx, int cy, int r, int t, uint32_t c)
{
    tt_arc(b, cx, cy, r, t, 0, 360, c);
}

static long edge(int ax, int ay, int bx, int by, int px, int py)
{
    return (long)(bx - ax) * (py - ay) - (long)(by - ay) * (px - ax);
}

void tt_tri(const struct tt_buf *b, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t c)
{
    int minx = clampi(fmin(x0, fmin(x1, x2)), 0, b->w - 1), maxx = clampi(fmax(x0, fmax(x1, x2)), 0, b->w - 1);
    int miny = clampi(fmin(y0, fmin(y1, y2)), 0, b->h - 1), maxy = clampi(fmax(y0, fmax(y1, y2)), 0, b->h - 1);
    long area = edge(x0, y0, x1, y1, x2, y2);
    if (area == 0) return;
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++) {
            long w0 = edge(x1, y1, x2, y2, x, y), w1 = edge(x2, y2, x0, y0, x, y), w2 = edge(x0, y0, x1, y1, x, y);
            if (area > 0 ? (w0 >= 0 && w1 >= 0 && w2 >= 0) : (w0 <= 0 && w1 <= 0 && w2 <= 0))
                *tt_at(b, x, y) = c;
        }
}

void tt_line(const struct tt_buf *b, int x0, int y0, int x1, int y1, int t, uint32_t c)
{
    double dx = x1 - x0, dy = y1 - y0, len = sqrt(dx * dx + dy * dy);
    if (len < 1e-9) { tt_disc(b, x0, y0, t / 2, c); return; }
    double nx = -dy / len * t / 2.0, ny = dx / len * t / 2.0;
    int ax = (int)lround(x0 + nx), ay = (int)lround(y0 + ny), bx = (int)lround(x1 + nx), by = (int)lround(y1 + ny);
    int cx = (int)lround(x1 - nx), cy = (int)lround(y1 - ny), ex = (int)lround(x0 - nx), ey = (int)lround(y0 - ny);
    tt_tri(b, ax, ay, bx, by, cx, cy, c);
    tt_tri(b, ax, ay, cx, cy, ex, ey, c);
}

/* 5x7 glyphs, one byte per row, bit 4 = left column */
static const struct { char ch; uint8_t row[7]; } font[] = {
    { '0', { 0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e } },
    { '1', { 0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e } },
    { '2', { 0x0e, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1f } },
    { '3', { 0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e } },
    { '4', { 0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02 } },
    { '5', { 0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e } },
    { '6', { 0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e } },
    { '7', { 0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
    { '8', { 0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e } },
    { '9', { 0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c } },
    { 'A', { 0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11 } },
    { 'B', { 0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e } },
    { 'C', { 0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e } },
    { 'D', { 0x1c, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1c } },
    { 'E', { 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f } },
    { 'F', { 0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10 } },
    { 'G', { 0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f } },
    { 'H', { 0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11 } },
    { 'I', { 0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e } },
    { 'J', { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0c } },
    { 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
    { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f } },
    { 'M', { 0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11 } },
    { 'N', { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 } },
    { 'O', { 0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e } },
    { 'P', { 0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10 } },
    { 'Q', { 0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d } },
    { 'R', { 0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11 } },
    { 'S', { 0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e } },
    { 'T', { 0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e } },
    { 'V', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04 } },
    { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a } },
    { 'X', { 0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11 } },
    { 'Y', { 0x11, 0x11, 0x11, 0x0a, 0x04, 0x04, 0x04 } },
    { 'Z', { 0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f } },
    { '!', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } },
    { '-', { 0x00, 0x00, 0x00, 0x1f, 0x00, 0x00, 0x00 } },
    { '+', { 0x00, 0x04, 0x04, 0x1f, 0x04, 0x04, 0x00 } },
    { '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0c, 0x0c } },
    { ':', { 0x00, 0x0c, 0x0c, 0x00, 0x0c, 0x0c, 0x00 } },
    { '/', { 0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10 } },
    { '%', { 0x18, 0x19, 0x02, 0x04, 0x08, 0x13, 0x03 } },
    { '>', { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 } },
    { '<', { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 } },
    { '#', { 0x0a, 0x0a, 0x1f, 0x0a, 0x1f, 0x0a, 0x0a } },
    { '(', { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 } },
    { ')', { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 } },
    { '=', { 0x00, 0x00, 0x1f, 0x00, 0x1f, 0x00, 0x00 } },
};

static const uint8_t *glyph(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    for (unsigned i = 0; i < sizeof font / sizeof font[0]; i++)
        if (font[i].ch == ch) return font[i].row;
    return 0;
}

int tt_text_width(int scale, const char *s)
{
    int n = (int)strlen(s);
    return n ? n * 6 * scale - scale : 0;
}

int tt_text(const struct tt_buf *b, int x, int y, int scale, const char *s, uint32_t c)
{
    int x0 = x;
    for (; *s; s++, x += 6 * scale) {
        const uint8_t *g = glyph(*s);
        if (!g) continue;
        for (int r = 0; r < 7; r++)
            for (int k = 0; k < 5; k++)
                if (g[r] & (0x10 >> k))
                    tt_rect(b, x + k * scale, y + r * scale, scale, scale, c);
    }
    return x - x0;
}

/* segments a b c d e f g, bit 0 = a */
static const uint8_t seg_digits[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };

static void seg_digit(const struct tt_buf *b, int x, int y, int w, int h, int d, uint32_t on, uint32_t off)
{
    int t = w / 5 > 2 ? w / 5 : 2, hh = h / 2;
    uint8_t m = d >= 0 ? seg_digits[d] : 0;
    struct { int x, y, w, h; } s[7] = {
        { x + t, y, w - 2 * t, t },                 /* a */
        { x + w - t, y + t, t, hh - t },            /* b */
        { x + w - t, y + hh, t, hh - t },           /* c */
        { x + t, y + h - t, w - 2 * t, t },         /* d */
        { x, y + hh, t, hh - t },                   /* e */
        { x, y + t, t, hh - t },                    /* f */
        { x + t, y + hh - t / 2, w - 2 * t, t },    /* g */
    };
    for (int i = 0; i < 7; i++)
        tt_rect(b, s[i].x, s[i].y, s[i].w, s[i].h, (m >> i) & 1 ? on : off);
}

void tt_seg_number(const struct tt_buf *b, int x, int y, int w, int h, int value, int digits, uint32_t on, uint32_t off)
{
    int dw = w / digits, gap = dw / 6;
    for (int i = digits - 1; i >= 0; i--) {
        int d = value % 10;
        int blank = value == 0 && i != digits - 1;
        seg_digit(b, x + i * dw + gap / 2, y, dw - gap, h, blank ? -1 : d, on, off);
        value /= 10;
    }
}
