/* See COPYING.txt for license details. */

#ifndef SUBGHZ_BURST_H
#define SUBGHZ_BURST_H

#include <stdbool.h>
#include <stdint.h>

#define SUBGHZ_BURST_CAP 512u

typedef struct {
    bool level;
    uint32_t duration;
} SubGhzBurstPulse;

typedef struct {
    uint16_t count;
    uint16_t te;
    uint16_t tolerance;
    bool before_valid;
    bool before;
    bool ready;
    uint16_t capacity;
    uint8_t *halves;
    bool skewed;
    uint8_t max_units;
    bool lead_valid;
    bool lead;
    uint16_t pulse_count;
    uint16_t pulse_capacity;
    SubGhzBurstPulse *pulses;
} SubGhzBurstReader;

void subghz_burst_init(SubGhzBurstReader *reader, uint16_t te, uint16_t tolerance,
                       uint8_t *storage, uint16_t capacity);
void subghz_burst_init_skewed(SubGhzBurstReader *reader, uint16_t te,
                              uint8_t max_units, uint8_t *storage,
                              uint16_t capacity, SubGhzBurstPulse *pulses,
                              uint16_t pulse_capacity);
void subghz_burst_reset(SubGhzBurstReader *reader);
bool subghz_burst_feed(SubGhzBurstReader *reader, bool level, uint32_t duration);
bool subghz_burst_flush(SubGhzBurstReader *reader);
uint16_t subghz_burst_bit_count(const SubGhzBurstReader *reader, uint8_t phase);
bool subghz_burst_bit(const SubGhzBurstReader *reader, uint8_t phase,
                      uint16_t index, bool *bit);
bool subghz_burst_bit_inverted(const SubGhzBurstReader *reader, uint8_t phase,
                               bool inverted, uint16_t index, bool *bit);

#endif
