/* Host tests for the portable core: signals, warning-light logic, renderer
 * and the pixel check. Build and run: make test */
#include "../src/signals.h"
#include "../src/telltale_logic.h"
#include "../src/strip.h"
#include "../src/font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define MS 1000000ull

static int apply(struct tt_vehicle *v, const char *s, uint64_t t)
{
    int ch; char err[128];
    return tt_apply(v, s, strlen(s), t, &ch, err, sizeof err);
}

static void test_signals(void)
{
    struct tt_vehicle v; memset(&v, 0, sizeof v);
    int ch; char err[128];
    CHECK(tt_apply(&v, "speed=88.5 brake=1\n", 19, 5, &ch, err, sizeof err) == 2);
    CHECK(ch == 1 && v.gen == 1);
    CHECK(v.s[SIG_SPEED].value == 88.5 && v.s[SIG_BRAKE].value == 1);
    CHECK(tt_apply(&v, "speed=88.5", 10, 6, &ch, err, sizeof err) == 1 && ch == 0 && v.gen == 1);
    CHECK(v.s[SIG_SPEED].t_ns == 6 && v.s[SIG_SPEED].seq == 2);   /* refresh without change */
    CHECK(tt_apply(&v, "warp=9", 6, 7, &ch, err, sizeof err) == -1 && strstr(err, "unknown"));
    CHECK(tt_apply(&v, "brake=2", 7, 7, &ch, err, sizeof err) == -1 && strstr(err, "range"));
    CHECK(tt_apply(&v, "brake=0.5", 9, 7, &ch, err, sizeof err) == -1);
    CHECK(tt_apply(&v, "gear=-1,rpm=900", 15, 8, &ch, err, sizeof err) == 2);
    CHECK(tt_apply(&v, "speed=", 6, 8, &ch, err, sizeof err) == -1);
    CHECK(tt_apply(&v, "speed=nan", 9, 8, &ch, err, sizeof err) == -1);
    CHECK(tt_apply(&v, "speed", 5, 8, &ch, err, sizeof err) == -1);
    CHECK(tt_apply(&v, "  \n ", 4, 8, &ch, err, sizeof err) == 0);
    CHECK(tt_sig_lookup("turn_l", 6) == SIG_TURN_L && tt_sig_lookup("turn", 4) == -1);
    char out[2048];
    size_t n = tt_format(&v, 1000 * MS, out, sizeof out);
    CHECK(n > 0 && strstr(out, "speed") && strstr(out, "never"));
}

static void test_logic(void)
{
    struct tt_vehicle v; memset(&v, 0, sizeof v);
    struct tt_logic l; tt_logic_init(&l);
    struct tt_lamps o;
    uint64_t t = 1000 * MS;

    tt_logic_eval(&l, &v, t, &o);
    CHECK(o.mask == 0);                                  /* ignition off: dark */

    apply(&v, "ignition=1 brake=0 abs=0 airbag=0 oil=0", t);
    tt_logic_eval(&l, &v, t, &o);
    CHECK(o.bulb_check && o.mask == (1u << TT_LAMP_COUNT) - 1);   /* start-up check */
    CHECK(tt_logic_next_edge(&l, &v, t) == TT_BULB_CHECK_MS * MS);

    t += TT_BULB_CHECK_MS * MS;
    apply(&v, "brake=0 abs=0 airbag=0 oil=0", t);
    tt_logic_eval(&l, &v, t, &o);
    CHECK(!o.bulb_check && o.mask == 0);

    apply(&v, "brake=1", t);
    tt_logic_eval(&l, &v, t, &o);
    CHECK(o.lit[TT_BRAKE] && o.mask == 1u << TT_BRAKE);

    /* silence: safety signals not refreshed for TT_STALE_MS light up */
    t += (TT_STALE_MS + 1) * MS;
    apply(&v, "brake=0", t);
    tt_logic_eval(&l, &v, t, &o);
    CHECK(!o.lit[TT_BRAKE] && o.lit[TT_ABS] && o.stale[TT_ABS] && o.lit[TT_AIRBAG] && o.lit[TT_OIL]);
    CHECK(!o.lit[TT_BATTERY]);                            /* non-safety: no stale rule */

    /* indicator flashes at 1.5 Hz: lit, dark after 333 ms, lit after 667 ms */
    apply(&v, "abs=0 airbag=0 oil=0 turn_l=1", t);
    tt_logic_eval(&l, &v, t, &o);
    CHECK(o.lit[TT_TURN_L]);
    uint64_t e = tt_logic_next_edge(&l, &v, t);
    CHECK(e > 330 * MS && e <= 334 * MS);
    tt_logic_eval(&l, &v, t + 340 * MS, &o);
    CHECK(!o.lit[TT_TURN_L]);
    tt_logic_eval(&l, &v, t + 670 * MS, &o);
    CHECK(o.lit[TT_TURN_L]);

    /* seatbelt: steady below 25 km/h, flashing above */
    apply(&v, "turn_l=0 seatbelt=1 speed=10", t);
    tt_logic_eval(&l, &v, t, &o);
    tt_logic_eval(&l, &v, t + 400 * MS, &o);
    CHECK(o.lit[TT_SEATBELT]);
    apply(&v, "speed=60", t + 400 * MS);
    tt_logic_eval(&l, &v, t + 1000 * MS, &o);     /* 3rd half-period since the belt warning began: dark */
    CHECK(!o.lit[TT_SEATBELT]);

    /* ignition off then on again: a new start-up check */
    apply(&v, "ignition=0", t + 2000 * MS);
    tt_logic_eval(&l, &v, t + 2000 * MS, &o);
    CHECK(o.mask == 0);
    apply(&v, "ignition=1", t + 3000 * MS);
    tt_logic_eval(&l, &v, t + 3000 * MS, &o);
    CHECK(o.bulb_check);
}

static void test_strip(void)
{
    int W = 1280, H = 96;
    uint32_t *px = calloc((size_t)W * H, 4);
    struct tt_buf b = { px, W, H, W };
    struct tt_lamps want; memset(&want, 0, sizeof want);
    want.lit[TT_BRAKE] = want.lit[TT_TURN_R] = want.lit[TT_ENGINE] = 1;
    tt_strip_render(&b, &want);

    /* cells do not overlap and stay inside the strip */
    for (int i = 0; i < TT_LAMP_COUNT; i++) {
        struct tt_cell a; tt_strip_cell(i, W, H, &a);
        CHECK(a.x >= 0 && a.x + a.w <= W && a.y >= 0 && a.y + a.h <= H);
        CHECK(tt_strip_lit_pixels(i, W, H) > 200);       /* every icon has substance */
        for (int j = i + 1; j < TT_LAMP_COUNT; j++) {
            struct tt_cell c; tt_strip_cell(j, W, H, &c);
            CHECK(a.x + a.w <= c.x || c.x + c.w <= a.x);
        }
    }

    struct tt_check k;
    tt_strip_check(&b, &want, &k);
    CHECK(k.bad == 0 && k.diff_px == 0);
    CHECK(k.seen[TT_BRAKE] == TT_SEEN_LIT_ST && k.seen[TT_ABS] == TT_SEEN_DARK_ST);

    /* something paints over half the brake light: seen as obscured */
    struct tt_cell c; tt_strip_cell(TT_BRAKE, W, H, &c);
    tt_rect(&b, c.x, c.y, c.w / 2, c.h, 0xff303030);
    tt_strip_check(&b, &want, &k);
    CHECK(!k.ok[TT_BRAKE] && k.seen[TT_BRAKE] == TT_SEEN_OBSCURED && k.bad == 1 && k.diff_px > 0);

    /* the whole strip covered: every lamp fails, lit or dark, since the
     * driver can see none of them */
    tt_fill(&b, 0xff202020);
    tt_strip_check(&b, &want, &k);
    CHECK(k.bad == TT_LAMP_COUNT);
    for (int i = 0; i < TT_LAMP_COUNT; i++) CHECK(k.seen[i] == TT_SEEN_OBSCURED);

    /* an advert banner over a strip with nothing lit: still a failure */
    struct tt_lamps dark; memset(&dark, 0, sizeof dark);
    tt_strip_render(&b, &dark);
    tt_rect(&b, 0, 0, W, H, 0xff3c1f5e);
    tt_text(&b, TT_F_AD28, 20, 50, TT_LEFT, 0, "SPECIAL OFFER", 0xffffffff);
    tt_strip_check(&b, &dark, &k);
    CHECK(k.bad == TT_LAMP_COUNT);

    /* a small cover over one dark lamp's cell */
    tt_strip_render(&b, &dark);
    struct tt_cell oc; tt_strip_cell(TT_OIL, W, H, &oc);
    tt_rect(&b, oc.x, oc.y, oc.w / 3, oc.h / 3, 0xffcccccc);
    tt_strip_check(&b, &dark, &k);
    CHECK(k.bad == 1 && !k.ok[TT_OIL] && k.seen[TT_OIL] == TT_SEEN_OBSCURED);

    /* a few stray pixels (one in a cell) are tolerated */
    tt_strip_render(&b, &dark);
    tt_rect(&b, oc.x + 2, oc.y + 2, 2, 2, 0xffcccccc);
    tt_strip_check(&b, &dark, &k);
    CHECK(k.bad == 0);

    /* a lamp lit that should be dark (e.g. a stale frame) is a failure too */
    tt_strip_render(&b, &want);
    struct tt_lamps none; memset(&none, 0, sizeof none);
    tt_strip_check(&b, &none, &k);
    CHECK(k.bad == 3);

    /* a different screen size still lays out and checks */
    struct tt_buf s = { px, 800, 64, 800 };
    tt_strip_render(&s, &want);
    tt_strip_check(&s, &want, &k);
    CHECK(k.bad == 0);
    free(px);
}

int main(void)
{
    test_signals();
    test_logic();
    test_strip();
    printf("%d/%d checks passed\n", checks - fails, checks);
    return fails != 0;
}
