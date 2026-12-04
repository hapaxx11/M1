/* See COPYING.txt for license details. */

#include "nfc_dump_format.h"
#include <stdio.h>

bool nfc_dump_format_block(const nfc_dump_meta_t *dump, uint32_t index,
                           char *line, size_t line_size)
{
    if (dump == NULL || line == NULL || line_size == 0 || dump->data == NULL ||
        dump->unit_size == 0 || index >= dump->unit_count)
        return false;

    const uint8_t *valid = dump->valid_bits;
    const bool unit_valid = valid == NULL ||
        ((index >> 3) < dump->valid_bits_bytes &&
         (valid[index >> 3] & (1U << (index & 7))) != 0);
    const uint8_t *block = &dump->data[index * dump->unit_size];
    int written = snprintf(line, line_size, "Block %lu:", (unsigned long)index);
    if (written < 0 || (size_t)written >= line_size)
        return false;

    for (uint16_t byte = 0; byte < dump->unit_size; byte++)
    {
        bool byte_valid = unit_valid;
        if (dump->byte_valid_bits != NULL)
        {
            const uint32_t position = index * dump->unit_size + byte;
            byte_valid = (dump->byte_valid_bits[position >> 3] &
                          (1U << (position & 7))) != 0;
        }
        written += snprintf(line + written, line_size - written,
                            byte_valid ? " %02X" : " ??", block[byte]);
        if (written < 0 || (size_t)written >= line_size)
            return false;
    }
    written += snprintf(line + written, line_size - written, "\r\n");
    return written > 0 && (size_t)written < line_size;
}
