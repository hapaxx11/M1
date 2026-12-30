/* Minimal t5577.h stub for host-side unit tests. */
#ifndef T5577_H_
#define T5577_H_

#include <stdint.h>
#include <stdbool.h>

#define T5577_BLOCK_COUNT 8
#define T5577_BLOCKS_IN_PAGE_0 8
#define T5577_BLOCKS_IN_PAGE_1 4
#define T5577_MAXBLOCK_SHIFT 5
#define T5577_SST_TERM (1 << 3)
#define T5577_PWD (1 << 4)
#define T5577_TRANS_BL_1_2 (2 << T5577_MAXBLOCK_SHIFT)
#define T5577_TRANS_BL_1_3 (3 << T5577_MAXBLOCK_SHIFT)
#define T5577_TRANS_BL_1_4 (4 << T5577_MAXBLOCK_SHIFT)
#define T5577_TRANS_BL_1_5 (5 << T5577_MAXBLOCK_SHIFT)
#define T5577_TRANS_BL_1_6 (6 << T5577_MAXBLOCK_SHIFT)
#define T5577_TRANS_BL_1_7 (7 << T5577_MAXBLOCK_SHIFT)
#define T5577_MOD_FSK2a (7 << 12)
#define T5577_MOD_MANCHESTER (8 << 12)
#define T5577_MOD_BIPHASE (9 << 12)
#define T5577_BITRATE_RF_32 (2 << 18)
#define T5577_BITRATE_RF_50 (4 << 18)

typedef struct {
    uint16_t ctrl;
    uint16_t time;
} LFRFIDT5577WriteCtrl;

typedef struct {
    uint32_t block_data[T5577_BLOCK_COUNT];
    uint32_t max_blocks;
    LFRFIDT5577WriteCtrl write_frame[85];
} LFRFIDT5577;

typedef enum {
    LFRFIDProgramTypeT5577,
} LFRFIDProgramType;

typedef struct {
    LFRFIDProgramType type;
    union {
        LFRFIDT5577 t5577;
    };
} LFRFIDProgram;

void t5577_execute_write(LFRFIDProgram *data, int block);
void t5577_execute_write_with_password(LFRFIDProgram *data, uint32_t new_password);

#endif /* T5577_H_ */
