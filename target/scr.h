/* scr.h: a Screen window with two buffers, for clusterd and ivi. */
#ifndef TT_SCR_H
#define TT_SCR_H
#include <screen/screen.h>
#include <stdlib.h>
#include "../src/raster.h"
#include "../src/cockpit.h"

struct scr {
    screen_context_t ctx;
    screen_window_t win;
    int w, h, x, y, z;
};

#define SCK(x) do { if ((x) != 0) { perror(#x); exit(1); } } while (0)

/* display size, from a throwaway query of the first display */
static inline void scr_display_size(screen_context_t ctx, int *w, int *h)
{
    int n = 0;
    screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &n);
    screen_display_t ds[4];
    int sz[2] = { 1280, 768 };
    if (n > 0 && screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)ds) == 0)
        screen_get_display_property_iv(ds[0], SCREEN_PROPERTY_SIZE, sz);
    *w = sz[0]; *h = sz[1];
}

static inline void scr_open(struct scr *s, const char *id, int x, int y, int w, int h, int z)
{
    s->x = x; s->y = y; s->w = w; s->h = h; s->z = z;
    SCK(screen_create_window(&s->win, s->ctx));
    int fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE;
    int sz[2] = { w, h }, pos[2] = { x, y };
    SCK(screen_set_window_property_iv(s->win, SCREEN_PROPERTY_FORMAT, &fmt));
    SCK(screen_set_window_property_iv(s->win, SCREEN_PROPERTY_USAGE, &usage));
    SCK(screen_set_window_property_iv(s->win, SCREEN_PROPERTY_SIZE, sz));
    SCK(screen_set_window_property_iv(s->win, SCREEN_PROPERTY_BUFFER_SIZE, sz));
    SCK(screen_set_window_property_iv(s->win, SCREEN_PROPERTY_POSITION, pos));
    SCK(screen_set_window_property_iv(s->win, SCREEN_PROPERTY_ZORDER, &z));
    screen_set_window_property_cv(s->win, SCREEN_PROPERTY_ID_STRING, (int)strlen(id), id);
    SCK(screen_create_window_buffers(s->win, 2));
}

static inline struct tt_buf scr_buffer(struct scr *s, screen_buffer_t *out)
{
    screen_buffer_t bufs[2];
    SCK(screen_get_window_property_pv(s->win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs));
    void *p; int stride;
    SCK(screen_get_buffer_property_pv(bufs[0], SCREEN_PROPERTY_POINTER, &p));
    SCK(screen_get_buffer_property_iv(bufs[0], SCREEN_PROPERTY_STRIDE, &stride));
    *out = bufs[0];
    return (struct tt_buf){ p, s->w, s->h, stride / 4 };
}

static inline void scr_post(struct scr *s, screen_buffer_t b)
{
    int full[4] = { 0, 0, s->w, s->h };
    screen_post_window(s->win, b, 1, full, 0);
}

static inline void scr_set_z(struct scr *s, int z)
{
    s->z = z;
    screen_set_window_property_iv(s->win, SCREEN_PROPERTY_ZORDER, &z);
    screen_flush_context(s->ctx, 0);
}
#endif
