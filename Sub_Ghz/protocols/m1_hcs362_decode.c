/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_hcs.h"

uint8_t subghz_decode_hcs362(uint16_t p, uint16_t pulsecount)
{
    HcsSignal signal;
    if (!hcs362_decode(subghz_decenc_ctl.pulse_times, pulsecount, &signal))
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    uint16_t counter = 0;
    (void)hcs_identify(signal.data, NULL, 0, &counter);
    subghz_decenc_ctl.n32_rollingcode = counter;
    subghz_decenc_ctl.n32_key2 = signal.extra | ((uint32_t)signal.variant << 5);
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
    subghz_decenc_ctl.ndecodeddelay = 200;
    subghz_decenc_ctl.ndecodedprotocol = p;
    return 0;
}
