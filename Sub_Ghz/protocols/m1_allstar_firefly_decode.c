/* See COPYING.txt for license details. */

/*
 * M1 sub-ghz Allstar Firefly 18-bit decoding
 *
 * Independent port of the Momentum Allstar Firefly protocol timing:
 * 600 us short / 4000 us long, 300 us tolerance, 18 symbols.
 */

#include "m1_sub_ghz_decenc.h"

#define ALLSTAR_FIREFLY_TE_DELTA 300

uint8_t subghz_decode_allstar_firefly(uint16_t p, uint16_t pulsecount)
{
    const uint16_t te_short = subghz_protocols_list[p].te_short;
    const uint16_t te_long = subghz_protocols_list[p].te_long;
    const uint16_t max_bits = subghz_protocols_list[p].data_bits;
    uint64_t code = 0;
    uint16_t bits_count = 0;
    uint16_t i = 0;

    while (i + 1 < pulsecount && bits_count < max_bits)
    {
        uint16_t t_hi = subghz_decenc_ctl.pulse_times[i];
        uint16_t t_lo = subghz_decenc_ctl.pulse_times[i + 1];

        if (bits_count == 0 && t_hi > 20000)
        {
            i++;
            continue;
        }
        if (t_lo > 20000)
            break;

        code <<= 1;
        if (get_diff(t_hi, te_long) < ALLSTAR_FIREFLY_TE_DELTA &&
            get_diff(t_lo, te_short) < ALLSTAR_FIREFLY_TE_DELTA)
        {
            code |= 1;
        }
        else if (get_diff(t_hi, te_short) >= ALLSTAR_FIREFLY_TE_DELTA ||
                 get_diff(t_lo, te_long) >= ALLSTAR_FIREFLY_TE_DELTA)
        {
            return 1;
        }

        bits_count++;
        i += 2;
    }

    if (bits_count == max_bits)
    {
        subghz_decenc_ctl.n64_decodedvalue = code;
        subghz_decenc_ctl.ndecodedbitlength = bits_count;
        subghz_decenc_ctl.ndecodeddelay = 0;
        subghz_decenc_ctl.ndecodedprotocol = p;
        return 0;
    }
    return 1;
}
