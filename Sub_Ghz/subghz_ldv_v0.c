/* See COPYING.txt for license details. */

/* LDV V0 decoder adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_ldv_v0.h"
#include "subghz_manchester_row.h"
#include <string.h>

void subghz_ldv_v0_init(SubGhzLdvV0Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->manchester = ManchesterStateMid1;
}

bool subghz_ldv_v0_valid_frame(uint64_t data, uint64_t tail)
{
    const uint8_t byte6 = data >> 8;
    const uint8_t byte7 = data;
    const uint8_t byte8 = tail >> 56;
    const uint16_t counter_field = tail >> 40;
    if ((byte6 & 0x80u) == 0u || (byte6 & 7u) != 7u || byte7 != 0xFFu ||
        byte8 != 0xFFu)
        return false;
    return ((byte6 >> 3) & 3u) == ((counter_field >> 3) & 3u);
}

static bool commit(SubGhzLdvV0Decoder *decoder, SubGhzLdvV0Signal *signal)
{
    if (decoder->bit_count < 128u ||
        !subghz_ldv_v0_valid_frame(decoder->data, decoder->data_2))
        return false;
    signal->data = decoder->data;
    signal->extra = decoder->data_2;
    signal->serial = decoder->data >> 32;
    signal->button = ((decoder->data >> 8) >> 3) & 3u;
    signal->counter = ((decoder->data_2 >> 40) & 0xFFFFu) >> 5;
    return true;
}

static void clear_frame(SubGhzLdvV0Decoder *decoder)
{
    decoder->data = 0;
    decoder->data_2 = 0;
    decoder->bit_count = 0;
}

bool subghz_ldv_v0_feed(SubGhzLdvV0Decoder *decoder, bool level,
                        uint32_t duration, SubGhzLdvV0Signal *signal)
{
    const uint32_t short_diff = duration > 250u ? duration - 250u : 250u - duration;
    const uint32_t long_diff = duration > 500u ? duration - 500u : 500u - duration;
    const bool short_pulse = short_diff < 120u;
    const bool long_pulse = long_diff < 120u;
    ManchesterEvent event = ManchesterEventReset;
    if (short_pulse || long_pulse)
        event = level ? (long_pulse ? ManchesterEventLongLow : ManchesterEventShortLow)
                      : (long_pulse ? ManchesterEventLongHigh : ManchesterEventShortHigh);
    if (decoder->step == 0u) {
        if (level && short_pulse) {
            decoder->preamble_count = 0;
            clear_frame(decoder);
            decoder->step = 1;
            decoder->manchester = ManchesterStateMid1;
        }
        return false;
    }
    if (decoder->step == 1u) {
        if (duration > 2000u || event == ManchesterEventReset) {
            decoder->step = 0;
            return false;
        }
        bool bit;
        if (!manchester_advance(decoder->manchester, event, &decoder->manchester, &bit))
            return false;
        const uint8_t value = bit;
        if (value == decoder->last_bit && decoder->preamble_count > 0u) {
            decoder->preamble_count++;
        } else if (decoder->preamble_count == 0u) {
            decoder->last_bit = value;
            decoder->preamble_count = 1;
        } else if (decoder->preamble_count >= 48u) {
            clear_frame(decoder);
            decoder->step = 2;
        } else {
            decoder->last_bit = value;
            decoder->preamble_count = 1;
        }
        return false;
    }
    if (duration > 2000u) {
        const bool found = commit(decoder, signal);
        decoder->step = 0;
        return found;
    }
    if (event == ManchesterEventReset) {
        decoder->step = 0;
        return false;
    }
    bool bit;
    if (!manchester_advance(decoder->manchester, event, &decoder->manchester, &bit))
        return false;
    if (decoder->bit_count < 64u)
        decoder->data = (decoder->data << 1) | bit;
    else
        decoder->data_2 = (decoder->data_2 << 1) | bit;
    decoder->bit_count++;
    if (decoder->bit_count == 128u) {
        const bool found = commit(decoder, signal);
        clear_frame(decoder);
        decoder->step = 0;
        return found;
    }
    return false;
}

static bool ldv_tx_row(const SubGhzKeyParams *params, uint8_t row[24])
{
    if (!params || params->bit_count != 128u || !params->key2_present ||
        !subghz_ldv_v0_valid_frame(params->key_value, params->key2))
        return false;
    memset(row, 0, 24u);
    for (uint8_t i = 0; i < 60u; i++)
        row[i / 8u] |= 0x80u >> (i % 8u);
    for (uint8_t i = 0; i < 128u; i++) {
        const bool value = i < 64u
            ? ((params->key_value >> (63u - i)) & 1u) != 0u
            : ((params->key2 >> (127u - i)) & 1u) != 0u;
        if (value) {
            const uint8_t pos = 61u + i;
            row[pos / 8u] |= 0x80u >> (pos % 8u);
        }
    }
    return true;
}

uint32_t subghz_ldv_v0_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions)
{
    uint8_t row[24];
    if (!ldv_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_required_full_pairs(row, 189u, 250u, 500u,
                                                     5000u, repetitions);
}

uint32_t subghz_ldv_v0_encode(const SubGhzKeyParams *params,
                              SubGhzRawPair *out, uint32_t max_pairs,
                              uint8_t repetitions)
{
    uint8_t row[24];
    if (!ldv_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_encode_full(row, 189u, 250u, 500u, 5000u,
                                             out, max_pairs, repetitions);
}
