/* See COPYING.txt for license details. */

#ifndef SUBGHZ_TOYOTA_FOXFW_H
#define SUBGHZ_TOYOTA_FOXFW_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
    uint8_t tail;
    uint8_t bit_count;
    uint8_t variant;
} SubGhzToyotaFoxfwSignal;

typedef enum {
    ToyotaFoxfwReset = 0,
    ToyotaFoxfwPreambleB,
    ToyotaFoxfwDataB,
    ToyotaFoxfwPreambleC,
    ToyotaFoxfwDataC,
} SubGhzToyotaFoxfwStep;

typedef struct {
    uint64_t bits_lo;
    uint32_t te_last;
    uint16_t preamble_count;
    uint8_t bits_hi;
    uint8_t bit_count;
    uint8_t variant;
    SubGhzToyotaFoxfwStep step;
    bool have_high;
    bool just_emitted;
} SubGhzToyotaFoxfwDecoder;

void subghz_toyota_foxfw_init(SubGhzToyotaFoxfwDecoder *decoder);
void subghz_toyota_foxfw_reset(SubGhzToyotaFoxfwDecoder *decoder);
bool subghz_toyota_foxfw_feed(SubGhzToyotaFoxfwDecoder *decoder, bool level,
                              uint32_t duration, SubGhzToyotaFoxfwSignal *signal);
uint8_t subghz_toyota_foxfw_variant_of_button(uint8_t button);

#endif
