/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_edge_s508.h"

static EdgeDecoder edge_decoder;
static S508Decoder s508_decoder;

void subghz_edge_s508_reset(void)
{
    edge_decoder_reset(&edge_decoder);
    s508_decoder_reset(&s508_decoder);
}

static void edge_s508_commit(uint16_t protocol, const EdgeS508Signal *signal)
{
    subghz_decenc_ctl.n64_decodedvalue = signal->data;
    subghz_decenc_ctl.n32_serialnumber = signal->serial;
    subghz_decenc_ctl.n32_rollingcode = 0;
    subghz_decenc_ctl.n32_key2 = signal->key2;
    subghz_decenc_ctl.n8_buttonid = signal->button;
    subghz_decenc_ctl.ndecodedbitlength = signal->bit_count;
    subghz_decenc_ctl.ndecodeddelay = 0;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
}

uint8_t subghz_decode_telcoma_edge(uint16_t p, uint16_t pulsecount)
{
    for (uint16_t i = 0; i < pulsecount; i++) {
        EdgeS508Signal signal;
        if (edge_feed(&edge_decoder, (i & 1u) == 0u,
                      subghz_decenc_ctl.pulse_times[i], &signal)) {
            edge_s508_commit(p, &signal);
            return 0;
        }
    }
    return 1;
}

uint8_t subghz_decode_cardin_s508(uint16_t p, uint16_t pulsecount)
{
    for (uint16_t i = 0; i < pulsecount; i++) {
        EdgeS508Signal signal;
        if (s508_feed(&s508_decoder, (i & 1u) == 0u,
                      subghz_decenc_ctl.pulse_times[i], &signal)) {
            edge_s508_commit(p, &signal);
            return 0;
        }
    }
    return 1;
}
