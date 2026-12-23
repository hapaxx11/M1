/* See COPYING.txt for license details. */

/* JLR V2 codec adapted from KAT's capture-validated research (BSD-3-Clause). */

#include "subghz_jlr_v2.h"
#include <string.h>

#define JLR_V2_HALF_US          63u
#define JLR_V2_TOLERANCE_US     30u
#define JLR_V2_PREAMBLE_PAIRS   370u
#define JLR_V2_PREAMBLE_US      126u
#define JLR_V2_SYNC_US          2040u
#define JLR_V2_GAP_US           2000u
#define JLR_V2_MAX_SEND_PAIRS   (2u * JLR_V2_PREAMBLE_PAIRS + \
                                 2u * JLR_V2_FRAME_BITS + 4u)
#define JLR_V2_HEADER_OPEN      0xD374540E27ULL
#define JLR_V2_HEADER_LOCKED    0xD32CF40E24ULL

static uint16_t jlr_v2_crc16(const uint8_t *data, uint8_t length)
{
    uint16_t crc = 0;
    for (uint8_t i = 0; i < length; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
    }
    return crc;
}

bool m1_jlr_v2_parse_frame(const uint8_t raw[JLR_V2_FRAME_BYTES],
                           SubGhzJlrV2Signal *signal)
{
    if (!raw || !signal)
        return false;
    const bool open = raw[0] == 0xD3u && raw[1] == 0x74u && raw[2] == 0x54u &&
                      raw[3] == 0x0Eu && raw[4] == JLR_V2_TYPE_OPEN;
    const bool locked = raw[0] == 0xD3u && raw[1] == 0x2Cu && raw[2] == 0xF4u &&
                        raw[3] == 0x0Eu && raw[4] == JLR_V2_TYPE_LOCKED;
    if (!open && !locked)
        return false;
    const uint16_t received = ((uint16_t)raw[16] << 8) | raw[17];
    if (jlr_v2_crc16(&raw[4], 12) != received)
        return false;

    memset(signal, 0, sizeof(*signal));
    for (uint8_t i = 8; i < 16u; i++)
        signal->data = (signal->data << 8) | raw[i];
    signal->key2 = ((uint64_t)raw[4] << 40) | ((uint64_t)raw[5] << 32) |
                   ((uint64_t)raw[6] << 24) | ((uint64_t)raw[7] << 16) |
                   received;
    signal->encrypted = locked;
    if (locked) {
        signal->serial = ((uint32_t)raw[6] << 8) | raw[7];
        return true;
    }

    signal->serial = ((uint32_t)raw[12] << 24) | ((uint32_t)raw[13] << 16) |
                     ((uint32_t)raw[14] << 8) | raw[15];
    signal->button = raw[8] ^ raw[12];
    signal->button_present = true;
    signal->counter = (uint16_t)(((uint16_t)(raw[10] ^ raw[14]) << 8) |
                                 (raw[11] ^ raw[15])) >> 1;
    signal->counter_present = true;
    return true;
}

static uint8_t jlr_v2_units(uint16_t duration)
{
    const uint16_t difference = duration > JLR_V2_HALF_US
                                    ? duration - JLR_V2_HALF_US
                                    : JLR_V2_HALF_US - duration;
    if (difference <= JLR_V2_TOLERANCE_US)
        return 1;
    const uint16_t long_duration = 2u * JLR_V2_HALF_US;
    const uint16_t long_difference = duration > long_duration
                                         ? duration - long_duration
                                         : long_duration - duration;
    return long_difference <= JLR_V2_TOLERANCE_US ? 2u : 0u;
}

typedef struct {
    const uint16_t *pulses;
    uint16_t index;
    uint16_t end;
    uint8_t remaining;
    bool lead;
    bool closing;
    bool closing_pending;
    bool level;
} JlrV2HalfReader;

static void jlr_v2_reader_init(JlrV2HalfReader *reader, const uint16_t *pulses,
                               uint16_t start, uint16_t end,
                               bool closing, bool closing_pending)
{
    memset(reader, 0, sizeof(*reader));
    reader->pulses = pulses;
    reader->index = start;
    reader->end = end;
    reader->lead = true;
    reader->closing = closing;
    reader->closing_pending = closing_pending;
}

static bool jlr_v2_half_next(JlrV2HalfReader *reader, bool *level)
{
    if (reader->lead) {
        reader->lead = false;
        reader->level = (reader->index & 1u) != 0u;
        *level = reader->level;
        return true;
    }
    if (reader->remaining == 0u && reader->index < reader->end) {
        reader->remaining = jlr_v2_units(reader->pulses[reader->index]);
        reader->level = (reader->index & 1u) == 0u;
        reader->index++;
    }
    if (reader->remaining > 0u) {
        reader->remaining--;
        *level = reader->level;
        return true;
    }
    if (reader->closing_pending) {
        reader->closing_pending = false;
        *level = reader->closing;
        return true;
    }
    return false;
}

static bool jlr_v2_process_segment(const uint16_t *pulses, uint16_t start,
                                   uint16_t end, bool closing,
                                   bool closing_pending, uint8_t phase,
                                   bool inverted, SubGhzJlrV2Signal *signal)
{
    JlrV2HalfReader reader;
    jlr_v2_reader_init(&reader, pulses, start, end, closing, closing_pending);
    bool first;
    for (uint8_t i = 0; i < phase && jlr_v2_half_next(&reader, &first); i++) {}

    uint64_t header = 0;
    uint8_t header_bits = 0;
    uint8_t raw[JLR_V2_FRAME_BYTES] = {0};
    uint8_t byte_index = 0;
    uint8_t byte_bits = 0;
    bool collecting = false;
    while (jlr_v2_half_next(&reader, &first)) {
        bool second;
        if (!jlr_v2_half_next(&reader, &second))
            break;
        if (first == second) {
            collecting = false;
            header_bits = 0;
            continue;
        }
        const bool bit = first != inverted;
        if (collecting) {
            raw[byte_index] = (uint8_t)((raw[byte_index] << 1) | bit);
            if (++byte_bits == 8u) {
                byte_bits = 0;
                byte_index++;
            }
            if (byte_index == JLR_V2_FRAME_BYTES) {
                if (m1_jlr_v2_parse_frame(raw, signal))
                    return true;
                collecting = false;
                header_bits = 0;
            }
            continue;
        }

        header = ((header << 1) | bit) & 0xFFFFFFFFFFULL;
        if (header_bits < 40u)
            header_bits++;
        if (header_bits != 40u)
            continue;
        if (header == JLR_V2_HEADER_OPEN || header == JLR_V2_HEADER_LOCKED) {
            memset(raw, 0, sizeof(raw));
            for (uint8_t i = 0; i < 5u; i++)
                raw[i] = (uint8_t)(header >> (32u - i * 8u));
            byte_index = 5;
            byte_bits = 0;
            collecting = true;
        }
    }
    return false;
}

bool m1_jlr_v2_decode_pulses(const uint16_t *pulses, uint16_t pulse_count,
                             SubGhzJlrV2Signal *signal)
{
    if (!pulses || !signal)
        return false;
    uint16_t start = 0;
    for (uint16_t i = 0; i <= pulse_count; i++) {
        const bool ended = i == pulse_count || jlr_v2_units(pulses[i]) == 0u;
        if (!ended)
            continue;
        if (i > start) {
            const bool closing = i < pulse_count && (i & 1u) == 0u;
            for (uint8_t phase = 0; phase < 2u; phase++) {
                for (uint8_t inverted = 0; inverted < 2u; inverted++) {
                    if (jlr_v2_process_segment(pulses, start, i, closing,
                                               i < pulse_count, phase,
                                               inverted != 0u, signal))
                        return true;
                }
            }
        }
        start = i + 1u;
    }
    return false;
}

static void jlr_v2_assemble(uint8_t raw[JLR_V2_FRAME_BYTES], uint32_t id,
                            uint8_t flags, uint8_t aux, uint8_t button,
                            uint16_t counter)
{
    memset(raw, 0, JLR_V2_FRAME_BYTES);
    raw[0] = 0xD3u;
    raw[1] = 0x74u;
    raw[2] = 0x54u;
    raw[3] = 0x0Eu;
    raw[4] = JLR_V2_TYPE_OPEN;
    raw[5] = flags;
    const uint8_t id_bytes[4] = {
        (uint8_t)(id >> 24), (uint8_t)(id >> 16),
        (uint8_t)(id >> 8), (uint8_t)id,
    };
    raw[6] = id_bytes[0] ^ id_bytes[2];
    raw[7] = id_bytes[1] ^ id_bytes[3];
    raw[8] = button ^ id_bytes[0];
    raw[9] = aux;
    raw[10] = (uint8_t)(counter >> 8) ^ id_bytes[2];
    raw[11] = (uint8_t)counter ^ id_bytes[3];
    memcpy(&raw[12], id_bytes, sizeof(id_bytes));
    const uint16_t crc = jlr_v2_crc16(&raw[4], 12);
    raw[16] = (uint8_t)(crc >> 8);
    raw[17] = (uint8_t)crc;
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t capacity;
    uint32_t high;
    uint32_t low;
    bool open;
    bool level;
    bool failed;
} JlrV2PairBuilder;

static void jlr_v2_pair_close(JlrV2PairBuilder *builder, uint32_t *index)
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

static void jlr_v2_emit(JlrV2PairBuilder *builder, uint32_t *index,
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
        jlr_v2_pair_close(builder, index);
        builder->open = true;
        builder->level = true;
        builder->high = duration;
        builder->low = 0;
    } else {
        builder->level = false;
        builder->low = duration;
    }
}

static void jlr_v2_emit_send(JlrV2PairBuilder *builder, uint32_t *index,
                             const uint8_t raw[JLR_V2_FRAME_BYTES])
{
    for (uint16_t i = 0; i < JLR_V2_PREAMBLE_PAIRS; i++) {
        jlr_v2_emit(builder, index, true, JLR_V2_PREAMBLE_US);
        jlr_v2_emit(builder, index, false, JLR_V2_PREAMBLE_US);
    }
    jlr_v2_emit(builder, index, true, JLR_V2_SYNC_US);
    jlr_v2_emit(builder, index, false, JLR_V2_HALF_US);
    for (uint16_t bit = 0; bit < JLR_V2_FRAME_BITS; bit++) {
        const bool value = ((raw[bit >> 3] >> (7u - (bit & 7u))) & 1u) != 0;
        jlr_v2_emit(builder, index, value, JLR_V2_HALF_US);
        jlr_v2_emit(builder, index, !value, JLR_V2_HALF_US);
    }
    jlr_v2_emit(builder, index, false, JLR_V2_GAP_US);
}

static bool jlr_v2_locked_frame(const SubGhzKeyParams *params,
                                uint8_t raw[JLR_V2_FRAME_BYTES])
{
    if (!params->key2_present)
        return false;
    memset(raw, 0, JLR_V2_FRAME_BYTES);
    raw[0] = 0xD3u;
    raw[1] = 0x2Cu;
    raw[2] = 0xF4u;
    raw[3] = 0x0Eu;
    for (uint8_t i = 0; i < 4u; i++)
        raw[4u + i] = params->key2 >> (40u - 8u * i);
    for (uint8_t i = 0; i < 8u; i++)
        raw[8u + i] = params->key_value >> (56u - 8u * i);
    raw[16] = params->key2 >> 8;
    raw[17] = params->key2;
    SubGhzJlrV2Signal signal;
    return m1_jlr_v2_parse_frame(raw, &signal) && signal.encrypted;
}

uint32_t subghz_jlr_v2_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions)
{
    if (!params || repetitions == 0u || params->bit_count != JLR_V2_FRAME_BITS)
        return 0;
    if (params->extra[0] == JLR_V2_TYPE_LOCKED) {
        uint8_t raw[JLR_V2_FRAME_BYTES];
        if (!jlr_v2_locked_frame(params, raw))
            return 0;
    } else if (params->extra[0] != JLR_V2_TYPE_OPEN) {
        return 0;
    }
    return 2u * JLR_V2_MAX_SEND_PAIRS * repetitions;
}

uint32_t subghz_jlr_v2_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                              uint32_t max_pairs, uint8_t repetitions)
{
    const uint32_t required = subghz_jlr_v2_required_pairs(params, repetitions);
    if (!params || !out || required == 0u || required > max_pairs)
        return 0;

    if (params->extra[0] == JLR_V2_TYPE_LOCKED) {
        uint8_t raw[JLR_V2_FRAME_BYTES];
        if (!jlr_v2_locked_frame(params, raw))
            return 0;
        JlrV2PairBuilder builder = { .out = out, .capacity = max_pairs };
        uint32_t index = 0;
        for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
            for (uint8_t send = 0; send < 2u; send++)
                jlr_v2_emit_send(&builder, &index, raw);
        }
        jlr_v2_pair_close(&builder, &index);
        return builder.failed ? 0 : index;
    }

    const uint32_t id = (uint32_t)params->key_value;
    const uint8_t id0 = (uint8_t)(id >> 24);
    const uint8_t captured_button = (uint8_t)(params->key_value >> 56) ^ id0;
    const uint8_t button = params->btn ? (uint8_t)params->btn : captured_button;
    if (button == 0u)
        return 0;
    const uint8_t aux = (uint8_t)(params->key_value >> 48);
    const uint16_t captured_counter = (uint16_t)(
        ((((uint16_t)((params->key_value >> 40) & 0xFFu) ^
           (uint8_t)(id >> 8)) << 8) |
         ((uint16_t)((params->key_value >> 32) & 0xFFu) ^
          (uint8_t)id)) >> 1);
    const uint16_t current = params->cnt_present ? (uint16_t)params->cnt
                                                 : captured_counter;
    const uint16_t counter = (uint16_t)((current + 1u) << 1);

    JlrV2PairBuilder builder = { .out = out, .capacity = max_pairs };
    uint32_t index = 0;
    for (uint8_t repetition = 0; repetition < repetitions; repetition++) {
        for (uint8_t send = 0; send < 2u; send++) {
            uint8_t raw[JLR_V2_FRAME_BYTES];
            jlr_v2_assemble(raw, id, send == 0u ? 0x40u : 0x48u,
                            aux, button, counter);
            jlr_v2_emit_send(&builder, &index, raw);
        }
    }
    jlr_v2_pair_close(&builder, &index);
    return builder.failed ? 0 : index;
}
