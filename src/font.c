/* font.c: text and icons from the baked coverage bitmaps in assets.h. */
#include "font.h"
#include <stdlib.h>
#include <string.h>
#include "assets.h"

static const struct tt_font_data *face(enum tt_face f)
{
    return font_table[(unsigned)f < TT_F_COUNT ? f : 0];
}

static const struct tt_glyph *glyph(const struct tt_font_data *d, unsigned cp)
{
    int lo = 0, hi = d->ng - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (d->g[m].cp == cp) return &d->g[m];
        if (d->g[m].cp < cp) lo = m + 1; else hi = m - 1;
    }
    return 0;
}

static int kern(const struct tt_font_data *d, unsigned a, unsigned b)
{
    int lo = 0, hi = d->nk - 1;
    unsigned key = a << 16 | b;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        unsigned k = (unsigned)d->k[m].a << 16 | d->k[m].b;
        if (k == key) return d->k[m].adj64;
        if (k < key) lo = m + 1; else hi = m - 1;
    }
    return 0;
}

static unsigned utf8(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = *p++;
    if (c >= 0xc0 && c < 0xe0 && (p[0] & 0xc0) == 0x80) c = (c & 0x1f) << 6 | (p[0] & 0x3f), p += 1;
    else if (c >= 0xe0 && c < 0xf0 && (p[0] & 0xc0) == 0x80 && (p[1] & 0xc0) == 0x80)
        c = (c & 0x0f) << 12 | (p[0] & 0x3f) << 6 | (p[1] & 0x3f), p += 2;
    *s = (const char *)p;
    return c;
}

/* walk the string; draw when b is set. Returns the advance in 1/64 px. */
static int run(const struct tt_buf *b, const struct tt_font_data *d, int x, int y,
               int tr, const char *s, uint32_t c)
{
    int pen = 0;
    unsigned prev = 0;
    while (*s) {
        unsigned cp = utf8(&s);
        const struct tt_glyph *g = glyph(d, cp);
        if (!g) g = glyph(d, '?');
        if (!g) continue;
        if (prev && d->nk) pen += kern(d, prev, cp);
        if (b && g->w)
            tt_mask_blend(b, x + (pen + 32) / 64 + g->x0, y + g->y0, d->px + g->off, g->w, g->h, g->w, c);
        pen += g->adv64 + (*s ? tr : 0);
        prev = cp;
    }
    return pen;
}

int tt_text_width(enum tt_face f, int tr, const char *s)
{
    return (run(0, face(f), 0, 0, tr, s, 0) + 32) / 64;
}

int tt_text(const struct tt_buf *b, enum tt_face f, int x, int y, enum tt_align al,
            int tr, const char *s, uint32_t c)
{
    int w = tt_text_width(f, tr, s);
    if (al == TT_CENTER) x -= w / 2;
    else if (al == TT_RIGHT) x -= w;
    run(b, face(f), x, y, tr, s, c);
    return w;
}

int tt_font_ascent(enum tt_face f)
{
    const struct tt_glyph *g = glyph(face(f), 'H');
    if (!g) g = glyph(face(f), '0');
    return g ? -g->y0 : face(f)->ascent;
}

/* box-filter resample of a TT_ICON_PX mask to n x n: full-coverage areas
 * stay exactly 255, so a lit icon keeps a solid core of the exact lamp
 * colour, which is what the pixel check counts */
const uint8_t *tt_icon(int lamp, int n)
{
    enum { NI = sizeof icon_table / sizeof icon_table[0] };
    static uint8_t *cache[NI];
    static int csize[NI];
    if (lamp < 0 || lamp >= NI || n <= 0) return 0;
    if (cache[lamp] && csize[lamp] == n) return cache[lamp];
    uint8_t *m = realloc(cache[lamp], (size_t)n * n);
    if (!m) return 0;
    const uint8_t *src = icon_table[lamp];
    const int S = TT_ICON_PX;
    for (int j = 0; j < n; j++) {
        int y0 = j * S / n, y1 = (j + 1) * S / n;
        if (y1 <= y0) y1 = y0 + 1;
        for (int i = 0; i < n; i++) {
            int x0 = i * S / n, x1 = (i + 1) * S / n;
            if (x1 <= x0) x1 = x0 + 1;
            unsigned sum = 0, cnt = 0;
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) { sum += src[y * S + x]; cnt++; }
            m[j * n + i] = (uint8_t)((sum + cnt / 2) / cnt);
        }
    }
    cache[lamp] = m;
    csize[lamp] = n;
    return m;
}
