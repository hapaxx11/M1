/* See COPYING.txt for license details. */

#ifndef NFC_DUMP_FORMAT_H_
#define NFC_DUMP_FORMAT_H_

#include "ff.h"
#include "nfc_ctx.h"

bool nfc_dump_format_block(const nfc_dump_meta_t *dump, uint32_t index,
                           char *line, size_t line_size);

#endif
