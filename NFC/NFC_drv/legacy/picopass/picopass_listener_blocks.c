/* See COPYING.txt for license details. */

#include "picopass_listener_blocks.h"

void picopass_listener_scrub_key_blocks(PicopassBlock *blocks, uint8_t block_count)
{
    if (blocks == NULL)
        return;
    if (block_count > PICOPASS_KD_BLOCK)
        memset(blocks[PICOPASS_KD_BLOCK].data, 0xFF, PICOPASS_BLOCK_LEN);
    if (block_count > PICOPASS_KC_BLOCK)
        memset(blocks[PICOPASS_KC_BLOCK].data, 0xFF, PICOPASS_BLOCK_LEN);
}
