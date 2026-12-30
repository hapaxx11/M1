/* See COPYING.txt for license details. */

#ifndef NFC_DETECT_READER_H_
#define NFC_DETECT_READER_H_

#include <stdbool.h>

static inline bool nfc_detect_reader_card_usable(bool has_uid, bool is_mf_classic)
{
    return has_uid && is_mf_classic;
}

static inline bool nfc_mfc_listener_auth_permitted(bool key_valid, bool capture_enabled)
{
    return key_valid || capture_enabled;
}

#endif /* NFC_DETECT_READER_H_ */
