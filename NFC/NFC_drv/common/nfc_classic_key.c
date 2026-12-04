/* See COPYING.txt for license details. */

#include "nfc_classic_key.h"
#include <stddef.h>

bool nfc_classic_key_bytes_valid(const nfc_dump_meta_t *dump,
                                 uint16_t trailer, bool key_a)
{
    if (dump == NULL || !dump->has_dump || dump->data == NULL ||
        dump->unit_size != 16U || trailer >= dump->unit_count)
        return false;

    if (dump->byte_valid_bits == NULL)
    {
        if (dump->valid_bits == NULL)
            return true;
        return (dump->valid_bits[trailer >> 3] &
                (1U << (trailer & 7U))) != 0;
    }

    const uint32_t first = (uint32_t)trailer * 16U + (key_a ? 0U : 10U);
    for (uint32_t offset = 0; offset < 6U; offset++)
    {
        const uint32_t position = first + offset;
        if ((dump->byte_valid_bits[position >> 3] &
             (1U << (position & 7U))) == 0)
            return false;
    }
    return true;
}
