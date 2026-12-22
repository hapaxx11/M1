/* See COPYING.txt for license details. */

/* BMW/Mini V3 codec adapted from KAT/FoxFW (BSD-3-Clause). */

#include "subghz_bmw_v3.h"
#include "subghz_renault_v1_bruteforce.h"
#include <string.h>

void subghz_bmw_v3_init(SubGhzBmwV3Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

uint8_t subghz_bmw_v3_payload_xor(uint64_t data)
{
    uint8_t check = 0;
    for (uint8_t i = 0; i < 8u; i++)
        check ^= data >> (56u - i * 8u);
    return check;
}

uint32_t subghz_bmw_v3_authenticator(uint32_t uid, uint32_t counter,
                                     const uint8_t key[6])
{
    uint8_t uid_bytes[4];
    uint8_t iv[4];
    uint8_t output[4];
    for (uint8_t i = 0; i < 4u; i++) {
        uid_bytes[i] = uid >> (24u - i * 8u);
        iv[i] = counter >> (24u - i * 8u);
    }
    subghz_hitag2_keystream(uid_bytes, key, iv, output);
    uint32_t auth = 0;
    for (uint8_t i = 0; i < 4u; i++)
        auth = (auth << 8) | output[i];
    return auth;
}

bool subghz_bmw_v3_recover_counter(uint32_t uid, const uint8_t key[6],
                                   uint32_t auth, uint8_t low, uint32_t stored,
                                   uint32_t *recovered)
{
    uint32_t counter = (stored & 0xFFFFFF00u) | low;
    if (counter <= stored)
        counter += 0x100u;
    while (counter - stored <= 0x6D0u) {
        if (subghz_bmw_v3_authenticator(uid, counter, key) == auth) {
            if (recovered)
                *recovered = counter;
            return true;
        }
        counter += 0x100u;
    }
    return false;
}

uint64_t subghz_bmw_v3_frame_for_counter(uint16_t id, uint32_t uid,
                                         const uint8_t key[6], uint32_t counter,
                                         uint8_t button, uint8_t *check)
{
    const uint32_t auth = subghz_bmw_v3_authenticator(uid, counter, key);
    const uint64_t data = ((uint64_t)button << 56) | ((uint64_t)id << 40) |
                          ((uint64_t)auth << 8) | (counter & 0xFFu);
    if (check)
        *check = subghz_bmw_v3_payload_xor(data);
    return data;
}

static void start_gap(SubGhzBmwV3Decoder *decoder)
{
    decoder->step = BmwV3WaitGap;
    decoder->data = 0;
    decoder->nbit = 0;
    decoder->te_last = 0;
    decoder->check = 0;
}

static bool finish(const SubGhzBmwV3Decoder *decoder, SubGhzBmwV3Signal *signal)
{
    if (decoder->nbit < 64u)
        return false;
    const uint16_t check_bits = decoder->nbit - 64u;
    const bool checked = check_bits >= 7u && check_bits <= 8u &&
        decoder->check == (subghz_bmw_v3_payload_xor(decoder->data) >> (8u - check_bits));
    const uint8_t button = decoder->data >> 56;
    const uint8_t type = button & 0xE0u;
    if (checked) {
        if (type != 0u && type != 0x40u && type != 0x80u)
            return false;
    } else if (button != 0x02u && button != 0x04u &&
               button != 0x08u && button != 0x10u) {
        return false;
    }
    memset(signal, 0, sizeof(*signal));
    signal->data = decoder->data;
    signal->serial = (decoder->data >> 40) & 0xFFFFu;
    signal->button = button;
    signal->counter = decoder->data & 0xFFu;
    signal->crc_valid = checked;
    return true;
}

static bool add_bit(SubGhzBmwV3Decoder *decoder, bool bit,
                    SubGhzBmwV3Signal *signal)
{
    if (decoder->step == BmwV3FindHeader) {
        decoder->data = (decoder->data << 1) | bit;
        decoder->nbit++;
        if (decoder->nbit >= 8u && (decoder->data & 0xFFu) == 0xCCu) {
            decoder->data = 0;
            decoder->nbit = 0;
            decoder->check = 0;
            decoder->step = BmwV3CollectData;
        } else if (decoder->nbit > 32u) {
            decoder->step = BmwV3Reset;
        }
        return false;
    }
    if (decoder->step != BmwV3CollectData)
        return false;
    if (decoder->nbit < 64u)
        decoder->data = (decoder->data << 1) | bit;
    else
        decoder->check = (decoder->check << 1) | bit;
    decoder->nbit++;
    if (decoder->nbit == 72u) {
        decoder->step = BmwV3Reset;
        return finish(decoder, signal);
    }
    return false;
}

bool subghz_bmw_v3_flush(SubGhzBmwV3Decoder *decoder, SubGhzBmwV3Signal *signal)
{
    const bool found = decoder->step == BmwV3CollectData && finish(decoder, signal);
    subghz_bmw_v3_init(decoder);
    return found;
}

bool subghz_bmw_v3_feed(SubGhzBmwV3Decoder *decoder, bool level,
                        uint32_t duration, SubGhzBmwV3Signal *signal)
{
    const uint32_t short_diff = duration > 95u ? duration - 95u : 95u - duration;
    const uint32_t long_diff = duration > 190u ? duration - 190u : 190u - duration;
    const bool is_short = short_diff <= 40u;
    const bool is_long = long_diff <= 40u;
    switch (decoder->step) {
    case BmwV3Reset:
        if (!level && duration > 350u)
            start_gap(decoder);
        return false;
    case BmwV3WaitGap:
        if (level) {
            if (is_short || is_long) {
                decoder->te_last = duration;
                decoder->step = BmwV3FindHeader;
            } else {
                decoder->step = BmwV3Reset;
            }
        } else if (duration <= 350u) {
            decoder->step = BmwV3Reset;
        }
        return false;
    case BmwV3FindHeader:
    case BmwV3CollectData:
        if (!is_short && !is_long) {
            const bool found = decoder->step == BmwV3CollectData && finish(decoder, signal);
            decoder->step = BmwV3Reset;
            if (!level && duration > 350u)
                start_gap(decoder);
            return found;
        }
        if (is_short) {
            if (decoder->te_last == 0u) {
                decoder->te_last = duration;
                return false;
            }
            const bool found = add_bit(decoder, !level, signal);
            decoder->te_last = 0;
            return found;
        }
        {
            const bool found = add_bit(decoder, !level, signal);
            decoder->te_last = decoder->te_last != 0u ? 95u : 0u;
            return found;
        }
    default:
        subghz_bmw_v3_init(decoder);
        return false;
    }
}


typedef struct {
    SubGhzRawPair *out;
    uint32_t count;
    uint32_t capacity;
    uint32_t high;
    uint32_t last_duration;
    bool last_level;
    bool last_valid;
    bool failed;
} BmwV3Writer;

static void writer_flush(BmwV3Writer *writer)
{
    if (!writer->last_valid)
        return;
    if (writer->last_level) {
        if (writer->high)
            writer->failed = true;
        writer->high = writer->last_duration;
    } else if (writer->high || writer->count == 0u) {
        if (writer->out && writer->count < writer->capacity) {
            writer->out[writer->count].high_us = writer->high;
            writer->out[writer->count].low_us = writer->last_duration;
        }
        writer->count++;
        writer->high = 0;
    }
    writer->last_valid = false;
}

static void writer_level(BmwV3Writer *writer, bool level, uint32_t duration)
{
    if (writer->last_valid && writer->last_level == level) {
        writer->last_duration += duration;
        return;
    }
    writer_flush(writer);
    writer->last_valid = true;
    writer->last_level = level;
    writer->last_duration = duration;
}

static void writer_frame_bits(BmwV3Writer *writer, uint64_t data, uint8_t check)
{
    writer_level(writer, false, 500);
    writer_level(writer, true, 95);
    bool pending = true;
    bool level = false;
    for (uint8_t i = 0; i < 80u; i++) {
        const bool bit = i < 8u ? ((0xCCu >> (7u - i)) & 1u) != 0u
            : i < 72u ? ((data >> (71u - i)) & 1u) != 0u
                      : ((check >> (79u - i)) & 1u) != 0u;
        if (pending) {
            writer_level(writer, level, 95);
            pending = false;
            level = !level;
        } else if (level != bit) {
            writer_level(writer, level, 190);
            level = !level;
        } else {
            writer_level(writer, level, 95);
            writer_level(writer, !level, 95);
        }
    }
    writer_level(writer, !writer->last_level, 500);
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count != 64u ||
        !params->hitag2_key_present || !params->hitag2_uid_present ||
        !params->hitag2_counter_present)
        return 0;
    const uint16_t id = (params->key_value >> 40) & 0xFFFFu;
    const uint8_t button = params->key_value >> 56;
    uint32_t current = params->hitag2_counter;
    uint8_t check;
    if (subghz_bmw_v3_frame_for_counter(id, params->hitag2_uid,
        params->hitag2_key, current, button, &check) != params->key_value &&
        !subghz_bmw_v3_recover_counter(params->hitag2_uid,
            params->hitag2_key, (params->key_value >> 8) & 0xFFFFFFFFu,
            params->key_value & 0xFFu, current, &current))
        return 0;
    const uint64_t next = subghz_bmw_v3_frame_for_counter(id, params->hitag2_uid,
        params->hitag2_key, current + 1u, button, &check);
    BmwV3Writer writer = {.out = out, .capacity = max_pairs};
    for (uint8_t copy = 0; copy < 4u; copy++)
        writer_frame_bits(&writer, next, check);
    writer_flush(&writer);
    if (writer.high) {
        if (out && writer.count < max_pairs) {
            out[writer.count].high_us = writer.high;
            out[writer.count].low_us = 0;
        }
        writer.count++;
    }
    if (writer.failed || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_bmw_v3_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_bmw_v3_encode(const SubGhzKeyParams *params,
                              SubGhzRawPair *out, uint32_t max_pairs,
                              uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
