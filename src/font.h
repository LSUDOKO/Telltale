/* font.h: anti-aliased text in Inter and JetBrains Mono, and the ISO 2575
 * telltale icons, from coverage bitmaps baked on the host into assets.h
 * (tools/mkassets.py). No font engine and no font files on the target. */
#ifndef TT_FONT_H
#define TT_FONT_H
#include "raster.h"

/* faces, in tools/mkassets.py FACES order */
enum tt_face {
    TT_F_CAP11, TT_F_UI13, TT_F_UI15, TT_F_UI15SB, TT_F_UI18SB, TT_F_UI22SB,
    TT_F_UI30SB, TT_F_UI44SB, TT_F_SPEED, TT_F_MONO12, TT_F_MONO14, TT_F_AD28,
    TT_F_COUNT
};
enum tt_align { TT_LEFT, TT_CENTER, TT_RIGHT };

struct tt_glyph { uint16_t cp; int16_t adv64, x0, y0; uint16_t w, h; uint32_t off; };
struct tt_kern { uint16_t a, b; int16_t adj64; };
struct tt_font_data {
    const uint8_t *px; const struct tt_glyph *g; int ng;
    const struct tt_kern *k; int nk;
    int ascent, descent, size;
};

/* UTF-8 text with its baseline at y; tracking in 1/64 px added after every
 * glyph. Returns the width in px. */
int tt_text(const struct tt_buf *b, enum tt_face f, int x, int y, enum tt_align al,
            int tracking64, const char *s, uint32_t c);
int tt_text_width(enum tt_face f, int tracking64, const char *s);
int tt_font_ascent(enum tt_face f);     /* cap-ish height above the baseline, px */

/* coverage mask for telltale lamp i (enum tt_lamp) at size x size, cached */
const uint8_t *tt_icon(int lamp, int size);

#endif
