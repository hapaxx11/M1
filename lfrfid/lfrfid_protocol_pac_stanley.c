/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — PAC/Stanley protocol decoder
 *
 * Based on the Flipper Zero PAC/Stanley protocol approach.
 * Direct modulation, 256us per cycle, 128-bit frame.
 *
 * Copyright (C) Flipper Devices Inc. (GPLv3)
 * Modifications: Copyright (C) 2026 Monstatek
 */
/*************************** I N C L U D E S **********************************/
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>

#include "app_freertos.h"
#include "cmsis_os.h"
#include "main.h"
#include "uiView.h"

#include "lfrfid.h"
#include "lfrfid_bit_lib.h"
#include "lfrfid_encoding.h"

/***************************** C O N S T A N T S ******************************/

#define PAC_DATA_START_INDEX  39   /* 8 + (3 * 10) + 1 */
#define PAC_BYTE_LENGTH       10

/***************************** V A R I A B L E S ******************************/

static uint8_t g_pac_encoded[PAC_STANLEY_ENCODED_SIZE];
static uint8_t g_pac_decoded[PAC_STANLEY_DECODED_SIZE];
static bool    g_pac_got_preamble;
static bool    g_pac_inverted;

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/* Reverse a byte (bit-reverse)                                               */
/*============================================================================*/
static uint8_t pac_reverse_byte(uint8_t b)
{
    b = (uint8_t)(((b & 0xF0) >> 4) | ((b & 0x0F) << 4));
    b = (uint8_t)(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
    b = (uint8_t)(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
    return b;
}

/*============================================================================*/
/* Validation: preamble, structure, parity, and checksum                      */
/*============================================================================*/
static bool pac_can_be_decoded(const uint8_t *data)
{
    /* Preamble: byte[0] = 0xFF */
    if (bl_get_bits(data, 0, 8) != 0xFF)
        return false;

    /* Bit 8 = 0, bit 9 = 0, bit 10 = 1 */
    if (bl_get_bit(data, 8))
        return false;
    if (bl_get_bit(data, 9))
        return false;
    if (!bl_get_bit(data, 10))
        return false;

    /* Bits 11-18 = 0x02 */
    if (bl_get_bits(data, 11, 8) != 0x02)
        return false;

    /* Wrap preamble: byte[16] = 0xFF */
    if (bl_get_bits(data, 128, 8) != 0xFF)
        return false;

    /* Checksum and parity validation */
    uint8_t checksum = 0;
    uint8_t stripped_byte = 0;

    for (int idx = 0; idx < 9; idx++) {
        uint8_t byte_val = pac_reverse_byte(
            bl_get_bits(data, PAC_DATA_START_INDEX + (PAC_BYTE_LENGTH * idx), 8));
        stripped_byte = byte_val & 0x7F;

        /* Check odd parity: MSB of reversed byte is parity bit */
        uint8_t parity_bit = (byte_val >> 7) & 1;
        uint8_t calc_parity = bl_test_parity_32((uint32_t)stripped_byte, 7) ? 0 : 1;
        if (parity_bit != calc_parity)
            return false;

        if (idx < 8)
            checksum ^= stripped_byte;
    }

    /* Last stripped_byte (idx=8) is the checksum byte */
    if (stripped_byte != checksum)
        return false;

    return true;
}

/*============================================================================*/
static void pac_decode(const uint8_t *encoded, uint8_t *decoded)
{
    memset(decoded, 0, PAC_STANLEY_DECODED_SIZE);

    /* Extract 8 data bytes (7-bit each after removing parity) */
    uint8_t card_data[8];
    for (int idx = 0; idx < 8; idx++) {
        uint8_t byte_val = pac_reverse_byte(
            bl_get_bits(encoded, PAC_DATA_START_INDEX + (PAC_BYTE_LENGTH * idx), 8));
        card_data[idx] = byte_val & 0x7F;  /* strip parity */
    }

    /* Pack 8 x 7-bit ASCII digits into 4 decoded bytes (hex conversion) */
    for (int i = 0; i < 4; i++) {
        uint8_t hi = 0, lo = 0;

        /* Convert ASCII digit to hex nibble */
        if (card_data[i * 2] >= '0' && card_data[i * 2] <= '9')
            hi = card_data[i * 2] - '0';
        else if (card_data[i * 2] >= 'A' && card_data[i * 2] <= 'F')
            hi = card_data[i * 2] - 'A' + 10;

        if (card_data[i * 2 + 1] >= '0' && card_data[i * 2 + 1] <= '9')
            lo = card_data[i * 2 + 1] - '0';
        else if (card_data[i * 2 + 1] >= 'A' && card_data[i * 2 + 1] <= 'F')
            lo = card_data[i * 2 + 1] - 'A' + 10;

        decoded[i] = (uint8_t)((hi << 4) | lo);
    }
}

/*============================================================================*/
static void pac_begin_impl(void)
{
    memset(g_pac_encoded, 0, sizeof(g_pac_encoded));
    memset(g_pac_decoded, 0, sizeof(g_pac_decoded));
    g_pac_got_preamble = false;
    g_pac_inverted = false;
}

/*============================================================================*/
static bool pac_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    for (int i = 0; i < size; i++) {
        bool level = (evt[i].edge != 0);
        uint32_t dur = evt[i].t_us;

        /* Ignore extremely long pulses */
        if (dur > 4000)
            continue;

        uint8_t pulses = (uint8_t)roundf((float)dur / (float)PAC_STANLEY_US_PER_CYCLE);

        if (pulses >= 9 && !g_pac_got_preamble) {
            /* First long pulse: preamble detected (8 high bits) */
            pulses = 8;
            g_pac_got_preamble = true;
            g_pac_inverted = !level;
        } else if (pulses >= 9 && g_pac_got_preamble) {
            g_pac_got_preamble = false;
        } else if (pulses == 0 && dur > 60) {
            /* Short pulse that rounded to 0 but is real: treat as 1 */
            pulses = 1;
        }

        if (pulses) {
            for (uint8_t j = 0; j < pulses; j++) {
                bl_push_bit(g_pac_encoded, PAC_STANLEY_ENCODED_SIZE,
                            level ^ g_pac_inverted);
                if (pac_can_be_decoded(g_pac_encoded)) {
                    pac_decode(g_pac_encoded, g_pac_decoded);
                    memcpy(lfrfid_tag_info.uid, g_pac_decoded,
                           min(sizeof(lfrfid_tag_info.uid), PAC_STANLEY_DECODED_SIZE));
                    return true;
                }
            }
        }
    }
    return false;
}

/*============================================================================*/
static uint8_t *pac_get_data(void *proto) { (void)proto; return g_pac_decoded; }

/*============================================================================*/
static void pac_render_data(void *proto, char *result)
{
    (void)proto;
    uint32_t card_id = ((uint32_t)g_pac_decoded[0] << 24) |
                       ((uint32_t)g_pac_decoded[1] << 16) |
                       ((uint32_t)g_pac_decoded[2] << 8) |
                       g_pac_decoded[3];
    sprintf(result,
            "ID: %lu\n"
            "Hex: %02X%02X%02X%02X",
            (unsigned long)card_id,
            g_pac_decoded[0], g_pac_decoded[1],
            g_pac_decoded[2], g_pac_decoded[3]);
}

/*============================================================================*/
static void pac_encode_frame(const uint8_t *uid, uint8_t frame[PAC_STANLEY_ENCODED_SIZE])
{
    static const char hex[] = "0123456789ABCDEF";
    uint8_t idbytes[10] = {'2', '0'};
    for (size_t i = 0; i < 4; i++) {
        idbytes[2 + i * 2] = hex[uid[i] >> 4];
        idbytes[3 + i * 2] = hex[uid[i] & 0x0F];
    }
    memset(frame, 0, PAC_STANLEY_ENCODED_SIZE);
    for (size_t i = 0; i < 16; i++) frame[i] = 0x40 >> ((i + 3) % 5 * 2);
    frame[0] = 0xFF;
    frame[1] = 0x20;
    uint8_t checksum = 0;
    for (size_t i = 2; i < 13; i++) {
        uint8_t shift = 7 - (i + 3) % 4 * 2;
        size_t index = i + (i - 1) / 4;
        uint16_t pattern;
        if (i < 12) {
            pattern = pac_reverse_byte(idbytes[i - 2]);
            pattern |= !bl_test_parity_32(pattern, 8);
            if (i > 3) checksum ^= idbytes[i - 2];
        } else {
            pattern = (pac_reverse_byte(checksum) & 0xFE) |
                      !bl_test_parity_32(checksum, 8);
        }
        pattern <<= shift;
        frame[index] |= pattern >> 8;
        frame[index + 1] |= pattern & 0xFF;
    }
}

static bool pac_encoder_begin(void *proto)
{
    uint8_t frame[PAC_STANLEY_ENCODED_SIZE];
    pac_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_direct_wave(frame, PAC_STANLEY_ENCODED_BIT_SIZE);
}

static bool pac_write_begin(void *proto, void *data)
{
    uint8_t frame[PAC_STANLEY_ENCODED_SIZE];
    pac_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_write_blocks(data, T5577_MOD_DIRECT | T5577_BITRATE_RF_32 |
                               T5577_TRANS_BL_1_4, frame, PAC_STANLEY_ENCODED_BIT_SIZE / 8);
}

const LFRFIDProtocolBase protocol_pac_stanley = {
    .name = "PAC/Stanley",
    .manufacturer = "PAC",
    .data_size = PAC_STANLEY_DECODED_SIZE,
    .features = LFRFIDFeatureASK,
    .get_data = (lfrfidProtocolGetData)pac_get_data,
    .decoder = {
        .begin   = (lfrfidProtocolDecoderBegin)pac_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)pac_execute_impl,
    },
    .encoder = { .begin = pac_encoder_begin, .send = lfrfid_encoding_send },
    .write   = { .begin = pac_write_begin, .send = lfrfid_encoding_write_send },
    .render_data = (lfrfidProtocolRenderData)pac_render_data,
};
