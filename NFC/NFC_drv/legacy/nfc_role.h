/* See COPYING.txt for license details. */

#ifndef NFC_ROLE_H_
#define NFC_ROLE_H_

typedef enum {
    NFC_ROLE_POLLER = 0,
    NFC_ROLE_LISTENER,
    NFC_ROLE_PICOPASS_LISTENER,
    NFC_ROLE_PICOPASS_LOCLASS
} NfcRole_e;

static inline NfcRole_e nfc_emulate_start_role(NfcRole_e current)
{
    return (current == NFC_ROLE_PICOPASS_LISTENER ||
            current == NFC_ROLE_PICOPASS_LOCLASS) ? current : NFC_ROLE_LISTENER;
}

#endif /* NFC_ROLE_H_ */
