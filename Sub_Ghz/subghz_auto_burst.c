/* See COPYING.txt for license details. */

/* Renault 1-Button and Isuzu Static adapted from KAT (BSD-3-Clause). */

#include "subghz_auto_burst.h"
#include "subghz_manchester_row.h"
#include <string.h>

#define RENAULT_TE 473u
#define RENAULT_TOL 120u
#define RENAULT_BITS 72u
#define ISUZU_TE 523u
#define ISUZU_TOL 120u
#define ISUZU_BITS 64u
#define ISUZU_COPY_US 200000u

static bool read_bits(const SubGhzBurstReader *reader, uint8_t phase,
                      uint16_t start, uint8_t count, uint64_t *value)
{
    uint64_t out = 0;
    for (uint8_t i = 0; i < count; i++) {
        bool bit;
        if (!subghz_burst_bit(reader, phase, start + i, &bit))
            return false;
        out = (out << 1) | bit;
    }
    *value = out;
    return true;
}

static uint16_t run_before(const SubGhzBurstReader *reader, uint8_t phase,
                           uint16_t start, bool value)
{
    uint16_t count = 0;
    while (start > count) {
        bool bit;
        if (!subghz_burst_bit(reader, phase, start - count - 1u, &bit) || bit != value)
            break;
        count++;
    }
    return count;
}

void renault_one_button_init(RenaultOneButtonDecoder *decoder)
{
    subghz_burst_init(&decoder->reader, RENAULT_TE, RENAULT_TOL,
                      decoder->storage, SUBGHZ_BURST_CAP);
}

void renault_one_button_reset(RenaultOneButtonDecoder *decoder)
{
    subghz_burst_reset(&decoder->reader);
}

static bool renault_read(RenaultOneButtonDecoder *decoder,
                         SubGhzAutoBurstSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
        if (bits < RENAULT_BITS + 1u)
            continue;
        const uint16_t start = bits - RENAULT_BITS - 1u;
        bool closing;
        if (!subghz_burst_bit(&decoder->reader, phase, start + RENAULT_BITS, &closing) ||
            !closing || run_before(&decoder->reader, phase, start, false) < 2u)
            continue;
        uint64_t data;
        uint64_t check;
        if (!read_bits(&decoder->reader, phase, start, 64, &data) ||
            !read_bits(&decoder->reader, phase, start + 64u, 8, &check))
            continue;
        uint8_t xor = (uint8_t)check;
        for (uint8_t i = 0; i < 8u; i++)
            xor ^= (uint8_t)(data >> (56u - 8u * i));
        const uint32_t serial = (data >> 36) & 0xFFFFFFu;
        if (xor != 0u || (data >> 60) != 3u || serial == 0u)
            continue;
        memset(signal, 0, sizeof(*signal));
        signal->data = data;
        signal->key2 = check;
        signal->serial = serial;
        signal->bit_count = RENAULT_BITS;
        return true;
    }
    return false;
}

bool renault_one_button_feed(RenaultOneButtonDecoder *decoder, bool level,
                             uint32_t duration, SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) &&
           renault_read(decoder, signal);
}

bool renault_one_button_flush(RenaultOneButtonDecoder *decoder,
                              SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_flush(&decoder->reader) && renault_read(decoder, signal);
}

void isuzu_static_init(IsuzuStaticDecoder *decoder)
{
    subghz_burst_init(&decoder->reader, ISUZU_TE, ISUZU_TOL,
                      decoder->storage, SUBGHZ_BURST_CAP);
    decoder->clock = 0;
    decoder->last_valid = false;
}

void isuzu_static_reset(IsuzuStaticDecoder *decoder)
{
    isuzu_static_init(decoder);
}

static bool isuzu_read(IsuzuStaticDecoder *decoder, uint64_t *data)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
        const uint16_t spare = decoder->reader.count > phase + 2u * (ISUZU_BITS + 2u)
            ? decoder->reader.count - phase - 2u * (ISUZU_BITS + 2u) : 0u;
        if (bits != ISUZU_BITS + 2u || spare > 1u)
            continue;
        uint64_t tail;
        if (!read_bits(&decoder->reader, phase, 0, ISUZU_BITS, data) ||
            !read_bits(&decoder->reader, phase, ISUZU_BITS, 2, &tail) || tail != 3u)
            continue;
        return true;
    }
    return false;
}

bool isuzu_static_feed(IsuzuStaticDecoder *decoder, bool level,
                       uint32_t duration, SubGhzAutoBurstSignal *signal)
{
    const bool ended = subghz_burst_feed(&decoder->reader, level, duration);
    bool found = false;
    uint64_t data = 0;
    if (ended && isuzu_read(decoder, &data)) {
        found = decoder->last_valid && decoder->last_data == data &&
                decoder->clock - decoder->last_time < ISUZU_COPY_US;
        decoder->last_data = data;
        decoder->last_time = decoder->clock;
        decoder->last_valid = true;
        if (found) {
            memset(signal, 0, sizeof(*signal));
            signal->data = data;
            signal->bit_count = ISUZU_BITS;
            signal->button = (data >> 28) & 0x0Fu;
        }
    }
    decoder->clock += duration;
    return found;
}

#define KIA_MOBIS_TE 195u
#define KIA_DENSO_TE 175u
#define KIA_FORTE_TE 490u
#define KIA_FORTE_COPY_US 300000u

static bool read_bits_ex(const SubGhzBurstReader *reader, uint8_t phase,
                         bool inverted, uint16_t start, uint8_t count,
                         uint64_t *value)
{
    uint64_t out = 0;
    for (uint8_t i = 0; i < count; i++) {
        bool bit;
        if (!subghz_burst_bit_inverted(reader, phase, inverted, start + i, &bit))
            return false;
        out = (out << 1) | bit;
    }
    *value = out;
    return true;
}

static bool read_bytes(const SubGhzBurstReader *reader, uint8_t phase,
                       bool inverted, uint16_t start, uint8_t *out,
                       uint8_t bytes)
{
    for (uint8_t i = 0; i < bytes; i++) {
        uint64_t value;
        if (!read_bits_ex(reader, phase, inverted, start + 8u * i, 8, &value))
            return false;
        out[i] = value;
    }
    return true;
}

static bool match_value(const SubGhzBurstReader *reader, uint8_t phase,
                        bool inverted, uint16_t start, uint64_t value,
                        uint8_t count)
{
    for (uint8_t i = 0; i < count; i++) {
        bool bit;
        if (!subghz_burst_bit_inverted(reader, phase, inverted, start + i, &bit) ||
            bit != (((value >> (count - 1u - i)) & 1u) != 0u))
            return false;
    }
    return true;
}

static uint16_t run_before_ex(const SubGhzBurstReader *reader, uint8_t phase,
                              bool inverted, uint16_t start, bool value)
{
    uint16_t count = 0;
    while (start > count) {
        bool bit;
        if (!subghz_burst_bit_inverted(reader, phase, inverted,
                                       start - count - 1u, &bit) || bit != value)
            break;
        count++;
    }
    return count;
}

void kia_mobis_init(KiaMobisDecoder *decoder)
{
    subghz_burst_init(&decoder->reader, KIA_MOBIS_TE, 60,
                      decoder->storage, SUBGHZ_BURST_CAP);
}

static bool kia_mobis_read(KiaMobisDecoder *decoder,
                           SubGhzAutoBurstSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        for (uint8_t inverted = 0; inverted < 2u; inverted++) {
            const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
            if (bits < 88u)
                continue;
            for (uint16_t at = bits - 88u;; at--) {
                const uint16_t end = at + 88u;
                const uint16_t spare = decoder->reader.count > phase + 2u * end
                    ? decoder->reader.count - phase - 2u * end : 0u;
                if (spare > 8u)
                    break;
                if (match_value(&decoder->reader, phase, inverted, at, 0x6AC2, 16) &&
                    run_before_ex(&decoder->reader, phase, inverted, at, true) >= 6u) {
                    uint64_t key2;
                    if (!read_bits_ex(&decoder->reader, phase, inverted,
                                      at + 16u, 8, &key2))
                        return false;
                    memset(signal, 0, sizeof(*signal));
                    uint64_t field;
                    read_bits_ex(&decoder->reader, phase, inverted,
                                 at + 16u, 28, &field);
                    signal->counter = field & 0xFFFFu;
                    read_bits_ex(&decoder->reader, phase, inverted,
                                 at + 24u, 64, &signal->data);
                    read_bits_ex(&decoder->reader, phase, inverted,
                                 at + 44u, 4, &field);
                    signal->button = field;
                    signal->key2 = key2;
                    signal->bit_count = 72;
                    return true;
                }
                if (at == 0u)
                    break;
            }
        }
    }
    return false;
}

bool kia_mobis_feed(KiaMobisDecoder *decoder, bool level, uint32_t duration,
                    SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) &&
           kia_mobis_read(decoder, signal);
}

void kia_denso_init(KiaDensoDecoder *decoder)
{
    subghz_burst_init(&decoder->reader, KIA_DENSO_TE, 55,
                      decoder->storage, 1280);
}

static bool kia_denso_read(KiaDensoDecoder *decoder,
                           SubGhzAutoBurstSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        for (uint8_t inverted = 0; inverted < 2u; inverted++) {
            const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
            if (bits < 224u)
                continue;
            for (uint16_t at = 0; at + 224u <= bits; at++) {
                if (!match_value(&decoder->reader, phase, inverted, at,
                                 0xFF935, 20) ||
                    !match_value(&decoder->reader, phase, inverted,
                                 at + 112u, 0xFF935, 20))
                    continue;
                uint8_t a[14];
                uint8_t b[14];
                if (!read_bytes(&decoder->reader, phase, inverted, at, a, 14) ||
                    !read_bytes(&decoder->reader, phase, inverted, at + 112u, b, 14) ||
                    memcmp(a, b, sizeof(a)) != 0)
                    continue;
                memset(signal, 0, sizeof(*signal));
                uint64_t serial;
                read_bits_ex(&decoder->reader, phase, inverted,
                             at + 20u, 28, &serial);
                signal->serial = serial;
                read_bits_ex(&decoder->reader, phase, inverted,
                             at, 48, &signal->key2);
                read_bits_ex(&decoder->reader, phase, inverted,
                             at + 48u, 64, &signal->data);
                signal->bit_count = 112;
                return true;
            }
        }
    }
    return false;
}

bool kia_denso_feed(KiaDensoDecoder *decoder, bool level, uint32_t duration,
                    SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) &&
           kia_denso_read(decoder, signal);
}

void kia_forte_init(KiaForteDecoder *decoder)
{
    subghz_burst_init(&decoder->reader, KIA_FORTE_TE, 150,
                      decoder->storage, SUBGHZ_BURST_CAP);
    decoder->clock = 0;
    decoder->last_valid = false;
}

static bool kia_forte_read(KiaForteDecoder *decoder, uint8_t frame[11])
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        for (uint8_t inverted = 0; inverted < 2u; inverted++) {
            const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
            uint16_t one = 0;
            bool bit = false;
            while (one < bits) {
                if (!subghz_burst_bit_inverted(&decoder->reader, phase,
                                               inverted, one, &bit) || bit)
                    break;
                one++;
            }
            if (one >= bits || one < 7u || !bit)
                continue;
            const uint16_t at = one - 7u;
            const uint16_t end = at + 88u;
            const uint16_t spare = decoder->reader.count > phase + 2u * end
                ? decoder->reader.count - phase - 2u * end : 0u;
            if (spare <= 8u && read_bytes(&decoder->reader, phase, inverted,
                                          at, frame, 11))
                return true;
        }
    }
    return false;
}

bool kia_forte_feed(KiaForteDecoder *decoder, bool level, uint32_t duration,
                    SubGhzAutoBurstSignal *signal)
{
    const bool ended = subghz_burst_feed(&decoder->reader, level, duration);
    bool found = false;
    uint8_t frame[11];
    if (ended && kia_forte_read(decoder, frame)) {
        found = decoder->last_valid &&
                memcmp(decoder->last_frame, frame, sizeof(frame)) == 0 &&
                decoder->clock - decoder->last_time < KIA_FORTE_COPY_US;
        memcpy(decoder->last_frame, frame, sizeof(frame));
        decoder->last_time = decoder->clock;
        decoder->last_valid = true;
        if (found) {
            memset(signal, 0, sizeof(*signal));
            signal->serial = ((uint32_t)frame[2] << 16) |
                             ((uint32_t)frame[3] << 8) | frame[4];
            signal->button = frame[1];
            signal->key2 = ((uint64_t)frame[0] << 16) |
                           ((uint64_t)frame[1] << 8) | frame[2];
            for (uint8_t i = 3; i < 11u; i++)
                signal->data = (signal->data << 8) | frame[i];
            signal->bit_count = 88;
        }
    }
    decoder->clock += duration;
    return found;
}

void gm_rfa_init(GmRfaDecoder *decoder)
{
    subghz_burst_init_skewed(&decoder->reader, 118, 2,
                             decoder->storage, 1024,
                             decoder->pulses, 512);
}

static bool gm_rfa_read(GmRfaDecoder *decoder, SubGhzAutoBurstSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
        if (bits < 104u)
            continue;
        for (uint16_t end = bits;; end--) {
            const uint16_t spare = decoder->reader.count > phase + 2u * end
                ? decoder->reader.count - phase - 2u * end : 0u;
            if (spare > 2u)
                break;
            const uint16_t at = end - 84u;
            if (match_value(&decoder->reader, phase, false, at, 0xD, 4) &&
                run_before(&decoder->reader, phase, at, false) >= 20u) {
                memset(signal, 0, sizeof(*signal));
                uint64_t serial;
                if (!read_bits_ex(&decoder->reader, phase, false,
                                  at + 4u, 16, &serial))
                    continue;
                signal->serial = serial;
                read_bits_ex(&decoder->reader, phase, false, at, 20, &signal->key2);
                read_bits_ex(&decoder->reader, phase, false,
                             at + 20u, 64, &signal->data);
                signal->bit_count = 84;
                return true;
            }
            if (end == 104u)
                break;
        }
    }
    return false;
}

bool gm_rfa_feed(GmRfaDecoder *decoder, bool level, uint32_t duration,
                 SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) &&
           gm_rfa_read(decoder, signal);
}

#define ISUZU_ROLLING_COPY_US 300000u

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint16_t tail;
    uint8_t button;
} IsuzuRollingFrame;

void isuzu_rolling_init(IsuzuRollingDecoder *decoder)
{
    subghz_burst_init_skewed(&decoder->reader, 406, 3,
                             decoder->storage, 1024,
                             decoder->pulses, 1024);
    decoder->clock = 0;
    decoder->last_valid = false;
}

static bool isuzu_cell(const uint8_t *halves, uint8_t index, bool *bit)
{
    if (index > 0u && halves[2u * index - 1u] == halves[2u * index])
        return false;
    *bit = halves[2u * index] != halves[2u * index + 1u];
    return true;
}

static bool isuzu_cell_number(const uint8_t *halves, uint8_t start,
                              uint8_t count, uint64_t *value)
{
    uint64_t out = 0;
    for (uint8_t i = 0; i < count; i++) {
        bool bit;
        if (!isuzu_cell(halves, start + i, &bit))
            return false;
        out = (out << 1) | bit;
    }
    *value = out;
    return true;
}

static bool isuzu_rolling_read(IsuzuRollingDecoder *decoder,
                               IsuzuRollingFrame *frame)
{
    const uint8_t *halves = decoder->reader.halves;
    for (uint8_t choice = 0; choice < 2u; choice++) {
        const uint16_t end = decoder->reader.count - choice;
        if (choice == 1u && decoder->reader.count == 0u)
            continue;
        if (end < 211u)
            continue;
        const uint16_t start = end - 211u;
        const bool paused = start == 1u ? !halves[0]
            : start >= 3u && !halves[start - 3u] &&
              !halves[start - 2u] && !halves[start - 1u];
        if (!paused || !halves[start] || !halves[end - 1u])
            continue;
        memset(frame, 0, sizeof(*frame));
        uint64_t value;
        if (!isuzu_cell_number(halves + start, 0, 64, &frame->data) ||
            !isuzu_cell_number(halves + start, 64, 28, &value))
            continue;
        frame->serial = value;
        if (!isuzu_cell_number(halves + start, 92, 4, &value))
            continue;
        frame->button = value;
        if (!isuzu_cell_number(halves + start, 96, 9, &value))
            continue;
        frame->tail = value;
        return true;
    }
    return false;
}

bool isuzu_rolling_feed(IsuzuRollingDecoder *decoder, bool level,
                        uint32_t duration, SubGhzAutoBurstSignal *signal)
{
    const bool ended = subghz_burst_feed(&decoder->reader, level, duration);
    bool found = false;
    IsuzuRollingFrame frame;
    if (ended && isuzu_rolling_read(decoder, &frame)) {
        found = decoder->last_valid && decoder->last_data == frame.data &&
                decoder->last_serial == frame.serial &&
                decoder->last_button == frame.button &&
                decoder->last_tail == frame.tail &&
                decoder->clock - decoder->last_time < ISUZU_ROLLING_COPY_US;
        decoder->last_data = frame.data;
        decoder->last_serial = frame.serial;
        decoder->last_button = frame.button;
        decoder->last_tail = frame.tail;
        decoder->last_time = decoder->clock;
        decoder->last_valid = true;
        if (found) {
            memset(signal, 0, sizeof(*signal));
            signal->data = frame.data;
            signal->serial = frame.serial;
            signal->button = frame.button;
            signal->key2 = frame.tail;
            signal->bit_count = 105;
        }
    }
    decoder->clock += duration;
    return found;
}

void chevrolet_v0_init(ChevroletV0Decoder *decoder)
{
    subghz_burst_init_skewed(&decoder->reader, 120, 2,
                             decoder->storage, 1024,
                             decoder->pulses, 1024);
}

static bool chevrolet_alternates(uint64_t data, uint32_t seed)
{
    uint8_t alike = 0;
    bool previous = (data >> 63) != 0u;
    for (uint8_t i = 1; i < 96u; i++) {
        const bool current = i < 64u ? ((data >> (63u - i)) & 1u) != 0u
                                     : ((seed >> (95u - i)) & 1u) != 0u;
        if (current == previous)
            alike++;
        previous = current;
    }
    return alike < 16u;
}

static bool chevrolet_read(ChevroletV0Decoder *decoder,
                           SubGhzAutoBurstSignal *signal)
{
    for (uint8_t phase = 0; phase < 2u; phase++) {
        const uint16_t bits = subghz_burst_bit_count(&decoder->reader, phase);
        if (bits < 131u)
            continue;
        for (uint16_t end = bits;; end--) {
            const uint16_t spare = decoder->reader.count > phase + 2u * end
                ? decoder->reader.count - phase - 2u * end : 0u;
            if (spare > 2u)
                break;
            const uint16_t at = end - 99u;
            if (!match_value(&decoder->reader, phase, true,
                             at - 32u, 0xAAAAAAABUL, 32))
                goto next;
            uint64_t data;
            uint64_t seed;
            uint64_t tail;
            if (!read_bits_ex(&decoder->reader, phase, true, at, 64, &data) ||
                !read_bits_ex(&decoder->reader, phase, true, at + 64u, 32, &seed) ||
                !read_bits_ex(&decoder->reader, phase, true, at + 96u, 3, &tail))
                return false;
            if (data == 0u || data == UINT64_MAX || chevrolet_alternates(data, seed))
                return false;
            memset(signal, 0, sizeof(*signal));
            signal->data = data;
            signal->key2 = seed;
            signal->serial = (data >> 40) & 0xFFFFFFu;
            signal->button = (data >> 36) & 0x0Fu;
            signal->bit_count = 96;
            return true;
        next:
            if (end == 131u)
                break;
        }
    }
    return false;
}

bool chevrolet_v0_feed(ChevroletV0Decoder *decoder, bool level,
                       uint32_t duration, SubGhzAutoBurstSignal *signal)
{
    return subghz_burst_feed(&decoder->reader, level, duration) &&
           chevrolet_read(decoder, signal);
}

static void tx_set_bits(uint8_t *row, uint16_t start, uint64_t value, uint8_t count)
{
    for (uint8_t i = 0; i < count; i++) {
        if (((value >> (count - 1u - i)) & 1u) != 0u) {
            const uint16_t pos = start + i;
            row[pos / 8u] |= 0x80u >> (pos % 8u);
        }
    }
}

static bool renault_tx_row(const SubGhzKeyParams *params, uint8_t row[10])
{
    if (!params || params->bit_count != 72u || !params->key2_present ||
        params->key2 > 0xFFu || (params->key_value >> 60) != 3u ||
        ((params->key_value >> 36) & 0xFFFFFFu) == 0u)
        return false;
    uint8_t check = params->key2;
    for (uint8_t i = 0; i < 8u; i++)
        check ^= params->key_value >> (56u - 8u * i);
    if (check != 0u)
        return false;
    memset(row, 0, 10u);
    tx_set_bits(row, 3u, params->key_value, 64u);
    tx_set_bits(row, 67u, params->key2, 8u);
    tx_set_bits(row, 75u, 1u, 1u);
    return true;
}

uint32_t renault_one_button_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions)
{
    uint8_t row[10];
    if (!renault_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_required_pairs(row, 76u, RENAULT_TE, 8700u,
                                                14000u, repetitions);
}

uint32_t renault_one_button_encode(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out, uint32_t max_pairs,
                                   uint8_t repetitions)
{
    uint8_t row[10];
    if (!renault_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_encode(row, 76u, RENAULT_TE, 8700u, 14000u,
                                        out, max_pairs, repetitions);
}

uint32_t isuzu_static_required_pairs(const SubGhzKeyParams *params,
                                     uint8_t repetitions)
{
    if (!params || params->bit_count != 64u)
        return 0u;
    uint8_t row[9] = {0};
    tx_set_bits(row, 0u, params->key_value, 64u);
    tx_set_bits(row, 64u, 3u, 2u);
    return subghz_manchester_row_required_pairs(row, 66u, ISUZU_TE, ISUZU_TE,
                                                2100u, repetitions);
}

uint32_t isuzu_static_encode(const SubGhzKeyParams *params,
                             SubGhzRawPair *out, uint32_t max_pairs,
                             uint8_t repetitions)
{
    const uint32_t required = isuzu_static_required_pairs(params, repetitions);
    if (required == 0u || required > max_pairs)
        return 0u;
    uint8_t row[9] = {0};
    tx_set_bits(row, 0u, params->key_value, 64u);
    tx_set_bits(row, 64u, 3u, 2u);
    return subghz_manchester_row_encode(row, 66u, ISUZU_TE, ISUZU_TE, 2100u,
                                        out, max_pairs, repetitions);
}

static bool mobis_tx_row(const SubGhzKeyParams *params, uint8_t row[13])
{
    if (!params || params->bit_count != 72u || !params->key2_present ||
        params->key2 > 0xFFu)
        return false;
    memset(row, 0xFF, 2u);
    memset(row + 2, 0, 11u);
    tx_set_bits(row, 16u, 0x6AC2u, 16u);
    tx_set_bits(row, 32u, params->key2, 8u);
    tx_set_bits(row, 40u, params->key_value, 64u);
    return true;
}

uint32_t kia_mobis_required_pairs(const SubGhzKeyParams *params,
                                  uint8_t repetitions)
{
    uint8_t row[13];
    if (!mobis_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_required_pairs(row, 104u, KIA_MOBIS_TE,
                                                KIA_MOBIS_TE, 100000u, repetitions);
}

uint32_t kia_mobis_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                          uint32_t max_pairs, uint8_t repetitions)
{
    uint8_t row[13];
    if (!mobis_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_encode(row, 104u, KIA_MOBIS_TE, KIA_MOBIS_TE,
                                        100000u, out, max_pairs, repetitions);
}

static bool denso_tx_row(const SubGhzKeyParams *params, uint8_t row[28])
{
    if (!params || params->bit_count != 112u || !params->key2_present ||
        params->key2 > 0xFFFFFFFFFFFFULL ||
        ((params->key2 >> 28) & 0xFFFFFu) != 0xFF935u)
        return false;
    memset(row, 0, 28u);
    tx_set_bits(row, 0u, params->key2, 48u);
    tx_set_bits(row, 48u, params->key_value, 64u);
    memcpy(row + 14, row, 14u);
    return true;
}

uint32_t kia_denso_required_pairs(const SubGhzKeyParams *params,
                                  uint8_t repetitions)
{
    uint8_t row[28];
    if (!denso_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_required_full_pairs(row, 224u, KIA_DENSO_TE,
                                                KIA_DENSO_TE, 100000u, repetitions);
}

uint32_t kia_denso_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                          uint32_t max_pairs, uint8_t repetitions)
{
    uint8_t row[28];
    if (!denso_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_encode_full(row, 224u, KIA_DENSO_TE, KIA_DENSO_TE,
                                        100000u, out, max_pairs, repetitions);
}

static bool forte_tx_row(const SubGhzKeyParams *params, uint8_t row[19])
{
    if (!params || params->bit_count != 88u || !params->key2_present ||
        params->key2 > 0xFFFFFFu)
        return false;
    memset(row, 0, 19u);
    tx_set_bits(row, 59u, params->key2, 24u);
    tx_set_bits(row, 83u, params->key_value, 64u);
    return true;
}

uint32_t kia_forte_required_pairs(const SubGhzKeyParams *params,
                                  uint8_t repetitions)
{
    uint8_t row[19];
    if (!forte_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_required_pairs(row, 147u, KIA_FORTE_TE,
                                                KIA_FORTE_TE, 3400u, repetitions);
}

uint32_t kia_forte_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                          uint32_t max_pairs, uint8_t repetitions)
{
    uint8_t row[19];
    if (!forte_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_encode(row, 147u, KIA_FORTE_TE, KIA_FORTE_TE,
                                        3400u, out, max_pairs, repetitions);
}

static bool gm_rfa_tx_row(const SubGhzKeyParams *params, uint8_t row[17])
{
    if (!params || params->bit_count != 84u || !params->key2_present ||
        params->key2 > 0xFFFFFu || (params->key2 >> 16) != 0xDu)
        return false;
    memset(row, 0, 17u);
    tx_set_bits(row, 51u, params->key2, 20u);
    tx_set_bits(row, 71u, params->key_value, 64u);
    return true;
}

uint32_t gm_rfa_required_pairs(const SubGhzKeyParams *params,
                               uint8_t repetitions)
{
    uint8_t row[17];
    if (!gm_rfa_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_required_full_pairs(row, 135u, 118u, 118u,
                                                     68000u, repetitions);
}

uint32_t gm_rfa_encode(const SubGhzKeyParams *params, SubGhzRawPair *out,
                       uint32_t max_pairs, uint8_t repetitions)
{
    uint8_t row[17];
    if (!gm_rfa_tx_row(params, row))
        return 0u;
    return subghz_manchester_row_encode_full(row, 135u, 118u, 118u, 68000u,
                                             out, max_pairs, repetitions);
}

static bool isuzu_rolling_tx_row(const SubGhzKeyParams *params, uint8_t row[14])
{
    if (!params || params->bit_count != 105u || !params->key2_present ||
        !params->serial_present || !params->btn_present ||
        params->key2 > 0x1FFu || params->serial > 0xFFFFFFFu || params->btn > 0x0Fu)
        return false;
    memset(row, 0, 14u);
    tx_set_bits(row, 0u, params->key_value, 64u);
    tx_set_bits(row, 64u, params->serial, 28u);
    tx_set_bits(row, 92u, params->btn, 4u);
    tx_set_bits(row, 96u, params->key2, 9u);
    return true;
}

static uint32_t isuzu_rolling_write(const uint8_t row[14], SubGhzRawPair *out,
                                    uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        bool level = true;
        for (uint8_t i = 0; i < 105u; i++) {
            const bool bit = ((row[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, level, 406u);
            if (bit)
                level = !level;
            subghz_manchester_row_add(out, &pos, &low, level, 406u);
            level = !level;
        }
        subghz_manchester_row_add(out, &pos, &low, true, 406u);
        subghz_manchester_row_add(out, &pos, &low, false, 9200u);
    }
    return pos + 1u;
}

uint32_t isuzu_rolling_required_pairs(const SubGhzKeyParams *params,
                                      uint8_t repetitions)
{
    uint8_t row[14];
    if (!isuzu_rolling_tx_row(params, row) || repetitions == 0u)
        return 0u;
    return isuzu_rolling_write(row, NULL, repetitions);
}

uint32_t isuzu_rolling_encode(const SubGhzKeyParams *params,
                              SubGhzRawPair *out, uint32_t max_pairs,
                              uint8_t repetitions)
{
    uint8_t row[14];
    const uint32_t required = isuzu_rolling_required_pairs(params, repetitions);
    if (!isuzu_rolling_tx_row(params, row) || !out ||
        required == 0u || required > max_pairs)
        return 0u;
    return isuzu_rolling_write(row, out, repetitions);
}

static bool chevrolet_tx_row(const SubGhzKeyParams *params, uint8_t row[17])
{
    if (!params || params->bit_count != 96u || !params->key2_present ||
        params->key2 > 0xFFFFFFFFULL || params->key_value == 0u ||
        params->key_value == UINT64_MAX ||
        chevrolet_alternates(params->key_value, params->key2))
        return false;
    memset(row, 0, 17u);
    tx_set_bits(row, 0u, 0xAAAAAAABUL, 32u);
    tx_set_bits(row, 32u, params->key_value, 64u);
    tx_set_bits(row, 96u, params->key2, 32u);
    tx_set_bits(row, 128u, 2u, 3u);
    return true;
}

static uint32_t chevrolet_write(const uint8_t row[17], SubGhzRawPair *out,
                                uint8_t repetitions)
{
    uint32_t pos = 0;
    bool low = false;
    if (out) {
        out[0].high_us = 0u;
        out[0].low_us = 0u;
    }
    for (uint8_t rep = 0; rep < repetitions; rep++) {
        subghz_manchester_row_add(out, &pos, &low, true, 5000u);
        for (uint8_t i = 0; i < 131u; i++) {
            const bool bit = ((row[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            subghz_manchester_row_add(out, &pos, &low, !bit, 120u);
            subghz_manchester_row_add(out, &pos, &low, bit, 120u);
        }
        subghz_manchester_row_add(out, &pos, &low, false, 5000u);
    }
    return pos + 1u;
}

uint32_t chevrolet_v0_required_pairs(const SubGhzKeyParams *params,
                                     uint8_t repetitions)
{
    uint8_t row[17];
    if (!chevrolet_tx_row(params, row) || repetitions == 0u)
        return 0u;
    return chevrolet_write(row, NULL, repetitions);
}

uint32_t chevrolet_v0_encode(const SubGhzKeyParams *params,
                             SubGhzRawPair *out, uint32_t max_pairs,
                             uint8_t repetitions)
{
    uint8_t row[17];
    const uint32_t required = chevrolet_v0_required_pairs(params, repetitions);
    if (!chevrolet_tx_row(params, row) || !out || required == 0u || required > max_pairs)
        return 0u;
    return chevrolet_write(row, out, repetitions);
}
