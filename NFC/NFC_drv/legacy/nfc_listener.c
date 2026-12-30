/* See COPYING.txt for license details. */

/*
 ******************************************************************************
 * nfc_listener.c - NFC Listener Mode (Card Emulation)
 ******************************************************************************
 * 
 * [Purpose]
 * - Implements NFC-A Type 2 Tag (T2T) card emulation
 * - Handles T2T commands (READ, GET_VERSION, FAST_READ, WRITE, ULC AUTH, etc.)
 * - Synchronous transmission for strict timing requirements (FDT: 86~177μs)
 * 
 * [State Machine]
 * NOTINIT → IDLE → START_DISCOVERY → DISCOVERY → DATAEXCHANGE
 * 
 * [Key Flow]
 * 1. ListenIni(): Initialize RFAL in listener mode
 *    - Configure discovery parameters (LISTEN_TECH_A only)
 *    - Set UID, ATQA, SAK for emulation
 *    - Start rfalNfcDiscover()
 * 
 * 2. ListenerCycle(): Main processing loop
 *    - DISCOVERY: Wait for reader field, handle ACTIVATED state
 *    - DATAEXCHANGE: Process T2T commands from reader
 * 
 * 3. ACTIVATED → DATAEXCHANGE Transition:
 *    - rfal_nfc.c receives T2T command in LISTEN_ACTIVATED state
 *    - Data stored in gNfcDev.rxBuf.rfBuf
 *    - rfalNfcDataExchangeStart() retrieves already-received data pointer
 *    - rfalNfcDataExchangeGetStatus() checks if data exists
 *    - Transition to DATAEXCHANGE state
 * 
 * 4. T2T Command Processing (ceT2TDirectLoop()):
 *    - 0x30 (READ): Build page response, sync TX (500μs FWT)
 *    - 0x3A (FAST_READ): Build multi-page response, sync TX
 *    - 0x60 (GET_VERSION): Send version info, sync TX
 *    - 0xA2 (WRITE): Save page data, send ACK
 *    - After TX: Re-arm RX for next command
 * 
 * [Timing Critical]
 * - Uses rfalTransceiveBlockingTx() for immediate response
 * - FWT = 500μs (sufficient margin for T2T standard 86~177μs FDT)
 * - RX re-arm immediately after TX completion
 * 
 * [Phase States]
 * - CE_PHASE_WAIT_RX: Waiting for command from reader
 * - CE_PHASE_DATAEX: Data exchange in progress (TX completed)
 * 
 ******************************************************************************
 */
#include "nfc_poller.h"
#include "utils.h"
#include "rfal_nfc.h"
#include "rfal_t2t.h"
#include "rfal_utils.h"
#include "logger.h"

#include "st25r3916.h"
#include "st25r3916_com.h"
#include "rfal_utils.h"

#include "rfal_analogConfig.h"
#include "rfal_rf.h"
#include "uiView.h"
#include "nfc_driver.h"
#include "nfc_listener.h"
#include "common/nfc_ctx.h"
#include "common/nfc_classic_key.h"
#include "nfc_felica.h"
#include "lfrfid.h"
#include "rfal_nfc.h"
#include "mfc_crypto1.h"
#include "mfc_layout.h"
#include "nfc_ntag.h"
#include "nfc_mfu_info.h"
#include "nfc_ulc_auth.h"
#include "m1_rng.h"
#include "m1_settings.h"
#include "nfc_detect_reader.h"
#include "nfc_t4t_listener.h"
#include "nfc_nfcv_listener.h"
#include "nfc_slix_listener.h"
#include "rfal_nfcv.h"
#include "m1_rng.h"

/* Listener status is reported through the UI without card-content trace logs. */
#undef platformLog
#define platformLog(...) ((void)0)

#define NOTINIT             0     
#define IDLE                1     
#define START_DISCOVERY     3    
#define DISCOVERY           4    
#define SELECT              5     
#define DATAEXCHANGE        6     

uint8_t g_T2tCmd;

/* --- MFKey32 nonce capture globals --- */
volatile uint8_t  mfkey_sample_count   = 0;
mfkey_sample_t    mfkey_samples[MFKEY_MAX_SAMPLES];
volatile bool     mfkey_capture_enabled = false;

/*
 ******************************************************************************
 * LOCAL VARIABLES
 ******************************************************************************
 */
static uint16_t g_ceTxLenBytes = 0U;
static bool     g_ceTxPending  = false;
static nfc_ulc_listener_auth_t s_ulc_listener_auth;
static nfc_t4t_listener_t s_t4t_listener;
static nfcv_listener_t s_nfcv_listener;
static nfc_slix_listener_t s_slix_listener;

static rfalNfcDiscoverParam discParam;
static uint8_t              state = NOTINIT;
static bool                 multiSel;

static EmuPersona_t g_persona = EMU_PERSONA_RAW;
void Emu_SetPersona(EmuPersona_t p) { g_persona = p; }
EmuPersona_t Emu_GetPersona(void)   { return g_persona; }
static uint16_t ceT2T_FromDump(const uint8_t *rx, uint16_t rxLenBytes, uint8_t *tx, uint16_t txMaxLen);

/* CE state and buffer */
typedef enum {
    CE_PHASE_IDLE = 0,
    CE_PHASE_WAIT_RX,
    CE_PHASE_WAIT_TX,
    CE_PHASE_DATAEX,   /* Data exchange in progress */
} CePhase_t;

static rfalNfcDevice *s_ceActiveDev = NULL;
static uint8_t       *s_ceRxData    = NULL;
static uint16_t      *s_ceRxRcvLen  = NULL;
static uint8_t        g_ceTxBuf[560];  /* Must fit NTAG215 FAST_READ 0-134: 135*4=540 bytes */
static bool s_firstRxHandled = false;
static CePhase_t     s_cePhase   = CE_PHASE_IDLE;
static uint8_t       *s_rxData    = NULL;   // Buffer pointer managed by RFAL
static uint16_t      *s_rcvLen    = NULL;
static rfalNfcDevice *s_active_dev = NULL;
static volatile bool s_listener_stop = false;
static bool          s_wasActivated = false;
static bool          s_firstRxPending = false;

static uint16_t s_lastRxBits;
static uint8_t  s_lastRxBuf[32]; /* As needed length */


/* Odd parity of a byte (1 if odd number of 1-bits, 0 if even) */
static inline uint8_t oddParity8(uint8_t x)
{
    x ^= x >> 4;
    x ^= x >> 2;
    x ^= x >> 1;
    return x & 1;
}

/* Shared TX completion helper */
static bool ceWaitTxDone(void)
{
    for (uint32_t t = 0; t < 100000; t++) {
        if (st25r3916GetInterrupt(ST25R3916_IRQ_MASK_TXE) & ST25R3916_IRQ_MASK_TXE)
            return true;
    }
    return false;
}

/*============================================================================*/
/**
 * @brief Send 4-bit short frame (ACK/NAK) — no parity, no CRC
 * Per NTAG/T2T spec: ACK=0xA, NAK=0x0, AUTH_NAK=0x4
 */
/*============================================================================*/
static bool ceDirectTxShort(uint8_t nibble)
{
    st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
    st25r3916GetInterrupt(0xFFFFFFFF);

    /* Disable auto-parity for short frames */
    st25r3916SetRegisterBits(ST25R3916_REG_ISO14443A_NFC,
                             ST25R3916_REG_ISO14443A_NFC_no_tx_par);

    st25r3916SetNumTxBits(4);
    st25r3916WriteFifo(&nibble, 1);
    st25r3916ExecuteCommand(ST25R3916_CMD_TRANSMIT_WITHOUT_CRC);

    bool ok = ceWaitTxDone();

    /* Restore auto-parity */
    st25r3916ClrRegisterBits(ST25R3916_REG_ISO14443A_NFC,
                             ST25R3916_REG_ISO14443A_NFC_no_tx_par);
    return ok;
}

/*============================================================================*/
/**
 * @brief Send data with custom (encrypted) parity — for MFC Crypto-1
 *
 * Packs data bytes with caller-supplied parity bits into a raw bit stream.
 * Sets no_tx_par so the ST25R3916 sends the bit stream as-is.
 * NFC-A LSB-first bit ordering: bit 0 of each byte is transmitted first.
 *
 * @param data     Data bytes (already encrypted)
 * @param parity   Parity bits packed 1 bit per data byte (bit 0 = byte 0 parity)
 * @param numBytes Number of data bytes
 */
/*============================================================================*/
static bool ceDirectTxEncryptedParity(const uint8_t *data, const uint8_t *parity, uint16_t numBytes)
{
    /* Pack data + parity: for each data byte, 8 data bits + 1 parity bit = 9 bits.
     * Total bits = numBytes * 9. Pack into a byte array (LSB first). */
    uint8_t packed[32]; /* Enough for 18 bytes * 9 bits / 8 = 21 packed bytes */
    uint16_t totalBits = numBytes * 9;
    uint16_t packedLen = (totalBits + 7) / 8;

    if (packedLen > sizeof(packed)) return false;
    memset(packed, 0, packedLen);

    uint16_t bitPos = 0;
    for (uint16_t i = 0; i < numBytes; i++) {
        /* 8 data bits (LSB first) */
        for (uint8_t b = 0; b < 8; b++) {
            if (data[i] & (1 << b)) {
                packed[bitPos / 8] |= (1 << (bitPos % 8));
            }
            bitPos++;
        }
        /* 1 parity bit */
        if (parity[i / 8] & (1 << (i % 8))) {
            packed[bitPos / 8] |= (1 << (bitPos % 8));
        }
        bitPos++;
    }

    st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
    st25r3916GetInterrupt(0xFFFFFFFF);

    /* Disable auto-parity — we supply our own */
    st25r3916SetRegisterBits(ST25R3916_REG_ISO14443A_NFC,
                             ST25R3916_REG_ISO14443A_NFC_no_tx_par);

    st25r3916SetNumTxBits(totalBits);
    st25r3916WriteFifo(packed, packedLen);
    st25r3916ExecuteCommand(ST25R3916_CMD_TRANSMIT_WITHOUT_CRC);

    bool ok = ceWaitTxDone();

    /* Restore auto-parity */
    st25r3916ClrRegisterBits(ST25R3916_REG_ISO14443A_NFC,
                             ST25R3916_REG_ISO14443A_NFC_no_tx_par);
    return ok;
}

/*============================================================================*/
/**
 * @brief Direct CE TX — write FIFO + TRANSMIT_WITH_CRC (Flipper-style)
 */
/*============================================================================*/
static bool ceDirectTx(const uint8_t *data, uint16_t len)
{
    st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
    st25r3916GetInterrupt(0xFFFFFFFF);
    st25r3916SetNumTxBits(rfalConvBytesToBits(len));
    if (len > 0 && data != NULL) st25r3916WriteFifo(data, len);
    st25r3916ExecuteCommand(ST25R3916_CMD_TRANSMIT_WITH_CRC);
    return ceWaitTxDone();
}

/*============================================================================*/
/**
 * @brief Direct CE TX without CRC — for MFC nT (standard parity, no CRC)
 */
/*============================================================================*/
static bool ceDirectTxNoCrc(const uint8_t *data, uint16_t len)
{
    st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
    st25r3916GetInterrupt(0xFFFFFFFF);
    st25r3916SetNumTxBits(rfalConvBytesToBits(len));
    if (len > 0 && data != NULL) st25r3916WriteFifo(data, len);
    st25r3916ExecuteCommand(ST25R3916_CMD_TRANSMIT_WITHOUT_CRC);
    return ceWaitTxDone();
}

/*============================================================================*/
/**
 * @brief Direct CE RX with no_rx_par — for receiving MFC encrypted frames
 * Disables parity checking so encrypted parity doesn't cause errors.
 */
/*============================================================================*/
static uint16_t ceDirectRxNoPar(uint8_t *buf, uint16_t bufSize)
{
    st25r3916SetRegisterBits(ST25R3916_REG_ISO14443A_NFC,
                             ST25R3916_REG_ISO14443A_NFC_no_rx_par);

    st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
    st25r3916GetInterrupt(0xFFFFFFFF);
    st25r3916ExecuteCommand(ST25R3916_CMD_UNMASK_RECEIVE_DATA);

    const uint32_t allIrqs = ST25R3916_IRQ_MASK_RXE | ST25R3916_IRQ_MASK_EOF |
                             ST25R3916_IRQ_MASK_ERR1 | ST25R3916_IRQ_MASK_ERR2;

    uint16_t result = 0;
    for (;;) {
        uint32_t irqs = st25r3916GetInterrupt(allIrqs);
        if (irqs & ST25R3916_IRQ_MASK_EOF) break;
        if (irqs & (ST25R3916_IRQ_MASK_ERR1 | ST25R3916_IRQ_MASK_ERR2)) {
            st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
            st25r3916GetInterrupt(0xFFFFFFFF);
            st25r3916ExecuteCommand(ST25R3916_CMD_UNMASK_RECEIVE_DATA);
            continue;
        }
        if (irqs & ST25R3916_IRQ_MASK_RXE) {
            uint16_t numBytes = st25r3916GetNumFIFOBytes();
            if (numBytes > 0 && numBytes <= bufSize) {
                st25r3916ReadFifo(buf, numBytes);
                result = numBytes; /* No CRC stripping — encrypted frames don't have standard CRC */
            }
            break;
        }
        if (!st25r3916IsExtFieldOn()) break;
    }

    st25r3916ClrRegisterBits(ST25R3916_REG_ISO14443A_NFC,
                             ST25R3916_REG_ISO14443A_NFC_no_rx_par);
    return result;
}

/*============================================================================*/
/**
 * @brief Direct CE RX — wait for reader command, read FIFO (Flipper-style)
 * @return Number of bytes received, 0 on timeout/field-off
 */
/*============================================================================*/
static uint16_t ceDirectRx(uint8_t *buf, uint16_t bufSize)
{
    /* Arm RX */
    st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
    st25r3916GetInterrupt(0xFFFFFFFF);
    st25r3916ExecuteCommand(ST25R3916_CMD_UNMASK_RECEIVE_DATA);

    /* Wait for RXE (command received) or field-off */
    const uint32_t allIrqs = ST25R3916_IRQ_MASK_RXE | ST25R3916_IRQ_MASK_EOF |
                             ST25R3916_IRQ_MASK_ERR1 | ST25R3916_IRQ_MASK_ERR2 |
                             ST25R3916_IRQ_MASK_PAR  | ST25R3916_IRQ_MASK_CRC;

    for (;;) {
        uint32_t irqs = st25r3916GetInterrupt(allIrqs);

        if (irqs & ST25R3916_IRQ_MASK_EOF) {
            return 0;  /* Field off */
        }

        if (irqs & (ST25R3916_IRQ_MASK_ERR1 | ST25R3916_IRQ_MASK_ERR2 |
                     ST25R3916_IRQ_MASK_PAR  | ST25R3916_IRQ_MASK_CRC)) {
            /* RX error — clear FIFO and re-arm */
            st25r3916ExecuteCommand(ST25R3916_CMD_CLEAR_FIFO);
            st25r3916GetInterrupt(0xFFFFFFFF);
            st25r3916ExecuteCommand(ST25R3916_CMD_UNMASK_RECEIVE_DATA);
            continue;
        }

        if (irqs & ST25R3916_IRQ_MASK_RXE) {
            uint16_t numBytes = st25r3916GetNumFIFOBytes();
            if (numBytes < 3 || numBytes > bufSize) {
                return 0;  /* Too short (need at least cmd + CRC) or overflow */
            }
            st25r3916ReadFifo(buf, numBytes);
            /* Strip 2-byte CRC_A — reader appends it, we don't need it */
            return numBytes - 2;
        }

        /* Check field still present periodically */
        if (!st25r3916IsExtFieldOn()) {
            return 0;
        }
    }
}

static bool ceULCGetKey(uint8_t key[NFC_ULC_AUTH_KEY_SIZE])
{
    if (nfc_ctx_get_t2t_page_count() != 48U) return false;
    if (nfc_ctx_get_auth_key(key, NFC_AUTH_KEY_ULC)) return true;

    bool pages_valid = true;
    bool nonzero = false;
    for (uint8_t page = 44U; page < 48U; page++) {
        if (!nfc_ctx_get_t2t_page(page, &key[(page - 44U) * 4U])) {
            pages_valid = false;
            break;
        }
        for (uint8_t i = 0; i < 4U; i++)
            nonzero |= key[(page - 44U) * 4U + i] != 0U;
    }
    if (pages_valid && nonzero) return true;
    memcpy(key, nfc_ulc_auth_sample_key, NFC_ULC_AUTH_KEY_SIZE);
    return true;
}

static bool ceULCPageAccess(uint16_t page, bool write)
{
    if (nfc_ctx_get_t2t_page_count() != 48U) return true;
    uint8_t auth0_page[4] = {0};
    uint8_t auth1_page[4] = {0};
    nfc_ctx_get_t2t_page(42U, auth0_page);
    nfc_ctx_get_t2t_page(43U, auth1_page);
    return nfc_ulc_listener_page_access(page, write, auth0_page[0], auth1_page[0],
                                        s_ulc_listener_auth.authenticated);
}

static __attribute__((noinline)) bool ceULCAuthCommand(const uint8_t *cmd, uint16_t cmd_len)
{
    uint8_t key[NFC_ULC_AUTH_KEY_SIZE];
    uint8_t response[NFC_ULC_AUTH_BLOCK_SIZE + 1U];
    bool ok = false;
    if (cmd[0] == 0x1A && cmd_len == 2U && ceULCGetKey(key)) {
        uint8_t rnd_b[NFC_ULC_AUTH_BLOCK_SIZE];
        for (uint8_t i = 0; i < sizeof(rnd_b); i++) rnd_b[i] = (uint8_t)m1_rng_get();
        ok = nfc_ulc_listener_auth_start(&s_ulc_listener_auth, key, rnd_b, response);
    } else if (cmd[0] == 0xAF && cmd_len == NFC_ULC_AUTH_REQUEST_SIZE + 1U &&
               ceULCGetKey(key)) {
        ok = nfc_ulc_listener_auth_finish(&s_ulc_listener_auth, key, &cmd[1], response);
    }
    memset(key, 0, sizeof(key));
    if (!ok) {
        nfc_ulc_listener_auth_reset(&s_ulc_listener_auth);
        return ceDirectTxShort(0x00);
    }
    return ceDirectTx(response, sizeof(response));
}

static __attribute__((noinline)) bool ceT2TWritePage(uint16_t page, uint8_t sector,
    uint16_t requested, nfc_mfu_access_t *access, const uint8_t data[4])
{
    if (!ceULCPageAccess(requested, true)) return false;
    uint16_t page_count = nfc_ctx_get_t2t_page_count();
    uint16_t lock_page = nfc_mfu_dynamic_lock_page(page_count, access->config_page);
    uint8_t static_page[4], dynamic_page[4], current[4], output[4];
    const uint8_t *static_data = nfc_ctx_get_t2t_page(2U, static_page) ? static_page : NULL;
    const uint8_t *dynamic_data = lock_page != UINT16_MAX &&
        nfc_ctx_get_t2t_page(lock_page, dynamic_page) ? dynamic_page : NULL;
    const uint8_t *current_data = nfc_ctx_get_t2t_page(page, current) ? current : NULL;
    if (!nfc_mfu_prepare_write(access, page_count, sector, requested, static_data,
                               dynamic_data, current_data, data, output))
        return false;
    nfc_ctx_set_t2t_page(page, output);
    return true;
}

/*============================================================================*/
/**
 * @brief T2T CE hardware loop — runs after RFAL activation, bypasses RFAL
 *        entirely for data exchange (same approach as Flipper Zero).
 *
 * Processes T2T commands until field drops. RFAL is not involved in
 * the command/response cycle — only direct ST25R3916 register access.
 */
/*============================================================================*/
static __attribute__((noinline)) void ceT2TDirectLoop(const uint8_t *firstCmd, uint16_t firstCmdLen)
{
    uint8_t rxBuf[32];
    const uint8_t *cmd;
    uint16_t cmdLen;
    bool firstPass = true;
    const uint16_t pageCnt = nfc_ctx_get_t2t_page_count();
    uint8_t version[8];
    const bool have_version = nfc_ctx_get_t2t_version(version);
    nfc_mfu_caps_t caps = {0};
    const bool have_caps = have_version &&
                           nfc_mfu_version_capabilities(version, sizeof(version), &caps);
    const bool i2c = have_version && ntag_i2c_model(pageCnt, version);
    ntag_sector_state_t sector = {0};
    nfc_mfu_access_t access = {
        .enabled = have_caps && (caps.counter_count > 0U || (i2c && caps.signature)),
        .config_page = i2c ? 227U : (pageCnt >= 4U ? pageCnt - 4U : 0U),
    };
    const bool compatible_write = !i2c &&
        (pageCnt == 16U || pageCnt == 20U || pageCnt == 41U || pageCnt == 42U ||
         pageCnt == 45U || pageCnt == 48U || pageCnt == 135U || pageCnt == 231U);
    if (access.enabled) {
        uint8_t config[4], control[4];
        if (nfc_ctx_get_t2t_page(access.config_page, config) &&
            nfc_ctx_get_t2t_page(access.config_page + 1U, control)) {
            access.auth0 = config[3];
            access.access = control[0];
            access.vctid = control[1];
            access.mirror_config = config[0];
            access.mirror_page = config[2];
        } else {
            access.auth0 = 0U;
            access.access = 0xC0U;
        }
    }

    /* Process first command that arrived during activation */
    cmd    = firstCmd;
    cmdLen = firstCmdLen;

    for (;;) {
        if (!firstPass) {
            cmdLen = ceDirectRx(rxBuf, sizeof(rxBuf));
            if (cmdLen == 0) break;  /* Field off or error */
            cmd = rxBuf;
        }
        firstPass = false;

        if (cmdLen < 1) goto command_silent;
        if (access.write_pending) {
            access.write_pending = false;
            bool written = cmdLen == 16U && ceT2TWritePage(access.write_page, 0U,
                access.write_page, &access, cmd);
            if (!written) goto command_nak;
            if (!ceDirectTxShort(0x0A)) return;
            continue;
        }
        ntag_sector_response_t sector_response =
            ntag_sector_select_step(&sector, i2c, cmd, cmdLen);
        if (sector_response != NTAG_SECTOR_NOT_HANDLED) {
            if (sector_response == NTAG_SECTOR_ACK) {
                if (!ceDirectTxShort(0x0A)) return;
            } else if (sector_response == NTAG_SECTOR_NAK) {
                goto command_nak;
            }
            continue;
        }
        uint8_t c = cmd[0];
        if (s_ulc_listener_auth.awaiting_reader && c != 0xAF)
            nfc_ulc_listener_auth_reset(&s_ulc_listener_auth);

        switch (c) {
            case 0x30: {  /* READ */
                if (cmdLen < 2) goto command_silent;
                uint8_t startPage = cmd[1];
                if (i2c && ntag_i2c_page(pageCnt, sector.sector, startPage) == UINT16_MAX) {
                    goto command_nak;
                }
                if (!ceULCPageAccess(startPage, false) ||
                    !nfc_mfu_page_access(&access, startPage, false)) {
                    goto command_nak;
                }
                uint16_t txLen = 0;
                uint8_t pg[4];
                nfc_mfu_mirror_start(&access, caps.counter_first, nfc_ctx_get()->head.uid,
                    nfc_ctx_get()->head.uid_len, startPage, nfc_ctx_get()->t2t.counters[2]);
                for (uint8_t i = 0; i < 4; i++) {
                    uint16_t p = (uint16_t)startPage + i;
                    if (i2c) p = ntag_i2c_page(pageCnt, sector.sector, p);
                    else if (pageCnt > 0 && p >= pageCnt) p = p % pageCnt;
                    if (p == UINT16_MAX || !ceULCPageAccess(p, false) ||
                        !nfc_mfu_page_access(&access, p, false) ||
                        !nfc_ctx_get_t2t_page(p, pg))
                        memset(pg, 0, 4);
                    ntag_mask_password_page(pageCnt, p, pg, settings_show_key_blocks());
                    nfc_mfu_mirror_page(&access, p, pg);
                    memcpy(&g_ceTxBuf[txLen], pg, 4);
                    txLen += 4;
                }
                nfc_mfu_single_counter_read(&access, caps.counter_first,
                    &nfc_ctx_get()->t2t.counters[2]);
                if (!ceDirectTx(g_ceTxBuf, txLen)) return;
                break;
            }

            case 0x3A: {  /* FAST_READ */
                if (cmdLen < 3) goto command_silent;
                uint8_t sp = cmd[1], ep = cmd[2];
                if (ep < sp) goto command_silent;
                if (i2c) {
                    if (ntag_i2c_page(pageCnt, sector.sector, sp) == UINT16_MAX ||
                        ntag_i2c_page(pageCnt, sector.sector, ep) == UINT16_MAX) {
                        goto command_nak;
                    }
                } else {
                    if (sp >= pageCnt) goto command_silent;
                    if (ep >= pageCnt) ep = (uint8_t)(pageCnt - 1);
                }
                if (!ceULCPageAccess(sp, false) || !ceULCPageAccess(ep, false) ||
                    !nfc_mfu_page_access(&access, sp, false) ||
                    !nfc_mfu_page_access(&access, ep, false)) {
                    goto command_nak;
                }
                uint16_t txLen = 0;
                uint8_t pg[4];
                nfc_mfu_mirror_start(&access, caps.counter_first, nfc_ctx_get()->head.uid,
                    nfc_ctx_get()->head.uid_len, sp, nfc_ctx_get()->t2t.counters[2]);
                for (uint16_t i = sp; i <= ep; i++) {
                    if (txLen + 4 > sizeof(g_ceTxBuf)) break;
                    uint16_t p = i2c ? ntag_i2c_page(pageCnt, sector.sector, i) : i;
                    if (p == UINT16_MAX || !nfc_ctx_get_t2t_page(p, pg)) memset(pg, 0, 4);
                    ntag_mask_password_page(pageCnt, p, pg, settings_show_key_blocks());
                    nfc_mfu_mirror_page(&access, p, pg);
                    memcpy(&g_ceTxBuf[txLen], pg, 4);
                    txLen += 4;
                }
                nfc_mfu_single_counter_read(&access, caps.counter_first,
                    &nfc_ctx_get()->t2t.counters[2]);
                if (!ceDirectTx(g_ceTxBuf, txLen)) return;
                break;
            }

            case 0x60: {  /* GET_VERSION */
                if (!have_version) goto command_silent;
                if (!ceDirectTx(version, 8)) return;
                break;
            }

            case 0x1A:
            case 0xAF: {
                if (!ceULCAuthCommand(cmd, cmdLen)) return;
                break;
            }

            case 0x1B: {  /* PWD_AUTH */
                if (cmdLen != 5U || !access.enabled) goto command_silent;
                nfc_ctx_set_captured_pwd(&cmd[1]);
                uint8_t password[4];
                const uint8_t *expected = nfc_ctx_get_t2t_page(pageCnt - 2U, password) ?
                                          password : NULL;
                nfc_mfu_auth_result_t auth = nfc_mfu_authenticate(
                    expected, &cmd[1], access.access & 7U, i2c && version[5] == 2U,
                    &nfc_ctx_get()->t2t.auth_attempts, &access.authenticated);
                if (auth == NFC_MFU_AUTH_SUCCESS) {
                    if (!nfc_ctx_get_t2t_page(pageCnt - 1U, password)) {
                        access.authenticated = false;
                        goto command_nak;
                    }
                    g_ceTxBuf[0] = password[0];
                    g_ceTxBuf[1] = password[1];
                    if (!ceDirectTx(g_ceTxBuf, 2)) return;
                } else if (!ceDirectTxShort(auth == NFC_MFU_AUTH_LIMIT ? 0x04 : 0x00)) {
                    return;
                }
                break;
            }

            case 0x4B: {  /* VCSL */
                if (cmdLen != 21U || !have_caps || version[2] != 0x03U ||
                    caps.counter_first != 0U)
                    goto command_silent;
                g_ceTxBuf[0] = access.vctid;
                if (!ceDirectTx(g_ceTxBuf, 1)) return;
                break;
            }

            case 0x39: {  /* READ_CNT */
                if (cmdLen != 2U || !have_caps || cmd[1] < caps.counter_first ||
                    cmd[1] >= caps.counter_first + caps.counter_count) {
                    goto command_nak;
                }
                if (caps.counter_first == 2U &&
                    ((access.access & 0x10U) == 0U ||
                     ((access.access & 0x08U) != 0U && !access.authenticated))) {
                    goto command_nak;
                }
                uint32_t value = nfc_ctx_get()->t2t.counters[cmd[1]];
                g_ceTxBuf[0] = (uint8_t)value;
                g_ceTxBuf[1] = (uint8_t)(value >> 8U);
                g_ceTxBuf[2] = (uint8_t)(value >> 16U);
                if (!ceDirectTx(g_ceTxBuf, 3)) return;
                break;
            }

            case 0x3C: {  /* READ_SIG */
                if (cmdLen != 2U || !have_caps || !caps.signature) goto command_silent;
                memcpy(g_ceTxBuf, nfc_ctx_get()->t2t.signature, 32);
                if (!ceDirectTx(g_ceTxBuf, 32)) return;
                break;
            }

            case 0x3E: {  /* CHECK_TEARING */
                if (cmdLen != 2U || !have_caps || version[2] != 0x03U ||
                    caps.counter_first != 0U || cmd[1] >= 3U) {
                    goto command_nak;
                }
                g_ceTxBuf[0] = nfc_ctx_get()->t2t.tearing[cmd[1]];
                if (!ceDirectTx(g_ceTxBuf, 1)) return;
                break;
            }

            case 0xA5: {  /* INCR_CNT */
                if (cmdLen != 6U || !have_caps || version[2] != 0x03U ||
                    caps.counter_first != 0U || caps.counter_count != 3U)
                    goto command_silent;
                if (cmd[1] >= 3U ||
                    !nfc_mfu_counter_add(&nfc_ctx_get()->t2t.counters[cmd[1]], &cmd[2])) {
                    goto command_nak;
                }
                if (!ceDirectTxShort(0x0A)) return;
                break;
            }

            case 0xA0: {  /* COMPAT_WRITE phase 1 */
                if (cmdLen != 2U || !compatible_write || cmd[1] < 2U ||
                    cmd[1] >= pageCnt) {
                    goto command_nak;
                }
                access.write_page = cmd[1];
                access.write_pending = true;
                if (!ceDirectTxShort(0x0A)) return;
                break;
            }

            case 0xA6: {  /* FAST_WRITE; SRAM contents are not emulated */
                if (cmdLen != 67U || !i2c || !caps.signature) goto command_silent;
                if (cmd[1] != 0xF0U || cmd[2] != 0xFFU) {
                    goto command_nak;
                }
                if (!ceDirectTxShort(0x0A)) return;
                break;
            }

            case 0xA2: {  /* WRITE → 4-bit ACK */
                if (cmdLen != 6U) goto command_silent;
                uint16_t page = i2c ? ntag_i2c_page(pageCnt, sector.sector, cmd[1]) : cmd[1];
                if (page == UINT16_MAX ||
                    !ceT2TWritePage(page, sector.sector, cmd[1], &access, &cmd[2])) {
                    goto command_nak;
                }
                if (!ceDirectTxShort(0x0A)) return;
                break;
            }

            default:
                goto command_silent;
        }
        continue;

command_silent:
        access.authenticated = false;
        nfc_ulc_listener_auth_reset(&s_ulc_listener_auth);
        continue;

command_nak:
        access.authenticated = false;
        nfc_ulc_listener_auth_reset(&s_ulc_listener_auth);
        if (!ceDirectTxShort(0x00)) return;
    }
}


/*
 ******************************************************************************
 * MIFARE Classic Card Emulation State
 ******************************************************************************
 */
typedef enum {
    MFC_CE_IDLE = 0,
    MFC_CE_SENT_NT,   /* Sent nT, waiting for reader's {nR, aR} */
    MFC_CE_AUTHED,    /* Authenticated — subsequent commands are encrypted */
} MfcCePhase_t;

static struct {
    crypto1_state_t cs;
    MfcCePhase_t    phase;
    uint32_t        nT;
    uint32_t        uid32;
    bool            key_valid;
} s_mfcCe;

/* Determine sector number from block number */
static uint16_t ceMfc_SectorOfBlock(uint16_t blockNo)
{
    if (blockNo < 128) return blockNo / 4;
    return (uint16_t)(32 + (blockNo - 128) / 16);
}

/* Get sector trailer block number */
static uint16_t ceMfc_TrailerOfSector(uint16_t sector)
{
    if (sector < 32) return (uint16_t)(sector * 4 + 3);
    return (uint16_t)(128 + (sector - 32) * 16 + 15);
}

/* Extract key from dump sector trailer for a given block */
static bool ceMfc_GetKeyForBlock(uint8_t blockNo, uint8_t keyType, uint8_t key[6])
{
    nfc_run_ctx_t *c = nfc_ctx_get();
    if (!c || !c->dump.has_dump || !c->dump.data) return false;
    if (c->dump.unit_size != MFC_BLOCK_SIZE) return false;

    uint16_t sector  = ceMfc_SectorOfBlock(blockNo);
    uint16_t trailer = ceMfc_TrailerOfSector(sector);

    if (trailer >= c->dump.unit_count) return false;
    if (!nfc_classic_key_bytes_valid(&c->dump, trailer, keyType == MFC_CMD_AUTH_A))
        return false;

    uint8_t *td = &c->dump.data[trailer * MFC_BLOCK_SIZE];
    if (keyType == MFC_CMD_AUTH_A)
        memcpy(key, &td[0], MFC_KEY_LEN);   /* Key A at offset 0 */
    else
        memcpy(key, &td[10], MFC_KEY_LEN);  /* Key B at offset 10 */
    return true;
}

/* Get block data from dump */
static bool ceMfc_GetBlockData(uint8_t blockNo, uint8_t out[MFC_BLOCK_SIZE])
{
    nfc_run_ctx_t *c = nfc_ctx_get();
    if (!c || !c->dump.has_dump || !c->dump.data) return false;
    if (blockNo >= c->dump.unit_count) return false;

    memcpy(out, &c->dump.data[(uint32_t)blockNo * MFC_BLOCK_SIZE], MFC_BLOCK_SIZE);
    nfc_classic_mask_trailer_keys(blockNo, out, settings_show_key_blocks());
    return true;
}

/* Compute ISO14443A CRC over buf[0..len-1] */
static uint16_t ceMfc_CrcA(const uint8_t *buf, uint16_t len)
{
    uint16_t crc = 0x6363;
    for (uint16_t i = 0; i < len; i++) {
        uint8_t bt = buf[i];
        bt ^= (uint8_t)(crc & 0xFF);
        bt ^= (bt << 4);
        crc = (crc >> 8) ^ ((uint16_t)bt << 8) ^ ((uint16_t)bt << 3) ^ ((uint16_t)bt >> 4);
    }
    return crc;
}

/* Tracking variables for mfkey capture (last AUTH cmd and block) */
static uint8_t s_mfcLastAuthCmd  = 0;
static uint8_t s_mfcLastAuthBlk  = 0;

/*============================================================================*/
/* CeHandleMfcCmdRx — Handle MIFARE Classic command in CE mode               */
/*                                                                            */
/* State machine:                                                             */
/* MFC_CE_IDLE    → Receive AUTH cmd → send nT → MFC_CE_SENT_NT              */
/* MFC_CE_SENT_NT → Receive {nR,aR}  → verify  → send aT → MFC_CE_AUTHED   */
/* MFC_CE_AUTHED  → Receive encrypted cmd → process → send encrypted response*/
/*============================================================================*/
static bool CeHandleMfcCmdRx(const uint8_t *rx, uint16_t rxBits)
{
    if (!rx || rxBits < 8) return false;
    uint16_t rxBytes = rfalConvBitsToBytes(rxBits);
    ReturnCode err;

    switch (s_mfcCe.phase) {

    case MFC_CE_IDLE:
    {
        /* Expecting AUTH command: 0x60 or 0x61 + blockNo (CRC stripped by RFAL) */
        if (rxBytes < 2) return false;
        uint8_t cmd     = rx[0];
        uint8_t blockNo = rx[1];

        if (cmd != MFC_CMD_AUTH_A && cmd != MFC_CMD_AUTH_B) {
            /* Not an AUTH — might be HALT or unexpected */
            return false;
        }

        uint8_t key[MFC_KEY_LEN];
        bool key_valid = ceMfc_GetKeyForBlock(blockNo, cmd, key);
        if (!nfc_mfc_listener_auth_permitted(key_valid, mfkey_capture_enabled)) {
            platformLog("[CE-MFC] no key for block %u\r\n", blockNo);
            return false;
        }
        s_mfcCe.key_valid = key_valid;

        /* Generate nT from HAL tick */
        extern uint32_t HAL_GetTick(void);
        s_mfcCe.nT = HAL_GetTick() * 0x19660D + 0x3C6EF35F;

        /* Initialize Crypto-1 when the key is known. Detect Reader can still
         * transmit nT and capture the reader response without one. */
        if (key_valid) {
            uint64_t key64 = 0;
            for (int i = 0; i < MFC_KEY_LEN; i++)
                key64 = (key64 << 8) | key[i];
            crypto1_init(&s_mfcCe.cs, key64);
            crypto1_word(&s_mfcCe.cs, s_mfcCe.uid32 ^ s_mfcCe.nT, 0);
        }

        /* Send nT (4 bytes, no CRC, standard parity — correct for this frame) */
        uint8_t nTbuf[4];
        nTbuf[0] = (uint8_t)(s_mfcCe.nT >> 24);
        nTbuf[1] = (uint8_t)(s_mfcCe.nT >> 16);
        nTbuf[2] = (uint8_t)(s_mfcCe.nT >> 8);
        nTbuf[3] = (uint8_t)(s_mfcCe.nT);

        if (!ceDirectTxNoCrc(nTbuf, sizeof(nTbuf))) {
            s_mfcCe.phase = MFC_CE_IDLE;
            return false;
        }

        s_mfcLastAuthCmd = cmd;
        s_mfcLastAuthBlk = blockNo;
        s_mfcCe.phase = MFC_CE_SENT_NT;

        /* RX re-arm happens in ceDirectRx when listener loop calls us next,
         * or we can use the RFAL re-arm for compatibility with the existing
         * MFC state machine that returns to the listener loop between phases */
        err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
        if (err == RFAL_ERR_NONE) {
            s_cePhase = CE_PHASE_WAIT_RX;
        }
        return true;
    }

    case MFC_CE_SENT_NT:
    {
        /* Expecting encrypted {nR, aR} — 8 bytes from reader */
        if (rxBytes < 8) {
            platformLog("[CE-MFC] {nR,aR} too short: %u bytes\r\n", rxBytes);
            s_mfcCe.phase = MFC_CE_IDLE;
            return false;
        }

        /* Extract encrypted {nR, aR} before cipher processes them */
        uint32_t enR = ((uint32_t)rx[0] << 24) | ((uint32_t)rx[1] << 16) |
                       ((uint32_t)rx[2] << 8)  | (uint32_t)rx[3];
        uint32_t eaR = ((uint32_t)rx[4] << 24) | ((uint32_t)rx[5] << 16) |
                       ((uint32_t)rx[6] << 8)  | (uint32_t)rx[7];

        /* --- MFKey32 nonce capture (before cipher state is modified) --- */
        if (mfkey_capture_enabled && mfkey_sample_count < MFKEY_MAX_SAMPLES) {
            mfkey_samples[mfkey_sample_count].uid     = s_mfcCe.uid32;
            mfkey_samples[mfkey_sample_count].nt      = s_mfcCe.nT;
            mfkey_samples[mfkey_sample_count].nr      = enR;
            mfkey_samples[mfkey_sample_count].ar      = eaR;
            mfkey_samples[mfkey_sample_count].keyType  = s_mfcLastAuthCmd;
            mfkey_samples[mfkey_sample_count].sector   = ceMfc_SectorOfBlock(s_mfcLastAuthBlk);
            mfkey_sample_count++;
            platformLog("[MFKEY] captured nonce #%u: sector=%u keyType=%02X\r\n",
                        mfkey_sample_count, ceMfc_SectorOfBlock(s_mfcLastAuthBlk), s_mfcLastAuthCmd);
        }

        if (!s_mfcCe.key_valid) {
            s_mfcCe.phase = MFC_CE_IDLE;
            err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
            if (err == RFAL_ERR_NONE) {
                s_cePhase = CE_PHASE_WAIT_RX;
            }
            return true;
        }

        /* Decrypt nR: keystream = crypto1_word(enR, is_encrypted=1) */
        uint32_t ks1 = crypto1_word(&s_mfcCe.cs, enR, 1);
        (void)ks1; /* nR = enR ^ ks1, but we don't need nR itself */

        /* Decrypt aR */
        uint32_t ks2 = crypto1_word(&s_mfcCe.cs, 0, 0);
        uint32_t aR  = eaR ^ ks2;

        /* Verify aR == suc64(nT) */
        uint32_t expected_aR = mfc_prng_successor(s_mfcCe.nT, 64);
        if (aR != expected_aR) {
            platformLog("[CE-MFC] auth verify FAILED\r\n");
            s_mfcCe.phase = MFC_CE_IDLE;
            return false;
        }

        /* Compute and send encrypted aT = suc96(nT) with encrypted parity */
        uint32_t aT  = mfc_prng_successor(s_mfcCe.nT, 96);
        uint8_t aTplain[4] = {
            (uint8_t)(aT >> 24), (uint8_t)(aT >> 16),
            (uint8_t)(aT >> 8),  (uint8_t)(aT)
        };

        uint8_t aTbuf[4];
        uint8_t aTpar = 0; /* Packed parity: bit i = encrypted parity for byte i */
        for (int i = 0; i < 4; i++) {
            uint8_t parBit = crypto1_parity_bit(&s_mfcCe.cs) ^ oddParity8(aTplain[i]);
            aTpar |= (parBit << i);
            uint8_t ks = crypto1_byte(&s_mfcCe.cs, 0, 0);
            aTbuf[i] = aTplain[i] ^ ks;
        }

        if (!ceDirectTxEncryptedParity(aTbuf, &aTpar, 4)) {
            s_mfcCe.phase = MFC_CE_IDLE;
            return false;
        }

        s_mfcCe.phase = MFC_CE_AUTHED;

        err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
        if (err == RFAL_ERR_NONE) {
            s_cePhase = CE_PHASE_WAIT_RX;
        }
        return true;
    }

    case MFC_CE_AUTHED:
    {
        /* All commands are encrypted. Decrypt first. */
        if (rxBytes < 4) {
            s_mfcCe.phase = MFC_CE_IDLE;
            return false;
        }

        /* Decrypt received command (4 bytes: cmd + arg + CRC) */
        uint8_t plain[4];
        for (int i = 0; i < 4 && i < (int)rxBytes; i++) {
            uint8_t ks = crypto1_byte(&s_mfcCe.cs, rx[i], 1);
            plain[i] = rx[i] ^ ks;
        }

        uint8_t cmd = plain[0];

        if (cmd == MFC_CMD_READ) {
            /* READ command: send encrypted block data + CRC */
            uint8_t blockNo = plain[1];
            uint8_t blockData[MFC_BLOCK_SIZE];

            if (!ceMfc_GetBlockData(blockNo, blockData)) {
                memset(blockData, 0x00, MFC_BLOCK_SIZE);
            }

            /* Append CRC to block data */
            uint8_t resp[18]; /* 16 data + 2 CRC */
            memcpy(resp, blockData, MFC_BLOCK_SIZE);
            uint16_t crc = ceMfc_CrcA(resp, MFC_BLOCK_SIZE);
            resp[16] = (uint8_t)(crc & 0xFF);
            resp[17] = (uint8_t)(crc >> 8);

            /* Encrypt the response with encrypted parity */
            uint8_t enc[18];
            uint8_t encPar[3] = {0}; /* 18 bits → 3 bytes */
            for (int i = 0; i < 18; i++) {
                uint8_t parBit = crypto1_parity_bit(&s_mfcCe.cs) ^ oddParity8(resp[i]);
                encPar[i / 8] |= (parBit << (i % 8));
                uint8_t ks = crypto1_byte(&s_mfcCe.cs, 0, 0);
                enc[i] = resp[i] ^ ks;
            }

            if (!ceDirectTxEncryptedParity(enc, encPar, 18)) {
                s_mfcCe.phase = MFC_CE_IDLE;
                return false;
            }

            err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
            if (err == RFAL_ERR_NONE) {
                s_cePhase = CE_PHASE_WAIT_RX;
            }
            return true;
        }
        else if (cmd == MFC_CMD_AUTH_A || cmd == MFC_CMD_AUTH_B) {
            /* Re-authentication for a different sector */
            s_mfcCe.phase = MFC_CE_IDLE;
            /* Re-process this command as a new AUTH */
            return CeHandleMfcCmdRx(plain, rfalConvBytesToBits(4));
        }
        else if (cmd == MFC_CMD_HALT) {
            s_mfcCe.phase = MFC_CE_IDLE;
            return false;
        }
        else {
            /* Unknown encrypted command — send NACK */
            platformLog("[CE-MFC] unknown encrypted cmd 0x%02X\r\n", cmd);
            s_mfcCe.phase = MFC_CE_IDLE;
            return false;
        }
    }

    default:
        s_mfcCe.phase = MFC_CE_IDLE;
        return false;
    }
}

__attribute__((weak)) void Listener_OnActivated(const rfalNfcDevice* dev) { (void)dev; }
__attribute__((weak)) void Listener_OnDeactivated(void) {}

static void CeApplyDiscParamToActiveDev( rfalNfcDevice *dev );
//static uint16_t CeBuildEmulationResponse( const uint8_t *rx, uint16_t rxLenB, uint8_t *tx, uint16_t txSize );
static ReturnCode CeArmRx(void);
static void ListenerNotif( rfalNfcState st );


/*============================================================================*/
/**
 * @brief ListenerGetLastRx - Get last received data for listener
 * 
 * @param[out] lenBits Pointer to store received length in bits
 * @retval Pointer to last received data buffer, or NULL if no data
 */
/*============================================================================*/
const uint8_t* ListenerGetLastRx(uint16_t *lenBits)
{
    if (lenBits) *lenBits = s_lastRxBits;
    return s_lastRxBits ? s_lastRxBuf : NULL;
}

/*============================================================================*/
/**
 * @brief ListenerGetActiveDev - Get active device for listener
 * 
 * @retval Pointer to active NFC device, or NULL if none
 */
/*============================================================================*/
const rfalNfcDevice* ListenerGetActiveDev(void)
{
    return s_active_dev;
}

/*============================================================================*/
/**
 * @brief ListenerRequestStop - Request CE stop from external
 * 
 * @retval None
 */
/*============================================================================*/
void ListenerRequestStop(void) { s_listener_stop = true; }

/*============================================================================*/
/**
 * @brief CeArmRx - Arm RFAL RX for the next frame (LISTEN/T2T)
 * 
 * Arms the RFAL receiver to wait for the next command from reader.
 * 
 * @retval RFAL_ERR_NONE Success
 * @retval Other RFAL error codes
 */
/*============================================================================*/
static ReturnCode CeArmRx(void)
{
    s_ceRxData   = NULL;
    s_ceRxRcvLen = NULL;
    ReturnCode err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
    platformLog("[CE] Arm RX err=%d\r\n", err);
    return err;
}

static void CeApplyDiscParamToActiveDev( rfalNfcDevice *dev )
{
    if (dev == NULL) {
        return;
    }

    dev->type = RFAL_NFC_LISTEN_TYPE_NFCA;

    uint8_t uidLen = nfc_listener_uid_bytes(discParam.lmConfigPA.nfcidLen);

    if (dev->nfcid != NULL) {
        dev->nfcidLen = uidLen;
        ST_MEMCPY(dev->nfcid, discParam.lmConfigPA.nfcid, uidLen);
    }

    dev->dev.nfca.nfcId1Len = uidLen;
    ST_MEMCPY(dev->dev.nfca.nfcId1, discParam.lmConfigPA.nfcid, uidLen);

    dev->dev.nfca.sensRes.anticollisionInfo = discParam.lmConfigPA.SENS_RES[0];
    dev->dev.nfca.sensRes.platformInfo      = discParam.lmConfigPA.SENS_RES[1];
    dev->dev.nfca.selRes.sak                = discParam.lmConfigPA.SEL_RES;
    dev->dev.nfca.type = discParam.lmConfigPA.SEL_RES;
    dev->dev.nfca.isSleep = false;
    platformLog("[CE] Applied Discovery Param to Active Dev\r\n");
}

/*============================================================================*/
/**
 * @brief CeBuildEmulationResponse - Build emulation response based on received frame
 * 
 * Receives RX frame and builds appropriate emulation response based on emulation type.
 * 
 * @param[in] rx Received data buffer
 * @param[in] rxLenB Received data length in bytes
 * @param[out] tx Transmission buffer
 * @param[in] txSize Transmission buffer size
 * @retval Response length in bytes, or 0 on error
 */
/*============================================================================*/
static uint16_t __attribute__((unused)) CeBuildEmulationResponse( const uint8_t *rx, uint16_t rxLenB, uint8_t *tx, uint16_t txSize )
{
    if (!rx || rxLenB == 0U || !tx || txSize == 0U) {
        platformLog("[CE][DBG] CeBuildEmulationResponse: invalid args rx=%p rxLenB=%u tx=%p txSize=%u\r\n",
                    rx, (unsigned)rxLenB, tx, (unsigned)txSize);
        return 0;
    }

    nfc_run_ctx_t *c = nfc_ctx_get();
    if (!c) {
        platformLog("[CE][DBG] CeBuildEmulationResponse: no context\r\n");
        return 0;
    }

    /* Currently only NFC-A based emulation is handled */
    if (c->head.tech != M1NFC_TECH_A) {
        platformLog("[CE][DBG] CeBuildEmulationResponse: unsupported tech=%d\r\n", c->head.tech);
        return 0;
    }

    switch (c->head.family) {
    case M1NFC_FAM_CLASSIC:
        /* Classic emulation handled by CeHandleMfcCmdRx via persona dispatch */
        platformLog("[CE][DBG] Classic: use persona-based dispatch\r\n");
        return 0;

    case M1NFC_FAM_ULTRALIGHT:
        return ceT2T_FromDump(rx, rxLenB, tx, txSize);
    case M1NFC_FAM_DESFIRE:
        /* TODO: Replace with ceDesfire_FromDump when implemented */
        if (txSize >= 2) { tx[0] = 0x90; tx[1] = 0x00; return 2; }
        platformLog("[CE][DBG] Desfire not implemented\r\n");
        return 0;

    default:
        platformLog("[CE][DBG] Unknown family=%d\r\n", c->head.family);
        return 0;
    }

    return 0;
}

/*============================================================================*/
/**
 * @brief SendGetVersion - Handle GET_VERSION command (send response if cmd==0x60, else return false)
 * 
 * @param[in] rx Received data buffer
 * @param[in] rxLenB Received data length in bytes
 * @retval true If GET_VERSION command was handled
 * @retval false If not GET_VERSION command
 */
/*============================================================================*/
bool SendGetVersion(const uint8_t *rx, uint16_t rxLenB)
{
    if (!rx || rxLenB < 1U || rx[0] != 0x60) {
        return false;
    }

    /* NTAG215 example version */
    uint8_t ver[8] = {0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x11, 0x03};
    platformLog("[CE][TX] GET_VERSION rsp: %s\r\n", hex2Str(ver, sizeof(ver)));

    s_firstRxHandled = true;
    rfalNfcDataExchangeStart(ver, rfalConvBytesToBits(sizeof(ver)), &s_rxData, &s_rcvLen, RFAL_FWT_NONE);
    return true;
}

static bool CeHandleT4TApduRx(const uint8_t *rx, uint16_t rxBits)
{
    uint16_t rxBytes = rfalConvBitsToBytes(rxBits);
    g_ceTxLenBytes = nfc_t4t_listener_handle(&s_t4t_listener, rx, rxBytes,
                                             g_ceTxBuf, sizeof(g_ceTxBuf));
    if (g_ceTxLenBytes == 0U) return false;
    ReturnCode err = rfalNfcDataExchangeStart(g_ceTxBuf,
                        rfalConvBytesToBits(g_ceTxLenBytes), &s_ceRxData,
                        &s_ceRxRcvLen, RFAL_FWT_NONE);
    if (err != RFAL_ERR_NONE) {
        g_ceTxLenBytes = 0U;
        return false;
    }
    s_cePhase = CE_PHASE_DATAEX;
    return true;
}

static bool CeHandleFelicaRx(const uint8_t *rx, uint16_t rxBits)
{
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    if (!ctx || !ctx->dump.data || ctx->dump.unit_size != FELICA_BLOCK_SIZE) return false;
    felica_listener_memory_t memory = {
        .blocks = ctx->dump.data,
        .block_count = ctx->dump.unit_count > 0xFFFFU ? 0xFFFFU : (uint16_t)ctx->dump.unit_count,
        .valid_bits = ctx->dump.valid_bits,
        .valid_bits_bytes = ctx->dump.valid_bits_bytes > 0xFFFFU ?
                            0xFFFFU : (uint16_t)ctx->dump.valid_bits_bytes,
    };
    g_ceTxLenBytes = felica_listener_handle_request(rx, rfalConvBitsToBytes(rxBits),
        ctx->head.uid, &memory, g_ceTxBuf, sizeof(g_ceTxBuf));
    if (g_ceTxLenBytes == 0U) return false;
    ReturnCode err = rfalNfcDataExchangeStart(g_ceTxBuf,
                        rfalConvBytesToBits(g_ceTxLenBytes), &s_ceRxData,
                        &s_ceRxRcvLen, RFAL_FWT_NONE);
    if (err != RFAL_ERR_NONE) {
        g_ceTxLenBytes = 0U;
        return false;
    }
    s_cePhase = CE_PHASE_DATAEX;
    return true;
}

static void NfcvListenerCycle(void)
{
    if (s_listener_stop) {
        rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_IDLE);
        s_listener_stop = false;
        state = IDLE;
        return;
    }

    uint8_t rx[560];
    uint16_t rx_len = 0U;
    ReturnCode err = rfalTransceiveBlockingTxRx(NULL, 0U, rx, sizeof(rx), &rx_len,
                                                RFAL_TXRX_FLAGS_DEFAULT,
                                                rfalConvMsTo1fc(5U));
    if (err != RFAL_ERR_NONE || rx_len == 0U) return;

    bool wait_for_eof = false;
    uint16_t tx_len = (uint16_t)nfcv_listener_handle_request(
        &s_nfcv_listener, rx, rx_len, g_ceTxBuf, sizeof(g_ceTxBuf), &wait_for_eof);
    if (tx_len == 0U) return;
    if (wait_for_eof) {
        rx_len = 0U;
        err = rfalTransceiveBlockingTxRx(NULL, 0U, rx, sizeof(rx), &rx_len,
                                        RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(2U));
        if (err != RFAL_ERR_NONE || rx_len != 0U) return;
    }
    (void)rfalTransceiveBlockingTx(g_ceTxBuf, tx_len, NULL, 0U, NULL,
                                   RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(5U));
}

/*============================================================================*/
/**
 * @brief ListenIni - Initialize NFC listener (CARD EMULATION / LISTENER) Set Profile
 * 
 * Initializes RFAL in listener mode for card emulation.
 * Configures discovery parameters, sets UID/ATQA/SAK for emulation,
 * and starts discovery process.
 * 
 * @retval true Initialization successful
 * @retval false Initialization failed
 */
/*============================================================================*/
bool ListenIni(void)
{
    ReturnCode err = RFAL_ERR_NONE;

    /* --- Global CE state reset --- */
    s_cePhase       = CE_PHASE_IDLE;
    s_rxData        = NULL;
    s_rcvLen        = NULL;
    s_active_dev    = NULL;
    s_listener_stop = false;
    s_wasActivated  = false;
    s_firstRxPending = false;
    nfc_ulc_listener_auth_reset(&s_ulc_listener_auth);
    state           = IDLE;

    for (int i = 0; i < 2; i++) {
        err = rfalNfcInitialize();
        //platformLog("rfalNfcInitialize() = %d\r\n", err);
        if (err == RFAL_ERR_NONE) break;
        vTaskDelay(5);
    }
    if (err != RFAL_ERR_NONE) return false;

    nfc_run_ctx_t *ctx = nfc_ctx_get();
    if (ctx && ctx->head.tech == M1NFC_TECH_V) {
        if (ctx->head.family != M1NFC_FAM_15693 || ctx->head.uid_len != NFCV_LISTENER_UID_SIZE ||
            !ctx->dump.has_dump || !ctx->dump.data || ctx->dump.unit_size == 0U ||
            ctx->dump.unit_size > UINT8_MAX || ctx->dump.unit_count == 0U ||
            ctx->dump.unit_count > NFC_DUMP_MAX_UNITS)
            return false;
        memset(&s_nfcv_listener, 0, sizeof(s_nfcv_listener));
        s_nfcv_listener.uid = ctx->head.uid;
        s_nfcv_listener.blocks = ctx->dump.data;
        s_nfcv_listener.block_count = (uint16_t)ctx->dump.unit_count;
        s_nfcv_listener.block_size = (uint8_t)ctx->dump.unit_size;
        s_nfcv_listener.valid_bits = ctx->dump.valid_bits;
        s_nfcv_listener.valid_bits_bytes = ctx->dump.valid_bits_bytes;
        s_nfcv_listener.security = ctx->nfcv_security;
        s_nfcv_listener.security_count = ctx->nfcv_security_count > sizeof(ctx->nfcv_security) ?
                                         sizeof(ctx->nfcv_security) : ctx->nfcv_security_count;
        s_nfcv_listener.system_flags = ctx->nfcv_system_flags;
        s_nfcv_listener.dsfid = ctx->nfcv_dsfid;
        s_nfcv_listener.afi = ctx->nfcv_afi;
        s_nfcv_listener.ic_ref = ctx->nfcv_ic_ref;
        if (nfc_slix_type_name(ctx->head.uid, ctx->head.uid_len)) {
            memset(&s_slix_listener, 0, sizeof(s_slix_listener));
            s_slix_listener.nfcv = &s_nfcv_listener;
            s_slix_listener.passwords = ctx->slix_passwords;
            s_slix_listener.nxp_info = &ctx->slix_nxp_info;
            s_slix_listener.signature = ctx->slix_signature;
            s_slix_listener.random_word = m1_rng_get;
            s_slix_listener.password_features = nfc_slix_password_features(ctx->head.uid,
                                                                            ctx->head.uid_len);
            s_slix_listener.accept_all_passwords = ctx->slix_accept_all_passwords;
            s_slix_listener.nxp_info_valid = ctx->slix_nxp_info_valid;
            s_slix_listener.signature_valid = ctx->slix_signature_valid;
            s_nfcv_listener.privacy = ctx->slix_privacy;
            s_nfcv_listener.custom_context = &s_slix_listener;
            s_nfcv_listener.block_access = nfc_slix_listener_block_access;
            s_nfcv_listener.custom_handler = nfc_slix_listener_handle;
        }
        g_persona = EMU_PERSONA_NFCV;
        return rfalNfcvPollerInitialize() == RFAL_ERR_NONE;
    }

    /* 2) Discovery parameters: Listener(CE) only */
    rfalNfcDefaultDiscParams(&discParam);

    // --- CE-only safety guard (remove POLL traces/garbage values) ---
    discParam.maxBR  = RFAL_BR_KEEP;

    discParam.GBLen  = 0;
    discParam.ap2pBR = RFAL_BR_106;     // Safe default value even if not used
    discParam.nfcfBR = RFAL_BR_212;     // Safe even if only LISTEN_F is enabled, compared to POLL_F

    // Remove all POLL bits and set only LISTEN
    discParam.techs2Find &= ~( RFAL_NFC_POLL_TECH_A | RFAL_NFC_POLL_TECH_B |
                            RFAL_NFC_POLL_TECH_F | RFAL_NFC_POLL_TECH_V |
                            RFAL_NFC_POLL_TECH_AP2P | RFAL_NFC_POLL_TECH_ST25TB );

    discParam.techs2Find |= RFAL_NFC_LISTEN_TECH_A;

    discParam.devLimit       = 1U;
    discParam.totalDuration  = 60000U;                 /* CE waits longer (e.g., 60s) */
    discParam.notifyCb       = ListenerNotif;
#if defined(RFAL_COMPLIANCE_MODE_NFC)
    discParam.compMode       = RFAL_COMPLIANCE_MODE_NFC;
#endif

    /* Turn off all Poller, enable only Listen */
    discParam.techs2Find     = RFAL_NFC_TECH_NONE;
    discParam.techs2Find |= RFAL_NFC_LISTEN_TECH_A;   /* CE-A active */

    EmuNfcA_t emuA;
    bool has_ctx = Emu_GetNfcA(&emuA);
    const uint8_t default_uid[7] = { 0x08, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };

    /* UID fill (fallback to default when no emu context) */
    if (has_ctx) {
        discParam.lmConfigPA.nfcidLen = nfc_listener_uid_bytes(emuA.uid_len);
        ST_MEMCPY(discParam.lmConfigPA.nfcid, emuA.uid,
                  nfc_listener_uid_bytes(discParam.lmConfigPA.nfcidLen));
    } else {
        discParam.lmConfigPA.nfcidLen = RFAL_LM_NFCID_LEN_04;
        ST_MEMCPY(discParam.lmConfigPA.nfcid, default_uid, 4);
        platformLog("[CE] No emu context; using default UID\r\n");
    }

    /* Fill ATQA/SAK + auto-infer persona */
    if (has_ctx) {
        /* Check NFC context family and force T2T if applicable */
        nfc_run_ctx_t* ctx = nfc_ctx_get();
        bool is_t2t_family = (ctx && ctx->head.family == M1NFC_FAM_ULTRALIGHT);
        
        if (is_t2t_family) {
            /* If T2T family: Force SAK=0x00, ATQA=0x44 0x00 (prevent ISO-DEP) */
            discParam.lmConfigPA.SENS_RES[0] = 0x44;
            discParam.lmConfigPA.SENS_RES[1] = 0x00;
            discParam.lmConfigPA.SEL_RES     = 0x00;
            g_persona = EMU_PERSONA_T2T;
            platformLog("[CE] T2T family: forcing ATQA=0x4400 SAK=0x00 (ISO-DEP disabled)\r\n");
        } else {
            /* Apply context values as-is */
            discParam.lmConfigPA.SENS_RES[0] = emuA.atqa[0];
            discParam.lmConfigPA.SENS_RES[1] = emuA.atqa[1];
            discParam.lmConfigPA.SEL_RES     = emuA.sak;

            /* Infer persona based on ATQA/SAK */
            if (nfc_listener_is_t4t_sak(emuA.sak)) {
                /* Type 4A (ISO-DEP / DESFire series) */
                g_persona = EMU_PERSONA_T4T;
                platformLog("[CE] Persona=T4T ATQA=%02X%02X SAK=%02X\r\n", emuA.atqa[0], emuA.atqa[1], emuA.sak);
            } else if (emuA.sak == 0x08 || emuA.sak == 0x18 || emuA.sak == 0x09 ||
                       emuA.sak == 0x01 || emuA.sak == 0x10 || emuA.sak == 0x11 ||
                       emuA.sak == 0x19 || emuA.sak == 0x28 || emuA.sak == 0x38) {
                /* MIFARE Classic / Plus / EV1 variants */
                g_persona = EMU_PERSONA_MFC;
                /* Initialize MFC CE state */
                memset(&s_mfcCe, 0, sizeof(s_mfcCe));
                s_mfcCe.phase = MFC_CE_IDLE;
                /* Store UID for crypto */
                uint8_t uid4[4];
                mfc_uid4_from_nfcid(emuA.uid, emuA.uid_len, uid4);
                s_mfcCe.uid32 = ((uint32_t)uid4[0] << 24) | ((uint32_t)uid4[1] << 16) |
                                ((uint32_t)uid4[2] << 8) | (uint32_t)uid4[3];
                platformLog("[CE] Persona=MFC ATQA=%02X%02X SAK=%02X uid32=%08lX\r\n",
                            emuA.atqa[0], emuA.atqa[1], emuA.sak, (unsigned long)s_mfcCe.uid32);
            } else if (emuA.atqa[0] == 0x44 && emuA.atqa[1] == 0x00 && emuA.sak == 0x00) {
                /* NTAG/Ultralight (Type 2) */
                g_persona = EMU_PERSONA_T2T;
                platformLog("[CE] Persona=T2T ATQA=%02X%02X SAK=%02X\r\n", emuA.atqa[0], emuA.atqa[1], emuA.sak);
            } else {
                /* Others: Use ATQA/SAK from read card as-is */
                g_persona = EMU_PERSONA_RAW;
                platformLog("[CE] Persona=RAW ATQA=%02X%02X SAK=%02X\r\n", emuA.atqa[0], emuA.atqa[1], emuA.sak);
            }
        }

    } else {
        /* If no context, force default T2T values */
        discParam.lmConfigPA.SENS_RES[0] = 0x44;
        discParam.lmConfigPA.SENS_RES[1] = 0x00;
        discParam.lmConfigPA.SEL_RES     = 0x00;
        g_persona = EMU_PERSONA_T2T;
        platformLog("[CE] Persona=T2T (default) ATQA=4400 SAK=00\r\n");
    }


    /* Check if T2T dump is ready */
    {
        uint16_t t2_pages = nfc_ctx_get_t2t_page_count();
        if (t2_pages == 0) {
            platformLog("[CE] WARNING: T2T dump is empty. Only UID will be emulated.\r\n");
        } else {
            platformLog("[CE] T2T dump ready: %u pages\r\n", t2_pages);
        }
    }
    ctx = nfc_ctx_get();
    nfc_t4t_listener_init(&s_t4t_listener, ctx ? ctx->t2t.ndef : NULL,
                          ctx ? ctx->t2t.ndef_len : 0U, NFC_T2T_NDEF_MAX_LEN);
    if (ctx && ctx->head.tech == M1NFC_TECH_F && ctx->head.family == M1NFC_FAM_FELICA) {
        g_persona = EMU_PERSONA_RAW;
        discParam.techs2Find = RFAL_NFC_LISTEN_TECH_F;
        memset(&discParam.lmConfigPF, 0, sizeof(discParam.lmConfigPF));
        uint16_t system_code = ctx->felica.system_count > 0 ? ctx->felica.system_codes[0] : 0xFFFFU;
        discParam.lmConfigPF.SC[0] = (uint8_t)(system_code >> 8);
        discParam.lmConfigPF.SC[1] = (uint8_t)system_code;
        discParam.lmConfigPF.SENSF_RES[0] = 0x01U;
        memcpy(&discParam.lmConfigPF.SENSF_RES[1], ctx->head.uid, 8U);
        memcpy(&discParam.lmConfigPF.SENSF_RES[9], ctx->felica.pmm, 8U);
    } else {
        discParam.techs2Find = RFAL_NFC_LISTEN_TECH_A;
    }
    state = IDLE;
    platformLog("ListenIni() OK, state=%d, uid=%s\r\n", state, hex2Str(discParam.lmConfigPA.nfcid, nfc_listener_uid_bytes(discParam.lmConfigPA.nfcidLen)));
    return true;
}


/****************************************************************************************/
/*Emunlate Cycle*/
/****************************************************************************************/
/*============================================================================*/
/**
 * @brief ListenerCycle - Card Emulation main cycle
 *
 * Non-blocking function called periodically from FreeRTOS task.
 * Uses discParam initialized by ListenerIni() to enter Listen mode.
 * After REQA / ANTICOLL / SELECT, when RFAL_NFC_STATE_ACTIVATED is reached,
 * card type is visible on the reader (UID / ATQA / SAK).
 * At this stage, memory emulation is not performed,
 * and T2T / MFC commands are minimally responded to or ignored.
 * 
 * @retval None
 */
/*============================================================================*/
void ListenerCycle(void)
{
    ReturnCode   err;
    rfalNfcState nfcState;

    if (g_persona == EMU_PERSONA_NFCV) {
        NfcvListenerCycle();
        return;
    }

    /* Periodic RFAL processing */
    rfalNfcWorker();
    nfcState = rfalNfcGetState();

    /* If CE stop request received from external (optional) */
    if (s_listener_stop) {
        rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_IDLE);
        state     = IDLE;
        s_cePhase = CE_PHASE_IDLE;
        s_listener_stop = false;
        platformLog("[CE] listener stop -> IDLE\r\n");
        return;
    }

    switch (state)
    {
    /* ListenerIni() not yet called */
    case NOTINIT:
        return;

    /* First entry after ListenIni()
       → Set to START_DISCOVERY once to start Discover */
    case IDLE:
        state = START_DISCOVERY;
        break;

    /* Start Discover: Enter Listen mode and wait for REQA/ANTICOLL/SELECT */
    case START_DISCOVERY:
        platformLog("[CE] IDLE -> DISCOVERY persona=%d\r\n", g_persona);

        /* Clean up if previous session remains */
        rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_IDLE);

        err = rfalNfcDiscover(&discParam);
        if (err != RFAL_ERR_NONE) {
            platformLog("[CE] rfalNfcDiscover() error=%d\r\n", err);
            state     = IDLE;
            s_cePhase = CE_PHASE_IDLE;
            break;
        }

        state     = DISCOVERY;
        s_cePhase = CE_PHASE_IDLE;
        break;

    /* Waiting for field detection / ACTIVATE */
    case DISCOVERY:
        switch (nfcState) {
        case RFAL_NFC_STATE_IDLE:
        case RFAL_NFC_STATE_LISTEN_TECHDETECT:
        case RFAL_NFC_STATE_LISTEN_ACTIVATION:
            /* Reader is still approaching, wait here without doing anything */
            break;

        case RFAL_NFC_STATE_ACTIVATED:
        {
            nfc_ulc_listener_auth_reset(&s_ulc_listener_auth);
            nfc_t4t_listener_reset(&s_t4t_listener);
            rfalNfcDevice *dev = NULL;

            /* Get active device (CE target) */
            if (rfalNfcGetActiveDevice(&dev) == RFAL_ERR_NONE && dev != NULL) {
                s_ceActiveDev = dev;

                /* Correct activeDev fields based on discParam
                   (UID, ATQA, SAK, ATS, etc.) */
                if (nfc_ctx_get()->head.tech != M1NFC_TECH_F)
                    CeApplyDiscParamToActiveDev(dev);
            }

            /* For T4T: Check status with rfalNfcDataExchangeGetStatus() then arm RX */
            if( Emu_GetPersona() == EMU_PERSONA_T4T )
            {
                err = rfalNfcDataExchangeGetStatus();
                platformLog("RFAL_NFC_STATE_ACTIVATED (T4T) err = %d\r\n", err);
                
                if (err == RFAL_ERR_BUSY) break;
                if (err != RFAL_ERR_NONE) { break; }

                /* Arm RX so first frame can be received in ISO-DEP CE as well */
                s_ceRxData   = NULL;
                s_ceRxRcvLen = 0;

                err = CeArmRx();
                if (err != RFAL_ERR_NONE) {
                    platformLog("[CE] DataExchangeStart(RX) error=%d\r\n", err);
                    state     = START_DISCOVERY;
                    s_cePhase = CE_PHASE_IDLE;
                    break;
                }

                state     = DATAEXCHANGE;
                s_cePhase = CE_PHASE_WAIT_RX;

                platformLog("[CE] DISCOVERY -> DATAEXCHANGE <T4T>\r\n");
                break;
            }

            if (!nfc_listener_uses_t2t_direct_loop(Emu_GetPersona())) {
                err = CeArmRx();
                if (err != RFAL_ERR_NONE) {
                    state = START_DISCOVERY;
                    s_cePhase = CE_PHASE_IDLE;
                } else {
                    state = DATAEXCHANGE;
                    s_cePhase = CE_PHASE_WAIT_RX;
                }
                break;
            }

            /* T2T: Bypass RFAL data exchange entirely.
             * Run a direct hardware loop (like Flipper Zero) that handles
             * all T2T commands via ST25R3916 register access. The RFAL
             * is only used for discovery/anti-collision — NOT data exchange. */
            {
                /* The first T2T command was received during listen activation
                 * and is stored in the RFAL's internal RX buffer. Get a pointer. */
                s_ceRxData   = NULL;
                s_ceRxRcvLen = NULL;
                err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);

                uint16_t firstCmdLen = 0;
                if (err == RFAL_ERR_NONE && s_ceRxData != NULL && s_ceRxRcvLen != NULL) {
                    /* Force GetStatus to transition from ACTIVATED → DATAEXCHANGE */
                    rfalNfcDataExchangeGetStatus();
                    firstCmdLen = rfalConvBitsToBytes(*s_ceRxRcvLen);
                }

                if (firstCmdLen > 0) {
                    /* Run the direct T2T CE loop — blocks until field drops */
                    ceT2TDirectLoop(s_ceRxData, firstCmdLen);
                }

                /* Session ended (field off). Restart discovery. */
                rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_DISCOVERY);
                state     = START_DISCOVERY;
                s_cePhase = CE_PHASE_IDLE;
                break;
            }
        }

        case RFAL_NFC_STATE_LISTEN_SLEEP:
            /* Reader sent DESELECT / HLTA → restart discovery */
            platformLog("[CE] LISTEN_SLEEP -> restart discovery\r\n");
            rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_DISCOVERY);
            state     = START_DISCOVERY;
            s_cePhase = CE_PHASE_IDLE;
            break;

        default:
            break;
        }
        break;

    /* Data exchange handles FeliCa, Type 4 Tag, and MIFARE Classic.
     * T2T/RAW use ceT2TDirectLoop() immediately after activation. */
    case DATAEXCHANGE:

        /* If field disappeared or session ended, return to DISCOVERY */
        if ((nfcState == RFAL_NFC_STATE_IDLE) || (nfcState == RFAL_NFC_STATE_LISTEN_SLEEP))
        {
            platformLog("[CE] field off -> restart discovery\r\n");
            rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_DISCOVERY);
            state     = START_DISCOVERY;
            s_cePhase = CE_PHASE_IDLE;
            break;
        }

        switch (s_cePhase)
        {
            case CE_PHASE_IDLE:
            {
                /* Idle state: no action needed, wait for next discovery */
                break;
            }
            case CE_PHASE_WAIT_RX:
            {
                /* 1) Check RX completion/error status */
                err = rfalNfcDataExchangeGetStatus();
                if (err == RFAL_ERR_BUSY) {
                    break;
                }
                if (err != RFAL_ERR_NONE) {
                    platformLog("[CE] RX error=%d\r\n", err);
                    /* LINK_LOSS (37) means Poller turned off field, treat as normal termination */
                    if (err == RFAL_ERR_LINK_LOSS) {
                        platformLog("[CE] RX: link loss (poller field off) - normal termination\r\n");
                        state     = START_DISCOVERY;
                        s_cePhase = CE_PHASE_IDLE;
                        break;
                    }
                    /* For other errors, try to re-arm RX */
                    err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
                    if (err != RFAL_ERR_NONE) {
                        platformLog("[CE] Re-arm RX after error failed: %d\r\n", err);
                        state     = START_DISCOVERY;
                        s_cePhase = CE_PHASE_IDLE;
                    }
                    break;
                }

                /* 2) Validate RX data pointer/length */
                if (!s_ceRxData || !s_ceRxRcvLen || (*s_ceRxRcvLen == 0U)) {
                    /* If RX is empty, arm RX */
                    err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
                    if (err != RFAL_ERR_NONE) {
                        platformLog("[CE] Arm RX error=%d\r\n", err);
                        state     = START_DISCOVERY;
                        s_cePhase = CE_PHASE_IDLE;
                    }
                    break;
                }

                /* 3) Parse RX */
                uint16_t rxBits  = *s_ceRxRcvLen;

                /* RX logging (enable only when needed) */
#if 0
                if (rxBytes >= 1) {
                    uint8_t cmd = s_ceRxData[0];
                    if (cmd == 0x30 && rxBytes >= 2) {
                        platformLog("[CE][RX] T2T READ: page=%u (cmd=0x%02X)\r\n", 
                                   (unsigned)s_ceRxData[1], cmd);
                    } else if (cmd == 0x60) {
                        platformLog("[CE][RX] T2T GET_VERSION (cmd=0x%02X)\r\n", cmd);
                    } else {
                        platformLog("[CE][RX] cmd=0x%02X len=%uB\r\n", cmd, (unsigned)rxBytes);
                    }
                }
#endif

                /* 4) If REQA/WUPA comes in DATAEXCHANGE, return to discovery */
                if ((s_ceRxData[0] == NFCA_CMD_REQA) || (s_ceRxData[0] == NFCA_CMD_WUPA)) {
                    platformLog("[CE] REQA/WUPA in DATAEXCHANGE -> restart discovery\r\n");
                    state     = START_DISCOVERY;
                    s_cePhase = CE_PHASE_IDLE;
                    break;
                }

                /* 5) Dispatch based on persona */
                g_ceTxLenBytes = 0U;
                g_ceTxPending  = false;

                if (nfc_ctx_get()->head.tech == M1NFC_TECH_F) {
                    if (CeHandleFelicaRx(s_ceRxData, rxBits)) {
                        break;
                    }
                } else if (g_persona == EMU_PERSONA_T4T) {
                    if (CeHandleT4TApduRx(s_ceRxData, rxBits)) {
                        break;
                    }
                } else if (g_persona == EMU_PERSONA_MFC) {
                    /* MIFARE Classic emulation */
                    if (CeHandleMfcCmdRx(s_ceRxData, rxBits) == true) {
                        break;
                    }
                }

                /* 6) If command was not handled, re-arm RX or return to discovery */
                platformLog("[CE] Non-T2T cmd=0x%02X (%uB) -> re-arm RX\r\n",
                            s_ceRxData[0], (unsigned)rxBytes);

                err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
                if (err != RFAL_ERR_NONE) {
                    platformLog("[CE] re-arm RX error=%d\r\n", err);
                    state     = START_DISCOVERY;
                    s_cePhase = CE_PHASE_IDLE;
                }
                break;
            }
            case CE_PHASE_WAIT_TX:
            {
                /* WAIT_TX state: not currently used in this implementation */
                /* If needed in future, handle TX completion here */
                break;
            }
            case CE_PHASE_DATAEX:
            {
                /* Wait for TX completion */
                err = rfalNfcDataExchangeGetStatus();
                if (err == RFAL_ERR_BUSY) {
                    break;
                }

                /* RFAL_ERR_LINK_LOSS means Poller turned off field, treat as normal termination */
                if (err == RFAL_ERR_LINK_LOSS) {
                    state     = START_DISCOVERY;
                    s_cePhase = CE_PHASE_IDLE;
                    break;
                }

                if (err != RFAL_ERR_NONE) {
                    platformLog("[CE] TX err=%d\r\n", err);
                    /* Some errors are retryable, so try to re-arm RX */
                    if (err == RFAL_ERR_TIMEOUT || err == RFAL_ERR_FRAMING || err == RFAL_ERR_CRC || err == RFAL_ERR_PAR) {
                        g_ceTxPending  = false;
                        g_ceTxLenBytes = 0U;
                        *s_ceRxRcvLen = 0;
                        
                        err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
                        if (err == RFAL_ERR_NONE) {
                            s_cePhase = CE_PHASE_WAIT_RX;
                            break;
                        }
                    }
                    /* For non-retryable errors or re-arm failure, return to discovery */
                    state     = START_DISCOVERY;
                    s_cePhase = CE_PHASE_IDLE;
                    break;
                }

                /* TX completed normally → Arm RX to receive next command */
                g_ceTxPending  = false;
                g_ceTxLenBytes = 0U;
                
                /* Reset only RX buffer pointer (fast processing) */
                *s_ceRxRcvLen = 0;

                /* Immediately arm RX after TX completion (no delay) */
                err = rfalNfcDataExchangeStart(NULL, 0, &s_ceRxData, &s_ceRxRcvLen, RFAL_FWT_NONE);
                if (err != RFAL_ERR_NONE) {
                    platformLog("[CE] Arm RX err=%d\r\n", err);
                    state     = START_DISCOVERY;
                    s_cePhase = CE_PHASE_IDLE;
                    break;
                }

                s_cePhase = CE_PHASE_WAIT_RX;
                break;
            }
        }
        break;//end of DATAEXCHANGE

    default:
        break;
    }
}


/*============================================================================*/
/**
 * @brief ListenerNotif - Listener(CE) dedicated notification callback
 * 
 * Handles RFAL NFC state change notifications for listener mode.
 * 
 * @param[in] st RFAL NFC state
 * @retval None
 */
/*============================================================================*/
static void ListenerNotif(rfalNfcState st)
{
    rfalNfcDevice *dev = NULL;

    switch (st)
    {
    case RFAL_NFC_STATE_START_DISCOVERY:
        /* If was previously active, handle session termination here */
        if (s_wasActivated) {
            platformLog("[ListenerNotif] Deactivated -> restart discovery\r\n");
            s_wasActivated = false;
            s_active_dev   = NULL;
            Listener_OnDeactivated();    /* Upper hook */

        } else {
            //platformLog("[CE] Start discovery\r\n");
        }
        /* Multi-select flag has no meaning in listener but initialize existing variable */
        multiSel = false;
        break;

    case RFAL_NFC_STATE_ACTIVATED:
        platformLog("[ListenerNotif] ListenerNotif: ACTIVATED\r\n");
        if (rfalNfcGetActiveDevice(&dev) == RFAL_ERR_NONE && dev) {
            s_active_dev   = dev;
            s_wasActivated = true;

        } else {
            platformLog("[ListenerNotif] Activated, but no active device\r\n");
        }
        break;

    case RFAL_NFC_STATE_DATAEXCHANGE:
        platformLog("[ListenerNotif] Data exchange\r\n");
        break;

    case RFAL_NFC_STATE_DATAEXCHANGE_DONE:
        //platformLog("[CE] Data exchange done\r\n");
        break;

    case RFAL_NFC_STATE_LISTEN_SLEEP:
        platformLog("[ListenerNotif] Listen sleep\r\n");
        break;

    /* Poller-only states are ignored in listener */
    case RFAL_NFC_STATE_POLL_TECHDETECT:
    case RFAL_NFC_STATE_POLL_SELECT:
        break;

    case RFAL_NFC_STATE_WAKEUP_MODE:
        platformLog("[ListenerNotif] Wake-up mode\r\n");
        break;

    default:
        platformLog("[ListenerNotif] State=%d\r\n", st);
        break;
    }
}


/*============================================================================*/
/**
 * @brief ceT2T_FromDump - Type 2 / NTAG dump-based CE response
 * 
 * Builds CE response based on T2T dump data for various T2T commands.
 * 
 * @param[in] rx Received data buffer
 * @param[in] rxLenB Received data length in bytes
 * @param[out] tx Transmission buffer
 * @param[in] txSize Transmission buffer size
 * @retval Response length in bytes, or 0 on error
 */
/*============================================================================*/
static uint16_t ceT2T_FromDump(const uint8_t *rx, uint16_t rxLenB, uint8_t *tx, uint16_t txSize)
{
    uint8_t cmd  = rx[0];
    uint8_t addr = rx[1];

    platformLog("[CE] T2T cmd=0x%02X len=%uB\r\n", cmd, (unsigned)rxLenB);

    if (!rx || rxLenB < 2 || !tx || txSize < 4) {
        return 0;
    }

    const uint16_t page_cnt = nfc_ctx_get_t2t_page_count();
    if (page_cnt == 0) {
        return 0;
    }

    /* Clamp address to actual page range */
    uint16_t page = addr;
    if (page >= page_cnt) {
        page = page_cnt - 1;
    }

    switch (cmd)
    {
        case 0x30:
        {
            platformLog("[CE] 0x30 T2T READ startPage=%u\r\n", rx[1]);
            if (rxLenB < 2U) return 0;

            uint8_t  startPage   = rx[1];
            uint8_t  pagesToRead = 4U;  
            uint8_t  page_buf[4];
            uint16_t totalBytes  = 0;

            for (uint8_t i = 0; i < pagesToRead; i++) {
                uint16_t pageIndex = (uint16_t)startPage + i;

                if (pageIndex >= page_cnt || !nfc_ctx_get_t2t_page(pageIndex, page_buf)) {
                    /* Pad with 0 if out of range */
                    memset(page_buf, 0x00, sizeof(page_buf));
                }

                if (totalBytes + 4U > txSize) break;
                memcpy(&tx[totalBytes], page_buf, 4U);
                totalBytes += 4U;
            }

            return totalBytes;
        }

        /* 0x3A: FAST_READ multiple pages (N * 4 bytes) */
        case 0x3A:
        {
            platformLog("[CE] T2T FAST_READ start=%u end=%u\r\n", rx[1], rx[2]);
            if (rxLenB < 3) {
                return 0;
            }

            uint8_t end_addr = rx[2];
            uint16_t start   = page;
            uint16_t end     = end_addr;

            if (end >= page_cnt) end = page_cnt - 1;
            if (end < start)     end = start;

            uint16_t num_pages = (end - start + 1);
            uint16_t total_len = num_pages * 4U;

            if (txSize < total_len) {
                total_len = (txSize / 4U) * 4U;
                num_pages = total_len / 4U;
            }

            uint8_t page_buf[4];
            uint16_t out_off = 0;

            for (uint16_t p = 0; p < num_pages; p++) {
                uint16_t cur_page = start + p;
                if (!nfc_ctx_get_t2t_page(cur_page, page_buf)) {
                    memset(page_buf, 0x00, sizeof(page_buf));
                }
                memcpy(&tx[out_off], page_buf, 4);
                out_off += 4;
            }

            return out_off;
        }

        /* 0x60: GET_VERSION (NTAG / Ultralight-C series) */
        case 0x60:
        {
            uint8_t ver[8];
            if (!nfc_ctx_get_t2t_version(ver)) {
                /* NAK if no version info */
                return 0;
            }

            if (txSize < sizeof(ver)) {
                return 0;
            }

            memcpy(tx, ver, sizeof(ver));
            return (uint16_t)sizeof(ver);
        }

        /* 0xA2: WRITE one page (4 bytes) → Update dump so it's reflected when read again later */
        case 0xA2:
        {
            if (rxLenB < 6) {
                return 0;
            }

            uint8_t data[4];
            memcpy(data, &rx[2], 4);

            nfc_ctx_set_t2t_page(page, data);

            /* NTAG usually returns ACK one byte (0x0A / 0x0F / 0x00, etc.) */
            if (txSize < 1) return 0;
            tx[0] = 0x0A;   // generic ACK
            return 1;
        }

        default:
            break;
    }

    /* Unsupported command */
    return 0;
}

