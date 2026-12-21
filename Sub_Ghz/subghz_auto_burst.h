/* See COPYING.txt for license details. */

#ifndef SUBGHZ_AUTO_BURST_H
#define SUBGHZ_AUTO_BURST_H

#include "subghz_burst.h"

typedef struct {
    uint64_t data;
    uint64_t key2;
    uint32_t serial;
    uint32_t counter;
    uint16_t bit_count;
    uint8_t button;
} SubGhzAutoBurstSignal;

typedef struct {
    SubGhzBurstReader reader;
    uint8_t storage[SUBGHZ_BURST_CAP + 1u];
} RenaultOneButtonDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint64_t clock;
    uint64_t last_data;
    uint64_t last_time;
    bool last_valid;
    uint8_t storage[SUBGHZ_BURST_CAP + 1u];
} IsuzuStaticDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint8_t storage[SUBGHZ_BURST_CAP + 1u];
} KiaMobisDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint8_t storage[1281];
} KiaDensoDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint64_t clock;
    uint64_t last_time;
    uint8_t last_frame[11];
    bool last_valid;
    uint8_t storage[SUBGHZ_BURST_CAP + 1u];
} KiaForteDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint8_t storage[1025];
    SubGhzBurstPulse pulses[512];
} GmRfaDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint64_t clock;
    uint64_t last_time;
    uint64_t last_data;
    uint32_t last_serial;
    uint16_t last_tail;
    uint8_t last_button;
    bool last_valid;
    uint8_t storage[1025];
    SubGhzBurstPulse pulses[1024];
} IsuzuRollingDecoder;

typedef struct {
    SubGhzBurstReader reader;
    uint8_t storage[1025];
    SubGhzBurstPulse pulses[1024];
} ChevroletV0Decoder;

void renault_one_button_init(RenaultOneButtonDecoder *decoder);
void renault_one_button_reset(RenaultOneButtonDecoder *decoder);
bool renault_one_button_feed(RenaultOneButtonDecoder *decoder, bool level,
                             uint32_t duration, SubGhzAutoBurstSignal *signal);
bool renault_one_button_flush(RenaultOneButtonDecoder *decoder,
                              SubGhzAutoBurstSignal *signal);

void isuzu_static_init(IsuzuStaticDecoder *decoder);
void isuzu_static_reset(IsuzuStaticDecoder *decoder);
bool isuzu_static_feed(IsuzuStaticDecoder *decoder, bool level,
                       uint32_t duration, SubGhzAutoBurstSignal *signal);

void kia_mobis_init(KiaMobisDecoder *decoder);
bool kia_mobis_feed(KiaMobisDecoder *decoder, bool level, uint32_t duration,
                    SubGhzAutoBurstSignal *signal);
void kia_denso_init(KiaDensoDecoder *decoder);
bool kia_denso_feed(KiaDensoDecoder *decoder, bool level, uint32_t duration,
                    SubGhzAutoBurstSignal *signal);
void kia_forte_init(KiaForteDecoder *decoder);
bool kia_forte_feed(KiaForteDecoder *decoder, bool level, uint32_t duration,
                    SubGhzAutoBurstSignal *signal);
void gm_rfa_init(GmRfaDecoder *decoder);
bool gm_rfa_feed(GmRfaDecoder *decoder, bool level, uint32_t duration,
                 SubGhzAutoBurstSignal *signal);
void isuzu_rolling_init(IsuzuRollingDecoder *decoder);
bool isuzu_rolling_feed(IsuzuRollingDecoder *decoder, bool level,
                        uint32_t duration, SubGhzAutoBurstSignal *signal);
void chevrolet_v0_init(ChevroletV0Decoder *decoder);
bool chevrolet_v0_feed(ChevroletV0Decoder *decoder, bool level,
                       uint32_t duration, SubGhzAutoBurstSignal *signal);
void subghz_auto_burst_reset(void);

#endif
