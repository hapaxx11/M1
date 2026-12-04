/* See COPYING.txt for license details. */

#include "lfrfid.h"
#include <string.h>

LFRFID_TAG_INFO lfrfid_tag_info;
LFRFIDProgram *lfrfid_program;
EncodedTx_Data_t lfrfid_encoded_data;

void lfrfid_emul_hw_init(void) {}
void t5577_execute_write(LFRFIDProgram *data, int block)
{
    (void)data;
    (void)block;
}

void bytes_to_u32_array(BitOrder order, const uint8_t in_data[], uint32_t out_data[], int size)
{
    for(int i = 0; i < size; i++) {
        if(order == BIT_ORDER_MSB_FIRST) {
            out_data[i] = ((uint32_t)in_data[i * 4] << 24) |
                          ((uint32_t)in_data[i * 4 + 1] << 16) |
                          ((uint32_t)in_data[i * 4 + 2] << 8) |
                          in_data[i * 4 + 3];
        } else {
            out_data[i] = ((uint32_t)in_data[i * 4 + 3] << 24) |
                          ((uint32_t)in_data[i * 4 + 2] << 16) |
                          ((uint32_t)in_data[i * 4 + 1] << 8) |
                          in_data[i * 4];
        }
    }
}
