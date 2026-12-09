/* See COPYING.txt for license details. */

#include "subghz_cts_wait.h"

uint32_t subghz_cts_wait(subghz_cts_ready_fn ready, void *context)
{
    if (ready == 0)
        return 0;

    for (uint32_t polls = 0; polls < SUBGHZ_CTS_WAIT_MAX_POLLS; polls++)
    {
        if (ready(context))
            return polls + 1U;
    }

    return SUBGHZ_CTS_WAIT_MAX_POLLS;
}
