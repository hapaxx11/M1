/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — Securakey protocol decoder
 *
 * Based on the Flipper Zero Securakey protocol approach.
 * ASK/Manchester modulation, RF/40, 96-bit frame (RKKT) or 64-bit (RKKTH).
 * Preamble: 19 bits with multiple format patterns.
 * Parity: every 9th bit starting at bit 2 must be 0.
 *
 * Copyright (C) Flipper Devices Inc. (GPLv3)
 * Modifications: Copyright (C) 2026 Monstatek
 */
/*************************** I N C L U D E S **********************************/
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "app_freertos.h"
#include "cmsis_os.h"
#include "main.h"
#include "uiView.h"

#include "lfrfid.h"
#include "lfrfid_manchester.h"
#include "lfrfid_bit_lib.h"
#include "lfrfid_encoding.h"

/***************************** D E F I N E S **********************************/

/* 19-bit preamble patterns */
#define SECURAKEY_PRE_RKKTH_PLAIN  0x3FE00  /* 0b0111111111000000000 = plaintext RKKTH */
#define SECURAKEY_PRE_RKKT_26      0x3FE5A  /* 0b0111111111001011010 = 26-bit RKKT */
#define SECURAKEY_PRE_RKKT_32      0x3FE60  /* 0b0111111111001100000 = 32-bit RKKT */

/***************************** V A R I A B L E S ******************************/

static manch_decoder_t g_securakey_dec;
static uint8_t g_securakey_decoded[SECURAKEY_DECODED_SIZE];

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/* Securakey: 96-bit frame (RKKT) or 64-bit (RKKTH)                          */
/* 19-bit preamble, parity every 9th bit from bit 2                          */
/*============================================================================*/
static bool securakey_can_be_decoded(const manch_decoder_t *d)
{
    if (d->bit_count < 96)
        return false;

    /* Extract 19-bit preamble */
    uint32_t preamble = bl_get_bits_32(d->frame_buffer, 0, 19);

    bool valid_preamble = false;
    int data_bits = 0;

    if (preamble == SECURAKEY_PRE_RKKTH_PLAIN) {
        valid_preamble = true;
        data_bits = 54;  /* RKKTH: 64 - 19 preamble + some structure */
    } else if (preamble == SECURAKEY_PRE_RKKT_26) {
        valid_preamble = true;
        data_bits = 90;  /* 26-bit RKKT */
    } else if (preamble == SECURAKEY_PRE_RKKT_32) {
        valid_preamble = true;
        data_bits = 90;  /* 32-bit RKKT */
    }

    if (!valid_preamble)
        return false;

    /* The marker is the last bit of each nine-bit group starting at bit 2. */
    int check_bits = (preamble == SECURAKEY_PRE_RKKTH_PLAIN) ? 54 : 90;
    for (int pos = 2 + 8; pos < 2 + check_bits; pos += 9) {
        if ((size_t)pos < 96 && bl_get_bit(d->frame_buffer, (size_t)pos))
            return false;
    }

    (void)data_bits;
    return true;
}

/*============================================================================*/
/* Decode: extract 48 bits (6 bytes) of data                                  */
/*============================================================================*/
static void securakey_decode(const manch_decoder_t *d)
{
    memset(g_securakey_decoded, 0, SECURAKEY_DECODED_SIZE);

    if (bl_get_bits(d->frame_buffer, 13, 6) == 0) {
        bl_copy_bits(g_securakey_decoded, 16, 8, d->frame_buffer, 29);
        bl_copy_bits(g_securakey_decoded, 24, 8, d->frame_buffer, 38);
        bl_copy_bits(g_securakey_decoded, 32, 8, d->frame_buffer, 47);
        bl_copy_bits(g_securakey_decoded, 40, 8, d->frame_buffer, 56);
        return;
    }

    if (bl_get_bits(d->frame_buffer, 13, 6) == 26) {
        bl_copy_bits(g_securakey_decoded, 8, 1, d->frame_buffer, 36);
        bl_copy_bits(g_securakey_decoded, 9, 7, d->frame_buffer, 38);
    } else if (bl_get_bits(d->frame_buffer, 13, 6) == 32) {
        bl_copy_bits(g_securakey_decoded, 2, 7, d->frame_buffer, 30);
        bl_copy_bits(g_securakey_decoded, 9, 7, d->frame_buffer, 38);
    }

    bl_copy_bits(g_securakey_decoded, 16, 1, d->frame_buffer, 45);
    bl_copy_bits(g_securakey_decoded, 17, 8, d->frame_buffer, 47);
    bl_copy_bits(g_securakey_decoded, 25, 7, d->frame_buffer, 56);
    bl_copy_bits(g_securakey_decoded, 32, 8, d->frame_buffer, 65);
    bl_copy_bits(g_securakey_decoded, 40, 8, d->frame_buffer, 74);
}

/*============================================================================*/
static void securakey_begin_impl(void)
{
    manch_init(&g_securakey_dec, SECURAKEY_HALF_BIT_US, 96);
    memset(g_securakey_decoded, 0, sizeof(g_securakey_decoded));
}

/*============================================================================*/
static bool securakey_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    manch_feed_events(&g_securakey_dec, evt, (uint8_t)size);

    if (securakey_can_be_decoded(&g_securakey_dec)) {
        securakey_decode(&g_securakey_dec);
        memcpy(lfrfid_tag_info.uid, g_securakey_decoded,
               min(sizeof(lfrfid_tag_info.uid), SECURAKEY_DECODED_SIZE));
        lfrfid_tag_info.bitrate = 40;
        return true;
    }

    return false;
}

/*============================================================================*/
static uint8_t *securakey_get_data(void *proto) { (void)proto; return g_securakey_decoded; }

/*============================================================================*/
static void securakey_render_data(void *proto, char *result)
{
    (void)proto;
    sprintf(result,
            "Securakey\n"
            "Hex: %02X%02X%02X%02X%02X%02X",
            g_securakey_decoded[0], g_securakey_decoded[1],
            g_securakey_decoded[2], g_securakey_decoded[3],
            g_securakey_decoded[4], g_securakey_decoded[5]);
}

/*============================================================================*/
static size_t securakey_encode_frame(const uint8_t *uid, uint8_t frame[SECURAKEY_ENCODED_SIZE])
{
    memset(frame, 0, SECURAKEY_ENCODED_SIZE);
    if (bl_get_bits_16(uid, 0, 16) == 0) {
        bl_set_bits(frame, 0, 0x7F, 8);
        bl_set_bits(frame, 8, 0x06, 3);
        bl_copy_bits(frame, 29, 8, uid, 16);
        bl_copy_bits(frame, 38, 8, uid, 24);
        bl_copy_bits(frame, 47, 8, uid, 32);
        bl_copy_bits(frame, 56, 8, uid, 40);
        return 64;
    }
    bl_set_bits(frame, 0, 0x7F, 8);
    bl_set_bits(frame, 8, 0x19, 5);
    if (bl_get_bits(uid, 0, 8) == 0) {
        bl_set_bits(frame, 13, 26, 6);
        if (!bl_test_parity_32(bl_get_bits_32(uid, 8, 12), 12)) bl_set_bit(frame, 35, true);
        if (bl_test_parity_32(bl_get_bits_32(uid, 20, 12), 12)) bl_set_bit(frame, 63, true);
        bl_copy_bits(frame, 36, 1, uid, 8);
        bl_copy_bits(frame, 38, 7, uid, 9);
    } else {
        bl_set_bits(frame, 13, 32, 6);
        if (!bl_test_parity_32(bl_get_bits_32(uid, 2, 15), 15)) bl_set_bit(frame, 29, true);
        if (bl_test_parity_32(bl_get_bits_32(uid, 17, 15), 15)) bl_set_bit(frame, 63, true);
        bl_copy_bits(frame, 30, 7, uid, 2);
        bl_copy_bits(frame, 38, 7, uid, 3);
    }
    bl_copy_bits(frame, 45, 1, uid, 16);
    bl_copy_bits(frame, 47, 8, uid, 17);
    bl_copy_bits(frame, 56, 7, uid, 25);
    bl_copy_bits(frame, 65, 8, uid, 32);
    bl_copy_bits(frame, 74, 8, uid, 40);
    return 96;
}

static bool securakey_encoder_begin(void *proto)
{
    uint8_t frame[SECURAKEY_ENCODED_SIZE];
    size_t bits = securakey_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_manchester_wave(frame, bits, SECURAKEY_HALF_BIT_US);
}

static bool securakey_write_begin(void *proto, void *data)
{
    uint8_t frame[SECURAKEY_ENCODED_SIZE];
    size_t bits = securakey_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    uint32_t config = T5577_MOD_MANCHESTER | T5577_BITRATE_RF_40 |
                      (bits == 64 ? T5577_TRANS_BL_1_2 : T5577_TRANS_BL_1_3);
    return lfrfid_write_blocks(data, config, frame, bits / 8);
}

const LFRFIDProtocolBase protocol_securakey = {
    .name = "Securakey",
    .manufacturer = "Securakey",
    .data_size = SECURAKEY_DECODED_SIZE,
    .features = LFRFIDFeatureASK,
    .get_data = (lfrfidProtocolGetData)securakey_get_data,
    .decoder = {
        .begin   = (lfrfidProtocolDecoderBegin)securakey_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)securakey_execute_impl,
    },
    .encoder = { .begin = securakey_encoder_begin, .send = lfrfid_encoding_send },
    .write   = { .begin = securakey_write_begin, .send = lfrfid_encoding_write_send },
    .render_data = (lfrfidProtocolRenderData)securakey_render_data,
};
