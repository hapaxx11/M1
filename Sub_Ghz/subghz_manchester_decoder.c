/* See COPYING.txt for license details. */

#include "subghz_manchester_decoder.h"

bool manchester_advance(
    ManchesterState state,
    ManchesterEvent event,
    ManchesterState *next_state,
    bool *data)
{
    static const uint8_t transitions[4] = {
        0x01,
        0x91,
        0x9B,
        0xFB,
    };

    bool result = false;
    ManchesterState new_state;

    if (event == ManchesterEventReset) {
        new_state = ManchesterStateMid1;
    } else {
        new_state = (ManchesterState)((transitions[state] >> event) & 0x3);
        if (new_state == state) {
            new_state = ManchesterStateMid1;
        } else {
            if (new_state == ManchesterStateMid0) {
                if (data) *data = false;
                result = true;
            } else if (new_state == ManchesterStateMid1) {
                if (data) *data = true;
                result = true;
            }
        }
    }

    *next_state = new_state;
    return result;
}
