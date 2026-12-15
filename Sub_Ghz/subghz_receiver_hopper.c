/* See COPYING.txt for license details. */

#include "subghz_receiver_hopper.h"

#include <stddef.h>

void subghz_receiver_hopper_init(SubGhzReceiverHopper *hopper)
{
    if (hopper == NULL)
        return;
    hopper->index = 0U;
    hopper->enabled = true;
}

void subghz_receiver_hopper_select_frequency(SubGhzReceiverHopper *hopper,
                                              const uint32_t *frequencies,
                                              uint8_t count,
                                              uint32_t preferred_frequency_hz)
{
    if (hopper == NULL || frequencies == NULL || count == 0U)
        return;

    hopper->index = 0U;
    for (uint8_t i = 0U; i < count; i++)
    {
        if (frequencies[i] == preferred_frequency_hz)
        {
            hopper->index = i;
            return;
        }
    }
}

uint32_t subghz_receiver_hopper_frequency(const SubGhzReceiverHopper *hopper,
                                          const uint32_t *frequencies,
                                          uint8_t count,
                                          uint32_t fixed_frequency_hz)
{
    if (hopper == NULL || !hopper->enabled || frequencies == NULL || count == 0U)
        return fixed_frequency_hz;
    return frequencies[hopper->index % count];
}

bool subghz_receiver_hopper_next(SubGhzReceiverHopper *hopper, uint8_t count)
{
    if (hopper == NULL || !hopper->enabled || count == 0U)
        return false;
    hopper->index = (uint8_t)((hopper->index + 1U) % count);
    return true;
}
