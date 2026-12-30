/* See COPYING.txt for license details. */

/*
 * lfrfid_carrier.c
 *
 * Pure-logic LF-RFID carrier-cycling state machine.  Hardware-independent —
 * see lfrfid_carrier.h for the rationale and the US pet-chip frequency list.
 */

#include "lfrfid_carrier.h"

lfrfid_carrier_t lfrfid_carrier_next(lfrfid_carrier_t current)
{
    switch (current) {
    case LFRFID_CARRIER_ASK:
        return LFRFID_CARRIER_ASK_128;
    case LFRFID_CARRIER_ASK_128:
        return LFRFID_CARRIER_ASK_134;
    case LFRFID_CARRIER_ASK_134:
        return LFRFID_CARRIER_PSK;
    case LFRFID_CARRIER_PSK:
    default:
        return LFRFID_CARRIER_ASK;
    }
}

lfrfid_carrier_t lfrfid_carrier_first_for_mode(lfrfid_read_mode_t mode)
{
    return mode == LFRFID_READ_MODE_PSK_ONLY ? LFRFID_CARRIER_PSK : LFRFID_CARRIER_ASK;
}

lfrfid_carrier_t lfrfid_carrier_next_for_mode(lfrfid_carrier_t current,
                                              lfrfid_read_mode_t mode)
{
    if (mode == LFRFID_READ_MODE_PSK_ONLY) return LFRFID_CARRIER_PSK;
    if (mode == LFRFID_READ_MODE_ASK_125_ONLY) return LFRFID_CARRIER_ASK;
    if (mode == LFRFID_READ_MODE_ASK_ONLY) {
        if (current == LFRFID_CARRIER_ASK) return LFRFID_CARRIER_ASK_128;
        if (current == LFRFID_CARRIER_ASK_128) return LFRFID_CARRIER_ASK_134;
        return LFRFID_CARRIER_ASK;
    }
    return lfrfid_carrier_next(current);
}

void lfrfid_carrier_params(lfrfid_carrier_t carrier, uint32_t *freq, float *duty)
{
    uint32_t f;
    float d;

    switch (carrier) {
    case LFRFID_CARRIER_ASK_128:
        f = LFRFID_CARRIER_ASK_128_FREQ;
        d = LFRFID_CARRIER_ASK_128_DUTY;
        break;
    case LFRFID_CARRIER_ASK_134:
        f = LFRFID_CARRIER_ASK_134_FREQ;
        d = LFRFID_CARRIER_ASK_134_DUTY;
        break;
    case LFRFID_CARRIER_PSK:
        f = LFRFID_CARRIER_PSK_FREQ;
        d = LFRFID_CARRIER_PSK_DUTY;
        break;
    case LFRFID_CARRIER_ASK:
    default:
        f = LFRFID_CARRIER_ASK_FREQ;
        d = LFRFID_CARRIER_ASK_DUTY;
        break;
    }

    if (freq)
        *freq = f;
    if (duty)
        *duty = d;
}

bool lfrfid_carrier_is_psk(lfrfid_carrier_t carrier)
{
    return carrier == LFRFID_CARRIER_PSK;
}
