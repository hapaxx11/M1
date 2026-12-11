/* See COPYING.txt for license details. */

/*
 * M1 Sub-GHz decoder for the ProtoPirate "Fiat V2" automotive keyfob protocol.
 *
 * Reference implementations: RocketGod-git/ProtoPirate protocols/fiat_v2.c and
 * KaraZajac/KAT docs/fiat_v2.md. Besides the reference FCA/non-FCA layouts,
 * this handles real FCA button flags and the Maserati HiTag2-frame variant.
 * Complete 14-byte frames are retained in key/key2 and accepted only at a
 * burst boundary so Ford V3 or LDV prefixes cannot steal the frame.
 *
 * M1 Project -- Hapax fork
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "m1_sub_ghz_decenc.h"
#include "subghz_fiat_v2.h"

#define FIAT_V2_TE_SHORT   210u
#define FIAT_V2_TE_LONG    420u
#define FIAT_V2_TE_DELTA   100u
#define FIAT_V2_WIRE_BITS  112u
#define FIAT_V2_WIRE_BYTES 14u
#define FIAT_V2_WIRE_CELLS (FIAT_V2_WIRE_BITS * 2u)
#define FIAT_V2_BOUNDARY_MIN_US 900u

#define FIAT_V2_MARKER0       0x00u
#define FIAT_V2_MARKER1       0x01u
#define FIAT_V2_BTN_SHIFT     6u
#define FIAT_V2_BUTTON_TRUNK  0x1u
#define FIAT_V2_BUTTON_LOCK   0x2u
#define FIAT_V2_BUTTON_UNLOCK 0x3u
#define FIAT_V2_FCA_TYPE_NIB  0xD0u

static bool fiat_v2_button_valid(uint8_t button)
{
    const uint8_t sel = (uint8_t)(button >> FIAT_V2_BTN_SHIFT);
    return sel == FIAT_V2_BUTTON_LOCK || sel == FIAT_V2_BUTTON_UNLOCK ||
           sel == FIAT_V2_BUTTON_TRUNK;
}

static uint8_t fiat_v2_bit(const uint8_t *raw, uint8_t index)
{
    return (raw[index >> 3] >> (7u - (index & 7u))) & 1u;
}

static uint8_t fiat_v2_fca_button(const uint8_t *raw)
{
    static const struct { uint8_t bit, code; } map[] = {
        { 5u, 1u }, { 6u, 2u }, { 7u, 3u }, { 8u, 4u },
        { 9u, 5u }, { 10u, 6u }, { 11u, 7u },
    };
    uint8_t found = 0, code = 0;
    for (uint8_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
    {
        const uint32_t flags = ((uint32_t)(uint8_t)~raw[6] << 8) |
                               (uint8_t)~raw[7];
        if ((flags & 0x1Fu) != 0x04u)
            return 0;
        if (((flags >> map[i].bit) & 1u) != 0)
        {
            found++;
            code = map[i].code;
        }
    }
    return found == 1u ? code : 0;
}

static bool fiat_v2_is_fca(const uint8_t *raw)
{
    return (raw[6] & 0xF0u) == FIAT_V2_FCA_TYPE_NIB || fiat_v2_fca_button(raw) != 0u;
}

static uint8_t fiat_v2_maserati_button(const uint8_t *raw)
{
    static const struct { uint8_t bit, code; } map[] = {
        { 5u, 1u }, { 6u, 2u }, { 7u, 3u }, { 8u, 4u },
        { 9u, 5u }, { 10u, 6u }, { 11u, 7u },
    };
    uint8_t found = 0, code = 0;
    for (uint8_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (fiat_v2_bit(raw, (uint8_t)(48u + map[i].bit - 5u)) != 0)
        {
            found++;
            code = map[i].code;
        }
    return found == 1u ? code : 0;
}

static bool fiat_v2_is_maserati(const uint8_t *raw)
{
    if (fiat_v2_bit(raw, 69) != 1u || fiat_v2_bit(raw, 101) != 1u ||
        fiat_v2_bit(raw, 110) != 1u || fiat_v2_bit(raw, 111) != 0u ||
        fiat_v2_maserati_button(raw) == 0u)
        return false;

    uint8_t check = 0;
    for (uint8_t i = 2; i < 12; i++)
        check ^= raw[i];
    check ^= raw[12] & 0xFCu;
    return check == ((raw[12] & 0xC0u) | (raw[13] & 0x3Fu));
}

static uint32_t fiat_v2_uid(const uint8_t *raw)
{
    return ((uint32_t)raw[2] << 24) | ((uint32_t)raw[3] << 16) |
           ((uint32_t)raw[4] << 8) | raw[5];
}

static uint32_t fiat_v2_hop(const uint8_t *raw)
{
    if (fiat_v2_is_maserati(raw))
        return 0;
    if (fiat_v2_is_fca(raw))
        return ((uint32_t)raw[10] << 24) | ((uint32_t)raw[11] << 16) |
               ((uint32_t)raw[12] << 8) | raw[13];
    return ((uint32_t)raw[9] << 24) | ((uint32_t)raw[10] << 16) |
           ((uint32_t)raw[11] << 8) | raw[12];
}

static uint32_t fiat_v2_counter(const uint8_t *raw)
{
    if (fiat_v2_is_maserati(raw))
    {
        uint32_t counter = 0;
        for (uint8_t bit = 59; bit <= 68; bit++)
            counter = (counter << 1) | fiat_v2_bit(raw, bit);
        return counter;
    }
    if (fiat_v2_is_fca(raw))
    {
        const uint32_t raw_cnt = ((uint32_t)raw[8] << 6) | (uint32_t)(raw[9] >> 2);
        return (~raw_cnt) & 0x3FFFu;
    }
    const uint32_t raw_cnt = ((uint32_t)(raw[7] & 0x3Fu) << 5) |
                             (uint32_t)(raw[8] >> 3);
    return (~raw_cnt) & 0x7FFu;
}

static uint8_t fiat_v2_button(const uint8_t *raw)
{
    if (fiat_v2_is_maserati(raw))
        return fiat_v2_maserati_button(raw);
    if (fiat_v2_fca_button(raw) != 0u)
        return fiat_v2_fca_button(raw);
    return raw[7];
}

bool m1_fiat_v2_parse_frame(const uint8_t raw[FIAT_V2_WIRE_BYTES],
                            uint32_t *uid, uint8_t *button,
                            uint32_t *hop, uint32_t *counter)
{
    if (raw == NULL || raw[0] != FIAT_V2_MARKER0 || raw[1] != FIAT_V2_MARKER1 ||
        !fiat_v2_button_valid(raw[7]))
        return false;
    const uint32_t id = fiat_v2_uid(raw);
    if (id == 0u || id == UINT32_MAX)
        return false;

    if (uid)     *uid     = id;
    if (button)  *button  = fiat_v2_button(raw);
    if (hop)     *hop     = fiat_v2_hop(raw);
    if (counter) *counter = fiat_v2_counter(raw);
    return true;
}

static inline bool fiat_v2_is_short(uint16_t d)
{
    return get_diff(d, FIAT_V2_TE_SHORT) < FIAT_V2_TE_DELTA;
}

static inline bool fiat_v2_is_long(uint16_t d)
{
    return get_diff(d, FIAT_V2_TE_LONG) < FIAT_V2_TE_DELTA;
}

static bool fiat_v2_try_window(const uint8_t *cells, uint16_t cell_count,
                               uint16_t protocol_index, bool invert)
{
    if (cell_count < FIAT_V2_WIRE_CELLS)
        return false;
    const uint8_t *w = &cells[cell_count - FIAT_V2_WIRE_CELLS];
    uint8_t raw[FIAT_V2_WIRE_BYTES] = {0};

    for (uint8_t b = 0; b < FIAT_V2_WIRE_BITS; b++)
    {
        const uint8_t first = w[b * 2u];
        const uint8_t second = w[b * 2u + 1u];
        if (first == second)
            return false;
        bool bit = first != 0u;
        if (invert)
            bit = !bit;
        if (bit)
            raw[b >> 3] |= (uint8_t)(1u << (7u - (b & 7u)));
    }

    uint32_t uid = 0, hop = 0, counter = 0;
    uint8_t button = 0;
    if (!m1_fiat_v2_parse_frame(raw, &uid, &button, &hop, &counter))
        return false;

    uint64_t key = 0, key2 = 0;
    for (uint8_t i = 0; i < 8u; i++)
        key = (key << 8) | raw[i];
    for (uint8_t i = 8u; i < FIAT_V2_WIRE_BYTES; i++)
        key2 = (key2 << 8) | raw[i];

    subghz_decenc_ctl.n64_decodedvalue = key;
    subghz_decenc_ctl.n32_key2 = key2;
    subghz_decenc_ctl.n32_serialnumber = uid;
    subghz_decenc_ctl.n32_rollingcode = counter;
    subghz_decenc_ctl.n8_buttonid = button;
    subghz_decenc_ctl.ndecodedbitlength = FIAT_V2_WIRE_BITS;
    subghz_decenc_ctl.ndecodeddelay = 0;
    subghz_decenc_ctl.ndecodedprotocol = protocol_index;
    return true;
}

static bool fiat_v2_try_decode(const uint8_t *cells, uint16_t cell_count,
                               uint16_t protocol_index)
{
    return fiat_v2_try_window(cells, cell_count, protocol_index, false) ||
           fiat_v2_try_window(cells, cell_count, protocol_index, true);
}

uint8_t subghz_decode_fiat_v2(uint16_t p, uint16_t pulsecount)
{
    uint8_t cells[FIAT_V2_WIRE_CELLS + 1u];
    uint16_t cell_count = 0;

    for (uint16_t i = 0; i < pulsecount; i++)
    {
        const uint16_t d = subghz_decenc_ctl.pulse_times[i];
        const uint8_t level = (uint8_t)((i & 1u) == 0u);
        uint8_t push = 0;
        if (fiat_v2_is_short(d))
            push = 1;
        else if (fiat_v2_is_long(d))
            push = 2;
        else
        {
            if (!level && d >= FIAT_V2_BOUNDARY_MIN_US &&
                cell_count < FIAT_V2_WIRE_CELLS + 1u)
                cells[cell_count++] = 0;
            if (fiat_v2_try_decode(cells, cell_count, p) ||
                (cell_count > FIAT_V2_WIRE_CELLS &&
                 fiat_v2_try_decode(cells, FIAT_V2_WIRE_CELLS, p)))
                return 0;
            cell_count = 0;
            continue;
        }

        for (uint8_t c = 0; c < push; c++)
        {
            if (cell_count < FIAT_V2_WIRE_CELLS + 1u)
                cells[cell_count++] = level;
            else
            {
                memmove(cells, &cells[1], FIAT_V2_WIRE_CELLS);
                cells[FIAT_V2_WIRE_CELLS] = level;
            }
        }
    }

    return (fiat_v2_try_decode(cells, cell_count, p) ||
            (cell_count > FIAT_V2_WIRE_CELLS &&
             fiat_v2_try_decode(cells, FIAT_V2_WIRE_CELLS, p))) ? 0 : 1;
}
