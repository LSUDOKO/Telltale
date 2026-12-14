/* telltale_logic.h: which warning lights must be lit right now.
 *
 * Pure function of the vehicle signals and the time, so it is tested on the
 * host and runs unchanged on QNX. Rules:
 *  - Start-up check: for TT_BULB_CHECK_MS after ignition on, every warning
 *    light is lit, so the driver can see each one works.
 *  - Indicators flash at TT_FLASH_HZ, 50 % duty, in phase with the moment the
 *    indicator was commanded on.
 *  - Seatbelt: steady when unbuckled, flashing above TT_BELT_FLASH_KPH.
 *  - Silence is a fault: once the ignition is on, a safety signal (brake,
 *    ABS, airbag, oil) not refreshed for TT_STALE_MS lights its warning, and
 *    the light is marked stale. */
#ifndef TT_LOGIC_H
#define TT_LOGIC_H
#include <stdint.h>
#include "signals.h"

#define TT_BULB_CHECK_MS   2000
#define TT_FLASH_HZ        1.5     /* 90 flashes a minute */
#define TT_BELT_FLASH_KPH  25.0
#define TT_STALE_MS        500

enum tt_lamp {
    TT_BRAKE, TT_ABS, TT_AIRBAG, TT_OIL, TT_BATTERY, TT_COOLANT,
    TT_SEATBELT, TT_ENGINE, TT_TURN_L, TT_TURN_R, TT_HIGHBEAM,
    TT_LAMP_COUNT
};

enum tt_color { TT_RED, TT_AMBER, TT_GREEN, TT_BLUE };

struct tt_lamp_info {
    const char *name;
    enum tt_color color;
    int sig;          /* signal that drives it */
    int safety;       /* 1: silence lights it */
};

const struct tt_lamp_info *tt_lamp_info(int lamp);
uint32_t tt_color_rgba(enum tt_color c);   /* 0xAARRGGBB */

struct tt_logic {
    uint64_t ign_on_ns;              /* when ignition last went on; 0 = off */
    uint64_t flash_start_ns[TT_LAMP_COUNT];
    int was_on[TT_LAMP_COUNT];       /* commanded, last call */
};

struct tt_lamps {
    uint8_t lit[TT_LAMP_COUNT];      /* what the driver must see now */
    uint8_t stale[TT_LAMP_COUNT];    /* lit because its signal went silent */
    uint8_t bulb_check;
    uint32_t mask;                   /* bit i = lit[i] */
};

void tt_logic_init(struct tt_logic *l);
void tt_logic_eval(struct tt_logic *l, const struct tt_vehicle *v, uint64_t now_ns,
                   struct tt_lamps *out);

/* ns until the next moment the result can change by time alone (flash edge,
 * end of bulb check, a signal turning stale); UINT64_MAX if never. */
uint64_t tt_logic_next_edge(const struct tt_logic *l, const struct tt_vehicle *v, uint64_t now_ns);

#endif
