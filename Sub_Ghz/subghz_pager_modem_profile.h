/* See COPYING.txt for license details. */

#ifndef SUBGHZ_PAGER_MODEM_PROFILE_H
#define SUBGHZ_PAGER_MODEM_PROFILE_H

#include "subghz_modem_profile.h"

typedef enum {
    SUBGHZ_PAGER_MODEM_FM95 = 0,
    SUBGHZ_PAGER_MODEM_POCSAG,
    SUBGHZ_PAGER_MODEM_POCSAG_WIDE,
    SUBGHZ_PAGER_MODEM_FLEX2,
    SUBGHZ_PAGER_MODEM_FLEX4_3200,
    SUBGHZ_PAGER_MODEM_FLEX4_6400,
    SUBGHZ_PAGER_MODEM_TX,
    SUBGHZ_PAGER_MODEM_FLEX_SYNC_1600,
    SUBGHZ_PAGER_MODEM_FLEX4_TX_3200,
    SUBGHZ_PAGER_MODEM_FLEX4_TX_6400,
    SUBGHZ_PAGER_MODEM_COUNT,
} SubGhzPagerModemIndex;

const SubGhzModemProfile *subghz_pager_modem_profile_get(uint8_t index);
const char *subghz_pager_modem_profile_short_label(const SubGhzModemProfile *profile);

static inline int subghz_pager_modem_profile_is_flex4(const SubGhzModemProfile *profile)
{
    return profile != 0 && profile->si446x_mod_type == 4U;
}

#endif /* SUBGHZ_PAGER_MODEM_PROFILE_H */
