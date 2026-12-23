/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_prastel.h"

static PrastelDecoder prastel_decoder;

void subghz_prastel_reset(void)
{
    prastel_decoder_reset(&prastel_decoder);
}

uint8_t subghz_decode_prastel(uint16_t p, uint16_t pulsecount)
{
    for (uint16_t i = 0; i < pulsecount; i++) {
        PrastelSignal signal;
        if (!prastel_feed(&prastel_decoder, (i & 1u) == 0u,
                          subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 42;
        subghz_decenc_ctl.ndecodeddelay = 0;
        subghz_decenc_ctl.ndecodedprotocol = p;
        return 0;
    }
    return 1;
}
