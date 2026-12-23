/* See COPYING.txt for license details. */

/* BurstReader behavior adapted from KAT (BSD-3-Clause). */

#include "subghz_burst.h"
#include <string.h>

static uint32_t duration_diff(uint32_t a, uint32_t b)
{
    return a >= b ? a - b : b - a;
}

void subghz_burst_init(SubGhzBurstReader *reader, uint16_t te, uint16_t tolerance,
                       uint8_t *storage, uint16_t capacity)
{
    memset(reader, 0, sizeof(*reader));
    reader->te = te;
    reader->tolerance = tolerance;
    reader->halves = storage;
    reader->capacity = capacity;
}

void subghz_burst_init_skewed(SubGhzBurstReader *reader, uint16_t te,
                              uint8_t max_units, uint8_t *storage,
                              uint16_t capacity, SubGhzBurstPulse *pulses,
                              uint16_t pulse_capacity)
{
    subghz_burst_init(reader, te, 0, storage, capacity);
    reader->skewed = true;
    reader->max_units = max_units;
    reader->pulses = pulses;
    reader->pulse_capacity = pulse_capacity;
}

void subghz_burst_reset(SubGhzBurstReader *reader)
{
    reader->count = 0;
    reader->before_valid = false;
    reader->before = false;
    reader->ready = false;
    reader->pulse_count = 0;
    reader->lead_valid = false;
}

static uint16_t skewed_count(SubGhzBurstReader *reader)
{
    if (reader->pulse_count == 0u)
        return 0;
    int64_t high = 0;
    int64_t low = 0;
    for (uint16_t i = 0; i < reader->pulse_count; i++) {
        if (reader->pulses[i].level)
            high += reader->pulses[i].duration;
        else
            low += reader->pulses[i].duration;
    }
    const int64_t skew = (high - low) / reader->pulse_count;
    const int64_t te = reader->te;
    uint16_t count = reader->lead_valid ? 1u : 0u;
    if (count)
        reader->halves[0] = reader->lead;
    int64_t length = 0;
    int64_t counted = 0;
    int64_t sums[2] = {0, 0};
    int64_t numbers[2] = {0, 0};
    for (uint16_t i = 0; i < reader->pulse_count; i++) {
        const bool level = reader->pulses[i].level;
        const int64_t fair = (int64_t)reader->pulses[i].duration +
                             (level ? -skew : skew);
        const uint8_t units = fair * 2 < te * 3 ? 1u
            : (fair * 2 < te * 5 || reader->max_units < 3u) ? 2u : 3u;
        length += reader->pulses[i].duration;
        counted += units;
        if (units <= 2u) {
            sums[units - 1u] += fair;
            numbers[units - 1u]++;
        }
        for (uint8_t j = 0; j < units && count < reader->capacity; j++)
            reader->halves[count++] = level;
    }
    reader->pulse_count = 0;
    reader->lead_valid = false;
    const int64_t length_error = length - counted * te;
    if ((length_error < 0 ? -length_error : length_error) * 8 > counted * te)
        return 0;
    for (uint8_t i = 0; i < 2u; i++) {
        if (numbers[i] >= 3) {
            const int64_t error = sums[i] - numbers[i] * (i + 1u) * te;
            if ((error < 0 ? -error : error) * 4 > numbers[i] * te)
                return 0;
        }
    }
    return count;
}

static bool burst_end(SubGhzBurstReader *reader, bool closing_valid, bool closing)
{
    if (reader->skewed)
        reader->count = skewed_count(reader);
    if (reader->count == 0u)
        return false;
    if (closing_valid && reader->count <= reader->capacity)
        reader->halves[reader->count++] = closing;
    reader->ready = true;
    return true;
}

bool subghz_burst_feed(SubGhzBurstReader *reader, bool level, uint32_t duration)
{
    if (reader->ready) {
        reader->count = 0;
        reader->ready = false;
    }
    if (reader->skewed) {
        const uint64_t d = duration;
        const uint64_t te = reader->te;
        if (d * 5u < te * 2u ||
            d * 10u > te * (reader->max_units * 10u + 9u)) {
            const bool ended = burst_end(reader, true, level);
            reader->before_valid = true;
            reader->before = level;
            return ended;
        }
        if (reader->pulse_count == 0u) {
            reader->lead_valid = true;
            reader->lead = reader->before_valid ? reader->before : !level;
        }
        if (reader->pulse_count >= reader->pulse_capacity) {
            const uint16_t drop = reader->pulse_capacity / 2u;
            memmove(reader->pulses, reader->pulses + drop,
                    (reader->pulse_count - drop) * sizeof(reader->pulses[0]));
            reader->pulse_count -= drop;
            reader->lead_valid = false;
        }
        reader->pulses[reader->pulse_count].level = level;
        reader->pulses[reader->pulse_count].duration = duration;
        reader->pulse_count++;
        return false;
    }
    uint8_t units = 0;
    if (duration_diff(duration, reader->te) <= reader->tolerance)
        units = 1;
    else if (duration_diff(duration, 2u * reader->te) <= reader->tolerance)
        units = 2;
    if (units == 0u) {
        const bool ended = burst_end(reader, true, level);
        reader->before_valid = true;
        reader->before = level;
        return ended;
    }
    if (reader->count == 0u)
        reader->halves[reader->count++] = reader->before_valid ? reader->before : !level;
    if (reader->count + units > reader->capacity) {
        const uint16_t keep = reader->capacity / 2u;
        const uint16_t drop = reader->count - keep;
        memmove(reader->halves, reader->halves + drop, keep);
        reader->count = keep;
    }
    for (uint8_t i = 0; i < units; i++)
        reader->halves[reader->count++] = level;
    return false;
}

bool subghz_burst_flush(SubGhzBurstReader *reader)
{
    const bool ended = burst_end(reader, false, false);
    reader->before_valid = false;
    return ended;
}

uint16_t subghz_burst_bit_count(const SubGhzBurstReader *reader, uint8_t phase)
{
    return reader->count > phase ? (reader->count - phase) / 2u : 0u;
}

bool subghz_burst_bit_inverted(const SubGhzBurstReader *reader, uint8_t phase,
                               bool inverted, uint16_t index, bool *bit)
{
    const uint16_t position = phase + 2u * index;
    if (position + 1u >= reader->count)
        return false;
    const bool first = reader->halves[position] != 0u;
    const bool second = reader->halves[position + 1u] != 0u;
    if (first == second)
        return false;
    *bit = first != inverted;
    return true;
}

bool subghz_burst_bit(const SubGhzBurstReader *reader, uint8_t phase,
                      uint16_t index, bool *bit)
{
    return subghz_burst_bit_inverted(reader, phase, false, index, bit);
}
