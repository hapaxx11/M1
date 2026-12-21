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

void subghz_burst_reset(SubGhzBurstReader *reader)
{
    reader->count = 0;
    reader->before_valid = false;
    reader->before = false;
    reader->ready = false;
}

static bool burst_end(SubGhzBurstReader *reader, bool closing_valid, bool closing)
{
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
