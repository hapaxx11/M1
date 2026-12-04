/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — FDX-A (FECAVA) animal tag protocol decoder
 *
 * Ported from Flipper Zero firmware
 * https://github.com/flipperdevices/flipperzero-firmware
 * Original file: lib/lfrfid/protocols/protocol_fdx_a.c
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
#include "lfrfid_protocol_fdx_a.h"
#include "lfrfid_bit_lib.h"

#define FDXA_DECODED_BITS   40
#define FDXA_EMUL_GPIO_PIN  2

extern int h10301_raw96_to_wave(const uint8_t raw96[12], uint8_t gpio_pin,
                                Encoded_Data_t *steps, size_t max_steps,
                                size_t *out_step_count);

static uint8_t g_fdxa_encoded[FDX_A_ENCODED_SIZE];
static fsk_symbol_state_t g_fdxa_sym_st;
static fsk_bit_state_t g_fdxa_bit_st;

static void fdxa_push_bit(uint8_t *buf, size_t len, uint8_t bit)
{
    for(size_t i = 0; i < len - 1; i++)
        buf[i] = (uint8_t)((buf[i] << 1) | (buf[i + 1] >> 7));
    buf[len - 1] = (uint8_t)((buf[len - 1] << 1) | (bit & 1));
}

static bool fdxa_decode(const uint8_t *encoded, uint8_t *decoded)
{
    memset(decoded, 0, FDX_A_DECODED_SIZE);
    size_t out_bit = 0;
    for(size_t i = 2; i < 12; i++) {
        for(int n = 3; n >= 0; n--) {
            uint8_t pair = (encoded[i] >> (n * 2)) & 0x03;
            if(pair != 0x01 && pair != 0x02) return false;
            if(pair == 0x02) {
                decoded[out_bit / 8] |= (uint8_t)(1 << (7 - (out_bit % 8)));
            }
            out_bit++;
        }
    }
    return true;
}

static bool fdxa_can_be_decoded(const uint8_t *data)
{
    if(data[0] != 0x55 || data[1] != 0x1D ||
       data[12] != 0x55 || data[13] != 0x1D) {
        return false;
    }

    uint8_t decoded[FDX_A_DECODED_SIZE];
    if(!fdxa_decode(data, decoded)) return false;

    uint8_t parity_sum = 0;
    for(size_t i = 0; i < FDX_A_DECODED_SIZE; i++) {
        parity_sum += bl_test_parity_32(decoded[i], 8);
    }
    return parity_sum == 0;
}

static void fdxa_fix_parity(uint8_t *data)
{
    for(size_t i = 0; i < FDX_A_DECODED_SIZE; i++) {
        if(bl_test_parity_32(data[i], 8)) data[i] ^= 0x80;
    }
}

static void fdxa_begin_impl(void)
{
    memset(g_fdxa_encoded, 0, sizeof(g_fdxa_encoded));
    memset(lfrfid_tag_info.uid, 0, FDX_A_DECODED_SIZE);
    fsk_symbol_state_init(&g_fdxa_sym_st);
    fsk_bit_state_init(&g_fdxa_bit_st);
}

static bool fdxa_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    for(uint16_t i = 0; i < size; i++) {
        uint8_t symbol;
        if(fsk_symbol_feed(&g_fdxa_sym_st, &evt[i], &symbol)) {
            uint8_t bit;
            if(fsk_bit_feed(&g_fdxa_bit_st, symbol, &bit)) {
                fdxa_push_bit(g_fdxa_encoded, FDX_A_ENCODED_SIZE, bit);
                if(fdxa_can_be_decoded(g_fdxa_encoded)) {
                    fdxa_decode(g_fdxa_encoded, lfrfid_tag_info.uid);
                    lfrfid_tag_info.bitrate = 50;
                    return true;
                }
            }
        }
    }
    return false;
}

static void fdxa_encode(const uint8_t *data, uint8_t *encoded)
{
    memset(encoded, 0, FDX_A_ENCODED_SIZE);
    encoded[0] = 0x55;
    encoded[1] = 0x1D;

    for(size_t bit = 0; bit < FDXA_DECODED_BITS; bit++) {
        bool value = bl_get_bit(data, bit);
        bl_set_bit(encoded, 16 + bit * 2, value);
        bl_set_bit(encoded, 16 + bit * 2 + 1, !value);
    }
}

static bool fdxa_encoder_begin_impl(void *proto)
{
    (void)proto;
    uint8_t frame[FDX_A_ENCODED_SIZE];
    size_t length = 0;

    fdxa_fix_parity(lfrfid_tag_info.uid);
    fdxa_encode(lfrfid_tag_info.uid, frame);
    if(h10301_raw96_to_wave(frame, FDXA_EMUL_GPIO_PIN,
                            lfrfid_encoded_data.data, ENCODED_DATA_MAX, &length) != 0) {
        lfrfid_encoded_data.length = 0;
        return false;
    }
    lfrfid_encoded_data.length = (uint16_t)length;
    return true;
}

static void fdxa_encoder_send_impl(void *proto)
{
    (void)proto;
    lfrfid_encoded_data.index = 0;
    lfrfid_emul_hw_init();
}

static void fdxa_write_begin_impl(void *protocol, void *data)
{
    LFRFID_TAG_INFO *tag = (LFRFID_TAG_INFO *)protocol;
    LFRFIDProgram *write = (LFRFIDProgram *)data;
    uint8_t frame[FDX_A_ENCODED_SIZE];

    if(!write || write->type != LFRFIDProgramTypeT5577) return;
    fdxa_fix_parity(tag->uid);
    fdxa_encode(tag->uid, frame);
    write->t5577.block_data[0] = T5577_MOD_FSK2a |
                                 T5577_BITRATE_RF_50 | T5577_TRANS_BL_1_3;
    bytes_to_u32_array(BIT_ORDER_MSB_FIRST, frame, &write->t5577.block_data[1], 3);
    write->t5577.max_blocks = 4;
}

static void fdxa_write_send_impl(void *proto)
{
    (void)proto;
    t5577_execute_write(lfrfid_program, 0);
}

static uint8_t *fdxa_get_data(void *proto)
{
    (void)proto;
    return lfrfid_tag_info.uid;
}

static void fdxa_render_data(void *proto, char *result)
{
    (void)proto;
    uint8_t data[FDX_A_DECODED_SIZE];
    uint8_t parity_sum = 0;
    memcpy(data, lfrfid_tag_info.uid, sizeof(data));
    for(size_t i = 0; i < sizeof(data); i++) {
        parity_sum += bl_test_parity_32(data[i], 8);
        data[i] &= 0x7F;
    }

    sprintf(result, "ID: %010llX\nParity: %c",
            (unsigned long long)bl_get_bits_64(data, 0, FDXA_DECODED_BITS),
            parity_sum == 0 ? '+' : '-');
}

const LFRFIDProtocolBase protocol_fdx_a = {
    .name = "FDX-A",
    .manufacturer = "FECAVA",
    .data_size = FDX_A_DECODED_SIZE,
    .features = LFRFIDFeatureASK,
    .get_data = (lfrfidProtocolGetData)fdxa_get_data,
    .decoder = {
        .begin = (lfrfidProtocolDecoderBegin)fdxa_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)fdxa_execute_impl,
    },
    .encoder = {
        .begin = (lfrfidProtocolEncoderBegin)fdxa_encoder_begin_impl,
        .send = (lfrfidProtocolEncoderSend)fdxa_encoder_send_impl,
    },
    .write = {
        .begin = (lfrfidProtocolWriteBegin)fdxa_write_begin_impl,
        .send = (lfrfidProtocolWriteSend)fdxa_write_send_impl,
    },
    .render_data = (lfrfidProtocolRenderData)fdxa_render_data,
};
