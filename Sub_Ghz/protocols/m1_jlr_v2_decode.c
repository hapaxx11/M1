/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_jlr_v2.h"

uint8_t subghz_decode_jlr_v2(uint16_t protocol_index, uint16_t pulse_count)
{
    SubGhzJlrV2Signal signal;
    if (!m1_jlr_v2_decode_pulses(subghz_decenc_ctl.pulse_times, pulse_count,
                                 &signal))
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = signal.counter;
    subghz_decenc_ctl.n32_key2 = signal.key2;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = JLR_V2_FRAME_BITS;
    subghz_decenc_ctl.ndecodeddelay = 0;
    subghz_decenc_ctl.ndecodedprotocol = protocol_index;
    return 0;
}
