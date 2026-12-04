/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — GProxII (Guardall) protocol decoder
 *
 * Ported from Flipper Zero firmware
 * https://github.com/flipperdevices/flipperzero-firmware
 * Original file: lib/lfrfid/protocols/protocol_gproxii.c
 * Copyright (C) Flipper Devices Inc. — Licensed under GPLv3
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "app_freertos.h"
#include "cmsis_os.h"
#include "main.h"
#include "uiView.h"

#include "lfrfid.h"
#include "lfrfid_protocol_gproxii.h"
#include "lfrfid_bit_lib.h"
#include "lfrfid_encoding.h"

static uint8_t g_gproxii_encoded[GPROXII_ENCODED_SIZE];
static uint8_t g_gproxii_decoded[GPROXII_DECODED_SIZE];
static bool g_gproxii_last_short;

static uint8_t gproxii_reverse8(uint8_t value)
{
    value = (value & 0xF0) >> 4 | (value & 0x0F) << 4;
    value = (value & 0xCC) >> 2 | (value & 0x33) << 2;
    value = (value & 0xAA) >> 1 | (value & 0x55) << 1;
    return value;
}

static bool gproxii_wiegand_check(uint64_t card, bool even, bool odd, uint8_t len)
{
    uint8_t even_sum = 0;
    uint8_t odd_sum = 1;
    uint8_t first = len == 26 ? 12 : 17;
    uint8_t second = len == 26 ? 24 : 34;

    for(uint8_t i = first; i < second; i++) even_sum += (card >> i) & 1;
    if((even_sum & 1) != even) return false;
    for(uint8_t i = 0; i < first; i++) odd_sum += (card >> i) & 1;
    return (odd_sum & 1) == odd;
}

static bool gproxii_decode(const uint8_t *data)
{
    uint8_t decoded[12] = {0};
    bl_copy_bits(decoded, 0, 90, data, 6);
    bl_remove_bit_every_nth(decoded, 0, 90, 5);

    for(size_t i = 0; i < 9; i++) decoded[i] = gproxii_reverse8(decoded[i]);
    for(size_t i = 1; i < 9; i++) decoded[i] ^= decoded[0];

    uint8_t card_len = bl_get_bits(decoded, 8, 6);
    if(card_len == 26) {
        uint64_t card = bl_get_bits_64(decoded, 33, 24);
        bool even = bl_get_bit(decoded, 32);
        bool odd = bl_get_bit(decoded, 57);
        if(!gproxii_wiegand_check(card, even, odd, card_len)) return false;
    } else if(card_len == 36) {
        uint64_t card = bl_get_bits_64(decoded, 33, 34);
        bool even = bl_get_bit(decoded, 32);
        bool odd = bl_get_bit(decoded, 67);
        if(!gproxii_wiegand_check(card, even, odd, card_len)) return false;
    } else {
        return false;
    }

    memset(g_gproxii_decoded, 0, GPROXII_DECODED_SIZE);
    memcpy(g_gproxii_decoded, decoded, 9);
    return true;
}

static void gproxii_begin_impl(void)
{
    memset(g_gproxii_encoded, 0, sizeof(g_gproxii_encoded));
    memset(g_gproxii_decoded, 0, sizeof(g_gproxii_decoded));
    g_gproxii_last_short = false;
}

static bool gproxii_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    for(uint16_t i = 0; i < size; i++) {
        uint16_t duration = evt[i].t_us;
        bool pushed = false;
        bool bit = false;

        if(duration >= GPROXII_SHORT_US - GPROXII_JITTER_US &&
           duration <= GPROXII_SHORT_US + GPROXII_JITTER_US) {
            if(g_gproxii_last_short) {
                pushed = true;
                bit = true;
                g_gproxii_last_short = false;
            } else {
                g_gproxii_last_short = true;
            }
        } else if(duration >= GPROXII_LONG_US - GPROXII_JITTER_US &&
                  duration <= GPROXII_LONG_US + GPROXII_JITTER_US) {
            if(!g_gproxii_last_short) {
                pushed = true;
            } else {
                g_gproxii_last_short = false;
            }
        } else {
            g_gproxii_last_short = false;
        }

        if(pushed) {
            bl_push_bit(g_gproxii_encoded, GPROXII_ENCODED_SIZE, bit);
            if(gproxii_decode(g_gproxii_encoded)) {
                memcpy(lfrfid_tag_info.uid, g_gproxii_decoded, GPROXII_DECODED_SIZE);
                lfrfid_tag_info.bitrate = 64;
                return true;
            }
        }
    }
    return false;
}

static uint8_t *gproxii_get_data(void *proto)
{
    (void)proto;
    return g_gproxii_decoded;
}

static void gproxii_render_data(void *proto, char *result)
{
    (void)proto;
    uint8_t card_len = bl_get_bits(g_gproxii_decoded, 8, 6);
    if(card_len == 26) {
        sprintf(result, "FC:%u Card:%u\nLen:26",
                bl_get_bits(g_gproxii_decoded, 33, 8),
                bl_get_bits_16(g_gproxii_decoded, 41, 16));
    } else if(card_len == 36) {
        sprintf(result, "FC:%u Card:%u\nLen:36",
                bl_get_bits_16(g_gproxii_decoded, 33, 14),
                bl_get_bits_16(g_gproxii_decoded, 51, 16));
    } else {
        sprintf(result, "GProxII\nInvalid format");
    }
}

static void gproxii_encode_frame(const uint8_t *uid, uint8_t frame[GPROXII_ENCODED_SIZE])
{
    uint8_t decoded[9];
    memcpy(decoded, uid, sizeof(decoded));
    for (size_t i = 1; i < 9; i++) decoded[i] ^= decoded[0];
    for (size_t i = 0; i < 9; i++) decoded[i] = gproxii_reverse8(decoded[i]);
    memset(frame, 0, GPROXII_ENCODED_SIZE);
    for (size_t bit = 0; bit < 6; bit++) bl_set_bit(frame, bit, bit != 5);
    for (size_t group = 0; group < 18; group++) {
        for (size_t bit = 0; bit < 4; bit++)
            bl_set_bit(frame, 6 + group * 5 + bit, bl_get_bit(decoded, group * 4 + bit));
    }
}

static bool gproxii_encoder_begin(void *proto)
{
    uint8_t frame[GPROXII_ENCODED_SIZE];
    gproxii_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_biphase_wave(frame, 96, true);
}

static bool gproxii_write_begin(void *proto, void *data)
{
    uint8_t frame[GPROXII_ENCODED_SIZE];
    gproxii_encode_frame(((LFRFID_TAG_INFO *)proto)->uid, frame);
    return lfrfid_write_blocks(data, T5577_MOD_BIPHASE | T5577_BITRATE_RF_64 |
                               T5577_TRANS_BL_1_3, frame, sizeof(frame));
}

const LFRFIDProtocolBase protocol_gproxii = {
    .name = "GProxII",
    .manufacturer = "Guardall",
    .data_size = GPROXII_DECODED_SIZE,
    .features = LFRFIDFeatureASK,
    .get_data = (lfrfidProtocolGetData)gproxii_get_data,
    .decoder = {
        .begin = (lfrfidProtocolDecoderBegin)gproxii_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)gproxii_execute_impl,
    },
    .encoder = { .begin = gproxii_encoder_begin, .send = lfrfid_encoding_send },
    .write = { .begin = gproxii_write_begin, .send = lfrfid_encoding_write_send },
    .render_data = (lfrfidProtocolRenderData)gproxii_render_data,
};
