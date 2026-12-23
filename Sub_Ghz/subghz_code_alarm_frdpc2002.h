/* See COPYING.txt for license details. */

#ifndef SUBGHZ_CODE_ALARM_FRDPC2002_H
#define SUBGHZ_CODE_ALARM_FRDPC2002_H

#include <stdbool.h>
#include <stdint.h>
#include "subghz_key_encoder.h"

typedef struct {
    uint64_t data;
    uint32_t serial;
    uint8_t button;
} SubGhzCodeAlarmSignal;

typedef struct {
    uint32_t pulse;
    uint32_t time_since_last;
    uint8_t count;
    uint8_t bits[61];
    bool have_pulse;
    bool overflow;
    bool row_closed;
} SubGhzCodeAlarmDecoder;

void subghz_code_alarm_init(SubGhzCodeAlarmDecoder *decoder);
bool subghz_code_alarm_feed(SubGhzCodeAlarmDecoder *decoder, bool level,
                            uint32_t duration, SubGhzCodeAlarmSignal *signal);
bool subghz_code_alarm_validate(uint64_t data, SubGhzCodeAlarmSignal *signal);
uint32_t subghz_code_alarm_required_pairs(const SubGhzKeyParams *params,
                                          uint8_t repetitions);
uint32_t subghz_code_alarm_encode(const SubGhzKeyParams *params,
                                  SubGhzRawPair *out, uint32_t max_pairs,
                                  uint8_t repetitions);

#endif
