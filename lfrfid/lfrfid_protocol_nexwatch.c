/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — Nexwatch protocol decoder
 *
 * Based on the Flipper Zero Nexwatch protocol approach.
 * PSK1 modulation, 255us per bit, 96-bit frame.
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
#include "lfrfid_bit_lib.h"
#include "lfrfid_encoding.h"

/***************************** C O N S T A N T S ******************************/

static const uint8_t nexwatch_hex_2_id[] = {
    31, 27, 23, 19, 15, 11, 7, 3, 30, 26, 22, 18, 14, 10, 6, 2,
    29, 25, 21, 17, 13, 9,  5, 1, 28, 24, 20, 16, 12, 8,  4, 0
};

/***************************** V A R I A B L E S ******************************/

/* Four parallel decode buffers for phase ambiguity (Flipper approach) */
static uint8_t g_nex_encoded[NEXWATCH_ENCODED_DATA_SIZE];
static uint8_t g_nex_neg_encoded[NEXWATCH_ENCODED_DATA_SIZE];
static uint8_t g_nex_corrupted[NEXWATCH_ENCODED_DATA_SIZE];
static uint8_t g_nex_neg_corrupted[NEXWATCH_ENCODED_DATA_SIZE];
static uint8_t g_nex_decoded[NEXWATCH_DECODED_SIZE];

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/* Parity: XOR all nibbles then swap bit positions                            */
/*============================================================================*/
static uint8_t nexwatch_parity_swap(uint8_t p)
{
    return (uint8_t)(((p >> 3) & 1) |
                     (((p >> 1) & 1) << 1) |
                     (((p >> 2) & 1) << 2) |
                     ((p & 1) << 3));
}

static uint8_t nexwatch_parity(const uint8_t hex[5])
{
    uint8_t p = 0;
    for (int i = 0; i < 5; i++) {
        p ^= (hex[i] >> 4) & 0x0F;
        p ^= hex[i] & 0x0F;
    }
    return nexwatch_parity_swap(p);
}

/*============================================================================*/
/* Nexwatch preamble: 0x56 at byte 0, reserved word = 0 at bits 8-39         */
/* Parity check on data nibbles                                               */
/*============================================================================*/
static bool nexwatch_can_be_decoded(const uint8_t *data)
{
    /* Preamble: 0x56 (01010110) */
    if (bl_get_bits(data, 0, 8) != 0x56)
        return false;

    /* Reserved word: bits 8-39 must all be zero */
    if (bl_get_bits_32(data, 8, 32) != 0)
        return false;

    /* Extract 5 hex bytes from bits 40-79 for parity check */
    uint8_t hex[5];
    for (int i = 0; i < 5; i++)
        hex[i] = bl_get_bits(data, 40 + i * 8, 8);
    hex[4] &= 0xF0;

    /* Parity nibble at bits 76-79 */
    uint8_t parity = bl_get_bits(data, 76, 4);
    if (nexwatch_parity(hex) != parity)
        return false;

    return true;
}

/*============================================================================*/
static bool nex_feed_internal(bool polarity, uint32_t time, uint8_t *data)
{
    time += (NEXWATCH_US_PER_BIT / 2);
    size_t bit_count = time / NEXWATCH_US_PER_BIT;

    if (bit_count < NEXWATCH_ENCODED_BIT_SIZE) {
        for (size_t i = 0; i < bit_count; i++) {
            bl_push_bit(data, NEXWATCH_ENCODED_DATA_SIZE, polarity);
            if (nexwatch_can_be_decoded(data))
                return true;
        }
    }
    return false;
}

/*============================================================================*/
/* Reverse a full byte                                                        */
/*============================================================================*/
static uint8_t nexwatch_reverse_byte(uint8_t b)
{
    b = (uint8_t)(((b & 0xF0) >> 4) | ((b & 0x0F) << 4));
    b = (uint8_t)(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
    b = (uint8_t)(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
    return b;
}

/*============================================================================*/
static void nexwatch_decode(const uint8_t *encoded, uint8_t *decoded)
{
    memset(decoded, 0, NEXWATCH_DECODED_SIZE);
    bl_copy_bits(decoded, 8, 32, encoded, 40);
    bl_copy_bits(decoded, 40, 24, encoded, 72);
}

/*============================================================================*/
static void nexwatch_begin_impl(void)
{
    memset(g_nex_encoded, 0, sizeof(g_nex_encoded));
    memset(g_nex_neg_encoded, 0, sizeof(g_nex_neg_encoded));
    memset(g_nex_corrupted, 0, sizeof(g_nex_corrupted));
    memset(g_nex_neg_corrupted, 0, sizeof(g_nex_neg_corrupted));
    memset(g_nex_decoded, 0, sizeof(g_nex_decoded));
}

/*============================================================================*/
static bool nexwatch_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    for (int i = 0; i < size; i++) {
        bool level = (evt[i].edge != 0);
        uint32_t duration = evt[i].t_us;

        if (duration <= (NEXWATCH_US_PER_BIT / 2))
            continue;

        if (nex_feed_internal(level, duration, g_nex_encoded)) {
            nexwatch_decode(g_nex_encoded, g_nex_decoded);
            goto detected;
        }
        if (nex_feed_internal(!level, duration, g_nex_neg_encoded)) {
            nexwatch_decode(g_nex_neg_encoded, g_nex_decoded);
            goto detected;
        }

        if (duration > (NEXWATCH_US_PER_BIT / 4)) {
            uint32_t adjusted = duration;
            if (level)
                adjusted += 120;
            else if (adjusted > 120)
                adjusted -= 120;

            if (nex_feed_internal(level, adjusted, g_nex_corrupted)) {
                nexwatch_decode(g_nex_corrupted, g_nex_decoded);
                goto detected;
            }
            if (nex_feed_internal(!level, adjusted, g_nex_neg_corrupted)) {
                nexwatch_decode(g_nex_neg_corrupted, g_nex_decoded);
                goto detected;
            }
        }
    }
    return false;

detected:
    memcpy(lfrfid_tag_info.uid, g_nex_decoded,
           min(sizeof(lfrfid_tag_info.uid), NEXWATCH_DECODED_SIZE));
    return true;
}

/*============================================================================*/
static uint8_t *nexwatch_get_data(void *proto) { (void)proto; return g_nex_decoded; }

/*============================================================================*/
static uint8_t nexwatch_checksum(uint8_t magic, uint32_t id, uint8_t parity)
{
    uint8_t value = (uint8_t)(id >> 24);
    value -= (uint8_t)(id >> 16);
    value -= (uint8_t)(id >> 8);
    value -= (uint8_t)id;
    value -= magic;
    value -= (uint8_t)(nexwatch_reverse_byte(parity) >> 4);
    return nexwatch_reverse_byte(value);
}

static void nexwatch_render_data(void *proto, char *result)
{
    (void)proto;

    uint32_t scrambled = bl_get_bits_32(g_nex_decoded, 8, 32);
    uint32_t id = 0;
    for (size_t i = 0; i < 32; i++) {
        if (scrambled & (1UL << nexwatch_hex_2_id[i]))
            id |= 1UL << (31 - i);
    }

    uint8_t mode = bl_get_bits(g_nex_decoded, 40, 4);
    uint8_t parity = bl_get_bits(g_nex_decoded, 44, 4);
    uint8_t check = bl_get_bits(g_nex_decoded, 48, 8);
    const char *type = "Unknown";
    if (nexwatch_checksum(0xBE, id, parity) == check)
        type = "Quadrakey";
    else if (nexwatch_checksum(0x88, id, parity) == check)
        type = "Nexkey";
    else if (nexwatch_checksum(0x86, id, parity) == check)
        type = "Honeywell";

    sprintf(result, "ID: %lu\nMode: %u\nType: %s", (unsigned long)id, mode, type);
}

/*============================================================================*/
static void nexwatch_encode_frame(const uint8_t *uid, uint8_t frame[NEXWATCH_ENCODED_DATA_SIZE])
{
    memset(frame, 0, NEXWATCH_ENCODED_DATA_SIZE);
    frame[0] = 0x56;
    bl_copy_bits(frame, 40, 32, uid, 8);
    bl_copy_bits(frame, 72, 24, uid, 40);
}

static bool nexwatch_encoder_begin(void *proto)
{
    uint8_t frame[NEXWATCH_ENCODED_DATA_SIZE];
    nexwatch_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_psk_wave(frame, 96, false);
}

static bool nexwatch_write_begin(void *proto, void *data)
{
    uint8_t frame[NEXWATCH_ENCODED_DATA_SIZE];
    nexwatch_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_write_blocks(data, T5577_MOD_PSK1 | T5577_BITRATE_RF_32 |
                        T5577_TRANS_BL_1_3, frame, sizeof(frame));
}

const LFRFIDProtocolBase protocol_nexwatch = {
    .name = "Nexwatch",
    .manufacturer = "Honeywell",
    .data_size = NEXWATCH_DECODED_SIZE,
    .features = LFRFIDFeaturePSK,
    .get_data = (lfrfidProtocolGetData)nexwatch_get_data,
    .decoder = {
        .begin   = (lfrfidProtocolDecoderBegin)nexwatch_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)nexwatch_execute_impl,
    },
    .encoder = { .begin = nexwatch_encoder_begin, .send = lfrfid_encoding_send },
    .write   = { .begin = nexwatch_write_begin, .send = lfrfid_encoding_write_send },
    .render_data = (lfrfidProtocolRenderData)nexwatch_render_data,
};
