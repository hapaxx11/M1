/* See COPYING.txt for license details. */

#include "nfc_t2t_restore.h"

#include <stdio.h>
#include <string.h>

#include "main.h"
#include "m1_button_bar.h"
#include "m1_display.h"
#include "m1_settings.h"
#include "m1_virtual_kb.h"
#include "m1_wdt_hw.h"
#include "mfc_crypto1.h"
#include "mfc_layout.h"
#include "nfc_ndef_authoring.h"
#include "nfc_ntag.h"
#include "nfc_felica.h"
#include "nfc_ctx.h"
#include "nfc_poller.h"
#include "rfal_t2t.h"
#include "rfal_st25tb.h"
#include "rfal_nfcv.h"
#include "rfal_nfcf.h"

static bool restore_cancelled(void)
{
    S_M1_Main_Q_t q_item;
    S_M1_Buttons_Status bs;
    return xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE &&
           q_item.q_evt_type == Q_EVENT_KEYPAD &&
           xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE &&
           bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK;
}

static void restore_draw_progress(const char *kind, uint16_t page, uint16_t written)
{
    char line[32];
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    u8g2_DrawStr(&m1_u8g2, 4, 12, "Restoring dump...");
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    snprintf(line, sizeof(line), "%s: %u", kind, (unsigned)page);
    u8g2_DrawStr(&m1_u8g2, 4, 30, line);
    snprintf(line, sizeof(line), "Written: %u", (unsigned)written);
    u8g2_DrawStr(&m1_u8g2, 4, 42, line);
    u8g2_DrawStr(&m1_u8g2, 4, 58, "BACK to cancel");
    m1_u8g2_nextpage();
}

static bool restore_authenticate(const nfc_ndef_key_t *key)
{
    if (key->type == NFC_NDEF_KEY_ULC_3DES)
        nfc_ctx_set_auth_key(key->data.ulc, NFC_AUTH_KEY_ULC);
    nfc_ulc_auth_result_t result = nfc_poller_ulc_authenticate_session();
    if (result != NFC_ULC_AUTH_NOT_ULC) return result == NFC_ULC_AUTH_SUCCESS;
    if (key->type == NFC_NDEF_KEY_NTAG_PWD) {
        uint8_t pack[2];
        return nfc_poller_pwd_auth(key->data.pwd, pack) == RFAL_ERR_NONE;
    }
    return true;
}

static void restore_mfc_dump(nfc_run_ctx_t *ctx)
{
    if (!ctx->dump.has_dump || !ctx->dump.data || ctx->dump.unit_size != MFC_BLOCK_SIZE) {
        m1_message_box(&m1_u8g2, "Restore Dump", "Need a saved MFC dump", NULL,
                       "BACK to return");
        return;
    }
    if (m1_message_box_choice(&m1_u8g2, "Restore MFC dump?", "Writes physical card",
                              "Trailers written last", "Cancel\nRestore") != 1U)
        return;

    mfc_layout_t layout = mfc_layout_from_sak(ctx->head.a.sak);
    uint8_t uid4[4];
    mfc_uid4_from_nfcid(ctx->head.uid, ctx->head.uid_len, uid4);
    rfalNfcDevice *dev = NULL;
    if (rfalNfcGetActiveDevice(&dev) == RFAL_ERR_NONE && dev && dev->nfcidLen > 0)
        mfc_uid4_from_nfcid(dev->nfcid, (uint8_t)dev->nfcidLen, uid4);

    uint16_t written = 0;
    bool failed = false;
    bool cancelled = false;
    for (uint16_t sector = 0; sector < layout.total_sectors && !cancelled; sector++) {
        uint16_t first = mfc_sector_first_block(sector);
        uint16_t count = mfc_sector_block_count(sector, layout.total_sectors);
        if (first + count > ctx->dump.unit_count) break;
        const uint8_t *trailer = &ctx->dump.data[(size_t)(first + count - 1U) * MFC_BLOCK_SIZE];
        crypto1_state_t state;
        if (!mfc_auth(&state, uid4, (uint8_t)first, MFC_AUTH_CMD_A, trailer) &&
            !mfc_auth(&state, uid4, (uint8_t)first, MFC_AUTH_CMD_B, trailer + 10U)) {
            failed = true;
            continue;
        }
        for (uint16_t index = 0; index < count; index++) {
            uint16_t block = first + index;
            if (block == 0) continue;
            if (ctx->dump.valid_bits && (size_t)(block >> 3) < ctx->dump.valid_bits_bytes &&
                (ctx->dump.valid_bits[block >> 3] & (1U << (block & 7U))) == 0)
                continue;
            if (restore_cancelled()) {
                cancelled = true;
                break;
            }
            const uint8_t *data = &ctx->dump.data[(size_t)block * MFC_BLOCK_SIZE];
            restore_draw_progress("Block", block, written);
            uint8_t readback[MFC_BLOCK_SIZE];
            if (!mfc_write_block_crypto(&state, (uint8_t)block, data) ||
                !mfc_read_block_crypto(&state, (uint8_t)block, readback) ||
                memcmp(readback, data, MFC_BLOCK_SIZE) != 0) {
                failed = true;
                break;
            }
            written++;
            m1_wdt_reset();
        }
    }
    char line[32];
    snprintf(line, sizeof(line), "%u blocks written", written);
    m1_message_box(&m1_u8g2, "Restore Dump",
                   cancelled ? "Cancelled" : failed ? "Restore failed" : "Restore verified",
                   line, "BACK to return");
}

static void restore_st25tb_dump(nfc_run_ctx_t *ctx)
{
    const nfc_st25tb_features_t *features = nfc_st25tb_features(ctx->st25tb.type);
    if (!features || !ctx->dump.has_dump || !ctx->dump.data ||
        ctx->dump.unit_size != NFC_ST25TB_BLOCK_SIZE) {
        m1_message_box(&m1_u8g2, "Restore Dump", "Need a typed ST25TB dump", NULL,
                       "BACK to return");
        return;
    }
    if (m1_message_box_choice(&m1_u8g2, "Restore ST25TB?", "Writes physical card",
                              "OTP not written", "Cancel\nRestore") != 1U)
        return;
    uint16_t written = 0;
    bool cancelled = false;
    bool failed = false;
    uint16_t count = ctx->dump.unit_count;
    if (count > features->blocks_total) count = features->blocks_total;
    for (uint16_t block = 0; block < count; block++) {
        if (ctx->dump.valid_bits && (size_t)(block >> 3) < ctx->dump.valid_bits_bytes &&
            (ctx->dump.valid_bits[block >> 3] & (1U << (block & 7U))) == 0)
            continue;
        if (restore_cancelled()) {
            cancelled = true;
            break;
        }
        restore_draw_progress("Block", block, written);
        const uint8_t *data = &ctx->dump.data[(size_t)block * NFC_ST25TB_BLOCK_SIZE];
        if (rfalSt25tbPollerWriteBlock((uint8_t)block, (const rfalSt25tbBlock *)data) !=
            RFAL_ERR_NONE) {
            failed = true;
            break;
        }
        written++;
        m1_wdt_reset();
    }
    char line[32];
    snprintf(line, sizeof(line), "%u blocks written", written);
    m1_message_box(&m1_u8g2, "Restore Dump",
                   cancelled ? "Cancelled" : failed ? "Restore failed" : "Restore verified",
                   line, "BACK to return");
}

static void restore_felica_dump(nfc_run_ctx_t *ctx)
{
    if (!ctx->dump.has_dump || !ctx->dump.data ||
        ctx->dump.unit_size != FELICA_BLOCK_SIZE) {
        m1_message_box(&m1_u8g2, "Restore Dump", "Need a saved FeliCa dump", NULL,
                       "BACK to return");
        return;
    }
    if (m1_message_box_choice(&m1_u8g2, "Restore FeliCa dump?", "Writes physical card",
                              "Unencrypted service only", "Cancel\nRestore") != 1U)
        return;
    uint16_t written = 0;
    bool cancelled = false;
    bool failed = false;
    uint16_t count = ctx->dump.unit_count > 256U ? 256U : ctx->dump.unit_count;
    uint16_t service = ctx->felica.service_count > 0 ? ctx->felica.service_codes[0] : 0x000BU;
    uint8_t tx[31];
    uint8_t rx[FELICA_READ_RESPONSE_SIZE];
    uint8_t readback[FELICA_BLOCK_SIZE];
    for (uint16_t block = 0; block < count; block++) {
        if (ctx->dump.valid_bits && (size_t)(block >> 3) < ctx->dump.valid_bits_bytes &&
            (ctx->dump.valid_bits[block >> 3] & (1U << (block & 7U))) == 0)
            continue;
        if (restore_cancelled()) {
            cancelled = true;
            break;
        }
        restore_draw_progress("Block", block, written);
        const uint8_t *data = &ctx->dump.data[(size_t)block * FELICA_BLOCK_SIZE];
        rfalNfcfBlockListElem block_element = {.conf = 0x80, .blockNum = block};
        rfalNfcfServBlockListParam request = {
            .numServ = 1, .servList = &service, .numBlock = 1, .blockList = &block_element,
        };
        bool write_ok = rfalNfcfPollerUpdate(ctx->head.uid, &request, tx, sizeof(tx),
                                             data, rx, sizeof(rx)) == RFAL_ERR_NONE;
        size_t tx_len = felica_build_read_without_encryption(tx, sizeof(tx), ctx->head.uid,
                                                             service, (uint8_t)block);
        uint16_t rx_len = 0;
        if (!write_ok || tx_len == 0 ||
            rfalTransceiveBlockingTxRx(tx, tx_len, rx, sizeof(rx), &rx_len,
                RFAL_TXRX_FLAGS_DEFAULT, rfalConvMsTo1fc(20U)) != RFAL_ERR_NONE ||
            !felica_parse_read_without_encryption(rx, rx_len, ctx->head.uid, readback) ||
            memcmp(readback, data, FELICA_BLOCK_SIZE) != 0) {
            failed = true;
            break;
        }
        written++;
        m1_wdt_reset();
    }
    char line[32];
    snprintf(line, sizeof(line), "%u blocks written", written);
    m1_message_box(&m1_u8g2, "Restore Dump",
                   cancelled ? "Cancelled" : failed ? "Restore failed" : "Restore verified",
                   line, "BACK to return");
}

static bool restore_nfcv_write_auth(nfc_run_ctx_t *ctx)
{
    uint8_t payload[5];
    uint8_t response[3];
    uint16_t random_number;
    uint16_t rx_len = 0;
    ReturnCode err = rfalNfcvPollerTransceiveReq(0xB2, RFAL_NFCV_REQ_FLAG_DEFAULT, 0x04,
        NULL, NULL, 0, response, sizeof(response), &rx_len);
    if (err == RFAL_ERR_NONE &&
        (!nfc_slix_random_number_parse(response, rx_len, &random_number) ||
         !nfc_slix_set_password_payload(ctx->slix_passwords[NFC_SLIX_PASSWORD_WRITE],
             random_number, 1U << NFC_SLIX_PASSWORD_WRITE, payload)))
        err = RFAL_ERR_PROTO;
    if (err == RFAL_ERR_NONE) {
        rx_len = 0;
        err = rfalNfcvPollerTransceiveReq(0xB3, RFAL_NFCV_REQ_FLAG_DEFAULT, 0x04,
            ctx->head.uid, payload, sizeof(payload), response, sizeof(response), &rx_len);
    }
    memset(payload, 0, sizeof(payload));
    return err == RFAL_ERR_NONE && rx_len == 1U && (response[0] & 0x01U) == 0;
}

static void restore_nfcv_dump(nfc_run_ctx_t *ctx)
{
    if (!ctx->dump.has_dump || !ctx->dump.data || ctx->dump.unit_size == 0 ||
        ctx->dump.unit_size > RFAL_NFCV_MAX_BLOCK_LEN) {
        m1_message_box(&m1_u8g2, "Restore Dump", "Need a saved NFC-V dump", NULL,
                       "BACK to return");
        return;
    }
    if (m1_message_box_choice(&m1_u8g2, "Restore NFC-V dump?", "Writes physical tag",
                              "Protected blocks may fail", "Cancel\nRestore") != 1U)
        return;
    uint16_t written = 0;
    bool cancelled = false;
    bool failed = false;
    bool write_authenticated = false;
    uint16_t count = ctx->dump.unit_count > 256U ? 256U : ctx->dump.unit_count;
    uint8_t readback[RFAL_NFCV_MAX_BLOCK_LEN + 1U];
    for (uint16_t block = 0; block < count; block++) {
        if (ctx->dump.valid_bits && (size_t)(block >> 3) < ctx->dump.valid_bits_bytes &&
            (ctx->dump.valid_bits[block >> 3] & (1U << (block & 7U))) == 0)
            continue;
        if (restore_cancelled()) {
            cancelled = true;
            break;
        }
        restore_draw_progress("Block", block, written);
        if (ctx->slix_nxp_info_valid &&
            nfc_slix_write_protected(&ctx->slix_nxp_info, block) && !write_authenticated) {
            if ((ctx->slix_password_valid & (1U << NFC_SLIX_PASSWORD_WRITE)) == 0 ||
                !restore_nfcv_write_auth(ctx)) {
                failed = true;
                break;
            }
            write_authenticated = true;
        }
        const uint8_t *data = &ctx->dump.data[(size_t)block * ctx->dump.unit_size];
        uint16_t rx_len = 0;
        if (rfalNfcvPollerWriteSingleBlock(RFAL_NFCV_REQ_FLAG_DEFAULT, ctx->head.uid,
                (uint8_t)block, data, (uint8_t)ctx->dump.unit_size) != RFAL_ERR_NONE ||
            rfalNfcvPollerReadSingleBlock(RFAL_NFCV_REQ_FLAG_DEFAULT, ctx->head.uid,
                (uint8_t)block, readback, sizeof(readback), &rx_len) != RFAL_ERR_NONE ||
            rx_len != ctx->dump.unit_size + 1U || (readback[0] & 0x01U) != 0 ||
            memcmp(&readback[1], data, ctx->dump.unit_size) != 0) {
            failed = true;
            break;
        }
        written++;
        m1_wdt_reset();
    }
    char line[32];
    snprintf(line, sizeof(line), "%u blocks written", written);
    m1_message_box(&m1_u8g2, "Restore Dump",
                   cancelled ? "Cancelled" : failed ? "Restore failed" : "Restore verified",
                   line, "BACK to return");
}

void nfc_tool_restore_dump(void)
{
    nfc_run_ctx_t *ctx = nfc_ctx_get();
    if (ctx && ctx->head.family == M1NFC_FAM_FELICA) {
        restore_felica_dump(ctx);
        return;
    }
    if (ctx && ctx->head.family == M1NFC_FAM_15693) {
        restore_nfcv_dump(ctx);
        return;
    }
    if (ctx && ctx->head.family == M1NFC_FAM_ST25TB) {
        restore_st25tb_dump(ctx);
        return;
    }
    if (ctx && ctx->head.family == M1NFC_FAM_CLASSIC) {
        restore_mfc_dump(ctx);
        return;
    }
    if (!ctx || ctx->head.family != M1NFC_FAM_ULTRALIGHT ||
        !ctx->dump.has_dump || !ctx->dump.data || ctx->dump.unit_size != 4U ||
        ctx->dump.unit_count < 5U) {
        m1_message_box(&m1_u8g2, "Restore Dump", "Need a saved T2T dump", NULL,
                       "BACK to return");
        return;
    }

    uint16_t page_count = nfc_ctx_get_t2t_page_count();
    uint8_t version[8];
    bool i2c = nfc_ctx_get_t2t_version(version) == 8U &&
               ntag_i2c_model(page_count, version);
    nfc_ndef_key_t key = {0};
    for (;;) {
        char line[32];
        m1_u8g2_firstpage();
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
        u8g2_DrawStr(&m1_u8g2, 4, 12, "Restore T2T dump?");
        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        snprintf(line, sizeof(line), "Pages: 4-%u", (unsigned)(page_count - 1U));
        u8g2_DrawStr(&m1_u8g2, 4, 28, line);
        u8g2_DrawStr(&m1_u8g2, 4, 40, "Writes physical tag");
        if (key.type != NFC_NDEF_KEY_NONE)
            u8g2_DrawStr(&m1_u8g2, 4, 50, settings_show_key_blocks() ? "Custom key set" : "Key set");
        m1_button_bar_draw(NULL, "Key", ok_circle_8x8, "Restore", NULL, NULL);
        m1_u8g2_nextpage();

        S_M1_Main_Q_t q_item;
        S_M1_Buttons_Status bs;
        if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
            q_item.q_evt_type != Q_EVENT_KEYPAD ||
            xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
            continue;
        if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) return;
        if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK) {
            char text[40] = "";
            if (key.type != NFC_NDEF_KEY_NONE) {
                uint8_t length = key.type == NFC_NDEF_KEY_NTAG_PWD ? 4U : 16U;
                static const char hex[] = "0123456789ABCDEF";
                for (uint8_t i = 0; i < length; i++) {
                    text[i * 2U] = hex[key.data.ulc[i] >> 4];
                    text[i * 2U + 1U] = hex[key.data.ulc[i] & 0x0FU];
                }
                text[length * 2U] = '\0';
            }
            if (m1_vkbs_get_data("Restore key (4/16B)", text) > 0) {
                nfc_ndef_key_t parsed;
                if (nfc_ndef_key_parse(text, &parsed)) {
                    key = parsed;
                } else {
                    m1_message_box(&m1_u8g2, "Invalid restore key", "Use 4 or 16 bytes",
                                   NULL, "BACK to return");
                }
            }
            memset(text, 0, sizeof(text));
            continue;
        }
        if (bs.event[BUTTON_OK_KP_ID] != BUTTON_EVENT_CLICK &&
            bs.event[BUTTON_RIGHT_KP_ID] != BUTTON_EVENT_CLICK)
            continue;
        break;
    }

    if (!restore_authenticate(&key)) {
        m1_message_box(&m1_u8g2, "Restore Dump", "Authentication failed",
                       "No pages written", "BACK to return");
        return;
    }

    uint16_t written = 0;
    bool cancelled = false;
    bool failed = false;
    uint8_t sector = 0U;
    for (uint16_t index = 0;; index++) {
        uint16_t page = i2c ? ntag_i2c_restore_page(page_count, index) :
                              nfc_t2t_restore_page(page_count, index);
        if (page == UINT16_MAX) break;
        if (restore_cancelled()) {
            cancelled = true;
            break;
        }
        const uint8_t *data = &ctx->dump.data[(size_t)page * 4U];
        if (!nfc_t2t_restore_data_valid(page_count, page, data, ctx->dump.valid_bits,
                                        ctx->dump.valid_bits_bytes))
            continue;
        restore_draw_progress("Page", page, written);
        ReturnCode err = nfc_poller_t2t_write_linear(page_count, i2c, page, data, &sector);
        if (err != RFAL_ERR_NONE) {
            failed = true;
            break;
        }
        written++;
        m1_wdt_reset();
    }

    char line[32];
    snprintf(line, sizeof(line), "%u pages written", (unsigned)written);
    m1_message_box(&m1_u8g2, "Restore Dump",
                   cancelled ? "Cancelled" : failed ? "Restore failed" : "Restore verified",
                   line, "BACK to return");
    memset(&key, 0, sizeof(key));
}
