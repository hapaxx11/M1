/* See COPYING.txt for license details. */

#ifndef SUBGHZ_FLEX_SAMPLE_BUFFER_H
#define SUBGHZ_FLEX_SAMPLE_BUFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SUBGHZ_FLEX_SAMPLE_CAPACITY 256U

typedef struct {
    uint8_t bytes[SUBGHZ_FLEX_SAMPLE_CAPACITY];
    volatile uint16_t head;
    volatile uint16_t tail;
    volatile uint32_t dropped_bits;
    uint8_t packed;
    uint8_t packed_count;
} SubGhzFlexSampleBuffer;

void subghz_flex_sample_buffer_reset(SubGhzFlexSampleBuffer *buffer);
void subghz_flex_sample_buffer_push_bit(SubGhzFlexSampleBuffer *buffer, bool bit);
bool subghz_flex_sample_buffer_pop_byte(SubGhzFlexSampleBuffer *buffer, uint8_t *out);
uint32_t subghz_flex_sample_buffer_take_dropped_bits(SubGhzFlexSampleBuffer *buffer);

#endif /* SUBGHZ_FLEX_SAMPLE_BUFFER_H */
