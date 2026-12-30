/* See COPYING.txt for license details. */

#include "nfc_aic.h"

static void nfc_aic_rotate_right(uint8_t data[15])
{
    uint8_t prior = data[14];
    for (uint8_t i = 0; i < 15U; i++) {
        uint8_t current = data[i];
        data[i] = (data[i] >> 5U) | ((prior & 0x1FU) << 3U);
        prior = current;
    }
}

bool nfc_aic_decrypt_spad(const uint8_t encrypted[16], uint8_t decrypted[16],
                          nfc_aic_table_read_t read, void *context)
{
    if (!encrypted || !decrypted || !read) return false;
    for (uint8_t i = 0; i < 16U; i++) {
        if (!read(context, NFC_AIC_SBOX_OFFSET + 8U * 256U + encrypted[i], &decrypted[i]))
            return false;
    }
    uint8_t count = (decrypted[15] >> 4U) + 7U;
    int16_t table = decrypted[15] + 5 * count;
    for (uint8_t iteration = 0; iteration < count; iteration++) {
        table -= 5;
        nfc_aic_rotate_right(decrypted);
        for (uint8_t i = 0; i < 15U; i++) {
            uint32_t offset = NFC_AIC_SBOX_OFFSET +
                              (uint32_t)(table % 8) * 256U + decrypted[i];
            if (!read(context, offset, &decrypted[i])) return false;
        }
    }
    return true;
}

static bool nfc_aic_crc_valid(const uint8_t access_code[20], const uint8_t serial[6])
{
    uint64_t message = 0;
    for (uint8_t i = 0; i < 3U; i++) message = (message << 4U) | access_code[i];
    for (uint8_t i = 0; i < 6U; i++) {
        if (serial[i] > 99U) return false;
        message = (message << 4U) | (serial[i] / 10U);
        message = (message << 4U) | (serial[i] % 10U);
    }
    uint16_t crc = 0xFFFFU;
    for (uint8_t i = 0; i < 60U; i++) {
        crc = (crc >> 1U) ^ (((crc ^ message) & 1U) ? 0x8408U : 0U);
        message >>= 1U;
    }
    uint16_t expected = (uint16_t)access_code[15] * 10000U +
                        (uint16_t)access_code[16] * 1000U +
                        (uint16_t)access_code[17] * 100U +
                        (uint16_t)access_code[18] * 10U + access_code[19];
    return crc == expected;
}

bool nfc_aic_decode_access(const uint8_t access_code[20], uint8_t serial[6],
                           bool *crc_valid, nfc_aic_table_read_t read, void *context)
{
    if (!access_code || !serial || !crc_valid || !read) return false;
    for (uint8_t i = 0; i < 20U; i++) {
        if (access_code[i] > 9U) return false;
    }
    if (access_code[0] != 5U) return false;

    const uint8_t *crc = access_code + 15U;
    uint8_t boxes[6] = {
        (crc[3] + crc[2]) % 10U, crc[2], crc[3], crc[4],
        (crc[4] + crc[0]) % 10U, crc[1],
    };
    for (uint8_t i = 0, j = 3; i < 6U; i++, j += 2U) {
        uint8_t encoded = access_code[j] * 10U + access_code[j + 1U];
        if (!read(context, NFC_AIC_TABLE1_OFFSET + (4U * 10U + boxes[i]) * 100U + encoded,
                  &serial[i]))
            return false;
    }
    uint8_t row = serial[0] / 10U;
    if (row >= 5U) return false;
    uint8_t boxes2[6] = {
        (crc[1] + crc[0]) % 10U, crc[1], crc[2], crc[3], crc[4],
        (crc[4] + crc[1]) % 10U,
    };
    for (uint8_t i = 0; i < 6U; i++) {
        uint32_t offset;
        if (i == 0U) {
            offset = NFC_AIC_TABLE2_OFFSET + boxes2[i] * 10U + (serial[i] & 0x0FU);
        } else {
            offset = NFC_AIC_TABLE1_OFFSET + (row * 10U + boxes2[i]) * 100U + serial[i];
        }
        uint8_t value;
        if (!read(context, offset, &value)) return false;
        serial[i] = i == 0U ? (serial[i] & 0xF0U) | value : value;
    }
    *crc_valid = nfc_aic_crc_valid(access_code, serial);
    return true;
}
