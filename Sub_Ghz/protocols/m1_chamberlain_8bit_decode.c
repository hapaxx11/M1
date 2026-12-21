/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_chamberlain_code.h"

uint8_t subghz_decode_chamberlain_8bit(uint16_t p, uint16_t pulsecount)
{
    SubGhzChamberlainDecoder decoder;
    SubGhzChamberlainSignal signal;
    subghz_chamberlain_decoder_reset(&decoder);
    if (pulsecount == 0u)
        return 1;
    subghz_chamberlain_decoder_feed(&decoder, false,
                                    39u * subghz_decenc_ctl.pulse_times[0],
                                    &signal);
    for (uint16_t i = 0; i < pulsecount; i++) {
        if (!subghz_chamberlain_decoder_feed(&decoder, (i & 1u) == 0u,
                                             subghz_decenc_ctl.pulse_times[i],
                                             &signal))
            continue;
        if (signal.tristate || signal.bit_count != 8u)
            return 1;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 0;
        subghz_decenc_ctl.ndecodedprotocol = p;
        return 0;
    }
    return 1;
}
