/* See COPYING.txt for license details. */
#ifndef SUBGHZ_REPLAY_FILE_H_
#define SUBGHZ_REPLAY_FILE_H_

#include "ff.h"
#include "m1_sub_ghz.h"
#include "m1_sdcard_man.h"

#ifndef SUB_GHZ_FILEPATH
#define SUB_GHZ_FILEPATH "/SUBGHZ"
#endif
#ifndef FLIPPER_SUB_TMP_SGH
#define FLIPPER_SUB_TMP_SGH "/SUBGHZ/_flipper_tmp.sgh"
#endif

extern uint32_t subghz_custom_freq_hz;
extern uint8_t subghz_replay_mod;
extern uint8_t subghz_replay_band;
extern uint8_t subghz_replay_channel;
extern float subghz_replay_freq;
extern S_M1_SDM_DatFileInfo_t datfile_info;
extern S_M1_SubGHz_Scan_Config subghz_scan_config;

S_M1_SubGHz_Band subghz_freq_hz_to_band(uint32_t freq_hz);
uint8_t subghz_replay_flipper_to_tmp(const char *sub_path);
uint8_t subghz_replay_flipper_to_tmp_repeat(const char *sub_path, uint8_t repeat_override);

#endif
