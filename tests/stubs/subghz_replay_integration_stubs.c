#include <stdlib.h>
#include <string.h>

#include "subghz_key_encoder.h"
#include "subghz_proto_pirate.h"
#include "subghz_vag_encoder.h"
#include "subghz_keeloq_encoder.h"
#include "subghz_button_override.h"
#include "subghz_hitag2_key_store.h"

SubGhzKeyParams replay_captured_params;
SubGhzKeyExtension replay_captured_extension;
uint8_t replay_captured_raw[40];
uint8_t replay_captured_repetitions;

bool subghz_key_use_custom_encoder(const SubGhzKeyParams *params)
{
    return params != NULL && strcmp(params->protocol, "Princeton") != 0;
}

uint8_t subghz_key_custom_default_repetitions(const SubGhzKeyParams *params)
{
    (void)params;
    return 1u;
}

uint32_t subghz_key_custom_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions)
{
    (void)params;
    return repetitions > 0u ? 2u : 0u;
}

uint32_t subghz_key_encode_custom(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out,
                                   uint32_t max_pairs,
                                   uint8_t repetitions)
{
    if (max_pairs < 2u || repetitions == 0u)
        return 0u;
    replay_captured_repetitions = repetitions;
    memcpy(&replay_captured_params, params, sizeof(replay_captured_params));
    replay_captured_params.extension = NULL;
    if (params->extension != NULL)
    {
        memcpy(&replay_captured_extension, params->extension,
               sizeof(replay_captured_extension));
        memset(replay_captured_raw, 0, sizeof(replay_captured_raw));
        if (params->extension->raw != NULL)
        {
            memcpy(replay_captured_raw, params->extension->raw,
                   params->extension->raw_len);
            replay_captured_extension.raw = replay_captured_raw;
        }
        replay_captured_params.extension = &replay_captured_extension;
    }
    out[0] = (SubGhzRawPair){100u, 200u};
    out[1] = (SubGhzRawPair){300u, 400u};
    return 2u;
}

uint8_t subghz_key_resolve_timing(const SubGhzKeyParams *params, SubGhzKeyTiming *timing)
{
    (void)params;
    *timing = (SubGhzKeyTiming){300u, 600u, 3000u};
    return SUBGHZ_KEY_OK;
}

uint32_t subghz_key_encode(const SubGhzKeyParams *params,
                            const SubGhzKeyTiming *timing,
                            SubGhzRawPair *out,
                            uint32_t max_pairs,
                            uint8_t repetitions)
{
    (void)timing;
    memcpy(&replay_captured_params, params, sizeof(replay_captured_params));
    replay_captured_repetitions = repetitions;
    if (max_pairs < 2u)
        return 0u;
    out[0] = (SubGhzRawPair){100u, 200u};
    out[1] = (SubGhzRawPair){300u, 400u};
    return 2u;
}

uint8_t subghz_low_te_calc_reps(uint32_t key_te)
{
    (void)key_te;
    return 3u;
}

bool subghz_button_override_apply(const char *protocol, uint64_t key_in,
                                  uint8_t button_index, uint64_t *key_out)
{
    (void)protocol;
    (void)button_index;
    *key_out = key_in;
    return false;
}

SubGhzProtoPirateId subghz_proto_pirate_find_by_name(const char *name)
{
    (void)name;
    return SubGhzProtoPirate_Unknown;
}

bool subghz_proto_pirate_parse_serial_line(const char *line, uint32_t *serial)
{
    *serial = (uint32_t)strtoul(line + 7, NULL, 10);
    return true;
}

bool subghz_proto_pirate_kia_v3_v4_resolve_counter(const SubGhzKeyParams *params,
                                                    uint32_t *counter)
{
    (void)params;
    (void)counter;
    return false;
}

uint16_t subghz_vag_parse_key2(const char *value)
{
    (void)value;
    return 0u;
}

bool subghz_hitag2_key_store_lookup(const char *protocol, uint32_t uid,
                                    uint32_t counter, uint8_t button,
                                    uint32_t hop, uint8_t key_out[6],
                                    uint32_t *epoch_out)
{
    (void)protocol;
    (void)uid;
    (void)counter;
    (void)button;
    (void)hop;
    (void)key_out;
    (void)epoch_out;
    return false;
}

bool keeloq_is_keeloq_protocol(const char *protocol)
{
    (void)protocol;
    return false;
}

bool keeloq_mfkeys_load(void)
{
    return false;
}

uint32_t keeloq_mfkeys_count(void)
{
    return 0u;
}

KeeLoqEncResult keeloq_encode_replay(const KeeLoqEncParams *params,
                                      SubGhzRawPair **pairs_out,
                                      uint32_t *npairs_out,
                                      uint8_t repetitions)
{
    (void)params;
    (void)pairs_out;
    (void)npairs_out;
    (void)repetitions;
    return KEELOQ_ENC_BAD_PROTOCOL;
}

uint32_t keeloq_pairs_per_rep(uint32_t preamble_pulses, uint32_t data_bits)
{
    return preamble_pulses + data_bits + 1u;
}
