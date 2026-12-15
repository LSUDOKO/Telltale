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

static void scene(const char *dir, const char *name, uint32_t mask, enum tt_ivi_mode m, double speed,
                  const char *state, unsigned long long ver, unsigned long long fr, unsigned frame)
{
    int W = 1280, H = 768;
    struct tt_layout L; tt_layout(W, H, &L);
    static uint32_t full[1280 * 768], clus[1280 * 768], strip[1280 * 768];
    struct tt_buf F = { full, W, H, W };
    struct tt_buf C = { clus, L.clus_w, L.clus_h, L.clus_w };
    struct tt_buf S = { strip, L.strip_w, L.strip_h, L.strip_w };
    tt_ivi_render(&F, frame, m == IVI_OVERDRAW ? IVI_NORMAL : m, m == IVI_OVERDRAW ? "FAULT INJECTED \xc2\xb7 DRAWING OVER THE LAMPS" : "");
    struct tt_cluster_view v;
    memset(&v, 0, sizeof v);
    v.speed = speed; v.rpm = speed * 31; v.gear = speed > 0 ? 4 : 0; v.ignition = state != 0;
    v.stats = state && *state;
    if (state) snprintf(v.state, sizeof v.state, "%s", state);
    v.verified = ver; v.frames = fr; v.p99_us = 2400;
    tt_cluster_render(&C, &v);
    blit(&F, &C, L.clus_x, L.clus_y);
    struct tt_lamps lamps; memset(&lamps, 0, sizeof lamps);
    for (int i = 0; i < TT_LAMP_COUNT; i++) lamps.lit[i] = (mask >> i) & 1;
    tt_strip_render(&S, &lamps);
    blit(&F, &S, L.strip_x, L.strip_y);
    if (m == IVI_OVERDRAW) {                 /* the bad app on top of everything */
        struct tt_buf T = { full, W, H / 8, W };
        tt_ivi_advert(&T, H / 8);
    }
    save(&F, dir, name);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    scene(dir, "all-lamps", (1u << TT_LAMP_COUNT) - 1, IVI_NORMAL, 0, "START-UP CHECK", 35, 35, 0);
    scene(dir, "driving", (1u << TT_BRAKE) | (1u << TT_TURN_L), IVI_NORMAL, 88, "OK", 18432, 18432, 900);
    scene(dir, "overdraw", (1u << TT_BRAKE), IVI_OVERDRAW, 88, "OK", 18491, 18491, 1500);
    scene(dir, "fault", (1u << TT_OIL), IVI_NORMAL, 64, "FAULT", 52, 2429, 300);
    scene(dir, "ignition-off", 0, IVI_NORMAL, 0, 0, 0, 0, 0);
    return 0;
}
