/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_belkorn.h"

static BelKornDecoder belkorn_decoder;

void subghz_belkorn_reset(void)
{
    belkorn_decoder_reset(&belkorn_decoder);
}

uint8_t subghz_decode_belkorn(uint16_t p, uint16_t pulsecount)
{
    for (uint16_t i = 0; i < pulsecount; i++) {
        BelKornSignal signal;
        if (!belkorn_feed(&belkorn_decoder, (i & 1u) == 0u,
                          subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n32_key2 = signal.data2;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 118;
        subghz_decenc_ctl.ndecodeddelay = 0;
        subghz_decenc_ctl.ndecodedprotocol = p;
        return 0;
    }
    return 1;
}
