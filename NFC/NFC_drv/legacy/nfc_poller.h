/* See COPYING.txt for license details. */

#ifndef NFC_POLLER_H_
#define NFC_POLLER_H_

#include <stdbool.h>
#include <stdint.h>
#include "rfal_nfc.h"

/**
 * @brief ReadIni - Initialize NFC poller (READ-ONLY mode)
 *
 * @retval true Initialization successful
 * @retval false Initialization failed
 */
bool ReadIni(void);

/**
 * @brief ReadCycle - Main NFC poller processing loop
 *
 * @retval None
 */
void ReadCycle(void);

/* --- Poll profile --- */

/** Discovery window duration for the NORMAL profile (all technologies). */
#define NFC_POLL_DURATION_NORMAL_MS  500U
/** Discovery window duration for the FAST_A profile (NFC-A only). */
#define NFC_POLL_DURATION_FAST_A_MS  220U

/**
 * @brief NFC poll profile — controls which technologies are polled.
 *
 * NFC_POLL_PROFILE_NORMAL  : Poll all compiled-in technologies (A/B/F/V/ST25TB).
 * NFC_POLL_PROFILE_FAST_A  : Poll NFC-A only with a shorter discovery window,
 *                            improving detection latency for ISO14443A tags
 *                            (MIFARE Classic, NTAG, DESFire, etc.).
 */
typedef enum
{
    NFC_POLL_PROFILE_NORMAL = 0, /**< All technologies (default) */
    NFC_POLL_PROFILE_FAST_A,     /**< NFC-A only, shorter window  */
} nfc_poll_profile_t;

/**
 * Set the poll profile used by the next ReadIni() call.
 *
 * @note Must be called only when NFC polling is idle (before ReadIni()).
 *       Changing the profile while polling is active is unsupported.
 */
void nfc_poller_set_profile(nfc_poll_profile_t profile);

/** Get the current poll profile. */
nfc_poll_profile_t nfc_poller_get_profile(void);

ReturnCode nfc_poller_apdu_discovery_start(void);
uint8_t nfc_poller_nxp_read_version(const rfalNfcDevice *dev,
                                    uint8_t version[29], bool wrapped);
ReturnCode nfc_poller_t4t_apdu_exchange(const rfalNfcDevice *dev,
                                        const uint8_t *tx, uint16_t tx_len,
                                        uint8_t *rx, uint16_t rx_capacity,
                                        uint16_t *rx_len);
ReturnCode nfc_poller_nfcv_apdu_exchange(const rfalNfcDevice *dev,
                                         const uint8_t *tx, uint16_t tx_len,
                                         uint8_t *rx, uint16_t rx_capacity,
                                         uint16_t *rx_len);
ReturnCode nfc_poller_raw_exchange(const rfalNfcDevice *dev,
                                   const uint8_t *tx, uint16_t tx_len,
                                   bool append_crc, uint32_t timeout,
                                   uint8_t *rx, uint16_t rx_capacity,
                                   uint16_t *rx_len);

/* --- Extern wrappers for static poller helpers --- */

/** Check if SAK indicates a MIFARE Classic variant */
bool nfc_poller_is_classic_sak(uint8_t sak);

/** Read all sectors of a MIFARE Classic card using key dictionary */
void nfc_poller_read_mfc(const rfalNfcDevice *dev);

/** Read Type 2 Tag (NTAG/Ultralight) pages */
void nfc_poller_read_t2t(const rfalNfcDevice *dev);

/** Send PWD_AUTH to NTAG/Ultralight; on success pack[2] is filled */
ReturnCode nfc_poller_pwd_auth(const uint8_t pwd[4], uint8_t pack[2]);
ReturnCode nfc_poller_t2t_write_linear(uint16_t page_count, bool i2c, uint16_t page,
                                       const uint8_t data[4], uint8_t *sector);

/** Write a bounded NDEF message to a Type 4 Tag, committing NLEN last. */
ReturnCode nfc_poller_t4t_write_ndef(const uint8_t *data, uint16_t length);

typedef enum {
    NFC_ULC_AUTH_NOT_ULC = 0,
    NFC_ULC_AUTH_FAILED,
    NFC_ULC_AUTH_SUCCESS,
} nfc_ulc_auth_result_t;

/** Detect Ultralight C and run a complete 3DES AUTH exchange. */
nfc_ulc_auth_result_t nfc_poller_ulc_authenticate(const uint8_t key[16]);

/** Use the custom session key when present, otherwise the public sample key;
 * retain the successful key for subsequent listener emulation. */
nfc_ulc_auth_result_t nfc_poller_ulc_authenticate_session(void);

/** Send GET_VERSION to NTAG; fills rxBuf with 8-byte version */
ReturnCode nfc_poller_get_version(uint8_t *rxBuf, uint16_t rxBufLen, uint16_t *rcvLen);

/** Capture supported MFU signature/counter/tearing metadata into the shared context. */
void nfc_poller_mfu_capture_metadata(const uint8_t *version, uint16_t version_len,
                                     bool authenticated);

#endif /* NFC_POLLER_H_ */