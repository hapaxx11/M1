/* See COPYING.txt for license details. */

#ifndef NFC_CLASSIC_KEY_H_
#define NFC_CLASSIC_KEY_H_

#include "ff.h"
#include "nfc_ctx.h"

bool nfc_classic_key_bytes_valid(const nfc_dump_meta_t *dump,
                                 uint16_t trailer, bool key_a);

#endif /* NFC_CLASSIC_KEY_H_ */
