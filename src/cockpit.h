/* cockpit.h: layout and drawing of the instrument cluster and the
 * infotainment screen. The warning-light strip is in strip.h. */
#ifndef TT_COCKPIT_H
#define TT_COCKPIT_H
#include "raster.h"

/* Layout on the display, in pixels, for a display of w x h. */
struct tt_layout {
    int strip_x, strip_y, strip_w, strip_h;      /* warning lights (top layer) */
    int clus_x, clus_y, clus_w, clus_h;          /* cluster (middle layer) */
    int ivi_x, ivi_y, ivi_w, ivi_h;              /* infotainment (bottom layer) */
};
void tt_layout(int w, int h, struct tt_layout *l);

struct tt_cluster_view {
    double speed, rpm;
    int gear;                 /* -1 R, 0 N */
    int ignition;
    char status[96];          /* bottom line, e.g. verified frame count */
    unsigned frame;
};
void tt_cluster_render(const struct tt_buf *b, const struct tt_cluster_view *v);

enum tt_ivi_mode { IVI_NORMAL, IVI_HANG, IVI_OVERDRAW };
void tt_ivi_render(const struct tt_buf *b, unsigned frame, enum tt_ivi_mode mode, const char *note);

#endif
