/* raster.h: a small anti-aliased software renderer for 32-bit 0xAARRGGBB
 * buffers. QNX Screen's RGBA8888 format stores pixels in this order, so the
 * same code draws into a Screen window buffer on QNX and into a plain array
 * in tests.
 *
 * Every pixel written is opaque (alpha 0xff): anti-aliasing is a coverage
 * blend over what the buffer already holds, never translucency, so Screen
 * composites nothing from lower layers into a window. The warning-light
 * check depends on that. */
#ifndef TT_RASTER_H
#define TT_RASTER_H
#include <stdint.h>

struct tt_buf {
    uint32_t *px;
    int w, h;
    int stride;      /* in pixels */
};

static inline uint32_t *tt_at(const struct tt_buf *b, int x, int y)
{ return b->px + (long)y * b->stride + x; }

/* Brand palette (docs/brand/tokens.json). Colours are 0xAARRGGBB. */
#define TT_INK       0xff07090cu   /* deepest background */
#define TT_GRAPHITE  0xff10151cu   /* raised background */
#define TT_PANEL     0xff161d26u   /* panels, wells */
#define TT_LINE      0xff253040u   /* hairlines, unlit lamp ghosts */
#define TT_TEXT      0xffeceff3u
#define TT_MUTED     0xff8a95a5u
#define TT_VERIFIED  0xff2de2c4u   /* the only brand accent */

/* colour c with its alpha byte replaced by a (0..255) */
static inline uint32_t tt_alpha(uint32_t c, int a) { return (c & 0xffffffu) | ((uint32_t)a << 24); }

uint32_t tt_blend(uint32_t fg, uint32_t bg);          /* fg (with alpha) over opaque bg */
uint32_t tt_lerp(uint32_t a, uint32_t b, int num, int den);

void tt_fill(const struct tt_buf *b, uint32_t c);
void tt_rect(const struct tt_buf *b, int x, int y, int w, int h, uint32_t c);
void tt_vgrad(const struct tt_buf *b, int x, int y, int w, int h, uint32_t top, uint32_t bot);

/* in-place blur of an 8-bit mask (three box passes, radius r) */
void tt_blur(uint8_t *m, int w, int h, int r);

/* Blend an 8-bit coverage mask (stride in bytes) in colour c at (x, y). */
void tt_mask_blend(const struct tt_buf *b, int x, int y, const uint8_t *m, int mw, int mh,
                   int mstride, uint32_t c);

/* ---- anti-aliased paths ----
 * Collect contours between tt_aa_begin() and a fill call. Overlapping
 * shapes union (winding clamped to 1); the inner contour of a ring cuts.
 * Coordinates are float pixels, y down. */
void tt_aa_begin(void);
void tt_aa_poly(const float *xy, int n);                       /* closed polygon */
void tt_aa_circle(float cx, float cy, float r);
void tt_aa_ring(float cx, float cy, float r, float t);         /* annulus */
void tt_aa_rrect(float x, float y, float w, float h, float r);
void tt_aa_rrect_ring(float x, float y, float w, float h, float r, float t);
void tt_aa_rrect_hole(float x, float y, float w, float h, float r); /* cuts */
void tt_aa_capsule(float x0, float y0, float x1, float y1, float width);
void tt_aa_polyline(const float *xy, int n, float width);      /* round joins and caps */
/* stroke of a circular arc, degrees, 0 = right, counter-clockwise (y up),
 * from a0 to a1 counter-clockwise; caps: round ends */
void tt_aa_arc(float cx, float cy, float r, float width, float a0, float a1, int caps);

enum tt_paint_kind { TT_PAINT_SOLID, TT_PAINT_LINEAR, TT_PAINT_RADIAL };
struct tt_paint {
    enum tt_paint_kind kind;
    uint32_t c0, c1;           /* alpha bytes count */
    float x0, y0, x1, y1;      /* linear: p0 -> p1; radial: centre (x0,y0), radius x1 */
};
void tt_aa_fill(const struct tt_buf *b, uint32_t c);
void tt_aa_paint(const struct tt_buf *b, const struct tt_paint *p);
/* soft glow of the collected shape, blurred by radius px, in colour c */
void tt_aa_glow(const struct tt_buf *b, uint32_t c, int radius);

/* convenience */
void tt_rrect_fill(const struct tt_buf *b, float x, float y, float w, float h, float r, uint32_t c);
void tt_disc_fill(const struct tt_buf *b, float cx, float cy, float r, uint32_t c);
void tt_line_aa(const struct tt_buf *b, float x0, float y0, float x1, float y1, float w, uint32_t c);
/* card: soft drop shadow, vertical gradient body, hairline edge, top highlight */
void tt_card(const struct tt_buf *b, int x, int y, int w, int h, int r);

/* Telltale brand mark: squircle tile, lamp glow, the tick that closes the ring. */
void tt_logo_mark(const struct tt_buf *b, int x, int y, int s);

#endif
