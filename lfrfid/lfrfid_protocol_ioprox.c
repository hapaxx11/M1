/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — IoProx (Kantech ioProx/XSF) protocol decoder
 *
 * Ported from Flipper Zero firmware
 * https://github.com/flipperdevices/flipperzero-firmware
 * Original file: lib/lfrfid/protocols/protocol_io_prox_xsf.c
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
#include "lfrfid_protocol_ioprox.h"
#include "lfrfid_bit_lib.h"

#define IOPROX_FRAME_BITS 64
#define IOPROX_GPIO_PIN   2

static uint8_t g_ioprox_encoded[IOPROX_ENCODED_SIZE];
static fsk_symbol_state_t g_ioprox_sym_st;
static fsk_bit_state_t g_ioprox_bit_st;

static void ioprox_push_bit(uint8_t *buf, size_t len, uint8_t bit)
{
    for(size_t i = 0; i < len - 1; i++)
        buf[i] = (uint8_t)((buf[i] << 1) | (buf[i + 1] >> 7));
    buf[len - 1] = (uint8_t)((buf[len - 1] << 1) | (bit & 1));
}

static bool ioprox_fsk_bit_feed(fsk_bit_state_t *st, uint8_t symbol, uint8_t *out_bit)
{
    if(st->count >= sizeof(st->buf)) st->count = 0;
    st->buf[st->count++] = symbol ? 1 : 0;

    uint8_t ones = 0;
    uint8_t zeroes = 0;
    for(uint8_t i = 0; i < st->count; i++) {
        if(st->buf[i]) ones++;
        else zeroes++;
    }

    if(ones >= 6) {
        *out_bit = 1;
        st->count = 0;
        return true;
    }
    if(zeroes >= 8) {
        *out_bit = 0;
        st->count = 0;
        return true;
    }
    return false;
}

static uint8_t ioprox_checksum(const uint8_t *data)
{
    uint8_t checksum = 0;
    for(size_t i = 1; i <= 5; i++) checksum += bl_get_bits(data, 9 * i, 8);
    return 0xFF - checksum;
}

static bool ioprox_can_be_decoded(const uint8_t *data)
{
    if(data[0] != 0x00 || (data[1] >> 6) != 0x01) return false;
    for(size_t bit = 17; bit <= 53; bit += 9) {
        if(!bl_get_bit(data, bit)) return false;
    }
    if(!bl_get_bit(data, 62) || !bl_get_bit(data, 63)) return false;
    return bl_get_bits(data, 54, 8) == ioprox_checksum(data);
}

static void ioprox_decode(const uint8_t *encoded, uint8_t *decoded)
{
    decoded[0] = bl_get_bits(encoded, 18, 8);
    decoded[1] = bl_get_bits(encoded, 27, 8);
    decoded[2] = bl_get_bits(encoded, 36, 8);
    decoded[3] = bl_get_bits(encoded, 45, 8);
}

static void ioprox_begin_impl(void)
{
    memset(g_ioprox_encoded, 0, sizeof(g_ioprox_encoded));
    fsk_symbol_state_init(&g_ioprox_sym_st);
    fsk_bit_state_init(&g_ioprox_bit_st);
}

static bool ioprox_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    for(uint16_t i = 0; i < size; i++) {
        uint8_t symbol;
        if(fsk_symbol_feed(&g_ioprox_sym_st, &evt[i], &symbol)) {
            uint8_t bit;
            if(ioprox_fsk_bit_feed(&g_ioprox_bit_st, symbol, &bit)) {
                ioprox_push_bit(g_ioprox_encoded, IOPROX_ENCODED_SIZE, bit);
                if(ioprox_can_be_decoded(g_ioprox_encoded)) {
                    ioprox_decode(g_ioprox_encoded, lfrfid_tag_info.uid);
                    lfrfid_tag_info.bitrate = 64;
                    return true;
                }
            }
        }
    }
    return false;
}

static void ioprox_encode_frame(const uint8_t *decoded, uint8_t *encoded)
{
    memset(encoded, 0, IOPROX_ENCODED_SIZE);
    bl_set_bit(encoded, 8, false);
    bl_set_bits(encoded, 9, 0xF0, 8);
    bl_set_bit(encoded, 17, true);
    bl_copy_bits(encoded, 18, 8, decoded, 0);
    bl_set_bit(encoded, 26, true);
    bl_copy_bits(encoded, 27, 8, decoded, 8);
    bl_set_bit(encoded, 35, true);
    bl_copy_bits(encoded, 36, 8, decoded, 16);
    bl_set_bit(encoded, 44, true);
    bl_copy_bits(encoded, 45, 8, decoded, 24);
    bl_set_bit(encoded, 53, true);
    bl_set_bits(encoded, 54, ioprox_checksum(encoded), 8);
    bl_set_bit(encoded, 62, true);
    bl_set_bit(encoded, 63, true);
}

static int ioprox_fsk2a_to_wave(const uint8_t *raw, Encoded_Data_t *steps,
                                size_t max_steps, size_t *out_count)
{
    size_t index = 0;
    uint32_t set = 1u << IOPROX_GPIO_PIN;
    uint32_t reset = 1u << (IOPROX_GPIO_PIN + 16);

    for(size_t bit = 0; bit < IOPROX_FRAME_BITS; bit++) {
        bool value = bl_get_bit(raw, bit);
        size_t periods = value ? 6 : 8;
        uint16_t half = value ? 40 : 32;
        uint16_t period = value ? 78 : 62;
        for(size_t cycle = 0; cycle < periods; cycle++) {
            if(index + 2 > max_steps) return -1;
            steps[index].bsrr = set;
            steps[index++].time_us = half;
            steps[index].bsrr = reset;
            steps[index++].time_us = period - half;
        }
    }
    *out_count = index;
    return 0;
}

static bool ioprox_encoder_begin_impl(void *proto)
{
    (void)proto;
    uint8_t frame[IOPROX_ENCODED_SIZE];
    size_t length = 0;
    ioprox_encode_frame(lfrfid_tag_info.uid, frame);
    if(ioprox_fsk2a_to_wave(frame, lfrfid_encoded_data.data,
                            ENCODED_DATA_MAX, &length) != 0) {
        lfrfid_encoded_data.length = 0;
        return false;
    }
    lfrfid_encoded_data.length = (uint16_t)length;
    return true;
}

static void ioprox_encoder_send_impl(void *proto)
{
    (void)proto;
    lfrfid_encoded_data.index = 0;
    lfrfid_emul_hw_init();
}

static void ioprox_write_begin_impl(void *protocol, void *data)
{
    LFRFID_TAG_INFO *tag = (LFRFID_TAG_INFO *)protocol;
    LFRFIDProgram *write = (LFRFIDProgram *)data;
    uint8_t frame[IOPROX_ENCODED_SIZE];
    if(!write || write->type != LFRFIDProgramTypeT5577) return;
    ioprox_encode_frame(tag->uid, frame);
    write->t5577.block_data[0] = T5577_MOD_FSK2a |
                                 T5577_BITRATE_RF_64 | T5577_TRANS_BL_1_2;
    bytes_to_u32_array(BIT_ORDER_MSB_FIRST, frame, &write->t5577.block_data[1], 2);
    write->t5577.max_blocks = 3;
}

static void ioprox_write_send_impl(void *proto)
{
    (void)proto;
    t5577_execute_write(lfrfid_program, 0);
}

static uint8_t *ioprox_get_data(void *proto)
{
    (void)proto;
    return lfrfid_tag_info.uid;
}

static void ioprox_render_data(void *proto, char *result)
{
    (void)proto;
    sprintf(result, "FC: %u  V: %u\nCard: %u",
            lfrfid_tag_info.uid[0], lfrfid_tag_info.uid[1],
            (uint16_t)((lfrfid_tag_info.uid[2] << 8) | lfrfid_tag_info.uid[3]));
}

const LFRFIDProtocolBase protocol_ioprox = {
    .name = "IoProxXSF",
    .manufacturer = "Kantech",
    .data_size = IOPROX_DECODED_SIZE,
    .features = LFRFIDFeatureASK,
    .get_data = (lfrfidProtocolGetData)ioprox_get_data,
    .decoder = {
        .begin = (lfrfidProtocolDecoderBegin)ioprox_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)ioprox_execute_impl,
    },
    .encoder = {
        .begin = (lfrfidProtocolEncoderBegin)ioprox_encoder_begin_impl,
        .send = (lfrfidProtocolEncoderSend)ioprox_encoder_send_impl,
    },
    .write = {
        .begin = (lfrfidProtocolWriteBegin)ioprox_write_begin_impl,
        .send = (lfrfidProtocolWriteSend)ioprox_write_send_impl,
    },
    .render_data = (lfrfidProtocolRenderData)ioprox_render_data,
};
