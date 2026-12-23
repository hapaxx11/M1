/* See COPYING.txt for license details. */

/* Continental KR5V2X decoder adapted from KAT/rtl_433 (BSD-3-Clause). */

#include "subghz_continental.h"
#include "subghz_manchester_row.h"
#include <string.h>

bool subghz_continental_validate_frame(uint64_t data, uint64_t tail,
                                       SubGhzContinentalSignal *signal)
{
    uint8_t raw[14];
    for (uint8_t i = 0; i < 8u; i++)
        raw[i] = data >> (56u - 8u * i);
    for (uint8_t i = 8; i < 14u; i++)
        raw[i] = tail >> (8u * (13u - i));
    const uint32_t id = ((uint32_t)raw[0] << 24) | ((uint32_t)raw[1] << 16) |
                        ((uint32_t)raw[2] << 8) | raw[3];
    const uint32_t sequence = ((uint32_t)raw[6] << 16) |
                              ((uint32_t)raw[7] << 8) | raw[8];
    const uint32_t encrypted = ((uint32_t)raw[9] << 24) |
                               ((uint32_t)raw[10] << 16) |
                               ((uint32_t)raw[11] << 8) | raw[12];
    uint8_t check = 0;
    for (uint8_t i = 0; i < 14u; i++)
        check ^= raw[i];
    if (id == 0u || sequence == 0u || id == 0x0FFFFFFFu ||
        encrypted == 0x0FFFFFFFu || sequence == 0xFFFFFFu || check != 0u)
        return false;
    signal->data = data;
    signal->extra = tail;
    signal->serial = id;
    signal->button = raw[5] >> 4;
    signal->counter = sequence;
    return true;
}

typedef struct {
    uint64_t data;
    uint64_t tail;
    uint32_t sync;
    uint8_t count;
    bool started;
} ContinentalRun;

static void run_bit(ContinentalRun *run, bool bit)
{
    run->sync = ((run->sync << 1) | bit) & 0xFFFFFu;
    if (!run->started && run->sync == 0xF0F06u) {
        run->started = true;
        run->data = 0;
        run->tail = 0;
        run->count = 0;
        return;
    }
    if (!run->started || run->count >= 112u)
        return;
    if (run->count < 64u)
        run->data = (run->data << 1) | bit;
    else
        run->tail = (run->tail << 1) | bit;
    run->count++;
}

static bool run_decode(const ContinentalRun *run, SubGhzContinentalSignal *signal)
{
    return run->started && run->count >= 112u &&
           subghz_continental_validate_frame(run->data, run->tail, signal);
}

bool subghz_continental_frame_in_half_bits(const uint8_t *samples,
                                           uint16_t count,
                                           SubGhzContinentalSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        ContinentalRun run = {0};
        for (uint16_t i = phase; i + 1u < count; i += 2u) {
            if (samples[i] != samples[i + 1u]) {
                run_bit(&run, samples[i]);
                continue;
            }
            if (run_decode(&run, signal))
                return true;
            memset(&run, 0, sizeof(run));
        }
        if (run_decode(&run, signal))
            return true;
    }
    return false;
}

void subghz_continental_init(SubGhzContinentalDecoder *decoder)
{
    decoder->count = 0;
}

static void append_sample(SubGhzContinentalDecoder *decoder, bool level)
{
    if (decoder->count == sizeof(decoder->samples)) {
        memmove(decoder->samples, decoder->samples + 1,
                sizeof(decoder->samples) - 1u);
        decoder->count--;
    }
    decoder->samples[decoder->count++] = level;
}

bool subghz_continental_feed(SubGhzContinentalDecoder *decoder, bool level,
                             uint32_t duration, SubGhzContinentalSignal *signal)
{
    const uint32_t short_diff = duration > 100u ? duration - 100u : 100u - duration;
    const uint32_t long_diff = duration > 200u ? duration - 200u : 200u - duration;
    if (short_diff <= 25u) {
        append_sample(decoder, level);
        return false;
    }
    if (long_diff <= 25u) {
        append_sample(decoder, level);
        append_sample(decoder, level);
        return false;
    }
    const bool found = decoder->count >= 36u &&
        subghz_continental_frame_in_half_bits(decoder->samples, decoder->count, signal);
    decoder->count = 0;
    return found;
}

bool subghz_continental_flush(SubGhzContinentalDecoder *decoder,
                              SubGhzContinentalSignal *signal)
{
    return subghz_continental_feed(decoder, false, 1001, signal);
}

static bool continental_row(const SubGhzKeyParams *params, uint8_t row[23])
{
    if (!params || params->bit_count != 112u || !params->key2_present ||
        params->key2 > 0xFFFFFFFFFFFFULL)
        return false;
    SubGhzContinentalSignal signal;
    if (!subghz_continental_validate_frame(params->key_value, params->key2, &signal))
        return false;
    memset(row, 0, 23u);
    for (uint8_t i = 0; i < 48u; i++)
        row[i / 8u] |= 0x80u >> (i % 8u);
    for (uint8_t i = 0; i < 132u; i++) {
        bool value;
        if (i < 20u)
            value = ((0xF0F06u >> (19u - i)) & 1u) != 0u;
        else if (i < 84u)
            value = ((params->key_value >> (83u - i)) & 1u) != 0u;
        else
            value = ((params->key2 >> (131u - i)) & 1u) != 0u;
        if (value) {
            const uint16_t pos = 48u + i;
            row[pos / 8u] |= 0x80u >> (pos % 8u);
        }
    }
    return true;
}

uint32_t subghz_continental_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions)
{
    uint8_t row[23];
    if (!continental_row(params, row))
        return 0u;
    return subghz_manchester_row_required_full_pairs(row, 180u, 100u, 100u,
                                                     1416u, repetitions);
}

uint32_t subghz_continental_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions)
{
    uint8_t row[23];
    if (!continental_row(params, row))
        return 0u;
    return subghz_manchester_row_encode_full(row, 180u, 100u, 100u, 1416u,
                                             out, max_pairs, repetitions);
}
