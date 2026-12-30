/* See COPYING.txt for license details. */

#ifndef LFRFID_RAW_EMULATE_H_
#define LFRFID_RAW_EMULATE_H_

#include "lfrfid_raw_file.h"

bool lfrfid_raw_emulate_load(const char *path, lfrfid_raw_header_t *header,
                             uint32_t *pulse_count);
bool lfrfid_raw_emulate_advance(void);
void lfrfid_raw_emulate_refill(void);
void lfrfid_raw_emulate_stop(void);

#endif /* LFRFID_RAW_EMULATE_H_ */
