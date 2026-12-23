/* See COPYING.txt for license details. */

/* Suzuki TS002 codec adapted from KAT (BSD-3-Clause). */

#include "subghz_suzuki_ts002.h"
#include <string.h>

#define FIXED_MASK 0xC338CFu
#define FIXED_SEEN 0x0020C4u

static const uint8_t r_pos[24] = {
    25, 24, 21, 20, 3, 2, 1, 0, 19, 18, 15, 14,
    13, 12, 11, 10, 7, 6, 5, 4, 29, 28, 27, 26,
};
static const uint8_t c_pos[8] = {30, 31, 16, 17, 8, 9, 22, 23};
static const uint8_t c_mask[9] = {9, 8, 19, 18, 5, 4, 15, 14, 13};

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint32_t fixed;
    uint16_t counter;
    uint8_t button;
    uint8_t tail;
    bool crc_valid;
} SuzukiFields;

static uint32_t rotl24(uint32_t value, uint32_t count)
{
    count %= 24u;
    return ((value << count) | (value >> (24u - count))) & 0xFFFFFFu;
}

static uint32_t mask(uint16_t counter, uint8_t button)
{
    uint32_t value = 0;
    for (uint8_t i = 0; i < 9u; i++)
        value |= (uint32_t)(~(counter >> i) & 1u) << (23u - c_mask[i]);
    value |= (uint32_t)((button >> 1) & 1u) << 21;
    return value | (uint32_t)(button & 1u) << 20;
}

static bool parse(uint64_t data, uint8_t tail, SuzukiFields *fields)
{
    const uint32_t id = (data >> 24) & 0xFFFFFFu;
    if (id == 0u || id == 0xFFFFFFu)
        return false;
    const uint32_t code = ((uint32_t)data << 8) | tail;
    const uint8_t button = data >> 48;
    uint16_t low = 0;
    for (uint8_t i = 0; i < 8u; i++)
        low |= (uint16_t)(~(code >> c_pos[i]) & 1u) << i;
    uint32_t rotated = 0;
    for (uint8_t i = 0; i < 24u; i++)
        rotated = (rotated << 1) | ((code >> r_pos[i]) & 1u);
    const uint32_t m = rotated ^ rotl24(id, low);
    const uint16_t counter = low |
        (uint16_t)(~(m >> (23u - c_mask[8])) & 1u) << 8;
    if ((m & ~FIXED_MASK) != mask(counter, button))
        return false;
    memset(fields, 0, sizeof(*fields));
    fields->data = data;
    fields->serial = id;
    fields->button = button;
    fields->counter = counter;
    fields->tail = tail;
    fields->fixed = m & FIXED_MASK;
    fields->crc_valid = fields->fixed == FIXED_SEEN;
    return true;
}

static void build(const SuzukiFields *fields, uint64_t *data, uint8_t *tail)
{
    uint32_t rotated = rotl24(fields->serial, fields->counter & 0xFFu) ^
                       mask(fields->counter, fields->button) ^
                       (fields->fixed & FIXED_MASK);
    uint32_t code = 0;
    for (uint8_t i = 0; i < 24u; i++)
        code |= ((rotated >> (23u - i)) & 1u) << r_pos[i];
    for (uint8_t i = 0; i < 8u; i++)
        code |= (uint32_t)(~(fields->counter >> i) & 1u) << c_pos[i];
    *data = (fields->data & 0xFF00000000000000ULL) |
            ((uint64_t)fields->button << 48) |
            ((uint64_t)fields->serial << 24) | (code >> 8);
    *tail = code;
}

void subghz_suzuki_ts002_init(SubGhzSuzukiTs002Decoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

static bool near(uint32_t duration, uint32_t te)
{
    const uint32_t diff = duration > te ? duration - te : te - duration;
    return diff <= 110u;
}

static bool is_sync(uint32_t duration)
{
    return duration >= 800u && duration <= 1300u;
}

static void restart(SubGhzSuzukiTs002Decoder *decoder, bool level, uint32_t duration)
{
    decoder->step = level && is_sync(duration) ? SuzukiTs002SyncLow : SuzukiTs002Idle;
}

bool subghz_suzuki_ts002_feed(SubGhzSuzukiTs002Decoder *decoder, bool level,
                              uint32_t duration, SubGhzSuzukiTs002Signal *signal)
{
    switch (decoder->step) {
    case SuzukiTs002Idle:
        restart(decoder, level, duration);
        return false;
    case SuzukiTs002SyncLow:
        if (!level && is_sync(duration)) {
            decoder->step = SuzukiTs002High;
            decoder->data = 0;
            decoder->tail = 0;
            decoder->count = 0;
        } else {
            restart(decoder, level, duration);
        }
        return false;
    case SuzukiTs002High:
        if (level && (near(duration, 257) || near(duration, 514))) {
            decoder->step = SuzukiTs002Low;
            decoder->high = duration;
        } else {
            restart(decoder, level, duration);
        }
        return false;
    case SuzukiTs002Low: {
        bool bit;
        if (!level && near(decoder->high, 514) && near(duration, 257))
            bit = true;
        else if (!level && !near(decoder->high, 514) && near(duration, 514))
            bit = false;
        else {
            restart(decoder, level, duration);
            return false;
        }
        if (decoder->count < 72u) {
            if (decoder->count < 64u)
                decoder->data = (decoder->data << 1) | bit;
            else
                decoder->tail = (decoder->tail << 1) | bit;
        } else if (!bit) {
            decoder->step = SuzukiTs002Idle;
            return false;
        }
        decoder->count++;
        decoder->step = SuzukiTs002High;
        if (decoder->count == 144u) {
            decoder->step = SuzukiTs002Idle;
            SuzukiFields fields;
            if (!parse(decoder->data, decoder->tail, &fields))
                return false;
            memset(signal, 0, sizeof(*signal));
            signal->data = fields.data;
            signal->serial = fields.serial;
            signal->button = fields.button;
            signal->counter = fields.counter;
            signal->tail = fields.tail;
            signal->crc_valid = fields.crc_valid;
            return true;
        }
        return false;
    }
    default:
        subghz_suzuki_ts002_init(decoder);
        return false;
    }
}

static void emit_cell(SubGhzRawPair *out, uint32_t *pos, bool bit)
{
    out[*pos].high_us = bit ? 514 : 257;
    out[*pos].low_us = bit ? 257 : 514;
    (*pos)++;
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || repetitions != 1u || params->bit_count != 72u ||
        !params->key2_present)
        return 0;
    SuzukiFields fields;
    if (!parse(params->key_value, params->key2, &fields))
        return 0;
    fields.counter = (fields.counter + 1u) & 0x1FFu;
    fields.button = params->btn == 1u || params->btn == 2u
        ? params->btn : fields.button & ~0x20u;
    uint64_t data;
    uint8_t tail;
    build(&fields, &data, &tail);
    const uint32_t count = 585u;
    if (out && count > max_pairs)
        return 0;
    if (!out)
        return count;
    uint32_t pos = 0;
    for (uint8_t i = 0; i < 4u; i++)
        emit_cell(out, &pos, false);
    for (uint8_t copy = 0; copy < 4u; copy++) {
        out[pos].high_us = 1028;
        out[pos++].low_us = 1028;
        for (int8_t i = 63; i >= 0; i--)
            emit_cell(out, &pos, (data >> i) & 1u);
        for (int8_t i = 7; i >= 0; i--)
            emit_cell(out, &pos, (tail >> i) & 1u);
        for (uint8_t i = 0; i < 72u; i++)
            emit_cell(out, &pos, true);
    }
    out[pos].high_us = 257;
    out[pos++].low_us = 10000;
    return count;
}

uint32_t subghz_suzuki_ts002_required_pairs(const SubGhzKeyParams *params,
                                            uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_suzuki_ts002_encode(const SubGhzKeyParams *params,
                                    SubGhzRawPair *out, uint32_t max_pairs,
                                    uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}


bool subghz_suzuki_ts002_read_key(uint64_t data, uint8_t tail,
                                  SubGhzSuzukiTs002Signal *signal)
{
    SuzukiFields fields;
    if (!parse(data, tail, &fields))
        return false;
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = fields.serial;
    signal->button = fields.button;
    signal->counter = fields.counter;
    signal->tail = tail;
    signal->crc_valid = fields.crc_valid;
    return true;
}
