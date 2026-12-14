/* raster.h: a small software renderer for 32-bit 0xAARRGGBB buffers.
 * QNX Screen's RGBA8888 format stores pixels in this order, so the same code
 * draws into a Screen window buffer on QNX and into a plain array in tests. */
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

void tt_fill(const struct tt_buf *b, uint32_t c);
void tt_rect(const struct tt_buf *b, int x, int y, int w, int h, uint32_t c);
void tt_frame(const struct tt_buf *b, int x, int y, int w, int h, int t, uint32_t c);
void tt_disc(const struct tt_buf *b, int cx, int cy, int r, uint32_t c);
void tt_ring(const struct tt_buf *b, int cx, int cy, int r, int t, uint32_t c);
/* ring arc between angles a0..a1 degrees (0 = right, counter-clockwise) */
void tt_arc(const struct tt_buf *b, int cx, int cy, int r, int t, double a0, double a1, uint32_t c);
void tt_tri(const struct tt_buf *b, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t c);
void tt_line(const struct tt_buf *b, int x0, int y0, int x1, int y1, int t, uint32_t c);

/* 5x7 bitmap font, upper case, digits and a few signs. scale >= 1.
 * Returns the width drawn. */
int tt_text(const struct tt_buf *b, int x, int y, int scale, const char *s, uint32_t c);
int tt_text_width(int scale, const char *s);

/* 7-segment number, right aligned at x+w; digit height h. */
void tt_seg_number(const struct tt_buf *b, int x, int y, int w, int h, int value, int digits, uint32_t on, uint32_t off);

#endif
