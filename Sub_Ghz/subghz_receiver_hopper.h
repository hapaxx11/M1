/* See COPYING.txt for license details. */

#ifndef SUBGHZ_RECEIVER_HOPPER_H
#define SUBGHZ_RECEIVER_HOPPER_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t index;
    bool enabled;
} SubGhzReceiverHopper;

void subghz_receiver_hopper_init(SubGhzReceiverHopper *hopper);
void subghz_receiver_hopper_select_frequency(SubGhzReceiverHopper *hopper,
                                              const uint32_t *frequencies,
                                              uint8_t count,
                                              uint32_t preferred_frequency_hz);
uint32_t subghz_receiver_hopper_frequency(const SubGhzReceiverHopper *hopper,
                                          const uint32_t *frequencies,
                                          uint8_t count,
                                          uint32_t fixed_frequency_hz);
bool subghz_receiver_hopper_next(SubGhzReceiverHopper *hopper, uint8_t count);

#endif
