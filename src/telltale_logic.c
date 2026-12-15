#include "telltale_logic.h"
#include <string.h>

#define MS 1000000ull

static const struct tt_lamp_info lamps[TT_LAMP_COUNT] = {
    [TT_BRAKE]    = { "brake",    TT_RED,   SIG_BRAKE,    1 },
    [TT_ABS]      = { "abs",      TT_AMBER, SIG_ABS,      1 },
    [TT_AIRBAG]   = { "airbag",   TT_RED,   SIG_AIRBAG,   1 },
    [TT_OIL]      = { "oil",      TT_RED,   SIG_OIL,      1 },
    [TT_BATTERY]  = { "battery",  TT_RED,   SIG_BATTERY,  0 },
    [TT_COOLANT]  = { "coolant",  TT_RED,   SIG_COOLANT,  0 },
    [TT_SEATBELT] = { "seatbelt", TT_RED,   SIG_SEATBELT, 0 },
    [TT_ENGINE]   = { "engine",   TT_AMBER, SIG_ENGINE,   0 },
    [TT_TURN_L]   = { "turn_l",   TT_GREEN, SIG_TURN_L,   0 },
    [TT_TURN_R]   = { "turn_r",   TT_GREEN, SIG_TURN_R,   0 },
    [TT_HIGHBEAM] = { "highbeam", TT_BLUE,  SIG_HIGHBEAM, 0 },
};

const struct tt_lamp_info *tt_lamp_info(int lamp)
{
    return (lamp >= 0 && lamp < TT_LAMP_COUNT) ? &lamps[lamp] : 0;
}

uint32_t tt_color_rgba(enum tt_color c)
{
    switch (c) {
    case TT_RED:   return 0xffff3b30;   /* ISO 2575 red */
    case TT_AMBER: return 0xffffb000;
    case TT_GREEN: return 0xff2bd96b;
    case TT_BLUE:  return 0xff2f7bff;
    }
    return 0xffffffff;
}

void tt_logic_init(struct tt_logic *l)
{
    memset(l, 0, sizeof *l);
}

static const uint64_t half_period = (uint64_t)(1e9 / TT_FLASH_HZ / 2);

static int flashing(int lamp, const struct tt_vehicle *v)
{
    if (lamp == TT_TURN_L || lamp == TT_TURN_R)
        return 1;
    if (lamp == TT_SEATBELT)
        return v->s[SIG_SPEED].value > TT_BELT_FLASH_KPH;
    return 0;
}

static int is_stale(const struct tt_signal *s, uint64_t now)
{
    return s->t_ns == 0 || now - s->t_ns > TT_STALE_MS * MS;
}

void tt_logic_eval(struct tt_logic *l, const struct tt_vehicle *v, uint64_t now,
                   struct tt_lamps *out)
{
    memset(out, 0, sizeof *out);
    int ign = v->s[SIG_IGNITION].t_ns && v->s[SIG_IGNITION].value >= 1;
    if (!ign) {
        l->ign_on_ns = 0;
        memset(l->was_on, 0, sizeof l->was_on);
        return;                         /* ignition off: all dark */
    }
    if (l->ign_on_ns == 0)
        l->ign_on_ns = now ? now : 1;
    if (now - l->ign_on_ns < TT_BULB_CHECK_MS * MS) {
        out->bulb_check = 1;
        for (int i = 0; i < TT_LAMP_COUNT; i++)
            out->lit[i] = 1;
        out->mask = (1u << TT_LAMP_COUNT) - 1;
        return;
    }
    for (int i = 0; i < TT_LAMP_COUNT; i++) {
        const struct tt_signal *s = &v->s[lamps[i].sig];
        int on = s->t_ns && s->value >= 1;
        if (lamps[i].safety && is_stale(s, now)) {
            on = 1;
            out->stale[i] = 1;
        }
        if (on && !l->was_on[i])
            l->flash_start_ns[i] = now;
        l->was_on[i] = on;
        int lit = on;
        if (on && flashing(i, v) && !out->stale[i])
            lit = ((now - l->flash_start_ns[i]) / half_period) % 2 == 0;
        out->lit[i] = (uint8_t)lit;
        if (lit)
            out->mask |= 1u << i;
    }
}

uint64_t tt_logic_next_edge(const struct tt_logic *l, const struct tt_vehicle *v, uint64_t now)
{
    uint64_t best = UINT64_MAX;
    int ign = v->s[SIG_IGNITION].t_ns && v->s[SIG_IGNITION].value >= 1;
    if (!ign)
        return best;
    if (l->ign_on_ns && now - l->ign_on_ns < TT_BULB_CHECK_MS * MS)
        return l->ign_on_ns + TT_BULB_CHECK_MS * MS - now;
    for (int i = 0; i < TT_LAMP_COUNT; i++) {
        const struct tt_signal *s = &v->s[lamps[i].sig];
        if (lamps[i].safety && s->t_ns && !is_stale(s, now)) {
            uint64_t d = s->t_ns + TT_STALE_MS * MS + 1 - now;
            if (d < best) best = d;
        }
        if (l->was_on[i] && flashing(i, v)) {
            uint64_t into = (now - l->flash_start_ns[i]) % half_period;
            uint64_t d = half_period - into;
            if (d < best) best = d;
        }
    }
    return best;
}
