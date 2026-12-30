/* See COPYING.txt for license details. */

#include "lfrfid_raw_file.h"

#include <math.h>
#include <string.h>

static void raw_write_u32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static uint32_t raw_read_u32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void raw_write_float(uint8_t *out, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    raw_write_u32(out, bits);
}

static float raw_read_float(const uint8_t *data)
{
    uint32_t bits = raw_read_u32(data);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

size_t lfrfid_raw_header_encode(const lfrfid_raw_header_t *header,
                                uint8_t out[LFRFID_RAW_FILE_HEADER_SIZE])
{
    if (!header || !out) return 0;
    raw_write_u32(out, LFRFID_RAW_FILE_MAGIC);
    raw_write_u32(out + 4, LFRFID_RAW_FILE_VERSION);
    raw_write_float(out + 8, header->frequency);
    raw_write_float(out + 12, header->duty_cycle);
    raw_write_u32(out + 16, header->max_buffer_size);
    return LFRFID_RAW_FILE_HEADER_SIZE;
}

bool lfrfid_raw_header_decode(lfrfid_raw_header_t *header,
                              const uint8_t *data, size_t length)
{
    if (!header || !data || length < LFRFID_RAW_FILE_HEADER_SIZE) return false;
    if (raw_read_u32(data) != LFRFID_RAW_FILE_MAGIC ||
        raw_read_u32(data + 4) != LFRFID_RAW_FILE_VERSION)
        return false;

    lfrfid_raw_header_t parsed;
    parsed.frequency = raw_read_float(data + 8);
    parsed.duty_cycle = raw_read_float(data + 12);
    parsed.max_buffer_size = raw_read_u32(data + 16);
    if (!isfinite(parsed.frequency) || parsed.frequency <= 0.0f ||
        !isfinite(parsed.duty_cycle) || parsed.duty_cycle <= 0.0f ||
        parsed.duty_cycle > 1.0f || parsed.max_buffer_size == 0 ||
        parsed.max_buffer_size > LFRFID_RAW_BUFFER_CAP)
        return false;

    *header = parsed;
    return true;
}

size_t lfrfid_raw_varint_encode(uint32_t value,
                                uint8_t out[LFRFID_RAW_VARINT_MAX_SIZE])
{
    if (!out) return 0;
    size_t length = 0;
    while (value >= 0x80U) {
        out[length++] = (uint8_t)(value | 0x80U);
        value >>= 7;
    }
    out[length++] = (uint8_t)value;
    return length;
}

bool lfrfid_raw_varint_decode(const uint8_t *data, size_t length,
                              uint32_t *value, size_t *used)
{
    if (!data || !value) return false;
    uint32_t parsed = 0;
    for (size_t i = 0; i < LFRFID_RAW_VARINT_MAX_SIZE && i < length; i++) {
        uint8_t byte = data[i];
        if (i == 4 && (byte & 0xF0U)) return false;
        parsed |= (uint32_t)(byte & 0x7FU) << (7U * i);
        if (!(byte & 0x80U)) {
            *value = parsed;
            if (used) *used = i + 1U;
            return true;
        }
    }
    return false;
}

bool lfrfid_raw_pair_encode(bool level, uint32_t duration,
                            uint8_t out[LFRFID_RAW_PAIR_MAX_SIZE], size_t *length)
{
    if (!out || !length || duration == 0) return false;
    size_t first = lfrfid_raw_varint_encode(level ? 1U : 0U, out);
    size_t second = lfrfid_raw_varint_encode(duration, out + first);
    if (!first || !second) return false;
    *length = first + second;
    return true;
}

bool lfrfid_raw_pair_decode(const uint8_t *data, size_t length,
                            bool *level, uint32_t *duration, size_t *used)
{
    if (!data || !level || !duration) return false;
    uint32_t raw_level;
    size_t first = 0, second = 0;
    if (!lfrfid_raw_varint_decode(data, length, &raw_level, &first) || raw_level > 1U)
        return false;
    if (!lfrfid_raw_varint_decode(data + first, length - first, duration, &second) ||
        *duration == 0)
        return false;
    *level = raw_level != 0;
    if (used) *used = first + second;
    return true;
}

bool lfrfid_raw_chunk_decode(const uint8_t *data, size_t length,
                             lfrfid_raw_pulse_callback_t callback, void *context)
{
    if (!data || !callback) return false;
    size_t offset = 0;
    while (offset < length) {
        bool level;
        uint32_t duration;
        size_t used = 0;
        if (!lfrfid_raw_pair_decode(data + offset, length - offset,
                                    &level, &duration, &used) ||
            !callback(level, duration, context))
            return false;
        offset += used;
    }
    return offset == length;
}


void lfrfid_raw_stream_init(lfrfid_raw_stream_t *stream)
{
    if (stream) memset(stream, 0, sizeof(*stream));
}

bool lfrfid_raw_stream_push(lfrfid_raw_stream_t *stream, const uint8_t *data, size_t length,
                            lfrfid_raw_pulse_callback_t callback, void *context)
{
    if (!stream || !callback || (length > 0 && !data)) return false;
    while (length > 0) {
        if (stream->pending_len >= sizeof(stream->pending)) return false;
        stream->pending[stream->pending_len++] = *data++;
        length--;

        size_t first_end = 0;
        for (size_t i = 0; i < stream->pending_len && i < LFRFID_RAW_VARINT_MAX_SIZE; i++) {
            if ((stream->pending[i] & 0x80U) == 0) {
                first_end = i + 1U;
                break;
            }
        }
        if (first_end == 0) {
            if (stream->pending_len >= LFRFID_RAW_VARINT_MAX_SIZE) return false;
            continue;
        }
        uint32_t level = 0;
        size_t used = 0;
        if (!lfrfid_raw_varint_decode(stream->pending, first_end, &level, &used) || level > 1U)
            return false;

        size_t pair_end = 0;
        for (size_t i = first_end; i < stream->pending_len &&
             i < first_end + LFRFID_RAW_VARINT_MAX_SIZE; i++) {
            if ((stream->pending[i] & 0x80U) == 0) {
                pair_end = i + 1U;
                break;
            }
        }
        if (pair_end == 0) {
            if (stream->pending_len >= first_end + LFRFID_RAW_VARINT_MAX_SIZE) return false;
            continue;
        }

        bool decoded_level;
        uint32_t duration;
        if (!lfrfid_raw_pair_decode(stream->pending, pair_end, &decoded_level,
                                    &duration, &used) ||
            used != pair_end || stream->pulse_count == UINT32_MAX ||
            !callback(decoded_level, duration, context))
            return false;
        stream->pulse_count++;
        stream->pending_len = 0;
    }
    return true;
}

bool lfrfid_raw_stream_finish(const lfrfid_raw_stream_t *stream)
{
    return stream && stream->pending_len == 0;
}
