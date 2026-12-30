/* See COPYING.txt for license details. */

#include "subghz_blocks_math.h"

uint64_t subghz_protocol_blocks_reverse_key(uint64_t key, uint8_t bit_count)
{
    uint64_t result = 0;
    for (uint8_t i = 0; i < bit_count; i++) {
        result = (result << 1) | (key & 1u);
        key >>= 1;
    }
    return result;
}
