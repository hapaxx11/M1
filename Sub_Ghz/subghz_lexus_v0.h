/* See COPYING.txt for license details. */

#ifndef SUBGHZ_LEXUS_V0_H
#define SUBGHZ_LEXUS_V0_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t data;
    uint32_t serial;
    bool complement;
} SubGhzLexusV0Signal;

typedef struct {
    uint8_t bits[224];
    uint32_t previous_serial;
    uint16_t preamble_count;
    uint8_t bit_count;
    uint8_t step;
    bool half;
    bool have_previous;
} SubGhzLexusV0Decoder;

void subghz_lexus_v0_init(SubGhzLexusV0Decoder *decoder);
void subghz_lexus_v0_reset(SubGhzLexusV0Decoder *decoder);
bool subghz_lexus_v0_feed(SubGhzLexusV0Decoder *decoder, bool level,
                          uint32_t duration, SubGhzLexusV0Signal *signal);

#endif
