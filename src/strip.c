#include "strip.h"
#include <stdlib.h>
#include <string.h>
#include "font.h"

/* Lamp order across the strip: the indicators at both ends, as in a real
 * cluster, red warnings left of centre, amber and blue to the right. */
static const int order[TT_LAMP_COUNT] = {
    TT_TURN_L, TT_BRAKE, TT_AIRBAG, TT_SEATBELT, TT_OIL, TT_COOLANT,
    TT_BATTERY, TT_ABS, TT_ENGINE, TT_HIGHBEAM, TT_TURN_R,
};

void tt_strip_cell(int lamp, int W, int H, struct tt_cell *c)
{
    int slot = 0;
    for (int i = 0; i < TT_LAMP_COUNT; i++)
        if (order[i] == lamp) slot = i;
    int m = W / 64, cw = (W - 2 * m) / TT_LAMP_COUNT;
    int s = (cw < H ? cw : H) * 85 / 100;
    c->w = c->h = s;
    c->x = m + slot * cw + (cw - s) / 2;
    c->y = (H - s) / 2;
}

#define GHOST 0xff1e2631u        /* an unlit lamp: present, never a lamp colour */
#define STALE 0xffffd25au        /* stale marker: warm, but not the lamp amber */

/* icon size inside a cell, and the blurred halo of a lit icon (cached) */
static int icon_px(const struct tt_cell *c) { return c->w * 68 / 100; }

static const uint8_t *halo(int lamp, int n, int pad)
{
    static uint8_t *cache[TT_LAMP_COUNT];
    static int csize[TT_LAMP_COUNT];
    int N = n + 2 * pad;
    if (cache[lamp] && csize[lamp] == n) return cache[lamp];
    const uint8_t *ic = tt_icon(lamp, n);
    uint8_t *m = realloc(cache[lamp], (size_t)N * N);
    if (!ic || !m) return 0;
    memset(m, 0, (size_t)N * N);
    for (int j = 0; j < n; j++)
        memcpy(m + (size_t)(j + pad) * N + pad, ic + (size_t)j * n, (size_t)n);
    tt_blur(m, N, N, pad / 3 > 1 ? pad / 3 : 1);
    cache[lamp] = m;
    csize[lamp] = n;
    return m;
}

void tt_strip_render(const struct tt_buf *b, const struct tt_lamps *lamps)
{
    /* Pure function of (lamps, size): telltaled draws this, then renders it
     * again as the expected image and compares the read-back pixels with it.
     * Lit icons have a solid core in the exact lamp colour (the check counts
     * those pixels); halos, edges and unlit ghosts are blends that never
     * produce a lamp colour. Everything is opaque. */
    tt_vgrad(b, 0, 0, b->w, b->h, 0xff0c1016u, TT_INK);
    tt_rect(b, 0, b->h - 1, b->w, 1, 0xff141a22u);
    for (int i = 0; i < TT_LAMP_COUNT; i++) {
        struct tt_cell c;
        tt_strip_cell(i, b->w, b->h, &c);
        int n = icon_px(&c), ix = c.x + (c.w - n) / 2, iy = c.y + (c.h - n) / 2;
        const uint8_t *ic = tt_icon(i, n);
        if (!ic) continue;
        if (lamps->lit[i]) {
            uint32_t col = tt_color_rgba(tt_lamp_info(i)->color);
            int pad = (c.w - n) / 2 - 1;
            const uint8_t *h = pad > 2 ? halo(i, n, pad) : 0;
            if (h) tt_mask_blend(b, ix - pad, iy - pad, h, n + 2 * pad, n + 2 * pad, n + 2 * pad,
                                 tt_alpha(col, 150));
            tt_mask_blend(b, ix, iy, ic, n, n, n, col);
            if (lamps->stale[i])          /* lit because its signal went silent */
                tt_disc_fill(b, c.x + c.w - c.w / 9.0f, c.y + c.w / 9.0f, c.w / 22.0f + 1, STALE);
        } else {
            tt_mask_blend(b, ix, iy, ic, n, n, n, GHOST);
        }
    }
}

static int count_color(const struct tt_buf *b, const struct tt_cell *c, uint32_t k)
{
    int n = 0;
    for (int y = c->y; y < c->y + c->h && y < b->h; y++) {
        const uint32_t *p = tt_at(b, 0, y);
        for (int x = c->x; x < c->x + c->w && x < b->w; x++)
            if (((p[x] ^ k) & 0x00ffffff) == 0) n++;
    }
    return n;
}

int tt_strip_lit_pixels(int lamp, int W, int H)
{
    static int cw[TT_LAMP_COUNT], ch[TT_LAMP_COUNT], cache[TT_LAMP_COUNT];
    if (cw[lamp] == W && ch[lamp] == H) return cache[lamp];
    uint32_t *px = malloc((size_t)W * H * 4);
    if (!px) return 0;
    struct tt_buf b = { px, W, H, W };
    struct tt_lamps one;
    memset(&one, 0, sizeof one);
    one.lit[lamp] = 1;
    tt_strip_render(&b, &one);
    struct tt_cell c;
    tt_strip_cell(lamp, W, H, &c);
    int n = count_color(&b, &c, tt_color_rgba(tt_lamp_info(lamp)->color));
    free(px);
    cw[lamp] = W; ch[lamp] = H; cache[lamp] = n;
    return n;
}

void tt_strip_check(const struct tt_buf *rb, const struct tt_lamps *exp, struct tt_check *out)
{
    memset(out, 0, sizeof *out);
    /* the image the strip should show, for the pixel compare; rendered
     * again only when the commanded lamps or the size change */
    static uint32_t *px;
    static int pw, ph;
    static struct tt_lamps last;
    int same = px && pw == rb->w && ph == rb->h &&
               !memcmp(last.lit, exp->lit, sizeof last.lit) &&
               !memcmp(last.stale, exp->stale, sizeof last.stale);
    if (!same) {
        free(px);
        px = malloc((size_t)rb->w * rb->h * 4);
        pw = rb->w; ph = rb->h;
        memcpy(last.lit, exp->lit, sizeof last.lit);
        memcpy(last.stale, exp->stale, sizeof last.stale);
        struct tt_buf e0 = { px, rb->w, rb->h, rb->w };
        if (px) tt_strip_render(&e0, exp);
    }
    struct tt_buf e = { px, rb->w, rb->h, rb->w };
    long d = 0;
    if (px)
        for (int y = 0; y < rb->h; y++) {
            const uint32_t *a = tt_at(rb, 0, y), *bb = tt_at(&e, 0, y);
            for (int x = 0; x < rb->w; x++)
                if ((a[x] ^ bb[x]) & 0x00ffffff) d++;
        }
    out->diff_px = px ? d : -1;

    for (int i = 0; i < TT_LAMP_COUNT; i++) {
        struct tt_cell c;
        tt_strip_cell(i, rb->w, rb->h, &c);
        int want = tt_strip_lit_pixels(i, rb->w, rb->h);
        int got = count_color(rb, &c, tt_color_rgba(tt_lamp_info(i)->color));
        out->lit_px[i] = got;
        if (got >= want * TT_SEEN_LIT)
            out->seen[i] = TT_SEEN_LIT_ST;
        else if (got < want * TT_SEEN_DARK)
            out->seen[i] = TT_SEEN_DARK_ST;
        else
            out->seen[i] = TT_SEEN_OBSCURED;
        /* "dark" must mean the unlit lamp is visible, not that something
         * else covers it: the cell has to match the expected image too */
        long cd = 0;
        if (px)
            for (int y = c.y; y < c.y + c.h; y++) {
                const uint32_t *a = tt_at(rb, 0, y), *bb = tt_at(&e, 0, y);
                for (int x = c.x; x < c.x + c.w; x++)
                    if ((a[x] ^ bb[x]) & 0x00ffffff) cd++;
            }
        if (cd > (long)c.w * c.h * TT_CELL_DIFF)
            out->seen[i] = TT_SEEN_OBSCURED;
        int ok = exp->lit[i] ? out->seen[i] == TT_SEEN_LIT_ST : out->seen[i] == TT_SEEN_DARK_ST;
        out->ok[i] = (uint8_t)ok;
        if (!ok) out->bad++;
    }
}
