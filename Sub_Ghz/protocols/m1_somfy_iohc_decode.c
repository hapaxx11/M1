/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_somfy_iohc.h"
#include <string.h>

uint8_t subghz_decode_somfy_iohc(uint16_t p, uint16_t pulsecount)
{
    SomfyIohcSignal signal;
    if (!somfy_iohc_decode_pcm(subghz_decenc_ctl.pulse_times, pulsecount, &signal))
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = signal.counter;
    subghz_decenc_ctl.n32_key2 = signal.extra;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
    subghz_decenc_ctl.ndecodeddelay = 26;
    subghz_decenc_ctl.ndecodedprotocol = p;
    memcpy(subghz_decenc_ctl.capture_frame, signal.raw, signal.bit_count / 8u);
    subghz_decenc_ctl.capture_frame_len = signal.bit_count / 8u;
    return 0;
}
