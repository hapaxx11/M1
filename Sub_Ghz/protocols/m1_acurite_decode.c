/* See COPYING.txt for license details. */
#include "m1_sub_ghz_decenc.h"

uint8_t subghz_decode_acurite(uint16_t p, uint16_t pulsecount)
{
    return subghz_decode_acurite_592txr(p, pulsecount);
}
