/* See COPYING.txt for license details. */

#ifndef SUBGHZ_MANCHESTER_ROW_H
#define SUBGHZ_MANCHESTER_ROW_H

#include <stddef.h>
#include "subghz_key_encoder.h"

void subghz_manchester_row_add(SubGhzRawPair *out, uint32_t *pos,
                               bool *low, bool level, uint32_t duration);

uint32_t subghz_manchester_row_write(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint8_t repetitions);

uint32_t subghz_manchester_row_write_full(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint8_t repetitions);

uint32_t subghz_manchester_row_required_full_pairs(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us, uint8_t repetitions);

uint32_t subghz_manchester_row_encode_full(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint32_t max_pairs, uint8_t repetitions);

uint32_t subghz_differential_row_write(
    uint64_t data, uint8_t preamble_bits, uint16_t half_us,
    uint32_t closing_us, SubGhzRawPair *out, uint8_t repetitions);

uint32_t subghz_differential_row_required_pairs(
    uint64_t data, uint8_t preamble_bits, uint16_t half_us,
    uint32_t closing_us, uint8_t repetitions);

uint32_t subghz_differential_row_encode(
    uint64_t data, uint8_t preamble_bits, uint16_t half_us,
    uint32_t closing_us, SubGhzRawPair *out, uint32_t max_pairs,
    uint8_t repetitions);

uint32_t subghz_manchester_row_required_pairs(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us, uint8_t repetitions);

uint32_t subghz_manchester_row_encode(
    const uint8_t *bits, uint16_t bit_count, uint16_t half_us,
    uint32_t initial_high_us, uint32_t closing_low_us,
    SubGhzRawPair *out, uint32_t max_pairs, uint8_t repetitions);

#endif
