/* See COPYING.txt for license details. */

/* Freezer, Faac TM, and Proteco codecs adapted from KAT's validated
 * RogueMaster ports (KAT BSD-3-Clause; RogueMaster reference GPL-3.0). */

#include "subghz_rogue_fixed.h"
#include <string.h>

#define FREEZER_BITS         24u
#define FREEZER_SHORT        250u
#define FREEZER_GAP_MIN      7500u
#define FREEZER_GAP_TX       9000u
#define FREEZER_SYMBOL_MIN   120u
#define FREEZER_SYMBOL_SPLIT 375u
#define FREEZER_SYMBOL_MAX   700u

#define FAAC_BITS            12u
#define FAAC_TE              400u
#define FAAC_DELTA           120u
#define FAAC_HEADER          14000u
#define FAAC_END_GAP         1600u

#define PROTECO_BITS         24u
#define PROTECO_TE           440u
#define PROTECO_DELTA        150u
#define PROTECO_GUARD_MIN    1760u
#define PROTECO_GUARD_TX     9020u

enum {
    RogueStepReset = 0,
    RogueStepStart,
    RogueStepSaveLow,
    RogueStepCheckHigh,
};

static uint32_t rogue_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

void rogue_fixed_decoder_reset(RogueFixedDecoder *decoder)
{
    if (decoder)
        memset(decoder, 0, sizeof(*decoder));
}

static void rogue_add_bit(RogueFixedDecoder *decoder, bool bit)
{
    decoder->decode_data = (decoder->decode_data << 1) | bit;
    decoder->decode_count++;
}

static void rogue_signal(RogueFixedSignal *signal, RogueFixedProtocol protocol,
                         uint64_t data, uint32_t te)
{
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->te = te;
    switch (protocol) {
    case RogueFixedFreezer:
        signal->bit_count = FREEZER_BITS;
        signal->serial = (data >> 4) & 0xFFFFFu;
        signal->button = data & 0xFu;
        break;
    case RogueFixedFaacTm:
        signal->bit_count = FAAC_BITS;
        break;
    case RogueFixedProteco: {
        static const uint8_t buttons[4] = { 2, 3, 1, 4 };
        signal->bit_count = PROTECO_BITS;
        signal->serial = (data >> 2) & 0x3FFFFFu;
        signal->button = buttons[data & 3u];
        break;
    }
    }
}

static bool rogue_feed_freezer(RogueFixedDecoder *decoder, bool level,
                               uint32_t duration, RogueFixedSignal *signal)
{
    switch (decoder->step) {
    case RogueStepReset:
        if (!level && duration >= FREEZER_GAP_MIN) {
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->step = RogueStepStart;
        }
        break;
    case RogueStepStart:
        decoder->step = level && duration >= FREEZER_SYMBOL_MIN &&
                                duration <= FREEZER_SYMBOL_SPLIT
                            ? RogueStepSaveLow
                            : RogueStepReset;
        break;
    case RogueStepSaveLow:
        if (level) {
            decoder->step = RogueStepReset;
            return false;
        }
        if (duration >= FREEZER_GAP_MIN) {
            const bool full = decoder->decode_count == FREEZER_BITS;
            const bool decoded = full && decoder->last_data != 0 &&
                                 decoder->decode_data == decoder->last_data;
            if (decoded)
                rogue_signal(signal, RogueFixedFreezer, decoder->decode_data, 0);
            decoder->last_data = full ? decoder->decode_data : 0;
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->step = RogueStepStart;
            return decoded;
        }
        decoder->te_last = duration;
        decoder->step = RogueStepCheckHigh;
        break;
    case RogueStepCheckHigh:
        if (!level) {
            decoder->step = RogueStepReset;
            return false;
        }
        if (decoder->te_last >= FREEZER_SYMBOL_MIN &&
            decoder->te_last <= FREEZER_SYMBOL_SPLIT &&
            duration > FREEZER_SYMBOL_SPLIT && duration <= FREEZER_SYMBOL_MAX) {
            rogue_add_bit(decoder, true);
            decoder->step = RogueStepSaveLow;
        } else if (decoder->te_last > FREEZER_SYMBOL_SPLIT &&
                   decoder->te_last <= FREEZER_SYMBOL_MAX &&
                   duration >= FREEZER_SYMBOL_MIN &&
                   duration <= FREEZER_SYMBOL_SPLIT) {
            rogue_add_bit(decoder, false);
            decoder->step = RogueStepSaveLow;
        } else {
            decoder->last_data = 0;
            decoder->step = RogueStepReset;
        }
        break;
    default:
        decoder->step = RogueStepReset;
        break;
    }
    return false;
}

static bool rogue_feed_faac(RogueFixedDecoder *decoder, bool level,
                            uint32_t duration, RogueFixedSignal *signal)
{
    switch (decoder->step) {
    case RogueStepReset:
        if (!level && rogue_diff(duration, FAAC_HEADER) < FAAC_DELTA * 35u)
            decoder->step = RogueStepStart;
        break;
    case RogueStepStart:
        if (!level) {
            break;
        } else if (rogue_diff(duration, FAAC_TE) < FAAC_DELTA) {
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->te = duration;
            decoder->step = RogueStepSaveLow;
        } else {
            decoder->step = RogueStepReset;
        }
        break;
    case RogueStepSaveLow:
        if (level) {
            decoder->step = RogueStepReset;
            return false;
        }
        if (duration >= FAAC_END_GAP) {
            decoder->step = RogueStepStart;
            if (decoder->decode_count == FAAC_BITS) {
                const uint32_t te = decoder->te / (FAAC_BITS * 3u + 1u);
                rogue_signal(signal, RogueFixedFaacTm, decoder->decode_data, te);
                decoder->step = RogueStepReset;
                return true;
            }
            return false;
        }
        decoder->te_last = duration;
        decoder->te += duration;
        decoder->step = RogueStepCheckHigh;
        break;
    case RogueStepCheckHigh:
        if (!level) {
            decoder->step = RogueStepReset;
            return false;
        }
        decoder->te += duration;
        if (rogue_diff(decoder->te_last, FAAC_TE) < FAAC_DELTA &&
            rogue_diff(duration, FAAC_TE * 2u) < FAAC_DELTA) {
            rogue_add_bit(decoder, true);
            decoder->step = RogueStepSaveLow;
        } else if (rogue_diff(decoder->te_last, FAAC_TE * 2u) < FAAC_DELTA &&
                   rogue_diff(duration, FAAC_TE) < FAAC_DELTA) {
            rogue_add_bit(decoder, false);
            decoder->step = RogueStepSaveLow;
        } else {
            decoder->step = RogueStepReset;
        }
        break;
    default:
        decoder->step = RogueStepReset;
        break;
    }
    return false;
}

static bool rogue_proteco_guard_ok(const RogueFixedDecoder *decoder)
{
    const uint32_t te = decoder->te / (decoder->decode_count * 3u + 1u);
    return decoder->guard >= te * 37u / 2u && decoder->guard <= te * 45u / 2u;
}

static bool rogue_feed_proteco(RogueFixedDecoder *decoder, bool level,
                               uint32_t duration, RogueFixedSignal *signal)
{
    switch (decoder->step) {
    case RogueStepReset:
        if (!level && duration >= PROTECO_GUARD_MIN) {
            decoder->guard = duration;
            decoder->step = RogueStepStart;
        }
        break;
    case RogueStepStart:
        if (level && rogue_diff(duration, PROTECO_TE) < PROTECO_DELTA) {
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->te = duration;
            decoder->step = RogueStepSaveLow;
        } else {
            decoder->step = RogueStepReset;
        }
        break;
    case RogueStepSaveLow:
        if (level) {
            decoder->step = RogueStepReset;
            return false;
        }
        if (duration >= PROTECO_GUARD_MIN) {
            const bool decoded = decoder->decode_count == PROTECO_BITS &&
                                 rogue_proteco_guard_ok(decoder);
            if (decoded)
                rogue_signal(signal, RogueFixedProteco, decoder->decode_data, 0);
            decoder->guard = duration;
            decoder->step = RogueStepStart;
            return decoded;
        }
        decoder->te_last = duration;
        decoder->te += duration;
        decoder->step = RogueStepCheckHigh;
        break;
    case RogueStepCheckHigh:
        if (!level) {
            decoder->step = RogueStepReset;
            return false;
        }
        if (rogue_diff(decoder->te_last, PROTECO_TE) < PROTECO_DELTA &&
            rogue_diff(duration, PROTECO_TE * 2u) < PROTECO_DELTA) {
            rogue_add_bit(decoder, false);
        } else if (rogue_diff(decoder->te_last, PROTECO_TE * 2u) < PROTECO_DELTA &&
                   rogue_diff(duration, PROTECO_TE) < PROTECO_DELTA) {
            rogue_add_bit(decoder, true);
        } else {
            decoder->step = RogueStepReset;
            return false;
        }
        decoder->te += duration;
        decoder->step = RogueStepSaveLow;
        break;
    default:
        decoder->step = RogueStepReset;
        break;
    }
    return false;
}

bool rogue_fixed_feed(RogueFixedDecoder *decoder, RogueFixedProtocol protocol,
                      bool level, uint32_t duration, RogueFixedSignal *signal)
{
    if (!decoder || !signal)
        return false;
    switch (protocol) {
    case RogueFixedFreezer:
        return rogue_feed_freezer(decoder, level, duration, signal);
    case RogueFixedFaacTm:
        return rogue_feed_faac(decoder, level, duration, signal);
    case RogueFixedProteco:
        return rogue_feed_proteco(decoder, level, duration, signal);
    default:
        return false;
    }
}

static bool rogue_pair(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                       bool level, uint32_t duration)
{
    if (*index >= capacity)
        return false;
    out[*index].high_us = level ? duration : 0;
    out[*index].low_us = level ? 0 : duration;
    (*index)++;
    return true;
}

uint32_t rogue_fixed_required_pairs(RogueFixedProtocol protocol,
                                    const SubGhzKeyParams *params,
                                    uint8_t repetitions)
{
    if (!params || repetitions == 0u)
        return 0;
    switch (protocol) {
    case RogueFixedFreezer:
        return params->bit_count == FREEZER_BITS ? 50u * repetitions : 0;
    case RogueFixedFaacTm:
        return params->bit_count == FAAC_BITS ? 26u * repetitions : 0;
    case RogueFixedProteco:
        return params->bit_count == PROTECO_BITS ? 50u * repetitions : 0;
    default:
        return 0;
    }
}

uint32_t rogue_fixed_encode(RogueFixedProtocol protocol,
                            const SubGhzKeyParams *params, SubGhzRawPair *out,
                            uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = rogue_fixed_required_pairs(protocol, params,
                                                          repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;

    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        switch (protocol) {
        case RogueFixedFreezer:
            rogue_pair(out, &index, max_pairs, true, FREEZER_SHORT);
            for (int8_t bit = FREEZER_BITS - 1; bit >= 0; bit--) {
                const bool value = ((params->key_value >> bit) & 1u) != 0;
                rogue_pair(out, &index, max_pairs, false,
                           value ? FREEZER_SHORT : FREEZER_SHORT * 2u);
                rogue_pair(out, &index, max_pairs, true,
                           value ? FREEZER_SHORT * 2u : FREEZER_SHORT);
            }
            rogue_pair(out, &index, max_pairs, false, FREEZER_GAP_TX);
            break;
        case RogueFixedFaacTm: {
            const uint32_t te = params->te > 100u && params->te < 1000u
                                    ? params->te
                                    : FAAC_TE;
            rogue_pair(out, &index, max_pairs, false, te * 35u);
            rogue_pair(out, &index, max_pairs, true, te);
            for (int8_t bit = FAAC_BITS - 1; bit >= 0; bit--) {
                const bool value = ((params->key_value >> bit) & 1u) != 0;
                rogue_pair(out, &index, max_pairs, false, value ? te : te * 2u);
                rogue_pair(out, &index, max_pairs, true, value ? te * 2u : te);
            }
            break;
        }
        case RogueFixedProteco: {
            static const uint8_t button_raw[5] = { 0, 2, 0, 1, 3 };
            uint64_t data = params->key_value;
            if (params->btn >= 1u && params->btn <= 4u)
                data = (data & ~3ULL) | button_raw[params->btn];
            rogue_pair(out, &index, max_pairs, false, PROTECO_GUARD_TX);
            rogue_pair(out, &index, max_pairs, true, PROTECO_TE);
            for (int8_t bit = PROTECO_BITS - 1; bit >= 0; bit--) {
                const bool value = ((data >> bit) & 1u) != 0;
                rogue_pair(out, &index, max_pairs, false,
                           value ? PROTECO_TE * 2u : PROTECO_TE);
                rogue_pair(out, &index, max_pairs, true,
                           value ? PROTECO_TE : PROTECO_TE * 2u);
            }
            break;
        }
        default:
            return 0;
        }
    }
    return index;
}
