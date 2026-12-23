/* See COPYING.txt for license details. */

/*
 * Scher-Khan Magic Code / Magicar PRO decoder.
 * Derived from ProtoPirate and Flipper-ARF scher_khan.c. This is distinct from
 * the existing 64-bit Magicar/Logicar OOK decoders.
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "m1_sub_ghz_decenc.h"
#include "subghz_scher_khan.h"
#include "subghz_compustar_1wg3r.h"

#define SK_TE_SHORT 750u
#define SK_TE_LONG 1100u
#define SK_TE_DELTA 160u
#define SK_MIN_BITS 35u

typedef enum {
    SkReset = 0,
    SkPreamble,
    SkData,
    SkCheckDuration,
} SkStep;

static bool sk_duration_is_short(uint16_t duration)
{
    return get_diff(duration, SK_TE_SHORT) < SK_TE_DELTA;
}

static bool sk_duration_is_long(uint16_t duration)
{
    return get_diff(duration, SK_TE_LONG) < SK_TE_DELTA;
}

static bool sk_duration_is_header(uint16_t duration)
{
    return get_diff(duration, SK_TE_SHORT * 2u) < SK_TE_DELTA;
}

static void sk_commit(uint64_t data, uint16_t bit_count, uint16_t protocol)
{
    uint32_t serial = 0, counter = 0;
    uint8_t button = 0;
    if (bit_count == 51u)
    {
        serial = ((data >> 24) & 0xFFFFFF0) | ((data >> 20) & 0x0F);
        button = (data >> 24) & 0x0F;
        counter = data & 0xFFFF;
    }
    else if (bit_count == 57u)
    {
        uint16_t pro_counter = 0;
        (void)subghz_scher_khan_pro_decode(data, &serial, &button, &pro_counter, NULL);
        counter = pro_counter;
    }

    subghz_decenc_ctl.n64_decodedvalue = data;
    subghz_decenc_ctl.n32_serialnumber = serial;
    subghz_decenc_ctl.n32_rollingcode = counter;
    subghz_decenc_ctl.n8_buttonid = button;
    subghz_decenc_ctl.n32_key2 =
        ((uint64_t)subghz_scher_khan_variant_from_bits(bit_count) << 16);
    subghz_decenc_ctl.ndecodedbitlength = bit_count;
    subghz_decenc_ctl.ndecodeddelay = 0;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
}

uint8_t subghz_decode_scher_khan_magic_code(uint16_t p, uint16_t pulsecount)
{
    SkStep step = SkReset;
    uint16_t header_count = 0;
    uint16_t te_last = 0;
    uint64_t data = 0;
    uint16_t bit_count = 0;

    for (uint16_t i = 0; i < pulsecount; i++)
    {
        const uint16_t duration = subghz_decenc_ctl.pulse_times[i];
        const bool level = (i & 1u) == 0u;

        switch (step)
        {
        case SkReset:
            if (level && sk_duration_is_header(duration))
            {
                step = SkPreamble;
                header_count = 0;
                te_last = duration;
            }
            break;

        case SkPreamble:
            if (level)
            {
                if (sk_duration_is_header(duration) || sk_duration_is_short(duration))
                    te_last = duration;
                else
                    step = SkReset;
            }
            else if (sk_duration_is_header(duration) || sk_duration_is_short(duration))
            {
                if (sk_duration_is_header(te_last))
                {
                    if (header_count < 0xFFFF)
                        header_count++;
                }
                else if (sk_duration_is_short(te_last) && header_count >= 2u)
                {
                    step = SkData;
                    data = 0;
                    bit_count = 1;
                }
                else
                {
                    step = SkReset;
                }
                te_last = duration;
            }
            else
            {
                step = SkReset;
            }
            break;

        case SkData:
            if (!level)
            {
                step = SkReset;
                break;
            }
            if (duration >= SK_TE_DELTA * 2u + SK_TE_LONG)
            {
                const bool compustar = bit_count == 35u &&
                    subghz_compustar_is_valid_frame(
                        ~data & ((1ULL << 35) - 1u));
                if (!compustar && bit_count >= SK_MIN_BITS && bit_count <= 82u &&
                    (bit_count != 57u || subghz_scher_khan_pro_decode(
                        data, NULL, NULL, NULL, NULL)))
                {
                    sk_commit(data, bit_count, p);
                    return 0;
                }
                step = SkReset;
            }
            else
            {
                te_last = duration;
                step = SkCheckDuration;
            }
            break;

        case SkCheckDuration:
            if (level)
            {
                step = SkReset;
                break;
            }
            if (sk_duration_is_short(te_last) && sk_duration_is_short(duration))
            {
                if (bit_count < 64u)
                    data <<= 1;
                bit_count++;
                step = SkData;
            }
            else if (sk_duration_is_long(te_last) && sk_duration_is_long(duration))
            {
                if (bit_count < 64u)
                    data = (data << 1) | 1u;
                bit_count++;
                step = SkData;
            }
            else
            {
                step = SkReset;
            }
            break;
        }
        if (step == SkReset && bit_count != 0)
        {
            data = 0;
            bit_count = 0;
            header_count = 0;
        }
    }
    return 1;
}
