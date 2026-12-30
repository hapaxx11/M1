/* See COPYING.txt for license details. */

/*
 * picopass_listener.c — PicoPass / iCLASS card emulation
 *
 * Emulates a PicoPass card using the ST25R3916 in PicoPass mode.
 * Uses rfalTransceiveBlockingTxRx with manual CRC for PicoPass framing.
 *
 * The emulation state machine responds to reader commands:
 *   ACTALL → SOF
 *   IDENTIFY → anti-collision CSN
 *   SELECT → real CSN
 *   READCHECK → ePurse (challenge)
 *   CHECK → verify MAC, return chip response
 *   READ → return block data
 *
 * Based on the Flipper Zero picopass_listener by @bettse.
 */

#include "picopass_listener.h"
#include "picopass_listener_blocks.h"
#include "m1_settings.h"
#include "picopass_cipher.h"
#include "picopass_keys.h"
#include "common/nfc_ctx.h"
#include "rfal_rf.h"
#include "rfal_nfcv.h"
#include "rfal_nfc.h"
#include "st25r3916.h"
#include "st25r3916_com.h"
#include "logger.h"
#include <string.h>

/* Card operations return status without emitting card-content trace logs. */
#undef platformLog
#define platformLog(...) ((void)0)

/* ═══════════════════════════════════════════════════════════════════
 * Emulation state
 * ═══════════════════════════════════════════════════════════════════ */

typedef enum {
    PP_EMU_STATE_IDLE = 0,
    PP_EMU_STATE_SELECTED,
    PP_EMU_STATE_AUTHED,
    PP_EMU_STATE_HALT,
} PpEmuState_t;

static struct {
    PicopassBlock blocks[PICOPASS_MAX_APP_LIMIT];
    uint8_t       block_count;
    uint8_t       csn[8];          /* Block 0 */
    uint8_t       anti_csn[8];     /* Rotated CSN for anti-collision */
    uint8_t       cfg[8];          /* Block 1 */
    uint8_t       epurse[8];       /* Block 2 */
    uint8_t       div_key[8];      /* Derived from Kd in block 3 */
    bool          secured;
    PpEmuState_t  state;
    bool          running;
    bool          loclass_mode;
    bool          standard_key_detected;
    PicopassLoclassCapture loclass_capture;
} s_emu;

/* TX/RX buffers for listener */
static uint8_t s_emu_tx[40];
static uint8_t s_emu_rx[40];

/* ═══════════════════════════════════════════════════════════════════
 * Anti-collision CSN generation
 * ═══════════════════════════════════════════════════════════════════ */

static void compute_anti_csn(const uint8_t csn[8], uint8_t anti_csn[8])
{
    for (int i = 0; i < 8; i++) {
        anti_csn[i] = (uint8_t)((csn[i] >> 3) | (csn[(i + 1) % 8] << 5));
    }
}

static bool pp_listener_rfal_init(void)
{
    ReturnCode err = rfalNfcInitialize();
    if (err != RFAL_ERR_NONE) return false;
    err = rfalSetMode(RFAL_MODE_POLL_PICOPASS, RFAL_BR_26p48, RFAL_BR_26p48);
    if (err != RFAL_ERR_NONE) return false;
    rfalSetErrorHandling(RFAL_ERRORHANDLING_NONE);
    rfalSetGT(RFAL_GT_PICOPASS);
    rfalSetFDTListen(RFAL_FDT_LISTEN_PICOPASS_POLLER);
    rfalSetFDTPoll(RFAL_FDT_POLL_PICOPASS_POLLER);
    return true;
}

static void pp_loclass_update_csn(void)
{
    const uint8_t index = (s_emu.loclass_capture.count / PICOPASS_LOCLASS_PER_CSN) %
                          PICOPASS_LOCLASS_CSN_COUNT;
    const uint8_t *csn = picopass_loclass_csn(index);
    memcpy(s_emu.csn, csn, 8);
    memcpy(s_emu.blocks[PICOPASS_CSN_BLOCK].data, csn, 8);
    compute_anti_csn(csn, s_emu.anti_csn);
    picopass_iclass_calc_div_key(csn, picopass_key_list[0], s_emu.div_key);
    s_emu.state = PP_EMU_STATE_IDLE;
}

/* ═══════════════════════════════════════════════════════════════════
 * TX helper — send response with optional PicoPass CRC
 * ═══════════════════════════════════════════════════════════════════ */

static bool pp_emu_tx(const uint8_t *data, uint16_t len, bool with_crc)
{
    uint16_t frame_len = len;
    if (frame_len > sizeof(s_emu_tx) - 2) return false;

    memcpy(s_emu_tx, data, len);

    if (with_crc) {
        uint8_t crc[2];
        picopass_crc(s_emu_tx, frame_len, crc);
        s_emu_tx[frame_len++] = crc[0];
        s_emu_tx[frame_len++] = crc[1];
    }

    uint32_t flags = RFAL_TXRX_FLAGS_CRC_TX_MANUAL
                   | RFAL_TXRX_FLAGS_CRC_RX_KEEP
                   | RFAL_TXRX_FLAGS_CRC_RX_MANUAL;

    ReturnCode err = rfalTransceiveBlockingTx(
        s_emu_tx, frame_len, NULL, 0, NULL, flags,
        rfalConvMsTo1fc(5));

    return (err == RFAL_ERR_NONE || err == RFAL_ERR_LINK_LOSS);
}

/* ═══════════════════════════════════════════════════════════════════
 * Command handlers
 * ═══════════════════════════════════════════════════════════════════ */

static bool handle_actall(void)
{
    /* Respond with SOF only — the ST25R3916 sends this automatically
     * when we don't transmit any data. Just reset state. */
    s_emu.state = PP_EMU_STATE_IDLE;
    return true;
}

static bool handle_identify(void)
{
    /* Return anti-collision CSN + CRC */
    return pp_emu_tx(s_emu.anti_csn, 8, true);
}

static bool handle_select(const uint8_t *rx, uint16_t rx_len)
{
    /* SELECT: CMD(1) + ACSN(8) + CRC(2) = 11 bytes */
    if (rx_len < 9) return false;

    /* Check if the ACSN matches ours */
    if (memcmp(&rx[1], s_emu.anti_csn, 8) != 0) {
        return false; /* Not addressed to us */
    }

    s_emu.state = PP_EMU_STATE_SELECTED;
    /* Return real CSN + CRC */
    return pp_emu_tx(s_emu.csn, 8, true);
}

static bool handle_read(const uint8_t *rx, uint16_t rx_len)
{
    /* READ: CMD(1) + ADDR(1) + CRC(2) = 4 bytes */
    if (rx_len < 2) return false;
    uint8_t block_num = rx[1];

    if (block_num >= s_emu.block_count) {
        return false;
    }

    /* Key blocks always return 0xFF unless the user reveals them */
    if (!settings_show_key_blocks() &&
        (block_num == PICOPASS_KD_BLOCK || block_num == PICOPASS_KC_BLOCK)) {
        uint8_t ff_block[8];
        memset(ff_block, 0xFF, 8);
        return pp_emu_tx(ff_block, 8, true);
    }

    return pp_emu_tx(s_emu.blocks[block_num].data, 8, true);
}

static bool handle_readcheck(const uint8_t *rx, uint16_t rx_len)
{
    /* READCHECK: CMD(1) + ADDR(1), NO CRC in request or response */
    if (rx_len < 2) return false;
    uint8_t block_num = rx[1];

    if (block_num >= s_emu.block_count) return false;

    /* Return block data WITHOUT CRC */
    return pp_emu_tx(s_emu.blocks[block_num].data, 8, false);
}

static bool handle_check(const uint8_t *rx, uint16_t rx_len)
{
    /* CHECK: CMD(1) + NR(4) + MAC(4) = 9 bytes, no CRC */
    if (rx_len < 9) return false;

    if (s_emu.loclass_mode) {
        PicopassLoclassCaptureResult result = picopass_loclass_capture_add(
            &s_emu.loclass_capture, s_emu.csn, s_emu.epurse, &rx[1], &rx[5],
            s_emu.div_key);
        if (result == PICOPASS_LOCLASS_CAPTURE_STANDARD_KEY) {
            s_emu.standard_key_detected = true;
            return false;
        }
        if (result != PICOPASS_LOCLASS_CAPTURE_STORED) return false;
        if (s_emu.loclass_capture.count < PICOPASS_LOCLASS_MAX_RECORDS &&
            (s_emu.loclass_capture.count % PICOPASS_LOCLASS_PER_CSN) == 0) {
            pp_loclass_update_csn();
        }
        return true;
    }

    /* Build CCNR: ePurse(8) + NR(4) */
    uint8_t ccnr[12];
    memcpy(ccnr, s_emu.epurse, 8);
    memcpy(&ccnr[8], &rx[1], 4); /* NR from reader */

    /* Verify reader MAC */
    uint8_t expected_mac[4];
    picopass_iclass_calc_mac(ccnr, s_emu.div_key, expected_mac);

    if (memcmp(expected_mac, &rx[5], 4) != 0) {
        platformLog("[PP-EMU] CHECK: MAC mismatch\r\n");
        s_emu.state = PP_EMU_STATE_IDLE;
        return false;
    }

    /* Compute tag response MAC */
    uint8_t tag_mac[4];
    picopass_iclass_calc_tag_mac(ccnr, s_emu.div_key, tag_mac);

    s_emu.state = PP_EMU_STATE_AUTHED;
    platformLog("[PP-EMU] CHECK: auth OK\r\n");

    /* Return chip response (4 bytes, no CRC) */
    return pp_emu_tx(tag_mac, 4, false);
}

static bool handle_halt(void)
{
    s_emu.state = PP_EMU_STATE_HALT;
    return true;
}

/* ═══════════════════════════════════════════════════════════════════
 * Public API
 * ═══════════════════════════════════════════════════════════════════ */

bool picopass_listener_init(void)
{
    nfc_run_ctx_t *c = nfc_ctx_get();
    if (!c || !c->dump.has_dump || !c->dump.data) {
        platformLog("[PP-EMU] No dump data for emulation\r\n");
        return false;
    }
    if (c->head.family != M1NFC_FAM_ICLASS || c->dump.unit_count <= PICOPASS_AIA_BLOCK) {
        platformLog("[PP-EMU] Incomplete PicoPass dump\r\n");
        return false;
    }

    /* Load blocks from dump */
    memset(&s_emu, 0, sizeof(s_emu));
    s_emu.block_count = (uint8_t)c->dump.unit_count;
    if (s_emu.block_count > PICOPASS_MAX_APP_LIMIT)
        s_emu.block_count = PICOPASS_MAX_APP_LIMIT;

    for (uint8_t i = 0; i < s_emu.block_count; i++) {
        memcpy(s_emu.blocks[i].data, &c->dump.data[i * 8], 8);
    }

    /* Cache key fields */
    memcpy(s_emu.csn, s_emu.blocks[PICOPASS_CSN_BLOCK].data, 8);
    memcpy(s_emu.cfg, s_emu.blocks[PICOPASS_CFG_BLOCK].data, 8);
    memcpy(s_emu.epurse, s_emu.blocks[PICOPASS_EPURSE_BLOCK].data, 8);

    /* Compute anti-collision CSN */
    compute_anti_csn(s_emu.csn, s_emu.anti_csn);

    /* Check security mode */
    uint8_t fuses = s_emu.cfg[7];
    s_emu.secured = picopass_security_requires_auth(fuses);

    memcpy(s_emu.div_key, s_emu.blocks[PICOPASS_KD_BLOCK].data, 8);
    if (s_emu.secured && !picopass_diversified_key_present(s_emu.div_key)) {
        platformLog("[PP-EMU] No authenticated key in dump\r\n");
        return false;
    }
    picopass_listener_scrub_key_blocks(s_emu.blocks, s_emu.block_count,
                                       settings_show_key_blocks());

    s_emu.state = PP_EMU_STATE_IDLE;

    /* Initialize RFAL with PicoPass framing and timing. */
    if (!pp_listener_rfal_init()) {
        platformLog("[PP-EMU] RFAL init failed\r\n");
        return false;
    }
    s_emu.running = true;

    platformLog("[PP-EMU] Ready. blocks=%u secured=%d\r\n",
                s_emu.block_count, s_emu.secured);

    return true;
}

bool picopass_loclass_listener_init(void)
{
    static const uint8_t config[PICOPASS_BLOCK_LEN] = {
        0x12, 0xFF, 0xFF, 0xFF, 0x7F, 0x1F, 0xFF, 0x3C
    };
    memset(&s_emu, 0, sizeof(s_emu));
    s_emu.block_count = PICOPASS_MAX_APP_LIMIT;
    s_emu.secured = true;
    s_emu.loclass_mode = true;
    memcpy(s_emu.cfg, config, 8);
    memcpy(s_emu.blocks[PICOPASS_CFG_BLOCK].data, config, 8);
    s_emu.epurse[0] = 0xFE;
    memset(&s_emu.epurse[1], 0xFF, 7);
    memcpy(s_emu.blocks[PICOPASS_EPURSE_BLOCK].data, s_emu.epurse, 8);
    memset(s_emu.blocks[PICOPASS_AIA_BLOCK].data, 0xFF, 8);
    picopass_loclass_capture_init(&s_emu.loclass_capture);
    pp_loclass_update_csn();

    if (!pp_listener_rfal_init()) {
        platformLog("[PP-LOC] RFAL init failed\r\n");
        return false;
    }
    s_emu.running = true;
    return true;
}

uint8_t picopass_loclass_listener_count(void)
{
    return s_emu.loclass_capture.count;
}

bool picopass_loclass_listener_standard_key(void)
{
    return s_emu.standard_key_detected;
}

const PicopassLoclassCapture *picopass_loclass_listener_capture(void)
{
    return &s_emu.loclass_capture;
}

void picopass_listener_process(void)
{
    if (!s_emu.running) return;

    /* Poll for incoming data — in transparent mode we receive raw frames.
     * For now, use blocking RX with short timeout to poll. */
    uint16_t rx_len = 0;
    uint32_t flags = RFAL_TXRX_FLAGS_CRC_TX_MANUAL
                   | RFAL_TXRX_FLAGS_CRC_RX_KEEP
                   | RFAL_TXRX_FLAGS_CRC_RX_MANUAL;

    ReturnCode err = rfalTransceiveBlockingTxRx(
        NULL, 0, s_emu_rx, sizeof(s_emu_rx), &rx_len,
        flags, rfalConvMsTo1fc(50));

    if ((err != RFAL_ERR_NONE && err != RFAL_ERR_CRC) || rx_len == 0) {
        return; /* No usable data — continue polling */
    }

    /* Dispatch command */
    uint8_t cmd = s_emu_rx[0];

    switch (cmd) {
    case PICOPASS_CMD_ACTALL:
        handle_actall();
        break;

    case PICOPASS_CMD_IDENTIFY:
        /* IDENTIFY (1 byte) vs READ (4 bytes) — distinguished by length */
        if (rx_len <= 3) {
            handle_identify();
        } else {
            handle_read(s_emu_rx, rx_len);
        }
        break;

    case PICOPASS_CMD_SELECT:
        handle_select(s_emu_rx, rx_len);
        break;

    case PICOPASS_CMD_READCHECK_KD:
    case PICOPASS_CMD_READCHECK_KC:
        handle_readcheck(s_emu_rx, rx_len);
        break;

    case PICOPASS_CMD_CHECK:
        handle_check(s_emu_rx, rx_len);
        break;

    case PICOPASS_CMD_READ4:
        /* READ4: return 4 consecutive blocks */
        if (rx_len >= 2) {
            uint8_t start = s_emu_rx[1];
            uint8_t buf[32];
            for (int i = 0; i < 4 && (start + i) < s_emu.block_count; i++) {
                uint8_t blk = start + (uint8_t)i;
                if (!settings_show_key_blocks() &&
                    (blk == PICOPASS_KD_BLOCK || blk == PICOPASS_KC_BLOCK))
                    memset(&buf[i * 8], 0xFF, 8);
                else
                    memcpy(&buf[i * 8], s_emu.blocks[blk].data, 8);
            }
            pp_emu_tx(buf, 32, true);
        }
        break;

    case PICOPASS_CMD_UPDATE:
        /* UPDATE: CMD(1) + ADDR(1) + DATA(8) + SIGN(4)/CRC(2) */
        if (rx_len >= 10) {
            uint8_t block_num = s_emu_rx[1];
            if (block_num < s_emu.block_count &&
                block_num != PICOPASS_CSN_BLOCK) {
                memcpy(s_emu.blocks[block_num].data, &s_emu_rx[2], 8);
                /* Update cached fields */
                if (block_num == PICOPASS_EPURSE_BLOCK)
                    memcpy(s_emu.epurse, &s_emu_rx[2], 8);
                /* Respond with the written data + CRC */
                pp_emu_tx(s_emu.blocks[block_num].data, 8, true);
            }
        }
        break;

    case PICOPASS_CMD_HALT:
        handle_halt();
        break;

    default:
        /* Unknown command — ignore */
        break;
    }
}

void picopass_listener_stop(void)
{
    s_emu.running = false;
    s_emu.state = PP_EMU_STATE_IDLE;
    platformLog("[PP-EMU] Stopped\r\n");
}
