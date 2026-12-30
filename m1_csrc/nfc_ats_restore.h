/* See COPYING.txt for license details. */

#ifndef NFC_ATS_RESTORE_H_
#define NFC_ATS_RESTORE_H_

#include <stdbool.h>
#include <stdint.h>

#include "rfal_isoDep.h"

#define NFC_ATS_MAX_LEN (2U + 3U + RFAL_ISODEP_ATS_HB_MAX_LEN)

bool nfc_ats_restore(const uint8_t *ats, uint8_t len, rfalIsoDepAtsParam *param);
uint8_t nfc_ats_compose(const rfalIsoDepAtsParam *param, uint8_t *out, uint16_t capacity);

#endif
