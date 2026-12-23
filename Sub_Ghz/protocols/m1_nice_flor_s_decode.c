/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_nice_flor_s_table_builtin.h"
#include "subghz_nice_variants.h"

uint8_t subghz_decode_nice_flor_s(uint16_t p, uint16_t pulsecount)
{
    const uint8_t *table = nice_flor_s_table_builtin_available()
                               ? nice_flor_s_table_builtin : NULL;
    NiceVariantSignal signal;
    if (!nice_variants_decode(subghz_decenc_ctl.pulse_times, pulsecount,
                              table, &signal))
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = signal.counter;
    subghz_decenc_ctl.n32_key2 = signal.extra;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
    subghz_decenc_ctl.ndecodeddelay = 500;
    subghz_decenc_ctl.ndecodedprotocol = p;
    return 0;
}
