/* See COPYING.txt for license details. */
/* Ported from Momentum Firmware, lib/subghz/protocols/pocsag.c, GPLv3. */
#include "m1_sub_ghz_decenc.h"
#include "subghz_protocol_registry.h"

#define POCSAG_MIN_SYNC_BITS    24u
#define POCSAG_CW_BITS          32u
#define POCSAG_FRAME_SYNC_CODE  0x7CD215D8UL
#define POCSAG_IDLE_CODE_WORD   0x7A89C197UL

uint8_t subghz_decode_pocsag(uint16_t p, uint16_t pulsecount)
{
    if (pulsecount < 2u)
        return 1;

    uint32_t average = 0;
    uint16_t samples = pulsecount < 8u ? pulsecount : 8u;
    for (uint16_t i = 0; i < samples; i++)
        average += subghz_decenc_ctl.pulse_times[i];
    average /= samples;

    uint16_t te;
    uint16_t tolerance;
    if (DURATION_DIFF(average, 833u) < 100u)
    {
        te = 833;
        tolerance = 100;
    }
    else if (DURATION_DIFF(average, 1950u) < 120u)
    {
        te = 1950;
        tolerance = 120;
    }
    else if (DURATION_DIFF(average, 410u) < 60u)
    {
        te = 410;
        tolerance = 60;
    }
    else
        return 1;

    uint32_t running = 0;
    uint64_t codewords = 0;
    uint16_t codeword_bits = 0;
    uint16_t alternating = 0;
    bool found_preamble = false;
    bool found_sync = false;

    for (uint16_t i = 0; i < pulsecount; i++)
    {
        uint32_t duration = subghz_decenc_ctl.pulse_times[i];
        uint32_t count = (duration + te / 2u) / te;
        if (count == 0u || DURATION_DIFF(duration, count * te) >= tolerance)
            return 1;
        bool bit = (i & 1u) != 0;

        for (uint32_t j = 0; j < count; j++)
        {
            running = (running << 1) | bit;
            if (!found_sync)
            {
                alternating = codeword_bits > 0u && ((running ^ (running >> 1)) & 1u) ?
                                  (uint16_t)(alternating + 1u) : 1u;
                codeword_bits++;
                found_preamble |= alternating >= POCSAG_MIN_SYNC_BITS;
                if (found_preamble && running == POCSAG_FRAME_SYNC_CODE)
                {
                    found_sync = true;
                    codeword_bits = 0;
                    codewords = 0;
                }
                continue;
            }

            codewords = (codewords << 1) | bit;
            codeword_bits++;
            if (codeword_bits == POCSAG_CW_BITS * 2u)
                goto complete;
        }
    }

complete:
    if (!found_sync || codeword_bits < POCSAG_CW_BITS)
        return 1;

    uint32_t first = codeword_bits >= 64u ? (uint32_t)(codewords >> 32) : (uint32_t)codewords;
    if (first == POCSAG_IDLE_CODE_WORD)
    {
        if (codeword_bits < 64u)
            return 1;
        first = (uint32_t)codewords;
        if (first == POCSAG_IDLE_CODE_WORD)
            return 1;
    }

    SubGhzBlockGeneric generic = {0};
    generic.data = codewords;
    generic.data_count_bit = codeword_bits;
    if ((first >> 31) == 0)
    {
        generic.serial = ((first >> 13) << 3);
        generic.btn = (uint8_t)((first >> 11) & 3u);
    }
    subghz_block_generic_commit_to_m1(&generic, p);
    return 0;
}
