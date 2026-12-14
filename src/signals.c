#include "signals.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const struct { const char *name; double lo, hi; } meta[SIG_COUNT] = {
    [SIG_IGNITION] = { "ignition", 0, 1 },
    [SIG_SPEED]    = { "speed",    0, 400 },
    [SIG_RPM]      = { "rpm",      0, 12000 },
    [SIG_GEAR]     = { "gear",    -1, 8 },
    [SIG_BRAKE]    = { "brake",    0, 1 },
    [SIG_ABS]      = { "abs",      0, 1 },
    [SIG_AIRBAG]   = { "airbag",   0, 1 },
    [SIG_OIL]      = { "oil",      0, 1 },
    [SIG_BATTERY]  = { "battery",  0, 1 },
    [SIG_COOLANT]  = { "coolant",  0, 1 },
    [SIG_SEATBELT] = { "seatbelt", 0, 1 },
    [SIG_ENGINE]   = { "engine",   0, 1 },
    [SIG_TURN_L]   = { "turn_l",   0, 1 },
    [SIG_TURN_R]   = { "turn_r",   0, 1 },
    [SIG_HIGHBEAM] = { "highbeam", 0, 1 },
};

const char *tt_sig_name(int sig)
{
    return (sig >= 0 && sig < SIG_COUNT) ? meta[sig].name : "?";
}

int tt_sig_lookup(const char *name, size_t len)
{
    for (int i = 0; i < SIG_COUNT; i++)
        if (strlen(meta[i].name) == len && memcmp(meta[i].name, name, len) == 0)
            return i;
    return -1;
}

int tt_sig_valid(int sig, double v)
{
    if (sig < 0 || sig >= SIG_COUNT || !isfinite(v))
        return 0;
    if (v < meta[sig].lo || v > meta[sig].hi)
        return 0;
    /* flags and gear are whole numbers */
    if (sig != SIG_SPEED && sig != SIG_RPM && v != floor(v))
        return 0;
    return 1;
}

static int is_sep(char c) { return c == ' ' || c == ',' || c == '\n' || c == '\r' || c == '\t' || c == ';'; }

int tt_apply(struct tt_vehicle *v, const char *buf, size_t len,
             uint64_t now_ns, int *changed, char *err, size_t errlen)
{
    size_t i = 0;
    int n = 0;
    *changed = 0;
    if (err && errlen) err[0] = 0;
    while (i < len) {
        while (i < len && is_sep(buf[i])) i++;
        if (i >= len || buf[i] == 0) break;
        size_t s = i;
        while (i < len && !is_sep(buf[i]) && buf[i]) i++;
        const char *tok = buf + s;
        size_t tl = i - s;
        const char *eq = memchr(tok, '=', tl);
        if (!eq) {
            if (err) snprintf(err, errlen, "no '=' in \"%.*s\"", (int)tl, tok);
            return -1;
        }
        int sig = tt_sig_lookup(tok, (size_t)(eq - tok));
        if (sig < 0) {
            if (err) snprintf(err, errlen, "unknown signal \"%.*s\"", (int)(eq - tok), tok);
            return -1;
        }
        char num[32];
        size_t nl = tl - (size_t)(eq - tok) - 1;
        if (nl == 0 || nl >= sizeof num) {
            if (err) snprintf(err, errlen, "bad value for %s", meta[sig].name);
            return -1;
        }
        memcpy(num, eq + 1, nl);
        num[nl] = 0;
        char *end;
        double val = strtod(num, &end);
        if (*end || !tt_sig_valid(sig, val)) {
            if (err) snprintf(err, errlen, "%s=%s out of range [%g, %g]", meta[sig].name, num,
                              meta[sig].lo, meta[sig].hi);
            return -1;
        }
        struct tt_signal *p = &v->s[sig];
        if (p->t_ns == 0 || p->value != val) {
            p->value = val;
            *changed = 1;
        }
        p->t_ns = now_ns ? now_ns : 1;
        p->seq++;
        n++;
    }
    if (*changed)
        v->gen++;
    return n;
}

size_t tt_format(const struct tt_vehicle *v, uint64_t now_ns, char *out, size_t cap)
{
    size_t o = 0;
    for (int i = 0; i < SIG_COUNT && o < cap; i++) {
        const struct tt_signal *p = &v->s[i];
        int w;
        if (p->t_ns == 0)
            w = snprintf(out + o, cap - o, "%-9s -        never\n", meta[i].name);
        else
            w = snprintf(out + o, cap - o, "%-9s %-8g %llu ms ago\n", meta[i].name, p->value,
                         (unsigned long long)((now_ns - p->t_ns) / 1000000ull));
        if (w < 0) break;
        o += (size_t)w;
    }
    if (o >= cap) o = cap - 1;
    return o;
}
