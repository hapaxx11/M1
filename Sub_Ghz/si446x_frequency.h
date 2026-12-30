/* See COPYING.txt for license details. */

#ifndef SI446X_FREQUENCY_H_
#define SI446X_FREQUENCY_H_

#include <stdint.h>

typedef struct {
    uint8_t clkgen_band;
    uint8_t inte;
    uint32_t frac;
} Si446xFrequencyWords;

void si446x_frequency_words(uint32_t freq_hz, Si446xFrequencyWords *out);

#endif
