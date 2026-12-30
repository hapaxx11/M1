/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — Gallagher protocol decoder
 *
 * Based on the Flipper Zero Gallagher protocol approach.
 * ASK/Manchester modulation, RF/32, 112-bit frame (96 encoded + 16 overlap).
 * Preamble: 0x7FEA at bit 0 and bit 96
 * CRC-8: poly=0x07, init=0x2C, data bytes extracted at every 9th bit interval
 * Descramble with 256-byte lookup table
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
#include "gallagher_table.h"

/***************************** V A R I A B L E S ******************************/

static manch_decoder_t g_gallagher_dec;
static uint8_t g_gallagher_decoded[GALLAGHER_DECODED_SIZE];

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/* Gallagher validation: Flipper-exact preamble + CRC-8 check                 */
/*============================================================================*/
static bool gallagher_can_be_decoded(const uint8_t *data)
{
    /* Check 16-bit preamble at bit 0 and bit 96 */
    /* 0b0111111111101010 = 0x7FEA */
    if (bl_get_bits_16(data, 0, 16) != 0x7FEA)
        return false;
    if (bl_get_bits_16(data, 96, 16) != 0x7FEA)
        return false;

    /* Extract 8 data bytes from positions 16+(9*i) for i=0..7
     * (every 9th bit after preamble is a separator, extract 8 bits between) */
    uint8_t checksum_arr[8];
    for (int i = 0; i < 8; i++)
        checksum_arr[i] = bl_get_bits(data, 16 + (9 * i), 8);

    /* CRC byte at position 16+(9*8) = bit 88, 8 bits */
    uint8_t crc_byte = bl_get_bits(data, 16 + (9 * 8), 8);

    /* CRC-8: poly=0x07, init=0x2C, refin=false, refout=false, xorout=0x00 */
    uint8_t calc_crc = bl_crc8(checksum_arr, 8, 0x07, 0x2C, false, false, 0x00);

    if (calc_crc != crc_byte)
        return false;

    return true;
}

/*============================================================================*/
static void gallagher_decode(const uint8_t *data, uint8_t *decoded)
{
    /* Work on a copy starting at bit 16, remove every 9th bit (separator),
     * then descramble */
    uint8_t temp[12];
    memset(temp, 0, sizeof(temp));

    /* Copy bits 16..95 (80 bits) into temp starting at bit 0 */
    bl_copy_bits(temp, 0, 80, data, 16);

    /* Remove every 9th bit: out of 80 bits, 72 remain (= 9 bytes) */
    bl_remove_bit_every_nth(temp, 0, 80, 9);

    /* First 8 bytes after removing separators are the scrambled data */
    uint8_t encoded_data[10];
    memset(encoded_data, 0, sizeof(encoded_data));
    for (int i = 0; i < 8; i++)
        encoded_data[i] = bl_get_bits(temp, i * 8, 8);

    /* Descramble each byte */
    for (int i = 0; i < 8; i++)
        encoded_data[i] = gallagher_descramble_table[encoded_data[i]];

    /* Extract fields per Flipper:
     * region(4 bits), issue_level(4 bits), FC(24 bits), card_number(32 bits) */
    uint8_t region = (encoded_data[3] & 0x1E) >> 1;
    uint8_t issue_level = encoded_data[7] & 0x0F;
    uint32_t fc = (uint32_t)((encoded_data[5] & 0x0F) << 12) |
                  (uint32_t)(encoded_data[1] << 4) |
                  (uint32_t)((encoded_data[7] >> 4) & 0x0F);
    uint32_t card = (uint32_t)(encoded_data[0] << 16) |
                    (uint32_t)((encoded_data[4] & 0x1F) << 11) |
                    (uint32_t)(encoded_data[2] << 3) |
                    (uint32_t)((encoded_data[3] & 0xE0) >> 5);

    /* Store decoded: region(4), issue(4), FC(24), card(32) = 8 bytes */
    memset(decoded, 0, GALLAGHER_DECODED_SIZE);
    decoded[0] = (region << 4) | issue_level;
    decoded[1] = (uint8_t)((fc >> 16) & 0xFF);
    decoded[2] = (uint8_t)((fc >> 8) & 0xFF);
    decoded[3] = (uint8_t)(fc & 0xFF);
    decoded[4] = (uint8_t)((card >> 24) & 0xFF);
    decoded[5] = (uint8_t)((card >> 16) & 0xFF);
    decoded[6] = (uint8_t)((card >> 8) & 0xFF);
    decoded[7] = (uint8_t)(card & 0xFF);
}

/*============================================================================*/
static void gallagher_begin_impl(void)
{
    manch_init(&g_gallagher_dec, GALLAGHER_HALF_BIT_US,
               GALLAGHER_ENCODED_SIZE * 8);
    memset(g_gallagher_decoded, 0, sizeof(g_gallagher_decoded));
}

/*============================================================================*/
static bool gallagher_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    manch_feed_events(&g_gallagher_dec, evt, (uint8_t)size);

    if (manch_is_full(&g_gallagher_dec) &&
        gallagher_can_be_decoded(g_gallagher_dec.frame_buffer)) {
        gallagher_decode(g_gallagher_dec.frame_buffer, g_gallagher_decoded);
        memcpy(lfrfid_tag_info.uid, g_gallagher_decoded,
               min(sizeof(lfrfid_tag_info.uid), GALLAGHER_DECODED_SIZE));
        lfrfid_tag_info.bitrate = 32;
        return true;
    }

    return false;
}

/*============================================================================*/
static uint8_t *gallagher_get_data(void *proto) { (void)proto; return g_gallagher_decoded; }

/*============================================================================*/
static void gallagher_render_data(void *proto, char *result)
{
    (void)proto;
    uint8_t region = (g_gallagher_decoded[0] >> 4) & 0x0F;
    uint8_t issue = g_gallagher_decoded[0] & 0x0F;
    uint32_t fc = ((uint32_t)g_gallagher_decoded[1] << 16) |
                  ((uint32_t)g_gallagher_decoded[2] << 8) |
                  g_gallagher_decoded[3];
    uint32_t card = ((uint32_t)g_gallagher_decoded[4] << 24) |
                    ((uint32_t)g_gallagher_decoded[5] << 16) |
                    ((uint32_t)g_gallagher_decoded[6] << 8) |
                    g_gallagher_decoded[7];
    sprintf(result,
            "R:%u IL:%u FC:%lu\n"
            "Card: %lu",
            region, issue,
            (unsigned long)fc, (unsigned long)card);
}

/*============================================================================*/
static uint8_t gallagher_scramble_byte(uint8_t value)
{
    for (uint16_t i = 0; i < 256; i++) {
        if (gallagher_descramble_table[i] == value) return (uint8_t)i;
    }
    return 0;
}

static void gallagher_encode_frame(const uint8_t *uid, uint8_t frame[GALLAGHER_ENCODED_SIZE])
{
    uint8_t rc = bl_get_bits(uid, 0, 4);
    uint8_t il = bl_get_bits(uid, 4, 4);
    uint32_t fc = bl_get_bits_32(uid, 8, 24);
    uint32_t cn = bl_get_bits_32(uid, 32, 32);
    uint8_t payload[8] = {0};
    payload[0] = (cn & 0xFFFFFF) >> 16;
    payload[1] = (fc & 0xFFF) >> 4;
    payload[2] = (cn & 0x7FF) >> 3;
    payload[3] = ((cn & 7) << 5) | ((rc & 0x0F) << 1);
    payload[4] = (cn & 0xFFFF) >> 11;
    payload[5] = (fc & 0xFFFF) >> 12;
    payload[7] = ((fc & 0x0F) << 4) | (il & 0x0F);
    for (size_t i = 0; i < 8; i++) payload[i] = gallagher_scramble_byte(payload[i]);

    memset(frame, 0, GALLAGHER_ENCODED_SIZE);
    frame[0] = 0x7F;
    frame[1] = 0xEA;
    for (size_t i = 0; i < 8; i++) {
        bl_set_bits(frame, 16 + i * 9, payload[i], 8);
        bl_set_bit(frame, 16 + i * 9 + 8, !(payload[i] & 1));
    }
    bl_set_bits(frame, 88, bl_crc8(payload, 8, 0x07, 0x2C, false, false, 0), 8);
    frame[12] = 0x7F;
    frame[13] = 0xEA;
}

static bool gallagher_encoder_begin(void *proto)
{
    uint8_t frame[GALLAGHER_ENCODED_SIZE];
    gallagher_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_manchester_wave(frame, GALLAGHER_ENCODED_BIT_SIZE, GALLAGHER_HALF_BIT_US);
}

static bool gallagher_write_begin(void *proto, void *data)
{
    uint8_t frame[GALLAGHER_ENCODED_SIZE];
    gallagher_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_write_blocks(data, T5577_MOD_MANCHESTER | T5577_BITRATE_RF_32 |
                               T5577_TRANS_BL_1_3, frame, GALLAGHER_ENCODED_BIT_SIZE / 8);
}

const LFRFIDProtocolBase protocol_gallagher = {
    .name = "Gallagher",
    .manufacturer = "Gallagher",
    .data_size = GALLAGHER_DECODED_SIZE,
    .features = LFRFIDFeatureASK,
    .get_data = (lfrfidProtocolGetData)gallagher_get_data,
    .decoder = {
        .begin   = (lfrfidProtocolDecoderBegin)gallagher_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)gallagher_execute_impl,
    },
    .encoder = { .begin = gallagher_encoder_begin, .send = lfrfid_encoding_send },
    .write   = { .begin = gallagher_write_begin, .send = lfrfid_encoding_write_send },
    .render_data = (lfrfidProtocolRenderData)gallagher_render_data,
};
