/* signals.h: the vehicle signals Telltale shows, and their text wire format.
 *
 * Senders write lines such as "speed=88.5 brake=1\n" to /dev/vehicle. Every
 * signal carries the time it last arrived, so a sender that goes silent is
 * itself a fault ("silence is a warning"). Portable C, no QNX calls. */
#ifndef TT_SIGNALS_H
#define TT_SIGNALS_H
#include <stdint.h>
#include <stddef.h>

enum tt_sig {
    SIG_IGNITION,       /* 0 off, 1 on */
    SIG_SPEED,          /* km/h */
    SIG_RPM,            /* rev/min */
    SIG_GEAR,           /* -1 R, 0 N, 1..8 */
    SIG_BRAKE,          /* brake system fault or parking brake on */
    SIG_ABS,            /* ABS fault */
    SIG_AIRBAG,         /* airbag fault */
    SIG_OIL,            /* oil pressure low */
    SIG_BATTERY,        /* charging fault */
    SIG_COOLANT,        /* coolant over temperature */
    SIG_SEATBELT,       /* driver seatbelt unbuckled */
    SIG_ENGINE,         /* engine check (MIL) */
    SIG_TURN_L,         /* left indicator commanded */
    SIG_TURN_R,         /* right indicator commanded */
    SIG_HIGHBEAM,       /* high beam on */
    SIG_COUNT
};

struct tt_signal {
    double value;
    uint64_t t_ns;      /* arrival time (monotonic ns); 0 = never received */
    uint32_t seq;       /* bumped on every write, changed or not */
};

struct tt_vehicle {
    struct tt_signal s[SIG_COUNT];
    uint32_t gen;       /* bumped when any value changes */
};

const char *tt_sig_name(int sig);
int tt_sig_lookup(const char *name, size_t len);   /* -1 if unknown */
int tt_sig_valid(int sig, double v);               /* range check */

/* Apply one buffer of "name=value" tokens separated by spaces, commas or
 * newlines. Returns the number of signals applied, or -1 on the first bad
 * token (tokens before it stay applied). *changed is set if any value
 * changed. Unknown names and out-of-range values are errors. */
int tt_apply(struct tt_vehicle *v, const char *buf, size_t len,
             uint64_t now_ns, int *changed, char *err, size_t errlen);

/* Text dump, one "name=value age_ms" line per signal, for cat /dev/vehicle. */
size_t tt_format(const struct tt_vehicle *v, uint64_t now_ns, char *out, size_t cap);

#endif
