/* See COPYING.txt for license details. */

#ifndef PICOPASS_LISTENER_BLOCKS_H_
#define PICOPASS_LISTENER_BLOCKS_H_

#include "picopass.h"

void picopass_listener_scrub_key_blocks(PicopassBlock *blocks, uint8_t block_count,
                                        bool reveal_keys);

#endif
