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

/* Brand palette (see docs/brand/BRAND.md). Colours are 0xAARRGGBB. */
#define TT_BR_C_CANVAS  0xff05080fu   /* deepest background */
#define TT_BR_PANEL_TOP 0xff0e1a2eu
#define TT_BR_PANEL_BOT 0xff080e1au
#define TT_BR_EDGE      0xff243650u   /* glass panel border */
#define TT_BR_WELL      0xff0d1626u   /* lamp well fill */
#define TT_BR_TEXT      0xffeef4fbu
#define TT_BR_MUTED     0xff8494abu
#define TT_BR_ACCENT    0xff38bdf8u   /* signal cyan */
#define TT_BR_OK        0xff2ee66bu
#define TT_BR_WARN      0xffffaa00u
#define TT_BR_BAD       0xffff2e4du

uint32_t tt_blend(uint32_t fg, uint32_t bg);          /* fg (with alpha) over opaque bg */
uint32_t tt_lerp(uint32_t a, uint32_t b, int num, int den);

void tt_fill(const struct tt_buf *b, uint32_t c);
void tt_rect(const struct tt_buf *b, int x, int y, int w, int h, uint32_t c);
void tt_vgrad(const struct tt_buf *b, int x, int y, int w, int h, uint32_t top, uint32_t bot);
void tt_rrect(const struct tt_buf *b, int x, int y, int w, int h, int r, uint32_t c);
/* rounded panel: 1 px glass edge, vertical sheen from top to bot */
void tt_glass_panel(const struct tt_buf *b, int x, int y, int w, int h, int r,
                    uint32_t top, uint32_t bot, uint32_t edge);
void tt_frame(const struct tt_buf *b, int x, int y, int w, int h, int t, uint32_t c);
void tt_disc(const struct tt_buf *b, int cx, int cy, int r, uint32_t c);
void tt_ellipse(const struct tt_buf *b, int cx, int cy, int rx, int ry, uint32_t c);
void tt_ellipse_ring(const struct tt_buf *b, int cx, int cy, int rx, int ry, int t,
                     uint32_t inner, uint32_t outer);
void tt_ring(const struct tt_buf *b, int cx, int cy, int r, int t, uint32_t c);
/* ring arc between angles a0..a1 degrees (0 = right, counter-clockwise) */
void tt_arc(const struct tt_buf *b, int cx, int cy, int r, int t, double a0, double a1, uint32_t c);
void tt_tri(const struct tt_buf *b, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t c);
void tt_line(const struct tt_buf *b, int x0, int y0, int x1, int y1, int t, uint32_t c);

/* 5x7 bitmap font, upper case, digits and a few signs. scale >= 1.
 * Returns the width drawn. */
int tt_text(const struct tt_buf *b, int x, int y, int scale, const char *s, uint32_t c);
int tt_text_width(int scale, const char *s);
/* text centred on cx; returns the x it started at */
int tt_text_c(const struct tt_buf *b, int cx, int y, int scale, const char *s, uint32_t c);
/* letter-spaced text (extra px between glyphs), left aligned at x */
void tt_text_spaced(const struct tt_buf *b, int x, int y, int scale, int gap, const char *s, uint32_t c);
int tt_text_spaced_width(int scale, int gap, const char *s);

/* Telltale brand mark: glass squircle tile, eye lens, signal-cyan pupil. */
void tt_logo_mark(const struct tt_buf *b, int x, int y, int s);

/* 7-segment number, right aligned at x+w; digit height h. */
void tt_seg_number(const struct tt_buf *b, int x, int y, int w, int h, int value, int digits, uint32_t on, uint32_t off);

#endif
