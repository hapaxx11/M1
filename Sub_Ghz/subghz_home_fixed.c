/* See COPYING.txt for license details. */

/* Doorbell32, KeyFinder2, and HT680 codecs adapted from KAT (BSD-3-Clause). */

#include "subghz_home_fixed.h"
#include <string.h>

#define DOORBELL_BITS       32u
#define DOORBELL_TE         515u
#define DOORBELL_LONG       1545u
#define DOORBELL_DELTA      200u
#define DOORBELL_GUARD      7210u
#define DOORBELL_END        3090u

#define KEYFINDER2_BITS      11u
#define KEYFINDER2_SHORT     350u
#define KEYFINDER2_LONG      1020u
#define KEYFINDER2_DELTA     150u
#define KEYFINDER2_WIDE_SHORT 1500u
#define KEYFINDER2_WIDE_LONG  2500u
#define KEYFINDER2_WIDE_DELTA 350u

#define HT680_FRAME_BITS     41u
#define HT680_DATA_BITS      36u
#define HT680_GLITCH_GAP     250u
#define HT680_FRAME_END      1500u

enum {
    HomeStepReset = 0,
    HomeStepSave,
    HomeStepCheck,
    HomeStepSaveWide,
    HomeStepCheckWide,
};

static uint32_t home_diff(uint32_t a, uint32_t b)
{
    return a > b ? a - b : b - a;
}

void home_fixed_decoder_reset(HomeFixedDecoder *decoder)
{
    if (decoder)
        memset(decoder, 0, sizeof(*decoder));
}

static void home_add_bit(HomeFixedDecoder *decoder, bool bit)
{
    decoder->decode_data = (decoder->decode_data << 1) | bit;
    decoder->decode_count++;
}

static void home_signal(HomeFixedSignal *signal, HomeFixedProtocol protocol,
                        uint64_t data, uint32_t te)
{
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->te = te;
    switch (protocol) {
    case HomeFixedDoorbell32:
        signal->bit_count = DOORBELL_BITS;
        break;
    case HomeFixedKeyFinder2:
        signal->bit_count = KEYFINDER2_BITS;
        signal->button = data & 7u;
        break;
    case HomeFixedHt680: {
        const uint8_t b2 = data >> 12;
        const uint8_t b3 = data >> 4;
        signal->bit_count = HT680_DATA_BITS;
        signal->serial = (data >> 16) & 0xFFFFFu;
        signal->button = ((b3 & 3u) == 3u) |
                         (((b3 >> 2) & 3u) == 3u ? 2u : 0u) |
                         (((b3 >> 6) & 3u) == 3u ? 4u : 0u) |
                         ((b2 & 3u) == 3u ? 8u : 0u);
        break;
    }
    }
}

static bool home_feed_doorbell(HomeFixedDecoder *decoder, bool level,
                               uint32_t duration, HomeFixedSignal *signal)
{
    switch (decoder->step) {
    case HomeStepReset:
        if (!level && home_diff(duration, DOORBELL_GUARD) < 1400u) {
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->te = 0;
            decoder->step = HomeStepSave;
        }
        break;
    case HomeStepSave:
        if (level) {
            decoder->te_last = duration;
            decoder->te += duration;
            decoder->step = HomeStepCheck;
        } else {
            decoder->step = HomeStepReset;
        }
        break;
    case HomeStepCheck:
        if (level) {
            decoder->step = HomeStepReset;
            return false;
        }
        if (duration >= DOORBELL_END) {
            const bool decoded = decoder->decode_count == DOORBELL_BITS &&
                                 decoder->last_data != 0 &&
                                 decoder->last_data == decoder->decode_data;
            const uint32_t te = decoder->te / (decoder->decode_count * 4u + 1u);
            if (decoded)
                home_signal(signal, HomeFixedDoorbell32, decoder->decode_data, te);
            decoder->last_data = (uint32_t)decoder->decode_data;
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->te = 0;
            decoder->step = HomeStepSave;
            return decoded;
        }
        decoder->te += duration;
        if (home_diff(decoder->te_last, DOORBELL_TE) < DOORBELL_DELTA &&
            home_diff(duration, DOORBELL_LONG) < DOORBELL_DELTA * 2u) {
            home_add_bit(decoder, false);
            decoder->step = HomeStepSave;
        } else if (home_diff(decoder->te_last, DOORBELL_LONG) < DOORBELL_DELTA * 2u &&
                   home_diff(duration, DOORBELL_TE) < DOORBELL_DELTA) {
            home_add_bit(decoder, true);
            decoder->step = HomeStepSave;
        } else {
            decoder->step = HomeStepReset;
        }
        break;
    default:
        decoder->step = HomeStepReset;
        break;
    }
    return false;
}

static bool home_feed_keyfinder(HomeFixedDecoder *decoder, bool level,
                                uint32_t duration, HomeFixedSignal *signal)
{
    switch (decoder->step) {
    case HomeStepReset:
        if (level && (home_diff(duration, KEYFINDER2_WIDE_SHORT) < KEYFINDER2_WIDE_DELTA ||
                      home_diff(duration, KEYFINDER2_WIDE_LONG) < KEYFINDER2_WIDE_DELTA)) {
            decoder->decode_data = 0;
            decoder->decode_count = 0;
            decoder->te_last = duration;
            decoder->step = HomeStepCheckWide;
        }
        break;
    case HomeStepSave:
        if (level) {
            decoder->te_last = duration;
            decoder->step = HomeStepCheck;
        } else {
            decoder->step = HomeStepReset;
        }
        break;
    case HomeStepSaveWide:
        if (level) {
            decoder->te_last = duration;
            decoder->step = HomeStepCheckWide;
        } else {
            decoder->step = HomeStepReset;
        }
        break;
    case HomeStepCheckWide:
        if (!level && home_diff(decoder->te_last, KEYFINDER2_WIDE_SHORT) < KEYFINDER2_WIDE_DELTA &&
            home_diff(duration, KEYFINDER2_WIDE_LONG) < KEYFINDER2_WIDE_DELTA) {
            home_add_bit(decoder, true);
        } else if (!level && home_diff(decoder->te_last, KEYFINDER2_WIDE_LONG) < KEYFINDER2_WIDE_DELTA &&
                   home_diff(duration, KEYFINDER2_WIDE_SHORT) < KEYFINDER2_WIDE_DELTA) {
            home_add_bit(decoder, false);
        } else {
            decoder->step = HomeStepReset;
            return false;
        }
        decoder->step = decoder->decode_count == 3u ? HomeStepSave : HomeStepSaveWide;
        break;
    case HomeStepCheck:
        if (!level && home_diff(decoder->te_last, KEYFINDER2_SHORT) < KEYFINDER2_DELTA &&
            home_diff(duration, KEYFINDER2_LONG) < KEYFINDER2_DELTA) {
            home_add_bit(decoder, true);
        } else if (!level && home_diff(decoder->te_last, KEYFINDER2_LONG) < KEYFINDER2_DELTA &&
                   home_diff(duration, KEYFINDER2_SHORT) < KEYFINDER2_DELTA) {
            home_add_bit(decoder, false);
        } else {
            decoder->step = HomeStepReset;
            return false;
        }
        if (decoder->decode_count == KEYFINDER2_BITS) {
            home_signal(signal, HomeFixedKeyFinder2, decoder->decode_data, 0);
            decoder->step = HomeStepReset;
            return true;
        }
        decoder->step = HomeStepSave;
        break;
    default:
        decoder->step = HomeStepReset;
        break;
    }
    return false;
}

static bool ht680_valid(uint64_t data)
{
    const uint8_t b1 = data >> 20;
    const uint8_t b2 = data >> 12;
    const uint8_t b3 = data >> 4;
    const uint8_t b4 = data << 4;
    return (b1 & 0xF0u) == 0xA0u && (b2 & 0x0Cu) == 0x08u &&
           (b3 & 0x30u) == 0x20u && (b4 & 0xF0u) == 0xA0u;
}

static void ht680_finish_symbol(HomeFixedDecoder *decoder)
{
    const uint32_t pulse = decoder->pending_high;
    decoder->pending_high = 0;
    if (pulse == 0u)
        return;
    uint8_t bit;
    if (pulse >= 80u && pulse <= 430u)
        bit = 1;
    else if (pulse <= 1100u)
        bit = 0;
    else {
        decoder->decode_data = 0;
        decoder->decode_count = 0;
        return;
    }
    if (decoder->decode_count < HT680_FRAME_BITS)
        home_add_bit(decoder, bit);
    else
        decoder->decode_count++;
}

static bool home_feed_ht680(HomeFixedDecoder *decoder, bool level,
                            uint32_t duration, HomeFixedSignal *signal)
{
    if (level) {
        decoder->pending_high += duration;
        return false;
    }
    if (duration < HT680_GLITCH_GAP)
        return false;
    ht680_finish_symbol(decoder);
    if (duration <= HT680_FRAME_END)
        return false;
    if (decoder->decode_count == HT680_FRAME_BITS &&
        ((decoder->decode_data >> HT680_DATA_BITS) & 0x1Fu) == 0x15u) {
        const uint64_t data = decoder->decode_data & 0xFFFFFFFFFu;
        if (ht680_valid(data))
            home_signal(signal, HomeFixedHt680, data, 0);
        else
            return false;
    } else {
        decoder->decode_data = 0;
        decoder->decode_count = 0;
        return false;
    }
    decoder->decode_data = 0;
    decoder->decode_count = 0;
    return true;
}

bool home_fixed_feed(HomeFixedDecoder *decoder, HomeFixedProtocol protocol,
                     bool level, uint32_t duration, HomeFixedSignal *signal)
{
    if (!decoder || !signal)
        return false;
    switch (protocol) {
    case HomeFixedDoorbell32:
        return home_feed_doorbell(decoder, level, duration, signal);
    case HomeFixedKeyFinder2:
        return home_feed_keyfinder(decoder, level, duration, signal);
    case HomeFixedHt680:
        return home_feed_ht680(decoder, level, duration, signal);
    default:
        return false;
    }
}

static bool home_pair(SubGhzRawPair *out, uint32_t *index, uint32_t capacity,
                      bool level, uint32_t duration)
{
    if (*index >= capacity)
        return false;
    out[*index].high_us = level ? duration : 0;
    out[*index].low_us = level ? 0 : duration;
    (*index)++;
    return true;
}

uint32_t home_fixed_required_pairs(HomeFixedProtocol protocol,
                                   const SubGhzKeyParams *params,
                                   uint8_t repetitions)
{
    if (!params || repetitions == 0u)
        return 0;
    switch (protocol) {
    case HomeFixedDoorbell32:
        return params->bit_count == DOORBELL_BITS &&
               (!params->te_present || params->te != 0u)
                   ? 66u * repetitions : 0;
    case HomeFixedKeyFinder2:
        return params->bit_count == KEYFINDER2_BITS ? 22u * repetitions : 0;
    case HomeFixedHt680:
        return params->bit_count == HT680_DATA_BITS &&
               params->key_value <= 0xFFFFFFFFFu &&
               ht680_valid(params->key_value) ? 83u * repetitions : 0;
    default:
        return 0;
    }
}

uint32_t home_fixed_encode(HomeFixedProtocol protocol,
                           const SubGhzKeyParams *params, SubGhzRawPair *out,
                           uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = home_fixed_required_pairs(protocol, params,
                                                         repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;
    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        if (protocol == HomeFixedDoorbell32) {
            const uint32_t te = params->te_present ? params->te : DOORBELL_TE;
            for (int8_t bit = DOORBELL_BITS - 1; bit >= 0; bit--) {
                const bool value = ((params->key_value >> bit) & 1u) != 0;
                home_pair(out, &index, max_pairs, true, value ? te * 3u : te);
                home_pair(out, &index, max_pairs, false, value ? te : te * 3u);
            }
            home_pair(out, &index, max_pairs, true, te);
            home_pair(out, &index, max_pairs, false, te * 14u);
        } else if (protocol == HomeFixedKeyFinder2) {
            for (int8_t bit = KEYFINDER2_BITS - 1; bit >= 0; bit--) {
                const bool wide = (uint32_t)bit >= KEYFINDER2_BITS - 3u;
                const uint32_t short_us = wide ? KEYFINDER2_WIDE_SHORT : KEYFINDER2_SHORT;
                const uint32_t long_us = wide ? KEYFINDER2_WIDE_LONG : KEYFINDER2_LONG;
                const bool value = ((params->key_value >> bit) & 1u) != 0;
                home_pair(out, &index, max_pairs, true, value ? short_us : long_us);
                home_pair(out, &index, max_pairs, false, value ? long_us : short_us);
            }
        } else if (protocol == HomeFixedHt680) {
            const uint64_t frame = (0x15ULL << HT680_DATA_BITS) | params->key_value;
            for (int8_t bit = HT680_FRAME_BITS - 1; bit >= 0; bit--) {
                const bool value = ((frame >> bit) & 1u) != 0;
                home_pair(out, &index, max_pairs, true, value ? 260u : 663u);
                home_pair(out, &index, max_pairs, false, value ? 850u : 434u);
            }
            home_pair(out, &index, max_pairs, false, 13000u);
        } else {
            return 0;
        }
    }
    return index;
}
