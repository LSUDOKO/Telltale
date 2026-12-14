#include "strip.h"
#include <stdlib.h>
#include <string.h>

void tt_strip_cell(int lamp, int W, int H, struct tt_cell *c)
{
    /* Indicators sit at both ends, as in a real cluster; the rest between. */
    static const int order[TT_LAMP_COUNT] = {
        TT_TURN_L, TT_BRAKE, TT_ABS, TT_AIRBAG, TT_OIL, TT_BATTERY,
        TT_COOLANT, TT_SEATBELT, TT_ENGINE, TT_HIGHBEAM, TT_TURN_R,
    };
    int slot = 0;
    for (int i = 0; i < TT_LAMP_COUNT; i++)
        if (order[i] == lamp) slot = i;
    int cw = W / TT_LAMP_COUNT;
    int s = cw < H ? cw : H;
    c->w = c->h = s - s / 10;
    c->x = slot * cw + (cw - c->w) / 2;
    c->y = (H - c->h) / 2;
}

static void icon(const struct tt_buf *b, int lamp, const struct tt_cell *c, uint32_t k)
{
    int s = c->w, cx = c->x + s / 2, cy = c->y + s / 2;
    int t = s / 14 > 2 ? s / 14 : 2;
    int sc = s / 28 > 1 ? s / 28 : 1;
    switch (lamp) {
    case TT_BRAKE:
    case TT_ABS:
        tt_ring(b, cx, cy, s * 32 / 100, t, k);
        tt_arc(b, cx, cy, s * 46 / 100, t, 120, 240, k);
        tt_arc(b, cx, cy, s * 46 / 100, t, 300, 60, k);
        if (lamp == TT_BRAKE)
            tt_text(b, cx - 5 * sc, cy - 7 * sc, 2 * sc, "!", k);
        else
            tt_text(b, cx - tt_text_width(sc, "ABS") / 2, cy - 7 * sc / 2, sc, "ABS", k);
        break;
    case TT_AIRBAG:
        tt_disc(b, cx - s / 6, c->y + s / 5, s / 10, k);             /* head */
        tt_line(b, cx - s / 6, cy - s / 10, cx - s / 6, cy + s / 6, t * 2, k); /* body */
        tt_line(b, cx - s / 6, cy + s / 6, cx + s / 12, cy + s / 3, t, k);    /* leg */
        tt_disc(b, cx + s / 6, cy, s / 6, k);                         /* airbag */
        break;
    case TT_OIL:
        tt_text(b, cx - tt_text_width(sc, "OIL") / 2, c->y + s / 8, sc, "OIL", k);
        tt_disc(b, cx, cy + s / 6, s / 7, k);
        tt_tri(b, cx - s / 7, cy + s / 6, cx + s / 7, cy + s / 6, cx, cy - s / 10, k);
        break;
    case TT_BATTERY:
        tt_frame(b, cx - s / 3, cy - s / 5, 2 * s / 3, 2 * s / 5, t, k);
        tt_rect(b, cx - s / 4, cy - s / 5 - s / 10, s / 8, s / 10, k);
        tt_rect(b, cx + s / 8, cy - s / 5 - s / 10, s / 8, s / 10, k);
        tt_text(b, cx - s / 4, cy - 7 * sc / 2, sc, "-", k);
        tt_text(b, cx + s / 10, cy - 7 * sc / 2, sc, "+", k);
        break;
    case TT_COOLANT:
        tt_line(b, cx, c->y + s / 8, cx, cy + s / 6, t * 2, k);
        tt_disc(b, cx, cy + s / 4, s / 9, k);
        tt_rect(b, cx + t, c->y + s / 4, s / 8, t, k);
        tt_rect(b, cx + t, c->y + s / 4 + 3 * t, s / 8, t, k);
        tt_line(b, c->x + s / 8, cy + s / 3 + t, c->x + 7 * s / 8, cy + s / 3 + t, t, k);
        break;
    case TT_SEATBELT:
        tt_disc(b, cx, c->y + s / 5, s / 10, k);
        tt_line(b, cx, cy - s / 10, cx, cy + s / 3, t * 3, k);
        tt_line(b, cx - s / 4, cy - s / 8, cx + s / 4, cy + s / 4, t, k);
        break;
    case TT_ENGINE:
        tt_frame(b, cx - s / 3, cy - s / 6, 2 * s / 3, s / 3 + s / 10, t, k);
        tt_rect(b, cx - s / 8, cy - s / 6 - s / 8, s / 4, s / 8, k);
        tt_rect(b, cx - s / 3 - s / 8, cy - s / 20, s / 8, s / 10, k);
        tt_rect(b, cx + s / 3, cy - s / 20, s / 8, s / 10, k);
        break;
    case TT_TURN_L:
        tt_tri(b, c->x + s / 8, cy, cx, cy - s / 3, cx, cy + s / 3, k);
        tt_rect(b, cx, cy - s / 8, s / 3, s / 4, k);
        break;
    case TT_TURN_R:
        tt_tri(b, c->x + 7 * s / 8, cy, cx, cy - s / 3, cx, cy + s / 3, k);
        tt_rect(b, cx - s / 3, cy - s / 8, s / 3, s / 4, k);
        break;
    case TT_HIGHBEAM:
        tt_arc(b, cx, cy, s / 4, t, 270, 90, k);
        tt_rect(b, cx - t / 2, cy - s / 4, t, s / 2, k);
        for (int i = -2; i <= 2; i++)
            tt_rect(b, cx - s / 3 - s / 12, cy + i * s / 9 - t / 2, s / 4, t, k);
        break;
    }
}

void tt_strip_render(const struct tt_buf *b, const struct tt_lamps *lamps)
{
    tt_fill(b, TT_STRIP_BG);
    for (int i = 0; i < TT_LAMP_COUNT; i++) {
        if (!lamps->lit[i]) continue;
        struct tt_cell c;
        tt_strip_cell(i, b->w, b->h, &c);
        icon(b, i, &c, tt_color_rgba(tt_lamp_info(i)->color));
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
    /* the image the strip should show, for the pixel compare */
    uint32_t *px = malloc((size_t)rb->w * rb->h * 4);
    struct tt_buf e = { px, rb->w, rb->h, rb->w };
    if (px) tt_strip_render(&e, exp);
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
    free(px);
}
