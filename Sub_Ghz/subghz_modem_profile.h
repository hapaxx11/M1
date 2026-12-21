/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MODEM_PROFILE_H
#define SUBGHZ_MODEM_PROFILE_H

#include <stdint.h>

#define SUBGHZ_MOD_PRESET_FM476      3U
#define SUBGHZ_MOD_PRESET_MSK100K    5U
#define SUBGHZ_MOD_PRESET_FORD_FM24K 7U
#define SUBGHZ_MOD_PRESET_HONDA_FM 8U
#define SUBGHZ_MOD_PRESET_COUNT  9U

typedef struct {
    const char *label;
    const char *flipper_name;
    uint8_t     mod;
    uint8_t     si446x_mod_type;
    uint32_t    deviation_hz;
    uint32_t    data_rate_sps;
    uint32_t    rx_bandwidth_hz;
    const uint8_t *commands;
    uint16_t    commands_size;
} SubGhzModemProfile;

extern const SubGhzModemProfile subghz_modem_profiles[SUBGHZ_MOD_PRESET_COUNT];

const SubGhzModemProfile *subghz_modem_profile_get(uint8_t index);
int16_t subghz_modem_profile_find_flipper(const char *flipper_name);
int16_t subghz_modem_profile_resolve(uint8_t requested_mod, int16_t profile_idx);

static inline uint16_t subghz_modem_profile_min_pulse(const SubGhzModemProfile *profile)
{
    return profile && profile->data_rate_sps >= 50000u ? 5u : 50u;
}

#endif /* SUBGHZ_MODEM_PROFILE_H */
