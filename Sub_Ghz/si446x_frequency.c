/* See COPYING.txt for license details. */

#include "si446x_frequency.h"

#include <stddef.h>

void si446x_frequency_words(uint32_t freq_hz, Si446xFrequencyWords *out)
{
    if (!out) return;

    uint8_t outdiv;
    if (freq_hz >= 850000000UL) {
        outdiv = 4;
        out->clkgen_band = 0x08;
    } else if (freq_hz >= 420000000UL) {
        outdiv = 8;
        out->clkgen_band = 0x0A;
    } else if (freq_hz >= 340000000UL) {
        outdiv = 10;
        out->clkgen_band = 0x09;
    } else {
        outdiv = 12;
        out->clkgen_band = 0x0B;
    }

    uint64_t scaled = (uint64_t)freq_hz * outdiv;
    uint32_t inte = (uint32_t)(scaled / 64000000ULL) - 1U;
    uint64_t remainder = scaled - (uint64_t)inte * 64000000ULL;
    out->inte = (uint8_t)inte;
    out->frac = (uint32_t)((remainder * 524288ULL + 32000000ULL) / 64000000ULL);
}
