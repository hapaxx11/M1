/* See COPYING.txt for license details. */

/*
 * m1_ford_v3_decode.c
 *
 * M1 Sub-GHz decoder for the ProtoPirate "Ford V3" automotive keyfob protocol.
 *
 * Reference implementations: RocketGod-git/ProtoPirate protocols/ford_v3.c and
 * KaraZajac/KAT docs/ford_v3.md. The US and EU paths have independent gates:
 * US frames carry a 0xFF header and plaintext counter; EU frames use a
 * Manchester preamble and inverted counter. Complete frames are retained in
 * the existing key/key2 fields as raw bytes 0..7 and 8..12 respectively.
 *
 * M1 Project -- Hapax fork
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "m1_sub_ghz_decenc.h"

#define FORD_V3_TE_SHORT  240u
#define FORD_V3_TE_LONG   480u
#define FORD_V3_TE_DELTA  90u
#define FORD_V3_PREAMBLE_PULSES 30u

#define FORD_V3_WIRE_BITS  104u
#define FORD_V3_WIRE_BYTES 13u
#define FORD_V3_WIRE_CELLS (FORD_V3_WIRE_BITS * 2u)
#define FORD_V3_US_CELL_CAP 320u

#define FORD_V3_MARKER      0xFFu
#define FORD_V3_BTN_LOCK    0x01u
#define FORD_V3_BTN_UNLOCK  0x02u
#define FORD_V3_BTN_TRUNK   0x07u
#define FORD_V3_BTN_PANIC   0x06u
#define FORD_V3_VARIANT_EU  0u
#define FORD_V3_VARIANT_US  1u

static bool ford_v3_us_valid(const uint8_t raw[FORD_V3_WIRE_BYTES])
{
    if (raw[0] != FORD_V3_MARKER)
        return false;
    return raw[6] == FORD_V3_BTN_LOCK || raw[6] == FORD_V3_BTN_UNLOCK ||
           raw[6] == FORD_V3_BTN_TRUNK || raw[6] == FORD_V3_BTN_PANIC;
}

bool m1_ford_v3_parse_frame(const uint8_t raw[FORD_V3_WIRE_BYTES],
                            uint8_t *variant, uint32_t *serial,
                            uint8_t *button, uint16_t *counter)
{
    if (raw == NULL)
        return false;

    const uint32_t id = ((uint32_t)raw[1] << 24) | ((uint32_t)raw[2] << 16) |
                        ((uint32_t)raw[3] << 8) | raw[4];
    if (id == 0u || id == UINT32_MAX)
        return false;

    const bool is_us = ford_v3_us_valid(raw);
    if (variant) *variant = is_us ? FORD_V3_VARIANT_US : FORD_V3_VARIANT_EU;
    if (serial)  *serial  = id;

    if (is_us)
    {
        if (button)  *button  = raw[6];
        if (counter) *counter = (uint16_t)(((uint16_t)raw[7] << 8) | raw[8]);
    }
    else
    {
        if (button)
        {
            switch (raw[6])
            {
            case 0xFEu: *button = FORD_V3_BTN_LOCK; break;
            case 0xFDu: *button = FORD_V3_BTN_UNLOCK; break;
            case 0xF8u: *button = FORD_V3_BTN_TRUNK; break;
            case 0xF9u: *button = FORD_V3_BTN_PANIC; break;
            default:    *button = (raw[6] & 1u) ? FORD_V3_BTN_UNLOCK : FORD_V3_BTN_LOCK; break;
            }
        }
        if (counter)
            *counter = (uint16_t)(((uint16_t)(uint8_t)~raw[7] << 8) |
                                  (uint8_t)~raw[8]);
    }
    return true;
}

static inline bool ford_v3_is_short(uint16_t d)
{
    return get_diff(d, FORD_V3_TE_SHORT) < FORD_V3_TE_DELTA;
}

static inline bool ford_v3_is_long(uint16_t d)
{
    return get_diff(d, FORD_V3_TE_LONG) < FORD_V3_TE_DELTA;
}

static bool ford_v3_cells_to_raw(const uint8_t *cells, uint16_t count,
                                 bool invert, uint8_t raw[FORD_V3_WIRE_BYTES])
{
    if (count < FORD_V3_WIRE_CELLS)
        return false;

    memset(raw, 0, FORD_V3_WIRE_BYTES);
    for (uint8_t b = 0; b < FORD_V3_WIRE_BITS; b++)
    {
        const uint8_t first = cells[b * 2u];
        const uint8_t second = cells[b * 2u + 1u];
        if (first == second)
            return false;
        bool bit = first != 0u;
        if (invert)
            bit = !bit;
        if (bit)
            raw[b >> 3] |= (uint8_t)(1u << (7u - (b & 7u)));
    }
    return true;
}

static bool ford_v3_eu_is_revers_rb2(const uint8_t raw[FORD_V3_WIRE_BYTES])
{
    for (uint8_t bit = 0; bit < 40u; bit++)
    {
        const uint8_t a = (raw[bit >> 3] >> (7u - (bit & 7u))) & 1u;
        const uint8_t b = (raw[(bit + 64u) >> 3] >> (7u - ((bit + 64u) & 7u))) & 1u;
        if (a != b)
            return false;
    }
    for (uint8_t bit = 0; bit < 32u; bit++)
    {
        if (((raw[bit >> 3] >> (7u - (bit & 7u))) & 1u) == 0u)
            return false;
    }
    for (uint8_t bit = 54u; bit < 64u; bit++)
    {
        const uint8_t expected = (uint8_t)((0x200u >> (63u - bit)) & 1u);
        if (((raw[bit >> 3] >> (7u - (bit & 7u))) & 1u) != expected)
            return false;
    }
    return true;
}

static void ford_v3_commit(const uint8_t raw[FORD_V3_WIRE_BYTES], uint16_t protocol_index,
                           uint8_t expected_variant)
{
    uint32_t serial = 0;
    uint16_t counter = 0;
    uint8_t button = 0, variant = 0;
    if (!m1_ford_v3_parse_frame(raw, &variant, &serial, &button, &counter) ||
        (expected_variant != 0xFFu && variant != expected_variant))
        return;

    uint64_t key = 0, key2 = 0;
    for (uint8_t i = 0; i < 8u; i++)
        key = (key << 8) | raw[i];
    for (uint8_t i = 8u; i < FORD_V3_WIRE_BYTES; i++)
        key2 = (key2 << 8) | raw[i];

    subghz_decenc_ctl.n64_decodedvalue = key;
    subghz_decenc_ctl.n32_key2 = key2;
    subghz_decenc_ctl.n32_serialnumber = serial;
    subghz_decenc_ctl.n32_rollingcode = counter;
    subghz_decenc_ctl.n8_buttonid = button;
    subghz_decenc_ctl.ndecodedbitlength = FORD_V3_WIRE_BITS;
    subghz_decenc_ctl.ndecodeddelay = 0;
    subghz_decenc_ctl.ndecodedprotocol = protocol_index;
}

/* 1 = decoded US, 0 = no US signature, -1 = US with trailing data. */
static int ford_v3_try_us(const uint8_t *cells, uint16_t count, uint16_t protocol_index)
{
    if (count < FORD_V3_WIRE_CELLS)
        return 0;

    for (uint8_t phase = 0; phase < 65u && phase + FORD_V3_WIRE_CELLS <= count; phase++)
    {
        for (uint8_t invert = 0; invert < 2u; invert++)
        {
            uint8_t raw[FORD_V3_WIRE_BYTES];
            if (!ford_v3_cells_to_raw(cells + phase, FORD_V3_WIRE_CELLS,
                                      invert != 0u, raw) || !ford_v3_us_valid(raw))
                continue;
            if (count > phase + FORD_V3_WIRE_CELLS + 1u)
                return -1;

            ford_v3_commit(raw, protocol_index, FORD_V3_VARIANT_US);
            return subghz_decenc_ctl.ndecodedprotocol == protocol_index ? 1 : 0;
        }
    }
    return 0;
}

static bool ford_v3_try_eu(const uint8_t *cells, uint16_t count, uint16_t protocol_index)
{
    if (count < FORD_V3_WIRE_CELLS)
        return false;

    const uint8_t *window = cells + count - FORD_V3_WIRE_CELLS;
    for (uint8_t invert = 0; invert < 2u; invert++)
    {
        uint8_t raw[FORD_V3_WIRE_BYTES];
        if (!ford_v3_cells_to_raw(window, FORD_V3_WIRE_CELLS,
                                  invert != 0u, raw) || raw[0] != FORD_V3_MARKER ||
            ford_v3_us_valid(raw) || ford_v3_eu_is_revers_rb2(raw))
            continue;

        ford_v3_commit(raw, protocol_index, FORD_V3_VARIANT_EU);
        return subghz_decenc_ctl.ndecodedprotocol == protocol_index;
    }
    return false;
}

uint8_t subghz_decode_ford_v3(uint16_t p, uint16_t pulsecount)
{
    uint8_t us_cells[FORD_V3_US_CELL_CAP];
    uint16_t us_count = 0;
    uint8_t eu_cells[FORD_V3_WIRE_CELLS];
    uint16_t eu_count = 0;
    uint8_t preamble_count = 0;
    bool eu_started = false;

    for (uint16_t i = 0; i <= pulsecount; i++)
    {
        uint8_t push = 0;
        uint8_t level = 0;
        if (i < pulsecount)
        {
            const uint16_t d = subghz_decenc_ctl.pulse_times[i];
            level = (uint8_t)((i & 1u) == 0u);
            if (ford_v3_is_short(d))
                push = 1;
            else if (ford_v3_is_long(d))
                push = 2;
        }

        if (push == 0)
        {
            const int us_result = ford_v3_try_us(us_cells, us_count, p);
            if (us_result > 0 || (us_result == 0 && eu_started &&
                                  ford_v3_try_eu(eu_cells, eu_count, p)))
                return 0;
            us_count = 0;
            eu_count = 0;
            preamble_count = 0;
            eu_started = false;
            continue;
        }

        for (uint8_t c = 0; c < push; c++)
        {
            if (us_count < FORD_V3_US_CELL_CAP)
                us_cells[us_count++] = level;

            if (!eu_started)
            {
                if (preamble_count < FORD_V3_PREAMBLE_PULSES)
                    preamble_count++;
                if (preamble_count >= FORD_V3_PREAMBLE_PULSES && push == 2)
                {
                    eu_started = true;
                    eu_count = 0;
                }
                else
                {
                    continue;
                }
            }

            if (eu_count < FORD_V3_WIRE_CELLS)
                eu_cells[eu_count++] = level;
            else
            {
                memmove(eu_cells, &eu_cells[1], FORD_V3_WIRE_CELLS - 1u);
                eu_cells[FORD_V3_WIRE_CELLS - 1u] = level;
            }
        }
    }

    return 1;
}
