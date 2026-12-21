/* See COPYING.txt for license details. */

/* Honda V6 Miller codec adapted from KAT (BSD-3-Clause). */

#include "subghz_honda_v6.h"
#include <string.h>

static uint8_t half_cells(uint32_t duration)
{
    const uint8_t count = (duration + 200u) / 400u;
    if (count >= 1u && count <= 4u) {
        const uint32_t expected = (uint32_t)count * 400u;
        const uint32_t diff = duration > expected ? duration - expected : expected - duration;
        if (diff <= 170u)
            return count;
    }
    const uint32_t sync_diff = duration > 2400u ? duration - 2400u : 2400u - duration;
    return sync_diff <= 300u ? 6u : 0u;
}

static void restart(SubGhzHondaV6Decoder *decoder, uint8_t run)
{
    decoder->step = 0;
    decoder->zeros = run == 2u;
    decoder->previous_valid = false;
}

void subghz_honda_v6_init(SubGhzHondaV6Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static void push(SubGhzHondaV6Decoder *decoder, bool bit)
{
    if (decoder->count < 3u)
        decoder->start = (decoder->start << 1) | bit;
    decoder->data = (decoder->data << 1) | bit;
    if (decoder->count < UINT8_MAX)
        decoder->count++;
}

static bool lead_ok(const SubGhzHondaV6Decoder *decoder)
{
    return decoder->previous_valid ? decoder->zeros >= 1u && decoder->zeros <= 8u
                                   : decoder->zeros >= 40u;
}

static bool block_end(SubGhzHondaV6Decoder *decoder, uint64_t *data)
{
    if (decoder->count != 67u || decoder->start != 5u) {
        restart(decoder, 0);
        return false;
    }
    const uint64_t block = decoder->data;
    if (decoder->previous_valid && decoder->previous == block) {
        restart(decoder, 0);
        *data = block;
        return true;
    }
    decoder->previous = block;
    decoder->previous_valid = true;
    decoder->step = 2;
    return false;
}

bool subghz_honda_v6_feed(SubGhzHondaV6Decoder *decoder, uint32_t duration,
                          uint64_t *data)
{
    const uint8_t run = half_cells(duration);
    switch (decoder->step) {
    case 0:
        if (run == 2u) {
            if (decoder->zeros < UINT16_MAX)
                decoder->zeros++;
        } else if (run == 3u && lead_ok(decoder)) {
            decoder->step = 1;
            decoder->data = 1;
            decoder->start = 1;
            decoder->count = 1;
            decoder->at_mid = true;
            decoder->closing = false;
        } else {
            restart(decoder, run);
        }
        break;
    case 1:
        if (decoder->closing) {
            if (run == 6u)
                return block_end(decoder, data);
            restart(decoder, run);
            return false;
        }
        if (decoder->at_mid) {
            if (run == 2u) {
                push(decoder, true);
            } else if (run == 3u) {
                push(decoder, false);
                decoder->at_mid = false;
            } else if (run == 4u) {
                push(decoder, false);
                push(decoder, true);
            } else if (run == 1u) {
                decoder->closing = true;
            } else {
                restart(decoder, run);
            }
        } else {
            if (run == 2u) {
                push(decoder, false);
            } else if (run == 3u) {
                push(decoder, false);
                push(decoder, true);
                decoder->at_mid = true;
            } else if (run == 6u) {
                return block_end(decoder, data);
            } else {
                restart(decoder, run);
            }
        }
        if (decoder->step == 1u && decoder->count > 67u)
            restart(decoder, 0);
        break;
    case 2:
        if (run == 6u) {
            decoder->step = 0;
            decoder->zeros = 0;
        } else {
            restart(decoder, run);
        }
        break;
    default:
        restart(decoder, run);
        break;
    }
    return false;
}

static bool cell_at(uint64_t block, uint8_t cell)
{
    if (cell < 3u)
        return cell != 1u;
    return ((block >> (66u - cell)) & 1u) != 0u;
}

static uint8_t trits_of(uint64_t block, uint8_t trits[60])
{
    int16_t previous = -2;
    uint8_t count = 0;
    for (uint8_t cell = 0; cell < 67u; cell++) {
        int16_t at = -1;
        if (cell_at(block, cell))
            at = 2 * cell + 1;
        else if (cell > 0u && !cell_at(block, cell - 1u))
            at = 2 * cell;
        if (at >= 0 && count < 60u)
            trits[count++] = at - previous - 2;
        if (at >= 0)
            previous = at;
    }
    const int16_t last = 2 * 67 - previous;
    if (last >= 2 && count < 60u)
        trits[count++] = last - 2;
    return count;
}

static bool block_of_trits(const uint8_t *trits, uint8_t count, uint64_t *block)
{
    if (count < 2u || trits[0] != 1u || trits[1] != 2u)
        return false;
    bool ones[67] = {true};
    uint32_t position = 1;
    for (uint8_t i = 1; i < count; i++) {
        if (trits[i] > 2u)
            return false;
        position += trits[i] + 2u;
        if ((position & 1u) && (position - 1u) / 2u < 67u)
            ones[(position - 1u) / 2u] = true;
    }
    uint64_t decoded = 0;
    for (uint8_t cell = 3; cell < 67u; cell++)
        decoded = (decoded << 1) | ones[cell];
    uint8_t check[60];
    const uint8_t check_count = trits_of(decoded, check);
    if (check_count != count || memcmp(check, trits, count) != 0)
        return false;
    *block = decoded;
    return true;
}

bool subghz_honda_v6_pack_key(uint64_t block, uint64_t *key,
                              uint64_t *data_hi, uint32_t *bits)
{
    uint8_t trits[60];
    const uint8_t count = trits_of(block, trits);
    uint64_t low = 0;
    uint64_t high = 0;
    for (uint8_t i = 0; i < count; i++) {
        if (i < 32u)
            low |= (uint64_t)trits[i] << (62u - 2u * i);
        else
            high |= (uint64_t)trits[i] << (62u - 2u * (i - 32u));
    }
    uint64_t check;
    if (!block_of_trits(trits, count, &check) || check != block)
        return false;
    *key = low;
    *data_hi = high;
    *bits = 2u * count;
    return true;
}

bool subghz_honda_v6_unpack_key(uint64_t key, uint64_t data_hi, uint32_t bits,
                                uint8_t variant, uint64_t *block)
{
    if (variant != 2u || (bits & 1u) || bits > 120u)
        return false;
    const uint8_t count = bits / 2u;
    uint8_t trits[60];
    for (uint8_t i = 0; i < count; i++) {
        const uint64_t word = i < 32u ? key : data_hi;
        const uint8_t index = i < 32u ? i : i - 32u;
        trits[i] = (word >> (62u - 2u * index)) & 3u;
    }
    return block_of_trits(trits, count, block);
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t count;
    uint32_t capacity;
    uint32_t high;
    uint32_t since;
    bool zero_before;
    bool failed;
} MillerWriter;

static void emit(MillerWriter *writer, uint32_t duration)
{
    if (writer->high) {
        if (writer->out && writer->count < writer->capacity) {
            writer->out[writer->count].high_us = writer->high;
            writer->out[writer->count].low_us = duration;
        } else if (writer->out) {
            writer->failed = true;
        }
        writer->count++;
        writer->high = 0;
    } else {
        writer->high = duration;
    }
}

static void transition(MillerWriter *writer)
{
    emit(writer, writer->since * 400u);
    writer->since = 0;
}

static void cell(MillerWriter *writer, bool bit)
{
    if (bit) {
        writer->since++;
        transition(writer);
        writer->since = 1;
    } else {
        if (writer->zero_before)
            transition(writer);
        writer->since += 2;
    }
    writer->zero_before = !bit;
}

static void miller_block(MillerWriter *writer, uint64_t block)
{
    cell(writer, true);
    cell(writer, false);
    cell(writer, true);
    for (uint8_t i = 0; i < 64u; i++)
        cell(writer, ((block >> (63u - i)) & 1u) != 0u);
    transition(writer);
    emit(writer, 2400);
    emit(writer, 2400);
    writer->zero_before = false;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count > 120u)
        return 0;
    uint64_t block = params->key_value;
    if (params->bit_count != 64u &&
        !subghz_honda_v6_unpack_key(params->key_value, params->key2,
                                    params->bit_count, params->variant, &block))
        return 0;
    MillerWriter writer = {.out = out, .capacity = max_pairs, .high = 9500};
    for (uint16_t i = 0; i < 205u; i++)
        cell(&writer, false);
    miller_block(&writer, block);
    for (uint8_t i = 0; i < 3u; i++)
        cell(&writer, false);
    miller_block(&writer, block);
    cell(&writer, false);
    transition(&writer);
    emit(&writer, 4070);
    if (writer.high)
        emit(&writer, 0);
    return writer.failed ? 0u : writer.count;
}

uint32_t subghz_honda_v6_required_pairs(const SubGhzKeyParams *params,
                                        uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_honda_v6_encode(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
