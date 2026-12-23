/* See COPYING.txt for license details. */

/* Renault V1 ARF codec adapted from KAT/Flipper-ARF (BSD-3-Clause/GPL-3.0). */

#include "subghz_renault_v1_arf.h"
#include <string.h>

#define ARF_FRAME_BITS 82u
#define ARF_KEY2_MASK 0x3FFFFu

static bool valid_preamble(uint8_t bits)
{
    return bits == 12u || bits == 16u || bits == 18u || bits == 20u;
}

static bool generic_button(uint8_t button)
{
    return (button >= 0x04u && button <= 0x0Bu) ||
           (button >= 0x44u && button <= 0x4Bu) ||
           (button >= 0xC4u && button <= 0xCBu);
}

static bool type_button(uint8_t tag, uint8_t button)
{
    if (tag == 0x04u)
        return button >= 0x04u && button <= 0x0Bu;
    if (tag == 0x0Cu || tag == 0x3Fu)
        return button >= 0xC4u && button <= 0xCBu;
    if (tag == 0x1Au || tag == 0x3Bu)
        return button >= 0x44u && button <= 0x4Bu;
    return false;
}

static uint8_t default_preamble(uint8_t tag, bool dynamic)
{
    if (dynamic)
        return 0;
    if (tag == 0x04u)
        return 16;
    if (tag == 0x0Cu)
        return 18;
    if (tag == 0x1Au)
        return 12;
    return 20;
}

static uint8_t checksum(uint64_t data, uint32_t key2)
{
    uint8_t value = 0;
    for (uint8_t i = 0; i < 8u; i++)
        value ^= data >> (56u - 8u * i);
    return value ^ ((key2 >> 10) & 0xFFu) ^ ((key2 >> 2) & 0xFFu);
}

bool subghz_renault_v1_arf_classify(uint64_t data, uint32_t key2,
                                    SubGhzRenaultV1ArfSignal *signal)
{
    key2 &= ARF_KEY2_MASK;
    const uint32_t serial = data >> 40;
    const uint8_t button = data >> 32;
    const uint8_t check = checksum(data, key2);
    const uint8_t tag = check & 0x3Fu;
    const uint8_t high2 = ((check >> 6) & 3u) ^ (key2 & 3u);
    bool dynamic = false;
    if (tag == 0x04u || tag == 0x0Cu || tag == 0x1Au || tag == 0x3Bu || tag == 0x3Fu) {
        const uint8_t wanted_high = tag == 0x1Au ? 3u : 0u;
        if (high2 == wanted_high && type_button(tag, button))
            goto classified;
    }
    if (tag == 0x13u || !generic_button(button) || serial == 0u ||
        (high2 != 0u && high2 != 3u))
        return false;
    dynamic = true;
classified:
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->key2 = key2;
    signal->serial = serial;
    signal->button = button;
    signal->counter = (data >> 24) & 0xFFu;
    signal->tag = tag;
    signal->dynamic = dynamic;
    return true;
}

void subghz_renault_v1_arf_init(SubGhzRenaultV1ArfDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
    decoder->manchester_state = 1;
}

void subghz_renault_v1_arf_reset(SubGhzRenaultV1ArfDecoder *decoder)
{
    decoder->bit_count = 0;
    decoder->step = 0;
    decoder->manchester_state = 1;
    decoder->last_key2 = 0;
    decoder->pending = false;
}

static void start_burst(SubGhzRenaultV1ArfDecoder *decoder)
{
    decoder->step = 1;
    decoder->bit_count = 0;
    decoder->manchester_state = 1;
}

static bool confirm(SubGhzRenaultV1ArfDecoder *decoder,
                    const SubGhzRenaultV1ArfSignal *signal)
{
    if (!signal->dynamic) {
        decoder->pending = false;
        return true;
    }
    if (decoder->pending && decoder->pending_data == signal->data &&
        decoder->pending_key2 == signal->key2 &&
        decoder->pending_preamble == signal->preamble &&
        decoder->pending_tag == signal->tag) {
        decoder->pending = false;
        return true;
    }
    decoder->pending = true;
    decoder->pending_data = signal->data;
    decoder->pending_key2 = signal->key2;
    decoder->pending_preamble = signal->preamble;
    decoder->pending_tag = signal->tag;
    return false;
}

static bool decode_candidate(SubGhzRenaultV1ArfDecoder *decoder,
                             SubGhzRenaultV1ArfSignal *signal)
{
    if (decoder->bit_count < ARF_FRAME_BITS)
        return false;
    const uint8_t offset = decoder->bit_count - ARF_FRAME_BITS;
    if (!valid_preamble(offset)) {
        decoder->pending = false;
        decoder->last_bit_count = 0;
        return false;
    }
    uint64_t data = 0;
    uint32_t key2 = 0;
    for (uint8_t i = 0; i < 64u; i++)
        data = (data << 1) | decoder->bits[offset + i];
    for (uint8_t i = 64u; i < 82u; i++)
        key2 = (key2 << 1) | decoder->bits[offset + i];
    SubGhzRenaultV1ArfSignal candidate;
    if (!subghz_renault_v1_arf_classify(data, key2, &candidate)) {
        decoder->pending = false;
        decoder->last_bit_count = 0;
        return false;
    }
    candidate.preamble = offset;
    if (!candidate.dynamic && offset != default_preamble(candidate.tag, false)) {
        decoder->pending = false;
        decoder->last_bit_count = 0;
        return false;
    }
    if (!confirm(decoder, &candidate)) {
        decoder->bit_count = 0;
        return false;
    }
    decoder->bit_count = 0;
    if (decoder->last_bit_count != 0u && decoder->last_data == candidate.data &&
        decoder->last_key2 == candidate.key2)
        return false;
    decoder->last_data = candidate.data;
    decoder->last_key2 = candidate.key2;
    decoder->last_bit_count = ARF_FRAME_BITS;
    *signal = candidate;
    return true;
}

static int8_t event_class(uint32_t duration, bool level)
{
    if (duration < 53u || duration > 319u)
        return -1;
    const bool long_pulse = duration > 180u;
    return long_pulse ? (level ? 4 : 6) : (level ? 0 : 2);
}

bool subghz_renault_v1_arf_feed(SubGhzRenaultV1ArfDecoder *decoder, bool level,
                                uint32_t duration, SubGhzRenaultV1ArfSignal *signal)
{
    if (decoder->step == 0u) {
        if (level && duration >= 800u)
            start_burst(decoder);
        return false;
    }
    if (!level && decoder->bit_count >= 96u && duration >= 1200u && duration <= 2000u) {
        const bool found = decode_candidate(decoder, signal);
        decoder->step = 0;
        return found;
    }
    if (duration >= 5000u) {
        const bool found = decode_candidate(decoder, signal);
        decoder->step = 0;
        if (level)
            start_burst(decoder);
        return found;
    }
    if (decoder->bit_count > 109u) {
        const bool found = decode_candidate(decoder, signal);
        decoder->step = 0;
        return found;
    }
    const int8_t event = event_class(duration, level);
    if (event < 0) {
        const bool found = decode_candidate(decoder, signal);
        if (level && duration >= 800u)
            start_burst(decoder);
        else
            decoder->step = 0;
        return found;
    }
    static const uint8_t state_table[4] = {0x01, 0x91, 0x9B, 0xFB};
    const uint8_t state = decoder->manchester_state & 3u;
    const uint8_t next = (state_table[state] >> event) & 3u;
    if (next == state)
        return false;
    decoder->manchester_state = next;
    if (next == 1u || next == 2u)
        decoder->bits[decoder->bit_count++] = next == 1u;
    return false;
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t count;
    uint32_t capacity;
    uint32_t high;
    uint32_t last_duration;
    uint16_t levels;
    bool last_level;
    bool last_valid;
    bool failed;
} RenaultArfWriter;

static void flush_level(RenaultArfWriter *writer)
{
    if (!writer->last_valid)
        return;
    if (writer->last_level) {
        if (writer->high)
            writer->failed = true;
        writer->high = writer->last_duration;
    } else if (writer->high) {
        if (writer->out && writer->count < writer->capacity) {
            writer->out[writer->count].high_us = writer->high;
            writer->out[writer->count].low_us = writer->last_duration;
        }
        writer->count++;
        writer->high = 0;
    }
    writer->last_valid = false;
}

static void write_level(RenaultArfWriter *writer, bool level, uint32_t duration)
{
    if (writer->last_valid && writer->last_level == level) {
        writer->last_duration += duration;
        return;
    }
    flush_level(writer);
    writer->levels++;
    writer->last_valid = true;
    writer->last_level = level;
    writer->last_duration = duration;
}

static void write_bit(RenaultArfWriter *writer, uint8_t *state, uint32_t te, bool bit)
{
    if (*state == 1u) {
        if (bit) {
            write_level(writer, false, te);
            write_level(writer, true, te);
        } else {
            *state = 2;
            write_level(writer, false, te * 2u);
        }
    } else if (bit) {
        *state = 1;
        write_level(writer, true, te * 2u);
    } else {
        write_level(writer, true, te);
        write_level(writer, false, te);
    }
}

static bool frame_bit(uint64_t data, uint32_t key2, uint8_t index)
{
    return index < 64u ? ((data >> (63u - index)) & 1u) != 0u
                       : ((key2 >> (81u - index)) & 1u) != 0u;
}

static void append_upload(RenaultArfWriter *writer, uint64_t data,
                          uint32_t key2, uint8_t preamble)
{
    const uint32_t te = preamble == 12u ? 140u : 125u;
    for (uint8_t burst = 0; burst < 3u; burst++) {
        write_level(writer, true, 1000);
        uint8_t state = 1;
        for (uint8_t i = 0; i < preamble; i++)
            write_bit(writer, &state, te, true);
        for (uint8_t i = 0; i < 82u; i++)
            write_bit(writer, &state, te, frame_bit(data, key2, i));
        if (state == 2u)
            write_level(writer, true, te);
        write_level(writer, false, 1500);
    }
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs,
                                uint8_t repetitions)
{
    if (!params || params->bit_count != 82u || !params->key2_present || repetitions != 1u)
        return 0;
    SubGhzRenaultV1ArfSignal signal;
    const uint32_t key2 = params->key2 & ARF_KEY2_MASK;
    if (!subghz_renault_v1_arf_classify(params->key_value, key2, &signal))
        return 0;
    uint8_t preamble = params->variant;
    if (!valid_preamble(preamble))
        preamble = (params->key2 >> 24) & 0xFFu;
    if (!valid_preamble(preamble))
        preamble = default_preamble(signal.tag, signal.dynamic);
    if (!valid_preamble(preamble))
        return 0;
    RenaultArfWriter writer = {.out = out, .capacity = max_pairs};
    for (uint8_t repeat = 0; repeat < 10u; repeat++) {
        const uint16_t levels = writer.levels;
        append_upload(&writer, params->key_value, key2, preamble);
        if ((uint16_t)(writer.levels - levels) > 600u)
            return 0;
    }
    flush_level(&writer);
    if (writer.failed || writer.high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_renault_v1_arf_required_pairs(const SubGhzKeyParams *params,
                                              uint8_t repetitions)
{
    return encode_internal(params, NULL, 0, repetitions);
}

uint32_t subghz_renault_v1_arf_encode(const SubGhzKeyParams *params,
                                      SubGhzRawPair *out, uint32_t max_pairs,
                                      uint8_t repetitions)
{
    if (!out)
        return 0;
    return encode_internal(params, out, max_pairs, repetitions);
}
