/* See COPYING.txt for license details. */

/*
 ******************************************************************************
 * nfc_poller.c - NFC Poller Mode (Reader/Card Reading)
 ******************************************************************************
 * 
 * [Purpose]
 * - Implements NFC-A reader functionality
 * - Detects and reads various NFC card types (T2T, MIFARE Classic, T4T)
 * - Performs card type identification and data reading
 * 
 * [State Machine]
 * NOTINIT → START_DISCOVERY → DISCOVERY
 * 
 * [Key Flow]
 * 1. ReadIni(): Initialize RFAL in poller mode
 *    - Configure discovery parameters (POLL_TECH_A)
 *    - Start rfalNfcDiscover()
 * 
 * 2. ReadCycle(): Main processing loop
 *    - START_DISCOVERY: Start discovery process
 *    - DISCOVERY: Poll for cards, handle activation
 * 
 * 3. Card Detection and Type Identification:
 *    - ISO14443A/NFC-A card detected
 *    - Analyze ATQA + SAK to determine card type:
 *      * MIFARE Classic (SAK=0x08/0x18): Use key dictionary attack
 *      * Type 2 Tag (T2T): Read NTAG/Ultralight
 *      * Type 4 Tag (T4T): ISO-DEP APDU exchange
 * 
 * 4. T2T Reading (m1_t2t_read_ntag()):
 *    - GET_VERSION (0x60): Get NTAG version info
 *    - READ (0x30): Read pages sequentially (0~135)
 *    - FAST_READ (0x3A): Read multiple pages at once
 *    - Save data to nfc_ctx and SD card (.nfc file)
 * 
 * [Card Type Detection]
 * - MIFARE Classic: ATQA=0x0400/0x4400, SAK=0x08 (1K) or 0x18 (4K)
 * - Type 2 Tag: ATQA=0x0044, SAK=0x00
 * - Type 4 Tag: ISO-DEP protocol
 * 
 ******************************************************************************
 */
#include "nfc_poller.h"
#include "nfc_poller_helpers.h"
#include "utils.h"
#include "rfal_nfc.h"
#include "rfal_t2t.h"
#include "rfal_isoDep.h"
#include "rfal_nfcv.h"
#include "rfal_st25tb.h"

#include "st25r3916.h"
#include "st25r3916_com.h"
#include "rfal_utils.h"

#include "rfal_analogConfig.h"
#include "rfal_rf.h"
#include "uiView.h"
#include "nfc_driver.h"
#include "nfc_poller.h"
#include "common/nfc_ctx.h"
#include "common/nfc_storage.h"
#include "m1_sdcard.h"
#include "m1_storage.h"
#include "m1_file_browser.h"
#include "common/nfc_fileio.h"
#include "logger.h"
#include "mfc_crypto1.h"
#include "nfc_ulc_auth.h"
#include "nfc_supported.h"
#include "m1_rng.h"
#include "mfc_layout.h"
#include "nfc_ntag.h"
#include "nfc_mfu_info.h"
#include "nfc_classify.h"
#include "nfc_card_info.h"
#include "nfc_felica.h"
#include "nfc_desfire.h"
#include "nfc_ndef_authoring.h"
#include "nfc_nfcv_raw.h"
#include "picopass/picopass_poller.h"
#include <stdio.h>

/* Card operations report status through the UI; omit trace logging in firmware. */
#undef platformLog
#define platformLog(...) ((void)0)

#define NOTINIT              0     /*!< Demo State:  Not initialized        */
#define START_DISCOVERY      1     /*!< Demo State:  Start Discovery        */
#define DISCOVERY            2     /*!< Demo State:  Discovery              */

/*
 ******************************************************************************
 * MIFARE CLASSIC Helper Functions
 ******************************************************************************
 */

#define MFC_USER_DICT_PATH "NFC/system/mf_classic_dict_user.nfc"
#define MFC_DICT_PATH      "NFC/system/mf_classic_dict.nfc"

static const char *const mfc_dict_paths[] = {
    MFC_USER_DICT_PATH,
    MFC_DICT_PATH,
};

/* Streaming key dictionary: reads one key at a time from SD card to avoid
 * allocating thousands of keys on the stack. */
typedef struct {
    nfcfio_t io;
    char     line[32];
    bool     is_open;
    uint8_t  source_index;
    uint16_t count;   /* Total keys counted (for logging) */
} mfc_key_iter_t;

static bool mfc_key_iter_open(mfc_key_iter_t *it);
static bool mfc_key_iter_next(mfc_key_iter_t *it, uint8_t key_out[MFC_KEY_LEN]);
static void mfc_key_iter_rewind(mfc_key_iter_t *it);
static void mfc_key_iter_close(mfc_key_iter_t *it);

extern uint8_t g_nfc_dump_buf[NFC_DUMP_BUF_SIZE];
extern uint8_t g_nfc_valid_bits[NFC_VALID_BITS_SIZE];

/*
 ******************************************************************************
 * LOCAL VARIABLES
 ******************************************************************************
 */

static rfalNfcDiscoverParam discParam;
static uint8_t              state = NOTINIT;
static bool                 multiSel;
static nfc_poll_profile_t   s_poll_profile = NFC_POLL_PROFILE_NORMAL;


/* NFC-A CE config */
/* 4-byte UIDs with first byte 0x08 would need random number for the subsequent 3 bytes.
 * 4-byte UIDs with first byte 0x*F are Fixed number, not unique, use for this demo
 * 7-byte UIDs need a manufacturer ID and need to assure uniqueness of the rest.*/

/*------------------------------------------------------------------------------------------*/
static void PollerNotif( rfalNfcState st );
static void m1_t2t_read_ntag(const rfalNfcDevice *dev) __attribute__((noinline));
static ReturnCode GetVersion_Ntag(uint8_t *rxBuf, uint16_t rxBufLen, uint16_t *rcvLen);
static uint16_t ntag_version_page_count(const uint8_t *version, uint16_t len);
static ReturnCode PwdAuth_Ntag(const uint8_t pwd[4], uint8_t pack[2]);
static void m1_nfcv_read(const rfalNfcDevice *dev);
static void m1_felica_read(const rfalNfcDevice *dev);
static void m1_st25tb_read(const rfalNfcDevice *dev);
static void m1_read_mifareclassic(const rfalNfcDevice *dev);
static void mfc_get_layout_from_sak(uint8_t sak, uint16_t *outSectors, uint16_t *outBlocks);
static uint16_t mfc_sector_to_first_block(uint16_t sector);
static void desfire_read_metadata(const rfalNfcDevice *dev);

/*------------------------------------------------------------------------------------------*/
#define SET_FAMILY(fmt, ...)  do { snprintf(NFC_Family, sizeof(NFC_Family), fmt, ##__VA_ARGS__); } while(0)

static ReturnCode t4t_apdu_transceive(const rfalNfcDevice *dev, const uint8_t *tx, uint16_t tx_len,
                                      uint8_t *rx, uint16_t rx_capacity, uint16_t *rx_len)
{
    static rfalIsoDepApduBufFormat tx_apdu;
    static rfalIsoDepApduBufFormat rx_apdu;
    static rfalIsoDepBufFormat tmp_buf;
    if (!dev || dev->rfInterface != RFAL_NFC_INTERFACE_ISODEP ||
        !tx || !rx || !rx_len || tx_len > sizeof(tx_apdu.apdu))
        return RFAL_ERR_PARAM;
    *rx_len = 0U;

    memcpy(tx_apdu.apdu, tx, tx_len);
    const rfalIsoDepInfo *info = &dev->proto.isoDep.info;
    rfalIsoDepApduTxRxParam param = {
        .txBuf = &tx_apdu,
        .txBufLen = tx_len,
        .rxBuf = &rx_apdu,
        .rxLen = rx_len,
        .tmpBuf = &tmp_buf,
        .FWT = info->FWT,
        .dFWT = info->dFWT,
        .FSx = info->FSx,
        .ourFSx = RFAL_ISODEP_DEFAULT_FSC,
        .DID = info->supDID ? info->DID : RFAL_ISODEP_NO_DID,
    };
    ReturnCode err = rfalIsoDepStartApduTransceive(param);
    if (err != RFAL_ERR_NONE) return err;
    for (uint8_t i = 0; i < 100; i++) {
        rfalNfcWorker();
        err = rfalIsoDepGetApduTransceiveStatus();
        if (err != RFAL_ERR_BUSY) break;
    }
    if (err == RFAL_ERR_NONE &&
        !nfc_copy_bounded(rx, rx_capacity, rx_apdu.apdu, *rx_len))
        return RFAL_ERR_PARAM;
    return err;
}

ReturnCode nfc_poller_t4t_apdu_exchange(const rfalNfcDevice *dev,
                                        const uint8_t *tx, uint16_t tx_len,
                                        uint8_t *rx, uint16_t rx_capacity,
                                        uint16_t *rx_len)
{
    return t4t_apdu_transceive(dev, tx, tx_len, rx, rx_capacity, rx_len);
}

ReturnCode nfc_poller_nfcv_apdu_exchange(const rfalNfcDevice *dev,
                                         const uint8_t *tx, uint16_t tx_len,
                                         uint8_t *rx, uint16_t rx_capacity,
                                         uint16_t *rx_len)
{
    if (dev == NULL || dev->type != RFAL_NFC_LISTEN_TYPE_NFCV || tx == NULL ||
        tx_len < 2U || rx == NULL || rx_len == NULL)
        return RFAL_ERR_PARAM;
    *rx_len = 0U;
    return rfalTransceiveBlockingTxRx((uint8_t *)tx, tx_len, rx, rx_capacity, rx_len,
                                      RFAL_TXRX_FLAGS_DEFAULT | RFAL_TXRX_FLAGS_NFCV_FLAG_MANUAL,
                                      RFAL_FDT_POLL_NFCV_POLLER);
}

ReturnCode nfc_poller_raw_exchange(const rfalNfcDevice *dev,
                                   const uint8_t *tx, uint16_t tx_len,
                                   bool append_crc, uint32_t timeout,
                                   uint8_t *rx, uint16_t rx_capacity,
                                   uint16_t *rx_len)
{
    uint8_t frame[258];
    uint16_t min_len = 1U;
    uint16_t (*crc_append)(uint8_t *, uint16_t, uint16_t);
    uint32_t flags = RFAL_TXRX_FLAGS_DEFAULT | RFAL_TXRX_FLAGS_CRC_TX_MANUAL |
                     RFAL_TXRX_FLAGS_CRC_RX_KEEP;
    ReturnCode err;
    if (dev == NULL || tx == NULL || tx_len == 0U || tx_len > 256U || rx == NULL || rx_len == NULL)
        return RFAL_ERR_PARAM;
    switch (dev->type) {
    case RFAL_NFC_LISTEN_TYPE_NFCA:
        crc_append = nfc_nfca_raw_append_crc;
        if (timeout == 0U) timeout = RFAL_FDT_LISTEN_NFCA_POLLER;
        break;
    case RFAL_NFC_LISTEN_TYPE_NFCB:
        crc_append = nfc_nfcv_raw_append_crc;
        if (timeout == 0U) timeout = NFC_NFCB_RAW_FDT_POLL_FC;
        break;
    case RFAL_NFC_LISTEN_TYPE_NFCF:
        crc_append = nfc_felica_raw_append_crc;
        flags |= RFAL_TXRX_FLAGS_CRC_RX_MANUAL;
        if (timeout == 0U) timeout = NFC_FELICA_RAW_FDT_POLL_FC;
        break;
    case RFAL_NFC_LISTEN_TYPE_NFCV:
        crc_append = nfc_nfcv_raw_append_crc;
        min_len = 2U;
        flags |= RFAL_TXRX_FLAGS_NFCV_FLAG_MANUAL;
        if (timeout == 0U) timeout = RFAL_FDT_POLL_NFCV_POLLER;
        break;
    default:
        return RFAL_ERR_PARAM;
    }
    if (tx_len < min_len)
        return RFAL_ERR_PARAM;
    if (append_crc) {
        memcpy(frame, tx, tx_len);
        tx_len = crc_append(frame, tx_len, sizeof(frame));
        tx = frame;
    }
    *rx_len = 0U;
    err = rfalTransceiveBlockingTxRx((uint8_t *)tx, tx_len, rx, rx_capacity, rx_len, flags, timeout);
    if (dev->type == RFAL_NFC_LISTEN_TYPE_NFCF && err == RFAL_ERR_NONE &&
        !nfc_felica_raw_crc_valid(rx, *rx_len))
        err = RFAL_ERR_CRC;
    return err;
}

ReturnCode nfc_poller_apdu_discovery_start(void)
{
    ReturnCode err = rfalNfcDiscover(&discParam);
    if (err == RFAL_ERR_NONE) {
        multiSel = false;
        state = DISCOVERY;
    }
    return err;
}

static ReturnCode t4t_native_transceive(const rfalNfcDevice *dev,
                                        const uint8_t *tx, uint16_t tx_len,
                                        uint8_t *rx, uint16_t rx_capacity, uint16_t *rx_len)
{
    static rfalIsoDepBufFormat tx_buf;
    static rfalIsoDepBufFormat rx_buf;
    if (!dev || dev->rfInterface != RFAL_NFC_INTERFACE_ISODEP || !tx || !rx || !rx_len ||
        tx_len > sizeof(tx_buf.inf))
        return RFAL_ERR_PARAM;
    memcpy(tx_buf.inf, tx, tx_len);
    const rfalIsoDepInfo *info = &dev->proto.isoDep.info;
    bool chained = false;
    rfalIsoDepTxRxParam param = {
        .txBuf = &tx_buf, .txBufLen = tx_len, .isTxChaining = false,
        .rxBuf = &rx_buf, .rxLen = rx_len, .isRxChaining = &chained,
        .FWT = info->FWT, .dFWT = info->dFWT, .ourFSx = RFAL_ISODEP_DEFAULT_FSC,
        .FSx = info->FSx, .DID = info->supDID ? info->DID : RFAL_ISODEP_NO_DID,
    };
    ReturnCode err = rfalIsoDepStartTransceive(param);
    if (err != RFAL_ERR_NONE) return err;
    for (uint8_t i = 0; i < 100; i++) {
        rfalNfcWorker();
        err = rfalIsoDepGetTransceiveStatus();
        if (err != RFAL_ERR_BUSY) break;
    }
    if (err != RFAL_ERR_NONE || chained) return RFAL_ERR_PARAM;
    return nfc_copy_bounded(rx, rx_capacity, rx_buf.inf, *rx_len) ?
           RFAL_ERR_NONE : RFAL_ERR_PARAM;
}

static bool t4t_status_success(const uint8_t *rx, uint16_t rx_len)
{
    return rx_len >= 2 && rx[rx_len - 2] == 0x90 && rx[rx_len - 1] == 0x00;
}

static ReturnCode desfire_native_command_payload(const rfalNfcDevice *dev, uint8_t command,
                                                 const uint8_t *payload, uint8_t payload_len,
                                                 uint8_t *rx, uint16_t rx_capacity,
                                                 uint16_t *rx_len)
{
    uint8_t tx[NFC_DESFIRE_AES_REQUEST_SIZE + 6U];
    if (payload_len > sizeof(tx) - 6U || (payload_len > 0 && !payload))
        return RFAL_ERR_PARAM;
    tx[0] = 0x90;
    tx[1] = command;
    tx[2] = 0x00;
    tx[3] = 0x00;
    tx[4] = payload_len;
    uint16_t tx_len = 5;
    if (payload_len > 0) {
        memcpy(&tx[5], payload, payload_len);
        tx[5 + payload_len] = 0x00;
        tx_len += (uint16_t)payload_len + 1U;
    }
    return t4t_apdu_transceive(dev, tx, tx_len, rx, rx_capacity, rx_len);
}

static ReturnCode desfire_native_command(const rfalNfcDevice *dev, uint8_t command,
                                         uint8_t *rx, uint16_t rx_capacity,
                                         uint16_t *rx_len)
{
    return desfire_native_command_payload(dev, command, NULL, 0, rx, rx_capacity, rx_len);
}

static uint8_t nxp_read_version(const rfalNfcDevice *dev,
                                uint8_t version[NFC_DESFIRE_VERSION_SIZE + 1U], bool wrapped)
{
    static const uint8_t chunk_sizes[] = {7U, 8U, 13U};
    static const uint8_t chunk_offsets[] = {0U, 7U, 15U};
    static const uint8_t statuses[] = {0xAF, 0xAF, 0x00};
    uint8_t response[260];
    version[NFC_DESFIRE_VERSION_SIZE] = 0;
    for (uint8_t i = 0; i < 3U; i++) {
        uint8_t command = i == 0 ? 0x60 : 0xAF;
        uint16_t rx_len = 0;
        ReturnCode err = wrapped ?
            desfire_native_command(dev, command, response, sizeof(response), &rx_len) :
            t4t_native_transceive(dev, &command, 1U, response, 16U, &rx_len);
        uint16_t status_len = wrapped ? 2U : 1U;
        if (err != RFAL_ERR_NONE || rx_len < status_len) return 0;
        uint16_t data_len = rx_len - status_len;
        if ((data_len != chunk_sizes[i] && !(wrapped && i == 2U && data_len == 14U)) ||
            (wrapped && (response[data_len] != 0x91 || response[data_len + 1U] != statuses[i])) ||
            (!wrapped && response[data_len] != statuses[i]))
            return 0;
        memcpy(&version[chunk_offsets[i]], response, data_len);
        m1_wdt_reset();
    }
    return NFC_DESFIRE_VERSION_SIZE;
}

uint8_t nfc_poller_nxp_read_version(const rfalNfcDevice *dev,
                                    uint8_t version[29], bool wrapped)
{
    return nxp_read_version(dev, version, wrapped);
}

static bool desfire_read_key_settings(const rfalNfcDevice *dev, uint8_t *flags,
                                      uint8_t *max_keys, uint8_t *key_type)
{
    uint8_t response[4];
    uint16_t rx_len = 0;
    ReturnCode err = desfire_native_command(dev, 0x45, response, sizeof(response), &rx_len);
    return err == RFAL_ERR_NONE && rx_len == sizeof(response) && response[2] == 0x91 &&
           response[3] == 0x00 &&
           nfc_desfire_key_settings_parse(response, 2, flags, max_keys, key_type);
}

static void desfire_read_key_versions(const rfalNfcDevice *dev, uint8_t max_keys,
                                      uint8_t *versions, uint8_t *version_count)
{
    *version_count = 0;
    if (max_keys > NFC_DESFIRE_KEY_MAX) max_keys = NFC_DESFIRE_KEY_MAX;
    for (uint8_t key = 0; key < max_keys; key++) {
        uint8_t response[3];
        uint16_t rx_len = 0;
        ReturnCode err = desfire_native_command_payload(dev, 0x64, &key, 1, response, sizeof(response), &rx_len);
        if (err != RFAL_ERR_NONE || rx_len != sizeof(response) || response[1] != 0x91 ||
            response[2] != 0x00 ||
            !nfc_desfire_key_version_parse(response, 1, &versions[key]))
            break;
        (*version_count)++;
        m1_wdt_reset();
    }
}

static bool desfire_authenticate_ex(const rfalNfcDevice *dev, uint8_t key_number,
                                    uint8_t command, const uint8_t *key, uint8_t key_size)
{
    uint8_t response[10];
    uint16_t rx_len = 0;
    if (desfire_native_command_payload(dev, command, &key_number, 1, response, sizeof(response), &rx_len) !=
            RFAL_ERR_NONE ||
        rx_len != sizeof(response) || response[8] != 0x91 || response[9] != 0xAF)
        return false;

    uint8_t rnd_a[NFC_ULC_AUTH_BLOCK_SIZE];
    for (uint8_t i = 0; i < sizeof(rnd_a); i++) rnd_a[i] = (uint8_t)m1_rng_get();
    nfc_ulc_auth_session_t session;
    uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE];
    nfc_ulc_auth_session_init(&session, rnd_a);
    if (!nfc_ulc_auth_request_ex(&session, key, key_size, response, request))
        return false;

    rx_len = 0;
    if (desfire_native_command_payload(dev, 0xAF, request, sizeof(request),
                                       response, sizeof(response), &rx_len) != RFAL_ERR_NONE ||
        rx_len != sizeof(response) || response[8] != 0x91 || response[9] != 0x00)
        return false;
    return nfc_ulc_auth_verify_ex(&session, key, key_size, response);
}

static bool desfire_authenticate(const rfalNfcDevice *dev, uint8_t key_number,
                                 uint8_t command, const uint8_t key[NFC_ULC_AUTH_KEY_SIZE])
{
    return desfire_authenticate_ex(dev, key_number, command, key, NFC_ULC_AUTH_KEY_SIZE);
}

static bool desfire_authenticate_aes(const rfalNfcDevice *dev,
                                     const uint8_t key[NFC_DESFIRE_AES_KEY_SIZE])
{
    uint8_t response[NFC_DESFIRE_AES_BLOCK_SIZE + 2U];
    uint16_t rx_len = 0;
    uint8_t key_number = 0;
    if (desfire_native_command_payload(dev, 0xAA, &key_number, 1U, response, sizeof(response), &rx_len) !=
            RFAL_ERR_NONE || rx_len != sizeof(response) ||
        response[NFC_DESFIRE_AES_BLOCK_SIZE] != 0x91 ||
        response[NFC_DESFIRE_AES_BLOCK_SIZE + 1U] != 0xAF)
        return false;

    uint8_t random_a[NFC_DESFIRE_AES_BLOCK_SIZE];
    for (uint8_t i = 0; i < sizeof(random_a); i++) random_a[i] = (uint8_t)m1_rng_get();
    nfc_desfire_aes_session_t session;
    uint8_t request[NFC_DESFIRE_AES_REQUEST_SIZE];
    nfc_desfire_aes_session_init(&session, random_a);
    if (!nfc_desfire_aes_request(&session, key, response, request)) return false;

    rx_len = 0;
    if (desfire_native_command_payload(dev, 0xAF, request, sizeof(request),
                                       response, sizeof(response), &rx_len) != RFAL_ERR_NONE ||
        rx_len != sizeof(response) || response[NFC_DESFIRE_AES_BLOCK_SIZE] != 0x91 ||
        response[NFC_DESFIRE_AES_BLOCK_SIZE + 1U] != 0x00)
        return false;
    return nfc_desfire_aes_verify(&session, key, response);
}

static bool desfire_authenticate_any(const rfalNfcDevice *dev, const uint8_t *key,
                                     uint8_t key_size)
{
    bool authenticated = desfire_authenticate(dev, 0, 0x1A, key);
    if (!authenticated && key_size == NFC_ULC_AUTH_KEY_SIZE_3KEY)
        authenticated = desfire_authenticate_ex(dev, 0, 0x1A, key, key_size);
    if (!authenticated)
        authenticated = desfire_authenticate_ex(
            dev, 0, 0x0A, key, NFC_ULC_AUTH_KEY_SIZE_SINGLE);
    if (!authenticated)
        authenticated = desfire_authenticate_aes(dev, key);
    return authenticated;
}

static bool desfire_read_file_chunk(const rfalNfcDevice *dev, uint8_t command,
                                    const uint8_t *request, uint8_t request_len,
                                    uint8_t *dest, uint16_t data_len)
{
    uint8_t response[NFC_DESFIRE_READ_CHUNK + 2U];
    uint16_t rx_len = 0;
    if (data_len == 0 || data_len > NFC_DESFIRE_READ_CHUNK ||
        desfire_native_command_payload(dev, command, request, request_len,
                                       response, sizeof(response), &rx_len) != RFAL_ERR_NONE ||
        rx_len != data_len + 2U || response[data_len] != 0x91 ||
        response[data_len + 1U] != 0x00)
        return false;
    memcpy(dest, response, data_len);
    m1_wdt_reset();
    return true;
}

static uint16_t desfire_read_file_data(const rfalNfcDevice *dev, uint8_t file_id,
                                       const nfc_desfire_file_settings_info_t *settings,
                                       uint8_t *dest, uint16_t capacity)
{
    if (capacity > NFC_DESFIRE_FILE_DATA_MAX) capacity = NFC_DESFIRE_FILE_DATA_MAX;
    if (settings->type == 2) {
        uint8_t request[] = {file_id};
        if (capacity < 4U) return 0;
        return desfire_read_file_chunk(dev, 0x6C, request, sizeof(request), dest, 4) ? 4 : 0;
    }
    if (settings->type > 2) {
        uint16_t total = 0;
        uint16_t first = 0;
        while (first < settings->record_count) {
            uint16_t records = 0;
            uint16_t bytes = nfc_desfire_record_chunk(settings, first, capacity - total, &records);
            if (bytes == 0) break;
            uint8_t request[7];
            if (!nfc_desfire_read_data_request(file_id, first, records, request) ||
                !desfire_read_file_chunk(dev, 0xBB, request, sizeof(request), dest + total, bytes))
                return 0;
            first += records;
            total += bytes;
        }
        return total;
    }

    uint16_t total = 0;
    while (total < settings->size && total < capacity) {
        uint32_t remaining = settings->size - total;
        uint16_t available = capacity - total;
        uint16_t chunk = remaining < available ? (uint16_t)remaining : available;
        if (chunk > NFC_DESFIRE_READ_CHUNK) chunk = NFC_DESFIRE_READ_CHUNK;
        uint8_t request[7];
        if (!nfc_desfire_read_data_request(file_id, total, chunk, request) ||
            !desfire_read_file_chunk(dev, 0xBD, request, sizeof(request), dest + total, chunk))
            return 0;
        total += chunk;
    }
    return total;
}

static void desfire_read_metadata(const rfalNfcDevice *dev)
{
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    if (!ctx) return;
    ctx->desfire.version_valid = false;
    ctx->desfire.app_count = 0;
    ctx->desfire.free_valid = false;
    ctx->desfire.key_valid = false;
    ctx->desfire.key_version_count = 0;
    ctx->desfire.data_bytes = 0;
    memset(ctx->desfire.file_data_lengths, 0, sizeof(ctx->desfire.file_data_lengths));
    ctx->desfire.app_key_valid = 0;
    memset(ctx->desfire.app_key_version_counts, 0,
           sizeof(ctx->desfire.app_key_version_counts));
    memset(ctx->desfire.file_counts, 0, sizeof(ctx->desfire.file_counts));
    memset(ctx->desfire.file_settings_len, 0, sizeof(ctx->desfire.file_settings_len));

    uint8_t response[260];
    nfc_desfire_version_info_t parsed;
    ctx->desfire.version_valid = nfc_desfire_version_parse(
        ctx->desfire.version, NFC_DESFIRE_VERSION_SIZE, &parsed);

    static const uint8_t default_key[NFC_ULC_AUTH_KEY_SIZE_3KEY] = {0};
    uint8_t custom_key[NFC_ULC_AUTH_KEY_SIZE_3KEY];
    uint8_t auth_key_size = nfc_ctx_get_auth_key_sized(
        custom_key, sizeof(custom_key), NFC_AUTH_KEY_DESFIRE);
    const uint8_t *auth_key = auth_key_size != 0U ? custom_key : default_key;
    if (auth_key_size == 0U) auth_key_size = sizeof(default_key);
    desfire_authenticate_any(dev, auth_key, auth_key_size);

    uint16_t rx_len = 0;
    ReturnCode err = desfire_native_command(dev, 0x6A, response, sizeof(response), &rx_len);
    if (err == RFAL_ERR_NONE && rx_len >= 2U &&
        response[rx_len - 2U] == 0x91 && response[rx_len - 1U] == 0x00) {
        size_t count = 0;
        if (nfc_desfire_app_ids_parse(response, rx_len - 2U,
                                      ctx->desfire.app_ids, &count))
            ctx->desfire.app_count = (uint8_t)count;
    }

    rx_len = 0;
    err = desfire_native_command(dev, 0x6E, response, sizeof(response), &rx_len);
    if (err == RFAL_ERR_NONE && rx_len == 5U && response[3] == 0x91 &&
        response[4] == 0x00)
        ctx->desfire.free_valid = nfc_desfire_free_memory_parse(
            response, 3, &ctx->desfire.free_bytes);

    ctx->desfire.key_valid = desfire_read_key_settings(
        dev, &ctx->desfire.key_flags, &ctx->desfire.max_keys, &ctx->desfire.key_type);
    if (ctx->desfire.key_valid)
        desfire_read_key_versions(dev, ctx->desfire.max_keys, ctx->desfire.key_versions,
                                  &ctx->desfire.key_version_count);

    for (uint8_t app = 0; app < ctx->desfire.app_count; app++) {
        rx_len = 0;
        err = desfire_native_command_payload(dev, 0x5A, ctx->desfire.app_ids[app],
                                             NFC_DESFIRE_APP_ID_SIZE, response, sizeof(response), &rx_len);
        if (err != RFAL_ERR_NONE || rx_len != 2U || response[0] != 0x91 ||
            response[1] != 0x00) {
            m1_wdt_reset();
            continue;
        }

        bool key0_authenticated = desfire_authenticate_any(dev, auth_key, auth_key_size);
        if (desfire_read_key_settings(dev, &ctx->desfire.app_key_flags[app],
                                      &ctx->desfire.app_max_keys[app],
                                      &ctx->desfire.app_key_types[app])) {
            ctx->desfire.app_key_valid |= (uint8_t)(1U << app);
            desfire_read_key_versions(dev, ctx->desfire.app_max_keys[app],
                                      ctx->desfire.app_key_versions[app],
                                      &ctx->desfire.app_key_version_counts[app]);
        }

        rx_len = 0;
        err = desfire_native_command(dev, 0x6F, response, sizeof(response), &rx_len);
        size_t file_count = 0;
        if (err != RFAL_ERR_NONE || rx_len < 2U || response[rx_len - 2U] != 0x91 ||
            response[rx_len - 1U] != 0x00 ||
            !nfc_desfire_file_ids_parse(response, rx_len - 2U,
                                        ctx->desfire.file_ids[app], &file_count)) {
            m1_wdt_reset();
            continue;
        }
        ctx->desfire.file_counts[app] = (uint8_t)file_count;

        for (uint8_t file = 0; file < ctx->desfire.file_counts[app]; file++) {
            uint8_t file_id = ctx->desfire.file_ids[app][file];
            rx_len = 0;
            err = desfire_native_command_payload(dev, 0xF5, &file_id, 1, response, sizeof(response), &rx_len);
            if (err == RFAL_ERR_NONE && rx_len >= 2U && response[rx_len - 2U] == 0x91 &&
                response[rx_len - 1U] == 0x00) {
                nfc_desfire_file_settings_info_t settings;
                uint16_t settings_len = rx_len - 2U;
                if (nfc_desfire_file_settings_parse(response, settings_len, &settings)) {
                    memcpy(ctx->desfire.file_settings[app][file], response, settings_len);
                    ctx->desfire.file_settings_len[app][file] = (uint8_t)settings_len;
                    if (nfc_desfire_file_data_readable(&settings, key0_authenticated) &&
                        ctx->desfire.data_bytes < NFC_DUMP_BUF_SIZE) {
                        uint16_t data_offset = ctx->desfire.data_bytes;
                        uint16_t data_len = desfire_read_file_data(
                            dev, file_id, &settings, &g_nfc_dump_buf[data_offset],
                            NFC_DUMP_BUF_SIZE - data_offset);
                        if (data_len > 0) {
                            ctx->desfire.file_data_offsets[app][file] = data_offset;
                            ctx->desfire.file_data_lengths[app][file] = data_len;
                            ctx->desfire.data_bytes += data_len;
                        }
                    }
                }
            }
            m1_wdt_reset();
        }
    }
    nfc_ctx_clear_auth_key();
    memset(custom_key, 0, sizeof(custom_key));
}

static bool m1_emv_get_data(const rfalNfcDevice *dev, uint16_t tag,
                            nfc_emv_application_t *app, uint8_t *io)
{
    const uint8_t command[] = {0x80, 0xCA, (uint8_t)(tag >> 8), (uint8_t)tag, 0x00};
    uint16_t rx_len = 0;
    return t4t_apdu_transceive(dev, command, sizeof(command), io, sizeof(io), &rx_len) == RFAL_ERR_NONE &&
           nfc_emv_response_parse(io, rx_len, app);
}

static bool m1_emv_read_record(const rfalNfcDevice *dev, uint8_t sfi, uint8_t record,
                               nfc_emv_application_t *app, uint8_t *io)
{
    const uint8_t command[] = {0x00, 0xB2, record, (uint8_t)((sfi << 3) | 0x04), 0x00};
    uint16_t rx_len = 0;
    return t4t_apdu_transceive(dev, command, sizeof(command), io, sizeof(io), &rx_len) == RFAL_ERR_NONE &&
           nfc_emv_response_parse(io, rx_len, app);
}

static bool m1_emv_read(const rfalNfcDevice *dev)
{
    static const uint8_t select_ppse[] = {
        0x00, 0xA4, 0x04, 0x00, 0x0E,
        0x32, 0x50, 0x41, 0x59, 0x2E, 0x53, 0x59,
        0x53, 0x2E, 0x44, 0x44, 0x46, 0x30, 0x31, 0x00,
    };
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    memset(&ctx->emv, 0, sizeof(ctx->emv));
    ctx->emv.pin_try_counter = 0xFFU;
    uint8_t io[262];
    uint16_t rx_len = 0;
    if (t4t_apdu_transceive(dev, select_ppse, sizeof(select_ppse), io, sizeof(io), &rx_len) != RFAL_ERR_NONE ||
        !nfc_emv_response_parse(io, rx_len, &ctx->emv) ||
        !(ctx->emv.present & NFC_EMV_FIELD_AID))
        return false;

    ctx->head.family = M1NFC_FAM_EMV;
    uint8_t aid_len = ctx->emv.aid_len;
    io[0] = 0x00;
    io[1] = 0xA4;
    io[2] = 0x04;
    io[3] = 0x00;
    io[4] = aid_len;
    memcpy(&io[5], ctx->emv.aid, aid_len);
    io[5U + aid_len] = 0;
    rx_len = 0;
    if (t4t_apdu_transceive(dev, io, aid_len + 6U, io, sizeof(io), &rx_len) == RFAL_ERR_NONE)
        nfc_emv_response_parse(io, rx_len, &ctx->emv);

    rx_len = 0;
    uint16_t gpo_len = 0;
    if (nfc_emv_build_gpo(ctx->emv.pdol,
                          (ctx->emv.present & NFC_EMV_FIELD_PDOL) ? ctx->emv.pdol_len : 0,
                          io, sizeof(io), &gpo_len) &&
        t4t_apdu_transceive(dev, io, gpo_len, io, sizeof(io), &rx_len) == RFAL_ERR_NONE)
        nfc_emv_response_parse(io, rx_len, &ctx->emv);

    uint8_t records = 0;
    uint16_t records_read = 0;
    for (uint16_t i = 0; i + 4U <= ctx->emv.afl_len && records < 32U &&
         !(ctx->emv.present & NFC_EMV_FIELD_PAN); i += 4U) {
        uint8_t sfi = ctx->emv.afl[i] >> 3;
        uint8_t first = ctx->emv.afl[i + 1U];
        uint8_t last = ctx->emv.afl[i + 2U];
        if (sfi == 0 || first == 0 || first > last) continue;
        uint8_t record = first;
        while (record <= last && records < 32U) {
            if (!m1_emv_read_record(dev, sfi, record, &ctx->emv, io))
                goto extra;
            records++;
            if (sfi >= 2U && sfi <= 3U && record <= 5U)
                records_read |= (uint16_t)(1U << (record + (sfi - 2U) * 8U));
            m1_wdt_reset();
            if (ctx->emv.present & NFC_EMV_FIELD_PAN) break;
            record++;
        }
    }

extra:
    m1_emv_get_data(dev, 0x9F13, &ctx->emv, io);
    m1_emv_get_data(dev, 0x9F17, &ctx->emv, io);
    if ((ctx->emv.present & NFC_EMV_FIELD_LOG_ENTRY) && ctx->emv.log_sfi &&
        ctx->emv.log_records &&
        m1_emv_get_data(dev, 0x9F4F, &ctx->emv, io) &&
        (ctx->emv.present & NFC_EMV_FIELD_LOG_FORMAT)) {
        uint8_t count = ctx->emv.log_records;
        if (count > NFC_EMV_TRANSACTION_MAX) count = NFC_EMV_TRANSACTION_MAX;
        for (uint8_t record = 1; record <= count; record++) {
            const uint8_t command[] = {
                0x00, 0xB2, record, (uint8_t)((ctx->emv.log_sfi << 3) | 0x04), 0x00,
            };
            rx_len = 0;
            if (t4t_apdu_transceive(dev, command, sizeof(command), io, sizeof(io), &rx_len) !=
                    RFAL_ERR_NONE || rx_len < 2U ||
                io[rx_len - 2U] != 0x90U || io[rx_len - 1U] != 0x00U)
                break;
            if (!nfc_emv_log_decode(io, rx_len - 2U, ctx->emv.log_format,
                                    ctx->emv.log_format_len,
                                    &ctx->emv.transactions[ctx->emv.transaction_count]))
                break;
            ctx->emv.transaction_count++;
            m1_wdt_reset();
        }
    }

    if (!(ctx->emv.present & NFC_EMV_FIELD_CARDHOLDER)) {
        for (uint8_t sfi = 2U; sfi <= 3U && !(ctx->emv.present & NFC_EMV_FIELD_CARDHOLDER); sfi++) {
            for (uint8_t record = 1U; record <= 5U; record++) {
                if (records_read & (1U << (record + (sfi - 2U) * 8U))) continue;
                if (!m1_emv_read_record(dev, sfi, record, &ctx->emv, io)) goto done;
                m1_wdt_reset();
                if (ctx->emv.present & NFC_EMV_FIELD_CARDHOLDER) break;
            }
        }
    }
done:
    nfc_ctx_refresh_ui();
    return true;
}

static void m1_t4t_read_ndef(const rfalNfcDevice *dev)
{
    static const uint8_t select_app[] = {
        0x00, 0xA4, 0x04, 0x00, 0x07, 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01,
    };
    static const uint8_t select_ndef[] = {0x00, 0xA4, 0x00, 0x00, 0x02, 0xE1, 0x04};
    uint8_t rx[260];
    uint16_t rx_len = 0;

    if (t4t_apdu_transceive(dev, select_app, sizeof(select_app), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
        !t4t_status_success(rx, rx_len))
        return;
    if (t4t_apdu_transceive(dev, select_ndef, sizeof(select_ndef), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
        !t4t_status_success(rx, rx_len))
        return;

    const uint8_t read_len[] = {0x00, 0xB0, 0x00, 0x00, 0x02};
    if (t4t_apdu_transceive(dev, read_len, sizeof(read_len), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
        rx_len < 4 || !t4t_status_success(rx, rx_len))
        return;

    uint16_t ndef_len = ((uint16_t)rx[0] << 8) | rx[1];
    if (ndef_len > NFC_T2T_NDEF_MAX_LEN) ndef_len = NFC_T2T_NDEF_MAX_LEN;
    uint16_t offset = 0;
    while (offset < ndef_len) {
        uint8_t read_cmd[] = {0x00, 0xB0, (uint8_t)(offset >> 8), (uint8_t)offset, 0x20};
        uint16_t chunk = ndef_len - offset;
        if (chunk > 32) chunk = 32;
        read_cmd[4] = (uint8_t)chunk;
        if (t4t_apdu_transceive(dev, read_cmd, sizeof(read_cmd), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
            rx_len != chunk + 2 || !t4t_status_success(rx, rx_len))
            return;
        memcpy(&g_nfc_dump_buf[offset], rx, chunk);
        offset += chunk;
    }
    nfc_ctx_set_t2t_ndef(g_nfc_dump_buf, ndef_len);
}

ReturnCode nfc_poller_t4t_write_ndef(const uint8_t *data, uint16_t length)
{
    static const uint8_t select_app[] = {
        0x00, 0xA4, 0x04, 0x00, 0x07, 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01,
    };
    static const uint8_t select_cc[] = {0x00, 0xA4, 0x00, 0x00, 0x02, 0xE1, 0x03};
    static const uint8_t select_ndef[] = {0x00, 0xA4, 0x00, 0x00, 0x02, 0xE1, 0x04};
    static const uint8_t read_cc[] = {0x00, 0xB0, 0x00, 0x00, 0x0F};
    if (!data || length == 0) return RFAL_ERR_PARAM;

    rfalNfcDevice *dev = NULL;
    ReturnCode err = rfalNfcGetActiveDevice(&dev);
    if (err != RFAL_ERR_NONE) return err;
    uint8_t rx[260];
    uint16_t rx_len = 0;
    if (t4t_apdu_transceive(dev, select_app, sizeof(select_app), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
        !t4t_status_success(rx, rx_len))
        return RFAL_ERR_PROTO;
    rx_len = 0;
    if (t4t_apdu_transceive(dev, select_cc, sizeof(select_cc), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
        !t4t_status_success(rx, rx_len))
        return RFAL_ERR_PROTO;
    rx_len = 0;
    if (t4t_apdu_transceive(dev, read_cc, sizeof(read_cc), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
        rx_len != 17U || !t4t_status_success(rx, rx_len) ||
        !nfc_ndef_t4t_write_capacity(rx, 15U, length))
        return RFAL_ERR_PARAM;
    uint16_t max_write = ((uint16_t)rx[5] << 8) | rx[6];
    if (max_write == 0) return RFAL_ERR_PARAM;

    rx_len = 0;
    if (t4t_apdu_transceive(dev, select_ndef, sizeof(select_ndef), rx, sizeof(rx), &rx_len) != RFAL_ERR_NONE ||
        !t4t_status_success(rx, rx_len))
        return RFAL_ERR_PROTO;
    uint16_t offset = 0;
    while (offset < length) {
        uint16_t chunk = length - offset;
        if (chunk > 32U) chunk = 32U;
        if (chunk > max_write) chunk = max_write;
        uint16_t file_offset = offset + 2U;
        uint8_t update[37] = {0x00, 0xD6, (uint8_t)(file_offset >> 8),
                              (uint8_t)file_offset, (uint8_t)chunk};
        memcpy(&update[5], data + offset, chunk);
        rx_len = 0;
        err = t4t_apdu_transceive(dev, update, chunk + 5U, rx, sizeof(rx), &rx_len);
        if (err != RFAL_ERR_NONE || !t4t_status_success(rx, rx_len))
            return err == RFAL_ERR_NONE ? RFAL_ERR_PROTO : err;
        offset += chunk;
        m1_wdt_reset();
    }

    uint8_t commit_len[] = {0x00, 0xD6, 0x00, 0x00, 0x02,
                            (uint8_t)(length >> 8), (uint8_t)length};
    rx_len = 0;
    err = t4t_apdu_transceive(dev, commit_len, sizeof(commit_len), rx, sizeof(rx), &rx_len);
    return err == RFAL_ERR_NONE && !t4t_status_success(rx, rx_len) ? RFAL_ERR_PROTO : err;
}

/* Magic card (Gen1A) detection: Send backdoor command 0x40 then 0x43 */
static bool mfclassic_is_magic_backdoor_supported(void)
{
    /* Gen1A detection requires sending raw short frames (0x40, 0x43) outside
     * of normal ISO14443A framing. The ST25R3916 can do 7-bit frames via
     * RFAL but it requires the card to be in HALT state first. For now,
     * this is best-effort — we attempt it but don't block on failure. */
    uint8_t txBuf[1];
    uint8_t rxBuf[4];
    uint16_t rcvLen = 0;

    /* Send HALT first */
    txBuf[0] = 0x50;
    rfalTransceiveBlockingTxRx(txBuf, 1, rxBuf, sizeof(rxBuf),
                               &rcvLen, RFAL_TXRX_FLAGS_DEFAULT,
                               rfalConvMsTo1fc(5));

    /* Send magic backdoor wakeup: 0x40 as 7-bit short frame */
    txBuf[0] = 0x40;
    rcvLen = 0;
    ReturnCode err = rfalTransceiveBlockingTxRx(
        txBuf, 1, rxBuf, sizeof(rxBuf), &rcvLen,
        (uint32_t)(RFAL_TXRX_FLAGS_CRC_TX_MANUAL | RFAL_TXRX_FLAGS_CRC_RX_KEEP),
        rfalConvMsTo1fc(5));

    if (err != RFAL_ERR_NONE || rcvLen < 1)
        return false;

    /* If we got an ACK (0x0A, 4-bit), send 0x43 */
    if ((rxBuf[0] & 0x0F) == 0x0A) {
        txBuf[0] = 0x43;
        rcvLen = 0;
        err = rfalTransceiveBlockingTxRx(
            txBuf, 1, rxBuf, sizeof(rxBuf), &rcvLen,
            (uint32_t)(RFAL_TXRX_FLAGS_CRC_TX_MANUAL | RFAL_TXRX_FLAGS_CRC_RX_KEEP),
            rfalConvMsTo1fc(5));
        if (err == RFAL_ERR_NONE && rcvLen >= 1 && (rxBuf[0] & 0x0F) == 0x0A) {
            return true;
        }
    }

    return false;
}
/*============================================================================*/
/**
 * @brief nfc_a_fill_uid_and_family - Fill NFC-A UID and Family (SAK/ATQA priority → type as auxiliary)
 * 
 * Fills UID and Family information for NFC-A devices based on SAK/ATQA values,
 * with device type as auxiliary information.
 * 
 * @param[in] dev Pointer to rfalNfcDevice (type=RFAL_NFC_LISTEN_TYPE_NFCA)
 * @retval None
 */
/*============================================================================*/
static void nfc_a_fill_uid_and_family(const rfalNfcDevice *dev)
{
    const rfalNfcaListenDevice* a = &dev->dev.nfca;

    /* Fill UID */
    NFC_ID_LEN = dev->nfcidLen > sizeof(NFC_ID) ? sizeof(NFC_ID) : dev->nfcidLen;
    memset(NFC_ID, 0, sizeof(NFC_ID));
    ST_MEMCPY(NFC_ID, dev->nfcid, NFC_ID_LEN);
    strcpy(NFC_UID, hex2Str(dev->nfcid, NFC_ID_LEN));

    /* Extract ATQA/SAK */
    const uint8_t sak   = a->selRes.sak;
    const uint8_t atqa0 = a->sensRes.anticollisionInfo;  /* ATQA LSB */
    const uint8_t atqa1 = a->sensRes.platformInfo;       /* ATQA MSB */
    const rfalNfcaListenDeviceType t = a->type;

    NFC_ATQA[0] = (char)atqa0;
    NFC_ATQA[1] = (char)atqa1;
    NFC_SAK = (char)sak;


    /* 1) MIFARE Classic / Plus variants — classify by SAK */
    if (mfc_is_classic_sak(sak)) {
        SET_FAMILY("%s", nfc_sak_type_str(sak, nfc_ctx_get()->head.a.atqa));
        return;
    }

    /* 2) Type 4A / NXP native cards — SAK bit 5 set (0x20) */
    if (sak == 0x20 || t == RFAL_NFCA_T4T || t == RFAL_NFCA_T4T_NFCDEP) {
        nfc_run_ctx_t *ctx = nfc_ctx_get();
        uint8_t version_len = nxp_read_version(dev, ctx->desfire.version, true);
        ctx->desfire.version_valid = version_len == NFC_DESFIRE_VERSION_SIZE;
        nfc_mfc_plus_info_t plus;
        bool plus_ev = nfc_mfc_plus_ev_identify(ctx->desfire.version, version_len, sak, &plus);
        if (!plus_ev && version_len == 0) {
            version_len = nxp_read_version(dev, ctx->desfire.version, false);
            ctx->desfire.version_valid = version_len == NFC_DESFIRE_VERSION_SIZE;
            plus_ev = nfc_mfc_plus_ev_identify(ctx->desfire.version, version_len, sak, &plus);
        }
        const char *ntag4xx = ntag4xx_type_name(ctx->desfire.version, version_len);
        if (ntag4xx) {
            SET_FAMILY("%s", ntag4xx);
            ctx->head.family = M1NFC_FAM_NTAG4XX;
        } else if (plus_ev) {
            SET_FAMILY("MIFARE Plus %s", nfc_mfc_plus_type_name(plus.type));
            ctx->head.family = M1NFC_FAM_T4T;
        } else if (ctx->desfire.version_valid) {
            SET_FAMILY("MIFARE DESFire (Type 4A)");
            ctx->head.family = M1NFC_FAM_DESFIRE;
            desfire_read_metadata(dev);
        } else if (m1_emv_read(dev)) {
            SET_FAMILY("EMV");
        } else {
            SET_FAMILY("Type 4A (ISO-DEP)");
            ctx->head.family = M1NFC_FAM_T4T;
        }
        return;
    }

    /* 3) Ultralight/NTAG — SAK=0x00 with T2T type, or ATQA indicating Ultralight */
    if (sak == 0x00 && (t == RFAL_NFCA_T2T || atqa0 == 0x44)) {
        SET_FAMILY("Ultralight/NTAG");
        return;
    }

    /* 4) Topaz (Type 1 Tag, rare) */
    if (t == RFAL_NFCA_T1T) {
        SET_FAMILY("Topaz (Type 1)");
        return;
    }

    /* 5) Others */
    SET_FAMILY("NFC-A (unspecified)");
}


/*============================================================================*/
/**
 * @brief ReadCycle - Main NFC poller processing loop
 * 
 * Main processing loop for NFC poller mode. Handles state machine transitions
 * and card detection/reading operations. Processes discovered cards and
 * identifies their types (MIFARE Classic, T2T, T4T, etc.).
 * 
 * State machine:
 * - START_DISCOVERY: Starts discovery process
 * - DISCOVERY: Polls for cards and handles activation
 * 
 * @retval None
 */
/*============================================================================*/
/*------------------------------------------------------------------------------------------*/
void ReadCycle(void)
{
    static rfalNfcDevice *nfcDevice;

    rfalNfcWorker();                                    /* Run RFAL worker periodically */

    switch (state)
    {
/********************************** State : DISCOVERY *************************************/
    case START_DISCOVERY:
        rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_IDLE);
        rfalNfcDiscover(&discParam);

        multiSel = false;
        state    = DISCOVERY;
        //platformLog("Poller START_DISCOVERY\r\n");
        break;  //↓ 
/************************************** State : DISCOVERY *****************************************/
    case DISCOVERY:
        //rfalNfcDevice *list = NULL; uint8_t cnt = 0;
        //rfalNfcGetDevicesFound(&list, &cnt);
        //if (cnt > 0) platformLog("Found cnt=%u\r\n", cnt);
        if (rfalNfcIsDevActivated(rfalNfcGetState()))
        {
            //platformLog("Poller rfalNfcGetState\r\n");
        
            m1_wdt_reset();

            bool notifyRead = false;

            rfalNfcGetActiveDevice(&nfcDevice); /* Get active device */

            uint8_t ctx_err = FillNfcContextFromDevice(nfcDevice);
            if (ctx_err != 0) {
                /* If needed, can retry by setting state=START_DISCOVERY here */
            }

            switch (nfcDevice->type)
            {
                case RFAL_NFC_LISTEN_TYPE_NFCA:   /* ISO14443A / NFC-A card (MFC, UL/NTAG, DESFire, Magic) */
                {
                    isNFCCardFound = true;
                    nfc_tx_type    = NFC_TX_A;

                    // For logging: use dev->nfcid
                    strcpy(NFC_Type, "ISO14443A/NFC-A");

                    // ATQA/SAK (access via RFAL structure fields)
                    const uint8_t sak   = nfcDevice->dev.nfca.selRes.sak;
                    const uint8_t atqa0 = nfcDevice->dev.nfca.sensRes.anticollisionInfo;
                    const uint8_t atqa1 = nfcDevice->dev.nfca.sensRes.platformInfo;

                    /* --- MIFARE Classic identification by SAK --- */
                    bool isMfcClassic = mfc_is_classic_sak(sak);

                    if (isMfcClassic) {

                        /* Attempt to read sectors using key dictionary */
                        m1_read_mifareclassic(nfcDevice);
                    }

                    /* Store in emulation context (UID/ATQA/SAK) */
                    Emu_SetNfcA(nfcDevice->nfcid, nfcDevice->nfcidLen, atqa0, atqa1, sak);
                    //platformLog("Emu_SetNfcA nfcDevice->nfcidLen=%u\r\n", nfcDevice->nfcidLen);

                    // === Auto-set Family/UID here ===
                    nfc_a_fill_uid_and_family(nfcDevice);

                    /* Additional reading for T1/T2/T4/DEP only if not MIFARE Classic */
                    if (!isMfcClassic) {
                        if (nfcDevice->dev.nfca.type == RFAL_NFCA_T2T) {
                            m1_t2t_read_ntag(nfcDevice);
                        }
                        else if ((nfcDevice->dev.nfca.type == RFAL_NFCA_T4T ||
                                  nfcDevice->dev.nfca.type == RFAL_NFCA_T4T_NFCDEP) &&
                                 nfc_ctx_get()->head.family != M1NFC_FAM_EMV) {
                            m1_t4t_read_ndef(nfcDevice);
                        }
                    }


                    notifyRead = true;
                }

                break;
                /*******************************************************************************/
                case RFAL_NFC_LISTEN_TYPE_NFCB:   /* ISO14443B / NFC-B */
                    isNFCCardFound = true;
                    strcpy(NFC_Type, "ISO14443B/NFC-B");
                    if (nfcDevice->rfInterface == RFAL_NFC_INTERFACE_ISODEP) {
                        SET_FAMILY("ISO14443-4B");
                        m1_t4t_read_ndef(nfcDevice);
                    } else {
                        SET_FAMILY("ISO14443-3B");
                    }
                    nfc_tx_type = NFC_TX_B;
                    notifyRead  = true;
                    break;

                /*******************************************************************************/
                case RFAL_NFC_LISTEN_TYPE_NFCF:   /* FeliCa / NFC-F */
                    isNFCCardFound = true;
                    strcpy(NFC_Type, "Felica/NFC-F");
                    SET_FAMILY("FeliCa");
                    nfc_tx_type = NFC_TX_F;
                    m1_felica_read(nfcDevice);
                    notifyRead  = true;
                    break;

                /*******************************************************************************/
                case RFAL_NFC_LISTEN_TYPE_NFCV:   /* ISO15693 / NFC-V — includes PicoPass/iCLASS */
                {
                    uint8_t devUID[RFAL_NFCV_UID_LEN];
                    ST_MEMCPY(devUID, nfcDevice->nfcid, nfcDevice->nfcidLen);
                    REVERSE_BYTES(devUID, RFAL_NFCV_UID_LEN);  /* Reverse for display */
                    nfc_tx_type = NFC_TX_V;

                    /* Try PicoPass / iCLASS first — it rides on ISO15693 PHY */
                    {
                        static PicopassData pp_data;
                        PicopassReadResult pp_res = picopass_poller_read(nfcDevice, &pp_data);
                        if (pp_res == PICOPASS_READ_OK || pp_res == PICOPASS_READ_ERR_AUTH) {
                            /* It IS a PicoPass card */
                            strcpy(NFC_Type, "PicoPass/iCLASS");
                            SET_FAMILY("PicoPass");
                            isNFCCardFound = true;

                            /* Fill context for save/display */
                            nfc_run_ctx_t *c = nfc_ctx_get();
                            c->head.tech     = M1NFC_TECH_V;
                            c->head.family   = M1NFC_FAM_ICLASS;
                            c->head.uid_len  = 8;
                            memcpy(c->head.uid, pp_data.csn, 8);

                            /* Copy block data into dump buffer */
                            memset(g_nfc_dump_buf, 0, NFC_DUMP_BUF_SIZE);
                            memset(g_nfc_valid_bits, 0, NFC_VALID_BITS_SIZE);
                            uint8_t num_blocks = pp_data.block_count;
                            if (num_blocks > PICOPASS_MAX_APP_LIMIT)
                                num_blocks = PICOPASS_MAX_APP_LIMIT;
                            for (uint8_t i = 0; i < num_blocks; i++) {
                                memcpy(&g_nfc_dump_buf[i * 8], pp_data.blocks[i].data, 8);
                                if (picopass_block_valid(&pp_data, i)) {
                                    g_nfc_valid_bits[i >> 3] |= (uint8_t)(1u << (i & 7));
                                }
                            }
                            nfc_ctx_set_dump(8, num_blocks, 0,
                                             g_nfc_dump_buf, g_nfc_valid_bits,
                                             (num_blocks > 0) ? num_blocks - 1 : 0, true);

                            if (pp_res == PICOPASS_READ_ERR_AUTH) {
                                platformLog("[PP] Card detected but auth failed — partial read\r\n");
                            }
                            notifyRead = true;
                            break;
                        }
                    }

                    /* Not PicoPass — restore standard NFC-V timing and CRC decoding. */
                    ReturnCode nfcv_err = rfalNfcvPollerInitialize();
                    if (nfcv_err != RFAL_ERR_NONE) {
                        platformLog("NFC-V restore after PicoPass probe failed: %d\r\n", nfcv_err);
                    }
                    strcpy(NFC_Type, "ISO15693/NFC-V");
                    SET_FAMILY("ISO15693");

                    /* Read NFC-V blocks */
                    m1_nfcv_read(nfcDevice);

                    notifyRead  = true;
                }
                break;

                /*******************************************************************************/
                case RFAL_NFC_LISTEN_TYPE_ST25TB:
                {
                    isNFCCardFound = true;
                    strcpy(NFC_Type, "ST25TB");
                    SET_FAMILY("ST25TB");

                    /* Read ST25TB blocks */
                    m1_st25tb_read(nfcDevice);

                    notifyRead = true;
                }
                break;

                /*******************************************************************************/
                /* CE/P2P types are ignored in READ-ONLY mode */
                case RFAL_NFC_LISTEN_TYPE_AP2P:
                case RFAL_NFC_POLL_TYPE_AP2P:
                case RFAL_NFC_POLL_TYPE_NFCA:
                case RFAL_NFC_POLL_TYPE_NFCF:
                    notifyRead = false;
                    break;

                /*******************************************************************************/
                default:
                    notifyRead = false;
                    break;
            } /* switch(nfcDevice->type) */

            /* Common: Update UID buffer and length */
            NFC_ID_LEN = nfcDevice->nfcidLen > sizeof(NFC_ID) ? sizeof(NFC_ID) : nfcDevice->nfcidLen;
            strcpy(NFC_UID, hex2Str(nfcDevice->nfcid, NFC_ID_LEN));
            memset(NFC_ID, 0, sizeof(NFC_ID));
            memcpy(NFC_ID, nfcDevice->nfcid, NFC_ID_LEN);

            /* Notify read completion */
            if (notifyRead) {
                m1_wdt_reset();

                m1_app_send_q_message(main_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
                m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
            }

            /* Always deactivate to idle and return to re-discovery loop */
            rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_IDLE);

            state = START_DISCOVERY;
        }
        else
        {
            /* Nothing found. Continue polling in next cycle */
            //platformLog("rfalNfcIsDevActivated false\r\n\r\n");
        }

        m1_wdt_reset();

        break; /* DEMO_ST_DISCOVERY */

/************************************** State : NOTINIT *****************************************/
    case NOTINIT:
        //platformLog("NOTINIT\r\n");
        /* fallthrough */
    default:
        //platformLog("default\r\n");
        break;
    } /* switch(state) */
}


/*============================================================================*/
/**
 * @brief ReadIni - Initialize NFC poller (READ-ONLY mode)
 *
 * Poller-only initialization. CE/P2P disabled.
 * Validates RFAL/DiscParam settings and enters START_DISCOVERY state.
 *
 * @retval true  Initialization successful
 * @retval false Initialization failed
 */
/*============================================================================*/
bool ReadIni(void)
{
    ReturnCode err = RFAL_ERR_NONE;
    bool fast_a_only = (s_poll_profile == NFC_POLL_PROFILE_FAST_A);

    /* 1) RFAL Initialize (retry 2 times) */
    for (int i = 0; i < 2; i++) {
        err = rfalNfcInitialize();
        //platformLog("rfalNfcInitialize() = %d\r\n", err);
        if (err == RFAL_ERR_NONE) break;
        vTaskDelay(5);
    }
    if (err != RFAL_ERR_NONE) return false;

    /* Boost regulator voltage for range extender support.
     *
     * REGULATOR_CONTROL is not managed by the RFAL analog config table,
     * so it persists across rfalSetMode() / bitrate changes.
     *
     * All other range-extender settings (lm_ext, field thresholds,
     * overshoot/undershoot) are applied via rfal_analogConfigTbl.h so
     * they persist through the entire poller session.
     */
    err = st25r3916ChangeRegisterBits( ST25R3916_REG_REGULATOR_CONTROL,
        ST25R3916_REG_REGULATOR_CONTROL_reg_s | ST25R3916_REG_REGULATOR_CONTROL_rege_mask,
        ST25R3916_REG_REGULATOR_CONTROL_reg_s | ST25R3916_REG_REGULATOR_CONTROL_rege_mask );
    if (err != RFAL_ERR_NONE) return false;

    /* 2) Discovery parameters: Explicitly set for Poller-only mode */
    rfalNfcDefaultDiscParams(&discParam);

    discParam.devLimit       = 1U;
    discParam.totalDuration  = fast_a_only ? NFC_POLL_DURATION_FAST_A_MS
                                           : NFC_POLL_DURATION_NORMAL_MS;
    discParam.notifyCb       = PollerNotif;                  /* Keep if in use */
#if defined(RFAL_COMPLIANCE_MODE_NFC)
    discParam.compMode       = RFAL_COMPLIANCE_MODE_NFC;   /* Recommended for application */
#endif

    /* CE/P2P disabled: Enable only Poller in techs2Find */
    discParam.techs2Find     = RFAL_NFC_TECH_NONE;

#if RFAL_FEATURE_NFCA
    discParam.techs2Find    |= RFAL_NFC_POLL_TECH_A;
#endif
    if (!fast_a_only)
    {
#if RFAL_FEATURE_NFCB
        discParam.techs2Find    |= RFAL_NFC_POLL_TECH_B;
#endif
#if RFAL_FEATURE_NFCF
        discParam.techs2Find    |= RFAL_NFC_POLL_TECH_F;
#endif
#if RFAL_FEATURE_NFCV
        discParam.techs2Find    |= RFAL_NFC_POLL_TECH_V;
#endif
#if RFAL_FEATURE_ST25TB
        discParam.techs2Find    |= RFAL_NFC_POLL_TECH_ST25TB;
#endif
    }

    /* Never enabled (READ ONLY) */
    /* discParam.techs2Find |= RFAL_NFC_POLL_TECH_AP2P;        */
    /* discParam.techs2Find |= RFAL_NFC_LISTEN_TECH_AP2P;      */
    /* discParam.techs2Find |= RFAL_NFC_LISTEN_TECH_A/F;       */

#if ST25R95
    discParam.isoDepFS       = RFAL_ISODEP_FSXI_128; /* ST25R95 Limit */
#endif

    /* 3) Verify configuration is valid by calling Discover once, then deactivate to Idle */
    err = rfalNfcDiscover(&discParam);
    rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_IDLE);
    if (err != RFAL_ERR_NONE) {
        return false;
    }

    /* 4) Enter state machine starting point */
    state = START_DISCOVERY;

    //platformLog("ReadIni() OK, state=%d\r\n", state);
    return true;
}


/*============================================================================*/
/**
 * @brief PollerNotif - Poller notification callback
 * 
 * Handles RFAL NFC state change notifications for poller mode.
 * Manages wake-up mode, device detection, multiple device selection,
 * and discovery state transitions.
 * 
 * @param[in] st RFAL NFC state
 * @retval None
 */
/*============================================================================*/
static void PollerNotif( rfalNfcState st )
{
    uint8_t       devCnt;
    rfalNfcDevice *dev;

    if( st == RFAL_NFC_STATE_WAKEUP_MODE )
    {
    }
    else if( st == RFAL_NFC_STATE_POLL_TECHDETECT )
    {
        if( discParam.wakeupEnabled )
        {
        }
    }
    else if( st == RFAL_NFC_STATE_POLL_SELECT )
    {
        /* Check if in case of multiple devices, selection is already attempted */
        if( (!multiSel) )
        {
            multiSel = true;
            /* Multiple devices were found, activate first of them */
            rfalNfcGetDevicesFound( &dev, &devCnt );
            rfalNfcSelect( 0 );

        }
        else
        {
            rfalNfcDeactivate( RFAL_NFC_DEACTIVATE_DISCOVERY );
        }
    }
    else if( st == RFAL_NFC_STATE_START_DISCOVERY )
    {
        /* Clear mutiple device selection flag */
        multiSel = false;
    }
}


/*============================================================================*/
/**
 * @brief GetVersion_Ntag - Send GET_VERSION command to NTAG
 * 
 * Sends NTAG GET_VERSION command (0x60) and receives 8-byte version response.
 * This command retrieves version information including vendor, product,
 * size, and protocol information from NTAG/Ultralight-C tags.
 * 
 * @param[out] rxBuf Buffer to store received version data
 * @param[in] rxBufLen Size of receive buffer (must be at least 8)
 * @param[out] rcvLen Pointer to store actual received length
 * @retval RFAL_ERR_NONE Success
 * @retval RFAL_ERR_PARAM Invalid parameters
 * @retval Other RFAL error codes
 */
/*============================================================================*/
static ReturnCode GetVersion_Ntag(uint8_t *rxBuf, uint16_t rxBufLen, uint16_t *rcvLen)
{
    uint8_t cmd = 0x60; /* NTAG GET_VERSION command*/

    if ((rxBuf == NULL) || (rcvLen == NULL) || (rxBufLen < 8U)) {
        return RFAL_ERR_PARAM;
    }

    *rcvLen = 0;

    return rfalTransceiveBlockingTxRx(&cmd, 1U, rxBuf, rxBufLen, rcvLen, RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(5U));
}

/*============================================================================*/
/**
 * @brief PwdAuth_Ntag - Send PWD_AUTH (0x1B) command to NTAG/Ultralight
 *
 * Sends a 4-byte password to authenticate with a password-protected NTAG.
 * On success, the tag returns a 2-byte PACK (Password ACKnowledge).
 * After successful auth, protected pages become readable.
 *
 * @param[in]  pwd   4-byte password to send
 * @param[out] pack  2-byte PACK response from tag (valid on success)
 * @retval RFAL_ERR_NONE  Authentication successful
 * @retval Other          RFAL error (NAK = wrong password, timeout, etc.)
 */
/*============================================================================*/
static ReturnCode PwdAuth_Ntag(const uint8_t pwd[4], uint8_t pack[2])
{
    uint8_t  txBuf[5];
    uint8_t  rxBuf[2];
    uint16_t rcvLen = 0;

    txBuf[0] = 0x1B;  /* PWD_AUTH command */
    txBuf[1] = pwd[0];
    txBuf[2] = pwd[1];
    txBuf[3] = pwd[2];
    txBuf[4] = pwd[3];

    ReturnCode err = rfalTransceiveBlockingTxRx(
        txBuf, sizeof(txBuf),
        rxBuf, sizeof(rxBuf),
        &rcvLen,
        RFAL_TXRX_FLAGS_DEFAULT,
        rfalConvMsTo1fc(20U));

    if (err == RFAL_ERR_NONE && rcvLen >= 2 && pack != NULL) {
        pack[0] = rxBuf[0];
        pack[1] = rxBuf[1];
    }

    return err;
}

nfc_ulc_auth_result_t nfc_poller_ulc_authenticate(const uint8_t key[NFC_ULC_AUTH_KEY_SIZE])
{
    if (!key) return NFC_ULC_AUTH_NOT_ULC;

    uint8_t tx[NFC_ULC_AUTH_REQUEST_SIZE + 1U] = {0x1A, 0x00};
    uint8_t rx[NFC_ULC_AUTH_BLOCK_SIZE + 1U];
    uint16_t rx_len = 0;
    ReturnCode err = rfalTransceiveBlockingTxRx(
        tx, 2U, rx, sizeof(rx), &rx_len, RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(20U));
    if (err != RFAL_ERR_NONE || rx_len != sizeof(rx) || rx[0] != 0xAF)
        return NFC_ULC_AUTH_NOT_ULC;

    uint8_t rnd_a[NFC_ULC_AUTH_BLOCK_SIZE];
    for (size_t i = 0; i < sizeof(rnd_a); i++)
        rnd_a[i] = (uint8_t)m1_rng_get();

    nfc_ulc_auth_session_t session;
    uint8_t request[NFC_ULC_AUTH_REQUEST_SIZE];
    nfc_ulc_auth_session_init(&session, rnd_a);
    if (!nfc_ulc_auth_request(&session, key, &rx[1], request))
        return NFC_ULC_AUTH_FAILED;

    tx[0] = 0xAF;
    memcpy(&tx[1], request, sizeof(request));
    rx_len = 0;
    err = rfalTransceiveBlockingTxRx(
        tx, sizeof(tx), rx, sizeof(rx), &rx_len, RFAL_TXRX_FLAGS_DEFAULT,
        rfalConvMsTo1fc(20U));
    if (err != RFAL_ERR_NONE || rx_len != sizeof(rx) || rx[0] != 0x00)
        return NFC_ULC_AUTH_FAILED;

    return nfc_ulc_auth_verify(&session, key, &rx[1]) ?
           NFC_ULC_AUTH_SUCCESS : NFC_ULC_AUTH_FAILED;
}

nfc_ulc_auth_result_t nfc_poller_ulc_authenticate_session(void)
{
    uint8_t custom_key[NFC_ULC_AUTH_KEY_SIZE];
    bool has_custom_key = nfc_ctx_get_auth_key(custom_key, NFC_AUTH_KEY_ULC);
    const uint8_t *key = has_custom_key ? custom_key : nfc_ulc_auth_sample_key;
    nfc_ulc_auth_result_t result = nfc_poller_ulc_authenticate(key);
    if (result == NFC_ULC_AUTH_SUCCESS)
        nfc_ctx_set_auth_key(key, NFC_AUTH_KEY_ULC);
    else
        nfc_ctx_clear_auth_key();
    memset(custom_key, 0, sizeof(custom_key));
    return result;
}

static uint16_t ntag_version_page_count(const uint8_t *version, uint16_t len)
{
    if (!version || len < 8U) return 0;
    return ntag_page_count_from_size(version[6]);
}

void nfc_poller_mfu_capture_metadata(const uint8_t *version, uint16_t version_len,
                                     bool authenticated)
{
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    ctx->t2t.metadata_valid = 0U;
    nfc_mfu_caps_t caps;
    if (!nfc_mfu_version_capabilities(version, version_len, &caps)) return;

    uint8_t response[32];
    bool counter_access = true;
    if (caps.counter_first == 2U) {
        uint16_t pages = ntag_version_page_count(version, version_len);
        uint16_t control_len = 0U;
        counter_access = pages >= 3U &&
            rfalT2TPollerRead((uint8_t)(pages - 3U), response, sizeof(response),
                              &control_len) == RFAL_ERR_NONE && control_len >= 4U &&
            (response[0] & 0x10U) != 0U &&
            (!(response[0] & 0x08U) || authenticated);
    }

    uint8_t valid_counters = 0U;
    if (counter_access) {
        for (uint8_t i = 0U; i < caps.counter_count; i++) {
            uint8_t command[2] = {0x39U, caps.counter_first + i};
            uint16_t length = 0U;
            if (rfalTransceiveBlockingTxRx(command, sizeof(command), response, sizeof(response),
                &length, RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(5U)) != RFAL_ERR_NONE ||
                length != 3U)
                break;
            uint8_t index = caps.counter_first + i;
            ctx->t2t.counters[index] = (uint32_t)response[0] |
                ((uint32_t)response[1] << 8U) | ((uint32_t)response[2] << 16U);
            ctx->t2t.metadata_valid |= 1U << index;
            valid_counters++;
        }
    }
    for (uint8_t i = 0U; caps.tearing && i < valid_counters; i++) {
        uint8_t command[2] = {0x3EU, caps.counter_first + i};
        uint16_t length = 0U;
        if (rfalTransceiveBlockingTxRx(command, sizeof(command), response, sizeof(response),
            &length, RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(5U)) != RFAL_ERR_NONE ||
            length != 1U)
            break;
        uint8_t index = caps.counter_first + i;
        ctx->t2t.tearing[index] = response[0];
        ctx->t2t.metadata_valid |= 1U << (index + 3U);
    }
    if (caps.signature) {
        uint8_t command[2] = {0x3CU, 0U};
        uint16_t length = 0U;
        if (rfalTransceiveBlockingTxRx(command, sizeof(command), response, sizeof(response),
            &length, RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(5U)) == RFAL_ERR_NONE &&
            length == sizeof(ctx->t2t.signature)) {
            memcpy(ctx->t2t.signature, response, sizeof(ctx->t2t.signature));
            ctx->t2t.metadata_valid |= NFC_MFU_SIGNATURE_VALID;
        }
    }
}

/*============================================================================*/
/**
 * @brief m1_t2t_read_ntag - Read Type 2 Tag (NTAG/Ultralight) memory
 * 
 * Reads Type 2 Tag memory pages using T2T READ commands.
 * Performs GET_VERSION to determine page count, then reads all pages
 * sequentially. Parses NDEF TLV if present.
 * 
 * @param[in] dev Pointer to NFC device (unused, kept for compatibility)
 * @retval None
 */
/*============================================================================*/
static void m1_t2t_read_ntag(const rfalNfcDevice *dev)
{
    (void)dev; // Temporarily unused

    uint8_t  buf[16];               // T2T READ response buffer
    uint8_t* dump     = g_nfc_dump_buf;
    uint16_t dumpSize = NFC_DUMP_BUF_SIZE;
    uint16_t offset   = 0;
    uint16_t rcvLen   = 0;
    uint16_t max_page = 45U;        // Default to NTAG213 span when size is unknown
    ReturnCode err;

    // Clear previous NDEF / dump (optional)
    nfc_ctx_clear_t2t_ndef();
    nfc_ctx_clear_dump();
    nfc_ctx_set_ulc_auth_status(NFC_CTX_ULC_AUTH_NONE);

    uint8_t version[8] = {0};
    bool    ver_ok     = false;
    bool    ulc_detected = false;
    bool    authenticated = false;
    uint8_t pwd[4] = {0};
    uint8_t pack_rx[2] = {0};

    for (uint8_t attempt = 0; attempt < 2 && !ver_ok; attempt++) {
        if (attempt > 0) {
            osDelay(10);  // Wait before retry
        }
        
        memset(version, 0x00, sizeof(version));
        rcvLen = 0;
        err = GetVersion_Ntag(version, sizeof(version), &rcvLen);

        /* If all response bytes are 0x00, consider it a failure */
        bool all_zero = true;
        for (uint8_t i = 0; i < sizeof(version); i++) {
            if (version[i] != 0x00) { all_zero = false; break; }
        }

        if ((err == RFAL_ERR_NONE) && (rcvLen == sizeof(version)) && !all_zero) {
            ver_ok = true;
        }
    }

    if (ver_ok) {
        max_page = ntag_i2c_version_page_count(version, rcvLen);
        if (max_page == 0) max_page = ntag_version_page_count(version, rcvLen);
        if (max_page == 0) max_page = 45U;
        nfc_ctx_set_t2t_version(version, (uint8_t)rcvLen);
    } else {
        nfc_ulc_auth_result_t ulc_result = nfc_poller_ulc_authenticate_session();
        if (ulc_result != NFC_ULC_AUTH_NOT_ULC) {
            nfc_ctx_set_ulc_auth_status(ulc_result == NFC_ULC_AUTH_SUCCESS ?
                                        NFC_CTX_ULC_AUTH_SUCCESS : NFC_CTX_ULC_AUTH_FAILED);
            ulc_detected = true;
            max_page = 48U;
            nfc_ctx_get()->t2t.ultralight_c = true;
            SET_FAMILY("Ultralight C");
        } else {
            rcvLen = 0U;
            err = rfalT2TPollerRead(41U, buf, sizeof(buf), &rcvLen);
            bool page_41_read = err == RFAL_ERR_NONE && rcvLen >= 16U;
            max_page = ntag_legacy_page_count(page_41_read);
            SET_FAMILY(page_41_read ? "NTAG203" : "Mifare Ultralight");
        }
    }



    /* --- PWD_AUTH: Unlock password-protected pages --- */
    /* Priority: 1) Manual password (user-entered)
     *           2) Captured password (sniffed from reader during emulation)
     *           3) Auto-generated (Amiibo XOR derivation for NTAG215) */
    if (!ulc_detected) {
        nfc_pwd_source_t pwd_src = NFC_PWD_SRC_NONE;
        bool auth_attempted = false;

        /* Try manual or captured password first */
        if (nfc_ctx_get_best_pwd(pwd, &pwd_src)) {
            ReturnCode auth_err = PwdAuth_Ntag(pwd, pack_rx);
            if (auth_err == RFAL_ERR_NONE) {
                authenticated = true;
            } else {
                platformLog("[T2T] PWD_AUTH failed (%s, err=%d)\r\n", src_str, auth_err);
            }
            auth_attempted = true;
            /* Clear manual password after use (one-shot) */
            if (pwd_src == NFC_PWD_SRC_MANUAL)
                nfc_ctx_clear_manual_pwd();
        }

        if (!auth_attempted && nfc_ctx_auth_pending(NFC_AUTH_KEY_XIAOMI)) {
            nfc_run_ctx_t *ctx = nfc_ctx_get();
            auth_attempted = true;
            if (ctx && ntag_generate_xiaomi_pwd(ctx->head.uid, ctx->head.uid_len, pwd))
                authenticated = PwdAuth_Ntag(pwd, pack_rx) == RFAL_ERR_NONE;
            nfc_ctx_clear_auth_key();
        }

        /* If no manual/captured password, try Amiibo auto-auth for NTAG215 */
        if (!auth_attempted && max_page == 135U && ver_ok && version[6] == 0x11) {
            nfc_run_ctx_t* ctx = nfc_ctx_get();
            if (ctx && ctx->head.uid_len == 7) {
                uint8_t pack[2];
                if (ntag_generate_amiibo_pwd(ctx->head.uid, ctx->head.uid_len, pwd, pack)) {
                    ReturnCode auth_err = PwdAuth_Ntag(pwd, pack_rx);
                    if (auth_err == RFAL_ERR_NONE) {
                        authenticated = true;
                    } else {
                        platformLog("[T2T] PWD_AUTH failed (err=%d) — non-Amiibo or locked tag\r\n", auth_err);
                    }
                }
            }
        }
    }

    memset(g_nfc_valid_bits, 0, NFC_VALID_BITS_SIZE);
    bool any_read = false;
    uint16_t max_seen = 0;
    const bool i2c = ver_ok && ntag_i2c_model(max_page, version);
    uint8_t sector = 0U;

    // Read blocks 0 ~ N (T2T READ reads 4 blocks at a time, so increment by 4)
    for (uint16_t blk = 0; blk < max_page;) {
        uint8_t read_block = (uint8_t)blk;
        uint8_t read_pages = 4U;
        if (i2c) {
            uint8_t selected_sector;
            if (!ntag_i2c_poller_page(max_page, blk, &selected_sector, &read_block)) break;
            if (selected_sector != sector && rfalT2TPollerSectorSelect(selected_sector) != RFAL_ERR_NONE)
                break;
            sector = selected_sector;
            read_pages = 1U;
        }
        rcvLen = 0;
        bool read_ok = false;
        
        /* Retry each READ command (max 3 times, to handle timing issues) */
        for (uint8_t retry = 0; retry < 3 && !read_ok; retry++) {
            /* Wait before retry (allow time for CE to respond) */
            if (retry > 0) {
                osDelay(10);  // Increase retry wait time (10ms)
            }
            
            /* Initialize buffer (prevent previous data residue) */
            memset(buf, 0x00, sizeof(buf));
            rcvLen = 0;
            
            err = rfalT2TPollerRead(read_block, buf, sizeof(buf), &rcvLen);
            
            if (err == RFAL_ERR_NONE && rcvLen >= 16) {  // T2T READ returns 16 bytes (4 blocks)
                read_ok = true;
                /* Log only critical blocks */
                if (blk == 0 || blk == 4) {
                }
            } else {
                /* Log only critical blocks on failure */
                if ((blk == 0 || blk == 4) && retry == 0) {
                }
                /* If field loss, don't retry anymore */
                if (err == RFAL_ERR_LINK_LOSS) {
                    break;
                }
            }
        }
        
        /* Calculate number of pages to save */
        uint8_t pages_to_save = read_pages;
        if (blk + pages_to_save > max_page) {
            pages_to_save = max_page - blk;
        }
        
        if (!read_ok) {
            /* Stop if field loss */
            if (err == RFAL_ERR_LINK_LOSS) {
                break;
            }
            /* Fill failed blocks with 0 at corresponding position (prevent data shift) */
            for (uint8_t i = 0; i < pages_to_save; i++) {
                uint16_t page_idx = blk + i;
                if (page_idx >= max_page) break;
                
                uint16_t save_offset = page_idx * 4;
                if (save_offset + 4 <= dumpSize) {
                    memset(&dump[save_offset], 0x00, 4);
                }
            }
        } else {
            /* On success: Store received data at corresponding block position */
            for (uint8_t i = 0; i < pages_to_save; i++) {
                uint16_t page_idx = blk + i;
                if (page_idx >= max_page) break;
                
                uint16_t save_offset = page_idx * 4;
                if (save_offset + 4 <= dumpSize) {
                    /* Copy page data from buf */
                    uint8_t *src = &buf[i * 4];
                    uint8_t *dst = &dump[save_offset];
                    memcpy(dst, src, 4);
                    g_nfc_valid_bits[page_idx >> 3] |= (uint8_t)(1U << (page_idx & 7));
                    any_read = true;
                    if (page_idx > max_seen) max_seen = page_idx;
                }
            }
        }
        
        /* Update offset to next block position (regardless of success/failure) */
        offset = ntag_dump_offset_after_read(max_page, (uint16_t)blk + read_pages);
        
        /* Log progress (every 16 blocks) */
        if ((blk + read_pages) % 16 == 0 || (blk + read_pages) >= max_page) {
        }
        blk += read_pages;
    }

    nfc_mfu_caps_t caps;
    if (ver_ok && !authenticated &&
        nfc_mfu_version_capabilities(version, sizeof(version), &caps) && caps.password_auth) {
        uint16_t access_page = (i2c ? 227U : max_page - 4U) + 1U;
        size_t access_offset = (size_t)access_page * 4U;
        if (access_offset + 4U <= dumpSize && (dump[access_offset] & 0x07U) == 0U) {
            memset(pwd, 0xFF, sizeof(pwd));
            authenticated = PwdAuth_Ntag(pwd, pack_rx) == RFAL_ERR_NONE;
        }
    }
    if (authenticated) {
        ntag_capture_password(dump, dumpSize, max_page, i2c, pwd, pack_rx,
                              g_nfc_valid_bits, NFC_VALID_BITS_SIZE);
    }

    osDelay(5);

    // Actual dump length and page count
    uint16_t dump_len  = offset;
    uint16_t num_pages = dump_len / 4;

    if (num_pages == 0) {
        return;
    }

    nfc_ctx_set_dump(4, max_page, 0,
                     g_nfc_dump_buf, g_nfc_valid_bits,
                     any_read ? max_seen : 0, any_read);
    nfc_poller_mfu_capture_metadata(version, ver_ok ? sizeof(version) : 0U, authenticated);

    // ---- TLV parsing (find NDEF) ----
    const uint8_t firstDataPage = 4;
    uint8_t *p   = dump + (firstDataPage * 4);
    uint8_t *end = dump + dump_len;

    if (p >= end) {
        return;
    }

    while (p < end) {
        uint8_t t = *p++;

        if (t == 0x00) {
            // NULL TLV
            continue;
        }
        if (t == 0xFE) {
            // Terminator TLV
            break;
        }

        if (p >= end) break;

        uint16_t len = *p++;  // Simple 1-byte length handling

        if (t == 0x03) {      // NDEF TLV
            if (p + len > end) {
                len = (uint16_t)(end - p);  // Defensive
            }

            nfc_ctx_set_t2t_ndef(p, len);
#if 0
            //nfc_ctx_dump_t2t_ndef();   // Debug hexdump + ASCII
            //nfc_ctx_dump_t2t_pages();
#endif
            return;
        } else {
            // Skip uninterested TLV by len
            if (p + len > end) break;
            p += len;
        }
    }

}




/*
 ******************************************************************************
 * MIFARE CLASSIC helper functions
 ******************************************************************************
*/

/*============================================================================*/
/* Streaming key dictionary iterator — reads one key at a time from SD card   */
/*============================================================================*/

static bool mfc_key_iter_open_source(mfc_key_iter_t *it, uint8_t source_index)
{
    it->source_index = source_index;
    it->is_open = nfcfio_open_read(&it->io, mfc_dict_paths[source_index]) != 0;
    return it->is_open;
}

static bool mfc_key_iter_open(mfc_key_iter_t *it)
{
    if (!it) return false;
    it->count = 0;
    it->is_open = false;
    for (uint8_t source = 0; source < sizeof(mfc_dict_paths) / sizeof(mfc_dict_paths[0]); source++) {
        if (mfc_key_iter_open_source(it, source)) return true;
    }
    return false;
}

static bool mfc_key_iter_next(mfc_key_iter_t *it, uint8_t key_out[MFC_KEY_LEN])
{
    if (!it || !it->is_open) return false;

    for (;;) {
        int n;
        while ((n = nfcfio_getline(&it->io, it->line, sizeof(it->line))) >= 0) {
            if (mfc_parse_key_line(it->line, key_out)) {
                it->count++;
                return true;
            }
        }
        if (it->source_index != 0U) return false;
        nfcfio_close(&it->io);
        it->is_open = false;
        if (!mfc_key_iter_open_source(it, 1U)) return false;
    }
}

static void mfc_key_iter_rewind(mfc_key_iter_t *it)
{
    if (!it) return;
    mfc_key_iter_close(it);
    (void)mfc_key_iter_open(it);
}

static void mfc_key_iter_close(mfc_key_iter_t *it)
{
    if (!it) return;
    if (it->is_open) {
        nfcfio_close(&it->io);
        it->is_open = false;
    }
    it->source_index = 0;
}



/*============================================================================*/
/* MIFARE Classic read using software Crypto-1 + streaming key dictionary     */
/*============================================================================*/

static void mfc_get_layout_from_sak(uint8_t sak, uint16_t *outSectors, uint16_t *outBlocks)
{
    /* Delegate to extracted pure-logic module (mfc_layout.c) */
    mfc_layout_t lay = mfc_layout_from_sak(sak);
    *outSectors = lay.total_sectors;
    *outBlocks  = lay.total_blocks;
    if (sak != 0x09 && sak != 0x01 && sak != 0x08 && sak != 0x28 &&
        sak != 0x10 && sak != 0x19 && sak != 0x11 && sak != 0x18 && sak != 0x38) {
    }
}

static uint16_t mfc_sector_to_first_block(uint16_t sector)
{
    return mfc_sector_first_block(sector);  /* Delegate to mfc_layout.c */
}

static bool mfc_cached_auth(const char *path, crypto1_state_t *cstate,
                            const uint8_t uid4[4], uint16_t first_block, uint8_t sector,
                            uint8_t key[MFC_KEY_LEN], uint8_t *auth_cmd)
{
    nfcfio_t io;
    if (!nfcfio_open_read(&io, path)) return false;
    bool authenticated = false;
    char line[48];
    while (nfcfio_getline(&io, line, sizeof(line)) >= 0) {
        uint8_t cached_sector;
        bool key_b;
        if (!mfc_key_cache_parse_record(line, &cached_sector, &key_b, key) ||
            cached_sector != sector)
            continue;
        uint8_t command = key_b ? MFC_AUTH_CMD_B : MFC_AUTH_CMD_A;
        m1_wdt_reset();
        if (mfc_auth(cstate, uid4, (uint8_t)first_block, command, key)) {
            *auth_cmd = command;
            authenticated = true;
            break;
        }
    }
    nfcfio_close(&io);
    return authenticated;
}

static void m1_read_mifareclassic(const rfalNfcDevice *dev)
{
    const rfalNfcaListenDevice *nfca = &dev->dev.nfca;
    uint16_t totalSectors = 0;
    uint16_t totalBlocks  = 0;
    uint16_t maxBlocks    = NFC_DUMP_MAX_UNITS;

    mfc_get_layout_from_sak(nfca->selRes.sak, &totalSectors, &totalBlocks);
    if (totalBlocks > maxBlocks) totalBlocks = maxBlocks;

    /* UID: first 4 bytes for Crypto-1 (even for 7-byte UID cards) */
    uint8_t uid4[4];
    mfc_uid4_from_nfcid(dev->nfcid, (uint8_t)dev->nfcidLen, uid4);

    memset(g_nfc_dump_buf, 0x00, NFC_DUMP_BUF_SIZE);
    memset(g_nfc_valid_bits, 0x00, NFC_VALID_BITS_SIZE);


    uint16_t lastSeenBlock  = 0;

    mfc_key_iter_t iter;
    if (!mfc_key_iter_open(&iter)) {
        return;
    }

    crypto1_state_t cstate;
    bool skylanders = false;
    bool disney = false;
    bool saflok = false;
    uint64_t key_a_mask = 0;
    uint64_t key_b_mask = 0;
    char cache_path[MFC_KEY_CACHE_PATH_MAX];
    bool cache_valid = mfc_key_cache_path(dev->nfcid, (uint8_t)dev->nfcidLen,
                                          cache_path, sizeof(cache_path)) &&
                       m1_fb_check_existence(cache_path);

    for (uint16_t sector = 0; sector < totalSectors; sector++) {
        uint16_t firstBlock     = mfc_sector_to_first_block(sector);
        uint16_t blocksInSector = (sector < 32 || totalSectors <= 16) ? 4 : 16;
        if (firstBlock >= totalBlocks) break;

        bool sectorAuthed = false;
        uint8_t auth_cmd = 0;
        uint8_t key[MFC_KEY_LEN];

        if (sector == 0U) {
            nfc_supported_skylanders_key(uid4, 0, key);
            if (mfc_auth(&cstate, uid4, (uint8_t)firstBlock, MFC_AUTH_CMD_A, key)) {
                sectorAuthed = true;
                skylanders = true;
                auth_cmd = MFC_AUTH_CMD_A;
            }
            if (!sectorAuthed && dev->nfcidLen == 7U) {
                nfc_supported_disney_key(dev->nfcid, key);
                bool auth_a = mfc_auth(&cstate, uid4, (uint8_t)firstBlock,
                                       MFC_AUTH_CMD_A, key);
                if (auth_a || mfc_auth(&cstate, uid4, (uint8_t)firstBlock,
                                       MFC_AUTH_CMD_B, key)) {
                    sectorAuthed = true;
                    disney = true;
                    auth_cmd = auth_a ? MFC_AUTH_CMD_A : MFC_AUTH_CMD_B;
                }
            }
            if (!sectorAuthed) {
                nfc_supported_saflok_key(uid4, key);
                if (mfc_auth(&cstate, uid4, (uint8_t)firstBlock, MFC_AUTH_CMD_A, key)) {
                    sectorAuthed = true;
                    saflok = true;
                    auth_cmd = MFC_AUTH_CMD_A;
                }
            }
        } else if (skylanders || disney || saflok) {
            if (skylanders)
                nfc_supported_skylanders_key(uid4, (uint8_t)sector, key);
            else if (disney)
                nfc_supported_disney_key(dev->nfcid, key);
            else
                nfc_supported_saflok_key(uid4, key);
            if (mfc_auth(&cstate, uid4, (uint8_t)firstBlock, MFC_AUTH_CMD_A, key)) {
                sectorAuthed = true;
                auth_cmd = MFC_AUTH_CMD_A;
            } else {
                if (skylanders) memset(key, 0, sizeof(key));
                else if (saflok) memset(key, 0xFF, sizeof(key));
                if (mfc_auth(&cstate, uid4, (uint8_t)firstBlock, MFC_AUTH_CMD_B, key)) {
                    sectorAuthed = true;
                    auth_cmd = MFC_AUTH_CMD_B;
                }
            }
        }

        if (!sectorAuthed && cache_valid)
            sectorAuthed = mfc_cached_auth(cache_path, &cstate, uid4, firstBlock,
                                           (uint8_t)sector, key, &auth_cmd);

        /* Rewind key iterator for each sector */
        mfc_key_iter_rewind(&iter);

        while (!sectorAuthed && mfc_key_iter_next(&iter, key)) {
            m1_wdt_reset();

            /* Try Key A */
            if (mfc_auth(&cstate, uid4, (uint8_t)firstBlock, MFC_AUTH_CMD_A, key)) {
                sectorAuthed = true;
                auth_cmd = MFC_AUTH_CMD_A;
                break;
            }

            /* Try Key B */
            if (mfc_auth(&cstate, uid4, (uint8_t)firstBlock, MFC_AUTH_CMD_B, key)) {
                sectorAuthed = true;
                auth_cmd = MFC_AUTH_CMD_B;
                break;
            }
        }

        if (!sectorAuthed) {
            continue;
        }

        /* Read all blocks of authenticated sector */
        for (uint16_t bi = 0; bi < blocksInSector; bi++) {
            uint16_t blockNo = firstBlock + bi;
            if (blockNo >= totalBlocks) break;

            uint8_t *dst = &g_nfc_dump_buf[blockNo * MFC_BLOCK_SIZE];

            if (mfc_read_block_crypto(&cstate, (uint8_t)blockNo, dst)) {
                g_nfc_valid_bits[blockNo >> 3] |= (uint8_t)(1u << (blockNo & 0x7));
                if (blockNo + 1 > lastSeenBlock) lastSeenBlock = blockNo + 1;
            } else {
            }
        }

        if (auth_cmd == MFC_AUTH_CMD_A) key_a_mask |= UINT64_C(1) << sector;
        if (auth_cmd == MFC_AUTH_CMD_B) key_b_mask |= UINT64_C(1) << sector;
        uint16_t trailer = firstBlock + blocksInSector - 1;
        if (trailer < totalBlocks) {
            uint8_t *key_slot = &g_nfc_dump_buf[trailer * MFC_BLOCK_SIZE];
            if (auth_cmd == MFC_AUTH_CMD_A)
                memcpy(key_slot, key, MFC_KEY_LEN);
            else if (auth_cmd == MFC_AUTH_CMD_B)
                memcpy(key_slot + 10, key, MFC_KEY_LEN);
        }
    }

    mfc_key_iter_close(&iter);

    nfc_run_ctx_t *ctx = nfc_ctx_get();
    ctx->mfc_key_a_mask = key_a_mask;
    ctx->mfc_key_b_mask = key_b_mask;
    nfc_ctx_set_dump(MFC_BLOCK_SIZE, totalBlocks, 0,
                     g_nfc_dump_buf, g_nfc_valid_bits,
                     lastSeenBlock, (lastSeenBlock > 0));

}

/*============================================================================*/
/* NFC-V (ISO15693) block reading                                             */
/*============================================================================*/

static void m1_nfcv_read(const rfalNfcDevice *dev)
{
    uint8_t rxBuf[33];
    uint16_t rcvLen = 0;
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    ctx->nfcv_security_count = 0;
    ctx->nfcv_system_flags = 0;
    ctx->nfcv_dsfid = 0;
    ctx->nfcv_afi = 0;
    ctx->nfcv_ic_ref = 0;
    ctx->slix_password_valid = nfc_slix_password_features(dev->nfcid, dev->nfcidLen);
    nfc_slix_passwords_init(ctx->slix_passwords);
    ctx->slix_privacy = false;
    ctx->slix_accept_all_passwords = false;
    ctx->slix_nxp_info_valid = false;
    ctx->slix_signature_valid = false;

    /* Get system information to determine block count and size */
    ReturnCode err = rfalNfcvPollerGetSystemInformation(
        RFAL_NFCV_REQ_FLAG_DEFAULT, dev->nfcid, rxBuf, sizeof(rxBuf), &rcvLen);

    uint16_t blockCount = 0;
    uint8_t  blockSize  = 4; /* default */

    nfcv_memory_info_t memory_info;
    if (nfcv_parse_system_information(rxBuf, rcvLen, &memory_info)) {
        blockCount = memory_info.block_count;
        blockSize = memory_info.block_size;
        ctx->nfcv_system_flags = memory_info.flags;
        ctx->nfcv_dsfid = memory_info.dsfid;
        ctx->nfcv_afi = memory_info.afi;
        ctx->nfcv_ic_ref = memory_info.ic_ref;
    } else {
        /* Fallback: try reading blocks until failure */
        blockCount = 64; /* Common default */
    }

    nfc_ctx_refresh_ui();
    if (nfc_slix2_present(dev->nfcid, dev->nfcidLen)) {
        rcvLen = 0;
        err = rfalNfcvPollerTransceiveReq(0xAB, RFAL_NFCV_REQ_FLAG_DEFAULT, 0x04,
                                         dev->nfcid, NULL, 0, rxBuf, sizeof(rxBuf), &rcvLen);
        if (err == RFAL_ERR_NONE)
            ctx->slix_nxp_info_valid = nfc_slix_nxp_info_parse(
                rxBuf, rcvLen, &ctx->slix_nxp_info);
        rcvLen = 0;
        err = rfalNfcvPollerTransceiveReq(0xBD, RFAL_NFCV_REQ_FLAG_DEFAULT, 0x04,
                                         dev->nfcid, NULL, 0, rxBuf, sizeof(rxBuf), &rcvLen);
        if (err == RFAL_ERR_NONE)
            ctx->slix_signature_valid = nfc_slix_signature_parse(
                rxBuf, rcvLen, ctx->slix_signature);
    }
    if (blockCount == 0) return;
    if (blockSize > 32) blockSize = 32;

    memset(g_nfc_dump_buf, 0x00, NFC_DUMP_BUF_SIZE);
    memset(g_nfc_valid_bits, 0x00, NFC_VALID_BITS_SIZE);
    uint32_t maxSeen = 0;
    bool any_read = false;

    for (uint16_t blk = 0; blk < blockCount; blk++) {
        rcvLen = 0;
        err = rfalNfcvPollerReadSingleBlock(
            RFAL_NFCV_REQ_FLAG_DEFAULT, dev->nfcid, (uint8_t)blk,
            rxBuf, sizeof(rxBuf), &rcvLen);

        if (err == RFAL_ERR_NONE && rcvLen >= (uint16_t)(1 + blockSize)) {
            /* First byte is response flags, then data */
            uint32_t offset_dst = (uint32_t)blk * blockSize;
            if (offset_dst + blockSize <= NFC_DUMP_BUF_SIZE) {
                memcpy(&g_nfc_dump_buf[offset_dst], &rxBuf[1], blockSize);
                g_nfc_valid_bits[blk >> 3] |= (uint8_t)(1u << (blk & 7));
                any_read = true;
                if (blk > maxSeen) maxSeen = blk;
            }
        } else {
            /* Stop on first read error (likely end of memory) */
            if (blk > 0) break;
        }
        m1_wdt_reset();
    }

    if (any_read) {
        nfc_ctx_set_dump(blockSize, blockCount, 0,
                         g_nfc_dump_buf, g_nfc_valid_bits,
                         maxSeen, true);
        uint16_t total = blockCount > 256U ? 256U : blockCount;
        uint16_t first = 0;
        bool valid = total > 0;
        while (first < total) {
            uint16_t remaining = total - first;
            uint8_t count = remaining > 32U ? 32U : (uint8_t)remaining;
            uint8_t request[] = {(uint8_t)first, (uint8_t)(count - 1U)};
            rcvLen = 0;
            err = rfalNfcvPollerTransceiveReq(0x2C, RFAL_NFCV_REQ_FLAG_DEFAULT,
                RFAL_NFCV_PARAM_SKIP, NULL, request, sizeof(request),
                rxBuf, sizeof(rxBuf), &rcvLen);
            if (err != RFAL_ERR_NONE ||
                !nfcv_parse_security_status(rxBuf, rcvLen, count,
                                            &ctx->nfcv_security[first])) {
                valid = false;
                break;
            }
            first += count;
            m1_wdt_reset();
        }
        ctx->nfcv_security_count = valid ? total : 0;
    }
}

static void felica_capture_system_info(const rfalNfcDevice *dev)
{
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    if (!ctx) return;
    ctx->felica.pmm_valid = false;
    ctx->felica.system_count = 0;
    if (dev->dev.nfcf.sensfResLen >= RFAL_NFCF_SENSF_RES_LEN_MIN) {
        memcpy(ctx->felica.pmm, dev->dev.nfcf.sensfRes.PAD0, 2U);
        memcpy(&ctx->felica.pmm[2], dev->dev.nfcf.sensfRes.PAD1, 3U);
        ctx->felica.pmm[5] = dev->dev.nfcf.sensfRes.MRTIcheck;
        ctx->felica.pmm[6] = dev->dev.nfcf.sensfRes.MRTIupdate;
        ctx->felica.pmm[7] = dev->dev.nfcf.sensfRes.PAD2;
        ctx->felica.pmm_valid = true;
    }

    uint8_t tx[FELICA_LIST_REQUEST_SIZE];
    uint8_t rx[FELICA_SYSTEM_RESPONSE_MIN_SIZE + FELICA_MAX_SYSTEM_CODES * 2U];
    uint16_t rx_len = 0;
    size_t tx_len = felica_build_system_code_request(tx, sizeof(tx), dev->nfcid);
    ReturnCode err = rfalTransceiveBlockingTxRx(tx, tx_len, rx, sizeof(rx), &rx_len,
                                                RFAL_TXRX_FLAGS_DEFAULT,
                                                rfalConvMsTo1fc(20U));
    if (err == RFAL_ERR_NONE) {
        size_t count = 0;
        if (felica_parse_system_code_response(rx, rx_len, dev->nfcid,
                                              ctx->felica.system_codes,
                                              FELICA_MAX_SYSTEM_CODES, &count))
            ctx->felica.system_count = (uint8_t)count;
    }

    ctx->felica.service_count = 0;
    ctx->felica.area_count = 0;
    for (uint16_t cursor = 0; cursor < 24U; cursor++) {
        tx_len = felica_build_list_service_request(tx, sizeof(tx), dev->nfcid, cursor);
        rx_len = 0;
        err = rfalTransceiveBlockingTxRx(tx, tx_len, rx, sizeof(rx), &rx_len,
                                         RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(20U));
        felica_service_node_t node;
        if (err != RFAL_ERR_NONE ||
            !felica_parse_list_service_response(rx, rx_len, dev->nfcid, &node) ||
            node.code == 0xFFFFU)
            break;
        if (node.is_area) {
            if (ctx->felica.area_count >= NFC_FELICA_AREA_MAX) break;
            nfc_felica_area_t *area = &ctx->felica.areas[ctx->felica.area_count++];
            area->code = node.code;
            area->end = node.end;
        } else {
            if (ctx->felica.service_count >= NFC_FELICA_SERVICE_MAX) break;
            ctx->felica.service_codes[ctx->felica.service_count++] = node.code;
        }
        m1_wdt_reset();
    }
}

static bool felica_read_block(const rfalNfcDevice *dev, uint16_t service, uint8_t block)
{
    uint8_t tx[FELICA_READ_COMMAND_SIZE];
    uint8_t rx[FELICA_READ_RESPONSE_SIZE];
    uint16_t rx_len = 0;
    size_t tx_len = felica_build_read_without_encryption(
        tx, sizeof(tx), dev->nfcid, service, block);
    ReturnCode err = rfalTransceiveBlockingTxRx(
        tx, tx_len, rx, sizeof(rx), &rx_len,
        RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(20));
    return err == RFAL_ERR_NONE &&
           felica_parse_read_without_encryption(rx, rx_len, dev->nfcid,
               &g_nfc_dump_buf[(uint16_t)block * FELICA_BLOCK_SIZE]);
}

static void m1_felica_read(const rfalNfcDevice *dev)
{
    if (!dev || dev->nfcidLen < FELICA_IDM_SIZE) return;
    felica_capture_system_info(dev);

    uint16_t services[] = {0x000B, 0x0009};
    size_t service_total = 2;
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    if (ctx && ctx->felica.service_count > 0) {
        services[0] = ctx->felica.service_codes[0];
        service_total = 1;
    }
    memset(g_nfc_dump_buf, 0, NFC_DUMP_BUF_SIZE);
    memset(g_nfc_valid_bits, 0, NFC_VALID_BITS_SIZE);

    uint16_t service = 0;
    uint32_t max_seen = 0;
    bool any_read = false;
    for (uint8_t blk = 0; blk < 28; blk++) {
        bool read_ok = false;
        for (size_t i = 0; i < service_total; i++) {
            if (service != 0 && services[i] != service) continue;
            if (felica_read_block(dev, services[i], blk)) {
                service = services[i];
                read_ok = true;
                break;
            }
        }
        if (!read_ok) break;
        g_nfc_valid_bits[blk >> 3] |= (uint8_t)(1U << (blk & 7));
        max_seen = blk;
        any_read = true;
        m1_wdt_reset();
    }

    if (any_read && felica_read_block(dev, service, FELICA_ID_BLOCK_INDEX)) {
        g_nfc_valid_bits[FELICA_ID_BLOCK_INDEX >> 3] |=
            (uint8_t)(1U << (FELICA_ID_BLOCK_INDEX & 7));
        max_seen = FELICA_ID_BLOCK_INDEX;
        m1_wdt_reset();
    }
    if (any_read) {
        nfc_ctx_set_dump(FELICA_BLOCK_SIZE, max_seen + 1, 0,
                         g_nfc_dump_buf, g_nfc_valid_bits, max_seen, true);
    }
}

/*============================================================================*/
/* ST25TB block reading                                                       */
/*============================================================================*/

static void m1_st25tb_read(const rfalNfcDevice *dev)
{
    rfalSt25tbBlock blockData;
    uint8_t blockSize = RFAL_ST25TB_BLOCK_LEN;
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    ctx->st25tb.type = NFC_ST25TB_TYPE_UNKNOWN;
    ctx->st25tb.system_otp_valid = false;
    const nfc_st25tb_features_t *features = nfc_st25tb_identify_uid(
        dev->dev.st25tb.UID, RFAL_ST25TB_UID_LEN, &ctx->st25tb.type);
    uint16_t blockCount = features ? features->blocks_total : 64U;

    memset(g_nfc_dump_buf, 0x00, NFC_DUMP_BUF_SIZE);
    memset(g_nfc_valid_bits, 0x00, NFC_VALID_BITS_SIZE);
    uint32_t maxSeen = 0;
    bool any_read = false;

    for (uint16_t blk = 0; blk < blockCount; blk++) {
        ReturnCode err = rfalSt25tbPollerReadBlock((uint8_t)blk, &blockData);

        if (err == RFAL_ERR_NONE) {
            uint32_t offset = (uint32_t)blk * blockSize;
            if (offset + blockSize <= NFC_DUMP_BUF_SIZE) {
                memcpy(&g_nfc_dump_buf[offset], blockData, blockSize);
                g_nfc_valid_bits[blk >> 3] |= (uint8_t)(1u << (blk & 7));
                any_read = true;
                if (blk > maxSeen) maxSeen = blk;
            }
        } else {
            if (blk > 0) break; /* End of memory */
        }
        m1_wdt_reset();
    }

    if (any_read) {
        nfc_ctx_set_dump(blockSize, maxSeen + 1, 0,
                         g_nfc_dump_buf, g_nfc_valid_bits,
                         maxSeen, true);
        if (rfalSt25tbPollerReadBlock(NFC_ST25TB_SYSTEM_OTP_BLOCK, &blockData) == RFAL_ERR_NONE) {
            memcpy(ctx->st25tb.system_otp, blockData, NFC_ST25TB_BLOCK_SIZE);
            ctx->st25tb.system_otp_valid = true;
        }
        nfc_ctx_refresh_ui();
    }
}


/*============================================================================*/
/* Extern wrapper functions — expose static helpers for use by m1_nfc.c       */
/*============================================================================*/

void nfc_poller_set_profile(nfc_poll_profile_t profile)
{
    /* Must be called only when NFC polling is idle (before ReadIni()).
     * Changing the profile while polling is active causes undefined behavior
     * because ReadIni() caches the profile at entry and does not re-read it. */
    s_poll_profile = profile;
}

nfc_poll_profile_t nfc_poller_get_profile(void)
{
    return s_poll_profile;
}

bool nfc_poller_is_classic_sak(uint8_t sak)
{
    return mfc_is_classic_sak(sak);
}

void nfc_poller_read_mfc(const rfalNfcDevice *dev)
{
    m1_read_mifareclassic(dev);
}

void nfc_poller_read_t2t(const rfalNfcDevice *dev)
{
    m1_t2t_read_ntag(dev);
}

ReturnCode nfc_poller_t2t_write_linear(uint16_t page_count, bool i2c, uint16_t page,
                                       const uint8_t data[4], uint8_t *sector)
{
    uint8_t write_page = (uint8_t)page;
    if (i2c) {
        uint8_t selected_sector;
        if (!sector || !ntag_i2c_poller_page(page_count, page, &selected_sector, &write_page))
            return RFAL_ERR_PARAM;
        if (selected_sector != *sector &&
            rfalT2TPollerSectorSelect(selected_sector) != RFAL_ERR_NONE)
            return RFAL_ERR_PROTO;
        *sector = selected_sector;
    }
    ReturnCode err = rfalT2TPollerWrite(write_page, data);
    uint8_t readback[16];
    uint16_t readback_len = 0U;
    if (err == RFAL_ERR_NONE)
        err = rfalT2TPollerRead(write_page, readback, sizeof(readback), &readback_len);
    if (err != RFAL_ERR_NONE) return err;
    return readback_len >= 4U && memcmp(readback, data, 4U) == 0 ?
           RFAL_ERR_NONE : RFAL_ERR_PROTO;
}

ReturnCode nfc_poller_pwd_auth(const uint8_t pwd[4], uint8_t pack[2])
{
    return PwdAuth_Ntag(pwd, pack);
}

ReturnCode nfc_poller_get_version(uint8_t *rxBuf, uint16_t rxBufLen, uint16_t *rcvLen)
{
    return GetVersion_Ntag(rxBuf, rxBufLen, rcvLen);
}
