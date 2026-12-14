/* strip.h: the warning-light strip: layout, icons, and the pixel check.
 *
 * tt_strip_render() draws the strip for a set of lit lamps. tt_strip_check()
 * takes pixels read back from the real display and decides, cell by cell,
 * what the driver actually sees: it counts pixels in each lamp's own colour.
 * A lamp is "seen lit" when at least TT_SEEN_LIT of its expected lit pixels
 * are present, and "seen dark" when fewer than TT_SEEN_DARK are. Anything in
 * between is "obscured". The check also compares every pixel with the
 * expected image and counts the differences. */
#ifndef TT_STRIP_H
#define TT_STRIP_H
#include <stdint.h>
#include "raster.h"
#include "telltale_logic.h"

#define TT_STRIP_BG      0xff05080fu   /* strip canvas (brand token, docs/brand/BRAND.md) */
#define TT_SEEN_LIT      0.80     /* fraction of expected lit pixels */
#define TT_CELL_DIFF 0.02   /* a cell may differ from the expected image in at most 2% of its pixels */
#define TT_SEEN_DARK     0.05

struct tt_cell { int x, y, w, h; };

void tt_strip_cell(int lamp, int strip_w, int strip_h, struct tt_cell *c);
void tt_strip_render(const struct tt_buf *b, const struct tt_lamps *lamps);
/* number of pixels lamp i paints when lit (cached per size) */
int tt_strip_lit_pixels(int lamp, int strip_w, int strip_h);

enum tt_seen { TT_SEEN_DARK_ST, TT_SEEN_LIT_ST, TT_SEEN_OBSCURED };

struct tt_check {
    uint8_t seen[TT_LAMP_COUNT];      /* enum tt_seen */
    uint8_t ok[TT_LAMP_COUNT];        /* seen state matches the commanded one */
    int lit_px[TT_LAMP_COUNT];        /* pixels in the lamp colour */
    long diff_px;                     /* pixels differing from the expected image */
    int bad;                          /* lamps with ok == 0 */
};

/* readback: the strip as read from the display, same size as the strip.
 * expected: the commanded lamps. */
void tt_strip_check(const struct tt_buf *readback, const struct tt_lamps *expected,
                    struct tt_check *out);

#endif
