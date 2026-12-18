/* See COPYING.txt for license details. */
/* FSK-PCM framing follows the public Bresser 5-in-1 protocol specification. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"
#include "subghz_weather_parse.h"

extern SubGHz_Weather_Data_t weather_data;

uint8_t subghz_decode_bresser_5in1(uint16_t p, uint16_t pulsecount)
{
    uint8_t msg[26];
    if (subghz_decode_generic_pcm(p, pulsecount, 0xAAAAAA2DD4ULL, 40,
                                  msg, 208) != 0)
        return 1;

    for (uint8_t i = 0; i < 13; i++)
    {
        if ((msg[i] ^ msg[i + 13]) != 0xFFu)
            return 1;
    }

    int16_t temp = (int16_t)((msg[20] & 0x0Fu) + ((msg[20] >> 4) * 10u) +
                             ((msg[21] & 0x0Fu) * 100u));
    if (msg[25] & 0x0Fu)
        temp = -temp;
    uint8_t humidity = (uint8_t)((msg[22] & 0x0Fu) + ((msg[22] >> 4) * 10u));

    weather_data.id = msg[14];
    weather_data.channel = WX_NO_CHANNEL;
    weather_data.temp_raw = temp;
    weather_data.humidity = humidity;
    weather_data.battery_low = (msg[25] & 0x80u) != 0;
    weather_data.valid = 1;

    SubGhzBlockGeneric generic = {0};
    for (uint8_t i = 0; i < 8; i++)
        generic.data = (generic.data << 8) | msg[i];
    generic.data_count_bit = 208;
    generic.serial = msg[14];
    generic.btn = WX_NO_BUTTON;
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
