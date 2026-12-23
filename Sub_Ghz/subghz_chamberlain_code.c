/* See COPYING.txt for license details. */

/* Chamberlain DIP codec adapted from KAT's implementation (BSD-3-Clause). */

#include "subghz_chamberlain_code.h"
#include <string.h>

#define CHAM_TE_SHORT       1000u
#define CHAM_UNIT_MIN       750u
#define CHAM_UNIT_MAX       1250u
#define CHAM_GAP_UNITS      39u
#define CHAM_MIN_SYMBOLS    10u
#define CHAM_TRISTATE_TRITS 10u
#define CHAM_TRISTATE_LIMIT 59049u
#define CHAM_MAX_RUNS       80u
#define CHAM_STOP           0x1u
#define CHAM_ONE            0x3u
#define CHAM_ZERO           0x7u

#define CHAM_CODE_7_MASK        0xF000000FF0FULL
#define CHAM_CODE_8_MASK        0xF00000F00FULL
#define CHAM_CODE_9_MASK        0xF000000000FULL
#define CHAM_CODE_7_CHECK       0x10000001101ULL
#define CHAM_CODE_8_CHECK       0x1000001001ULL
#define CHAM_CODE_9_CHECK       0x10000000001ULL

typedef enum {
    ChamStepReset = 0,
    ChamStepFoundStart,
    ChamStepSaveLow,
    ChamStepCheckHigh,
} ChamStep;

static uint32_t cham_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

void subghz_chamberlain_decoder_reset(SubGhzChamberlainDecoder *decoder)
{
    if (decoder)
        memset(decoder, 0, sizeof(*decoder));
}

static bool cham_classify(uint32_t low, uint32_t high, uint32_t unit,
                          uint32_t tolerance_pct, uint8_t *symbol,
                          uint32_t *symbol_unit)
{
    const uint32_t measured = (low + high) / 4u;
    if (measured == 0u ||
        cham_diff(measured, unit) * 100u > unit * tolerance_pct)
        return false;
    const uint32_t units[3] = { 3u, 2u, 1u };
    const uint8_t symbols[3] = { CHAM_STOP, CHAM_ONE, CHAM_ZERO };
    for (uint8_t i = 0; i < 3u; i++) {
        if (cham_diff(low, units[i] * measured) * 5u < measured) {
            *symbol = symbols[i];
            *symbol_unit = measured;
            return true;
        }
    }
    return false;
}

static bool cham_code_to_bits(uint64_t data, uint8_t size, uint64_t *code)
{
    uint64_t result = 0;
    for (uint8_t i = 0; i < size; i++) {
        switch (data & 0xFu) {
        case CHAM_ZERO:
            break;
        case CHAM_ONE:
            result |= 1ULL << i;
            break;
        default:
            return false;
        }
        data >>= 4;
    }
    *code = result;
    return true;
}

static bool cham_check_binary(uint64_t data, uint8_t count, uint64_t *code,
                              uint8_t *bits)
{
    if (count > CHAM_MIN_SYMBOLS + 1u)
        return false;
    uint64_t symbols;
    if ((data & CHAM_CODE_7_MASK) == CHAM_CODE_7_CHECK) {
        const uint64_t stripped = data & ~CHAM_CODE_7_MASK;
        symbols = (stripped >> 12) | ((stripped >> 4) & 0xFu);
        *bits = 7;
    } else if ((data & CHAM_CODE_8_MASK) == CHAM_CODE_8_CHECK) {
        const uint64_t stripped = data & ~CHAM_CODE_8_MASK;
        symbols = (stripped >> 4) | ((uint64_t)CHAM_ZERO << 8);
        *bits = 8;
    } else if ((data & CHAM_CODE_9_MASK) == CHAM_CODE_9_CHECK) {
        symbols = (data & ~CHAM_CODE_9_MASK) >> 4;
        *bits = 9;
    } else {
        return false;
    }
    return cham_code_to_bits(symbols, *bits, code);
}

static bool cham_tristate_value(uint64_t data, uint8_t count, uint64_t *value)
{
    if (count != CHAM_TRISTATE_TRITS + 1u)
        return false;
    uint64_t result = 0;
    for (int8_t i = CHAM_TRISTATE_TRITS - 1; i >= 0; i--) {
        uint8_t digit;
        switch ((data >> (i * 4)) & 0xFu) {
        case CHAM_ZERO: digit = 0; break;
        case CHAM_ONE:  digit = 1; break;
        case CHAM_STOP: digit = 2; break;
        default: return false;
        }
        result = result * 3u + digit;
    }
    *value = result;
    return true;
}

static bool cham_frame_end(SubGhzChamberlainDecoder *decoder,
                           SubGhzChamberlainSignal *signal)
{
    const uint32_t expected_gap = CHAM_GAP_UNITS * decoder->unit;
    if (decoder->decode_count < CHAM_MIN_SYMBOLS ||
        decoder->unit < CHAM_UNIT_MIN || decoder->unit > CHAM_UNIT_MAX ||
        cham_diff(decoder->gap, expected_gap) * 100u > expected_gap * 15u)
        return false;

    uint64_t data;
    uint8_t bits;
    if (cham_check_binary(decoder->decode_data, decoder->decode_count,
                          &data, &bits)) {
        signal->data = data;
        signal->bit_count = bits;
        signal->tristate = false;
        return true;
    }
    if (cham_tristate_value(decoder->decode_data, decoder->decode_count, &data)) {
        signal->data = data;
        signal->bit_count = CHAM_TRISTATE_TRITS;
        signal->tristate = true;
        return true;
    }
    return false;
}

bool subghz_chamberlain_decoder_feed(SubGhzChamberlainDecoder *decoder,
                                     bool level, uint32_t duration,
                                     SubGhzChamberlainSignal *signal)
{
    if (!decoder || !signal)
        return false;
    switch (decoder->step) {
    case ChamStepReset: {
        const uint32_t minimum = CHAM_GAP_UNITS * CHAM_UNIT_MIN * 85u / 100u;
        const uint32_t maximum = CHAM_GAP_UNITS * CHAM_UNIT_MAX * 115u / 100u;
        if (!level && duration >= minimum && duration <= maximum) {
            decoder->gap = duration;
            decoder->step = ChamStepFoundStart;
        }
        break;
    }
    case ChamStepFoundStart:
        if (level && duration >= CHAM_UNIT_MIN * 80u / 100u &&
            duration <= CHAM_UNIT_MAX * 120u / 100u) {
            decoder->decode_data = CHAM_STOP;
            decoder->decode_count = 1;
            decoder->unit = duration;
            decoder->unit_sum = 0;
            decoder->unit_count = 0;
            decoder->step = ChamStepSaveLow;
        } else {
            decoder->step = ChamStepReset;
        }
        break;
    case ChamStepSaveLow:
        if (!level) {
            if (duration > decoder->unit * 5u) {
                const bool decoded = cham_frame_end(decoder, signal);
                decoder->step = ChamStepReset;
                return decoded;
            }
            decoder->te_last = duration;
            decoder->step = ChamStepCheckHigh;
        } else {
            decoder->step = ChamStepReset;
        }
        break;
    case ChamStepCheckHigh: {
        uint8_t symbol;
        uint32_t symbol_unit;
        const uint32_t tolerance = decoder->unit_count == 0u ? 30u : 15u;
        if (!level || !cham_classify(decoder->te_last, duration, decoder->unit,
                                     tolerance, &symbol, &symbol_unit)) {
            decoder->step = ChamStepReset;
            break;
        }
        decoder->decode_data = (decoder->decode_data << 4) | symbol;
        decoder->decode_count++;
        decoder->unit_sum += symbol_unit;
        decoder->unit_count++;
        decoder->unit = decoder->unit_sum / decoder->unit_count;
        decoder->step = ChamStepSaveLow;
        break;
    }
    default:
        decoder->step = ChamStepReset;
        break;
    }
    return false;
}

static uint64_t cham_bits_to_code(uint64_t data, uint8_t size)
{
    uint64_t code = 0;
    for (uint8_t i = 0; i < size; i++) {
        code <<= 4;
        code |= ((data >> (size - i - 1u)) & 1u) ? CHAM_ONE : CHAM_ZERO;
    }
    return code;
}

static uint8_t cham_binary_units(uint64_t data, uint8_t bits, bool *units)
{
    if (bits < 7u || bits > 9u)
        return 0;
    const uint64_t code = cham_bits_to_code(data, bits);
    uint64_t frame;
    uint8_t length;
    if (bits == 7u) {
        frame = ((code >> 4) << 16) | ((code & 0xFu) << 4) | CHAM_CODE_7_CHECK;
        length = 44;
    } else if (bits == 8u) {
        frame = ((code >> 12) << 16) | ((code & 0xFFu) << 4) | CHAM_CODE_8_CHECK;
        length = 40;
    } else {
        frame = (code << 4) | CHAM_CODE_9_CHECK;
        length = 44;
    }
    for (uint8_t i = 0; i < 36u; i++)
        units[i] = false;
    for (uint8_t i = 0; i < length; i++)
        units[36u + i] = ((frame >> (length - i - 1u)) & 1u) != 0;
    return 36u + length;
}

static uint8_t cham_tristate_units(uint64_t value, bool *units)
{
    if (value >= CHAM_TRISTATE_LIMIT)
        return 0;
    uint8_t digits[CHAM_TRISTATE_TRITS];
    for (int8_t i = CHAM_TRISTATE_TRITS - 1; i >= 0; i--) {
        digits[i] = value % 3u;
        value /= 3u;
    }
    for (uint8_t i = 0; i < 36u; i++)
        units[i] = false;
    uint8_t position = 36;
    for (int8_t symbol = -1; symbol < (int8_t)CHAM_TRISTATE_TRITS; symbol++) {
        const uint8_t digit = symbol < 0 ? 2u : digits[symbol];
        const uint8_t code = digit == 0u ? CHAM_ZERO
                                         : (digit == 1u ? CHAM_ONE : CHAM_STOP);
        for (int8_t bit = 3; bit >= 0; bit--)
            units[position++] = ((code >> bit) & 1u) != 0;
    }
    return position;
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t capacity;
    uint32_t high;
    uint32_t low;
    bool open;
    bool level;
    bool failed;
} ChamPairBuilder;

static void cham_pair_close(ChamPairBuilder *builder, uint32_t *index)
{
    if (!builder->open)
        return;
    if (*index >= builder->capacity) {
        builder->failed = true;
    } else {
        builder->out[*index].high_us = builder->high;
        builder->out[*index].low_us = builder->low;
        (*index)++;
    }
    builder->open = false;
}

static void cham_emit(ChamPairBuilder *builder, uint32_t *index,
                      bool level, uint32_t duration)
{
    if (!builder->open) {
        builder->open = true;
        builder->level = level;
        builder->high = level ? duration : 0;
        builder->low = level ? 0 : duration;
    } else if (builder->level == level) {
        if (level)
            builder->high += duration;
        else
            builder->low += duration;
    } else if (level) {
        cham_pair_close(builder, index);
        builder->open = true;
        builder->level = true;
        builder->high = duration;
        builder->low = 0;
    } else {
        builder->level = false;
        builder->low = duration;
    }
}

uint32_t subghz_chamberlain_required_pairs(const SubGhzKeyParams *params,
                                           bool tristate, uint8_t repetitions)
{
    if (!params || repetitions == 0u)
        return 0;
    if (tristate) {
        if (params->bit_count != CHAM_TRISTATE_TRITS ||
            params->key_value >= CHAM_TRISTATE_LIMIT)
            return 0;
    } else if (params->bit_count < 7u || params->bit_count > 9u) {
        return 0;
    }
    return CHAM_MAX_RUNS * repetitions;
}

uint32_t subghz_chamberlain_encode(const SubGhzKeyParams *params, bool tristate,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions)
{
    const uint32_t required = subghz_chamberlain_required_pairs(params, tristate,
                                                                repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;

    ChamPairBuilder builder = { .out = out, .capacity = max_pairs };
    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        bool units[CHAM_MAX_RUNS];
        const uint8_t count = tristate
                                  ? cham_tristate_units(params->key_value, units)
                                  : cham_binary_units(params->key_value,
                                                      params->bit_count, units);
        if (count == 0u)
            return 0;
        for (uint8_t i = 0; i < count; i++)
            cham_emit(&builder, &index, units[i], CHAM_TE_SHORT);
    }
    cham_pair_close(&builder, &index);
    return builder.failed ? 0 : index;
}
