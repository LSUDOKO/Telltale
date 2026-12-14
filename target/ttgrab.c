/* ttgrab: save what the display shows right now, as a PPM image.
 * It reads the composed display with screen_read_display(), the same call
 * telltaled uses, so the picture is what the driver sees.
 *
 *   ttgrab out.ppm          one picture
 *   ttgrab - <fps>          a stream of PPM pictures on stdout, for ffmpeg */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <screen/screen.h>

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: ttgrab out.ppm\n"); return 2; }
    screen_context_t dm;
    if (screen_create_context(&dm, SCREEN_DISPLAY_MANAGER_CONTEXT)) { perror("context"); return 1; }
    screen_display_t ds[4];
    int sz[2];
    screen_get_context_property_pv(dm, SCREEN_PROPERTY_DISPLAYS, (void **)ds);
    screen_get_display_property_iv(ds[0], SCREEN_PROPERTY_SIZE, sz);
    screen_pixmap_t pix;
    screen_buffer_t buf;
    int fmt = SCREEN_FORMAT_RGBA8888, use = SCREEN_USAGE_READ | SCREEN_USAGE_NATIVE, stride;
    void *p;
    screen_create_pixmap(&pix, dm);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_FORMAT, &fmt);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_USAGE, &use);
    screen_set_pixmap_property_iv(pix, SCREEN_PROPERTY_BUFFER_SIZE, sz);
    screen_create_pixmap_buffer(pix);
    screen_get_pixmap_property_pv(pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf);
    screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, &p);
    screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &stride);
    int stream = argv[1][0] == '-' && !argv[1][1];
    double fps = stream && argc > 2 ? atof(argv[2]) : 0;
    FILE *f = stream ? stdout : fopen(argv[1], "wb");
    if (!f) { perror(argv[1]); return 1; }
    unsigned char *row = malloc((size_t)sz[0] * 3);
    struct timespec next;
    clock_gettime(CLOCK_MONOTONIC, &next);
    do {
        if (screen_read_display(ds[0], buf, 0, NULL, 0)) { perror("screen_read_display"); return 1; }
        fprintf(f, "P6\n%d %d\n255\n", sz[0], sz[1]);
        for (int y = 0; y < sz[1]; y++) {
            const unsigned *src = (const unsigned *)((char *)p + y * stride);
            for (int x = 0; x < sz[0]; x++) {
                row[3 * x] = src[x] >> 16; row[3 * x + 1] = src[x] >> 8; row[3 * x + 2] = src[x];
            }
            if (fwrite(row, 3, sz[0], f) != (size_t)sz[0]) return 0;    /* reader went away */
        }
        fflush(f);
        if (fps > 0) {
            long step = (long)(1e9 / fps);
            next.tv_nsec += step;
            while (next.tv_nsec >= 1000000000L) { next.tv_nsec -= 1000000000L; next.tv_sec++; }
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        }
    } while (stream);
    if (!stream) fclose(f);
    return 0;
}
