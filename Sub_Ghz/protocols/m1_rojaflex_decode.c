/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_rojaflex.h"

uint8_t subghz_decode_rojaflex(uint16_t p, uint16_t pulsecount)
{
    RojaFlexSignal signal;
    if (!rojaflex_decode_pcm(subghz_decenc_ctl.pulse_times, pulsecount, &signal))
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = 0;
    subghz_decenc_ctl.n32_key2 = signal.extra;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
    subghz_decenc_ctl.ndecodeddelay = 100;
    subghz_decenc_ctl.ndecodedprotocol = p;
    return 0;
}
