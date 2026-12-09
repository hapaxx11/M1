/* See COPYING.txt for license details. */

#include "nfc_classic_key.h"
#include <stddef.h>
#include <string.h>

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

void nfc_classic_mask_trailer_keys(uint8_t block_no, uint8_t data[16],
                                   bool reveal_keys)
{
    if (data == NULL || reveal_keys)
        return;

    const uint16_t sector = block_no < 128U ? block_no / 4U : 32U + (block_no - 128U) / 16U;
    const uint16_t trailer = sector < 32U ? sector * 4U + 3U :
        128U + (sector - 32U) * 16U + 15U;
    if (block_no != trailer)
        return;

    memset(data, 0, 6);
    memset(data + 10, 0, 6);
}
