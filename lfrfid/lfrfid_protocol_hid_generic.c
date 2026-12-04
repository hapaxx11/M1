/* See COPYING.txt for license details. */

/*
 * LF RFID (125 kHz) — HID Generic (any HID Prox format)
 *
 * Ported from Flipper Zero firmware
 * https://github.com/flipperdevices/flipperzero-firmware
 * Original file: lib/lfrfid/protocols/protocol_hid_generic.c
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
#include "lfrfid_protocol_h10301.h"
#include "lfrfid_protocol_hid_generic.h"

#define HID_GEN_FRAME_BITS       96
#define HID_GEN_DECODED_BITS     44
#define HID_EMUL_HALF_ONE_US     40
#define HID_EMUL_HALF_ZERO_US    32
#define HID_EMUL_PERIOD_ONE_US   78
#define HID_EMUL_PERIOD_ZERO_US  62
#define HID_EMUL_GPIO_PIN        2

static uint8_t g_hid_encoded[HID_GENERIC_ENCODED_SIZE];
static fsk_symbol_state_t g_hid_sym_st;
static fsk_bit_state_t g_hid_bit_st;

static void hid_push_bit(uint8_t *buf, size_t buf_size, uint8_t bit)
{
    for(size_t i = 0; i < buf_size - 1; i++)
        buf[i] = (uint8_t)((buf[i] << 1) | (buf[i + 1] >> 7));
    buf[buf_size - 1] = (uint8_t)((buf[buf_size - 1] << 1) | (bit & 1));
}

static bool hid_can_be_decoded(const uint8_t *data)
{
    if(data[0] != HID_GENERIC_PREAMBLE ||
       data[HID_GENERIC_ENCODED_SIZE - 1] != HID_GENERIC_PREAMBLE) {
        return false;
    }

    for(size_t i = 1; i <= HID_GENERIC_DATA_BYTES; i++) {
        for(size_t n = 0; n < 4; n++) {
            uint8_t pair = (data[i] >> (n * 2)) & 0x03;
            if(pair == 0x03 || pair == 0x00) return false;
        }
    }
    return true;
}

static void hid_manchester_decode(const uint8_t *encoded, uint8_t *decoded)
{
    memset(decoded, 0, HID_GENERIC_DECODED_SIZE);
    size_t out_bit = 0;
    for(size_t i = 1; i <= HID_GENERIC_DATA_BYTES; i++) {
        for(int n = 3; n >= 0; n--) {
            uint8_t pair = (encoded[i] >> (n * 2)) & 0x03;
            if(pair == 0x02) {
                decoded[out_bit / 8] |= (uint8_t)(1 << (7 - (out_bit % 8)));
            }
            out_bit++;
        }
    }
}

static void hid_manchester_encode(const uint8_t *decoded, uint8_t *encoded)
{
    size_t in_bit = 0;
    for(size_t i = 0; i < HID_GENERIC_DATA_BYTES; i++) {
        uint8_t value = 0;
        for(int n = 3; n >= 0; n--) {
            uint8_t bit = (decoded[in_bit / 8] >> (7 - (in_bit % 8))) & 1;
            value |= (uint8_t)((bit ? 0x02 : 0x01) << (n * 2));
            in_bit++;
        }
        encoded[i] = value;
    }
}

static uint8_t hid_decode_protocol_size(const uint8_t *decoded)
{
    for(size_t bit = 0; bit < 6; bit++) {
        if(decoded[bit / 8] & (1 << (7 - (bit % 8))))
            return (uint8_t)(HID_GEN_DECODED_BITS - bit - 1);
    }

    if(!(decoded[0] & 0x02)) return 37;

    size_t bit_index = 7;
    uint8_t size = 36;
    while(bit_index < HID_GEN_DECODED_BITS && size >= 26) {
        if(decoded[bit_index / 8] & (1 << (7 - (bit_index % 8)))) return size;
        size--;
        bit_index++;
    }
    return 0;
}

static void hid_generic_decoder_begin_impl(void)
{
    memset(g_hid_encoded, 0, sizeof(g_hid_encoded));
    memset(lfrfid_tag_info.uid, 0, HID_GENERIC_DECODED_SIZE);
    fsk_symbol_state_init(&g_hid_sym_st);
    fsk_bit_state_init(&g_hid_bit_st);
}

static bool hid_generic_decoder_execute_impl(void *proto, uint16_t size)
{
    lfrfid_evt_t *evt = (lfrfid_evt_t *)proto;

    for(uint16_t i = 0; i < size; i++) {
        uint8_t symbol;
        if(fsk_symbol_feed(&g_hid_sym_st, &evt[i], &symbol)) {
            uint8_t bit;
            if(fsk_bit_feed(&g_hid_bit_st, symbol, &bit)) {
                hid_push_bit(g_hid_encoded, HID_GENERIC_ENCODED_SIZE, bit);

                if (hid_can_be_decoded(g_hid_encoded))
                {
                    hid_manchester_decode(g_hid_encoded, lfrfid_tag_info.uid);

                    return true;
                }
            }
        }
    }
    return false;
}

static int hid_fsk2a_to_wave(const uint8_t *raw_data, int total_bits,
                             uint8_t gpio_pin, Encoded_Data_t *steps,
                             size_t max_steps, size_t *out_step_count)
{
    size_t index = 0;
    uint32_t bsrr_set = 1u << gpio_pin;
    uint32_t bsrr_reset = 1u << (gpio_pin + 16);

    for(int bit = 0; bit < total_bits; bit++) {
        uint8_t value = (raw_data[bit >> 3] >> (7 - (bit & 7))) & 1;
        uint16_t half_us = value ? HID_EMUL_HALF_ONE_US : HID_EMUL_HALF_ZERO_US;
        uint16_t period_us = value ? HID_EMUL_PERIOD_ONE_US : HID_EMUL_PERIOD_ZERO_US;
        int repeat = value ? 5 : 6;

        for(int i = 0; i < repeat; i++) {
            if(index + 2 > max_steps) goto overflow;
            steps[index].bsrr = bsrr_set;
            steps[index++].time_us = half_us;
            steps[index].bsrr = bsrr_reset;
            steps[index++].time_us = period_us - half_us;
        }
    }

    *out_step_count = index;
    return 0;

overflow:
    *out_step_count = index;
    return -1;
}

static void hid_encode_frame(const uint8_t *data, uint8_t *frame)
{
    memset(frame, 0, HID_GENERIC_ENCODED_SIZE);
    frame[0] = HID_GENERIC_PREAMBLE;
    hid_manchester_encode(data, &frame[1]);
}

static bool hid_generic_encoder_begin_impl(void *proto)
{
    (void)proto;
    uint8_t frame[HID_GENERIC_ENCODED_SIZE];
    size_t length = 0;

    hid_encode_frame(lfrfid_tag_info.uid, frame);
    if(hid_fsk2a_to_wave(frame, HID_GEN_FRAME_BITS, HID_EMUL_GPIO_PIN,
                         lfrfid_encoded_data.data, ENCODED_DATA_MAX, &length) != 0) {
        lfrfid_encoded_data.length = 0;
        return false;
    }
    lfrfid_encoded_data.length = (uint16_t)length;
    return true;
}

static void hid_generic_encoder_send_impl(void *proto)
{
    (void)proto;
    lfrfid_encoded_data.index = 0;
    lfrfid_emul_hw_init();
}

static void hid_generic_write_begin_impl(void *protocol, void *data)
{
    LFRFID_TAG_INFO *tag = (LFRFID_TAG_INFO *)protocol;
    LFRFIDProgram *write = (LFRFIDProgram *)data;
    uint8_t frame[HID_GENERIC_ENCODED_SIZE];

    if(!write || write->type != LFRFIDProgramTypeT5577) return;
    hid_encode_frame(tag->uid, frame);
    write->t5577.block_data[0] = T5577_MOD_FSK2a |
                                 T5577_BITRATE_RF_50 | T5577_TRANS_BL_1_3;
    bytes_to_u32_array(BIT_ORDER_MSB_FIRST, frame, &write->t5577.block_data[1], 3);
    write->t5577.max_blocks = 4;
}

static void hid_generic_write_send_impl(void *proto)
{
    (void)proto;
    t5577_execute_write(lfrfid_program, 0);
}

static uint8_t *hid_generic_get_data(void *proto)
{
    (void)proto;
    return lfrfid_tag_info.uid;
}

static void hid_generic_render_data(void *proto, char *result)
{
    (void)proto;
    uint8_t prot_size = hid_decode_protocol_size(lfrfid_tag_info.uid);
    if(prot_size == 0) {
        sprintf(result, "Hex: %02X%02X%02X%02X%02X%X",
                lfrfid_tag_info.uid[0], lfrfid_tag_info.uid[1],
                lfrfid_tag_info.uid[2], lfrfid_tag_info.uid[3],
                lfrfid_tag_info.uid[4], lfrfid_tag_info.uid[5] >> 4);
    } else {
        sprintf(result, "%u-bit HID Proximity\nHex: %02X%02X%02X%02X%02X%X",
                prot_size, lfrfid_tag_info.uid[0], lfrfid_tag_info.uid[1],
                lfrfid_tag_info.uid[2], lfrfid_tag_info.uid[3],
                lfrfid_tag_info.uid[4], lfrfid_tag_info.uid[5] >> 4);
    }
}

const LFRFIDProtocolBase protocol_hid_generic = {
    .name = "HIDProx",
    .manufacturer = "HID",
    .data_size = HID_GENERIC_DECODED_SIZE,
    .features = LFRFIDFeatureASK,
    .get_data = (lfrfidProtocolGetData)hid_generic_get_data,
    .decoder = {
        .begin = (lfrfidProtocolDecoderBegin)hid_generic_decoder_begin_impl,
        .execute = (lfrfidProtocolDecoderExecute)hid_generic_decoder_execute_impl,
    },
    .encoder = {
        .begin = (lfrfidProtocolEncoderBegin)hid_generic_encoder_begin_impl,
        .send = (lfrfidProtocolEncoderSend)hid_generic_encoder_send_impl,
    },
    .write = {
        .begin = (lfrfidProtocolWriteBegin)hid_generic_write_begin_impl,
        .send = (lfrfidProtocolWriteSend)hid_generic_write_send_impl,
    },
    .render_data = (lfrfidProtocolRenderData)hid_generic_render_data,
};
