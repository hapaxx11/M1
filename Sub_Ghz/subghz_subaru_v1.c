/* See COPYING.txt for license details. */

/* Subaru V1 codec adapted from KAT (BSD-3-Clause). */

#include "subghz_subaru_v1.h"
#include <string.h>

#define SUBARU_HALF 122u
#define SUBARU_PRE 244u
#define SUBARU_GAP 1340u
#define SUBARU_BITS 56u

static uint8_t check_byte(const uint8_t *bytes)
{
    uint8_t check = 1;
    for (uint8_t i = 0; i < 6u; i++)
        check ^= bytes[i];
    return check;
}

static void data_bytes(uint64_t data, uint8_t bytes[7])
{
    for (uint8_t i = 0; i < 7u; i++)
        bytes[i] = data >> (48u - 8u * i);
}

static uint64_t build_data(uint32_t serial, uint8_t button, uint32_t counter)
{
    uint8_t bytes[7] = {
        serial >> 16, serial >> 8, serial,
        (button << 4) | ((counter >> 16) & 0x0Fu),
        counter >> 8, counter, 0,
    };
    bytes[6] = check_byte(bytes);
    uint64_t data = 0;
    for (uint8_t i = 0; i < 7u; i++)
        data = (data << 8) | bytes[i];
    return data;
}

void subghz_subaru_v1_init(SubGhzSubaruV1Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool push_half(SubGhzSubaruV1Decoder *decoder, bool level)
{
    if (decoder->count >= 114u)
        return false;
    decoder->halves[decoder->count++] = level;
    if ((decoder->count & 1u) != 0u)
        return true;
    const bool first = decoder->halves[decoder->count - 2u] != 0u;
    return first != level && (decoder->count != 2u || level);
}

static bool finish(SubGhzSubaruV1Decoder *decoder, SubGhzSubaruV1Signal *signal)
{
    const bool complete = decoder->count == 114u;
    uint64_t data = 0;
    if (complete) {
        for (uint8_t i = 1; i < 57u; i++)
            data = (data << 1) | (decoder->halves[2u * i] != 0u);
    }
    subghz_subaru_v1_init(decoder);
    if (!complete)
        return false;
    uint8_t bytes[7];
    data_bytes(data, bytes);
    if (check_byte(bytes) != bytes[6])
        return false;
    signal->data = data;
    signal->serial = ((uint32_t)bytes[0] << 16) |
                     ((uint32_t)bytes[1] << 8) | bytes[2];
    signal->button = bytes[3] >> 4;
    signal->counter = ((uint32_t)(bytes[3] & 0x0Fu) << 16) |
                      ((uint32_t)bytes[4] << 8) | bytes[5];
    return true;
}

bool subghz_subaru_v1_feed(SubGhzSubaruV1Decoder *decoder, bool level,
                           uint32_t duration, SubGhzSubaruV1Signal *signal)
{
    const bool preamble = duration >= 185u && duration < 305u;
    switch (decoder->step) {
    case 0:
        if (preamble) {
            decoder->preamble = 1;
            decoder->step = 1;
        }
        break;
    case 1:
        if (preamble) {
            if (decoder->preamble < 0xFFFFu)
                decoder->preamble++;
        } else if (decoder->preamble >= 20u && !level &&
                   duration >= 45u && duration < 185u) {
            decoder->count = 0;
            decoder->step = 2;
            push_half(decoder, false);
        } else {
            decoder->step = 0;
            decoder->preamble = 0;
        }
        break;
    case 2:
        if (duration >= 305u) {
            if (push_half(decoder, level))
                return finish(decoder, signal);
            decoder->step = 0;
        } else if (duration >= 45u && duration < 185u) {
            if (!push_half(decoder, level))
                decoder->step = 0;
        } else if (preamble) {
            if (!push_half(decoder, level) || !push_half(decoder, level))
                decoder->step = 0;
        } else {
            decoder->step = 0;
        }
        if (decoder->step == 2 && decoder->count == 114u)
            return finish(decoder, signal);
        break;
    default:
        subghz_subaru_v1_init(decoder);
        break;
    }
    return false;
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t count;
    uint32_t capacity;
    bool high;
    bool failed;
} SubaruWriter;

static void write_level(SubaruWriter *writer, bool level, uint32_t duration)
{
    if (writer->failed || level != writer->high) {
        writer->failed = true;
        return;
    }
    if (level) {
        if (writer->out && writer->count < writer->capacity)
            writer->out[writer->count].high_us = duration;
    } else {
        if (writer->out && writer->count < writer->capacity) {
            writer->out[writer->count].low_us = duration;
            if (writer->out[writer->count].high_us == 0u)
                writer->failed = true;
        }
        writer->count++;
    }
    writer->high = !writer->high;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != SUBARU_BITS)
        return 0;
    uint8_t captured[7];
    data_bytes(params->key_value, captured);
    if (check_byte(captured) != captured[6])
        return 0;
    const uint32_t serial = ((uint32_t)captured[0] << 16) |
                            ((uint32_t)captured[1] << 8) | captured[2];
    const uint8_t old_button = captured[3] >> 4;
    uint8_t button = old_button;
    switch (params->btn) {
    case 1: button = 1; break;
    case 2: button = 2; break;
    case 4: button = 0x0B; break;
    case 8: button = 0x0A; break;
    default: break;
    }
    const uint32_t old_counter = ((uint32_t)(captured[3] & 0x0Fu) << 16) |
                                 ((uint32_t)captured[4] << 8) | captured[5];
    const uint64_t data = build_data(serial, button, (old_counter + 1u) & 0xFFFFFu);
    uint8_t halves[114] = {false, true};
    uint8_t count = 2;
    for (uint8_t i = 0; i < 56u; i++) {
        const bool bit = ((data >> (55u - i)) & 1u) != 0u;
        halves[count++] = bit;
        halves[count++] = !bit;
    }
    SubaruWriter writer = {.out = out, .capacity = max_pairs, .high = true};
    for (uint8_t copy = 0; copy < 3u; copy++) {
        const uint16_t preamble = copy == 0u ? 527u : 63u;
        for (uint16_t i = 0; i < preamble; i++)
            write_level(&writer, (i & 1u) == 0u, SUBARU_PRE);
        uint8_t i = 0;
        while (i < count) {
            uint8_t run = 1;
            while (i + run < count && halves[i + run] == halves[i])
                run++;
            uint32_t duration = run * SUBARU_HALF;
            if (i + run == count && !halves[i])
                duration += SUBARU_GAP;
            write_level(&writer, halves[i], duration);
            i += run;
        }
        if (halves[count - 1u])
            write_level(&writer, false, SUBARU_GAP);
    }
    if (writer.failed || !writer.high)
        return 0;
    if (out && writer.count > max_pairs)
        return 0;
    return writer.count;
}

uint32_t subghz_subaru_v1_required_pairs(const SubGhzKeyParams *params,
                                         uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_subaru_v1_encode(const SubGhzKeyParams *params,
                                 SubGhzRawPair *out, uint32_t max_pairs,
                                 uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
