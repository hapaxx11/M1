/* See COPYING.txt for license details. */

/* Porsche Cayenne codec adapted from KAT (BSD-3-Clause). */

#include "subghz_porsche_cayenne.h"
#include <string.h>

static bool near(uint32_t value, uint32_t expected)
{
    const uint32_t diff = value > expected ? value - expected : expected - value;
    return diff < 500u;
}

static void rotate24(uint8_t *h, uint8_t *m, uint8_t *l)
{
    const uint8_t ch = *h >> 7;
    const uint8_t cm = *m >> 7;
    const uint8_t cl = *l >> 7;
    *h = (*h << 1) | cm;
    *m = (*m << 1) | cl;
    *l = (*l << 1) | ch;
}

static void compute_frame(uint32_t serial, uint8_t button, uint16_t counter,
                          uint8_t type, uint8_t pkt[8])
{
    const uint8_t b0 = (button << 4) | (type & 7u);
    const uint8_t b1 = serial >> 16;
    const uint8_t b2 = serial >> 8;
    const uint8_t b3 = serial;
    const uint16_t count = counter + 1u;
    const uint8_t lo = count;
    const uint8_t hi = count >> 8;
    uint8_t h = b3;
    uint8_t m = b1;
    uint8_t l = b2;
    for (uint16_t i = 0; i < 4u + lo; i++)
        rotate24(&h, &m, &l);
    const uint8_t a = h ^ b0;
    const uint8_t b = (((uint8_t)(~lo << 2) & 0xFCu) ^ m) & 0xCCu;
    const uint8_t b2part = (((uint8_t)(~hi << 2) & 0xFCu) ^ m) & 0x30u;
    const uint8_t b3part = (((uint8_t)(~hi >> 6) & 0x03u) ^ m) & 0x03u;
    const uint8_t bmix = b | b2part | b3part;
    const uint8_t c = (((uint8_t)(~lo >> 2) & 0x3Fu) ^ l) & 0x33u;
    const uint8_t c2part = (((uint8_t)(~hi & 0x03u) << 6) ^ l) & 0xC0u;
    const uint8_t c3part = (((uint8_t)(~hi >> 2) & 0x3Fu) ^ l) & 0x0Cu;
    const uint8_t cmix = c | c2part | c3part;
    pkt[0] = b0;
    pkt[1] = b1;
    pkt[2] = b2;
    pkt[3] = b3;
    pkt[4] = ((a >> 2) & 0x3Fu) | ((~lo & 0x03u) << 6);
    pkt[5] = (~lo & 0xC0u) | ((a & 0x03u) << 4) | (bmix & 0x0Cu) |
             ((~lo >> 2) & 0x03u);
    pkt[6] = ((bmix & 0x03u) << 6) | ((cmix >> 2) & 0x3Cu) |
             ((~lo >> 4) & 0x03u);
    pkt[7] = ((bmix >> 4) & 0x0Fu) | ((cmix & 0x0Fu) << 4);
}

static bool recover_counter(const uint8_t pkt[8], uint16_t *counter)
{
    const uint8_t not_lo = ((pkt[4] >> 6) & 0x03u) | ((pkt[5] & 0x03u) << 2) |
                           ((pkt[6] & 0x03u) << 4) | (pkt[5] & 0xC0u);
    const uint8_t lo = ~not_lo;
    const uint32_t serial = ((uint32_t)pkt[1] << 16) |
                            ((uint32_t)pkt[2] << 8) | pkt[3];
    for (uint16_t hi = 0; hi < 256u; hi++) {
        const uint16_t candidate = (hi << 8) | lo;
        uint8_t computed[8];
        compute_frame(serial, pkt[0] >> 4, candidate - 1u, pkt[0] & 7u, computed);
        if (memcmp(computed + 4, pkt + 4, 4) == 0) {
            *counter = candidate;
            return true;
        }
    }
    return false;
}

static bool parse_frame(uint64_t data, SubGhzPorscheSignal *signal)
{
    uint8_t pkt[8];
    for (uint8_t i = 0; i < 8u; i++)
        pkt[i] = data >> (56u - 8u * i);
    memset(signal, 0, sizeof(*signal));
    signal->data = data;
    signal->serial = ((uint32_t)pkt[1] << 16) |
                     ((uint32_t)pkt[2] << 8) | pkt[3];
    signal->button = pkt[0] >> 4;
    signal->counter_valid = recover_counter(pkt, &signal->counter);
    return true;
}

void subghz_porsche_init(SubGhzPorscheDecoder *decoder)
{
    memset(decoder, 0, sizeof(*decoder));
}

bool subghz_porsche_feed(SubGhzPorscheDecoder *decoder, bool level,
                         uint32_t duration, SubGhzPorscheSignal *signal)
{
    switch (decoder->step) {
    case 0:
        if (!level && near(duration, 3370)) {
            decoder->sync_count = 1;
            decoder->step = 1;
        }
        break;
    case 1:
        if (near(duration, 3370)) {
            if (!level)
                decoder->sync_count++;
        } else if (decoder->sync_count >= 15u && near(duration, 5930)) {
            decoder->step = level ? 3u : 2u;
        } else {
            decoder->step = 0;
        }
        break;
    case 2:
        if (level && near(duration, 5930)) {
            decoder->data = 0;
            decoder->bit_count = 0;
            decoder->step = 4;
        } else {
            decoder->step = 0;
        }
        break;
    case 3:
        if (!level && near(duration, 5930)) {
            decoder->data = 0;
            decoder->bit_count = 0;
            decoder->step = 4;
        } else {
            decoder->step = 0;
        }
        break;
    case 4:
        if (!level) {
            decoder->low = duration;
            break;
        }
        {
            bool bit;
            if (near(decoder->low, 1680) && near(duration, 3370))
                bit = false;
            else if (near(decoder->low, 3370) && near(duration, 1680))
                bit = true;
            else {
                decoder->step = 0;
                break;
            }
            decoder->data = (decoder->data << 1) | bit;
            if (++decoder->bit_count == 64u) {
                decoder->step = 0;
                return parse_frame(decoder->data, signal);
            }
        }
        break;
    default:
        subghz_porsche_init(decoder);
        break;
    }
    return false;
}

typedef struct {
    SubGhzRawPair *out;
    uint32_t count;
    uint32_t capacity;
    uint32_t pending_high;
    bool failed;
} PorscheWriter;

static void write_reference(PorscheWriter *writer, bool level, uint32_t duration)
{
    if (level) {
        if (writer->pending_high)
            writer->failed = true;
        writer->pending_high = duration;
        return;
    }
    if (!writer->pending_high)
        return;
    if (writer->out && writer->count < writer->capacity) {
        writer->out[writer->count].high_us = writer->pending_high;
        writer->out[writer->count].low_us = duration;
    }
    writer->count++;
    writer->pending_high = 0;
}

static void write_frame(PorscheWriter *writer, const uint8_t pkt[8])
{
    for (uint8_t i = 0; i < 73u; i++) {
        write_reference(writer, false, 3370);
        write_reference(writer, true, 3370);
    }
    write_reference(writer, false, 5930);
    write_reference(writer, true, 5930);
    for (uint8_t i = 0; i < 8u; i++) {
        for (uint8_t bit = 0; bit < 8u; bit++) {
            const bool one = ((pkt[i] >> (7u - bit)) & 1u) != 0u;
            write_reference(writer, false, one ? 3370 : 1680);
            write_reference(writer, true, one ? 1680 : 3370);
        }
    }
}

static uint32_t encode_internal(const SubGhzKeyParams *params,
                                SubGhzRawPair *out, uint32_t max_pairs)
{
    if (!params || params->bit_count != 64u)
        return 0;
    const uint32_t serial = params->serial_present ? params->serial & 0xFFFFFFu
        : (params->key_value >> 24) & 0xFFFFFFu;
    uint8_t captured = 0;
    uint16_t counter = 0;
    if (params->key_value) {
        SubGhzPorscheSignal parsed;
        parse_frame(params->key_value, &parsed);
        captured = parsed.button;
        counter = parsed.counter;
    }
    if (params->cnt_present)
        counter = params->cnt;
    const uint8_t requested = params->btn;
    const uint8_t button = requested == 1u || requested == 2u ||
        requested == 4u || requested == 8u ? requested : captured;
    static const uint8_t types[4] = {2, 1, 4, 4};
    PorscheWriter writer = {.out = out, .capacity = max_pairs};
    for (uint8_t i = 0; i < 4u; i++) {
        uint8_t pkt[8];
        compute_frame(serial, button, counter + i, types[i], pkt);
        write_frame(&writer, pkt);
    }
    if (writer.pending_high)
        write_reference(&writer, false, 4000);
    if (writer.failed || writer.pending_high || (out && writer.count > max_pairs))
        return 0;
    return writer.count;
}

uint32_t subghz_porsche_required_pairs(const SubGhzKeyParams *params,
                                       uint8_t repetitions)
{
    return repetitions == 1u ? encode_internal(params, NULL, 0) : 0u;
}

uint32_t subghz_porsche_encode(const SubGhzKeyParams *params,
                               SubGhzRawPair *out, uint32_t max_pairs,
                               uint8_t repetitions)
{
    if (!out || repetitions != 1u)
        return 0;
    return encode_internal(params, out, max_pairs);
}
