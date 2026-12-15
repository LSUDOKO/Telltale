/* preview: render the whole cockpit on the host, the way the QNX layers
 * stack it (infotainment, then cluster, then warning lights), to PPM files.
 * For checking the look without a QNX guest. */
#include "../src/cockpit.h"
#include "../src/strip.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void blit(const struct tt_buf *dst, const struct tt_buf *src, int x, int y)
{
    for (int j = 0; j < src->h; j++)
        memcpy(tt_at(dst, x, y + j), tt_at(src, 0, j), (size_t)src->w * 4);
}

static void save(const struct tt_buf *b, const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", b->w, b->h);
    for (int y = 0; y < b->h; y++)
        for (int x = 0; x < b->w; x++) {
            uint32_t p = *tt_at(b, x, y);
            unsigned char rgb[3] = { (unsigned char)(p >> 16), (unsigned char)(p >> 8), (unsigned char)p };
            fwrite(rgb, 1, 3, f);
        }
    fclose(f);
    printf("%s\n", path);
}

static void scene(const char *dir, const char *name, uint32_t mask, enum tt_ivi_mode m, double speed, const char *status)
{
    int W = 1280, H = 768;
    struct tt_layout L; tt_layout(W, H, &L);
    static uint32_t full[1280 * 768], clus[1280 * 768], strip[1280 * 768];
    struct tt_buf F = { full, W, H, W };
    struct tt_buf C = { clus, L.clus_w, L.clus_h, L.clus_w };
    struct tt_buf S = { strip, L.strip_w, L.strip_h, L.strip_w };
    tt_ivi_render(&F, 120, m == IVI_OVERDRAW ? IVI_NORMAL : m, "");
    struct tt_cluster_view v = { speed, speed * 38, speed > 0 ? 4 : 0, 1, "", 0 };
    snprintf(v.status, sizeof v.status, "%s", status);
    tt_cluster_render(&C, &v);
    blit(&F, &C, L.clus_x, L.clus_y);
    struct tt_lamps lamps; memset(&lamps, 0, sizeof lamps);
    for (int i = 0; i < TT_LAMP_COUNT; i++) lamps.lit[i] = (mask >> i) & 1;
    tt_strip_render(&S, &lamps);
    blit(&F, &S, L.strip_x, L.strip_y);
    if (m == IVI_OVERDRAW) {                 /* the bad app on top of everything */
        struct tt_buf T = { full, W, H / 8, W };
        tt_vgrad(&T, 0, 0, W, H / 8, 0xffd81159u, 0xff8f0f3fu);
        tt_text_c(&T, W / 2, H / 16 - 14, 4, "SPECIAL OFFER! TAP HERE", 0xffffffffu);
    }
    save(&F, dir, name);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    scene(dir, "all-lamps", (1u << TT_LAMP_COUNT) - 1, IVI_NORMAL, 0, "START-UP CHECK");
    scene(dir, "driving", (1u << TT_BRAKE) | (1u << TT_TURN_L), IVI_NORMAL, 88, "TELLTALE OK  VERIFIED 18432/18432 FRAMES");
    scene(dir, "overdraw", (1u << TT_BRAKE), IVI_OVERDRAW, 88, "OVERDRAW SEEN");
    return 0;
}
