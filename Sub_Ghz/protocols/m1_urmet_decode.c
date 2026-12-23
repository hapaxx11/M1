/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_urmet.h"
#include <string.h>

static UrmetDecoder urmet_decoder;

void subghz_urmet_reset(void)
{
    urmet_decoder_reset(&urmet_decoder);
}

uint8_t subghz_decode_urmet(uint16_t p, uint16_t pulsecount)
{
    for (uint16_t i = 0; i < pulsecount; i++) {
        UrmetSignal signal;
        if (!urmet_feed(&urmet_decoder, (i & 1u) == 0u,
                        subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.key;
        memcpy(subghz_decenc_ctl.capture_frame, signal.raw, signal.byte_count);
        subghz_decenc_ctl.capture_frame_len = signal.byte_count;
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
