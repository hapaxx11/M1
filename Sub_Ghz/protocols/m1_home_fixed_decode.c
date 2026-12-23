/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_home_fixed.h"

static HomeFixedDecoder doorbell_decoder;
static HomeFixedDecoder keyfinder2_decoder;
static HomeFixedDecoder ht680_decoder;

void subghz_home_fixed_reset(void)
{
    home_fixed_decoder_reset(&doorbell_decoder);
    home_fixed_decoder_reset(&keyfinder2_decoder);
    home_fixed_decoder_reset(&ht680_decoder);
}

static uint8_t home_fixed_decode(HomeFixedDecoder *decoder,
                                 HomeFixedProtocol protocol,
                                 uint16_t protocol_index, uint16_t pulse_count)
{
    for (uint16_t i = 0; i < pulse_count; i++) {
        HomeFixedSignal signal;
        if (!home_fixed_feed(decoder, protocol, (i & 1u) == 0u,
                             subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = signal.te;
        subghz_decenc_ctl.ndecodedprotocol = protocol_index;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_doorbell32(uint16_t p, uint16_t pulsecount)
{
    return home_fixed_decode(&doorbell_decoder, HomeFixedDoorbell32, p, pulsecount);
}

uint8_t subghz_decode_keyfinder2(uint16_t p, uint16_t pulsecount)
{
    return home_fixed_decode(&keyfinder2_decoder, HomeFixedKeyFinder2, p, pulsecount);
}

uint8_t subghz_decode_ht680(uint16_t p, uint16_t pulsecount)
{
    return home_fixed_decode(&ht680_decoder, HomeFixedHt680, p, pulsecount);
}
