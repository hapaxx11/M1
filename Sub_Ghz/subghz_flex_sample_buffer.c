/* See COPYING.txt for license details. */

#include "subghz_flex_sample_buffer.h"

void subghz_flex_sample_buffer_reset(SubGhzFlexSampleBuffer *buffer)
{
    if (buffer == 0)
        return;
    buffer->head = 0;
    buffer->tail = 0;
    __atomic_store_n(&buffer->dropped_bits, 0, __ATOMIC_RELAXED);
    buffer->packed = 0;
    buffer->packed_count = 0;
}

void subghz_flex_sample_buffer_push_bit(SubGhzFlexSampleBuffer *buffer, bool bit)
{
    if (buffer == 0)
        return;

    buffer->packed = (uint8_t)((buffer->packed << 1U) | (bit ? 1U : 0U));
    buffer->packed_count++;
    if (buffer->packed_count < 8U)
        return;

    uint16_t next = (uint16_t)((buffer->head + 1U) % SUBGHZ_FLEX_SAMPLE_CAPACITY);
    if (next == buffer->tail)
    {
        __atomic_fetch_add(&buffer->dropped_bits, 8U, __ATOMIC_RELAXED);
    }
    else
    {
        buffer->bytes[buffer->head] = buffer->packed;
        buffer->head = next;
    }
    buffer->packed = 0;
    buffer->packed_count = 0;
}

bool subghz_flex_sample_buffer_pop_byte(SubGhzFlexSampleBuffer *buffer, uint8_t *out)
{
    if (buffer == 0 || out == 0 || buffer->tail == buffer->head)
        return false;

    *out = buffer->bytes[buffer->tail];
    buffer->tail = (uint16_t)((buffer->tail + 1U) % SUBGHZ_FLEX_SAMPLE_CAPACITY);
    return true;
}

uint32_t subghz_flex_sample_buffer_take_dropped_bits(SubGhzFlexSampleBuffer *buffer)
{
    if (buffer == 0)
        return 0;
    return __atomic_exchange_n(&buffer->dropped_bits, 0, __ATOMIC_RELAXED);
}
