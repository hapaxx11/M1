/* See COPYING.txt for license details. */

/*
 * subghz_manchester_decoder.h
 *
 * Flipper-compatible Manchester decoder state machine.
 *
 * Mirrors Flipper's lib/toolbox/manchester_decoder.{h,c} — provides a
 * compact, table-driven Manchester decoder that multiple Sub-GHz protocols
 * use (Marantec, Somfy Telis, Somfy Keytis, FAAC SLH, Revers RB2, etc.).
 *
 * The decoder is fed (short/long) × (high/low) events and produces decoded
 * bits.  Each call to manchester_advance() consumes one event and optionally
 * outputs one bit.
 *
 * Ported from Flipper Zero firmware:
 *   https://github.com/flipperdevices/flipperzero-firmware
 *   Original file: lib/toolbox/manchester_decoder.{h,c}
 *   Copyright (C) Flipper Devices Inc. — Licensed under GPLv3
 *
 * M1 Project — Hapax fork
 */

#ifndef SUBGHZ_MANCHESTER_DECODER_H
#define SUBGHZ_MANCHESTER_DECODER_H

#include <stdbool.h>
#include <stdint.h>

/*============================================================================*/
/* Manchester event / state enums — identical to Flipper                       */
/*============================================================================*/

typedef enum {
    ManchesterEventShortLow  = 0,
    ManchesterEventShortHigh = 2,
    ManchesterEventLongLow   = 4,
    ManchesterEventLongHigh  = 6,
    ManchesterEventReset     = 8,
} ManchesterEvent;

typedef enum {
    ManchesterStateStart1 = 0,
    ManchesterStateMid1   = 1,
    ManchesterStateMid0   = 2,
    ManchesterStateStart0 = 3,
} ManchesterState;

bool manchester_advance(
    ManchesterState state,
    ManchesterEvent event,
    ManchesterState *next_state,
    bool *data);

#endif /* SUBGHZ_MANCHESTER_DECODER_H */
