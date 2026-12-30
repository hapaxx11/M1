/* Minimal stub for rfal_nfc.h used by host-side unit tests. */
#ifndef RFAL_NFC_H
#define RFAL_NFC_H

#include <stdint.h>
#include "rfal_rf.h"

#define RFAL_NFC_LISTEN_TYPE_NFCA 0U
#define RFAL_NFC_LISTEN_TYPE_NFCB 1U
#define RFAL_NFC_LISTEN_TYPE_NFCF 2U
#define RFAL_NFC_LISTEN_TYPE_NFCV 3U
#define RFAL_NFC_LISTEN_TYPE_ST25TB 4U
#define RFAL_NFC_INTERFACE_ISODEP 1U
#define RFAL_NFCA_T2T 1U

typedef struct {
    uint8_t type;
    uint8_t rfInterface;
    const uint8_t *nfcid;
    uint8_t nfcidLen;
    struct {
        struct {
            uint8_t type;
            struct {
                uint8_t sak;
            } selRes;
            struct {
                uint8_t anticollisionInfo;
            } sensRes;
        } nfca;
    } dev;
    struct {
        struct {
            struct {
                struct {
                    struct {
                        uint8_t ATS[32];
                        uint8_t ATSLen;
                    } Listener;
                } A;
            } activation;
        } isoDep;
    } proto;
} rfalNfcDevice;

static inline void rfalNfcWorker(void) {}

#endif /* RFAL_NFC_H */
