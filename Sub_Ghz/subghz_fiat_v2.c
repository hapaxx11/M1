/* See COPYING.txt for license details. */

/* Fiat V2 replay and known-key forward encoder. Hardware-independent. */

#include "subghz_fiat_v2.h"
#include <string.h>

extern bool m1_fiat_v1_find_known_key(uint32_t uid, uint8_t button,
                                      uint16_t control, uint32_t hop,
                                      uint8_t key_out[6]);
extern uint32_t m1_fiat_v1_bcm_generate_authenticator(uint32_t uid,
                                                      uint8_t button,
                                                      uint16_t control,
                                                      const uint8_t key[6],
                                                      uint32_t epoch);

#define FIAT_V2_TE_US 210u
#define FIAT_V2_WAKE_CELLS 256u
#define FIAT_V2_FRAME_COUNT 5u
#define FIAT_V2_FRAME_SLOT_US 125000u

typedef struct {
    bool open;
    bool level;
    uint32_t high;
    uint32_t low;
    uint32_t capacity;
} FiatV2PairBuilder;

static bool fiat_v2_is_fca_layout(const uint8_t *raw)
{
    if ((raw[6] & 0xF0u) == 0xD0u)
        return true;
    const uint32_t flags = ((uint32_t)(uint8_t)~raw[6] << 8) | (uint8_t)~raw[7];
    return (flags & 0x1Fu) == 0x04u && (flags & 0xFE0u) != 0;
}

static uint32_t fiat_v2_uid_of(const uint8_t *raw)
{
    return ((uint32_t)raw[2] << 24) | ((uint32_t)raw[3] << 16) |
           ((uint32_t)raw[4] << 8) | raw[5];
}

static uint32_t fiat_v2_hop_of(const uint8_t *raw)
{
    if (fiat_v2_is_fca_layout(raw))
        return ((uint32_t)raw[10] << 24) | ((uint32_t)raw[11] << 16) |
               ((uint32_t)raw[12] << 8) | raw[13];
    return ((uint32_t)raw[9] << 24) | ((uint32_t)raw[10] << 16) |
           ((uint32_t)raw[11] << 8) | raw[12];
}

static uint16_t fiat_v2_counter_of(const uint8_t *raw)
{
    if (fiat_v2_is_fca_layout(raw))
        return (uint16_t)(~(((uint32_t)raw[8] << 6) | (raw[9] >> 2)) & 0x3FFFu);
    return (uint16_t)(~((((uint32_t)(raw[7] & 0x3Fu) << 5) | (raw[8] >> 3))) & 0x7FFu);
}

static uint8_t fiat_v2_iv_button(const uint8_t *raw, uint8_t combo)
{
    const uint8_t selector = (raw[7] >> 6) & 0x03u;
    if ((combo & 1u) == 0)
        return selector;
    switch (selector)
    {
    case 1: return 2;
    case 2: return 4;
    case 3: return 8;
    default: return 0;
    }
}

static uint16_t fiat_v2_iv_control(const uint8_t *raw, uint8_t combo)
{
    const uint16_t counter = fiat_v2_counter_of(raw) & 0x03FFu;
    return (combo & 2u) ? (uint16_t)(~counter & 0x03FFu) : counter;
}

static bool fiat_v2_find_key(const SubGhzKeyParams *params, const uint8_t *raw,
                             uint8_t key[6], uint8_t *combo_out)
{
    const uint32_t flags = ((uint32_t)(uint8_t)~raw[6] << 8) | (uint8_t)~raw[7];
    const uint32_t hop = fiat_v2_hop_of(raw);
    if (hop == 0 || ((flags & 0x1Fu) == 0x04u && (flags & 0xFE0u) != 0))
        return false;
    for (uint8_t combo = 0; combo < 4u; combo++)
    {
        if (params->hitag2_key_present &&
            m1_fiat_v1_bcm_generate_authenticator(
                fiat_v2_uid_of(raw), fiat_v2_iv_button(raw, combo),
                fiat_v2_iv_control(raw, combo), params->hitag2_key,
                params->hitag2_epoch) == hop)
        {
            memcpy(key, params->hitag2_key, 6);
            if (combo_out)
                *combo_out = combo;
            return true;
        }
        if (m1_fiat_v1_find_known_key(fiat_v2_uid_of(raw),
                                      fiat_v2_iv_button(raw, combo),
                                      fiat_v2_iv_control(raw, combo), hop, key))
        {
            if (combo_out)
                *combo_out = combo;
            return true;
        }
    }
    return false;
}

static void fiat_v2_patch_button(uint8_t *raw, uint8_t selector)
{
    raw[7] = (raw[7] & 0x3Fu) | ((selector & 0x03u) << 6);
}

static void fiat_v2_patch_counter(uint8_t *raw, uint16_t counter)
{
    if (fiat_v2_is_fca_layout(raw))
    {
        const uint16_t wire = (uint16_t)(~counter & 0x3FFFu);
        raw[8] = (uint8_t)(wire >> 6);
        raw[9] = (raw[9] & 0x03u) | ((wire & 0x3Fu) << 2);
    }
    else
    {
        const uint16_t wire = (uint16_t)(~counter & 0x07FFu);
        raw[7] = (raw[7] & 0xC0u) | ((wire >> 5) & 0x3Fu);
        raw[8] = (raw[8] & 0x07u) | ((wire & 0x1Fu) << 3);
    }
}

static void fiat_v2_patch_hop(uint8_t *raw, uint32_t hop)
{
    if (fiat_v2_is_fca_layout(raw))
    {
        raw[10] = (uint8_t)(hop >> 24);
        raw[11] = (uint8_t)(hop >> 16);
        raw[12] = (uint8_t)(hop >> 8);
        raw[13] = (uint8_t)hop;
    }
    else
    {
        raw[9] = (uint8_t)(hop >> 24);
        raw[10] = (uint8_t)(hop >> 16);
        raw[11] = (uint8_t)(hop >> 8);
        raw[12] = (uint8_t)hop;
    }
}

static void fiat_v2_pair_close(SubGhzRawPair *out, FiatV2PairBuilder *builder,
                               uint32_t *index)
{
    if (!builder->open)
        return;
    if (*index >= builder->capacity)
    {
        builder->open = false;
        return;
    }
    out[*index].high_us = builder->high;
    out[*index].low_us = builder->low;
    (*index)++;
    builder->open = false;
}

static void fiat_v2_emit(SubGhzRawPair *out, FiatV2PairBuilder *builder,
                         uint32_t *index, bool level, uint32_t duration)
{
    if (!builder->open)
    {
        builder->open = true;
        builder->level = level;
        builder->high = level ? duration : 0;
        builder->low = level ? 0 : duration;
        return;
    }
    if (builder->level == level)
    {
        if (level)
            builder->high += duration;
        else
            builder->low += duration;
    }
    else if (level)
    {
        fiat_v2_pair_close(out, builder, index);
        builder->open = true;
        builder->level = true;
        builder->high = duration;
        builder->low = 0;
    }
    else
    {
        builder->level = false;
        builder->low = duration;
    }
}

static void fiat_v2_emit_frame(SubGhzRawPair *out, FiatV2PairBuilder *builder,
                               uint32_t *index, const uint8_t *raw,
                               uint32_t *elapsed)
{
    const uint32_t start = *elapsed;
    fiat_v2_emit(out, builder, index, false, 2000);
    *elapsed += 2000;
    for (uint8_t bit = 0; bit < FIAT_V2_WIRE_BITS; bit++)
    {
        const bool value = ((raw[bit >> 3] >> (7u - (bit & 7u))) & 1u) != 0;
        fiat_v2_emit(out, builder, index, !value, FIAT_V2_TE_US);
        fiat_v2_emit(out, builder, index, value, FIAT_V2_TE_US);
        *elapsed += FIAT_V2_TE_US * 2u;
    }
    if (!builder->level)
        fiat_v2_emit(out, builder, index, true, FIAT_V2_TE_US);
    fiat_v2_emit(out, builder, index, false, 2000);
    *elapsed += 2000;
    const uint32_t frame_elapsed = *elapsed - start;
    if (frame_elapsed < FIAT_V2_FRAME_SLOT_US)
    {
        fiat_v2_emit(out, builder, index, false, FIAT_V2_FRAME_SLOT_US - frame_elapsed);
        *elapsed += FIAT_V2_FRAME_SLOT_US - frame_elapsed;
    }
}

uint32_t subghz_fiat_v2_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions)
{
    if (!params || repetitions == 0 || params->bit_count != FIAT_V2_WIRE_BITS)
        return 0;
    return FIAT_V2_MAX_PAIRS * repetitions;
}

uint32_t subghz_fiat_v2_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions)
{
    const uint32_t required = subghz_fiat_v2_required_pairs(params, repetitions);
    if (!out || required == 0 || required > max_pairs)
        return 0;

    uint8_t raw[FIAT_V2_WIRE_BYTES];
    memcpy(raw, params->extra, sizeof(raw));
    if (!m1_fiat_v2_parse_frame(raw, NULL, NULL, NULL, NULL))
        return 0;

    uint8_t key[6], combo = 0;
    if (fiat_v2_find_key(params, raw, key, &combo))
    {
        uint16_t counter = params->cnt_present ? (uint16_t)(params->cnt + 1u)
                                               : (uint16_t)(fiat_v2_counter_of(raw) + 1u);
        const uint8_t selector = params->btn ? (uint8_t)(params->btn & 0x03u)
                                             : (uint8_t)(raw[7] >> 6);
        fiat_v2_patch_button(raw, selector);
        fiat_v2_patch_counter(raw, counter);
        const uint32_t hop = m1_fiat_v1_bcm_generate_authenticator(
            fiat_v2_uid_of(raw), fiat_v2_iv_button(raw, combo),
            fiat_v2_iv_control(raw, combo), key, params->hitag2_epoch);
        fiat_v2_patch_hop(raw, hop);
    }

    FiatV2PairBuilder builder = { .capacity = max_pairs };
    uint32_t index = 0, elapsed = 0;
    for (uint8_t rep = 0; rep < repetitions; rep++)
    {
        for (uint16_t cell = 0; cell < FIAT_V2_WAKE_CELLS; cell++)
        {
            fiat_v2_emit(out, &builder, &index, (cell & 1u) == 0, FIAT_V2_TE_US);
            elapsed += FIAT_V2_TE_US;
        }
        if (elapsed < FIAT_V2_FRAME_SLOT_US)
        {
            fiat_v2_emit(out, &builder, &index, false,
                         FIAT_V2_FRAME_SLOT_US - elapsed);
            elapsed = FIAT_V2_FRAME_SLOT_US;
        }
        for (uint8_t frame = 0; frame < FIAT_V2_FRAME_COUNT; frame++)
        {
            fiat_v2_emit_frame(out, &builder, &index, raw, &elapsed);
        }
    }
    fiat_v2_pair_close(out, &builder, &index);
    return index;
}
