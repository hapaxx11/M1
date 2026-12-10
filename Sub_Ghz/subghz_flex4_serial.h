/* See COPYING.txt for license details. */

#ifndef SUBGHZ_FLEX4_SERIAL_H
#define SUBGHZ_FLEX4_SERIAL_H

#include <stdbool.h>
#include <stdint.h>

static inline uint8_t subghz_flex4_symbol_from_bits(bool first, bool second)
{
    return (uint8_t)((first ? 2U : 0U) | (second ? 1U : 0U));
}

#endif /* SUBGHZ_FLEX4_SERIAL_H */
