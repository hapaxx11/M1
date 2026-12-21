/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_ppa.h"

static SubGhzPpaDecoder ppa_decoder;

void subghz_ppa_reset(void)
{
    subghz_ppa_decoder_reset(&ppa_decoder);
}

uint8_t subghz_decode_ppa(uint16_t protocol_index, uint16_t pulse_count)
{
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzPpaSignal signal;
        if (!subghz_ppa_decoder_feed(&ppa_decoder, (i & 1u) == 0u,
                                     subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 0;
        subghz_decenc_ctl.ndecodedprotocol = protocol_index;
        return 0;
    }
    return 1;
}
