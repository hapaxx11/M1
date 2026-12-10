/* See COPYING.txt for license details. */

#include "subghz_pager_modem_profile.h"
#include "subghz_additional_modem_profile_data.h"
#include <stddef.h>

#define SCAN_MOD_FSK  2U
#define SI446X_MOD_2FSK 2U
#define SI446X_MOD_4FSK 4U

static const uint8_t pager_fm95_commands[] = { SUBGHZ_PROFILE_PAGER_FM95_COMMANDS };
static const uint8_t pager_pocsag_commands[] = { SUBGHZ_PROFILE_PAGER_POCSAG_COMMANDS };
static const uint8_t pager_pocsag_wide_commands[] = { SUBGHZ_PROFILE_PAGER_POCSAG_WIDE_COMMANDS };
static const uint8_t pager_flex2_commands[] = { SUBGHZ_PROFILE_PAGER_FLEX2_COMMANDS };
static const uint8_t pager_flex4_3200_commands[] = { SUBGHZ_PROFILE_PAGER_FLEX4_3200_COMMANDS };
static const uint8_t pager_flex4_6400_commands[] = { SUBGHZ_PROFILE_PAGER_FLEX4_6400_COMMANDS };
static const uint8_t pager_tx_commands[] = { SUBGHZ_PROFILE_PAGER_TX_COMMANDS };
static const uint8_t pager_flex_sync_1600_commands[] = {
    SUBGHZ_PROFILE_PAGER_FLEX_SYNC_1600_COMMANDS
};
static const uint8_t pager_flex4_tx_3200_commands[] = {
    SUBGHZ_PROFILE_PAGER_FLEX4_TX_3200_COMMANDS
};
static const uint8_t pager_flex4_tx_6400_commands[] = {
    SUBGHZ_PROFILE_PAGER_FLEX4_TX_6400_COMMANDS
};

static const SubGhzModemProfile pager_profiles[SUBGHZ_PAGER_MODEM_COUNT] = {
    [SUBGHZ_PAGER_MODEM_FM95] = {
        "FM95", "FM95", SCAN_MOD_FSK, SI446X_MOD_2FSK, 9521, 4798, 270833,
        pager_fm95_commands, sizeof(pager_fm95_commands) },
    [SUBGHZ_PAGER_MODEM_POCSAG] = {
        "POCSAG", "POCSAG", SCAN_MOD_FSK, SI446X_MOD_2FSK, 31738, 2400, 58036,
        pager_pocsag_commands, sizeof(pager_pocsag_commands) },
    [SUBGHZ_PAGER_MODEM_POCSAG_WIDE] = {
        "POCSAG-W", "POCSAG-W", SCAN_MOD_FSK, SI446X_MOD_2FSK, 31738, 2400, 116071,
        pager_pocsag_wide_commands, sizeof(pager_pocsag_wide_commands) },
    [SUBGHZ_PAGER_MODEM_FLEX2] = {
        "FLEX", "FLEX", SCAN_MOD_FSK, SI446X_MOD_2FSK, 31738, 4798, 58036,
        pager_flex2_commands, sizeof(pager_flex2_commands) },
    [SUBGHZ_PAGER_MODEM_FLEX4_3200] = {
        "FLEX4-3200", "FLEX4-3200", SCAN_MOD_FSK, SI446X_MOD_4FSK, 25391, 3200, 58036,
        pager_flex4_3200_commands, sizeof(pager_flex4_3200_commands) },
    [SUBGHZ_PAGER_MODEM_FLEX4_6400] = {
        "FLEX4-6400", "FLEX4-6400", SCAN_MOD_FSK, SI446X_MOD_4FSK, 25391, 6400, 58036,
        pager_flex4_6400_commands, sizeof(pager_flex4_6400_commands) },
    [SUBGHZ_PAGER_MODEM_TX] = {
        "PAGER-TX", "PAGER-TX", SCAN_MOD_FSK, SI446X_MOD_2FSK, 17456, 38400, 58036,
        pager_tx_commands, sizeof(pager_tx_commands) },
    [SUBGHZ_PAGER_MODEM_FLEX_SYNC_1600] = {
        "F-SYNC", "F-SYNC", SCAN_MOD_FSK, SI446X_MOD_2FSK, 25391, 1600, 58036,
        pager_flex_sync_1600_commands, sizeof(pager_flex_sync_1600_commands) },
    [SUBGHZ_PAGER_MODEM_FLEX4_TX_3200] = {
        "FLEX4-TX32", "FLEX4-TX32", SCAN_MOD_FSK, SI446X_MOD_4FSK, 25391, 3200, 58036,
        pager_flex4_tx_3200_commands, sizeof(pager_flex4_tx_3200_commands) },
    [SUBGHZ_PAGER_MODEM_FLEX4_TX_6400] = {
        "FLEX4-TX64", "FLEX4-TX64", SCAN_MOD_FSK, SI446X_MOD_4FSK, 25391, 6400, 58036,
        pager_flex4_tx_6400_commands, sizeof(pager_flex4_tx_6400_commands) },
};

const SubGhzModemProfile *subghz_pager_modem_profile_get(uint8_t index)
{
    return index < SUBGHZ_PAGER_MODEM_COUNT ? &pager_profiles[index] : 0;
}

const char *subghz_pager_modem_profile_short_label(const SubGhzModemProfile *profile)
{
    if (profile == NULL)
        return NULL;
    if (profile->si446x_mod_type == 4U)
        return profile->data_rate_sps == 3200U ? "F4-3200" : "F4-6400";
    return profile->label;
}
