/* See COPYING.txt for license details. */
/* FSK-PCM framing follows the public Bresser 6-in-1 protocol specification. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

extern SubGHz_Weather_Data_t weather_data;

uint8_t subghz_decode_bresser_6in1(uint16_t p, uint16_t pulsecount)
{
    uint8_t msg[18];
    if (subghz_decode_generic_pcm(p, pulsecount, 0xAAAA2DD4ULL, 32,
                                  msg, 144) != 0)
        return 1;

    uint16_t digest = lfsr_digest16(&msg[2], 15, 0x8810, 0x5412);
    if (((uint16_t)(msg[0] << 8) | msg[1]) != digest ||
        (add_bytes(&msg[2], 16) & 0xFF) != 0xFF)
        return 1;

    uint32_t id = ((uint32_t)msg[2] << 24) | ((uint32_t)msg[3] << 16) |
                  ((uint32_t)msg[4] << 8) | msg[5];
    int16_t temp = (int16_t)(((msg[12] >> 4) * 100u) +
                             ((msg[12] & 0x0Fu) * 10u) + (msg[13] >> 4));
    if (msg[13] & 0x08u)
        temp = (int16_t)(temp - 1000);
    if (temp < -500)
        temp = (int16_t)-(((msg[12] >> 4) * 100u) +
                          ((msg[12] & 0x0Fu) * 10u) + (msg[13] >> 4));
    uint8_t humidity = (uint8_t)((msg[14] >> 4) * 10u + (msg[14] & 0x0Fu));

    weather_data.id = id;
    weather_data.channel = msg[6] & 7u;
    weather_data.temp_raw = temp;
    weather_data.humidity = humidity;
    weather_data.battery_low = ((msg[13] >> 1) & 1u) == 0;
    weather_data.valid = 1;

    SubGhzBlockGeneric generic = {0};
    for (uint8_t i = 0; i < 8; i++)
        generic.data = (generic.data << 8) | msg[i];
    generic.data_count_bit = 144;
    generic.serial = id;
    generic.btn = WX_NO_BUTTON;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
