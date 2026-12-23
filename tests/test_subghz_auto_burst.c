/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_auto_burst.h"
#include "subghz_subaru_v1.h"
#include "subghz_subaru_v2.h"
#include "subghz_mitsubishi_v0.h"
#include "subghz_opel_v0.h"
#include "subghz_porsche_cayenne.h"
#include "subghz_bmw.h"
#include "subghz_mazda_siemens.h"
#include "subghz_sheriff_cfm.h"
#include "subghz_keeloq.h"
#include "subghz_honda_v5.h"
#include "subghz_mercedes_v0.h"
#include "subghz_opel_v1.h"
#include "subghz_gm.h"
#include "subghz_mercedes_v1.h"
#include "subghz_tesla_charge.h"
#include "subghz_nidec_rke.h"
#include "subghz_renault_v2.h"
#include "subghz_hyundai_kia_rio.h"
#include "subghz_santa_fe.h"
#include "subghz_vag_polo.h"
#include "subghz_ducato_v0.h"
#include "subghz_honda_v6.h"
#include "subghz_honda_v4.h"
#include "subghz_honda_v7.h"
#include "subghz_honda_v9.h"
#include "subghz_honda_v2_v3.h"
#include "subghz_continental.h"
#include "subghz_honda_v10.h"
#include "subghz_mitsubishi_v1.h"
#include "subghz_mazda_v2.h"
#include "subghz_renault_v1_arf.h"
#include "subghz_datsun_lada.h"
#include "subghz_renault_v4.h"
#include "subghz_opel_rolling.h"
#include "subghz_volvo_s40.h"
#include "subghz_lexus_ux.h"
#include "subghz_psa_two_button.h"
#include "subghz_vw1.h"
#include "subghz_ldv_v0.h"
#include "subghz_lexus_v0.h"
#include "subghz_mazda_v1.h"
#include "subghz_bmw_fzv.h"
#include "subghz_nissan_v0.h"
#include "subghz_toyota_foxfw.h"
#include "subghz_bmw_v2.h"
#include "subghz_bmw_v3.h"
#include "subghz_audi_v3.h"
#include "subghz_bmw_cas3.h"
#include "subghz_suzuki_ts002.h"
#include "subghz_honda_kr5v2x1x.h"
#include "subghz_mic6sc2.h"
#include "subghz_opel_mokka.h"
#include "subghz_siemens_5wy72xx.h"
#include "subghz_alps_fwb1u545.h"
#include "subghz_code_alarm_frdpc2002.h"
#include "subghz_astrostart_2000.h"
#include "subghz_chrysler_car_remote.h"
#include "subghz_compustar_1wg3r.h"
#include "subghz_audiovox_pro_oe3b.h"
#include "subghz_hitag2_rke.h"
#include "subghz_hitag2_keys.h"
#include "bit_util.h"
#include "m1_sub_ghz_decenc.h"
#include <string.h>
#include <stdlib.h>

#define MAX_PULSES 4096u

typedef struct {
    bool level;
    uint32_t duration;
} TestPulse;

static TestPulse pulses[MAX_PULSES];
static uint16_t pulse_count;

void setUp(void)
{
    pulse_count = 0;
    memset(&subghz_decenc_ctl, 0, sizeof(subghz_decenc_ctl));
    subghz_auto_burst_reset();
}

void tearDown(void) {}

static void emit(bool level, uint32_t duration)
{
    if (pulse_count > 0u && pulses[pulse_count - 1u].level == level) {
        pulses[pulse_count - 1u].duration += duration;
        return;
    }
    TEST_ASSERT_LESS_THAN_UINT16(MAX_PULSES, pulse_count);
    pulses[pulse_count].level = level;
    pulses[pulse_count].duration = duration;
    pulse_count++;
}

static void half(bool level, uint16_t te)
{
    emit(level, te);
}

static void manchester_bit(bool bit, uint16_t te)
{
    half(bit, te);
    half(!bit, te);
}

static void bits64(uint64_t value, uint8_t count, uint16_t te)
{
    for (uint8_t i = 0; i < count; i++)
        manchester_bit(((value >> (count - 1u - i)) & 1u) != 0u, te);
}

static uint8_t feed_renault(RenaultOneButtonDecoder *decoder,
                            SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (renault_one_button_feed(decoder, pulses[i].level,
                                    pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static uint8_t feed_isuzu(IsuzuStaticDecoder *decoder, SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (isuzu_static_feed(decoder, pulses[i].level,
                              pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void renault_copy(uint64_t data, uint8_t check, uint8_t lead)
{
    emit(true, 8700);
    for (uint8_t i = 0; i < lead; i++)
        manchester_bit(false, 473);
    bits64(data, 64, 473);
    bits64(check, 8, 473);
    half(true, 473);
    emit(false, 14000);
}

static void isuzu_copy(uint64_t data, uint8_t tail, uint32_t gap)
{
    bits64(data, 64, 523);
    bits64(tail, 2, 523);
    emit(false, gap);
}

static void test_renault_valid_frame_and_fields(void)
{
    RenaultOneButtonDecoder decoder;
    renault_one_button_init(&decoder);
    renault_copy(0x30A84DCF9013E860ULL, 0x11, 3);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_renault(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x30A84DCF9013E860ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(0x11, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x0A84DC, signal.serial);
    TEST_ASSERT_EQUAL_UINT16(72, signal.bit_count);
}

static void test_renault_rejections_and_repeated_copies(void)
{
    RenaultOneButtonDecoder decoder;
    SubGhzAutoBurstSignal signal;
    renault_one_button_init(&decoder);
    renault_copy(0x30A84DCF9013E860ULL, 0x51, 3);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault(&decoder, &signal));

    pulse_count = 0;
    renault_one_button_reset(&decoder);
    renault_copy(0x30A84DCF9013E860ULL, 0x11, 1);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault(&decoder, &signal));

    pulse_count = 0;
    renault_one_button_reset(&decoder);
    renault_copy(0x20A84DCF9013E860ULL, 0x21, 3);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault(&decoder, &signal));

    pulse_count = 0;
    renault_one_button_reset(&decoder);
    for (uint8_t i = 0; i < 4u; i++)
        renault_copy(0x30A84DCF9013E860ULL, 0x11, 3);
    TEST_ASSERT_EQUAL_UINT8(4, feed_renault(&decoder, &signal));
}

static void test_isuzu_requires_matching_nearby_copy(void)
{
    IsuzuStaticDecoder decoder;
    isuzu_static_init(&decoder);
    for (uint8_t i = 0; i < 3u; i++)
        isuzu_copy(0x01100183250E81FFULL, 3, 2100);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(2, feed_isuzu(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x01100183250E81FFULL, signal.data);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_UINT16(64, signal.bit_count);
}

static void test_isuzu_rejections(void)
{
    IsuzuStaticDecoder decoder;
    SubGhzAutoBurstSignal signal;
    isuzu_static_init(&decoder);
    isuzu_copy(0x01100183250E81FFULL, 3, 2100);
    isuzu_copy(0x01100183250E81FEULL, 3, 2100);
    TEST_ASSERT_EQUAL_UINT8(0, feed_isuzu(&decoder, &signal));

    pulse_count = 0;
    isuzu_static_reset(&decoder);
    isuzu_copy(0x01100183250E81FFULL, 3, 400000);
    isuzu_copy(0x01100183250E81FFULL, 3, 2100);
    TEST_ASSERT_EQUAL_UINT8(0, feed_isuzu(&decoder, &signal));

    pulse_count = 0;
    isuzu_static_reset(&decoder);
    for (uint8_t i = 0; i < 2u; i++)
        isuzu_copy(0x01100183250E81FFULL, 2, 2100);
    TEST_ASSERT_EQUAL_UINT8(0, feed_isuzu(&decoder, &signal));
}

static void test_renault_one_button_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Renault 1-Button");
    params.bit_count = 72u;
    params.key_value = 0x30A84DCF9013E860ULL;
    params.key2 = 0x11u;
    params.key2_present = true;
    const uint32_t required = renault_one_button_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        renault_one_button_encode(&params, out, 256u, 1u));
    RenaultOneButtonDecoder decoder;
    renault_one_button_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && renault_one_button_feed(&decoder, true,
                                                       out[i].high_us, &signal))
            found++;
        if (out[i].low_us && renault_one_button_feed(&decoder, false,
                                                      out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX8(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x0A84DC, signal.serial);
    TEST_ASSERT_EQUAL_UINT32(0u,
        renault_one_button_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, renault_one_button_required_pairs(&params, 1u));
}

static void test_isuzu_static_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Isuzu Static");
    params.bit_count = 64u;
    params.key_value = 0x01100183250E81FFULL;
    const uint32_t required = isuzu_static_required_pairs(&params, 3u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        isuzu_static_encode(&params, out, 512u, 3u));
    IsuzuStaticDecoder decoder;
    isuzu_static_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && isuzu_static_feed(&decoder, true, out[i].high_us,
                                                 &signal))
            found++;
        if (out[i].low_us && isuzu_static_feed(&decoder, false, out[i].low_us,
                                                &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(2u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_UINT8(2u, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        isuzu_static_encode(&params, out, required - 1u, 3u));
    params.bit_count = 66u;
    TEST_ASSERT_EQUAL_UINT32(0u, isuzu_static_required_pairs(&params, 3u));
}

static void bytes_bits(const uint8_t *bytes, uint8_t count, uint16_t te)
{
    for (uint8_t i = 0; i < count; i++)
        bits64(bytes[i], 8, te);
}

static void kia_mobis_burst(const uint8_t frame[9], uint8_t ones)
{
    for (uint8_t i = 0; i < ones; i++)
        manchester_bit(true, 195);
    bits64(0x6AC2, 16, 195);
    bytes_bits(frame, 9, 195);
    emit(false, 100000);
}

static uint8_t feed_mobis(KiaMobisDecoder *decoder, SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (kia_mobis_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_kia_mobis_sync_and_polarity(void)
{
    const uint8_t frame[9] = {0, 0, 0, 0x21, 0x35, 0xDA, 0x9B, 0x0A, 0x9D};
    KiaMobisDecoder decoder;
    kia_mobis_init(&decoder);
    kia_mobis_burst(frame, 16);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_mobis(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x00002135DA9B0A9DULL, signal.data);
    TEST_ASSERT_EQUAL_UINT16(2, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
    TEST_ASSERT_EQUAL_UINT16(72, signal.bit_count);
    for (uint16_t i = 0; i < pulse_count; i++)
        pulses[i].level = !pulses[i].level;
    kia_mobis_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mobis(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x00002135DA9B0A9DULL, signal.data);
}

static void test_kia_mobis_rejections(void)
{
    const uint8_t frame[9] = {0, 0, 0, 0x21, 0x35, 0xDA, 0x9B, 0x0A, 0x9D};
    KiaMobisDecoder decoder;
    SubGhzAutoBurstSignal signal;
    kia_mobis_init(&decoder);
    kia_mobis_burst(frame, 5);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mobis(&decoder, &signal));
}

static void kia_denso_frame(const uint8_t frame[14])
{
    bytes_bits(frame, 14, 175);
}

static uint8_t feed_denso(KiaDensoDecoder *decoder, SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (kia_denso_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_kia_denso_identical_copy_gate(void)
{
    const uint8_t frame[14] = {
        0xFF, 0x93, 0x59, 0xAC, 0x9D, 0x77, 0x8F,
        0x9A, 0x5C, 0x3E, 0x01, 0x72, 0xB4, 0xD6,
    };
    KiaDensoDecoder decoder;
    SubGhzAutoBurstSignal signal;
    kia_denso_init(&decoder);
    kia_denso_frame(frame);
    emit(false, 100000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_denso(&decoder, &signal));

    pulse_count = 0;
    kia_denso_init(&decoder);
    kia_denso_frame(frame);
    kia_denso_frame(frame);
    emit(false, 100000);
    TEST_ASSERT_EQUAL_UINT8(1, feed_denso(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x09AC9D77, signal.serial);
    TEST_ASSERT_EQUAL_HEX64(0xFF9359AC9D77ULL, signal.key2);
    TEST_ASSERT_EQUAL_HEX64(0x8F9A5C3E0172B4D6ULL, signal.data);
    TEST_ASSERT_EQUAL_UINT16(112, signal.bit_count);
}

static void test_kia_denso_five_copies_and_mismatch(void)
{
    uint8_t frame[14] = {
        0xFF, 0x93, 0x59, 0xAC, 0x9D, 0x77, 0x8F,
        0x9A, 0x5C, 0x3E, 0x01, 0x72, 0xB4, 0xD6,
    };
    KiaDensoDecoder decoder;
    SubGhzAutoBurstSignal signal;
    kia_denso_init(&decoder);
    for (uint8_t i = 0; i < 5u; i++)
        kia_denso_frame(frame);
    emit(false, 100000);
    TEST_ASSERT_EQUAL_UINT8(1, feed_denso(&decoder, &signal));

    pulse_count = 0;
    kia_denso_init(&decoder);
    kia_denso_frame(frame);
    frame[12] ^= 1;
    kia_denso_frame(frame);
    emit(false, 100000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_denso(&decoder, &signal));
}

static void kia_forte_copy(const uint8_t frame[11], uint8_t zeros)
{
    for (uint8_t i = 0; i < zeros; i++)
        manchester_bit(false, 490);
    bytes_bits(frame, 11, 490);
    emit(false, 3400);
}

static uint8_t feed_forte(KiaForteDecoder *decoder, SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (kia_forte_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_kia_forte_repeat_gate_and_fields(void)
{
    const uint8_t frame[11] = {
        0x01, 0x01, 0x99, 0x0E, 0xCD, 0x69, 0xB5, 0xE4, 0x6B, 0x08, 0xAD,
    };
    KiaForteDecoder decoder;
    kia_forte_init(&decoder);
    kia_forte_copy(frame, 59);
    for (uint8_t i = 1; i < 4u; i++)
        kia_forte_copy(frame, 0);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(3, feed_forte(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x990ECD, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
    TEST_ASSERT_EQUAL_HEX64(0x010199, signal.key2);
    TEST_ASSERT_EQUAL_HEX64(0x0ECD69B5E46B08ADULL, signal.data);
    TEST_ASSERT_EQUAL_UINT16(88, signal.bit_count);
}

static void test_kia_forte_rejections(void)
{
    const uint8_t frame[11] = {
        0x01, 0x01, 0x99, 0x0E, 0xCD, 0x69, 0xB5, 0xE4, 0x6B, 0x08, 0xAD,
    };
    KiaForteDecoder decoder;
    SubGhzAutoBurstSignal signal;
    kia_forte_init(&decoder);
    kia_forte_copy(frame, 40);
    TEST_ASSERT_EQUAL_UINT8(0, feed_forte(&decoder, &signal));
    pulse_count = 0;
    kia_forte_copy(frame, 40);
    TEST_ASSERT_EQUAL_UINT8(1, feed_forte(&decoder, &signal));
    pulse_count = 0;
    kia_forte_copy(frame, 40);
    TEST_ASSERT_EQUAL_UINT8(1, feed_forte(&decoder, &signal));
    pulse_count = 0;
    uint8_t other[11];
    memcpy(other, frame, sizeof(other));
    other[6] ^= 0x10;
    kia_forte_copy(other, 40);
    TEST_ASSERT_EQUAL_UINT8(0, feed_forte(&decoder, &signal));
}

static void test_kia_mobis_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Kia Mobis");
    params.bit_count = 72u;
    params.key_value = 0x00002135DA9B0A9DULL;
    params.key2 = 0u;
    params.key2_present = true;
    const uint32_t required = kia_mobis_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required, kia_mobis_encode(&params, out, 256u, 1u));
    KiaMobisDecoder decoder;
    kia_mobis_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && kia_mobis_feed(&decoder, true, out[i].high_us,
                                              &signal))
            found++;
        if (out[i].low_us && kia_mobis_feed(&decoder, false, out[i].low_us,
                                             &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX16(2u, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(1u, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        kia_mobis_encode(&params, out, required - 1u, 1u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, kia_mobis_required_pairs(&params, 1u));
}

static void test_kia_denso_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Kia Denso");
    params.bit_count = 112u;
    params.key_value = 0x8F9A5C3E0172B4D6ULL;
    params.key2 = 0xFF9359AC9D77ULL;
    params.key2_present = true;
    const uint32_t required = kia_denso_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required, kia_denso_encode(&params, out, 512u, 1u));
    uint8_t frame[14];
    for (uint8_t i = 0; i < 6u; i++)
        frame[i] = params.key2 >> (40u - 8u * i);
    for (uint8_t i = 0; i < 8u; i++)
        frame[6u + i] = params.key_value >> (56u - 8u * i);
    kia_denso_frame(frame);
    kia_denso_frame(frame);
    emit(false, 100000);
    const uint16_t reference_count = pulse_count;
    TestPulse reference[512];
    memcpy(reference, pulses, sizeof(reference));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us) emit(true, out[i].high_us);
        if (out[i].low_us) emit(false, out[i].low_us);
    }
    const uint16_t common = reference_count < pulse_count ? reference_count : pulse_count;
    for (uint16_t i = 0; i < common; i++) {
        TEST_ASSERT_EQUAL_UINT8(reference[i].level, pulses[i].level);
        TEST_ASSERT_EQUAL_UINT32(reference[i].duration, pulses[i].duration);
    }
    TEST_ASSERT_EQUAL_UINT16(reference_count, pulse_count);
    KiaDensoDecoder decoder;
    kia_denso_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && kia_denso_feed(&decoder, true, out[i].high_us,
                                              &signal))
            found++;
        if (out[i].low_us && kia_denso_feed(&decoder, false, out[i].low_us,
                                             &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x09AC9D77, signal.serial);
    TEST_ASSERT_EQUAL_UINT32(0u,
        kia_denso_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1ULL << 28;
    TEST_ASSERT_EQUAL_UINT32(0u, kia_denso_required_pairs(&params, 1u));
}

static void test_kia_forte_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Kia Forte");
    params.bit_count = 88u;
    params.key_value = 0x0ECD69B5E46B08ADULL;
    params.key2 = 0x010199u;
    params.key2_present = true;
    const uint32_t required = kia_forte_required_pairs(&params, 3u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(768u, required);
    SubGhzRawPair out[768];
    TEST_ASSERT_EQUAL_UINT32(required, kia_forte_encode(&params, out, 768u, 3u));
    KiaForteDecoder decoder;
    kia_forte_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && kia_forte_feed(&decoder, true, out[i].high_us,
                                              &signal))
            found++;
        if (out[i].low_us && kia_forte_feed(&decoder, false, out[i].low_us,
                                             &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(2u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x990ECD, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1u, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        kia_forte_encode(&params, out, required - 1u, 3u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, kia_forte_required_pairs(&params, 3u));
}

static void gm_burst(uint16_t serial, uint64_t code, uint8_t zeros)
{
    for (uint8_t i = 0; i < zeros; i++)
        manchester_bit(false, 118);
    bits64(0xD, 4, 118);
    bits64(serial, 16, 118);
    bits64(code, 64, 118);
    emit(false, 68000);
}

static uint8_t feed_gm(GmRfaDecoder *decoder, SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (gm_rfa_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_gm_rfa_fields_and_skew(void)
{
    GmRfaDecoder decoder;
    gm_rfa_init(&decoder);
    gm_burst(0xFA04, 0x0123456789ABCDEFULL, 51);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_gm(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0xFA04, signal.serial);
    TEST_ASSERT_EQUAL_HEX64(0x0123456789ABCDEFULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(0xDFA04, signal.key2);
    TEST_ASSERT_EQUAL_UINT16(84, signal.bit_count);

    pulse_count = 0;
    gm_burst(0x0178, 0xB6CCAF769454A44BULL, 51);
    for (uint16_t i = 0; i + 1u < pulse_count; i++)
        pulses[i].duration = pulses[i].level ? pulses[i].duration + 45u
                                             : pulses[i].duration - 45u;
    gm_rfa_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_gm(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0xB6CCAF769454A44BULL, signal.data);
}

static void test_gm_rfa_rejections(void)
{
    GmRfaDecoder decoder;
    SubGhzAutoBurstSignal signal;
    gm_rfa_init(&decoder);
    gm_burst(0x0178, 7, 19);
    TEST_ASSERT_EQUAL_UINT8(0, feed_gm(&decoder, &signal));
}

static void test_gm_rfa_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "GM RFA");
    params.bit_count = 84u;
    params.key_value = 0x0123456789ABCDEFULL;
    params.key2 = 0xDFA04u;
    params.key2_present = true;
    const uint32_t required = gm_rfa_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required, gm_rfa_encode(&params, out, 512u, 1u));
    GmRfaDecoder decoder;
    gm_rfa_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && gm_rfa_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (out[i].low_us && gm_rfa_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX16(0xFA04, signal.serial);
    TEST_ASSERT_EQUAL_UINT32(0u, gm_rfa_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1u << 16;
    TEST_ASSERT_EQUAL_UINT32(0u, gm_rfa_required_pairs(&params, 1u));
}

static uint64_t subaru_data(uint32_t counter)
{
    uint8_t bytes[7] = {0x5A, 0x3C, 0x91, 0x11, counter >> 8, counter, 0};
    bytes[3] |= (counter >> 16) & 0x0Fu;
    uint8_t check = 1;
    for (uint8_t i = 0; i < 6u; i++)
        check ^= bytes[i];
    bytes[6] = check;
    uint64_t data = 0;
    for (uint8_t i = 0; i < 7u; i++)
        data = (data << 8) | bytes[i];
    return data;
}

static void test_subaru_v1_tx_rx_and_counter_wrap(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Subaru V1");
    params.bit_count = 56;
    params.key_value = subaru_data(0xFFFFE);
    params.btn = 4;
    SubGhzRawPair out[1024];
    const uint32_t required = subghz_subaru_v1_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1024, required);
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_subaru_v1_encode(&params, out, 1024, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_subaru_v1_required_pairs(&params, 2));

    SubGhzSubaruV1Decoder decoder;
    subghz_subaru_v1_init(&decoder);
    uint8_t found = 0;
    SubGhzSubaruV1Signal signal;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_subaru_v1_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_subaru_v1_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX32(0x5A3C91, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0B, signal.button);
    TEST_ASSERT_EQUAL_HEX32(0xFFFFF, signal.counter);

    params.key_value = subaru_data(0xFFFFF);
    params.btn = 2;
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_subaru_v1_encode(&params, out, 1024, 1));
    subghz_subaru_v1_init(&decoder);
    found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_subaru_v1_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_subaru_v1_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX32(0, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    params.key_value ^= 1;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_subaru_v1_encode(&params, out, 1024, 1));
}

static void subaru_v2_burst(const uint8_t frame[16], uint8_t copies,
                            uint8_t preamble_pairs)
{
    for (uint8_t i = 0; i < preamble_pairs; i++) {
        half(true, 700);
        half(false, 700);
    }
    bool plain = true;
    for (uint8_t copy = 0; copy < copies; copy++) {
        for (uint8_t i = 0; i < 128u; i++) {
            const bool bit = ((frame[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
            if (bit)
                plain = !plain;
            half(plain, 700);
            half(!plain, 700);
        }
    }
    emit(false, 20000);
}

static uint8_t feed_subaru_v2(SubGhzSubaruV2Decoder *decoder,
                              SubGhzSubaruV2Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSubaruV2Signal signal;
        if (subghz_subaru_v2_feed(decoder, pulses[i].level,
                                  pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_subaru_v2_fields_and_twin_sync(void)
{
    const uint8_t frame[16] = {
        0xDA, 0xC3, 0x3C, 0xA5, 0x96, 0x69, 0xB4, 0x4B,
        0x12, 0x34, 0x56, 0x78, 0xAB, 0xCD, 0xEF, 0x00,
    };
    SubGhzSubaruV2Decoder decoder;
    subghz_subaru_v2_init(&decoder);
    subaru_v2_burst(frame, 5, 40);
    SubGhzSubaruV2Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_subaru_v2(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x12345678, signal.serial);
    TEST_ASSERT_EQUAL_HEX64(0xDAC33CA59669B44BULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(0x12345678ABCDEF00ULL, signal.key2);
}

static void test_subaru_v2_rejections(void)
{
    const uint8_t frame[16] = {
        0xDA, 0xC3, 0x3C, 0xA5, 0x96, 0x69, 0xB4, 0x4B,
        0x12, 0x34, 0x56, 0x78, 0xAB, 0xCD, 0xEF, 0x00,
    };
    SubGhzSubaruV2Decoder decoder;
    SubGhzSubaruV2Signal signal;
    subghz_subaru_v2_init(&decoder);
    subaru_v2_burst(frame, 1, 40);
    TEST_ASSERT_EQUAL_UINT8(0, feed_subaru_v2(&decoder, &signal));
    pulse_count = 0;
    subghz_subaru_v2_init(&decoder);
    for (uint8_t i = 0; i < 60u; i++)
        half((i & 1u) == 0u, 700);
    emit(false, 20000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_subaru_v2(&decoder, &signal));
}

static void test_subaru_v2_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Subaru V2");
    params.bit_count = 128u;
    params.key_value = 0xDAC33CA59669B44BULL;
    params.key2 = 0x12345678ABCDEF00ULL;
    params.key2_present = true;
    const uint32_t required = subghz_subaru_v2_required_pairs(&params, 3u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1024u, required);
    SubGhzRawPair out[1024];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_subaru_v2_encode(&params, out, 1024u, 3u));
    SubGhzSubaruV2Decoder decoder;
    subghz_subaru_v2_init(&decoder);
    SubGhzSubaruV2Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_subaru_v2_feed(&decoder, true,
                                                     out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_subaru_v2_feed(&decoder, false,
                                                    out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, signal.serial);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_subaru_v2_encode(&params, out, required - 1u, 3u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_subaru_v2_required_pairs(&params, 3u));
}

static void isuzu_rolling_copy(uint64_t data, uint32_t serial,
                               uint8_t button, uint16_t tail)
{
    uint8_t bits[105];
    for (uint8_t i = 0; i < 64u; i++)
        bits[i] = (data >> (63u - i)) & 1u;
    for (uint8_t i = 0; i < 28u; i++)
        bits[64u + i] = (serial >> (27u - i)) & 1u;
    for (uint8_t i = 0; i < 4u; i++)
        bits[92u + i] = (button >> (3u - i)) & 1u;
    for (uint8_t i = 0; i < 9u; i++)
        bits[96u + i] = (tail >> (8u - i)) & 1u;
    bool level = true;
    for (uint8_t i = 0; i < 105u; i++) {
        half(level, 406);
        if (bits[i])
            level = !level;
        half(level, 406);
        level = !level;
    }
    half(true, 406);
    emit(false, 9200);
}

static uint8_t feed_isuzu_rolling(IsuzuRollingDecoder *decoder,
                                  SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (isuzu_rolling_feed(decoder, pulses[i].level,
                               pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_isuzu_rolling_fields_and_copies(void)
{
    IsuzuRollingDecoder decoder;
    isuzu_rolling_init(&decoder);
    for (uint8_t i = 0; i < 8u; i++)
        isuzu_rolling_copy(0x6A3502F469186AD7ULL, 0x4A0D2EC, 4, 1);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(7, feed_isuzu_rolling(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x6A3502F469186AD7ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x4A0D2EC, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(4, signal.button);
    TEST_ASSERT_EQUAL_UINT16(1, signal.key2);
    TEST_ASSERT_EQUAL_UINT16(105, signal.bit_count);
}

static void test_isuzu_rolling_skew_and_mismatch(void)
{
    IsuzuRollingDecoder decoder;
    SubGhzAutoBurstSignal signal;
    isuzu_rolling_init(&decoder);
    for (uint8_t i = 0; i < 2u; i++)
        isuzu_rolling_copy(0x6A3502F469186AD7ULL, 0x4A0D2EC, 0, 0x00A);
    for (uint16_t i = 0; i + 1u < pulse_count; i++) {
        if (pulses[i].duration < 5000u)
            pulses[i].duration = pulses[i].level ? pulses[i].duration - 45u
                                                 : pulses[i].duration + 45u;
    }
    TEST_ASSERT_EQUAL_UINT8(1, feed_isuzu_rolling(&decoder, &signal));

    pulse_count = 0;
    isuzu_rolling_init(&decoder);
    isuzu_rolling_copy(0x6A3502F469186AD7ULL, 0x4A0D2EC, 4, 3);
    isuzu_rolling_copy(0x6A3502F469186AC7ULL, 0x4A0D2EC, 4, 3);
    TEST_ASSERT_EQUAL_UINT8(0, feed_isuzu_rolling(&decoder, &signal));
}

static void test_isuzu_rolling_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Isuzu Rolling");
    params.bit_count = 105u;
    params.key_value = 0x6A3502F469186AD7ULL;
    params.key2 = 1u;
    params.key2_present = true;
    params.serial = 0x4A0D2ECu;
    params.serial_present = true;
    params.btn = 4u;
    params.btn_present = true;
    const uint32_t required = isuzu_rolling_required_pairs(&params, 3u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(768u, required);
    SubGhzRawPair out[768];
    TEST_ASSERT_EQUAL_UINT32(required,
        isuzu_rolling_encode(&params, out, 768u, 3u));
    IsuzuRollingDecoder decoder;
    isuzu_rolling_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && isuzu_rolling_feed(&decoder, true, out[i].high_us,
                                                  &signal))
            found++;
        if (out[i].low_us && isuzu_rolling_feed(&decoder, false, out[i].low_us,
                                                 &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(2u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.serial, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(params.btn, signal.button);
    TEST_ASSERT_EQUAL_HEX16(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_UINT32(0u,
        isuzu_rolling_encode(&params, out, required - 1u, 3u));
    params.serial_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, isuzu_rolling_required_pairs(&params, 3u));
}

static void mitsubishi_frame_bits(const uint8_t raw[12])
{
    for (uint8_t i = 0; i < 12u; i++) {
        for (uint8_t bit = 0; bit < 8u; bit++) {
            const bool one = ((raw[i] >> (7u - bit)) & 1u) != 0u;
            emit(true, one ? 250 : 500);
            emit(false, one ? 500 : 250);
        }
    }
}

static uint8_t feed_mitsubishi(SubGhzMitsubishiV0Decoder *decoder,
                               SubGhzMitsubishiV0Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMitsubishiV0Signal signal;
        if (subghz_mitsubishi_v0_feed(decoder, pulses[i].level,
                                      pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_mitsubishi_v0_reference_frame(void)
{
    const uint8_t raw[12] = {
        0x26, 0x18, 0x75, 0x2E, 0x41, 0x85, 0x52, 0x0E,
        0x03, 0xD7, 0xD7, 0x7C,
    };
    SubGhzMitsubishiV0Decoder decoder;
    subghz_mitsubishi_v0_init(&decoder);
    mitsubishi_frame_bits(raw);
    SubGhzMitsubishiV0Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_mitsubishi(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x1D234E15, signal.serial);
    TEST_ASSERT_EQUAL_UINT16(0x7A7A, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(0xAD, signal.button);
    TEST_ASSERT_EQUAL_HEX64(0x2618752E4185520EULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x03D7D77C, signal.key2);
}

static void test_mitsubishi_v0_uniform_rejection(void)
{
    SubGhzMitsubishiV0Decoder decoder;
    SubGhzMitsubishiV0Signal signal;
    subghz_mitsubishi_v0_init(&decoder);
    const uint8_t raw[12] = {0};
    mitsubishi_frame_bits(raw);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mitsubishi(&decoder, &signal));
}

static void test_mitsubishi_v0_raw_replay(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Mitsubishi V0");
    params.bit_count = 96;
    params.key_value = 0x2618752E4185520EULL;
    params.key2 = 0x03D7D77C;
    params.key2_present = true;
    TEST_ASSERT_EQUAL_UINT32(1455, subghz_mitsubishi_v0_required_pairs(&params, 1));
    SubGhzRawPair out[1455];
    TEST_ASSERT_EQUAL_UINT32(1455,
        subghz_mitsubishi_v0_encode(&params, out, 1455, 1));
    SubGhzMitsubishiV0Decoder decoder;
    subghz_mitsubishi_v0_init(&decoder);
    uint8_t found = 0;
    SubGhzMitsubishiV0Signal signal;
    for (uint16_t i = 0; i < 1455u; i++) {
        if (subghz_mitsubishi_v0_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_mitsubishi_v0_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(5, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mitsubishi_v0_required_pairs(&params, 2));
}

static void test_chevrolet_v0_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Chevrolet V0");
    params.bit_count = 96u;
    params.key_value = 0xB809C5B4779E46A9ULL;
    params.key2 = 0x3A5C96A3u;
    params.key2_present = true;
    const uint32_t required = chevrolet_v0_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        chevrolet_v0_encode(&params, out, 512u, 1u));
    ChevroletV0Decoder decoder;
    chevrolet_v0_init(&decoder);
    SubGhzAutoBurstSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && chevrolet_v0_feed(&decoder, true, out[i].high_us,
                                                 &signal))
            found++;
        if (out[i].low_us && chevrolet_v0_feed(&decoder, false, out[i].low_us,
                                                &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0xB809C5, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0B, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        chevrolet_v0_encode(&params, out, required - 1u, 1u));
    params.key_value = 0xAAAAAAAAAAAAAAAAULL;
    params.key2 = 0xAAAAAAAAULL;
    TEST_ASSERT_EQUAL_UINT32(0u, chevrolet_v0_required_pairs(&params, 1u));
}

static void opel_frame(uint64_t data, uint8_t count)
{
    for (uint8_t i = 0; i < 20u; i++) {
        emit(true, 2500);
        emit(false, 5400);
    }
    for (uint8_t i = 0; i < count; i++) {
        const bool bit = ((data >> (count - 1u - i)) & 1u) != 0u;
        emit(true, bit ? 3500 : 2500);
        emit(false, i + 1u == count ? 25000 : 5400);
    }
}

static uint8_t feed_opel(SubGhzOpelV0Decoder *decoder, SubGhzOpelV0Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzOpelV0Signal signal;
        if (subghz_opel_v0_feed(decoder, pulses[i].level,
                                pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_opel_v0_width_frames(void)
{
    SubGhzOpelV0Decoder decoder;
    subghz_opel_v0_init(&decoder);
    opel_frame(0x333885FA2FEA99A9ULL, 64);
    SubGhzOpelV0Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_opel(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x333885FA2FEA99A9ULL, signal.data);
    TEST_ASSERT_EQUAL_UINT16(64, signal.bit_count);
    TEST_ASSERT_FALSE(signal.extra_present);

    pulse_count = 0;
    subghz_opel_v0_init(&decoder);
    opel_frame(0x123456789ABCDEF0ULL, 62);
    TEST_ASSERT_EQUAL_UINT8(1, feed_opel(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x123456789ABCDEF0ULL << 2, signal.data);
    TEST_ASSERT_EQUAL_UINT16(62, signal.bit_count);
}

static void test_opel_v0_rejects_uniform(void)
{
    SubGhzOpelV0Decoder decoder;
    SubGhzOpelV0Signal signal;
    subghz_opel_v0_init(&decoder);
    opel_frame(0, 64);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel(&decoder, &signal));
}

static void test_opel_v0_exact_tx_rx(void)
{
    const struct {
        uint8_t bits;
        uint64_t data;
        uint32_t extra;
    } cases[] = {
        {62, 0xD0D0D100C365AFB0ULL, 0},
        {64, 0x333885FA2FEA99A9ULL, 0},
        {66, 0x58664CEC6B7CC78BULL, 0x40000000u},
    };
    for (uint8_t variant = 0; variant < 3u; variant++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Opel V0");
        params.bit_count = cases[variant].bits;
        params.key_value = cases[variant].data;
        params.key2 = cases[variant].extra;
        params.key2_present = cases[variant].bits > 64u;
        const uint32_t required = subghz_opel_v0_required_pairs(&params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(128u, required);
        SubGhzRawPair out[128];
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_opel_v0_encode(&params, out, 128u, 1u));
        SubGhzOpelV0Decoder decoder;
        SubGhzOpelV0Signal signal;
        subghz_opel_v0_init(&decoder);
        uint8_t found = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (out[i].high_us && subghz_opel_v0_feed(&decoder, true,
                                                       out[i].high_us, &signal))
                found++;
            if (out[i].low_us && subghz_opel_v0_feed(&decoder, false,
                                                      out[i].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(1u, found);
        TEST_ASSERT_EQUAL_HEX64(cases[variant].data, signal.data);
        TEST_ASSERT_EQUAL_HEX32(cases[variant].extra, signal.extra);
        TEST_ASSERT_EQUAL_UINT16(cases[variant].bits, signal.bit_count);
        TEST_ASSERT_EQUAL_UINT32(0u,
            subghz_opel_v0_encode(&params, out, required - 1u, 1u));
    }
    SubGhzKeyParams invalid = {.bit_count = 64, .key_value = 0};
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_opel_v0_required_pairs(&invalid, 1u));
}

static void chevrolet_decoded_bit(bool bit)
{
    half(!bit, 120);
    half(bit, 120);
}

static void chevrolet_burst(uint64_t data, uint32_t seed, bool preamble)
{
    emit(true, 5000);
    if (preamble) {
        for (uint8_t i = 0; i < 32u; i++)
            chevrolet_decoded_bit(((0xAAAAAAABUL >> (31u - i)) & 1u) != 0u);
    }
    for (uint8_t i = 0; i < 64u; i++)
        chevrolet_decoded_bit(((data >> (63u - i)) & 1u) != 0u);
    for (uint8_t i = 0; i < 32u; i++)
        chevrolet_decoded_bit(((seed >> (31u - i)) & 1u) != 0u);
    chevrolet_decoded_bit(false);
    chevrolet_decoded_bit(true);
    chevrolet_decoded_bit(false);
    emit(false, 5000);
}

static uint8_t feed_chevrolet(ChevroletV0Decoder *decoder,
                              SubGhzAutoBurstSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (chevrolet_v0_feed(decoder, pulses[i].level,
                              pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_chevrolet_v0_fields_and_skew(void)
{
    ChevroletV0Decoder decoder;
    chevrolet_v0_init(&decoder);
    chevrolet_burst(0xB809C5B4779E46A9ULL, 0x3A5C96A3, true);
    SubGhzAutoBurstSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_chevrolet(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0xB809C5B4779E46A9ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xB809C5, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0B, signal.button);
    TEST_ASSERT_EQUAL_HEX32(0x3A5C96A3, signal.key2);
    TEST_ASSERT_EQUAL_UINT16(96, signal.bit_count);

    pulse_count = 0;
    chevrolet_burst(0xB809C5B4779E46A9ULL, 0x3A5C96A3, true);
    for (uint16_t i = 0; i + 1u < pulse_count; i++)
        pulses[i].duration = pulses[i].level ? pulses[i].duration + 35u
                                             : pulses[i].duration - 35u;
    chevrolet_v0_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_chevrolet(&decoder, &signal));
}

static void test_chevrolet_v0_rejections(void)
{
    ChevroletV0Decoder decoder;
    SubGhzAutoBurstSignal signal;
    chevrolet_v0_init(&decoder);
    chevrolet_burst(0xB809C5B4779E46A9ULL, 0x3A5C96A3, false);
    TEST_ASSERT_EQUAL_UINT8(0, feed_chevrolet(&decoder, &signal));
    pulse_count = 0;
    chevrolet_v0_init(&decoder);
    chevrolet_burst(0xAAAAAAAAAAAAAAAAULL, 0xAAAAAAAA, true);
    TEST_ASSERT_EQUAL_UINT8(0, feed_chevrolet(&decoder, &signal));
}

static void test_porsche_cayenne_tx_rx_and_counter_recovery(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Porsche Cayenne");
    params.bit_count = 64;
    params.serial = 0x123456;
    params.serial_present = true;
    params.cnt = 0x1234;
    params.cnt_present = true;
    params.btn = 4;
    TEST_ASSERT_EQUAL_UINT32(552, subghz_porsche_required_pairs(&params, 1));
    SubGhzRawPair out[552];
    TEST_ASSERT_EQUAL_UINT32(552,
        subghz_porsche_encode(&params, out, 552, 1));
    SubGhzPorscheDecoder decoder;
    subghz_porsche_init(&decoder);
    uint8_t found = 0;
    for (uint16_t i = 0; i < 552u; i++) {
        SubGhzPorscheSignal signal;
        if (subghz_porsche_feed(&decoder, true, out[i].high_us, &signal)) {
            TEST_ASSERT_EQUAL_HEX32(0x123456, signal.serial);
            TEST_ASSERT_EQUAL_UINT8(4, signal.button);
            TEST_ASSERT_EQUAL_UINT16(0x1235 + found, signal.counter);
            TEST_ASSERT_TRUE(signal.counter_valid);
            found++;
        }
        if (subghz_porsche_feed(&decoder, false, out[i].low_us, &signal)) {
            TEST_ASSERT_EQUAL_HEX32(0x123456, signal.serial);
            TEST_ASSERT_EQUAL_UINT8(4, signal.button);
            TEST_ASSERT_EQUAL_UINT16(0x1235 + found, signal.counter);
            TEST_ASSERT_TRUE(signal.counter_valid);
            found++;
        }
    }
    TEST_ASSERT_EQUAL_UINT8(4, found);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_porsche_required_pairs(&params, 2));
}

static uint64_t bmw_low(uint32_t counter)
{
    return ((uint64_t)(counter >> 1) << 48) |
           ((uint64_t)(counter & 1u) << 47) | 0x123456789ABULL;
}

static uint64_t bmw_high(uint8_t button)
{
    return ((uint64_t)0x599E << 48) | (0x12345678ULL << 16) |
           ((uint64_t)(1u | ((button & 3u) << 3)) << 8) | 0x89u;
}

static void test_bmw_tx_preserves_counter_and_hop(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "BMW");
    params.bit_count = 128;
    params.key_value = bmw_high(2);
    params.key2 = bmw_low(0x12345);
    params.key2_present = true;
    params.btn = 4;
    const uint32_t required = subghz_bmw_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1024, required);
    SubGhzRawPair out[1024];
    TEST_ASSERT_EQUAL_UINT32(required, subghz_bmw_encode(&params, out, 1024, 1));
    SubGhzBmwDecoder decoder;
    subghz_bmw_init(&decoder);
    uint8_t found = 0;
    SubGhzBmwSignal signal;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_bmw_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_bmw_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(3, signal.button);
    TEST_ASSERT_EQUAL_HEX32(0x12345, signal.counter);
    TEST_ASSERT_EQUAL_HEX64(0x123456789ABULL,
                            signal.key2 & 0x7FFFFFFFFFFFULL);
    TEST_ASSERT_EQUAL_HEX64(bmw_high(3), signal.data);
    params.key_value ^= 1;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_encode(&params, out, 1024, 1));
}

static void test_mazda_siemens_tx_rx_reference(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Mazda Siemens");
    params.bit_count = 64;
    params.key_value = 0x1234567820000539ULL;
    params.cnt = 5;
    params.cnt_present = true;
    params.btn = 2;
    const uint32_t required = subghz_mazda_siemens_required_pairs(&params, 4);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1024, required);
    SubGhzRawPair out[1024];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_mazda_siemens_encode(&params, out, 1024, 4));
    SubGhzMazdaSiemensDecoder decoder;
    subghz_mazda_siemens_init(&decoder);
    uint8_t found = 0;
    SubGhzMazdaSiemensSignal signal;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_mazda_siemens_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_mazda_siemens_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(4, found);
    TEST_ASSERT_EQUAL_HEX64(0x123456782000063AULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x20, signal.button);
    TEST_ASSERT_EQUAL_UINT16(6, signal.counter);
}

static uint64_t sheriff_test_frame(uint8_t model, uint8_t button,
                                   uint32_t serial, uint16_t counter)
{
    const uint64_t key = model == 0u ? 0x0123456789ABCDEFULL
                                     : 0x1032547698BADCFEULL;
    const uint32_t plain = ((uint32_t)button << 24) |
                           ((serial & 0x3FFu) << 16) | counter;
    const uint32_t encrypted = keeloq_encrypt(plain, key);
    TEST_ASSERT_EQUAL_HEX32(plain, keeloq_decrypt(encrypted, key));
    uint8_t hop[4] = {encrypted, encrypted >> 8, encrypted >> 16, encrypted >> 24};
    if (model == 0u) {
        hop[0] = (hop[0] << 4) | (hop[0] >> 4);
        hop[2] = (hop[2] << 4) | (hop[2] >> 4);
    } else {
        hop[1] = (hop[1] >> 2) | (hop[1] << 6);
        hop[1] = (hop[1] << 4) | (hop[1] >> 4);
        hop[0] = (hop[0] << 1) | (hop[0] >> 7);
        hop[0] = ~hop[0];
        const uint8_t swap = hop[1];
        hop[1] = hop[2];
        hop[2] = swap;
    }
    const uint32_t transformed = (uint32_t)hop[0] | ((uint32_t)hop[1] << 8) |
                                 ((uint32_t)hop[2] << 16) | ((uint32_t)hop[3] << 24);
    return ((uint64_t)serial << 32) | transformed;
}

static void test_sheriff_cfm_models_and_tx(void)
{
    for (uint8_t model = 0; model < 2u; model++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Sheriff CFM");
        params.bit_count = 64;
        params.key_value = sheriff_test_frame(model, 0x10, 0x12345078, 100 + model);
        params.btn = 2;
        TEST_ASSERT_EQUAL_UINT32(231, subghz_sheriff_required_pairs(&params, 1));
        SubGhzRawPair out[231];
        TEST_ASSERT_EQUAL_UINT32(231, subghz_sheriff_encode(&params, out, 231, 1));
        SubGhzSheriffDecoder decoder;
        subghz_sheriff_init(&decoder);
        uint8_t found = 0;
        SubGhzSheriffSignal signal;
        for (uint16_t i = 0; i < 231u; i++) {
            if (subghz_sheriff_feed(&decoder, true, out[i].high_us, &signal))
                found++;
            if (subghz_sheriff_feed(&decoder, false, out[i].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(3, found);
        TEST_ASSERT_EQUAL_HEX32(0x12345078, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(0x20, signal.button);
        TEST_ASSERT_EQUAL_UINT16(101 + model, signal.counter);
        TEST_ASSERT_EQUAL_UINT8(model, signal.model);
    }
}

static uint8_t honda_crc(const uint8_t *data, uint8_t length, uint8_t poly,
                         uint8_t initial, bool reflected)
{
    uint8_t crc = initial;
    for (uint8_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++) {
            if (reflected)
                crc = (crc & 1u) ? (crc >> 1) ^ poly : crc >> 1;
            else
                crc = (crc & 0x80u) ? (crc << 1) ^ poly : crc << 1;
        }
    }
    return crc;
}

static void honda_standard_wire(bool bad_crc)
{
    uint8_t raw[17] = {0x6C, 0x0F, 0x62, 0x08,
                       0xB5, 0x3E, 0xFF, 0x72, 0x21, 0,
                       0x1C, 0x07, 0x5C, 0x48, 0x0D, 0x69, 0};
    raw[16] = honda_crc(raw, 16, 0x2F, 3, false) ^ (bad_crc ? 1u : 0u);
    for (uint8_t i = 0; i < 20u; i++)
        manchester_bit(true, 63);
    for (uint16_t pos = 1; pos <= 135u; pos++)
        manchester_bit(((raw[pos / 8u] >> (7u - pos % 8u)) & 1u) != 0u, 63);
    emit(false, 1000);
}

static void honda_alternate_wire(void)
{
    uint8_t raw[22] = {0x64, 0x28, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC,
                       0xD1, 0xE2, 0xF3, 0x04, 0x15, 0x26, 0x37, 0x48,
                       0x59, 0x6A, 0x7B, 0x8C, 0, 0};
    raw[20] = honda_crc(raw, 20, 0x4D, 0, true);
    for (uint8_t i = 0; i < 12u; i++)
        manchester_bit(true, 63);
    for (uint8_t i = 0; i < 168u; i++)
        manchester_bit(((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u, 63);
    emit(false, 1000);
}

static uint8_t feed_honda_v5(SubGhzHondaV5Decoder *decoder,
                             SubGhzHondaV5Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV5Signal signal;
        if (subghz_honda_v5_feed(decoder, pulses[i].level,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_honda_v5_standard_and_bad_crc(void)
{
    SubGhzHondaV5Decoder decoder;
    subghz_honda_v5_init(&decoder);
    honda_standard_wire(false);
    SubGhzHondaV5Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v5(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x6C0F6208B53EFF72ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xB53EFF72, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x21, signal.button);
    TEST_ASSERT_EQUAL_HEX32(0x1C07, signal.counter);
    TEST_ASSERT_EQUAL_HEX64(0x21001C075C480D69ULL, signal.key2);
    TEST_ASSERT_EQUAL_UINT16(135, signal.bit_count);

    pulse_count = 0;
    subghz_honda_v5_init(&decoder);
    honda_standard_wire(true);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v5(&decoder, &signal));
}

static void test_honda_v5_alternate(void)
{
    SubGhzHondaV5Decoder decoder;
    subghz_honda_v5_init(&decoder);
    honda_alternate_wire();
    SubGhzHondaV5Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v5(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x6428123456789ABCULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(0xD1E2F30415263748ULL, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x26374859, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x6A, signal.button);
    TEST_ASSERT_EQUAL_UINT16(168, signal.bit_count);
}

static void honda_kr_frame(uint8_t raw[15], uint8_t event)
{
    memset(raw, 0, 15u);
    raw[0] = 0x62;
    raw[1] = 0x08;
    raw[2] = 0x8E;
    raw[3] = 0x12;
    raw[4] = 0xA7;
    raw[5] = 0xC4;
    raw[6] = event;
    raw[7] = 0x01;
    raw[8] = 0x02;
    raw[9] = 0xF3;
    raw[10] = 0xDE;
    raw[11] = 0xAD;
    raw[12] = 0xBE;
    raw[13] = 0xEF;
    raw[14] = honda_crc(raw, 14, 0x2F, 0, false);
}

static void honda_kr_wire(const uint8_t raw[15], uint8_t pre, uint16_t half_us)
{
    emit(false, 50000);
    emit(true, half_us);
    for (uint8_t i = 0; i < pre; i++)
        manchester_bit((i & 1u) == 0u, half_us);
    const uint8_t header[2] = {0xEC, 0x0F};
    for (uint8_t i = 0; i < 16u; i++)
        manchester_bit(((header[i / 8u] >> (7u - i % 8u)) & 1u) != 0u, half_us);
    for (uint8_t i = 0; i < 120u; i++)
        manchester_bit(((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u, half_us);
    emit(false, 50000);
}

static uint8_t feed_honda_kr(SubGhzHondaKr5v2x1xDecoder *decoder,
                             SubGhzHondaKr5v2x1xSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaKr5v2x1xSignal signal;
        if (subghz_honda_kr5v2x1x_feed(decoder, pulses[i].level,
                                       pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_honda_kr5v2x1x_exact_tx_rx(void)
{
    uint8_t raw[15];
    honda_kr_frame(raw, 0x21u);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Honda-KR5V2X1X");
    params.bit_count = 120u;
    for (uint8_t i = 0; i < 8u; i++)
        params.key_value = (params.key_value << 8) | raw[i];
    for (uint8_t i = 8; i < 15u; i++)
        params.key2 = (params.key2 << 8) | raw[i];
    params.key2_present = true;
    const uint32_t required = subghz_honda_kr5v2x1x_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_honda_kr5v2x1x_encode(&params, out, 512u, 1u));
    honda_kr_wire(raw, 13u, 60u);
    const uint16_t reference_count = pulse_count;
    TestPulse reference[512];
    memcpy(reference, pulses, sizeof(reference));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us) emit(true, out[i].high_us);
        if (out[i].low_us) emit(false, out[i].low_us);
    }
    const uint16_t common = reference_count < pulse_count ? reference_count : pulse_count;
    for (uint16_t i = 0; i < common; i++) {
        TEST_ASSERT_EQUAL_UINT8(reference[i].level, pulses[i].level);
        TEST_ASSERT_EQUAL_UINT32(reference[i].duration, pulses[i].duration);
    }
    TEST_ASSERT_EQUAL_UINT16(reference_count, pulse_count);
    SubGhzHondaKr5v2x1xDecoder decoder;
    subghz_honda_kr5v2x1x_init(&decoder);
    SubGhzHondaKr5v2x1xSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_honda_kr5v2x1x_feed(&decoder, true,
                                                          out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_honda_kr5v2x1x_feed(&decoder, false,
                                                         out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_HEX32(0x8E12A7C4, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x21, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x02F3, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_honda_kr5v2x1x_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_kr5v2x1x_required_pairs(&params, 1u));
}

static void test_honda_kr5v2x1x_reference_events(void)
{
    static const uint8_t events[] = {0x21, 0x22, 0x24, 0x27, 0x2D, 0x55};
    static const uint8_t pre[] = {13, 20, 47, 30, 13, 13};
    for (uint8_t i = 0; i < sizeof(events); i++) {
        uint8_t raw[15];
        honda_kr_frame(raw, events[i]);
        pulse_count = 0;
        honda_kr_wire(raw, pre[i], 60);
        SubGhzHondaKr5v2x1xDecoder decoder;
        subghz_honda_kr5v2x1x_init(&decoder);
        SubGhzHondaKr5v2x1xSignal signal;
        TEST_ASSERT_EQUAL_UINT8(1, feed_honda_kr(&decoder, &signal));
        uint64_t data = 0;
        uint64_t extra = 0;
        for (uint8_t b = 0; b < 8u; b++)
            data = (data << 8) | raw[b];
        for (uint8_t b = 8; b < 15u; b++)
            extra = (extra << 8) | raw[b];
        TEST_ASSERT_EQUAL_HEX64(data, signal.data);
        TEST_ASSERT_EQUAL_HEX64(extra, signal.extra);
        TEST_ASSERT_EQUAL_HEX32(0x8E12A7C4, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(events[i], signal.button);
        TEST_ASSERT_EQUAL_HEX16(0x02F3, signal.counter);
    }
}

static void test_honda_kr5v2x1x_rejections(void)
{
    uint8_t raw[15];
    honda_kr_frame(raw, 0x22);
    SubGhzHondaKr5v2x1xDecoder decoder;
    SubGhzHondaKr5v2x1xSignal signal;

    uint8_t bad[15];
    memcpy(bad, raw, sizeof(bad));
    bad[9] ^= 0x10;
    honda_kr_wire(bad, 13, 60);
    subghz_honda_kr5v2x1x_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_kr(&decoder, &signal));

    pulse_count = 0;
    honda_kr_wire(raw, 12, 60);
    subghz_honda_kr5v2x1x_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_kr(&decoder, &signal));
    pulse_count = 0;
    honda_kr_wire(raw, 48, 60);
    subghz_honda_kr5v2x1x_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_kr(&decoder, &signal));

    memcpy(bad, raw, sizeof(bad));
    bad[0] = 0x63;
    bad[14] = honda_crc(bad, 14, 0x2F, 0, false);
    pulse_count = 0;
    honda_kr_wire(bad, 13, 60);
    subghz_honda_kr5v2x1x_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_kr(&decoder, &signal));

    pulse_count = 0;
    honda_kr_wire(raw, 13, 100);
    subghz_honda_kr5v2x1x_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_kr(&decoder, &signal));
}

static void test_honda_kr5v2x1x_honda_v5_priority(void)
{
    TEST_ASSERT_LESS_THAN_UINT16(HONDA_KR5V2X1X, HONDA_V5);
    honda_standard_wire(false);
    SubGhzHondaV5Decoder v5;
    SubGhzHondaV5Signal v5_signal;
    subghz_honda_v5_init(&v5);
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v5(&v5, &v5_signal));
    SubGhzHondaKr5v2x1xDecoder kr;
    SubGhzHondaKr5v2x1xSignal kr_signal;
    subghz_honda_kr5v2x1x_init(&kr);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_kr(&kr, &kr_signal));
}

static void mic6sc2_test_frame(uint8_t raw[11], uint32_t encrypted,
                               uint8_t button, uint8_t unknown, uint16_t sequence)
{
    memset(raw, 0, 11u);
    raw[0] = 0x55;
    raw[1] = 0x54;
    raw[2] = encrypted;
    raw[3] = encrypted >> 8;
    raw[4] = encrypted >> 16;
    raw[5] = encrypted >> 24;
    raw[6] = (unknown << 4) | button;
    raw[7] = sequence;
    raw[8] = sequence >> 8;
    for (uint8_t i = 2; i < 9u; i++)
        raw[i] = reverse8(raw[i]);
    raw[9] = 0;
    for (uint8_t i = 2; i < 9u; i++)
        raw[9] ^= raw[i];
}

static void mic6sc2_wire(const uint8_t raw[11], uint8_t bits, uint16_t half_us)
{
    emit(false, 20000);
    emit(true, half_us);
    for (uint8_t i = 1; i < bits; i++)
        manchester_bit(((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u, half_us);
    emit(false, 20000);
}

static uint8_t feed_mic6sc2(SubGhzMic6sc2Decoder *decoder,
                            SubGhzMic6sc2Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMic6sc2Signal signal;
        if (subghz_mic6sc2_feed(decoder, pulses[i].level,
                                pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_mic6sc2_reference_events_and_copies(void)
{
    static const uint8_t buttons[] = {1, 2, 3, 4, 9};
    for (uint8_t i = 0; i < sizeof(buttons); i++) {
        uint8_t raw[11];
        mic6sc2_test_frame(raw, 0x1234ABCD, buttons[i], 6, 0xBEEF);
        pulse_count = 0;
        mic6sc2_wire(raw, 80, 250);
        SubGhzMic6sc2Decoder decoder;
        subghz_mic6sc2_init(&decoder);
        SubGhzMic6sc2Signal signal;
        TEST_ASSERT_EQUAL_UINT8(1, feed_mic6sc2(&decoder, &signal));
        uint64_t data = 0;
        for (uint8_t b = 0; b < 8u; b++)
            data = (data << 8) | raw[b];
        TEST_ASSERT_EQUAL_HEX64(data, signal.data);
        TEST_ASSERT_EQUAL_HEX16(((uint16_t)raw[8] << 8) | raw[9], signal.extra);
        TEST_ASSERT_EQUAL_UINT8(buttons[i], signal.button);
        TEST_ASSERT_EQUAL_HEX16(0xBEEF, signal.counter);
        TEST_ASSERT_EQUAL_UINT16(80, signal.bit_count);
    }

    uint8_t raw[11];
    mic6sc2_test_frame(raw, 0x0BADF00D, 2, 0, 7);
    pulse_count = 0;
    mic6sc2_wire(raw, 80, 250);
    mic6sc2_wire(raw, 80, 250);
    SubGhzMic6sc2Decoder decoder;
    SubGhzMic6sc2Signal signal;
    subghz_mic6sc2_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(2, feed_mic6sc2(&decoder, &signal));
}

static void test_mic6sc2_lengths_and_rejections(void)
{
    uint8_t raw[11];
    mic6sc2_test_frame(raw, 0x1234ABCD, 1, 0, 0x0102);
    mic6sc2_wire(raw, 88, 250);
    SubGhzMic6sc2Decoder decoder;
    SubGhzMic6sc2Signal signal;
    subghz_mic6sc2_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mic6sc2(&decoder, &signal));
    TEST_ASSERT_EQUAL_UINT16(88, signal.bit_count);
    TEST_ASSERT_EQUAL_HEX32(((uint32_t)raw[8] << 16) |
                            ((uint32_t)raw[9] << 8) | raw[10], signal.extra);

    uint8_t bad[11];
    memcpy(bad, raw, sizeof(bad));
    bad[10] = 0x80;
    pulse_count = 0;
    mic6sc2_wire(bad, 81, 250);
    subghz_mic6sc2_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mic6sc2(&decoder, &signal));

    memcpy(bad, raw, sizeof(bad));
    bad[4] ^= 1;
    pulse_count = 0;
    mic6sc2_wire(bad, 80, 250);
    subghz_mic6sc2_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mic6sc2(&decoder, &signal));
    memcpy(bad, raw, sizeof(bad));
    bad[1] = 0x56;
    pulse_count = 0;
    mic6sc2_wire(bad, 80, 250);
    subghz_mic6sc2_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mic6sc2(&decoder, &signal));

    pulse_count = 0;
    mic6sc2_wire(raw, 47, 250);
    subghz_mic6sc2_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mic6sc2(&decoder, &signal));
    pulse_count = 0;
    mic6sc2_wire(raw, 80, 400);
    subghz_mic6sc2_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mic6sc2(&decoder, &signal));
}

static void test_mic6sc2_exact_tx_rx(void)
{
    static const uint8_t lengths[] = {80, 88};
    for (uint8_t variant = 0; variant < 2u; variant++) {
        uint8_t raw[11];
        mic6sc2_test_frame(raw, 0x1234ABCD, 2, 6, 0xBEEF);
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "MIC6SC2-CarRemote");
        params.bit_count = lengths[variant];
        for (uint8_t i = 0; i < 8u; i++)
            params.key_value = (params.key_value << 8) | raw[i];
        for (uint8_t i = 8; i < lengths[variant] / 8u; i++)
            params.key2 = (params.key2 << 8) | raw[i];
        params.key2_present = true;
        const uint32_t required = subghz_mic6sc2_required_pairs(&params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
        SubGhzRawPair out[256];
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_mic6sc2_encode(&params, out, 256u, 1u));
        SubGhzMic6sc2Decoder decoder;
        SubGhzMic6sc2Signal signal;
        subghz_mic6sc2_init(&decoder);
        uint8_t found = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (subghz_mic6sc2_feed(&decoder, true, out[i].high_us, &signal))
                found++;
            if (subghz_mic6sc2_feed(&decoder, false, out[i].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(1u, found);
        TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
        TEST_ASSERT_EQUAL_HEX64(params.key2, signal.extra);
        TEST_ASSERT_EQUAL_HEX16(0xBEEF, signal.counter);
        TEST_ASSERT_EQUAL_UINT8(2u, signal.button);
        TEST_ASSERT_EQUAL_UINT32(0u,
            subghz_mic6sc2_encode(&params, out, required - 1u, 1u));
        params.key2_present = false;
        TEST_ASSERT_EQUAL_UINT32(0u, subghz_mic6sc2_required_pairs(&params, 1u));
    }
}

static void opel_mokka_packet(uint8_t packet[82], uint16_t id,
                              uint8_t event, uint64_t payload);
static void opel_mokka_expected(const uint8_t packet[82], uint64_t *data,
                                uint64_t *extra);

static void test_opel_mokka_exact_tx_rx(void)
{
    uint8_t packet[82];
    opel_mokka_packet(packet, 1074u, 26u, 0x0123456789ABCDEFULL);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Opel-Mokka");
    params.bit_count = 82u;
    opel_mokka_expected(packet, &params.key_value, &params.key2);
    params.key2_present = true;
    const uint32_t required = subghz_opel_mokka_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_opel_mokka_encode(&params, out, 512u, 1u));
    SubGhzOpelMokkaDecoder decoder;
    subghz_opel_mokka_init(&decoder);
    SubGhzOpelMokkaSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_opel_mokka_feed(&decoder, true,
                                                      out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_opel_mokka_feed(&decoder, false,
                                                     out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_UINT16(1074u, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(26u, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_opel_mokka_encode(&params, out, required - 1u, 1u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_opel_mokka_required_pairs(&params, 1u));
}

static void opel_mokka_packet(uint8_t packet[82], uint16_t id,
                              uint8_t event, uint64_t payload)
{
    uint8_t pos = 0;
    packet[pos++] = 1;
    for (int8_t i = 10; i >= 0; i--)
        packet[pos++] = (id >> i) & 1u;
    for (int8_t i = 4; i >= 0; i--)
        packet[pos++] = (event >> i) & 1u;
    for (int8_t i = 63; i >= 0; i--)
        packet[pos++] = (payload >> i) & 1u;
    packet[pos++] = 1;
    TEST_ASSERT_EQUAL_UINT8(82, pos);
}

static void opel_mokka_message(uint8_t row[269], const uint8_t first[82],
                               const uint8_t second[82])
{
    memset(row, 0, 269u);
    memcpy(row + 89, first, 82u);
    memcpy(row + 186, second, 82u);
}

static void opel_mokka_wire(const uint8_t *row, uint16_t bits)
{
    emit(false, 30000);
    emit(true, 100);
    for (uint16_t i = 1; i < bits; i++)
        manchester_bit(row[i] != 0u, 100);
    emit(false, 30000);
}

static uint8_t feed_opel_mokka(SubGhzOpelMokkaDecoder *decoder,
                               SubGhzOpelMokkaSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzOpelMokkaSignal signal;
        if (subghz_opel_mokka_feed(decoder, pulses[i].level,
                                   pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void opel_mokka_expected(const uint8_t packet[82], uint64_t *data,
                                uint64_t *extra)
{
    *data = 0;
    *extra = 0;
    for (uint8_t i = 0; i < 64u; i++)
        *data = (*data << 1) | packet[i];
    for (uint8_t i = 64; i < 82u; i++)
        *extra = (*extra << 1) | packet[i];
}

static void test_opel_mokka_documented_and_variants(void)
{
    static const char *documented_payload =
        "0000010100011111101001100000010100101011001000011100100101010110";
    uint64_t documented = 0;
    for (const char *p = documented_payload; *p; p++)
        documented = (documented << 1) | (*p == '1');
    const uint16_t ids[] = {1074, 1, 0x7FF, 0x2AA};
    const uint8_t events[] = {26, 26, 3, 31};
    const uint64_t payloads[] = {documented, 0xDEADBEEF01234567ULL, 0, UINT64_MAX};
    for (uint8_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
        uint8_t packet[82];
        uint8_t row[269];
        opel_mokka_packet(packet, ids[i], events[i], payloads[i]);
        opel_mokka_message(row, packet, packet);
        pulse_count = 0;
        opel_mokka_wire(row, 268);
        SubGhzOpelMokkaDecoder decoder;
        subghz_opel_mokka_init(&decoder);
        SubGhzOpelMokkaSignal signal;
        TEST_ASSERT_EQUAL_UINT8(1, feed_opel_mokka(&decoder, &signal));
        uint64_t data;
        uint64_t extra;
        opel_mokka_expected(packet, &data, &extra);
        TEST_ASSERT_EQUAL_HEX64(data, signal.data);
        TEST_ASSERT_EQUAL_HEX64(extra, signal.extra);
        TEST_ASSERT_EQUAL_UINT16(ids[i], signal.serial);
        TEST_ASSERT_EQUAL_UINT8(events[i], signal.button);
    }
}

static void test_opel_mokka_rejections(void)
{
    uint8_t first[82];
    uint8_t second[82];
    uint8_t row[269];
    opel_mokka_packet(first, 1074, 26, 0x0123456789ABCDEFULL);
    opel_mokka_message(row, first, first);
    SubGhzOpelMokkaDecoder decoder;
    SubGhzOpelMokkaSignal signal;

    opel_mokka_packet(second, 1075, 26, 0);
    opel_mokka_message(row, first, second);
    opel_mokka_wire(row, 268);
    subghz_opel_mokka_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_mokka(&decoder, &signal));

    opel_mokka_packet(first, 0, 3, 0);
    opel_mokka_message(row, first, first);
    pulse_count = 0;
    opel_mokka_wire(row, 268);
    subghz_opel_mokka_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_mokka(&decoder, &signal));

    opel_mokka_packet(first, 1074, 26, 0x0123456789ABCDEFULL);
    opel_mokka_message(row, first, first);
    pulse_count = 0;
    opel_mokka_wire(row + 1, 267);
    subghz_opel_mokka_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_mokka(&decoder, &signal));

    uint8_t longer[269];
    longer[0] = 0;
    memcpy(longer + 1, row, 268u);
    pulse_count = 0;
    opel_mokka_wire(longer, 269);
    subghz_opel_mokka_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_mokka(&decoder, &signal));

    row[40] = 1;
    pulse_count = 0;
    opel_mokka_wire(row, 268);
    subghz_opel_mokka_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_mokka(&decoder, &signal));

    row[40] = 0;
    pulse_count = 0;
    opel_mokka_wire(row, 268);
    for (uint16_t i = pulse_count / 2u; i < pulse_count; i++) {
        if (!pulses[i].level && pulses[i].duration < 1000u) {
            pulses[i].duration = 1100;
            break;
        }
    }
    subghz_opel_mokka_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_mokka(&decoder, &signal));
}

static void siemens_payload(uint8_t raw[12], uint32_t id, uint8_t button,
                            uint16_t sequence, uint32_t encrypted)
{
    raw[0] = id;
    raw[1] = id >> 8;
    raw[2] = id >> 16;
    raw[3] = id >> 24;
    raw[4] = button;
    raw[5] = sequence >> 8;
    raw[6] = sequence;
    raw[7] = encrypted;
    raw[8] = encrypted >> 8;
    raw[9] = encrypted >> 16;
    raw[10] = encrypted >> 24;
    raw[11] = 0;
    for (uint8_t i = 0; i < 11u; i++)
        raw[11] ^= raw[i];
}

static uint16_t siemens_row(uint8_t *row, const uint8_t *lead,
                            uint8_t lead_count, const uint8_t raw[12],
                            uint8_t tail_count)
{
    uint16_t pos = 0;
    row[pos++] = 0;
    for (uint8_t i = 0; i < lead_count; i++)
        row[pos++] = lead[i];
    for (int8_t i = 15; i >= 0; i--)
        row[pos++] = (0x6001u >> i) & 1u;
    for (uint8_t i = 0; i < 96u; i++)
        row[pos++] = (raw[i / 8u] >> (7u - i % 8u)) & 1u;
    for (uint8_t i = 0; i < tail_count; i++)
        row[pos++] = (i & 1u) != 0u;
    return pos;
}

static void siemens_wire(const uint8_t *row, uint16_t bits)
{
    emit(false, 20000);
    emit(true, 220);
    for (uint16_t i = 1; i < bits; i++)
        manchester_bit(row[i] != 0u, 220);
    emit(false, 20000);
}

static uint8_t feed_siemens(SubGhzSiemens5wy72xxDecoder *decoder,
                            SubGhzSiemens5wy72xxSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSiemens5wy72xxSignal signal;
        if (subghz_siemens_5wy72xx_feed(decoder, pulses[i].level,
                                        pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_siemens_5wy72xx_recorded_frame_and_buttons(void)
{
    uint8_t raw[12];
    uint8_t row[180];
    siemens_payload(raw, 0x8D221B7A, 4, 977, 0xD116471E);
    const uint8_t lead[] = {1, 0, 1, 0};
    const uint16_t count = siemens_row(row, lead, sizeof(lead), raw, 1);
    row[count - 1u] = 1;
    siemens_wire(row, count);
    SubGhzSiemens5wy72xxDecoder decoder;
    SubGhzSiemens5wy72xxSignal signal;
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_siemens(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x8D221B7A, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(4, signal.button);
    TEST_ASSERT_EQUAL_UINT16(977, signal.counter);
    TEST_ASSERT_EQUAL_HEX64(0x7A1B228D0403D11EULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x4716D186, signal.extra);

    static const uint8_t buttons[] = {1, 2, 3, 4, 7, 8, 0x10, 0x20, 0x3F, 0x40, 0};
    for (uint8_t i = 0; i < sizeof(buttons); i++) {
        siemens_payload(raw, 0x01020304, buttons[i], 0xBEEF, 0x5555AAAA);
        const uint16_t n = siemens_row(row, NULL, 0, raw, 0);
        pulse_count = 0;
        siemens_wire(row, n);
        subghz_siemens_5wy72xx_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, feed_siemens(&decoder, &signal));
        TEST_ASSERT_EQUAL_UINT8(buttons[i], signal.button);
    }

    const uint16_t trailing = siemens_row(row, NULL, 0, raw, 30);
    pulse_count = 0;
    siemens_wire(row, trailing);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_siemens(&decoder, &signal));
}

static void test_siemens_5wy72xx_gates_and_rejections(void)
{
    uint8_t raw[12];
    uint8_t row[180];
    siemens_payload(raw, 0x8D221B7A, 4, 977, 0xD116471E);
    SubGhzSiemens5wy72xxDecoder decoder;
    SubGhzSiemens5wy72xxSignal signal;

    uint8_t bad[12];
    memcpy(bad, raw, sizeof(bad));
    bad[6] ^= 0x10;
    uint16_t count = siemens_row(row, NULL, 0, bad, 0);
    siemens_wire(row, count);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));

    memset(bad, 0, sizeof(bad));
    count = siemens_row(row, NULL, 0, bad, 0);
    pulse_count = 0;
    siemens_wire(row, count);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));
    memset(bad, 0xFF, sizeof(bad));
    count = siemens_row(row, NULL, 0, bad, 0);
    pulse_count = 0;
    siemens_wire(row, count);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));

    count = siemens_row(row, NULL, 0, raw, 0);
    pulse_count = 0;
    siemens_wire(row, 112);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));
    row[2] = 0;
    pulse_count = 0;
    siemens_wire(row, count);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));

    uint8_t lead[24];
    for (uint8_t i = 0; i < sizeof(lead); i++)
        lead[i] = i % 3u == 0u;
    count = siemens_row(row, lead, 23, raw, 0);
    pulse_count = 0;
    siemens_wire(row, count);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_siemens(&decoder, &signal));
    count = siemens_row(row, lead, 24, raw, 0);
    pulse_count = 0;
    siemens_wire(row, count);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));

    uint32_t encrypted = 0;
    do {
        siemens_payload(raw, 0x8D221B7A, 4, 977, encrypted++);
    } while (raw[11] != 0u || (raw[10] & 3u) != 0u);
    count = siemens_row(row, lead, 10, raw, 0);
    pulse_count = 0;
    siemens_wire(row, count);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_siemens(&decoder, &signal));
    TEST_ASSERT_EQUAL_UINT16(123, count);
    pulse_count = 0;
    siemens_wire(row, count - 10u);
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));

    siemens_payload(raw, 0x8D221B7A, 4, 977, 0xD116471E);
    count = siemens_row(row, NULL, 0, raw, 0);
    pulse_count = 0;
    siemens_wire(row, count);
    for (uint16_t i = 1; i < pulse_count; i++) {
        if (!pulses[i].level && pulses[i].duration < 10000u) {
            pulses[i].duration = 10001;
            break;
        }
    }
    subghz_siemens_5wy72xx_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_siemens(&decoder, &signal));
}

static void test_siemens_5wy72xx_exact_tx_rx(void)
{
    uint8_t raw[12];
    siemens_payload(raw, 0x8D221B7A, 4, 977, 0xD116471E);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Siemens-5WY72XX");
    params.bit_count = 96u;
    for (uint8_t i = 0; i < 8u; i++)
        params.key_value = (params.key_value << 8) | raw[i];
    for (uint8_t i = 8; i < 12u; i++)
        params.key2 = (params.key2 << 8) | raw[i];
    params.key2_present = true;
    const uint32_t required = subghz_siemens_5wy72xx_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_siemens_5wy72xx_encode(&params, out, 256u, 1u));
    SubGhzSiemens5wy72xxDecoder decoder;
    SubGhzSiemens5wy72xxSignal signal;
    subghz_siemens_5wy72xx_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_siemens_5wy72xx_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_siemens_5wy72xx_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_HEX32(0x8D221B7A, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(4u, signal.button);
    TEST_ASSERT_EQUAL_UINT16(977u, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_siemens_5wy72xx_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_siemens_5wy72xx_required_pairs(&params, 1u));
}

static void alps_frame(uint8_t raw[10], uint32_t id, uint8_t button,
                       uint8_t low, uint16_t sequence, uint8_t tail)
{
    raw[0] = 0x55;
    raw[1] = id >> 24;
    raw[2] = id >> 16;
    raw[3] = id >> 8;
    raw[4] = id;
    raw[5] = (button << 4) | low;
    raw[6] = raw[5];
    raw[7] = sequence >> 8;
    raw[8] = sequence;
    raw[9] = tail << 4;
}

static void alps_wire(const uint8_t raw[10], uint8_t bits, uint16_t half_us)
{
    for (uint8_t i = 0; i < 200u; i++) {
        emit(true, half_us);
        emit(false, i == 199u ? 2500u : half_us);
    }
    emit(true, half_us);
    for (uint8_t i = 1; i < bits; i++)
        manchester_bit(((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u, half_us);
    emit(false, 80000);
}

static uint8_t feed_alps(SubGhzAlpsFwb1u545Decoder *decoder,
                         SubGhzAlpsFwb1u545Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAlpsFwb1u545Signal signal;
        if (subghz_alps_fwb1u545_feed(decoder, pulses[i].level,
                                      pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_alps_fwb1u545_buttons_and_timing(void)
{
    static const uint8_t buttons[] = {0xE, 0xC, 0x5, 0x1, 0x7};
    for (uint8_t i = 0; i < sizeof(buttons); i++) {
        uint8_t raw[10];
        alps_frame(raw, 0x4817E61E, buttons[i], 3, 34788, 0xA);
        pulse_count = 0;
        alps_wire(raw, 76, 500);
        SubGhzAlpsFwb1u545Decoder decoder;
        SubGhzAlpsFwb1u545Signal signal;
        subghz_alps_fwb1u545_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, feed_alps(&decoder, &signal));
        uint64_t data = 0;
        for (uint8_t b = 0; b < 8u; b++)
            data = (data << 8) | raw[b];
        TEST_ASSERT_EQUAL_HEX64(data, signal.data);
        TEST_ASSERT_EQUAL_HEX16(0xE4A, signal.extra);
        TEST_ASSERT_EQUAL_HEX32(0x4817E61E, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(buttons[i], signal.button);
        TEST_ASSERT_EQUAL_UINT16(34788, signal.counter);
    }

    const uint16_t timings[] = {420, 500, 580};
    for (uint8_t i = 0; i < 3u; i++) {
        uint8_t raw[10];
        alps_frame(raw, 0x01020304, 1, 0, 7, 0);
        pulse_count = 0;
        alps_wire(raw, 76, timings[i]);
        SubGhzAlpsFwb1u545Decoder decoder;
        SubGhzAlpsFwb1u545Signal signal;
        subghz_alps_fwb1u545_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, feed_alps(&decoder, &signal));
        TEST_ASSERT_EQUAL_HEX32(0x01020304, signal.serial);
    }
}

static void test_alps_fwb1u545_rejections(void)
{
    uint8_t raw[10];
    alps_frame(raw, 0x4817E61E, 0xE, 0, 1, 0);
    SubGhzAlpsFwb1u545Decoder decoder;
    SubGhzAlpsFwb1u545Signal signal;

    uint8_t bad[10];
    memcpy(bad, raw, sizeof(bad));
    bad[6] ^= 1;
    alps_wire(bad, 76, 500);
    subghz_alps_fwb1u545_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_alps(&decoder, &signal));
    memcpy(bad, raw, sizeof(bad));
    bad[0] ^= 1;
    pulse_count = 0;
    alps_wire(bad, 76, 500);
    subghz_alps_fwb1u545_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_alps(&decoder, &signal));

    alps_frame(bad, 0, 0xE, 0, 1, 0);
    pulse_count = 0;
    alps_wire(bad, 76, 500);
    subghz_alps_fwb1u545_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_alps(&decoder, &signal));
    alps_frame(bad, 0xFFFFFFFF, 0xE, 0, 1, 0);
    pulse_count = 0;
    alps_wire(bad, 76, 500);
    subghz_alps_fwb1u545_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_alps(&decoder, &signal));

    pulse_count = 0;
    alps_wire(raw, 75, 500);
    subghz_alps_fwb1u545_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_alps(&decoder, &signal));
    memcpy(bad, raw, sizeof(bad));
    bad[9] |= 0x80;
    pulse_count = 0;
    alps_wire(bad, 77, 500);
    subghz_alps_fwb1u545_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_alps(&decoder, &signal));

    pulse_count = 0;
    alps_wire(raw, 76, 500);
    for (uint16_t i = 400u; i < pulse_count; i++) {
        if (!pulses[i].level && pulses[i].duration < 1500u) {
            pulses[i].duration = 1600;
            break;
        }
    }
    subghz_alps_fwb1u545_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_alps(&decoder, &signal));
}

static void test_alps_fwb1u545_exact_tx_rx(void)
{
    uint8_t raw[10];
    alps_frame(raw, 0x4817E61E, 0xE, 3, 34788, 0xA);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Alps-FWB1U545");
    params.bit_count = 76u;
    for (uint8_t i = 0; i < 8u; i++)
        params.key_value = (params.key_value << 8) | raw[i];
    params.key2 = 0xE4Au;
    params.key2_present = true;
    const uint32_t required = subghz_alps_fwb1u545_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(320u, required);
    SubGhzRawPair out[320];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_alps_fwb1u545_encode(&params, out, 320u, 1u));
    SubGhzAlpsFwb1u545Decoder decoder;
    SubGhzAlpsFwb1u545Signal signal;
    subghz_alps_fwb1u545_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_alps_fwb1u545_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_alps_fwb1u545_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX16(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_HEX32(0x4817E61E, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0xE, signal.button);
    TEST_ASSERT_EQUAL_UINT16(34788u, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_alps_fwb1u545_encode(&params, out, required - 1u, 1u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_alps_fwb1u545_required_pairs(&params, 1u));
}

static uint8_t code_alarm_row(uint8_t row[61], uint64_t data, bool last)
{
    memset(row, 0, 61u);
    for (uint8_t i = 0; i < 40u; i++)
        row[19u + i] = (data >> (39u - i)) & 1u;
    row[59] = last;
    return 60;
}

static void code_alarm_wire(const uint8_t *row, uint8_t bits)
{
    emit(true, 550);
    for (uint8_t i = 1; i < bits; i++)
        manchester_bit(row[i] != 0u, 550);
    emit(false, 5000);
}

static uint8_t feed_code_alarm(SubGhzCodeAlarmDecoder *decoder,
                               SubGhzCodeAlarmSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzCodeAlarmSignal signal;
        if (subghz_code_alarm_feed(decoder, pulses[i].level,
                                   pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_code_alarm_recorded_lock_and_buttons(void)
{
    const uint64_t lock = 0x657E65FD7CULL;
    uint8_t row[61];
    code_alarm_row(row, lock, false);
    code_alarm_wire(row, 60);
    SubGhzCodeAlarmDecoder decoder;
    SubGhzCodeAlarmSignal signal;
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_code_alarm(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(lock << 1, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xB1B988, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(6, signal.button);

    for (uint8_t button = 0; button < 16u; button++) {
        const uint64_t data = (lock & ~(0xFULL << 36)) | ((uint64_t)button << 36);
        code_alarm_row(row, data, true);
        pulse_count = 0;
        code_alarm_wire(row, 60);
        subghz_code_alarm_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, feed_code_alarm(&decoder, &signal));
        TEST_ASSERT_EQUAL_UINT8(button, signal.button);
        TEST_ASSERT_EQUAL_HEX64((data << 1) | 1u, signal.data);
    }
}

static void test_code_alarm_exact_tx_rx(void)
{
    const uint64_t lock = 0x657E65FD7CULL;
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "CodeAlarm-FRDPC2002");
    params.bit_count = 60u;
    params.key_value = lock << 1;
    const uint32_t required = subghz_code_alarm_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(61u, required);
    SubGhzRawPair out[61];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_code_alarm_encode(&params, out, 61u, 1u));
    uint8_t row[61];
    code_alarm_row(row, lock, false);
    code_alarm_wire(row, 60);
    const uint16_t reference_count = pulse_count;
    TestPulse reference[128];
    memcpy(reference, pulses, sizeof(reference));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us) emit(true, out[i].high_us);
        if (out[i].low_us) emit(false, out[i].low_us);
    }
    const uint16_t common_count = reference_count < pulse_count
        ? reference_count : pulse_count;
    for (uint16_t i = 0; i < common_count; i++) {
        TEST_ASSERT_EQUAL_UINT8(reference[i].level, pulses[i].level);
        TEST_ASSERT_EQUAL_UINT32(reference[i].duration, pulses[i].duration);
    }
    TEST_ASSERT_EQUAL_UINT16(reference_count, pulse_count);
    SubGhzCodeAlarmDecoder decoder;
    SubGhzCodeAlarmSignal signal;
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_code_alarm(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xB1B988, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(6, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_code_alarm_encode(&params, out, required - 1u, 1u));
    params.key_value = 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_code_alarm_required_pairs(&params, 1u));
}

static void test_code_alarm_rejections(void)
{
    const uint64_t lock = 0x657E65FD7CULL;
    uint8_t row[61];
    code_alarm_row(row, lock, false);
    SubGhzCodeAlarmDecoder decoder;
    SubGhzCodeAlarmSignal signal;

    row[9] = 1;
    code_alarm_wire(row, 60);
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_code_alarm(&decoder, &signal));
    code_alarm_row(row, 0, false);
    pulse_count = 0;
    code_alarm_wire(row, 60);
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_code_alarm(&decoder, &signal));
    code_alarm_row(row, 0xFFFFFFFFFFULL, true);
    pulse_count = 0;
    code_alarm_wire(row, 60);
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_code_alarm(&decoder, &signal));

    code_alarm_row(row, lock, false);
    pulse_count = 0;
    code_alarm_wire(row, 59);
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_code_alarm(&decoder, &signal));
    row[60] = 1;
    pulse_count = 0;
    code_alarm_wire(row, 61);
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_code_alarm(&decoder, &signal));

    pulse_count = 0;
    code_alarm_wire(row, 60);
    for (uint16_t i = 0; i + 1u < pulse_count; i++) {
        if (pulses[i].level) {
            pulses[i].duration = 1300;
            break;
        }
    }
    subghz_code_alarm_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_code_alarm(&decoder, &signal));
}

static uint64_t astrostart_frame(uint8_t button, uint32_t id)
{
    uint8_t raw[7] = {button, (uint8_t)~button,
                      id >> 24, id >> 16, id >> 8, id, 0};
    uint8_t checksum = 0;
    for (uint8_t i = 2; i < 6u; i++)
        checksum = (checksum + (raw[i] >> 4) + (raw[i] & 0x0Fu)) & 0x0Fu;
    raw[6] = checksum << 4;
    uint64_t aligned = 0;
    for (uint8_t i = 0; i < 7u; i++)
        aligned = (aligned << 8) | raw[i];
    return aligned >> 4;
}

static void astrostart_wire(uint64_t data, uint32_t zero, uint32_t one,
                            uint32_t end, uint32_t pulse)
{
    for (int8_t i = 51; i >= 0; i--) {
        emit(true, pulse);
        emit(false, ((data >> i) & 1u) ? one : zero);
    }
    emit(true, pulse);
    emit(false, end);
}

static uint8_t feed_astrostart(SubGhzAstrostartDecoder *decoder,
                               SubGhzAstrostartSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAstrostartSignal signal;
        if (subghz_astrostart_feed(decoder, pulses[i].level,
                                   pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_astrostart_recorded_frame_and_buttons(void)
{
    const uint64_t lock = astrostart_frame(0x2B, 0x3410DE88);
    TEST_ASSERT_EQUAL_HEX64(0x02BD43410DE883ULL, lock);
    astrostart_wire(lock, 300, 500, 10000, 100);
    SubGhzAstrostartDecoder decoder;
    SubGhzAstrostartSignal signal;
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_astrostart(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(lock, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x3410DE88, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x2B, signal.button);

    static const uint8_t buttons[] = {
        0x2B, 0x03, 0x27, 0x0F, 0x35, 0x37, 0x1F, 0x0D, 0x25,
        0x15, 0x2D, 0x13, 0x33, 0x3D, 0x3B, 0x2F, 0x1D, 0x17,
        0x23, 0x07, 0x0B, 0x3B, 0x3F, 0x00, 0xFF,
    };
    for (uint8_t i = 0; i < sizeof(buttons); i++) {
        const uint64_t data = astrostart_frame(buttons[i], 0x0410DE88);
        pulse_count = 0;
        astrostart_wire(data, 326, 526, 20000, 100);
        subghz_astrostart_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, feed_astrostart(&decoder, &signal));
        TEST_ASSERT_EQUAL_UINT8(buttons[i], signal.button);
    }
}

static void test_astrostart_gap_windows_and_rejections(void)
{
    const uint64_t data = astrostart_frame(0x13, 0x3410DE88);
    SubGhzAstrostartDecoder decoder;
    SubGhzAstrostartSignal signal;
    astrostart_wire(data, 247, 447, 10000, 100);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_astrostart(&decoder, &signal));
    pulse_count = 0;
    astrostart_wire(data, 405, 540, 10000, 100);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_astrostart(&decoder, &signal));
    pulse_count = 0;
    astrostart_wire(data, 246, 526, 10000, 100);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_astrostart(&decoder, &signal));
    pulse_count = 0;
    astrostart_wire(data, 326, 446, 10000, 100);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_astrostart(&decoder, &signal));

    pulse_count = 0;
    astrostart_wire(data, 326, 526, 10000, 100);
    for (uint16_t i = pulse_count; i-- > 0u;) {
        if (!pulses[i].level && pulses[i].duration == 526u) {
            pulses[i].duration = 560;
            break;
        }
    }
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_astrostart(&decoder, &signal));

    uint64_t bad = data ^ (1ULL << 42);
    pulse_count = 0;
    astrostart_wire(bad, 326, 526, 10000, 100);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_astrostart(&decoder, &signal));
    bad = data ^ (1ULL << 21);
    pulse_count = 0;
    astrostart_wire(bad, 326, 526, 10000, 100);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_astrostart(&decoder, &signal));

    pulse_count = 0;
    for (int8_t i = 51; i >= 1; i--) {
        emit(true, 100);
        emit(false, ((data >> i) & 1u) ? 526u : 326u);
    }
    emit(true, 100);
    emit(false, 10000);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_astrostart(&decoder, &signal));

    pulse_count = 0;
    emit(true, 100);
    emit(false, 200);
    astrostart_wire(data, 326, 526, 10000, 100);
    subghz_astrostart_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_astrostart(&decoder, &signal));
}

static void test_astrostart_three_copy_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Astrostart-2000");
    params.bit_count = 52;
    params.key_value = astrostart_frame(0x13, 0x1234ABCD);
    TEST_ASSERT_EQUAL_UINT32(159, subghz_astrostart_required_pairs(&params, 1));
    SubGhzRawPair out[159];
    TEST_ASSERT_EQUAL_UINT32(159, subghz_astrostart_encode(&params, out, 159, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_astrostart_encode(&params, out, 158, 1));
    params.key_value ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_astrostart_required_pairs(&params, 1));
    params.key_value ^= 1u;

    SubGhzAstrostartDecoder decoder;
    SubGhzAstrostartSignal signal;
    subghz_astrostart_init(&decoder);
    uint8_t found = 0;
    for (uint16_t copy = 0; copy < 3u; copy++) {
        for (uint16_t i = 0; i < 52u; i++) {
            const uint16_t pos = copy * 53u + i;
            TEST_ASSERT_EQUAL_UINT32(326, out[pos].high_us);
            const bool bit = (params.key_value >> (51 - i)) & 1u;
            TEST_ASSERT_EQUAL_UINT32(bit ? 526u : 326u, out[pos].low_us);
            if (subghz_astrostart_feed(&decoder, true, out[pos].high_us, &signal))
                found++;
            if (subghz_astrostart_feed(&decoder, false, out[pos].low_us, &signal))
                found++;
        }
        const uint16_t end = copy * 53u + 52u;
        TEST_ASSERT_EQUAL_UINT32(326, out[end].high_us);
        TEST_ASSERT_EQUAL_UINT32(2000, out[end].low_us);
        if (subghz_astrostart_feed(&decoder, true, out[end].high_us, &signal))
            found++;
        if (subghz_astrostart_feed(&decoder, false, out[end].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX32(0x1234ABCD, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x13, signal.button);
}

static uint64_t chrysler_car_packet(uint32_t id, uint8_t b4,
                                    bool bad_checksum)
{
    uint8_t raw[6] = {id >> 24, id >> 16, id >> 8, id, b4, 0};
    for (uint8_t i = 0; i < 5u; i++)
        raw[5] += raw[i];
    if (bad_checksum)
        raw[5] = 0x12;
    uint64_t wire = 0;
    for (uint8_t i = 0; i < 6u; i++)
        wire = (wire << 8) | (uint8_t)~reverse8(raw[i]);
    return wire;
}

static void chrysler_car_bit(bool bit)
{
    emit(true, bit ? 330u : 650u);
    emit(false, bit ? 3830u : 3510u);
}

static void chrysler_car_press(uint64_t first, uint8_t first_bits,
                               uint64_t second, uint8_t second_bits)
{
    emit(true, 7377);
    emit(false, 4128);
    for (uint8_t i = 0; i < 25u; i++) {
        emit(true, 325);
        emit(false, i == 24u ? 16300u : 3835u);
    }
    for (uint8_t i = 0; i < first_bits; i++)
        chrysler_car_bit(((first >> (47u - i)) & 1u) != 0u);
    chrysler_car_bit(true);
    pulses[pulse_count - 1u].duration = 16290;
    for (uint8_t i = 0; i < second_bits; i++)
        chrysler_car_bit(((second >> (47u - i)) & 1u) != 0u);
    pulses[pulse_count - 1u].duration = 80000;
}

static uint8_t feed_chrysler_car(SubGhzChryslerCarDecoder *decoder,
                                 SubGhzChryslerCarSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzChryslerCarSignal signal;
        if (subghz_chrysler_car_feed(decoder, pulses[i].level,
                                     pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_chrysler_car_recorded_two_packet_press(void)
{
    const uint64_t packet = chrysler_car_packet(0x401A7FED, 0x20, false);
    TEST_ASSERT_EQUAL_HEX64(0xFDA70148FB98ULL, packet);
    chrysler_car_press(packet, 48, packet, 48);
    SubGhzChryslerCarDecoder decoder;
    SubGhzChryslerCarSignal signal;
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(2, feed_chrysler_car(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(packet, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x401A7FED, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
}

static void test_chrysler_car_button_and_multipress_rules(void)
{
    static const uint8_t b4[] = {0x10, 0x20, 0x40, 0x34, 0x74,
                                 0x30, 0x14, 0x00, 0x04, 0x80, 0x9B};
    static const bool valid[] = {true, true, true, true, true,
                                 false, false, false, false, false, true};
    for (uint8_t i = 0; i < sizeof(b4); i++) {
        const uint64_t packet = chrysler_car_packet(0x40FC4ACD, b4[i], false);
        pulse_count = 0;
        chrysler_car_press(packet, 48, packet, 48);
        SubGhzChryslerCarDecoder decoder;
        SubGhzChryslerCarSignal signal;
        subghz_chrysler_car_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(valid[i] ? 2 : 0,
                                feed_chrysler_car(&decoder, &signal));
    }
}

static void test_chrysler_car_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Chrysler-CarRemote");
    params.bit_count = 48u;
    params.key_value = chrysler_car_packet(0x401A7FED, 0x20, false);
    TEST_ASSERT_EQUAL_UINT32(123u, subghz_chrysler_car_required_pairs(&params, 1u));
    SubGhzRawPair out[123];
    TEST_ASSERT_EQUAL_UINT32(123u,
        subghz_chrysler_car_encode(&params, out, 123u, 1u));
    TEST_ASSERT_EQUAL_UINT32(7377u, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(4128u, out[0].low_us);
    TEST_ASSERT_EQUAL_UINT32(16300u, out[25].low_us);
    TEST_ASSERT_EQUAL_UINT32(16290u, out[74].low_us);
    TEST_ASSERT_EQUAL_UINT32(80000u, out[122].low_us);
    pulse_count = 0;
    for (uint8_t i = 0; i < 123u; i++) {
        emit(true, out[i].high_us);
        emit(false, out[i].low_us);
    }
    SubGhzChryslerCarDecoder decoder;
    SubGhzChryslerCarSignal signal;
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(2, feed_chrysler_car(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x401A7FED, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_chrysler_car_encode(&params, out, 122u, 1u));
    params.key_value ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_chrysler_car_required_pairs(&params, 1u));
    params.bit_count = 49u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_chrysler_car_required_pairs(&params, 1u));
}

static void test_chrysler_car_rejections_and_row_recovery(void)
{
    const uint64_t good = chrysler_car_packet(0x403F7033, 0x40, false);
    const uint64_t bad = chrysler_car_packet(0x403F7033, 0x40, true);
    chrysler_car_press(bad, 48, bad, 48);
    SubGhzChryslerCarDecoder decoder;
    SubGhzChryslerCarSignal signal;
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_chrysler_car(&decoder, &signal));
    pulse_count = 0;
    chrysler_car_press(bad, 48, good, 48);
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_chrysler_car(&decoder, &signal));
    pulse_count = 0;
    chrysler_car_press(good, 46, good, 47);
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_chrysler_car(&decoder, &signal));

    pulse_count = 0;
    chrysler_car_press(good, 48, good, 48);
    pulses[120].duration = 200;
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_chrysler_car(&decoder, &signal));
    pulse_count = 0;
    chrysler_car_press(good, 48, good, 48);
    pulses[120].duration = 500;
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_chrysler_car(&decoder, &signal));
    pulse_count = 0;
    chrysler_car_press(good, 48, good, 48);
    pulses[149].duration = 17501;
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(2, feed_chrysler_car(&decoder, &signal));
    pulse_count = 0;
    chrysler_car_press(good, 48, good, 48);
    pulses[181].duration = 17501;
    subghz_chrysler_car_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_chrysler_car(&decoder, &signal));
}

static uint64_t compustar_frame(uint16_t id, uint8_t button)
{
    return (uint64_t)id << 19 | 7ULL << 16 |
           (uint64_t)(uint8_t)~button << 8 | button;
}

static void compustar_press(const uint64_t *rows, const uint8_t *bits,
                            uint8_t row_count)
{
    for (uint8_t r = 0; r < row_count; r++) {
        for (uint8_t s = 0; s < 3u; s++) {
            emit(true, 1470);
            emit(false, 1495);
        }
        for (uint8_t i = 0; i < bits[r]; i++) {
            const bool bit = (rows[r] >> (bits[r] - 1u - i)) & 1u;
            emit(true, bit ? 720u : 1090u);
            emit(false, bit ? 760u : 1140u);
        }
    }
    pulses[pulse_count - 1u].duration = 10000;
}

static uint8_t feed_compustar(SubGhzCompustarDecoder *decoder,
                              SubGhzCompustarSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzCompustarSignal signal;
        if (subghz_compustar_feed(decoder, pulses[i].level,
                                  pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_compustar_recorded_lock_and_duplicate_suppression(void)
{
    uint64_t rows[8];
    uint8_t bits[8];
    for (uint8_t i = 0; i < 8u; i++) {
        rows[i] = compustar_frame(0x9EB4, 0x0F);
        bits[i] = 35;
    }
    compustar_press(rows, bits, 8);
    SubGhzCompustarDecoder decoder;
    SubGhzCompustarSignal signal;
    subghz_compustar_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_compustar(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x4F5A7F00FULL, signal.data);
    TEST_ASSERT_EQUAL_HEX16(0x9EB4, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0F, signal.button);

    pulse_count = 0;
    compustar_press(rows, bits, 2);
    compustar_press(rows, bits, 2);
    subghz_compustar_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(2, feed_compustar(&decoder, &signal));
}

static void test_compustar_secondary_mode_batches(void)
{
    const uint64_t u = compustar_frame(0x9EB4, 0x87);
    const uint64_t t = compustar_frame(0x9EB4, 0x82);
    const uint64_t s = compustar_frame(0x9EB4, 0x84);
    const uint64_t rows[] = {u, u, t, t, 0x1F, t, t, u, s, s};
    const uint8_t bits[] = {35, 35, 35, 35, 5, 35, 35, 35, 35, 35};
    compustar_press(rows, bits, 10);
    SubGhzCompustarDecoder decoder;
    SubGhzCompustarSignal signal;
    subghz_compustar_init(&decoder);
    uint8_t reports[5] = {0};
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        if (subghz_compustar_feed(&decoder, pulses[i].level,
                                  pulses[i].duration, &signal) && found < 5u)
            reports[found++] = signal.button;
    }
    TEST_ASSERT_EQUAL_UINT8(5, found);
    const uint8_t expected[] = {0x87, 0x82, 0x82, 0x87, 0x84};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, reports, 5);
}

static void test_compustar_rejections_and_split_points(void)
{
    SubGhzCompustarDecoder decoder;
    SubGhzCompustarSignal signal;
    subghz_compustar_init(&decoder);
    TEST_ASSERT_TRUE(subghz_compustar_is_valid_frame(0x4F5A7F00FULL));
    TEST_ASSERT_FALSE(subghz_compustar_is_valid_frame(0x4F5A7F00FULL ^ 0x100u));
    TEST_ASSERT_FALSE(subghz_compustar_is_valid_frame(
        compustar_frame(0x9EB4, 0x0F) & ~(1ULL << 17)));
    TEST_ASSERT_FALSE(subghz_compustar_is_valid_frame(compustar_frame(0, 0x0F)));
    TEST_ASSERT_FALSE(subghz_compustar_is_valid_frame(compustar_frame(0xFFFF, 0x0F)));

    const uint64_t short_row = compustar_frame(0x9EB4, 0x0F) >> 1;
    compustar_press(&short_row, &(uint8_t){34}, 1);
    TEST_ASSERT_EQUAL_UINT8(0, feed_compustar(&decoder, &signal));
    uint64_t long_row = (compustar_frame(0x9EB4, 0x0F) << 5) | 1u;
    pulse_count = 0;
    compustar_press(&long_row, &(uint8_t){40}, 1);
    subghz_compustar_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_compustar(&decoder, &signal));
    long_row = (compustar_frame(0x9EB4, 0x0F) << 5) | 0x0Eu;
    pulse_count = 0;
    compustar_press(&long_row, &(uint8_t){40}, 1);
    subghz_compustar_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_compustar(&decoder, &signal));

    const uint64_t good = compustar_frame(0x9EB4, 0x0F);
    pulse_count = 0;
    compustar_press(&good, &(uint8_t){35}, 1);
    pulses[6].duration = 892;
    subghz_compustar_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_compustar(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x9EB4, signal.serial);
    pulse_count = 0;
    compustar_press(&good, &(uint8_t){35}, 1);
    pulses[6].duration = 893;
    subghz_compustar_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_compustar(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x1EB4, signal.serial);
    pulse_count = 0;
    compustar_press(&good, &(uint8_t){35}, 1);
    pulses[21].duration = 1533;
    subghz_compustar_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_compustar(&decoder, &signal));
}

static void test_compustar_three_copy_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Compustar-1WG3R");
    params.bit_count = 36;
    params.key_value = compustar_frame(0x5A3C, 0x87) << 1;
    TEST_ASSERT_EQUAL_UINT32(108, subghz_compustar_required_pairs(&params, 1));
    SubGhzRawPair out[108];
    TEST_ASSERT_EQUAL_UINT32(108, subghz_compustar_encode(&params, out, 108, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_compustar_encode(&params, out, 107, 1));
    SubGhzCompustarDecoder decoder;
    SubGhzCompustarSignal signal;
    subghz_compustar_init(&decoder);
    uint8_t found = 0;
    for (uint16_t i = 0; i < 108u; i++) {
        const bool bit = (params.key_value >> (35 - i % 36u)) & 1u;
        TEST_ASSERT_EQUAL_UINT32(bit ? 708u : 1076u, out[i].high_us);
        TEST_ASSERT_EQUAL_UINT32(i % 36u == 35u ? 2000u : 708u, out[i].low_us);
        if (subghz_compustar_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_compustar_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX16(0x5A3C, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x87, signal.button);
}

static uint64_t audiovox_frame(uint16_t id, uint8_t flags, bool last)
{
    uint8_t inverted = 0xAA;
    for (uint8_t i = 0; i < 4u; i++) {
        if ((flags >> i) & 1u)
            inverted |= 1u << (2u * i);
    }
    uint8_t raw[4] = {(uint8_t)~(id >> 8), (uint8_t)~id,
                      (uint8_t)~inverted, last ? 0x80 : 0};
    uint32_t aligned = 0;
    for (uint8_t i = 0; i < 4u; i++)
        aligned = (aligned << 8) | raw[i];
    return aligned >> 7;
}

static void audiovox_wire(uint64_t data, uint8_t bits)
{
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = (data >> (bits - 1u - i)) & 1u;
        emit(true, bit ? 460u : 920u);
        emit(false, bit ? 870u : 425u);
    }
    pulses[pulse_count - 1u].duration = 10000;
}

static uint8_t feed_audiovox(SubGhzAudiovoxDecoder *decoder,
                             SubGhzAudiovoxSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAudiovoxSignal signal;
        if (subghz_audiovox_feed(decoder, pulses[i].level,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_audiovox_recorded_lock_and_rtl433_pulses(void)
{
    const uint64_t lock = audiovox_frame(0x2EA9, 1, true);
    TEST_ASSERT_EQUAL_HEX64((0xD15654ULL << 1) | 1u, lock);
    audiovox_wire(lock, 25);
    SubGhzAudiovoxDecoder decoder;
    SubGhzAudiovoxSignal signal;
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_audiovox(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x2EA9, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);

    static const char recording[] =
        "472 872 456 424 920 860 468 416 920 432 912 428 920 864 464 424 "
        "920 864 464 424 920 860 468 424 916 864 464 872 468 428 916 424 "
        "920 864 464 428 916 868 464 428 916 864 464 428 920 428 916 428 "
        "920 10004";
    char text[sizeof(recording)];
    strcpy(text, recording);
    pulse_count = 0;
    char *save = NULL;
    char *value = strtok_r(text, " ", &save);
    while (value) {
        const uint32_t high = strtoul(value, NULL, 10);
        value = strtok_r(NULL, " ", &save);
        TEST_ASSERT_NOT_NULL(value);
        const uint32_t low = strtoul(value, NULL, 10);
        emit(true, high);
        emit(false, low);
        value = strtok_r(NULL, " ", &save);
    }
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_audiovox(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x2EA9, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
}

static void test_audiovox_buttons_and_rejections(void)
{
    SubGhzAudiovoxDecoder decoder;
    SubGhzAudiovoxSignal signal;
    for (uint8_t flags = 1; flags < 16u; flags++) {
        pulse_count = 0;
        audiovox_wire(audiovox_frame(0x1234, flags, (flags & 1u) == 0u), 25);
        subghz_audiovox_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, feed_audiovox(&decoder, &signal));
        TEST_ASSERT_EQUAL_UINT8(flags, signal.button);
    }

    pulse_count = 0;
    audiovox_wire(audiovox_frame(0x2EA9, 0, false), 25);
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));
    uint64_t bad = audiovox_frame(0x2EA9, 1, false) | (1ULL << 8);
    pulse_count = 0;
    audiovox_wire(bad, 25);
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));
    pulse_count = 0;
    audiovox_wire(audiovox_frame(0, 1, false), 25);
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));
    pulse_count = 0;
    audiovox_wire(audiovox_frame(0xFFFF, 1, false), 25);
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));

    const uint64_t good = audiovox_frame(0x2EA9, 1, false);
    pulse_count = 0;
    audiovox_wire(good >> 1, 24);
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));
    pulse_count = 0;
    audiovox_wire(good << 1, 26);
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));
    pulse_count = 0;
    audiovox_wire(good, 25);
    pulses[20].duration = 1400;
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));
    pulse_count = 0;
    audiovox_wire(good, 25);
    pulses[25].duration = 1790;
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_audiovox(&decoder, &signal));
    pulse_count = 0;
    audiovox_wire(good, 25);
    pulses[25].duration = 1791;
    subghz_audiovox_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audiovox(&decoder, &signal));
}

static void test_audiovox_three_copy_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Audiovox-PROOE3B");
    params.bit_count = 25;
    params.key_value = audiovox_frame(0x1357, 1, false);
    TEST_ASSERT_EQUAL_UINT32(78, subghz_audiovox_required_pairs(&params, 1));
    SubGhzRawPair out[78];
    TEST_ASSERT_EQUAL_UINT32(78, subghz_audiovox_encode(&params, out, 78, 1));
    TEST_ASSERT_EQUAL_UINT32(0, subghz_audiovox_encode(&params, out, 77, 1));
    SubGhzAudiovoxDecoder decoder;
    SubGhzAudiovoxSignal signal;
    subghz_audiovox_init(&decoder);
    uint8_t found = 0;
    for (uint16_t i = 0; i < 78u; i++) {
        if (i % 26u == 0u) {
            TEST_ASSERT_EQUAL_UINT32(1368, out[i].high_us);
        } else {
            const bool bit = (params.key_value >> (25 - i % 26u)) & 1u;
            TEST_ASSERT_EQUAL_UINT32(bit ? 445u : 895u, out[i].high_us);
        }
        TEST_ASSERT_EQUAL_UINT32(i % 26u == 25u ? 2000u : 445u, out[i].low_us);
        if (subghz_audiovox_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_audiovox_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX16(0x1357, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
}

static void hitag2_wire(uint32_t uid, uint8_t button, uint16_t counter,
                        uint32_t keystream, uint16_t te, bool inverted,
                        uint8_t bits_wanted, int8_t damage)
{
    uint8_t raw[13];
    subghz_hitag2_rke_frame_data(uid, button, counter, keystream, raw);
    if (damage == 1) raw[95u / 8u] ^= 1u << (95u % 8u);
    if (damage == 2) raw[0] ^= 1u;
    if (damage == 3) raw[94u / 8u] ^= 1u << (94u % 8u);
    bool last = false;
    for (uint8_t i = 0; i < bits_wanted; i++) {
        bool level = ((raw[i / 8u] >> (i % 8u)) & 1u) != 0u;
        if (inverted)
            level = !level;
        if (level != last) {
            emit(level, te * 2u);
        } else {
            emit(!level, te);
            emit(level, te);
        }
        last = level;
    }
    emit(!last, 2000);
}

static uint8_t feed_hitag2(SubGhzHitag2RkeDecoder *decoder,
                           SubGhzHitag2RkeSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHitag2RkeSignal signal;
        if (subghz_hitag2_rke_feed(decoder, pulses[i].level,
                                   pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_hitag2_rke_rates_polarity_and_fields(void)
{
    const uint16_t rates[] = {90, 160, 240};
    for (uint8_t i = 0; i < 3u; i++) {
        for (uint8_t inverted = 0; inverted < 2u; inverted++) {
            pulse_count = 0;
            hitag2_wire(0xA1B2C3D4, 5, 679, 0x13579BDF,
                        rates[i], inverted != 0u, 103, 0);
            SubGhzHitag2RkeDecoder decoder;
            SubGhzHitag2RkeSignal signal;
            subghz_hitag2_rke_init(&decoder);
            TEST_ASSERT_EQUAL_UINT8(1, feed_hitag2(&decoder, &signal));
            TEST_ASSERT_EQUAL_HEX64(0xA1B2C3D45A9C4D5EULL, signal.data);
            TEST_ASSERT_EQUAL_HEX32(0xA1B2C3D4, signal.serial);
            TEST_ASSERT_EQUAL_UINT8(5, signal.button);
            TEST_ASSERT_EQUAL_UINT16(679, signal.counter);
            TEST_ASSERT_EQUAL_HEX64(0xE113579BDFULL, signal.extra);
        }
    }
}

static void test_hitag2_rke_recovery_request(void)
{
    const uint32_t uid = 0x5EED0C01u;
    const uint8_t button = 1u;
    const uint16_t counter = 0x101u;
    const uint32_t keystream = subghz_hitag2_hell_authenticator(
        0x4B4154312E38ULL, uid, counter, button);
    const uint64_t data = (uint64_t)uid << 32 | (uint64_t)button << 28 |
                          (uint64_t)counter << 18 | (keystream >> 14);
    SubGhzHitag2HellRequest request;
    TEST_ASSERT_TRUE(subghz_hitag2_rke_recovery_request(data, keystream, &request));
    TEST_ASSERT_EQUAL_HEX32(uid, request.uid);
    TEST_ASSERT_EQUAL_HEX32(keystream, request.hop);
    TEST_ASSERT_EQUAL_HEX16(counter, request.cnt);
    TEST_ASSERT_EQUAL_UINT8(button, request.btn);
    TEST_ASSERT_FALSE(request.has_second);
    TEST_ASSERT_FALSE(subghz_hitag2_rke_recovery_request(data, keystream ^ 0x4000u,
                                                         &request));
    TEST_ASSERT_FALSE(subghz_hitag2_rke_recovery_request(data, keystream, NULL));
}

static void test_hitag2_rke_keyed_tx_and_rejections(void)
{
    const uint32_t uid = 0x5EED0C01u;
    const uint8_t button = 1u;
    const uint16_t counter = 0x101u;
    const uint64_t key = 0x4B4154312E38ULL;
    const uint32_t captured = subghz_hitag2_hell_authenticator(key, uid, counter,
                                                                button);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Hitag2");
    params.bit_count = 103u;
    params.key_value = (uint64_t)uid << 32 | (uint64_t)button << 28 |
                       (uint64_t)counter << 18 | (captured >> 14);
    params.key2 = captured;
    params.key2_present = true;
    params.hitag2_key_present = true;
    subghz_hitag2_key_to_bytes(key, params.hitag2_key);
    params.te = 160u;

    const uint32_t capacity = subghz_hitag2_rke_required_pairs(&params, 1u);
    TEST_ASSERT_EQUAL_UINT32(207u, capacity);
    SubGhzRawPair *out = calloc(capacity, sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    const uint32_t written = subghz_hitag2_rke_encode(&params, out, capacity, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(88u, written);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(capacity, written);

    SubGhzHitag2RkeDecoder decoder;
    SubGhzHitag2RkeSignal signal;
    subghz_hitag2_rke_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < written; i++) {
        if (subghz_hitag2_rke_feed(&decoder, true, out[i].high_us, &signal) ||
            subghz_hitag2_rke_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1, found);
    TEST_ASSERT_EQUAL_HEX32(uid, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(button, signal.button);
    TEST_ASSERT_EQUAL_HEX16(counter + 1u, signal.counter);
    TEST_ASSERT_EQUAL_HEX32(subghz_hitag2_hell_authenticator(
                                key, uid, counter + 1u, button),
                            (uint32_t)signal.extra);

    params.hitag2_key[0] ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_hitag2_rke_encode(&params, out, capacity, 1u));
    params.hitag2_key_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_hitag2_rke_encode(&params, out, capacity, 1u));
    params.hitag2_key_present = true;
    subghz_hitag2_key_to_bytes(key, params.hitag2_key);
    params.key2 ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_hitag2_rke_encode(&params, out, capacity, 1u));
    const uint32_t last = subghz_hitag2_hell_authenticator(key, uid, 0x3FFu,
                                                            button);
    params.key2 = last;
    params.key_value = (uint64_t)uid << 32 | (uint64_t)button << 28 |
                       (0x3FFULL << 18) | (last >> 14);
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_hitag2_rke_encode(&params, out, capacity, 1u));
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_hitag2_rke_encode(&params, out, 10u, 1u));
    free(out);
}

static void test_hitag2_rke_rejections(void)
{
    SubGhzHitag2RkeDecoder decoder;
    SubGhzHitag2RkeSignal signal;
    for (int8_t damage = 1; damage <= 3; damage++) {
        pulse_count = 0;
        hitag2_wire(0xA1B2C3D4, 5, 679, 0x13579BDF, 240, false, 103, damage);
        subghz_hitag2_rke_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(0, feed_hitag2(&decoder, &signal));
    }
    const uint32_t ids[] = {0, UINT32_MAX};
    for (uint8_t i = 0; i < 2u; i++) {
        pulse_count = 0;
        hitag2_wire(ids[i], 5, 679, 0x13579BDF, 240, false, 103, 0);
        subghz_hitag2_rke_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(0, feed_hitag2(&decoder, &signal));
    }
    pulse_count = 0;
    hitag2_wire(0xA1B2C3D4, 0, 0, 0, 240, false, 103, 0);
    subghz_hitag2_rke_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_hitag2(&decoder, &signal));
    pulse_count = 0;
    hitag2_wire(0xA1B2C3D4, 5, 0x3FF, UINT32_MAX, 240, false, 103, 0);
    subghz_hitag2_rke_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_hitag2(&decoder, &signal));
    pulse_count = 0;
    hitag2_wire(0xA1B2C3D4, 5, 679, 0x13579BDF, 240, false, 80, 0);
    subghz_hitag2_rke_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_hitag2(&decoder, &signal));
}

static void test_honda_v5_standard_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Honda V5");
    params.bit_count = 135u;
    params.key_value = 0x6C0F6208B53EFF72ULL;
    params.key2 = 0x21001C075C480D69ULL;
    params.key2_present = true;
    const uint32_t required = subghz_honda_v5_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_honda_v5_encode(&params, out, 512u, 1u));
    SubGhzHondaV5Decoder decoder;
    subghz_honda_v5_init(&decoder);
    SubGhzHondaV5Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_honda_v5_feed(&decoder, true,
                                                    out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_honda_v5_feed(&decoder, false,
                                                   out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0xB53EFF72, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x21, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x1C07, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_honda_v5_encode(&params, out, required - 1u, 1u));
    params.bit_count = 168u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v5_required_pairs(&params, 1u));
}

static void test_honda_v5_alternate_exact_tx_rx(void)
{
    uint8_t raw[22] = {0x64, 0x28, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC,
                       0xD1, 0xE2, 0xF3, 0x04, 0x15, 0x26, 0x37, 0x48,
                       0x59, 0x6A, 0x7B, 0x8C, 0, 0};
    raw[20] = honda_crc(raw, 20, 0x4D, 0, true);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Honda V5");
    params.bit_count = 168u;
    for (uint8_t i = 0; i < 8u; i++) {
        params.key_value = (params.key_value << 8) | raw[i];
        params.key2 = (params.key2 << 8) | raw[8u + i];
    }
    params.key2_present = true;
    memcpy(params.extra, raw + 16, 6u);
    params.extra_present = true;
    const uint32_t required = subghz_honda_v5_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_honda_v5_encode(&params, out, 512u, 1u));
    SubGhzHondaV5Decoder decoder;
    subghz_honda_v5_init(&decoder);
    SubGhzHondaV5Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_honda_v5_feed(&decoder, true,
                                                    out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_honda_v5_feed(&decoder, false,
                                                   out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(raw + 16, signal.tail, 6u);
    TEST_ASSERT_EQUAL_HEX32(0x26374859, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x6A, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_honda_v5_encode(&params, out, required - 1u, 1u));
    params.extra_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v5_required_pairs(&params, 1u));
    params.extra_present = true;
    params.extra[4] ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v5_required_pairs(&params, 1u));
}

static void test_mercedes_v0_replay_and_unlock_followup(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Mercedes V0");
    params.bit_count = 112;
    params.key_value = 0xC5A319E74B2D80F6ULL;
    params.key2 = 0x9D417E2CB308ULL;
    params.key2_present = true;
    params.btn = 2;
    const uint32_t required = subghz_mercedes_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required, subghz_mercedes_encode(&params, out, 512, 1));
    SubGhzMercedesDecoder decoder;
    subghz_mercedes_init(&decoder);
    uint8_t found = 0;
    uint8_t commands[2] = {0xFF, 0xFF};
    for (uint32_t i = 0; i < required; i++) {
        SubGhzMercedesSignal signal;
        bool decoded = subghz_mercedes_feed(&decoder, true, out[i].high_us, &signal);
        if (decoded && found < 2u)
            commands[found] = signal.button;
        if (subghz_mercedes_feed(&decoder, false, out[i].low_us, &signal)) {
            if (!decoded && found < 2u)
                commands[found] = signal.button;
            decoded = true;
        }
        if (decoded)
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(2, found);
    TEST_ASSERT_EQUAL_UINT8(8, commands[0]);
    TEST_ASSERT_EQUAL_UINT8(0, commands[1]);
    params.key_value = 0xF000000000000000ULL;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mercedes_required_pairs(&params, 1));
}

static uint32_t test_xtea_word(uint8_t index)
{
    static const uint8_t key[] = "RobertBOSCH48331";
    const uint8_t *p = key + index * 4u;
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

static uint64_t test_xtea_encrypt(uint64_t block)
{
    uint32_t v0 = block >> 32;
    uint32_t v1 = block;
    uint32_t sum = 0;
    for (uint8_t i = 0; i < 32u; i++) {
        v0 += (sum + test_xtea_word(sum & 3u)) ^ (v1 + ((v1 >> 5) ^ (v1 << 4)));
        sum += 0x9E3779B9u;
        v1 += (sum + test_xtea_word((sum >> 11) & 3u)) ^
              (v0 + ((v0 >> 5) ^ (v0 << 4)));
    }
    return ((uint64_t)v0 << 32) | v1;
}

static void opel_v1_frame(uint64_t plain, uint32_t serial)
{
    emit(true, 1000);
    const uint64_t cipher = test_xtea_encrypt(plain);
    const uint64_t high = (2ULL << 24) | serial;
    for (uint8_t i = 0; i < 16u; i++)
        manchester_bit(true, 120);
    for (uint8_t i = 0; i < 29u; i++)
        manchester_bit(((high >> (28u - i)) & 1u) != 0u, 120);
    for (uint8_t i = 0; i < 64u; i++)
        manchester_bit(((cipher >> (63u - i)) & 1u) != 0u, 120);
    emit(false, 1000);
}

static uint8_t feed_opel_v1(SubGhzOpelV1Decoder *decoder,
                            SubGhzOpelV1Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzOpelV1Signal signal;
        if (subghz_opel_v1_feed(decoder, pulses[i].level,
                                pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_opel_v1_xtea_and_bad_tail(void)
{
    const uint64_t plain = 0x0073021234567805ULL;
    const uint32_t serial = 0x4F2679;
    SubGhzOpelV1Decoder decoder;
    subghz_opel_v1_init(&decoder);
    opel_v1_frame(plain, serial);
    SubGhzOpelV1Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_opel_v1(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(serial, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x73, signal.button);
    TEST_ASSERT_EQUAL_HEX32(0x5678, signal.counter);
    const uint64_t cipher = test_xtea_encrypt(plain);
    const uint64_t high = (2ULL << 24) | serial;
    TEST_ASSERT_EQUAL_HEX64((high << 35) | (cipher >> 29), signal.data);
    TEST_ASSERT_EQUAL_HEX64(cipher & 0x1FFFFFFFULL, signal.key2);

    pulse_count = 0;
    subghz_opel_v1_init(&decoder);
    opel_v1_frame(plain ^ 1, serial);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_v1(&decoder, &signal));
}

static void gm_test_frame(uint8_t raw[14])
{
    memset(raw, 0, 14);
    raw[0] = 0xFF;
    raw[1] = 0x12;
    raw[2] = 0xE2;
    raw[3] = 0x12;
    raw[4] = 0x34;
    raw[5] = 0x56;
    raw[6] = 0x78;
    raw[7] = 0x01;
    raw[8] = 0x23;
    raw[9] = 0x45;
    raw[10] = 0x9A;
    raw[11] = 0xBC;
    raw[12] = 0xDE;
    uint8_t sum = 0;
    for (uint8_t i = 1; i < 13u; i++)
        sum += raw[i];
    raw[13] = 0u - sum;
}

static void test_opel_v1_exact_tx_rx(void)
{
    const uint64_t plain = 0x0073021234567805ULL;
    const uint64_t cipher = test_xtea_encrypt(plain);
    const uint64_t high = (2ULL << 24) | 0x4F2679u;
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Opel V1");
    params.bit_count = 93u;
    params.key_value = (high << 35) | (cipher >> 29);
    params.key2 = cipher & 0x1FFFFFFFULL;
    params.key2_present = true;
    const uint32_t required = subghz_opel_v1_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_opel_v1_encode(&params, out, 256u, 1u));
    SubGhzOpelV1Decoder decoder;
    SubGhzOpelV1Signal signal;
    subghz_opel_v1_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_opel_v1_feed(&decoder, true,
                                                   out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_opel_v1_feed(&decoder, false,
                                                  out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_HEX32(0x4F2679u, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x73u, signal.button);
    TEST_ASSERT_EQUAL_HEX32(0x5678u, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_opel_v1_encode(&params, out, required - 1u, 1u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_opel_v1_required_pairs(&params, 1u));
}

static void test_gm_replay_and_checksum(void)
{
    uint8_t raw[14];
    gm_test_frame(raw);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "GM");
    params.bit_count = 112;
    for (uint8_t i = 0; i < 8u; i++)
        params.key_value = (params.key_value << 8) | raw[i];
    for (uint8_t i = 8; i < 14u; i++)
        params.key2 = (params.key2 << 8) | raw[i];
    params.key2_present = true;
    TEST_ASSERT_EQUAL_UINT32(113, subghz_gm_required_pairs(&params, 1));
    SubGhzRawPair out[113];
    TEST_ASSERT_EQUAL_UINT32(113, subghz_gm_encode(&params, out, 113, 1));
    SubGhzGmDecoder decoder;
    subghz_gm_init(&decoder);
    uint8_t found = 0;
    SubGhzGmSignal signal;
    for (uint8_t i = 0; i < 113u; i++) {
        if (subghz_gm_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_gm_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1, found);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, signal.serial);
    TEST_ASSERT_EQUAL_UINT16(0x2345, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    params.key2 ^= 1;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_gm_required_pairs(&params, 1));
}

static void mercedes_v1_set(uint64_t *high, uint64_t *low, uint8_t index, bool bit)
{
    uint64_t *word = index < 64u ? high : low;
    const uint8_t shift = index < 64u ? 63u - index : 127u - index;
    if (bit)
        *word |= 1ULL << shift;
}

static void mercedes_v1_test_frame(uint64_t *high, uint64_t *low)
{
    *high = 0;
    *low = 0;
    const uint8_t filler[] = {4, 6, 7, 10, 12, 15, 50, 53, 54, 56, 66};
    for (uint8_t i = 0; i < sizeof(filler); i++)
        mercedes_v1_set(high, low, filler[i], true);
    mercedes_v1_set(high, low, 0, true);
    mercedes_v1_set(high, low, 3, true);
    mercedes_v1_set(high, low, 121, true);
    const uint32_t serial = 0x1A2B3C4D;
    for (uint8_t i = 0; i < 32u; i++)
        mercedes_v1_set(high, low, 16u + i, ((serial >> (31u - i)) & 1u) != 0u);
    const uint16_t counter = 0x2D7;
    mercedes_v1_set(high, low, 48, (counter & 0x200u) != 0u);
    mercedes_v1_set(high, low, 49, (counter & 0x100u) != 0u);
    for (uint8_t i = 0; i < 8u; i++)
        mercedes_v1_set(high, low, 57u + i, ((counter >> i) & 1u) != 0u);
    const uint64_t hop = 0x2B5E9C14F3A6D1ULL;
    for (uint8_t i = 0; i < 54u; i++)
        mercedes_v1_set(high, low, 67u + i, ((hop >> (53u - i)) & 1u) != 0u);
}

static void test_mercedes_v1_tx_rx_fields(void)
{
    uint64_t high;
    uint64_t low;
    mercedes_v1_test_frame(&high, &low);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Mercedes V1");
    params.bit_count = 122;
    params.key_value = high;
    params.key2 = low >> 6;
    params.key2_present = true;
    params.btn = 2;
    const uint32_t required = subghz_mercedes_v1_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(3000, required);
    SubGhzRawPair out[3000];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_mercedes_v1_encode(&params, out, 3000, 1));
    SubGhzMercedesV1Decoder decoder;
    subghz_mercedes_v1_init(&decoder);
    uint8_t found = 0;
    SubGhzMercedesV1Signal signal;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_mercedes_v1_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_mercedes_v1_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(4, found);
    TEST_ASSERT_EQUAL_HEX32(0x1A2B3C4D, signal.serial);
    TEST_ASSERT_EQUAL_UINT16(0x2D7, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    params.key2 &= ~1ULL;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mercedes_v1_required_pairs(&params, 1));
}

static void test_tesla_charge_five_copy_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Tesla Charge");
    params.bit_count = 50;
    params.key_value = 0x00036B5564C725E6ULL;
    params.te = 400;
    const uint32_t required = subghz_tesla_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required, subghz_tesla_encode(&params, out, 512, 1));
    SubGhzTeslaDecoder decoder;
    subghz_tesla_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_tesla_feed(&decoder, true, out[i].high_us))
            found++;
        if (subghz_tesla_feed(&decoder, false, out[i].low_us))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(5, found);
    params.bit_count = 49;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_tesla_required_pairs(&params, 1));
}

static void nidec_wire(uint64_t data, uint8_t bits)
{
    for (uint8_t i = 0; i < 28u; i++) {
        emit(true, 250);
        emit(false, 300);
    }
    for (uint8_t i = 0; i < 4u; i++) {
        emit(true, 500);
        emit(false, 300);
    }
    for (uint8_t i = 0; i < bits; i++) {
        const bool payload = ((data >> (63u - i)) & 1u) != 0u;
        emit(true, payload ? 500 : 250);
        emit(false, 300);
    }
    emit(false, 1500);
}

static uint8_t feed_nidec(SubGhzNidecDecoder *decoder, SubGhzNidecSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzNidecSignal signal;
        if (subghz_nidec_feed(decoder, pulses[i].level,
                              pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_nidec_rke_reference_and_sanity(void)
{
    SubGhzNidecDecoder decoder;
    subghz_nidec_init(&decoder);
    nidec_wire(0x1234A1B2C353BEEFULL, 64);
    SubGhzNidecSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_nidec(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0xA1B2C3, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(3, signal.button);
    TEST_ASSERT_EQUAL_UINT16(0x1234, signal.counter);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, signal.security);

    pulse_count = 0;
    subghz_nidec_init(&decoder);
    nidec_wire(0x1234A1B2C350BEEFULL, 60);
    TEST_ASSERT_EQUAL_UINT8(0, feed_nidec(&decoder, &signal));
}

static void test_nidec_rke_exact_tx_rx(void)
{
    static const uint8_t lengths[] = {64, 60};
    static const uint64_t frames[] = {
        0x1234A1B2C353BEEFULL, 0x1234A1B2C353BEE0ULL,
    };
    for (uint8_t variant = 0; variant < 2u; variant++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Nidec RKE");
        params.bit_count = lengths[variant];
        params.key_value = frames[variant];
        const uint32_t required = subghz_nidec_required_pairs(&params, 1u);
        TEST_ASSERT_EQUAL_UINT32(32u + lengths[variant], required);
        SubGhzRawPair out[96];
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_nidec_encode(&params, out, 96u, 1u));
        SubGhzNidecDecoder decoder;
        subghz_nidec_init(&decoder);
        SubGhzNidecSignal signal;
        uint8_t found = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (subghz_nidec_feed(&decoder, true, out[i].high_us, &signal))
                found++;
            if (subghz_nidec_feed(&decoder, false, out[i].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(1u, found);
        TEST_ASSERT_EQUAL_HEX64(frames[variant], signal.data);
        TEST_ASSERT_EQUAL_HEX32(0xA1B2C3, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(3u, signal.button);
        TEST_ASSERT_EQUAL_UINT32(0u,
            subghz_nidec_encode(&params, out, required - 1u, 1u));
    }
    SubGhzKeyParams bad = {.bit_count = 64, .key_value = 0x1234A1B2C350BEEFULL};
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_nidec_required_pairs(&bad, 1u));
}

static const uint16_t renault_v2_oracle[] = {
    230, 230, 460, 460, 230, 230, 460, 230, 230, 460, 460, 460, 230, 230, 230, 230,
    460, 230, 230, 230, 230, 460, 230, 230, 230, 230, 230, 230, 460, 460, 460, 460,
    460, 230, 230, 460, 230, 230, 230, 230, 460, 460, 460, 230, 230, 460, 460, 460,
    230, 230, 460, 230, 230, 230, 230, 230, 230, 460, 230, 230, 230, 230, 460, 460,
    230, 230, 460, 460, 460, 230, 230, 460, 460, 460, 460, 230, 230, 460, 460, 460,
    230, 230, 460, 230, 230, 460, 460, 460, 230, 230, 460, 460, 460, 230, 230, 230,
    230, 230, 230, 460, 230, 230, 230, 230, 460, 460, 230, 230, 230, 230, 230, 230,
    460, 230, 230, 230, 230, 460, 230, 230, 230, 230, 460, 230, 230, 230, 230, 230,
    230, 460, 3000,
};

static void renault_v2_wire(bool bad_sync, bool tolerance)
{
    bool level = false;
    for (uint16_t i = 0; i < sizeof(renault_v2_oracle) / sizeof(renault_v2_oracle[0]); i++) {
        uint32_t duration = renault_v2_oracle[i];
        if (bad_sync && (i == 32u || i == 33u))
            duration = 230;
        if (tolerance && duration == 230u)
            duration = 170;
        else if (tolerance && duration == 460u)
            duration = 510;
        pulses[pulse_count].level = level;
        pulses[pulse_count++].duration = duration;
        level = !level;
    }
}

static void renault_v2_adapter_wire(void)
{
    pulses[0].level = true;
    pulses[0].duration = 230;
    pulse_count = 1;
    renault_v2_wire(false, false);
}

static uint8_t feed_renault_v2(SubGhzRenaultV2Decoder *decoder,
                               SubGhzRenaultV2Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzRenaultV2Signal signal;
        if (subghz_renault_v2_feed(decoder, pulses[i].level,
                                   pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_renault_v2_oracle_and_bad_sync(void)
{
    SubGhzRenaultV2Decoder decoder;
    subghz_renault_v2_init(&decoder);
    renault_v2_wire(false, false);
    SubGhzRenaultV2Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_renault_v2(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x71EA74B0ED2965A1ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x378E1, signal.tail);

    pulse_count = 0;
    subghz_renault_v2_init(&decoder);
    renault_v2_wire(false, true);
    TEST_ASSERT_EQUAL_UINT8(1, feed_renault_v2(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x71EA74B0ED2965A1ULL, signal.data);

    pulse_count = 0;
    subghz_renault_v2_init(&decoder);
    renault_v2_wire(true, false);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault_v2(&decoder, &signal));
}

static void test_renault_v2_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Renault V2");
    params.bit_count = 82u;
    params.key_value = 0x71EA74B0ED2965A1ULL;
    params.key2 = 0x378E1u;
    params.key2_present = true;
    const uint32_t required = subghz_renault_v2_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_renault_v2_encode(&params, out, 256u, 1u));
    SubGhzRenaultV2Decoder decoder;
    subghz_renault_v2_init(&decoder);
    SubGhzRenaultV2Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_renault_v2_feed(&decoder, true,
                                                      out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_renault_v2_feed(&decoder, false,
                                                     out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.tail);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_renault_v2_encode(&params, out, required - 1u, 1u));
    params.key_value ^= 1ULL << 48;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_renault_v2_required_pairs(&params, 1u));
}

static uint64_t rio_test_word(uint32_t serial, uint8_t button)
{
    const uint16_t mask = (uint16_t)button << 8;
    const uint16_t check = (uint16_t)~((uint16_t)(serial ^ (serial >> 16)) ^ mask);
    return ((uint64_t)serial << 32) | ((uint64_t)mask << 16) | check;
}

static void rio_wire(uint64_t data, uint8_t bits, uint32_t sync)
{
    emit(true, 312);
    emit(false, sync);
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = ((data >> (63u - i)) & 1u) != 0u;
        emit(true, bit ? 728 : 312);
        emit(false, bit ? 312 : 728);
    }
    emit(false, 10000);
}

static uint8_t feed_rio(SubGhzHyundaiKiaRioDecoder *decoder,
                        SubGhzHyundaiKiaRioSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHyundaiKiaRioSignal signal;
        if (subghz_hyundai_kia_rio_feed(decoder, pulses[i].level,
                                        pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_hyundai_kia_rio_tx_rx_and_field_overrides(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Hyundai/Kia RIO");
    params.bit_count = 64;
    params.key_value = 0x1A2B3C4D0100D899ULL;
    TEST_ASSERT_EQUAL_UINT32(195, subghz_hyundai_kia_rio_required_pairs(&params, 1));
    SubGhzRawPair out[195];
    TEST_ASSERT_EQUAL_UINT32(195,
        subghz_hyundai_kia_rio_encode(&params, out, 195, 1));
    TEST_ASSERT_EQUAL_UINT32(312, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(10400, out[0].low_us);
    TEST_ASSERT_EQUAL_UINT32(10312, out[64].low_us);

    SubGhzHyundaiKiaRioDecoder decoder;
    subghz_hyundai_kia_rio_init(&decoder);
    uint8_t found = 0;
    SubGhzHyundaiKiaRioSignal signal;
    for (uint16_t i = 0; i < 195u; i++) {
        if (subghz_hyundai_kia_rio_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_hyundai_kia_rio_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x1A2B3C4D, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);

    params.key_value = 0x1A2B3C4D0123D8BAULL;
    TEST_ASSERT_EQUAL_UINT32(195,
        subghz_hyundai_kia_rio_encode(&params, out, 195, 1));
    params.serial = 0x12345678;
    params.serial_present = true;
    params.btn = 258;
    params.btn_present = true;
    TEST_ASSERT_EQUAL_UINT32(195,
        subghz_hyundai_kia_rio_encode(&params, out, 195, 1));
    subghz_hyundai_kia_rio_init(&decoder);
    found = 0;
    for (uint16_t i = 0; i < 195u; i++) {
        if (subghz_hyundai_kia_rio_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_hyundai_kia_rio_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX64(0x123456780200B9B3ULL, signal.data);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    params.bit_count = 63;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_hyundai_kia_rio_required_pairs(&params, 1));
}

static void test_hyundai_kia_rio_rejections(void)
{
    SubGhzHyundaiKiaRioDecoder decoder;
    SubGhzHyundaiKiaRioSignal signal;
    const uint64_t data = rio_test_word(0xC0FFEE, 4);
    subghz_hyundai_kia_rio_init(&decoder);
    rio_wire(data, 64, 10400);
    TEST_ASSERT_EQUAL_UINT8(1, feed_rio(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0xC0FFEE040004D1ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xC0FFEE, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(4, signal.button);

    pulse_count = 0;
    subghz_hyundai_kia_rio_init(&decoder);
    rio_wire(data ^ 1u, 64, 10400);
    TEST_ASSERT_EQUAL_UINT8(0, feed_rio(&decoder, &signal));
    pulse_count = 0;
    subghz_hyundai_kia_rio_init(&decoder);
    rio_wire(data, 63, 10400);
    TEST_ASSERT_EQUAL_UINT8(0, feed_rio(&decoder, &signal));
    pulse_count = 0;
    subghz_hyundai_kia_rio_init(&decoder);
    rio_wire(data, 64, 7000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_rio(&decoder, &signal));
}

static void santa_fe_wire(uint64_t data, uint16_t tail, uint8_t bits, uint32_t sync)
{
    emit(true, 375);
    emit(false, sync);
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = i < 64u ? ((data >> (63u - i)) & 1u) != 0u
                                 : ((tail >> (79u - i)) & 1u) != 0u;
        emit(true, bit ? 375 : 125);
        emit(false, bit ? 125 : 375);
    }
    emit(false, 15000);
}

static uint8_t feed_santa_fe(SubGhzSantaFeDecoder *decoder,
                             SubGhzSantaFeSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSantaFeSignal signal;
        if (subghz_santa_fe_feed(decoder, pulses[i].level,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_santa_fe_tx_rx_and_field_overrides(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "SantaFe 13-16");
    params.bit_count = 80;
    params.key_value = 0x89ABCDEF12345642ULL;
    params.rolling = 0x89ABCDEF;
    params.rolling_present = true;
    params.serial = 0x123456;
    params.serial_present = true;
    params.cnt = 66;
    params.cnt_present = true;
    params.btn = 2;
    params.btn_present = true;
    TEST_ASSERT_EQUAL_UINT32(243, subghz_santa_fe_required_pairs(&params, 1));
    SubGhzRawPair out[243];
    TEST_ASSERT_EQUAL_UINT32(243, subghz_santa_fe_encode(&params, out, 243, 1));
    TEST_ASSERT_EQUAL_UINT32(375, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(12000, out[0].low_us);
    TEST_ASSERT_EQUAL_UINT32(15125, out[80].low_us);

    SubGhzSantaFeDecoder decoder;
    subghz_santa_fe_init(&decoder);
    uint8_t found = 0;
    SubGhzSantaFeSignal signal;
    for (uint16_t i = 0; i < 243u; i++) {
        if (subghz_santa_fe_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_santa_fe_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x123456, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(66, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x02A3, signal.tail);

    params.rolling = 1;
    params.serial = 0x7F123456;
    params.cnt = 511;
    params.btn = 500;
    TEST_ASSERT_EQUAL_UINT32(243, subghz_santa_fe_encode(&params, out, 243, 1));
    subghz_santa_fe_init(&decoder);
    found = 0;
    for (uint16_t i = 0; i < 243u; i++) {
        if (subghz_santa_fe_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_santa_fe_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX64(0x00000001123456FFULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x123456, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0xFF, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(0xF4, signal.button);
    params.bit_count = 79;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_santa_fe_required_pairs(&params, 1));
}

static void test_santa_fe_rejections(void)
{
    SubGhzSantaFeDecoder decoder;
    SubGhzSantaFeSignal signal;
    subghz_santa_fe_init(&decoder);
    santa_fe_wire(0x89ABCDEF12345642ULL, 0x02A3, 80, 12000);
    TEST_ASSERT_EQUAL_UINT8(1, feed_santa_fe(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x02A3, signal.tail);
    pulse_count = 0;
    subghz_santa_fe_init(&decoder);
    santa_fe_wire(0x89ABCDEF12345642ULL, 0x02A2, 80, 12000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_santa_fe(&decoder, &signal));
    pulse_count = 0;
    subghz_santa_fe_init(&decoder);
    santa_fe_wire(0x89ABCDEF12345642ULL, 0x02A3, 79, 12000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_santa_fe(&decoder, &signal));
    pulse_count = 0;
    subghz_santa_fe_init(&decoder);
    santa_fe_wire(0x89ABCDEF12345642ULL, 0x02A3, 80, 9000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_santa_fe(&decoder, &signal));
}

static void vag_polo_wire(uint8_t ones, uint16_t sync, const uint8_t payload[10])
{
    for (uint8_t i = 0; i < ones; i++)
        manchester_bit(true, 300);
    bits64(sync, 16, 300);
    for (uint8_t i = 0; i < 10u; i++)
        bits64(payload[i], 8, 300);
    emit(false, 5000);
}

static uint8_t feed_vag_polo(SubGhzVagPoloDecoder *decoder,
                             SubGhzVagPoloSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzVagPoloSignal signal;
        if (subghz_vag_polo_feed(decoder, pulses[i].level,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_vag_polo_reference_and_atlas_buttons(void)
{
    const uint8_t payload[10] = {0xBD, 0x48, 0x89, 0xD7, 0x8A,
                                 0xC0, 0x0E, 0xB2, 0xC2, 0x31};
    SubGhzVagPoloDecoder decoder;
    subghz_vag_polo_init(&decoder);
    vag_polo_wire(40, 0x3F91, payload);
    SubGhzVagPoloSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_vag_polo(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x89D78AC00EB2C231ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x4889D78A, signal.serial);
    TEST_ASSERT_EQUAL_HEX16(0xBD48, signal.header);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);

    const uint8_t buttons[] = {0xBD, 0x7F, 0xDD, 0xF5};
    const uint8_t expected[] = {2, 1, 3, 4};
    for (uint8_t i = 0; i < 4u; i++) {
        uint8_t atlas[10];
        memcpy(atlas, payload, sizeof(atlas));
        atlas[0] = buttons[i];
        pulse_count = 0;
        subghz_vag_polo_init(&decoder);
        vag_polo_wire(40, 0x3FCD, atlas);
        TEST_ASSERT_EQUAL_UINT8(1, feed_vag_polo(&decoder, &signal));
        TEST_ASSERT_EQUAL_UINT8(expected[i], signal.button);
        TEST_ASSERT_EQUAL_HEX16((uint16_t)buttons[i] << 8 | 0x48, signal.header);
    }
}

static void test_vag_polo_rejections(void)
{
    uint8_t payload[10] = {0xBD, 0x48, 0x89, 0xD7, 0x8A,
                           0xC0, 0x0E, 0xB2, 0xC2, 0x31};
    SubGhzVagPoloDecoder decoder;
    SubGhzVagPoloSignal signal;
    subghz_vag_polo_init(&decoder);
    vag_polo_wire(20, 0x3F91, payload);
    TEST_ASSERT_EQUAL_UINT8(0, feed_vag_polo(&decoder, &signal));
    payload[0] = 0x5D;
    pulse_count = 0;
    subghz_vag_polo_init(&decoder);
    vag_polo_wire(40, 0x3F91, payload);
    TEST_ASSERT_EQUAL_UINT8(0, feed_vag_polo(&decoder, &signal));
    payload[0] = 0xDD;
    pulse_count = 0;
    subghz_vag_polo_init(&decoder);
    vag_polo_wire(40, 0x3F91, payload);
    TEST_ASSERT_EQUAL_UINT8(0, feed_vag_polo(&decoder, &signal));
    payload[0] = 0xBD;
    pulse_count = 0;
    subghz_vag_polo_init(&decoder);
    vag_polo_wire(40, 0x3FCC, payload);
    TEST_ASSERT_EQUAL_UINT8(0, feed_vag_polo(&decoder, &signal));
    pulse_count = 0;
    subghz_vag_polo_init(&decoder);
    vag_polo_wire(40, 0x3F91, payload);
    pulses[pulse_count / 2u].duration = 1000;
    TEST_ASSERT_EQUAL_UINT8(0, feed_vag_polo(&decoder, &signal));
}

static void test_vag_polo_exact_tx_rx(void)
{
    const uint8_t payload[10] = {0xBD, 0x48, 0x89, 0xD7, 0x8A,
                                 0xC0, 0x0E, 0xB2, 0xC2, 0x31};
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "VAG Polo");
    params.bit_count = 80u;
    params.key2 = ((uint16_t)payload[0] << 8) | payload[1];
    params.key2_present = true;
    for (uint8_t i = 2; i < 10u; i++)
        params.key_value = (params.key_value << 8) | payload[i];
    const uint32_t required = subghz_vag_polo_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_vag_polo_encode(&params, out, 512u, 1u));
    SubGhzVagPoloDecoder decoder;
    subghz_vag_polo_init(&decoder);
    SubGhzVagPoloSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_vag_polo_feed(&decoder, true,
                                                    out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_vag_polo_feed(&decoder, false,
                                                   out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x4889D78A, signal.serial);
    TEST_ASSERT_EQUAL_HEX16(params.key2, signal.header);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_vag_polo_encode(&params, out, required - 1u, 1u));
    params.key2 = 0x5D48u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_vag_polo_required_pairs(&params, 1u));
}

static void ducato_wire(uint64_t data, uint8_t crc, uint16_t preamble,
                        uint32_t sync, uint8_t bits)
{
    bool level = true;
    for (uint16_t i = 0; i < preamble; i++) {
        emit(level, 200);
        level = !level;
    }
    emit(level, sync);
    bool mid1 = true;
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = i < 64u ? ((data >> (63u - i)) & 1u) != 0u
                                 : ((crc >> (70u - i)) & 1u) != 0u;
        if (mid1) {
            emit(false, bit ? 200 : 400);
            if (bit)
                emit(true, 200);
            else
                mid1 = false;
        } else if (bit) {
            emit(true, 400);
            mid1 = true;
        } else {
            emit(true, 200);
            emit(false, 200);
        }
    }
}

static uint8_t feed_ducato(SubGhzDucatoV0Decoder *decoder,
                           SubGhzDucatoV0Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzDucatoV0Signal signal;
        if (subghz_ducato_v0_feed(decoder, pulses[i].level,
                                  pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_ducato_v0_reference_and_crc_status(void)
{
    SubGhzDucatoV0Decoder decoder;
    subghz_ducato_v0_init(&decoder);
    ducato_wire(0x5A6B7C8D00C0FFE1ULL, 1, 120, 800, 71);
    SubGhzDucatoV0Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_ducato(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x5A6B7C8D00C0FFE1ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xC0FF, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0xE1, signal.button);
    TEST_ASSERT_TRUE(signal.crc_valid);

    pulse_count = 0;
    subghz_ducato_v0_init(&decoder);
    ducato_wire(0x13579BDF0A1B2C03ULL, 1, 120, 800, 71);
    TEST_ASSERT_EQUAL_UINT8(1, feed_ducato(&decoder, &signal));
    TEST_ASSERT_FALSE(signal.crc_valid);
    TEST_ASSERT_EQUAL_HEX32(0x0A1B2C, signal.serial);
}

static void test_ducato_v0_rejections(void)
{
    SubGhzDucatoV0Decoder decoder;
    SubGhzDucatoV0Signal signal;
    subghz_ducato_v0_init(&decoder);
    ducato_wire(0x5A6B7C8D00C0FFE1ULL, 1, 120, 1200, 71);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ducato(&decoder, &signal));
    pulse_count = 0;
    subghz_ducato_v0_init(&decoder);
    ducato_wire(0x5A6B7C8D00C0FFE1ULL, 1, 119, 800, 71);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ducato(&decoder, &signal));
    pulse_count = 0;
    subghz_ducato_v0_init(&decoder);
    ducato_wire(0x5A6B7C8D000000E1ULL, 1, 120, 800, 71);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ducato(&decoder, &signal));
    pulse_count = 0;
    subghz_ducato_v0_init(&decoder);
    ducato_wire(0x5A6B7C8D00C0FFE1ULL, 1, 120, 800, 70);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ducato(&decoder, &signal));
}

static void test_ducato_v0_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Fiat Ducato V0");
    params.bit_count = 71u;
    params.key_value = 0x5A6B7C8D00C0FFE1ULL;
    params.key2 = 1u;
    params.key2_present = true;
    const uint32_t required = subghz_ducato_v0_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_ducato_v0_encode(&params, out, 512u, 1u));
    SubGhzDucatoV0Decoder decoder;
    subghz_ducato_v0_init(&decoder);
    SubGhzDucatoV0Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_ducato_v0_feed(&decoder, true,
                                                     out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_ducato_v0_feed(&decoder, false,
                                                    out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xC0FF, signal.serial);
    TEST_ASSERT_EQUAL_HEX8(params.key2, signal.crc);
    TEST_ASSERT_TRUE(signal.crc_valid);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_ducato_v0_encode(&params, out, required - 1u, 1u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_ducato_v0_required_pairs(&params, 1u));
}

static uint8_t honda_v6_feed_pairs(SubGhzHondaV6Decoder *decoder,
                                   const SubGhzRawPair *out, uint32_t count,
                                   uint64_t *last)
{
    uint8_t found = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t data;
        if (subghz_honda_v6_feed(decoder, out[i].high_us, &data)) {
            *last = data;
            found++;
        }
        if (subghz_honda_v6_feed(decoder, out[i].low_us, &data)) {
            *last = data;
            found++;
        }
    }
    return found;
}

static void test_honda_v6_tx_rx_skew_and_damage(void)
{
    const uint64_t blocks[] = {0x49788F639E3A8795ULL, 0xF2C044AB25033F92ULL};
    for (uint8_t b = 0; b < 2u; b++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Honda V6");
        params.bit_count = 64;
        params.key_value = blocks[b];
        const uint32_t required = subghz_honda_v6_required_pairs(&params, 1);
        TEST_ASSERT_GREATER_THAN_UINT32(0, required);
        SubGhzRawPair *out = malloc(required * sizeof(*out));
        TEST_ASSERT_NOT_NULL(out);
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_honda_v6_encode(&params, out, required, 1));
        TEST_ASSERT_EQUAL_UINT32(9500, out[0].high_us);
        TEST_ASSERT_EQUAL_UINT32(800, out[0].low_us);
        SubGhzHondaV6Decoder decoder;
        subghz_honda_v6_init(&decoder);
        uint64_t data = 0;
        TEST_ASSERT_EQUAL_UINT8(1, honda_v6_feed_pairs(&decoder, out, required, &data));
        TEST_ASSERT_EQUAL_HEX64(blocks[b], data);
        for (uint32_t i = 0; i < required; i++) {
            out[i].high_us += 60;
            out[i].low_us -= 60;
        }
        subghz_honda_v6_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, honda_v6_feed_pairs(&decoder, out, required, &data));
        TEST_ASSERT_EQUAL_HEX64(blocks[b], data);
        out[required / 2u + 20u].low_us = 2000;
        subghz_honda_v6_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(0, honda_v6_feed_pairs(&decoder, out, required, &data));
        free(out);
    }
}

static void test_honda_v6_foxfw_key_conversion(void)
{
    const uint64_t blocks[] = {0x49788F639E3A8795ULL, 0xF2C044AB25033F92ULL};
    for (uint8_t b = 0; b < 2u; b++) {
        uint64_t key;
        uint64_t data_hi;
        uint32_t bits;
        TEST_ASSERT_TRUE(subghz_honda_v6_pack_key(blocks[b], &key, &data_hi, &bits));
        TEST_ASSERT_GREATER_THAN_UINT32(64, bits);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(120, bits);
        uint64_t block;
        TEST_ASSERT_TRUE(subghz_honda_v6_unpack_key(key, data_hi, bits, 2, &block));
        TEST_ASSERT_EQUAL_HEX64(blocks[b], block);
        TEST_ASSERT_FALSE(subghz_honda_v6_unpack_key(key, data_hi, bits, 0, &block));
    }
    uint64_t block;
    TEST_ASSERT_TRUE(subghz_honda_v6_unpack_key(
        0x62AA100019105088ULL, 0x4144011080000000ULL, 102, 2, &block));
    TEST_ASSERT_EQUAL_HEX64(0xAAB0051CED847C77ULL, block);
    TEST_ASSERT_FALSE(subghz_honda_v6_unpack_key(
        0x62AA100019105088ULL, 0, 64, 2, &block));

    SubGhzKeyParams packed = {0};
    strcpy(packed.protocol, "Honda V6");
    packed.bit_count = 102;
    packed.key_value = 0x62AA100019105088ULL;
    packed.key2 = 0x4144011080000000ULL;
    packed.variant = 2;
    const uint32_t count = subghz_honda_v6_required_pairs(&packed, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, count);
    SubGhzRawPair *out = malloc(count * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(count, subghz_honda_v6_encode(&packed, out, count, 1));
    SubGhzHondaV6Decoder decoder;
    subghz_honda_v6_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, honda_v6_feed_pairs(&decoder, out, count, &block));
    TEST_ASSERT_EQUAL_HEX64(0xAAB0051CED847C77ULL, block);
    free(out);
}

static uint64_t honda_v4_word(uint32_t serial, uint8_t button, uint16_t counter)
{
    return ((uint64_t)serial << 32) | ((uint64_t)button << 24) |
           ((uint64_t)(0xFFu - button) << 16) | counter;
}

static void honda_v4_wire(uint64_t data, uint8_t bits, uint8_t preamble)
{
    for (uint8_t i = 0; i < preamble; i++) {
        emit(false, 1500);
        emit(true, 1500);
    }
    for (uint8_t i = 0; i < bits; i++) {
        emit(false, ((data >> (bits - 1u - i)) & 1u) ? 1100 : 750);
        emit(true, 750);
    }
    emit(false, 9000);
}

static uint8_t feed_honda_v4(SubGhzHondaV4Decoder *decoder,
                             SubGhzHondaV4Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV4Signal signal;
        if (subghz_honda_v4_feed(decoder, pulses[i].level,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_honda_v4_reference_and_early_completion(void)
{
    const uint64_t data = honda_v4_word(0x12345, 0x5C, 0x12A5);
    SubGhzHondaV4Decoder decoder;
    subghz_honda_v4_init(&decoder);
    honda_v4_wire(data, 51, 4);
    SubGhzHondaV4Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v4(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x000123455CA312A5ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x12345, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x5C, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x12A5, signal.counter);

    pulse_count = 0;
    subghz_honda_v4_init(&decoder);
    honda_v4_wire(data & 0xFFFFFFFFFFFFULL, 48, 4);
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v4(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(data & 0xFFFFFFFFFFFFULL, signal.data);
}

static void test_honda_v4_rejections(void)
{
    const uint64_t data = honda_v4_word(0x12345, 0x5C, 0x12A5);
    SubGhzHondaV4Decoder decoder;
    SubGhzHondaV4Signal signal;
    subghz_honda_v4_init(&decoder);
    honda_v4_wire(data ^ (1u << 20), 51, 4);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v4(&decoder, &signal));
    pulse_count = 0;
    subghz_honda_v4_init(&decoder);
    honda_v4_wire(data, 51, 2);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v4(&decoder, &signal));
    pulse_count = 0;
    subghz_honda_v4_init(&decoder);
    honda_v4_wire(data, 44, 4);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v4(&decoder, &signal));
    pulse_count = 0;
    subghz_honda_v4_init(&decoder);
    honda_v4_wire(data, 51, 4);
    pulses[6].duration = 2000;
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v4(&decoder, &signal));
}

static void test_honda_v4_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Honda V4");
    params.bit_count = 51u;
    params.key_value = honda_v4_word(0x12345, 0x5C, 0x12A5);
    const uint32_t required = subghz_honda_v4_required_pairs(&params, 1u);
    TEST_ASSERT_EQUAL_UINT32(56u, required);
    SubGhzRawPair out[56];
    TEST_ASSERT_EQUAL_UINT32(56u, subghz_honda_v4_encode(&params, out, 56u, 1u));
    SubGhzHondaV4Decoder decoder;
    subghz_honda_v4_init(&decoder);
    SubGhzHondaV4Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_honda_v4_feed(&decoder, true,
                                                    out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_honda_v4_feed(&decoder, false,
                                                   out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x12345, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x5C, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x12A5, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v4_encode(&params, out, 55u, 1u));
    params.key_value ^= 1u << 20;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v4_required_pairs(&params, 1u));
}

static uint8_t honda_v7_reverse(uint8_t value)
{
    value = (value >> 4) | (value << 4);
    value = ((value & 0xCCu) >> 2) | ((value & 0x33u) << 2);
    return ((value & 0xAAu) >> 1) | ((value & 0x55u) << 1);
}

static void honda_v7_natural(uint8_t button, uint32_t serial, uint32_t counter,
                             uint8_t mode, uint8_t nat[11])
{
    memset(nat, 0, 11);
    nat[0] = (button << 4) | ((serial >> 24) & 0x0Fu);
    nat[1] = serial >> 16;
    nat[2] = serial >> 8;
    nat[3] = serial;
    nat[4] = counter >> 16;
    nat[5] = counter >> 8;
    nat[6] = counter;
    nat[7] = mode << 4;
    for (uint8_t i = 0; i < 8u; i++)
        nat[8] ^= nat[i];
    nat[9] = 0xA5;
    nat[10] = 0x3C;
}

static void honda_v7_wire(const uint8_t nat[11], uint8_t preamble, uint8_t bits)
{
    for (uint8_t i = 0; i < preamble; i++) {
        emit(true, 250);
        emit(false, 250);
    }
    emit(true, 250);
    emit(false, 2000);
    for (uint8_t i = 0; i < bits; i++) {
        const uint8_t byte = honda_v7_reverse(nat[i / 8u]);
        const bool bit = ((byte >> (i % 8u)) & 1u) != 0u;
        emit(true, bit ? 480 : 250);
        emit(false, bit ? 480 : 250);
    }
    emit(true, 250);
    emit(false, 9000);
}

static uint8_t feed_honda_v7(SubGhzHondaV7Decoder *decoder,
                             SubGhzHondaV7Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV7Signal signal;
        if (subghz_honda_v7_feed(decoder, pulses[i].level,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_honda_v7_reference_frame(void)
{
    uint8_t nat[11];
    honda_v7_natural(5, 0x0ABCDEF1, 0x012345, 0x0B, nat);
    SubGhzHondaV7Decoder decoder;
    subghz_honda_v7_init(&decoder);
    honda_v7_wire(nat, 24, 88);
    SubGhzHondaV7Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v7(&decoder, &signal));
    uint64_t data = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | nat[i];
    TEST_ASSERT_EQUAL_HEX64(data, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x0ABCDEF1, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(5, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x2345, signal.counter);
    TEST_ASSERT_EQUAL_HEX32(((uint32_t)nat[8] << 16) | 0xA53C, signal.tail);
}

static void test_honda_v7_rejections(void)
{
    uint8_t nat[11];
    honda_v7_natural(5, 0x0ABCDEF1, 0x012345, 0x0B, nat);
    SubGhzHondaV7Decoder decoder;
    SubGhzHondaV7Signal signal;
    nat[8] ^= 1;
    subghz_honda_v7_init(&decoder);
    honda_v7_wire(nat, 24, 88);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v7(&decoder, &signal));
    honda_v7_natural(5, 0x0ABCDEF1, 0x012345, 0x0B, nat);
    pulse_count = 0;
    subghz_honda_v7_init(&decoder);
    honda_v7_wire(nat, 10, 88);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v7(&decoder, &signal));
    pulse_count = 0;
    subghz_honda_v7_init(&decoder);
    honda_v7_wire(nat, 24, 70);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v7(&decoder, &signal));
    const uint8_t buttons[] = {0, 0x0A};
    for (uint8_t i = 0; i < 2u; i++) {
        honda_v7_natural(buttons[i], 0x0ABCDEF1, 1, 1, nat);
        pulse_count = 0;
        subghz_honda_v7_init(&decoder);
        honda_v7_wire(nat, 24, 88);
        TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v7(&decoder, &signal));
    }
    honda_v7_natural(5, 0, 1, 1, nat);
    pulse_count = 0;
    subghz_honda_v7_init(&decoder);
    honda_v7_wire(nat, 24, 88);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v7(&decoder, &signal));
}

static void test_honda_v7_exact_tx_rx(void)
{
    uint8_t natural[11];
    honda_v7_natural(5, 0x0ABCDEF1, 0x012345, 0x0B, natural);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Honda V7");
    params.bit_count = 88u;
    for (uint8_t i = 0; i < 8u; i++)
        params.key_value = (params.key_value << 8) | natural[i];
    params.key2 = ((uint32_t)natural[8] << 16) |
                  ((uint32_t)natural[9] << 8) | natural[10];
    params.key2_present = true;
    TEST_ASSERT_EQUAL_UINT32(114u, subghz_honda_v7_required_pairs(&params, 1u));
    SubGhzRawPair out[114];
    TEST_ASSERT_EQUAL_UINT32(114u, subghz_honda_v7_encode(&params, out, 114u, 1u));
    SubGhzHondaV7Decoder decoder;
    subghz_honda_v7_init(&decoder);
    SubGhzHondaV7Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < 114u; i++) {
        if (subghz_honda_v7_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_honda_v7_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.tail);
    TEST_ASSERT_EQUAL_HEX32(0x0ABCDEF1, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(5u, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x2345, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v7_encode(&params, out, 113u, 1u));
    params.key2 ^= 1u << 16;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v7_required_pairs(&params, 1u));
}

static uint8_t honda_v9_crc_test(const uint8_t *data)
{
    uint8_t crc = 0;
    for (uint8_t i = 0; i < 16u; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0x2Fu) : (uint8_t)(crc << 1);
    }
    return crc ^ 0x0Cu;
}

static void honda_v9_frame(uint8_t command, uint32_t serial,
                           uint32_t fingerprint, uint16_t counter,
                           uint8_t raw[17])
{
    memset(raw, 0, 17);
    raw[0] = 0xA0u | ((serial >> 16) & 0x0Fu);
    raw[1] = serial >> 12;
    raw[2] = serial >> 4;
    raw[3] = (serial << 4) | 3u;
    for (uint8_t i = 0; i < 4u; i++)
        raw[4u + i] = fingerprint >> (24u - 8u * i);
    raw[8] = command;
    raw[9] = 0x5A;
    raw[10] = 0x6B;
    raw[11] = 0x7C;
    raw[12] = counter >> 8;
    raw[13] = counter;
    raw[14] = 0x11;
    raw[15] = 0x22;
    raw[16] = honda_v9_crc_test(raw);
}

static void honda_v9_wire(const uint8_t raw[17], uint8_t cycles,
                          bool invert, uint8_t bits)
{
    const bool first_bit = ((raw[0] >> 7) & 1u) != 0u;
    const bool first = (first_bit != invert) ? false : true;
    const uint16_t length = 2u * cycles;
    for (uint16_t i = 0; i < length; i++)
        half(((length - 1u - i) & 1u) == 0u ? first : !first, 63);
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = ((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
        const bool one = bit != invert;
        half(one ? false : true, 63);
        half(one ? true : false, 63);
    }
    half(true, 63);
    pulses[pulse_count].level = false;
    pulses[pulse_count++].duration = 9000;
}

static uint8_t feed_honda_v9(SubGhzHondaV9Decoder *decoder,
                             SubGhzHondaV9Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV9Signal signal;
        if (subghz_honda_v9_feed(decoder, pulses[i].level,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_honda_v9_polarities_and_crc_lengths(void)
{
    uint8_t raw[17];
    honda_v9_frame(0x42, 0x9ABCD, 0x12345678, 0x0BEE, raw);
    const bool inverted[] = {false, true, false};
    const uint8_t cycles[] = {55, 55, 30};
    for (uint8_t i = 0; i < 3u; i++) {
        SubGhzHondaV9Decoder decoder;
        subghz_honda_v9_init(&decoder);
        pulse_count = 0;
        honda_v9_wire(raw, cycles[i], inverted[i], 136);
        SubGhzHondaV9Signal signal;
        TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v9(&decoder, &signal));
        TEST_ASSERT_EQUAL_HEX32(0x9ABCD, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(0x42, signal.button);
        TEST_ASSERT_EQUAL_HEX16(0x0BEE, signal.counter);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(136, signal.bit_count,
            i == 0u ? "normal 55" : i == 1u ? "inverted 55" : "normal 30");
        uint64_t data = 0;
        uint64_t tail = 0;
        for (uint8_t b = 0; b < 8u; b++) {
            data = (data << 8) | raw[b];
            tail = (tail << 8) | raw[b + 8u];
        }
        TEST_ASSERT_EQUAL_HEX64(data, signal.data);
        TEST_ASSERT_EQUAL_HEX64(tail, signal.tail);
    }
    honda_v9_frame(0x44, 0x12345, 0xCAFEF00D, 7, raw);
    const uint8_t lengths[] = {134, 135};
    for (uint8_t i = 0; i < 2u; i++) {
        SubGhzHondaV9Decoder decoder;
        subghz_honda_v9_init(&decoder);
        pulse_count = 0;
        honda_v9_wire(raw, 55, false, lengths[i]);
        SubGhzHondaV9Signal signal;
        TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v9(&decoder, &signal));
        TEST_ASSERT_EQUAL_UINT8(lengths[i], signal.bit_count);
        TEST_ASSERT_EQUAL_UINT8(0x44, signal.button);
    }
}

static void test_honda_v9_rejections(void)
{
    uint8_t raw[17];
    honda_v9_frame(0x42, 0x9ABCD, 0x12345678, 0x0BEE, raw);
    SubGhzHondaV9Decoder decoder;
    SubGhzHondaV9Signal signal;
    raw[16] ^= 0x80;
    subghz_honda_v9_init(&decoder);
    honda_v9_wire(raw, 55, false, 136);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v9(&decoder, &signal));
    honda_v9_frame(0x42, 0x9ABCD, 0, 0x0BEE, raw);
    pulse_count = 0;
    subghz_honda_v9_init(&decoder);
    honda_v9_wire(raw, 55, false, 136);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v9(&decoder, &signal));
    uint64_t data = 0;
    uint64_t tail = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        data = (data << 8) | raw[i];
        tail = (tail << 8) | raw[8u + i];
    }
    const uint8_t crc = subghz_honda_v9_received_crc(data, tail, 136u);
    TEST_ASSERT_FALSE(subghz_honda_v9_validate_frame(data, tail, crc, 136u));
    honda_v9_frame(0x42, 0x9ABCD, 0x12345678, 0x0BEE, raw);
    pulse_count = 0;
    subghz_honda_v9_init(&decoder);
    honda_v9_wire(raw, 55, false, 133);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v9(&decoder, &signal));
    pulse_count = 0;
    subghz_honda_v9_init(&decoder);
    honda_v9_wire(raw, 5, false, 136);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v9(&decoder, &signal));
}

static void test_honda_v9_exact_tx_rx(void)
{
    uint8_t raw[17];
    honda_v9_frame(0x42, 0x9ABCD, 0x12345678, 0x0BEE, raw);
    static const uint8_t lengths[] = {134, 136};
    for (uint8_t variant = 0; variant < 2u; variant++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Honda V9");
        params.bit_count = lengths[variant];
        for (uint8_t i = 0; i < 8u; i++) {
            params.key_value = (params.key_value << 8) | raw[i];
            params.key2 = (params.key2 << 8) | raw[8u + i];
        }
        params.key2_present = true;
        const uint32_t required = subghz_honda_v9_required_pairs(&params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
        SubGhzRawPair out[512];
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_honda_v9_encode(&params, out, 512u, 1u));
        SubGhzHondaV9Decoder decoder;
        subghz_honda_v9_init(&decoder);
        SubGhzHondaV9Signal signal;
        uint8_t found = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (out[i].high_us && subghz_honda_v9_feed(&decoder, true,
                                                        out[i].high_us, &signal))
                found++;
            if (out[i].low_us && subghz_honda_v9_feed(&decoder, false,
                                                       out[i].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(1u, found);
        TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
        TEST_ASSERT_EQUAL_HEX64(params.key2, signal.tail);
        TEST_ASSERT_EQUAL_HEX32(0x9ABCD, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(0x42, signal.button);
        TEST_ASSERT_EQUAL_HEX16(0x0BEE, signal.counter);
        TEST_ASSERT_EQUAL_UINT32(0u,
            subghz_honda_v9_encode(&params, out, required - 1u, 1u));
    }
    SubGhzKeyParams bad = {0};
    bad.bit_count = 136;
    bad.key_value = 0xA1123453DEADBEEFULL;
    bad.key2 = 0u;
    bad.key2_present = true;
    bad.bit_count = 133u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v9_required_pairs(&bad, 1u));
}

static void honda_v2_v3_wire(const uint8_t *data, uint8_t bytes,
                             uint16_t half, uint32_t gap)
{
    for (uint8_t i = 0; i < 17u; i++)
        manchester_bit(true, half);
    for (uint8_t i = 0; i < bytes; i++)
        bits64(data[i], 8, half);
    emit(false, gap);
}

static uint8_t feed_honda_v2_v3(SubGhzHondaV2V3Decoder *decoder,
                                SubGhzHondaV2V3Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV2V3Signal signal;
        if (subghz_honda_v2_v3_feed(decoder, pulses[i].level,
                                    pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static uint8_t honda_v3_test_crc(uint8_t frame[15])
{
    uint16_t crc = 0;
    for (uint8_t i = 1; i < 14u; i++) {
        crc ^= (uint16_t)frame[i] << 8;
        for (uint8_t bit = 0; bit < 8u; bit++)
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x2627u) : (uint16_t)(crc << 1);
    }
    static const uint16_t masks[8] = {
        0x8181, 0x4141, 0x2121, 0x80F2, 0xAF15, 0x0606, 0x0202, 0,
    };
    uint8_t result = 0;
    for (uint8_t i = 0; i < 8u; i++) {
        const uint8_t parity = __builtin_parity(crc & masks[i]);
        result |= (parity ^ ((0x1Bu >> (7u - i)) & 1u)) << (7u - i);
    }
    return result;
}

static void honda_v3_test_frame(uint8_t counter, const uint8_t payload[12],
                                uint8_t frame[15])
{
    frame[0] = 0x6A;
    frame[1] = counter;
    memcpy(frame + 2, payload, 12);
    frame[14] = 0;
    frame[14] = honda_v3_test_crc(frame);
}

static void test_honda_v2_v3_reference_frames(void)
{
    const uint8_t v2[19] = {
        0x0E, 0x1E, 0x1E, 0x1E, 0x0D, 0x6C,
        0x12, 0x34, 0x56, 0x41, 0x40, 0, 0, 0x2A,
        0xDE, 0xAD, 0xBE, 0xEF, 0x7E,
    };
    SubGhzHondaV2V3Decoder decoder;
    subghz_honda_v2_v3_init(&decoder);
    honda_v2_v3_wire(v2, sizeof(v2), 96, 3000);
    SubGhzHondaV2V3Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v2_v3(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x123456, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x40, signal.button);
    TEST_ASSERT_EQUAL_UINT8(0x2A, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(148, signal.bit_count);
    TEST_ASSERT_EQUAL_HEX64(0x1234562ADEADBEEFULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(0x10000417EULL, signal.extra);

    const uint8_t fixed_payload[12] = {0xAB, 0xCD, 0x8C, 0x82, 1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t fixed[15];
    honda_v3_test_frame(0x3D, fixed_payload, fixed);
    pulse_count = 0;
    subghz_honda_v2_v3_init(&decoder);
    honda_v2_v3_wire(fixed, sizeof(fixed), 250, 4000);
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v2_v3(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0xABCD, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x8C, signal.button);
    TEST_ASSERT_EQUAL_UINT8(0x3D >> 2, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(120, signal.bit_count);
    TEST_ASSERT_TRUE(signal.crc_valid);
    TEST_ASSERT_EQUAL_HEX64(0x0102030405060708ULL, signal.extra);

    const uint8_t hopping_payload[12] = {0x10, 0x20, 0x30, 0x40, 0x50, 0x60,
                                         0x70, 1, 2, 3, 4, 5};
    uint8_t hopping[15];
    honda_v3_test_frame(0x41, hopping_payload, hopping);
    pulse_count = 0;
    subghz_honda_v2_v3_init(&decoder);
    honda_v2_v3_wire(hopping, sizeof(hopping), 250, 4000);
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v2_v3(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0, signal.button);
    TEST_ASSERT_EQUAL_UINT8(0x41 >> 2, signal.counter);
}

static void test_honda_v2_v3_rejections(void)
{
    uint8_t v2[19] = {
        0x0E, 0x1E, 0x1E, 0x1E, 0x0D, 0x6C,
        0x12, 0x34, 0x56, 0x42, 0x40, 0, 0, 0x2A,
        0xDE, 0xAD, 0xBE, 0xEF, 0x7E,
    };
    SubGhzHondaV2V3Decoder decoder;
    SubGhzHondaV2V3Signal signal;
    subghz_honda_v2_v3_init(&decoder);
    honda_v2_v3_wire(v2, sizeof(v2), 96, 3000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v2_v3(&decoder, &signal));

    const uint8_t payload[12] = {0xAB, 0xCD, 0x8C, 0x82, 1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t v3[15];
    honda_v3_test_frame(0x3D, payload, v3);
    v3[14] ^= 1;
    pulse_count = 0;
    subghz_honda_v2_v3_init(&decoder);
    honda_v2_v3_wire(v3, sizeof(v3), 250, 4000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v2_v3(&decoder, &signal));
    honda_v3_test_frame(0x3D, payload, v3);
    v3[0] = 0x6B;
    pulse_count = 0;
    subghz_honda_v2_v3_init(&decoder);
    honda_v2_v3_wire(v3, sizeof(v3), 250, 4000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v2_v3(&decoder, &signal));
    pulse_count = 0;
    subghz_honda_v2_v3_init(&decoder);
    honda_v2_v3_wire(v2, 9, 96, 3000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v2_v3(&decoder, &signal));
}

static void test_honda_v2_v3_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "HondaV2&V3");
    params.bit_count = 148u;
    params.key_value = 0x1234562ADEADBEEFULL;
    params.key2 = 0x10000417EULL;
    params.key2_present = true;
    params.btn = 0x40u;
    uint32_t required = subghz_honda_v2_v3_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_honda_v2_v3_encode(&params, out, 256u, 1u));
    SubGhzHondaV2V3Decoder decoder;
    SubGhzHondaV2V3Signal signal;
    subghz_honda_v2_v3_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_honda_v2_v3_feed(&decoder, true,
                                                       out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_honda_v2_v3_feed(&decoder, false,
                                                      out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_HEX32(0x123456u, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x40u, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_honda_v2_v3_encode(&params, out, required - 1u, 1u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v2_v3_required_pairs(&params, 1u));

    const uint8_t payloads[2][12] = {
        {0xAB, 0xCD, 0x8C, 0x82, 1, 2, 3, 4, 5, 6, 7, 8},
        {0x10, 0x20, 0x30, 0x40, 0x50, 0x60, 0x70, 1, 2, 3, 4, 5},
    };
    for (uint8_t variant = 0; variant < 2u; variant++) {
        uint8_t raw[15];
        honda_v3_test_frame(variant == 0u ? 0x3Du : 0x41u, payloads[variant], raw);
        SubGhzKeyExtension extension = {.raw = raw, .raw_len = sizeof(raw)};
        memset(&params, 0, sizeof(params));
        strcpy(params.protocol, "HondaV2&V3");
        params.bit_count = 120u;
        params.extension = &extension;
        required = subghz_honda_v2_v3_required_pairs(&params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_honda_v2_v3_encode(&params, out, 256u, 1u));
        subghz_honda_v2_v3_init(&decoder);
        found = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (out[i].high_us && subghz_honda_v2_v3_feed(&decoder, true,
                                                           out[i].high_us, &signal))
                found++;
            if (out[i].low_us && subghz_honda_v2_v3_feed(&decoder, false,
                                                          out[i].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(1u, found);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, signal.raw, sizeof(raw));
        TEST_ASSERT_EQUAL_HEX32(variant == 0u ? 0xABCDu : 0u, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(variant == 0u ? 0x8Cu : 0u, signal.button);
        TEST_ASSERT_TRUE(signal.crc_valid);
    }
    params.bit_count = 120u;
    params.extension = NULL;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v2_v3_required_pairs(&params, 1u));
}

static void continental_frame(uint32_t id, uint8_t button, uint32_t sequence,
                              uint32_t encrypted, uint8_t raw[14])
{
    memset(raw, 0, 14);
    raw[0] = id >> 24;
    raw[1] = id >> 16;
    raw[2] = id >> 8;
    raw[3] = id;
    raw[4] = 0x10;
    raw[5] = button << 4;
    raw[6] = sequence >> 16;
    raw[7] = sequence >> 8;
    raw[8] = sequence;
    raw[9] = encrypted >> 24;
    raw[10] = encrypted >> 16;
    raw[11] = encrypted >> 8;
    raw[12] = encrypted;
    for (uint8_t i = 0; i < 13u; i++)
        raw[13] ^= raw[i];
}

static void continental_wire(const uint8_t raw[14], uint32_t gap)
{
    for (uint8_t i = 0; i < 48u; i++)
        manchester_bit(true, 100);
    bits64(0xF0F06, 20, 100);
    for (uint8_t i = 0; i < 14u; i++)
        bits64(raw[i], 8, 100);
    if (gap != 0u)
        emit(false, gap);
}

static uint8_t feed_continental(SubGhzContinentalDecoder *decoder,
                                SubGhzContinentalSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzContinentalSignal signal;
        if (subghz_continental_feed(decoder, pulses[i].level,
                                    pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_continental_exact_tx_rx(void)
{
    uint8_t raw[14];
    continental_frame(0x30010883, 1, 0x22BC, 0xDBC2FF92, raw);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Continental-KR5V2X");
    params.bit_count = 112u;
    for (uint8_t i = 0; i < 8u; i++)
        params.key_value = (params.key_value << 8) | raw[i];
    for (uint8_t i = 8; i < 14u; i++)
        params.key2 = (params.key2 << 8) | raw[i];
    params.key2_present = true;
    const uint32_t required = subghz_continental_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_continental_encode(&params, out, 512u, 1u));
    SubGhzContinentalDecoder decoder;
    subghz_continental_init(&decoder);
    SubGhzContinentalSignal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_continental_feed(&decoder, true,
                                                       out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_continental_feed(&decoder, false,
                                                      out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_HEX32(0x30010883, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1u, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_continental_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_continental_required_pairs(&params, 1u));
}

static void test_continental_reference_and_copies(void)
{
    uint8_t raw[14];
    continental_frame(0x30010883, 1, 0x22BC, 0xDBC2FF92, raw);
    SubGhzContinentalDecoder decoder;
    subghz_continental_init(&decoder);
    continental_wire(raw, 1416);
    SubGhzContinentalSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_continental(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x30010883, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x22BC, signal.counter);
    uint64_t data = 0;
    uint64_t extra = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | raw[i];
    for (uint8_t i = 8; i < 14u; i++)
        extra = (extra << 8) | raw[i];
    TEST_ASSERT_EQUAL_HEX64(data, signal.data);
    TEST_ASSERT_EQUAL_HEX64(extra, signal.extra);
    pulse_count = 0;
    continental_wire(raw, 0);
    TEST_ASSERT_EQUAL_UINT8(0, feed_continental(&decoder, &signal));
    TEST_ASSERT_TRUE(subghz_continental_flush(&decoder, &signal));
}

static void test_continental_rejections_and_button_zero(void)
{
    uint8_t raw[14];
    continental_frame(0xF42E6789, 0, 1522, 0x9391771C, raw);
    SubGhzContinentalDecoder decoder;
    subghz_continental_init(&decoder);
    continental_wire(raw, 1001);
    SubGhzContinentalSignal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_continental(&decoder, &signal));
    TEST_ASSERT_EQUAL_UINT8(0, signal.button);
    raw[13] ^= 1;
    pulse_count = 0;
    subghz_continental_init(&decoder);
    continental_wire(raw, 1001);
    TEST_ASSERT_EQUAL_UINT8(0, feed_continental(&decoder, &signal));
    continental_frame(0, 1, 1522, 1, raw);
    pulse_count = 0;
    subghz_continental_init(&decoder);
    continental_wire(raw, 1001);
    TEST_ASSERT_EQUAL_UINT8(0, feed_continental(&decoder, &signal));
    continental_frame(0xF42E6789, 1, 1522, 1, raw);
    pulse_count = 0;
    for (uint16_t i = 0; i < 300u; i++)
        half((i & 1u) == 0u, 160);
    emit(false, 2000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_continental(&decoder, &signal));
}

static void honda_v10_frame(uint32_t serial, uint8_t button, uint8_t flags,
                            uint32_t counter, uint8_t status, uint32_t tail,
                            uint8_t raw[12])
{
    raw[0] = serial >> 16;
    raw[1] = serial >> 8;
    raw[2] = serial;
    raw[3] = (button << 4) | flags;
    const uint32_t inverted = 0xFFFFFFu ^ counter;
    raw[4] = inverted >> 16;
    raw[5] = inverted >> 8;
    raw[6] = inverted;
    raw[7] = status;
    for (uint8_t i = 0; i < 4u; i++)
        raw[8u + i] = tail >> (24u - 8u * i);
}

static void honda_v10_wire(const uint8_t raw[12], uint8_t cycles,
                           bool invert, uint8_t bits)
{
    const bool first_bit = ((raw[0] >> 7) & 1u) != 0u;
    const bool first = (first_bit != invert) ? false : true;
    const uint16_t length = 2u * cycles;
    for (uint16_t i = 0; i < length; i++)
        half(((length - 1u - i) & 1u) == 0u ? first : !first, 104);
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = ((raw[i / 8u] >> (7u - i % 8u)) & 1u) != 0u;
        const bool one = bit != invert;
        half(one ? false : true, 104);
        half(one ? true : false, 104);
    }
    half(true, 104);
    pulses[pulse_count].level = false;
    pulses[pulse_count++].duration = 9000;
}

static uint8_t feed_honda_v10(SubGhzHondaV10Decoder *decoder,
                              SubGhzHondaV10Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV10Signal signal;
        if (subghz_honda_v10_feed(decoder, pulses[i].level,
                                  pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_honda_v10_reference_and_short_frame(void)
{
    uint8_t raw[12];
    honda_v10_frame(0xA1B2C3, 0x0F, 7, 0x012345, 0x42, 0x0BADF00D, raw);
    const bool inverted[] = {false, true};
    for (uint8_t i = 0; i < 2u; i++) {
        SubGhzHondaV10Decoder decoder;
        subghz_honda_v10_init(&decoder);
        pulse_count = 0;
        honda_v10_wire(raw, 30, inverted[i], 96);
        SubGhzHondaV10Signal signal;
        TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v10(&decoder, &signal));
        TEST_ASSERT_EQUAL_HEX32(0xA1B2C3, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(0x0F, signal.button);
        TEST_ASSERT_EQUAL_HEX16(0x2345, signal.counter);
        TEST_ASSERT_EQUAL_HEX32(0x0BADF00D, signal.tail);
    }
    SubGhzHondaV10Decoder decoder;
    subghz_honda_v10_init(&decoder);
    pulse_count = 0;
    honda_v10_wire(raw, 30, false, 90);
    SubGhzHondaV10Signal signal;
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v10(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x0BADF000, signal.tail);
}

static void test_honda_v10_gating_and_continental_suppression(void)
{
    uint8_t raw[12];
    SubGhzHondaV10Decoder decoder;
    SubGhzHondaV10Signal signal;
    honda_v10_frame(0xA1B2C3, 0x0F, 6, 1, 0, 0, raw);
    subghz_honda_v10_init(&decoder);
    honda_v10_wire(raw, 30, false, 96);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v10(&decoder, &signal));
    honda_v10_frame(0xA1B2C3, 0x0D, 7, 1, 0, 0, raw);
    pulse_count = 0;
    subghz_honda_v10_init(&decoder);
    honda_v10_wire(raw, 30, false, 96);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v10(&decoder, &signal));
    honda_v10_frame(0, 0x0F, 7, 1, 0, 0, raw);
    pulse_count = 0;
    subghz_honda_v10_init(&decoder);
    honda_v10_wire(raw, 30, false, 96);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v10(&decoder, &signal));
    honda_v10_frame(0xA1B2C3, 0x0F, 7, 1, 0, 0, raw);
    pulse_count = 0;
    subghz_honda_v10_init(&decoder);
    honda_v10_wire(raw, 30, false, 80);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v10(&decoder, &signal));

    const uint8_t continental[14] = {
        0x30, 0x01, 0x08, 0x83, 0x60, 0x10, 0x00,
        0x22, 0xBC, 0xDB, 0xC2, 0xFF, 0x92, 0x20,
    };
    pulse_count = 0;
    continental_wire(continental, 1001);
    TEST_ASSERT_EQUAL_UINT8(0, feed_honda_v10(&decoder, &signal));
    uint8_t bad[14];
    memcpy(bad, continental, 14);
    bad[13] ^= 1;
    pulse_count = 0;
    subghz_honda_v10_init(&decoder);
    continental_wire(bad, 1001);
    TEST_ASSERT_EQUAL_UINT8(1, feed_honda_v10(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x7BBE4F, signal.serial);
}

static void copy_to_adapter(void)
{
    TEST_ASSERT_LESS_OR_EQUAL_UINT16(PACKET_PULSE_COUNT_MAX, pulse_count);
    for (uint16_t i = 0; i < pulse_count; i++) {
        if (i > 0u)
            TEST_ASSERT_NOT_EQUAL(pulses[i - 1u].level, pulses[i].level);
        subghz_decenc_ctl.pulse_times[i] = pulses[i].duration;
    }
}

static void test_honda_v10_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Honda V10");
    params.bit_count = 96u;
    params.key_value = 0xA1B2C3F7FEDCBA42ULL;
    params.key2 = 0x0BADF00Du;
    params.key2_present = true;
    const uint32_t required = subghz_honda_v10_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_honda_v10_encode(&params, out, 256u, 1u));
    uint8_t raw[12];
    honda_v10_frame(0xA1B2C3, 0x0F, 7, 0x012345, 0x42, 0x0BADF00D, raw);
    honda_v10_wire(raw, 30, false, 96);
    const uint16_t reference_count = pulse_count;
    TestPulse reference[256];
    memcpy(reference, pulses, sizeof(reference));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us) emit(true, out[i].high_us);
        if (out[i].low_us) emit(false, out[i].low_us);
    }
    const uint16_t common = reference_count < pulse_count ? reference_count : pulse_count;
    for (uint16_t i = 0; i < common; i++) {
        TEST_ASSERT_EQUAL_UINT8(reference[i].level, pulses[i].level);
        TEST_ASSERT_EQUAL_UINT32(reference[i].duration, pulses[i].duration);
    }
    TEST_ASSERT_EQUAL_UINT16(reference_count, pulse_count);
    SubGhzHondaV10Decoder decoder;
    subghz_honda_v10_init(&decoder);
    SubGhzHondaV10Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_honda_v10_feed(&decoder, true,
                                                     out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_honda_v10_feed(&decoder, false,
                                                    out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.tail);
    TEST_ASSERT_EQUAL_HEX32(0xA1B2C3, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0F, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x2345, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_honda_v10_encode(&params, out, required - 1u, 1u));
    params.key_value &= ~(0x0FULL << 32);
    params.key_value |= 6ULL << 32;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_honda_v10_required_pairs(&params, 1u));
}

static uint64_t mitsubishi_v1_data(uint32_t id, uint8_t fix, uint8_t button,
                                   uint16_t counter, uint64_t hop)
{
    return ((uint64_t)id << 32) | ((uint64_t)fix << 24) |
           ((uint64_t)button << 20) | ((uint64_t)counter << 10) | (hop >> 32);
}

static void mitsubishi_v1_frame_bits(uint64_t data, uint64_t hop)
{
    for (uint8_t i = 0; i < 96u; i++) {
        const bool bit = i < 64u ? ((data >> (63u - i)) & 1u) != 0u
                                 : ((hop >> (95u - i)) & 1u) != 0u;
        manchester_bit(bit, 200);
    }
}

static void mitsubishi_v1_wire(uint64_t data, uint64_t hop, uint8_t preamble_cells)
{
    pulse_count = 0;
    for (uint8_t i = 0; i < preamble_cells; i++) {
        emit(true, 200);
        emit(false, 200);
    }
    mitsubishi_v1_frame_bits(data, hop);
    emit(false, 3000);
}

static uint8_t feed_mitsubishi_v1(SubGhzMitsubishiV1Decoder *decoder,
                                  SubGhzMitsubishiV1Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMitsubishiV1Signal signal;
        if (subghz_mitsubishi_v1_feed(decoder, pulses[i].level,
                                      pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_mitsubishi_v1_reference_and_any_fob(void)
{
    const uint64_t data = 0x1260F206E02E46F6ULL;
    const uint64_t hop = 0x2F6CABD5F47ULL;
    SubGhzMitsubishiV1Decoder decoder;
    SubGhzMitsubishiV1Signal signal;
    subghz_mitsubishi_v1_init(&decoder);
    mitsubishi_v1_wire(data, hop, 8);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mitsubishi_v1(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(data, signal.data);
    TEST_ASSERT_EQUAL_HEX64(hop, signal.hop);
    TEST_ASSERT_EQUAL_HEX32(0x1260F206, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x391, signal.counter);

    const uint32_t ids[] = {0x1E4C11A7, 0x1E4D11A7, 0x1FFFFFFF, 0x10000000};
    for (uint8_t i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
        subghz_mitsubishi_v1_init(&decoder);
        mitsubishi_v1_wire(mitsubishi_v1_data(ids[i], 0xE0, 8, 0x155, hop),
                           hop, 13);
        TEST_ASSERT_EQUAL_UINT8(1, feed_mitsubishi_v1(&decoder, &signal));
        TEST_ASSERT_EQUAL_HEX32(ids[i], signal.serial);
        TEST_ASSERT_EQUAL_HEX16(0x155, signal.counter);
    }
}

static void test_mitsubishi_v1_rejections_and_noise_recovery(void)
{
    const uint64_t hop = 0x2F6CABD5F47ULL;
    const uint32_t id = 0x1260F206;
    SubGhzMitsubishiV1Decoder decoder;
    SubGhzMitsubishiV1Signal signal;
    subghz_mitsubishi_v1_init(&decoder);
    mitsubishi_v1_wire(mitsubishi_v1_data(id, 0xE1, 2, 0x391, hop), hop, 8);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mitsubishi_v1(&decoder, &signal));
    mitsubishi_v1_wire(mitsubishi_v1_data(id, 0xE0, 2, 0x391, hop & ~1ULL),
                       hop & ~1ULL, 8);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mitsubishi_v1(&decoder, &signal));
    mitsubishi_v1_wire(mitsubishi_v1_data(0x0260F206, 0xE0, 2, 0x391, hop),
                       hop, 8);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mitsubishi_v1(&decoder, &signal));
    mitsubishi_v1_wire(mitsubishi_v1_data(id, 0xE0, 2, 0x391, hop), hop, 7);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mitsubishi_v1(&decoder, &signal));

    subghz_mitsubishi_v1_init(&decoder);
    pulse_count = 0;
    for (uint16_t i = 0; i < 250u; i++)
        manchester_bit(((i * 7u + i / 3u) % 5u) < 2u, 200);
    for (uint8_t i = 0; i < 15u; i++)
        manchester_bit(false, 200);
    for (uint8_t i = 3; i < 96u; i++) {
        const uint64_t data = mitsubishi_v1_data(id, 0xE0, 2, 0x391, hop);
        const bool bit = i < 64u ? ((data >> (63u - i)) & 1u) != 0u
                                 : ((hop >> (95u - i)) & 1u) != 0u;
        manchester_bit(bit, 200);
    }
    emit(false, 3000);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mitsubishi_v1(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x1260F206E02E46F6ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(hop, signal.hop);
}

static void test_mitsubishi_v1_same_frame_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Mitsubishi V1");
    params.bit_count = 96;
    params.key_value = 0x1260F206E02E46F6ULL;
    params.key2 = 0x2F6CABD5F47ULL;
    params.key2_present = true;
    const uint32_t required = subghz_mitsubishi_v1_required_pairs(&params, 1);
    TEST_ASSERT_TRUE(required > 0u && required <= 680u);
    SubGhzRawPair out[680];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_mitsubishi_v1_encode(&params, out, 680, 1));
    TEST_ASSERT_EQUAL_UINT32(21400, out[247].low_us);
    TEST_ASSERT_EQUAL_UINT32(600, out[required - 1u].low_us);
    uint8_t copy_gaps = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].low_us == 21800u)
            copy_gaps++;
    }
    TEST_ASSERT_EQUAL_UINT8(3, copy_gaps);

    SubGhzMitsubishiV1Decoder decoder;
    SubGhzMitsubishiV1Signal signal;
    subghz_mitsubishi_v1_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_mitsubishi_v1_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_mitsubishi_v1_feed(&decoder, false, out[i].low_us, &signal)) {
            found++;
            TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
            TEST_ASSERT_EQUAL_HEX64(params.key2, signal.hop);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(4, found);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mitsubishi_v1_required_pairs(&params, 2));
    TEST_ASSERT_EQUAL_UINT32(0,
        subghz_mitsubishi_v1_encode(&params, out, required - 1u, 1));
}

static void mazda_v2_test_bit(bool *high, bool bit)
{
    if (!*high) {
        if (bit) {
            emit(true, 1000);
            *high = true;
        } else {
            emit(true, 500);
            emit(false, 500);
        }
    } else if (!bit) {
        emit(false, 1000);
        *high = false;
    } else {
        emit(false, 500);
        emit(true, 500);
    }
}

static void mazda_v2_test_frame(uint64_t data, uint16_t preamble_pairs,
                                uint8_t sync)
{
    pulse_count = 0;
    emit(true, 3000);
    for (uint16_t i = 0; i < preamble_pairs; i++) {
        emit(false, 500);
        if (i + 1u < preamble_pairs)
            emit(true, 500);
    }
    uint8_t bytes[9] = {sync};
    for (uint8_t i = 0; i < 8u; i++)
        bytes[i + 1u] = data >> (56u - 8u * i);
    bool high = false;
    for (uint8_t i = 0; i < 71u; i++)
        mazda_v2_test_bit(&high,
            ((bytes[i >> 3] >> (7u - (i & 7u))) & 1u) != 0u);
    emit(!high, 500);
    emit(high, 500);
    emit(true, 3000);
}

static uint8_t feed_mazda_v2(SubGhzMazdaV2Decoder *decoder, bool invert,
                             SubGhzMazdaV2Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMazdaV2Signal signal;
        if (subghz_mazda_v2_feed(decoder, pulses[i].level ^ invert,
                                 pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_mazda_v2_next_key_oracle(void)
{
    static const struct {
        uint64_t key;
        uint64_t output[4];
    } vectors[] = {
        {0x085CC1A519FA77AAULL, {0x085CC0B6020277AAULL, 0x045CC0B6020277AAULL, 0x085CC0B6020277AAULL, 0x105CC0B6020277AAULL}},
        {0x105CC1A51BF277AAULL, {0x105CC2AEC3FA77AAULL, 0x045CC2AEC3FA77AAULL, 0x085CC2AEC3FA77AAULL, 0x105CC2AEC3FA77AAULL}},
        {0x043301A5188277AAULL, {0x043301A5188A77AAULL, 0x043301A5188A77AAULL, 0x083301A5188A77AAULL, 0x103301A5188A77AAULL}},
        {0x0821D1B458434D36ULL, {0x08212713A04BD908ULL, 0x04213E13A84993D0ULL, 0x08212713A04BD908ULL, 0x10212713A04BD908ULL}},
        {0x0821B8E088833ED2ULL, {0x0821877CA088C596ULL, 0x04219E7CA88A8F4EULL, 0x0821877CA088C596ULL, 0x1021877CA088C596ULL}},
        {0x0821D8DE08AA3CA2ULL, {0x082107F078B0E6F4ULL, 0x042107F070B244FCULL, 0x082107F078B0E6F4ULL, 0x102107F078B0E6F4ULL}},
        {0x0821D1B459426E26ULL, {0x08212613A14A8CACULL, 0x04213E13B94B83D0ULL, 0x08212613A14A8CACULL, 0x10212613A14A8CACULL}},
        {0x0821B8E089821DC2ULL, {0x0821867CA1899032ULL, 0x04219E7CB9889F4EULL, 0x0821867CA1899032ULL, 0x1021867CA1899032ULL}},
        {0x0421C9B45041715AULL, {0x04213E13A84993D0ULL, 0x04213E13A84993D0ULL, 0x08212713A04BD908ULL, 0x10212713A04BD908ULL}},
        {0x0421A0E0808102BEULL, {0x04219E7CA88A8F4EULL, 0x04219E7CA88A8F4EULL, 0x0821877CA088C596ULL, 0x1021877CA088C596ULL}},
        {0x0421D8DE00A84A8AULL, {0x042107F070B244FCULL, 0x042107F070B244FCULL, 0x082107F078B0E6F4ULL, 0x102107F078B0E6F4ULL}},
        {0x0421C9B44143615AULL, {0x04213E13B94B83D0ULL, 0x04213E13B94B83D0ULL, 0x08212613A14A8CACULL, 0x10212613A14A8CACULL}},
        {0x0A403C126FFD9954ULL, {0x0A408173700462FCULL, 0x06408973580753F0ULL, 0x0A408173700462FCULL, 0x0E408173700462FCULL}},
        {0x0E403C126F2D9954ULL, {0x0E404C7437347B2AULL, 0x06404C742F353E12ULL, 0x0A404C7437347B2AULL, 0x0E404C7437347B2AULL}},
        {0x841B77AE0BF34DACULL, {0x841B06837BFBF624ULL, 0x841B06837BFBF624ULL, 0x881B068363FA673CULL, 0x901B068363FA673CULL}},
        {0x0A07CE91E5906136ULL, {0x0A07BE4BD59B1A14ULL, 0x0607BD484D981438ULL, 0x0A07BE4BD59B1A14ULL, 0x0E07BE4BD59B1A14ULL}},
        {0x08EB16E0A1C54AECULL, {0x08EB997B39CF0C84ULL, 0x04EB817B21CE03F8ULL, 0x08EB997B39CF0C84ULL, 0x10EB997B39CF0C84ULL}},
        {0x10D2E144D6E8F2CEULL, {0x10D2A83476F3C9C6ULL, 0x04D2A83466F3C156ULL, 0x08D2A83476F3C9C6ULL, 0x10D2A83476F3C9C6ULL}},
        {0x84AA4E85B0D6E28AULL, {0x84AA438C10DE91B4ULL, 0x84AA438C10DE91B4ULL, 0x88AA5A8D08DFDF4CULL, 0x90AA5A8D08DFDF4CULL}},
        {0x06F474FFB8E8AB14ULL, {0x06F4A88F90F27F20ULL, 0x06F4A88F90F27F20ULL, 0x0AF4A88E98F0EA18ULL, 0x0EF4A88E98F0EA18ULL}},
        {0x84BC79F8ADA711FCULL, {0x84BC4FB65DAD7EB4ULL, 0x84BC4FB65DAD7EB4ULL, 0x88BC4CB5F5AF652CULL, 0x90BC4CB5F5AF652CULL}},
        {0x8A2199E83F5A101EULL, {0x8A2131225F616D16ULL, 0x862131213F62AE4AULL, 0x8A2131225F616D16ULL, 0x8E2131225F616D16ULL}},
        {0x0E3CFC387DFAE6B8ULL, {0x0E3C9D586E007FC8ULL, 0x063C8D587E035C9CULL, 0x0A3C9D586E007FC8ULL, 0x0E3C9D586E007FC8ULL}},
        {0x085639B16B714B4EULL, {0x0856A502DB7B21F2ULL, 0x0456A502C37AB0EAULL, 0x0856A502DB7B21F2ULL, 0x1056A502DB7B21F2ULL}},
        {0x8A4B0EC76D00616CULL, {0x8A4B59520D08A166ULL, 0x864B5A51050887C2ULL, 0x8A4B59520D08A166ULL, 0x8E4B59520D08A166ULL}},
        {0x841A50D59C0AA21AULL, {0x841AF65ED412CA30ULL, 0x841AF65ED412CA30ULL, 0x881AFE5EDC13DD98ULL, 0x901AFE5EDC13DD98ULL}},
        {0x0A1ECD02ED7C0CBCULL, {0x0A1E9C1D6D875716ULL, 0x061E8C1EFD8670AAULL, 0x0A1E9C1D6D875716ULL, 0x0E1E9C1D6D875716ULL}},
        {0x8A86B3D3CDBDF612ULL, {0x8A864F7BB5C791C0ULL, 0x86865F7865C6BBB0ULL, 0x8A864F7BB5C791C0ULL, 0x8E864F7BB5C791C0ULL}},
        {0x0E81DA7F6993082CULL, {0x0E81A9A55199715AULL, 0x0681B1A549987E26ULL, 0x0A81A9A55199715AULL, 0x0E81A9A55199715AULL}},
        {0x0E716E1E6CED8136ULL, {0x0E71A86F84F542BEULL, 0x0671A86E94F57D1EULL, 0x0A71A86F84F542BEULL, 0x0E71A86F84F542BEULL}},
        {0x0A07B27A78869B5AULL, {0x0A078DE6508D601EULL, 0x060794E6588F2AC6ULL, 0x0A078DE6508D601EULL, 0x0E078DE6508D601EULL}},
        {0x102B4C36D0DB7FECULL, {0x102B170468E0B5C6ULL, 0x042B170560E220FEULL, 0x082B170468E0B5C6ULL, 0x102B170468E0B5C6ULL}},
        {0x08C78FB373FFBFF6ULL, {0x08C785D274053416ULL, 0x04C78DD27C0423BEULL, 0x08C785D274053416ULL, 0x10C785D274053416ULL}},
        {0x04A69BA126CD29B2ULL, {0x04A63C18C6D4B318ULL, 0x04A63C18C6D4B318ULL, 0x08A62C18D6D7904CULL, 0x10A62C18D6D7904CULL}},
        {0x101CE28856D20E5EULL, {0x101CEC80EED87B14ULL, 0x041CEC80EEDB4094ULL, 0x081CEC80EED87B14ULL, 0x101CEC80EED87B14ULL}},
        {0x0AB911499417AAB8ULL, {0x0AB9A7AC1C1EAAFCULL, 0x06B9B7AC5C1E6354ULL, 0x0AB9A7AC1C1EAAFCULL, 0x0EB9A7AC1C1EAAFCULL}},
        {0x10C88EAB2F9AD4BAULL, {0x10C8EF7A2FA2C102ULL, 0x04C8EF798FA1140AULL, 0x08C8EF7A2FA2C102ULL, 0x10C8EF7A2FA2C102ULL}},
        {0x0E0F3414C47C9C0CULL, {0x0E0F8E0B3487C7A6ULL, 0x060F8C0BFC854AB2ULL, 0x0A0F8E0B3487C7A6ULL, 0x0E0F8E0B3487C7A6ULL}},
        {0x0A674CF841EE8AB8ULL, {0x0A67A88899F76D9CULL, 0x0667A88891F5CF94ULL, 0x0A67A88899F76D9CULL, 0x0E67A88899F76D9CULL}},
        {0x088EB22E1EA5A35EULL, {0x088E8760E6AECE42ULL, 0x048E8760E6ADF5C2ULL, 0x088E8760E6AECE42ULL, 0x108E8760E6AECE42ULL}},
    };
    static const uint8_t commands[4] = {8, 1, 2, 4};
    for (uint8_t i = 0; i < 40u; i++) {
        for (uint8_t j = 0; j < 4u; j++)
            TEST_ASSERT_EQUAL_HEX64(vectors[i].output[j],
                subghz_mazda_v2_next_key(vectors[i].key, commands[j]));
    }
}

static void test_mazda_v2_reference_rx_and_rejections(void)
{
    const uint64_t key = 0x0821C13B8C1C4180ULL;
    SubGhzMazdaV2Decoder decoder;
    SubGhzMazdaV2Signal signal;
    for (uint8_t invert = 0; invert < 2u; invert++) {
        subghz_mazda_v2_init(&decoder);
        mazda_v2_test_frame(key, 180, 0xEC);
        TEST_ASSERT_EQUAL_UINT8(1, feed_mazda_v2(&decoder, invert, &signal));
        TEST_ASSERT_EQUAL_HEX64(key, signal.data);
        TEST_ASSERT_EQUAL_UINT8(8, signal.button);
        TEST_ASSERT_EQUAL_UINT8(0x83, signal.counter);
    }
    const uint8_t bad_sync[] = {0xED, 0xAC};
    for (uint8_t i = 0; i < 2u; i++) {
        subghz_mazda_v2_init(&decoder);
        mazda_v2_test_frame(key, 180, bad_sync[i]);
        TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v2(&decoder, false, &signal));
    }
    subghz_mazda_v2_init(&decoder);
    mazda_v2_test_frame((key & 0x00FFFFFFFFFFFFFFULL) | 0x7F00000000000000ULL,
                        180, 0xEC);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v2(&decoder, false, &signal));
    subghz_mazda_v2_init(&decoder);
    mazda_v2_test_frame(key, 100, 0xEC);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v2(&decoder, false, &signal));
    subghz_mazda_v2_init(&decoder);
    mazda_v2_test_frame(key, 101, 0xEC);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mazda_v2(&decoder, false, &signal));
}

static void test_mazda_v2_tx_rx_and_fields(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Mazda V2");
    params.bit_count = 63;
    params.key_value = 0x0821C13B8C1C4180ULL;
    params.btn = 8;
    const uint32_t required = subghz_mazda_v2_required_pairs(&params, 1);
    TEST_ASSERT_TRUE(required > 0u && required <= 1600u);
    SubGhzRawPair out[1600];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_mazda_v2_encode(&params, out, 1600, 1));
    const uint64_t next = 0x0821C03404244180ULL;
    TEST_ASSERT_EQUAL_HEX64(next, subghz_mazda_v2_next_key(params.key_value, 8));
    SubGhzMazdaV2Decoder decoder;
    SubGhzMazdaV2Signal signal;
    subghz_mazda_v2_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (subghz_mazda_v2_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_mazda_v2_feed(&decoder, false, out[i].low_us, &signal)) {
            found++;
            TEST_ASSERT_EQUAL_HEX64(next, signal.data);
            TEST_ASSERT_EQUAL_UINT8(8, signal.button);
            TEST_ASSERT_EQUAL_UINT8(0x84, signal.counter);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mazda_v2_required_pairs(&params, 2));
}

typedef struct {
    uint64_t data;
    uint32_t key2;
    uint32_t total_us;
    uint8_t preamble;
} RenaultArfVector;

static const RenaultArfVector renault_arf_vectors[] = {
    {0x560D8304EC7218DEULL, 0x35352, 81375, 16},
    {0x17F15BC6A8906A20ULL, 0x32B3C, 82875, 18},
    {0x045BA64945B12CEAULL, 0x2B8DB, 86460, 12},
    {0x2AAE4649D26A167BULL, 0x1F561, 84000, 20},
    {0xFB0551CAE5D25F8DULL, 0x27D81, 84000, 20},
    {0x32FCA308130075FFULL, 0x2ABB5, 81000, 16},
};

static SubGhzRawPair *renault_arf_encode_vector(const RenaultArfVector *vector,
                                                uint32_t *count)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Renault V1 (ARF)");
    params.bit_count = 82;
    params.key_value = vector->data;
    params.key2 = vector->key2;
    params.key2_present = true;
    params.variant = vector->preamble;
    *count = subghz_renault_v1_arf_required_pairs(&params, 1);
    if (*count == 0u)
        return NULL;
    SubGhzRawPair *out = malloc(*count * sizeof(*out));
    if (out && subghz_renault_v1_arf_encode(&params, out, *count, 1) != *count) {
        free(out);
        return NULL;
    }
    return out;
}

static uint8_t feed_renault_arf_pairs(SubGhzRenaultV1ArfDecoder *decoder,
                                      const SubGhzRawPair *out, uint32_t count,
                                      SubGhzRenaultV1ArfSignal *last)
{
    uint8_t found = 0;
    for (uint32_t i = 0; i < count; i++) {
        SubGhzRenaultV1ArfSignal signal;
        if (subghz_renault_v1_arf_feed(decoder, true, out[i].high_us, &signal)) {
            *last = signal;
            found++;
        }
        if (subghz_renault_v1_arf_feed(decoder, false, out[i].low_us, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_renault_arf_oracle_tx_rx(void)
{
    for (uint8_t i = 0; i < sizeof(renault_arf_vectors) / sizeof(renault_arf_vectors[0]); i++) {
        const RenaultArfVector *vector = &renault_arf_vectors[i];
        uint32_t count;
        SubGhzRawPair *out = renault_arf_encode_vector(vector, &count);
        TEST_ASSERT_NOT_NULL(out);
        TEST_ASSERT_EQUAL_UINT32(1000, out[0].high_us);
        TEST_ASSERT_EQUAL_UINT32(vector->preamble == 12u ? 140 : 125, out[0].low_us);
        TEST_ASSERT_EQUAL_UINT32(1500, out[count - 1u].low_us);
        uint64_t total = 0;
        for (uint32_t j = 0; j < count; j++)
            total += out[j].high_us + out[j].low_us;
        TEST_ASSERT_EQUAL_UINT64((uint64_t)vector->total_us * 10u, total);
        SubGhzRenaultV1ArfDecoder decoder;
        SubGhzRenaultV1ArfSignal signal;
        subghz_renault_v1_arf_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(1, feed_renault_arf_pairs(&decoder, out, count, &signal));
        TEST_ASSERT_EQUAL_HEX64(vector->data, signal.data);
        TEST_ASSERT_EQUAL_HEX32(vector->key2, signal.key2);
        TEST_ASSERT_EQUAL_HEX32(vector->data >> 40, signal.serial);
        TEST_ASSERT_EQUAL_UINT8((vector->data >> 32) & 0xFFu, signal.button);
        TEST_ASSERT_EQUAL_UINT8((vector->data >> 24) & 0xFFu, signal.counter);
        TEST_ASSERT_EQUAL_UINT8(vector->preamble, signal.preamble);
        free(out);
    }
}

static uint64_t renault_arf_make(uint32_t serial, uint8_t button, uint8_t counter,
                                 uint32_t key2, uint8_t tag, uint8_t high2)
{
    uint64_t data = ((uint64_t)serial << 40) | ((uint64_t)button << 32) |
                    ((uint64_t)counter << 24) | 0x00A55A00ULL;
    uint8_t check = 0;
    for (uint8_t i = 0; i < 8u; i++)
        check ^= data >> (56u - 8u * i);
    check ^= (key2 >> 10) & 0xFFu;
    check ^= (key2 >> 2) & 0xFFu;
    const uint8_t wanted = (tag & 0x3Fu) | ((high2 ^ (key2 & 3u)) << 6);
    return data | (wanted ^ check);
}

static void test_renault_arf_gates_and_capacity(void)
{
    SubGhzRenaultV1ArfSignal signal;
    TEST_ASSERT_FALSE(subghz_renault_v1_arf_classify(
        renault_arf_make(0x2468AC, 0x06, 0x31, 0x08421, 0x13, 0), 0x08421, &signal));
    TEST_ASSERT_FALSE(subghz_renault_v1_arf_classify(
        renault_arf_make(0, 0x06, 1, 0x21234, 0x2A, 0), 0x21234, &signal));
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Renault V1");
    params.bit_count = 82;
    params.key_value = 0xFFFFFF04000000F8ULL;
    params.key2_present = true;
    params.variant = 20;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_renault_v1_arf_required_pairs(&params, 1));
    params.variant = 12;
    TEST_ASSERT_GREATER_THAN_UINT32(0, subghz_renault_v1_arf_required_pairs(&params, 1));
    params.bit_count = 88;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_renault_v1_arf_required_pairs(&params, 1));
}

static void datsun_test_frame(uint64_t data, uint32_t tail, uint16_t toggles)
{
    pulse_count = 0;
    emit(true, 200);
    emit(false, 2000);
    for (uint16_t i = 0; i < toggles; i++)
        emit((i & 1u) == 0u, 250);
    emit(false, 500);
    emit(true, 250);
    for (uint8_t i = 0; i < 88u; i++) {
        const bool bit = i < 64u ? ((data >> (63u - i)) & 1u) != 0u
                                 : ((tail >> (87u - i)) & 1u) != 0u;
        emit(!bit, 250);
        emit(bit, 250);
    }
    emit(true, 4000);
}

static uint8_t feed_datsun_pairs(SubGhzDatsunLadaDecoder *decoder,
                                 const SubGhzRawPair *out, uint32_t count,
                                 SubGhzDatsunLadaSignal *last)
{
    uint8_t found = 0;
    for (uint32_t i = 0; i < count; i++) {
        SubGhzDatsunLadaSignal signal;
        if (subghz_datsun_lada_feed(decoder, true, out[i].high_us, &signal)) {
            *last = signal;
            found++;
        }
        if (subghz_datsun_lada_feed(decoder, false, out[i].low_us, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_datsun_lada_anchor_and_rolling_tx(void)
{
    const uint64_t anchor = 0x12345678416A2A5CULL;
    const uint32_t tail = 0xE7A210;
    SubGhzDatsunLadaSignal signal;
    TEST_ASSERT_TRUE(subghz_datsun_lada_read_frame(anchor, tail, &signal));
    TEST_ASSERT_TRUE(signal.verified);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x40, signal.button);
    TEST_ASSERT_EQUAL_UINT8(0x5A, signal.counter);
    static const struct {
        uint8_t command;
        uint64_t data;
        uint32_t tail;
        uint8_t button;
        bool verified;
    } cases[] = {
        {1, 0x12345678416FBB7CULL, 0xD486B3, 0x40, true},
        {2, 0x12345678816FC003ULL, 0xEF66AC, 0x80, true},
        {4, 0x12345678216F014DULL, 0x5C3E68, 0x20, true},
        {8, 0x123456786B6C3D20ULL, 0x0AF2EA, 0x60, false},
    };
    for (uint8_t i = 0; i < 4u; i++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Datsun Lada");
        params.bit_count = 88;
        params.key_value = anchor;
        params.key2 = tail;
        params.key2_present = true;
        params.btn = cases[i].command;
        const uint32_t required = subghz_datsun_lada_required_pairs(&params, 1);
        TEST_ASSERT_TRUE(required > 0u && required < 3200u);
        SubGhzRawPair *out = malloc(required * sizeof(*out));
        TEST_ASSERT_NOT_NULL(out);
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_datsun_lada_encode(&params, out, required, 1));
        SubGhzDatsunLadaDecoder decoder;
        subghz_datsun_lada_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(2, feed_datsun_pairs(&decoder, out, required, &signal));
        TEST_ASSERT_EQUAL_HEX64(cases[i].data, signal.data);
        TEST_ASSERT_EQUAL_HEX32(cases[i].tail, signal.key2);
        TEST_ASSERT_EQUAL_UINT8(cases[i].button, signal.button);
        TEST_ASSERT_EQUAL_UINT8(cases[i].verified, signal.verified);
        TEST_ASSERT_EQUAL_UINT8(cases[i].verified ? 0x5B : 0, signal.counter);
        free(out);
    }
}

static void test_datsun_lada_rejections_and_preamble_gate(void)
{
    const uint64_t fiat = 0xEFB82D662234A66FULL;
    const uint32_t fiat_tail = 0x54FA6D;
    SubGhzDatsunLadaSignal signal;
    TEST_ASSERT_TRUE(subghz_datsun_lada_read_frame(fiat, fiat_tail, &signal));
    TEST_ASSERT_FALSE(signal.verified);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Datsun Lada");
    params.bit_count = 88;
    params.key_value = fiat;
    params.key2 = fiat_tail;
    params.key2_present = true;
    params.btn = 1;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_datsun_lada_required_pairs(&params, 1));
    TEST_ASSERT_FALSE(subghz_datsun_lada_read_frame(
        0x12345678416A2A5CULL, 0xE7A211, &signal));

    const uint16_t short_runs[] = {25, 29, 59};
    for (uint8_t i = 0; i < 3u; i++) {
        SubGhzDatsunLadaDecoder decoder;
        subghz_datsun_lada_init(&decoder);
        datsun_test_frame(0x12345678416A2A5CULL, 0xE7A210, short_runs[i]);
        uint8_t found = 0;
        for (uint16_t j = 0; j < pulse_count; j++) {
            if (subghz_datsun_lada_feed(&decoder, pulses[j].level,
                                        pulses[j].duration, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(1, found);
        TEST_ASSERT_TRUE(signal.verified);
    }
    SubGhzDatsunLadaDecoder decoder;
    subghz_datsun_lada_init(&decoder);
    datsun_test_frame(fiat, fiat_tail, 29);
    uint8_t found = 0;
    for (uint16_t j = 0; j < pulse_count; j++) {
        if (subghz_datsun_lada_feed(&decoder, pulses[j].level,
                                    pulses[j].duration, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(0, found);
}

static const uint16_t rv4_ok[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 250, 250, 250, 125, 125, 125, 3000
};

static const uint16_t rv4_ok2[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 125, 3000
};

static const uint16_t rv4_bad_xor[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 3000
};

static const uint16_t rv4_flip[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 250, 250, 250, 125, 125, 125, 3000
};

static const uint16_t rv4_bad_btn[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 250, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 250, 250, 125, 125, 125, 3000
};

static const uint16_t rv4_bad_pad[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 250, 250, 250, 125, 125, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 3000
};

static const uint16_t rv4_short[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 250, 250, 250, 125, 3000
};

static const uint16_t rv4_nopre[] = {
    1000, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 250, 250, 250, 125, 125, 125, 3000
};

static const uint16_t rv4_nosync[] = {
    700, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 250, 250, 250, 250, 125, 125, 125, 125, 250, 125, 125, 250, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 125, 125, 125, 125, 250, 125, 125, 250, 250, 125, 125, 250, 125, 125, 250, 250, 125, 125, 125, 125, 250, 250, 125, 125, 125, 125, 250, 125, 125, 125, 125, 250, 125, 125, 250, 125, 125, 125, 125, 250, 250, 250, 125, 125, 125, 3000
};

static uint8_t feed_renault_v4_oracle(SubGhzRenaultV4Decoder *decoder,
                                      const uint16_t *durations, uint16_t count,
                                      SubGhzRenaultV4Signal *last)
{
    bool level = true;
    uint8_t found = 0;
    for (uint16_t i = 0; i < count; i++) {
        SubGhzRenaultV4Signal signal;
        if (subghz_renault_v4_feed(decoder, level, durations[i], &signal)) {
            *last = signal;
            found++;
        }
        level = !level;
    }
    return found;
}

static void test_renault_v4_oracle_and_rejections(void)
{
    SubGhzRenaultV4Decoder decoder;
    SubGhzRenaultV4Signal signal;
    subghz_renault_v4_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_renault_v4_oracle(&decoder,
        rv4_ok, sizeof(rv4_ok) / sizeof(rv4_ok[0]), &signal));
    TEST_ASSERT_EQUAL_HEX64(0x12AB34CDE55CB279ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x37718B, signal.tail);
    TEST_ASSERT_EQUAL_HEX32(0x12AB34CD, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0E, signal.button);
    TEST_ASSERT_EQUAL_UINT8(0x57, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(0, feed_renault_v4_oracle(&decoder,
        rv4_ok, sizeof(rv4_ok) / sizeof(rv4_ok[0]), &signal));
    subghz_renault_v4_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_renault_v4_oracle(&decoder,
        rv4_ok, sizeof(rv4_ok) / sizeof(rv4_ok[0]), &signal));
    subghz_renault_v4_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_renault_v4_oracle(&decoder,
        rv4_ok2, sizeof(rv4_ok2) / sizeof(rv4_ok2[0]), &signal));
    TEST_ASSERT_EQUAL_HEX64(0x00FE5A1B770C6BCFULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xD11B55, signal.tail);
    TEST_ASSERT_EQUAL_UINT8(0xC3, signal.counter);
    static const struct { const uint16_t *data; uint16_t count; } bad[] = {
        {rv4_bad_xor, sizeof(rv4_bad_xor) / sizeof(rv4_bad_xor[0])},
        {rv4_flip, sizeof(rv4_flip) / sizeof(rv4_flip[0])},
        {rv4_bad_btn, sizeof(rv4_bad_btn) / sizeof(rv4_bad_btn[0])},
        {rv4_bad_pad, sizeof(rv4_bad_pad) / sizeof(rv4_bad_pad[0])},
        {rv4_short, sizeof(rv4_short) / sizeof(rv4_short[0])},
        {rv4_nopre, sizeof(rv4_nopre) / sizeof(rv4_nopre[0])},
        {rv4_nosync, sizeof(rv4_nosync) / sizeof(rv4_nosync[0])},
    };
    for (uint8_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        subghz_renault_v4_init(&decoder);
        TEST_ASSERT_EQUAL_UINT8(0,
            feed_renault_v4_oracle(&decoder, bad[i].data, bad[i].count, &signal));
    }
}

static void opel_test_wire(uint64_t frame, uint8_t copies)
{
    pulse_count = 0;
    for (uint8_t copy = 0; copy < copies; copy++) {
        const uint8_t lead = copy == 0u ? 57u : 4u;
        for (uint8_t i = 0; i < lead; i++) {
            emit(true, 300);
            emit(false, 300);
        }
        emit(true, 300);
        emit(false, 600);
        emit(true, 600);
        for (int8_t i = 59; i >= 0; i--) {
            const uint16_t half = ((frame >> i) & 1u) ? 450u : 300u;
            emit(false, half);
            emit(true, half);
        }
        emit(false, copy + 1u == copies ? 10000u : 1200u);
    }
}

static void opel_held_wire(uint64_t frame, uint8_t copies)
{
    pulse_count = 0;
    for (uint8_t copy = 0; copy < copies; copy++) {
        for (uint8_t i = 0; i < 2u; i++) {
            emit(true, 300);
            emit(false, 300);
        }
        emit(true, 300);
        emit(false, 600);
        emit(true, 600);
        for (int8_t i = 31; i >= 0; i--) {
            const uint16_t half = ((frame >> i) & 1u) ? 450u : 300u;
            emit(false, half);
            emit(true, half);
        }
        emit(false, 11800);
    }
}

static uint8_t feed_opel_pulses(SubGhzOpelRollingDecoder *decoder, bool skew,
                                SubGhzOpelRollingSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        uint32_t duration = pulses[i].duration;
        if (skew)
            duration += pulses[i].level ? (uint32_t)-25 : 25u;
        SubGhzOpelRollingSignal signal;
        if (subghz_opel_rolling_feed(decoder, pulses[i].level, duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_renault_v4_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Renault/xHorse V4");
    params.bit_count = 88u;
    params.key_value = 0x12AB34CDE55CB279ULL;
    params.key2 = 0x37718Bu;
    params.key2_present = true;
    const uint32_t required = subghz_renault_v4_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_renault_v4_encode(&params, out, 256u, 1u));
    SubGhzRenaultV4Decoder decoder;
    subghz_renault_v4_init(&decoder);
    SubGhzRenaultV4Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_renault_v4_feed(&decoder, true,
                                                      out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_renault_v4_feed(&decoder, false,
                                                     out[i].low_us, &signal))
            found++;
    }
    subghz_renault_v4_init(&decoder);
    for (uint32_t i = 0; i + 1u < required; i++) {
        if (out[i].high_us) subghz_renault_v4_feed(&decoder, true, out[i].high_us, &signal);
        if (out[i].low_us) subghz_renault_v4_feed(&decoder, false, out[i].low_us, &signal);
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(params.key2, signal.tail);
    TEST_ASSERT_EQUAL_HEX32(0x12AB34CD, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0E, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x57, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_renault_v4_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_renault_v4_required_pairs(&params, 1u));
}

static void test_opel_rolling_reference_and_held(void)
{
    SubGhzOpelRollingDecoder decoder;
    SubGhzOpelRollingSignal signal;
    subghz_opel_rolling_init(&decoder);
    opel_test_wire(0xA71597D768EF12BULL, 3);
    TEST_ASSERT_EQUAL_UINT8(3, feed_opel_pulses(&decoder, false, &signal));
    TEST_ASSERT_EQUAL_HEX64(0xA71597D768EF12BULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x71597D, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0A, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x421, signal.counter);
    subghz_opel_rolling_init(&decoder);
    opel_test_wire(0xB71597D857F251BULL, 3);
    TEST_ASSERT_EQUAL_UINT8(3, feed_opel_pulses(&decoder, true, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x2F7, signal.counter);
    subghz_opel_rolling_init(&decoder);
    opel_held_wire(0x971597D6ULL, 5);
    TEST_ASSERT_EQUAL_UINT8(5, feed_opel_pulses(&decoder, false, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x971597D6, signal.data);
    TEST_ASSERT_EQUAL_UINT8(32, signal.bit_count);
    TEST_ASSERT_EQUAL_UINT8(9, signal.button);
    subghz_opel_rolling_init(&decoder);
    opel_held_wire(0x971597D7ULL, 2);
    TEST_ASSERT_EQUAL_UINT8(0, feed_opel_pulses(&decoder, false, &signal));
    for (uint8_t bit = 0; bit < 60u; bit++) {
        bool valid;
        (void)subghz_opel_rolling_next_key(0xA71597D768EF12BULL ^ (1ULL << bit), 1, &valid);
        TEST_ASSERT_FALSE(valid);
    }
}

static void test_opel_rolling_next_press_tx_rx(void)
{
    const uint8_t commands[] = {1, 2, 4, 8};
    for (uint8_t i = 0; i < 4u; i++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "Opel Rolling");
        params.bit_count = 60;
        params.key_value = 0xA71597D768EF12BULL;
        params.btn = commands[i];
        TEST_ASSERT_EQUAL_UINT32(251, subghz_opel_rolling_required_pairs(&params, 1));
        SubGhzRawPair out[251];
        TEST_ASSERT_EQUAL_UINT32(251,
            subghz_opel_rolling_encode(&params, out, 251, 1));
        SubGhzOpelRollingDecoder decoder;
        SubGhzOpelRollingSignal signal;
        subghz_opel_rolling_init(&decoder);
        uint8_t found = 0;
        for (uint16_t j = 0; j < 251u; j++) {
            if (subghz_opel_rolling_feed(&decoder, true, out[j].high_us, &signal))
                found++;
            if (subghz_opel_rolling_feed(&decoder, false, out[j].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(3, found);
        TEST_ASSERT_EQUAL_UINT8(commands[i] == 1u ? 0x0Bu : 0x0Au, signal.button);
        TEST_ASSERT_EQUAL_HEX16(0x422, signal.counter);
        TEST_ASSERT_EQUAL_HEX32(0xACA422, signal.plain);
    }
    bool valid;
    TEST_ASSERT_EQUAL_HEX64(0, subghz_opel_rolling_next_key(
        0xA71597D768EF12BULL ^ 1u, 1, &valid));
    TEST_ASSERT_FALSE(valid);
}

static uint8_t volvo_reverse8(uint8_t value)
{
    value = (value >> 4) | (value << 4);
    value = ((value & 0xCCu) >> 2) | ((value & 0x33u) << 2);
    return ((value & 0xAAu) >> 1) | ((value & 0x55u) << 1);
}

static uint64_t volvo_mask(uint8_t n, const uint8_t plain[6])
{
    uint8_t sum = n;
    uint8_t natural[7] = {n};
    for (uint8_t i = 0; i < 6u; i++) {
        sum += plain[i];
        natural[i + 1u] = plain[i] ^ n;
    }
    uint8_t frame[8] = {volvo_reverse8(sum)};
    for (uint8_t i = 0; i < 7u; i++) {
        if (sum & 1u) {
            frame[i + 1u] = natural[6u - i];
        } else {
            frame[i + 1u] = volvo_reverse8(natural[i]);
        }
    }
    uint64_t data = 0;
    for (uint8_t i = 0; i < 8u; i++)
        data = (data << 8) | frame[i];
    return data;
}

static void volvo_bits(uint64_t frame, uint8_t count)
{
    for (int8_t i = count - 1; i >= 0; i--) {
        const bool one = ((frame >> i) & 1u) != 0u;
        emit(true, one ? 600 : 300);
        emit(false, one ? 3400 : 3700);
    }
}

static void volvo_press(uint64_t frame, uint8_t pairs, uint32_t gap, uint8_t count)
{
    pulse_count = 0;
    for (uint8_t i = 0; i < pairs; i++) {
        emit(true, 300);
        emit(false, 3700);
    }
    emit(true, 300);
    emit(false, gap);
    volvo_bits(frame, count);
    emit(true, 300);
    emit(false, 15900);
    volvo_bits(frame, count);
    emit(true, 300);
    emit(false, 100000);
}

static uint8_t feed_volvo(SubGhzVolvoS40Decoder *decoder,
                          SubGhzVolvoS40Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzVolvoS40Signal signal;
        if (subghz_volvo_s40_feed(decoder, pulses[i].level,
                                  pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_volvo_s40_reference_and_rule(void)
{
    const uint8_t plain[6] = {0x0A, 0x8E, 0xCB, 0xB8, 0x20, 0x8D};
    TEST_ASSERT_EQUAL_HEX64(0x2D376746E42A3386ULL, volvo_mask(236, plain));
    TEST_ASSERT_EQUAL_HEX64(0xCD66CB532065E1EBULL, volvo_mask(235, plain));
    TEST_ASSERT_EQUAL_HEX64(0x4D570726844A53E6ULL, volvo_mask(234, plain));
    TEST_ASSERT_EQUAL_HEX64(0x8D64C9512267E3E9ULL, volvo_mask(233, plain));
    TEST_ASSERT_EQUAL_HEX64(0x0D174766C40A13A6ULL, volvo_mask(232, plain));
    SubGhzVolvoS40Signal signal;
    const uint64_t frames[] = {0x2D376746E42A3386ULL, 0xCD66CB532065E1EBULL};
    for (uint8_t i = 0; i < 2u; i++) {
        TEST_ASSERT_TRUE(subghz_volvo_s40_read_frame(frames[i], &signal));
        TEST_ASSERT_EQUAL_HEX32(0x0A8ECBB8, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(236u - i, signal.counter);
        TEST_ASSERT_EQUAL_HEX16(0x208D, signal.extra);
        SubGhzVolvoS40Decoder decoder;
        subghz_volvo_s40_init(&decoder);
        volvo_press(frames[i], 24, 15900, 64);
        TEST_ASSERT_EQUAL_UINT8(1, feed_volvo(&decoder, &signal));
        TEST_ASSERT_EQUAL_HEX64(frames[i], signal.data);
    }
}

static void test_volvo_s40_gates(void)
{
    SubGhzVolvoS40Decoder decoder;
    SubGhzVolvoS40Signal signal;
    const uint8_t damaged[] = {0, 9, 31, 55, 56, 63};
    for (uint8_t i = 0; i < 6u; i++) {
        subghz_volvo_s40_init(&decoder);
        volvo_press(0x2D376746E42A3386ULL ^ (1ULL << damaged[i]), 24, 15900, 64);
        TEST_ASSERT_EQUAL_UINT8(0, feed_volvo(&decoder, &signal));
    }
    subghz_volvo_s40_init(&decoder);
    volvo_press(0x2D376746E42A3386ULL, 16, 15900, 64);
    TEST_ASSERT_EQUAL_UINT8(1, feed_volvo(&decoder, &signal));
    subghz_volvo_s40_init(&decoder);
    volvo_press(0x2D376746E42A3386ULL, 15, 15900, 64);
    TEST_ASSERT_EQUAL_UINT8(0, feed_volvo(&decoder, &signal));
    subghz_volvo_s40_init(&decoder);
    volvo_press(0x2D376746E42A3386ULL, 24, 11000, 64);
    TEST_ASSERT_EQUAL_UINT8(0, feed_volvo(&decoder, &signal));
    subghz_volvo_s40_init(&decoder);
    volvo_press(0x2D376746E42A3386ULL >> 1, 24, 15900, 63);
    TEST_ASSERT_EQUAL_UINT8(0, feed_volvo(&decoder, &signal));
    const uint8_t zero_id[6] = {0, 0, 0, 0, 0x20, 0x8D};
    TEST_ASSERT_FALSE(subghz_volvo_s40_read_frame(volvo_mask(7, zero_id), &signal));
}

static void test_volvo_s40_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Volvo S40");
    params.bit_count = 64u;
    params.key_value = 0x2D376746E42A3386ULL;
    TEST_ASSERT_EQUAL_UINT32(155u, subghz_volvo_s40_required_pairs(&params, 1u));
    SubGhzRawPair out[155];
    TEST_ASSERT_EQUAL_UINT32(155u,
        subghz_volvo_s40_encode(&params, out, 155u, 1u));
    SubGhzVolvoS40Decoder decoder;
    subghz_volvo_s40_init(&decoder);
    SubGhzVolvoS40Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < 155u; i++) {
        if (subghz_volvo_s40_feed(&decoder, true, out[i].high_us, &signal))
            found++;
        if (subghz_volvo_s40_feed(&decoder, false, out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x0A8ECBB8, signal.serial);
    TEST_ASSERT_EQUAL_HEX16(0x208D, signal.extra);
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_volvo_s40_encode(&params, out, 154u, 1u));
    params.key_value ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_volvo_s40_required_pairs(&params, 1u));
}

static void lexus_test_frame(uint8_t frame[256], uint8_t button,
                             uint64_t high, uint64_t low, uint32_t id)
{
    memset(frame, 0, 256);
    const uint64_t head = 0x00C480808880ULL;
    for (uint8_t i = 0; i < 48u; i++)
        frame[i] = (head >> (47u - i)) & 1u;
    for (uint16_t i = 8u; i < 256u; i += 8u)
        frame[i] = 1;
    for (uint8_t i = 0; i < 4u; i++)
        frame[49u + i] = (button >> (3u - i)) & 1u;
    uint8_t code_index = 0;
    for (uint16_t i = 53u; i < 199u; i++) {
        if ((i & 7u) == 0u)
            continue;
        frame[i] = code_index < 64u ? ((high >> (63u - code_index)) & 1u)
            : ((low >> (127u - code_index)) & 1u);
        code_index++;
    }
    const uint32_t framed_id = id | 0x80808080u;
    for (uint8_t i = 0; i < 32u; i++)
        frame[200u + i] = (framed_id >> (31u - i)) & 1u;
    const uint8_t pre_crc[4] = {1, 0, 1, 0};
    memcpy(frame + 232, pre_crc, 4);
    uint16_t crc = 0;
    for (uint16_t i = 10u; i < 236u; i++) {
        const bool high_bit = (crc & 0x8000u) != 0u;
        crc <<= 1;
        if (high_bit != frame[i])
            crc ^= 0x1021u;
    }
    uint8_t crc_index = 0;
    for (uint16_t i = 236u; i < 254u; i++) {
        if ((i & 7u) == 0u)
            continue;
        frame[i] = (crc >> (15u - crc_index)) & 1u;
        crc_index++;
    }
    frame[254] = 1;
    frame[255] = 1;
}

static void lexus_test_wire(const uint8_t frame[256], uint8_t copies)
{
    pulse_count = 0;
    emit(false, 20000);
    bool sent = false;
    for (uint8_t copy = 0; copy < copies; copy++) {
        for (uint16_t i = 0; i < 256u; i++) {
            sent ^= frame[i] != 0u;
            emit(sent, 348);
            emit(!sent, 348);
        }
    }
    emit(false, 20000);
}

static uint8_t feed_lexus(SubGhzLexusUxDecoder *decoder, bool invert, int skew,
                          SubGhzLexusUxSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        int32_t duration = pulses[i].duration;
        if (i > 0u && i + 1u < pulse_count)
            duration += pulses[i].level ? -skew : skew;
        SubGhzLexusUxSignal signal;
        if (subghz_lexus_ux_feed(decoder, pulses[i].level ^ invert,
                                 duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    if (found == 0u && subghz_lexus_ux_flush(decoder, last))
        found++;
    return found;
}

static void test_lexus_ux_reference_polarity_and_skew(void)
{
    uint8_t frame[256];
    lexus_test_frame(frame, 2, 0xBD58A18FC3D03C6FULL, 0x9DCE65C443419258ULL,
                     0xAFA69C8B);
    const int skews[] = {0, 120, -120};
    for (uint8_t i = 0; i < 3u; i++) {
        SubGhzLexusUxDecoder decoder;
        SubGhzLexusUxSignal signal;
        subghz_lexus_ux_init(&decoder);
        lexus_test_wire(frame, 4);
        TEST_ASSERT_EQUAL_UINT8(1, feed_lexus(&decoder, false, skews[i], &signal));
        TEST_ASSERT_EQUAL_HEX32(0xAFA69C8B, signal.serial);
        TEST_ASSERT_EQUAL_UINT8(2, signal.button);
        TEST_ASSERT_EQUAL_HEX64(0xBD58A18FC3D03C6FULL, signal.data);
        TEST_ASSERT_EQUAL_HEX64(0x9DCE65C443419258ULL, signal.extra);
    }
    SubGhzLexusUxDecoder decoder;
    SubGhzLexusUxSignal signal;
    subghz_lexus_ux_init(&decoder);
    lexus_test_wire(frame, 1);
    TEST_ASSERT_EQUAL_UINT8(1, feed_lexus(&decoder, true, 0, &signal));
    TEST_ASSERT_EQUAL_HEX64(0xBD58A18FC3D03C6FULL, signal.data);
}

static void test_lexus_ux_gate_damage(void)
{
    const uint8_t damaged[] = {3, 20, 64, 100, 205, 233, 240, 250, 254, 255};
    for (uint8_t i = 0; i < sizeof(damaged); i++) {
        uint8_t frame[256];
        lexus_test_frame(frame, 4, 0xBD58A18FC3D0014CULL, ~0x9DCE65C443419258ULL,
                         0xAFA69C8B);
        frame[damaged[i]] ^= 1u;
        SubGhzLexusUxDecoder decoder;
        SubGhzLexusUxSignal signal;
        subghz_lexus_ux_init(&decoder);
        lexus_test_wire(frame, 1);
        TEST_ASSERT_EQUAL_UINT8(0, feed_lexus(&decoder, false, 0, &signal));
    }
    uint8_t frame[256];
    lexus_test_frame(frame, 4, 0xBD58A18FC3D0014CULL, ~0x9DCE65C443419258ULL,
                     0xAFA69C8B);
    frame[0] ^= 1u;
    SubGhzLexusUxDecoder decoder;
    SubGhzLexusUxSignal signal;
    subghz_lexus_ux_init(&decoder);
    lexus_test_wire(frame, 1);
    TEST_ASSERT_EQUAL_UINT8(1, feed_lexus(&decoder, false, 0, &signal));
}

static void test_lexus_ux_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Lexus UX");
    params.bit_count = 256u;
    params.key_value = 0xBD58A18FC3D03C6FULL;
    params.key2 = 0x9DCE65C443419258ULL;
    params.key2_present = true;
    params.serial = 0xAFA69C8Bu;
    params.btn = 2u;
    const uint32_t required = subghz_lexus_ux_required_pairs(&params, 4u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(1100u, required);
    SubGhzRawPair out[1100];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_lexus_ux_encode(&params, out, 1100u, 4u));
    SubGhzLexusUxDecoder decoder;
    SubGhzLexusUxSignal signal;
    subghz_lexus_ux_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_lexus_ux_feed(&decoder, true,
                                                    out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_lexus_ux_feed(&decoder, false,
                                                   out[i].low_us, &signal))
            found++;
    }
    if (found == 0u && subghz_lexus_ux_flush(&decoder, &signal))
        found++;
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_HEX32(params.serial, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(params.btn, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_lexus_ux_encode(&params, out, required - 1u, 4u));
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_lexus_ux_required_pairs(&params, 4u));
}

static void psa_two_test_wire(uint32_t extra, uint64_t code, uint8_t bits,
                              uint32_t end)
{
    pulse_count = 0;
    emit(true, 78000);
    emit(false, 6900);
    emit(true, 207);
    for (uint8_t i = 0; i < bits; i++) {
        const bool bit = i < 12u ? ((extra >> (11u - i)) & 1u) != 0u
                                 : ((code >> (75u - i)) & 1u) != 0u;
        emit(bit, 207);
        emit(!bit, 207);
    }
    emit(true, end);
    emit(false, 100000);
}

static uint8_t feed_psa_two_pulses(SubGhzPsaTwoButtonDecoder *decoder, int skew,
                                   SubGhzPsaTwoButtonSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        uint32_t duration = pulses[i].duration;
        if (skew && i > 0u && i + 2u < pulse_count)
            duration += pulses[i].level ? (uint32_t)-skew : (uint32_t)skew;
        SubGhzPsaTwoButtonSignal signal;
        if (subghz_psa_two_button_feed(decoder, pulses[i].level, duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static uint8_t feed_psa_two_pairs(SubGhzPsaTwoButtonDecoder *decoder,
                                  const SubGhzRawPair *out, uint32_t count,
                                  SubGhzPsaTwoButtonSignal *last)
{
    uint8_t found = 0;
    for (uint32_t i = 0; i < count; i++) {
        SubGhzPsaTwoButtonSignal signal;
        if (subghz_psa_two_button_feed(decoder, true, out[i].high_us, &signal)) {
            *last = signal;
            found++;
        }
        if (subghz_psa_two_button_feed(decoder, false, out[i].low_us, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_psa_two_button_reference_and_replay(void)
{
    const uint64_t code = 0xB328FDAEA2033C71ULL;
    SubGhzPsaTwoButtonDecoder decoder;
    SubGhzPsaTwoButtonSignal signal;
    subghz_psa_two_button_init(&decoder);
    psa_two_test_wire(0xCEC, code, 76, 2500);
    TEST_ASSERT_EQUAL_UINT8(1, feed_psa_two_pulses(&decoder, 70, &signal));
    TEST_ASSERT_EQUAL_HEX64(code, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xCEC, signal.extra);
    TEST_ASSERT_EQUAL_UINT8(0x0C, signal.button);
    TEST_ASSERT_TRUE(signal.verified);
    TEST_ASSERT_EQUAL_HEX16(0xB316, signal.counter);

    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "PSA 2-Button");
    params.bit_count = 76;
    params.key_value = code;
    params.key2 = 0xCEC;
    params.key2_present = true;
    TEST_ASSERT_EQUAL_UINT8(2, subghz_capture_key2_len(PSA_TWO_BUTTON, 0));
    const uint32_t required = subghz_psa_two_button_required_pairs(&params, 1);
    TEST_ASSERT_TRUE(required > 0u && required < 1000u);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_psa_two_button_encode(&params, out, required, 1));
    subghz_psa_two_button_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(3, feed_psa_two_pairs(&decoder, out, required, &signal));
    TEST_ASSERT_EQUAL_HEX16(0xB317, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(0x0C, signal.button);
    free(out);
}

static void test_psa_two_button_raw_replay_and_gates(void)
{
    const uint64_t code = 0xB328FDAEA2033C70ULL;
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "PSA 2-Button");
    params.bit_count = 76;
    params.key_value = code;
    params.key2 = 0xCE3;
    params.key2_present = true;
    const uint32_t required = subghz_psa_two_button_required_pairs(&params, 1);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_psa_two_button_encode(&params, out, required, 1));
    SubGhzPsaTwoButtonDecoder decoder;
    SubGhzPsaTwoButtonSignal signal;
    subghz_psa_two_button_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(3, feed_psa_two_pairs(&decoder, out, required, &signal));
    TEST_ASSERT_EQUAL_HEX64(code, signal.data);
    TEST_ASSERT_EQUAL_UINT8(3, signal.button);
    free(out);
    subghz_psa_two_button_init(&decoder);
    psa_two_test_wire(0xCEC, 0xB328FDAEA2033C71ULL, 76, 1500);
    TEST_ASSERT_EQUAL_UINT8(0, feed_psa_two_pulses(&decoder, 0, &signal));
    subghz_psa_two_button_init(&decoder);
    psa_two_test_wire(0xCEC, 0xB328FDAEA2033C71ULL, 75, 2500);
    TEST_ASSERT_EQUAL_UINT8(0, feed_psa_two_pulses(&decoder, 0, &signal));
}

static void vw1_test_wire(uint64_t frame, uint8_t copies)
{
    pulse_count = 0;
    for (uint8_t copy = 0; copy < copies; copy++) {
        emit(true, 1500);
        emit(false, 1500);
        for (uint8_t i = 0; i < 60u; i++) {
            const bool one = ((frame >> i) & 1u) != 0u;
            emit(true, one ? 1000 : 500);
            emit(false, one ? 500 : 1000);
        }
        emit(true, 1000);
        emit(false, copy + 1u == copies ? 100000u : 10000u);
    }
}

static uint8_t feed_vw1_pulses(SubGhzVw1Decoder *decoder, bool skew,
                               SubGhzVw1Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        uint32_t duration = pulses[i].duration;
        if (skew)
            duration += pulses[i].level ? (uint32_t)-60 : 60u;
        SubGhzVw1Signal signal;
        if (subghz_vw1_feed(decoder, pulses[i].level, duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_vw1_reference_and_next_state(void)
{
    SubGhzVw1Decoder decoder;
    SubGhzVw1Signal signal;
    subghz_vw1_init(&decoder);
    vw1_test_wire(0x025AE2FE837CEF6CULL, 3);
    TEST_ASSERT_EQUAL_UINT8(3, feed_vw1_pulses(&decoder, true, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x2AA93AC5, signal.serial);
    TEST_ASSERT_EQUAL_HEX32(0x5AE2FE, signal.state);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    bool valid;
    const uint64_t next = subghz_vw1_next_key(signal.data, 1, &valid);
    TEST_ASSERT_TRUE(valid);
    subghz_vw1_init(&decoder);
    vw1_test_wire(next, 3);
    TEST_ASSERT_EQUAL_UINT8(3, feed_vw1_pulses(&decoder, false, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x7AE29F, signal.state);
    TEST_ASSERT_EQUAL_HEX32(0x2AA93AC5, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    (void)subghz_vw1_next_key(signal.data & ~(0xFFFFFFULL << 32), 1, &valid);
    TEST_ASSERT_FALSE(valid);
    (void)subghz_vw1_next_key((signal.data & 0x00FFFFFFFFFFFFFFULL) |
                              (3ULL << 56), 1, &valid);
    TEST_ASSERT_FALSE(valid);
}

static void test_vw1_custom_tx_rx(void)
{
    const uint8_t commands[] = {1, 2, 4};
    for (uint8_t i = 0; i < 3u; i++) {
        SubGhzKeyParams params = {0};
        strcpy(params.protocol, "VW-1");
        params.bit_count = 60;
        params.key_value = 0x025AE2FE837CEF6CULL;
        params.btn = commands[i];
        TEST_ASSERT_EQUAL_UINT32(186, subghz_vw1_required_pairs(&params, 1));
        SubGhzRawPair out[186];
        TEST_ASSERT_EQUAL_UINT32(186, subghz_vw1_encode(&params, out, 186, 1));
        SubGhzVw1Decoder decoder;
        SubGhzVw1Signal signal;
        subghz_vw1_init(&decoder);
        uint8_t found = 0;
        for (uint16_t j = 0; j < 186u; j++) {
            if (subghz_vw1_feed(&decoder, true, out[j].high_us, &signal))
                found++;
            if (subghz_vw1_feed(&decoder, false, out[j].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(3, found);
        TEST_ASSERT_EQUAL_HEX32(0x7AE29F, signal.state);
        TEST_ASSERT_EQUAL_UINT8(commands[i] == 2u ? 1u : 2u, signal.button);
    }
}

static void ldv_test_frame(uint8_t raw[16], uint32_t serial, uint8_t button,
                           uint8_t button_copy, uint16_t counter, uint64_t hop,
                           uint8_t separator)
{
    raw[0] = serial >> 24;
    raw[1] = serial >> 16;
    raw[2] = serial >> 8;
    raw[3] = serial;
    raw[4] = 0x5A;
    raw[5] = 0xC3;
    raw[6] = 0x80u | (button << 3) | 7u;
    raw[7] = separator;
    raw[8] = 0xFF;
    const uint16_t field = (counter << 5) | (button_copy << 3);
    raw[9] = field >> 8;
    raw[10] = field;
    for (uint8_t i = 0; i < 5u; i++)
        raw[11u + i] = hop >> (32u - 8u * i);
}

static void ldv_test_wire(const uint8_t raw[16], uint16_t te, uint8_t bytes,
                          uint16_t preamble)
{
    pulse_count = 0;
    emit(true, te);
    for (uint16_t i = 0; i < preamble; i++)
        manchester_bit(true, te);
    manchester_bit(false, te);
    for (uint8_t i = 0; i < bytes; i++) {
        for (int8_t bit = 7; bit >= 0; bit--)
            manchester_bit(((raw[i] >> bit) & 1u) != 0u, te);
    }
    emit(false, 5000);
}

static uint8_t feed_ldv(SubGhzLdvV0Decoder *decoder, SubGhzLdvV0Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzLdvV0Signal signal;
        if (subghz_ldv_v0_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_ldv_v0_reference_and_timing(void)
{
    uint8_t raw[16];
    ldv_test_frame(raw, 0x01020304, 2, 2, 0x155, 0x123456789A, 0xFF);
    SubGhzLdvV0Decoder decoder;
    SubGhzLdvV0Signal signal;
    subghz_ldv_v0_init(&decoder);
    ldv_test_wire(raw, 250, 16, 60);
    TEST_ASSERT_EQUAL_UINT8(1, feed_ldv(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(0x01020304, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x155, signal.counter);
    TEST_ASSERT_EQUAL_HEX32(0x123456789A, signal.extra & 0xFFFFFFFFFFULL);
    ldv_test_frame(raw, 0x01020304, 1, 1, 0x7FF, 1, 0xFF);
    subghz_ldv_v0_init(&decoder);
    ldv_test_wire(raw, 300, 16, 60);
    TEST_ASSERT_EQUAL_UINT8(1, feed_ldv(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x7FF, signal.counter);
    subghz_ldv_v0_init(&decoder);
    ldv_test_wire(raw, 330, 16, 60);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ldv(&decoder, &signal));
}

static void test_ldv_v0_rejections(void)
{
    uint8_t raw[16];
    SubGhzLdvV0Decoder decoder;
    SubGhzLdvV0Signal signal;
    ldv_test_frame(raw, 0x01020304, 2, 2, 0x155, 1, 0xFE);
    subghz_ldv_v0_init(&decoder);
    ldv_test_wire(raw, 250, 16, 60);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ldv(&decoder, &signal));
    ldv_test_frame(raw, 0x01020304, 2, 1, 0x155, 1, 0xFF);
    subghz_ldv_v0_init(&decoder);
    ldv_test_wire(raw, 250, 16, 60);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ldv(&decoder, &signal));
    subghz_ldv_v0_init(&decoder);
    ldv_test_wire(raw, 250, 16, 40);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ldv(&decoder, &signal));
    subghz_ldv_v0_init(&decoder);
    ldv_test_wire(raw, 250, 15, 60);
    TEST_ASSERT_EQUAL_UINT8(0, feed_ldv(&decoder, &signal));
}

static void test_ldv_v0_exact_tx_rx(void)
{
    uint8_t raw[16];
    ldv_test_frame(raw, 0x01020304, 2, 2, 0x155, 0x123456789A, 0xFF);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "LDV V0");
    params.bit_count = 128u;
    for (uint8_t i = 0; i < 8u; i++) {
        params.key_value = (params.key_value << 8) | raw[i];
        params.key2 = (params.key2 << 8) | raw[8u + i];
    }
    params.key2_present = true;
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(LDV_V0, 0x01020304));
    const uint32_t required = subghz_ldv_v0_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_ldv_v0_encode(&params, out, 512u, 1u));
    ldv_test_wire(raw, 250, 16, 60);
    const uint16_t reference_count = pulse_count;
    TestPulse reference[512];
    memcpy(reference, pulses, sizeof(reference));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us) emit(true, out[i].high_us);
        if (out[i].low_us) emit(false, out[i].low_us);
    }
    const uint16_t common = reference_count < pulse_count ? reference_count : pulse_count;
    for (uint16_t i = 0; i < common; i++) {
        TEST_ASSERT_EQUAL_UINT8(reference[i].level, pulses[i].level);
        TEST_ASSERT_EQUAL_UINT32(reference[i].duration, pulses[i].duration);
    }
    TEST_ASSERT_EQUAL_UINT16(reference_count, pulse_count);
    SubGhzLdvV0Decoder decoder;
    subghz_ldv_v0_init(&decoder);
    SubGhzLdvV0Signal signal;
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        if (subghz_ldv_v0_feed(&decoder, pulses[i].level, pulses[i].duration, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.extra);
    TEST_ASSERT_EQUAL_HEX32(0x01020304, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(2u, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x155, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_ldv_v0_encode(&params, out, required - 1u, 1u));
    params.key2 ^= 1ULL << 56;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_ldv_v0_required_pairs(&params, 1u));
}

static void lexus_v0_raw_push(bool level, uint32_t duration)
{
    if (pulse_count > 0u && pulses[pulse_count - 1u].level == level) {
        pulses[pulse_count - 1u].duration += duration;
        return;
    }
    TEST_ASSERT_LESS_THAN_UINT16(MAX_PULSES, pulse_count);
    pulses[pulse_count].level = level;
    pulses[pulse_count++].duration = duration;
}

static void lexus_v0_test_wire(uint32_t serial, uint16_t bits_wanted,
                               uint16_t preamble)
{
    static const uint8_t roll[20] = {
        0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x07, 0x18, 0x29, 0x3A,
        0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90, 0x01, 0x12, 0x23, 0x34,
    };
    uint8_t bits[224];
    uint16_t count = 0;
    const uint32_t header = 0x80000001u;
    for (int8_t i = 31; i >= 0; i--)
        bits[count++] = (header >> i) & 1u;
    for (uint8_t i = 0; i < 20u; i++) {
        for (int8_t j = 7; j >= 0; j--)
            bits[count++] = (roll[i] >> j) & 1u;
    }
    for (int8_t i = 31; i >= 0; i--)
        bits[count++] = (serial >> i) & 1u;
    pulse_count = 0;
    bool level = true;
    for (uint16_t i = 0; i < preamble; i++) {
        lexus_v0_raw_push(level, 350);
        level = !level;
    }
    level = !level;
    if (bits_wanted > 0u && level == (bits[0] != 0u)) {
        lexus_v0_raw_push(!level, 350);
        level = !level;
    }
    for (uint16_t i = 0; i < bits_wanted; i++) {
        const bool bit = bits[i] != 0u;
        if (bit != level) {
            lexus_v0_raw_push(bit, 700);
            level = bit;
        } else {
            lexus_v0_raw_push(!bit, 350);
            lexus_v0_raw_push(bit, 350);
        }
    }
    lexus_v0_raw_push(!level, 2000);
}

static uint8_t feed_lexus_v0(SubGhzLexusV0Decoder *decoder,
                             SubGhzLexusV0Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzLexusV0Signal signal;
        if (subghz_lexus_v0_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_lexus_v0_reference_and_complement(void)
{
    const uint32_t serial = 0x13579BDF;
    SubGhzLexusV0Decoder decoder;
    SubGhzLexusV0Signal signal;
    subghz_lexus_v0_init(&decoder);
    lexus_v0_test_wire(serial, 224, 40);
    TEST_ASSERT_EQUAL_UINT8(1, feed_lexus_v0(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(serial, signal.serial);
    TEST_ASSERT_EQUAL_HEX64(0xA1B2C3D4E5F60718ULL, signal.data);
    TEST_ASSERT_FALSE(signal.complement);
    subghz_lexus_v0_reset(&decoder);
    lexus_v0_test_wire(~serial, 224, 40);
    TEST_ASSERT_EQUAL_UINT8(1, feed_lexus_v0(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX32(~serial, signal.serial);
    TEST_ASSERT_TRUE(signal.complement);
}

static void test_lexus_v0_rejections(void)
{
    SubGhzLexusV0Decoder decoder;
    SubGhzLexusV0Signal signal;
    const uint32_t serials[] = {0, UINT32_MAX};
    for (uint8_t i = 0; i < 2u; i++) {
        subghz_lexus_v0_init(&decoder);
        lexus_v0_test_wire(serials[i], 224, 40);
        TEST_ASSERT_EQUAL_UINT8(0, feed_lexus_v0(&decoder, &signal));
    }
    subghz_lexus_v0_init(&decoder);
    lexus_v0_test_wire(0x13579BDF, 223, 40);
    TEST_ASSERT_EQUAL_UINT8(0, feed_lexus_v0(&decoder, &signal));
    subghz_lexus_v0_init(&decoder);
    lexus_v0_test_wire(0x13579BDF, 224, 12);
    TEST_ASSERT_EQUAL_UINT8(0, feed_lexus_v0(&decoder, &signal));
}

static void test_lexus_v0_exact_tx_rx(void)
{
    static const uint8_t roll[20] = {
        0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6, 0x07, 0x18, 0x29, 0x3A,
        0x4B, 0x5C, 0x6D, 0x7E, 0x8F, 0x90, 0x01, 0x12, 0x23, 0x34,
    };
    uint8_t raw[28] = {0x80, 0x00, 0x00, 0x01};
    memcpy(raw + 4, roll, sizeof(roll));
    const uint32_t serial = 0x13579BDFu;
    raw[24] = serial >> 24;
    raw[25] = serial >> 16;
    raw[26] = serial >> 8;
    raw[27] = serial;
    SubGhzKeyExtension extension = {.raw = raw, .raw_len = sizeof(raw)};
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Lexus V0");
    params.bit_count = 224u;
    params.key_value = 0xA1B2C3D4E5F60718ULL;
    params.extension = &extension;
    const uint32_t required = subghz_lexus_v0_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(400u, required);
    SubGhzRawPair out[400];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_lexus_v0_encode(&params, out, 400u, 1u));
    SubGhzLexusV0Decoder decoder;
    SubGhzLexusV0Signal signal;
    subghz_lexus_v0_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_lexus_v0_feed(&decoder, true,
                                                    out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_lexus_v0_feed(&decoder, false,
                                                   out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(serial, signal.serial);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, signal.raw, sizeof(raw));
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_lexus_v0_encode(&params, out, required - 1u, 1u));
    params.extension = NULL;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_lexus_v0_required_pairs(&params, 1u));
}

static uint16_t mazda_v1_test_frame(uint8_t *bits, uint8_t button)
{
    uint16_t count = 0;
    for (int8_t i = 7; i >= 0; i--)
        bits[count++] = (0xECu >> i) & 1u;
    for (int8_t i = 7; i >= 0; i--)
        bits[count++] = (button >> i) & 1u;
    const uint64_t body = 0x00580ABCDEF12345ULL;
    for (int8_t i = 54; i >= 0; i--)
        bits[count++] = (body >> i) & 1u;
    bits[70] = 1;
    return count;
}

static void mazda_v1_test_emit(bool level, uint32_t duration)
{
    TEST_ASSERT_LESS_THAN_UINT16(MAX_PULSES, pulse_count);
    pulses[pulse_count].level = level;
    pulses[pulse_count++].duration = duration;
}

static void mazda_v1_test_wire(const uint8_t *bits, uint16_t count,
                               uint8_t copies, bool invert)
{
    pulse_count = 0;
    bool level = true;
    for (uint8_t i = 0; i < 12u; i++) {
        mazda_v1_test_emit(level, 505);
        level = !level;
    }
    level = !level;
    for (uint8_t copy = 0; copy < copies; copy++) {
        for (uint16_t i = 0; i < count; i++) {
            const bool bit = (bits[i] ^ invert) != 0u;
            if (bit != level) {
                mazda_v1_test_emit(bit, 1010);
                level = bit;
            } else {
                mazda_v1_test_emit(!bit, 505);
                mazda_v1_test_emit(bit, 505);
            }
        }
    }
    mazda_v1_test_emit(!level, 4000);
}

static uint8_t feed_mazda_v1(SubGhzMazdaV1Decoder *decoder, bool reset_on_hit,
                             SubGhzMazdaV1Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMazdaV1Signal signal;
        if (subghz_mazda_v1_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
            if (reset_on_hit)
                subghz_mazda_v1_init(decoder);
        }
    }
    return found;
}

static void test_mazda_v1_oracle_and_delegation(void)
{
    uint8_t bits[71];
    mazda_v1_test_frame(bits, 0x26);
    SubGhzMazdaV1Decoder decoder;
    SubGhzMazdaV1Signal signal;
    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_wire(bits, 71, 2, false);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mazda_v1(&decoder, false, &signal));
    TEST_ASSERT_EQUAL_HEX64(0xEC26B01579BDE246ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(44, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x26, signal.button);
    TEST_ASSERT_EQUAL_UINT8(24, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(71, signal.bit_count);
    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_wire(bits, 71, 2, true);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mazda_v1(&decoder, false, &signal));
    TEST_ASSERT_EQUAL_HEX64(0xEC26B01579BDE246ULL, signal.data);
    mazda_v1_test_frame(bits, 0x0A);
    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_wire(bits, 71, 1, false);
    TEST_ASSERT_EQUAL_UINT8(1, feed_mazda_v1(&decoder, false, &signal));
    TEST_ASSERT_TRUE(signal.mazda_v2);
    TEST_ASSERT_EQUAL_UINT8(63, signal.bit_count);
    TEST_ASSERT_EQUAL_HEX32(0, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(0x0A, signal.button);
}

static void test_mazda_v1_replay_and_rejections(void)
{
    uint8_t bits[71];
    mazda_v1_test_frame(bits, 0x26);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Mazda V1");
    params.bit_count = 71;
    params.key_value = 0xEC26B01579BDE246ULL;
    params.key2 = bits[64] << 6;
    for (uint8_t i = 65; i < 71u; i++)
        params.key2 |= bits[i] << (70u - i);
    params.key2_present = true;
    const uint32_t required = subghz_mazda_v1_required_pairs(&params, 1);
    TEST_ASSERT_TRUE(required > 0u && required < 1600u);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_mazda_v1_encode(&params, out, required, 1));
    SubGhzMazdaV1Decoder decoder;
    SubGhzMazdaV1Signal signal;
    subghz_mazda_v1_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        bool hit = subghz_mazda_v1_feed(&decoder, true, out[i].high_us, &signal);
        if (subghz_mazda_v1_feed(&decoder, false, out[i].low_us, &signal))
            hit = true;
        if (hit) {
            found++;
            subghz_mazda_v1_init(&decoder);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(3, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_UINT8(params.key2, signal.tail);
    params.bit_count = 63;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mazda_v1_required_pairs(&params, 1));
    params.bit_count = 71;
    params.key_value ^= 1ULL << 60;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mazda_v1_required_pairs(&params, 1));
    params.key_value ^= 1ULL << 60;
    params.key2 = 0x80;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mazda_v1_required_pairs(&params, 1));
    params.key2 = 0x45;
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mazda_v1_required_pairs(&params, 1));
    params.key2_present = true;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_mazda_v1_encode(&params, out, required - 1u, 1));
    free(out);

    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_frame(bits, 0x04);
    mazda_v1_test_wire(bits, 71, 1, false);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v1(&decoder, false, &signal));
    mazda_v1_test_frame(bits, 0x0A);
    bits[6] ^= 1u;
    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_wire(bits, 71, 1, false);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v1(&decoder, false, &signal));
    mazda_v1_test_frame(bits, 0x0A);
    bits[70] = 0;
    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_wire(bits, 71, 1, false);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v1(&decoder, false, &signal));
    mazda_v1_test_frame(bits, 0x0A);
    bits[18] = 1;
    bits[19] = 0;
    bits[20] = 0;
    bits[21] = 0;
    bits[37] = 1;
    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_wire(bits, 71, 1, false);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v1(&decoder, false, &signal));
    mazda_v1_test_frame(bits, 0x0A);
    subghz_mazda_v1_init(&decoder);
    mazda_v1_test_wire(bits, 70, 1, false);
    TEST_ASSERT_EQUAL_UINT8(0, feed_mazda_v1(&decoder, false, &signal));
}

static void bmw_fzv_test_copy(uint64_t frame)
{
    for (uint8_t i = 0; i < 80u; i++) {
        const bool bit = i < 16u ? (i & 1u) != 0u :
            ((frame >> (63u - (i - 16u))) & 1u) != 0u;
        emit(!bit, 500);
        emit(bit, 500);
    }
    emit(!pulses[pulse_count - 1u].level, 2470);
}

static void bmw_fzv_test_burst(uint64_t frame, uint8_t copies)
{
    pulse_count = 0;
    for (uint8_t i = 0; i < copies; i++)
        bmw_fzv_test_copy(frame);
}

static uint8_t feed_bmw_fzv(SubGhzBmwFzvDecoder *decoder,
                            SubGhzBmwFzvSignal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwFzvSignal signal;
        if (subghz_bmw_fzv_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_bmw_fzv_confirmation_and_fields(void)
{
    const uint64_t real = 0x30341026DDF240AFULL;
    SubGhzBmwFzvDecoder decoder;
    SubGhzBmwFzvSignal signal;
    subghz_bmw_fzv_init(&decoder);
    bmw_fzv_test_burst(real, 4);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_fzv(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(real, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x40, signal.serial);
    bmw_fzv_test_burst(real, 1);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_fzv(&decoder, &signal));

    subghz_bmw_fzv_init(&decoder);
    bmw_fzv_test_burst(real, 1);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_fzv(&decoder, &signal));
}

static void test_bmw_fzv_rejections_and_new_press(void)
{
    const uint64_t real = 0x30341026DDF240AFULL;
    const uint64_t second = 0x309956573180406DULL;
    SubGhzBmwFzvDecoder decoder;
    SubGhzBmwFzvSignal signal;
    subghz_bmw_fzv_init(&decoder);
    bmw_fzv_test_burst(0x31341026DDF240AFULL, 4);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_fzv(&decoder, &signal));
    bmw_fzv_test_burst(real, 3);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_fzv(&decoder, &signal));
    bmw_fzv_test_burst(second, 3);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_fzv(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(second, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x40, signal.serial);
}

static void test_bmw_fzv_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "BMW FZV");
    params.bit_count = 64u;
    params.key_value = 0x30341026DDF240AFULL;
    const uint32_t required = subghz_bmw_fzv_required_pairs(&params, 4u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_bmw_fzv_encode(&params, out, 512u, 4u));
    SubGhzBmwFzvDecoder decoder;
    SubGhzBmwFzvSignal signal;
    subghz_bmw_fzv_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_bmw_fzv_feed(&decoder, true,
                                                   out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_bmw_fzv_feed(&decoder, false,
                                                  out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x40u, signal.serial);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_bmw_fzv_encode(&params, out, required - 1u, 4u));
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_bmw_fzv_required_pairs(&params, 1u));
    params.key_value ^= 1ULL << 56;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_bmw_fzv_required_pairs(&params, 4u));
}

static uint64_t nissan_v0_test_payload(void)
{
    return 0xC6ABCDEF01230955ULL;
}

static void nissan_v0_test_wire(uint64_t payload, uint8_t bit_count)
{
    pulse_count = 0;
    for (uint8_t i = 0; i < 24u + bit_count; i++) {
        const bool bit = i < 24u ? (i & 1u) != 0u :
            ((payload >> (63u - (i - 24u))) & 1u) != 0u;
        emit(!bit, 500);
        emit(bit, 500);
    }
    emit(!pulses[pulse_count - 1u].level, 6000);
}

static uint8_t feed_nissan_v0(SubGhzNissanV0Decoder *decoder,
                              SubGhzNissanV0Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzNissanV0Signal signal;
        if (subghz_nissan_v0_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_nissan_v0_reference_and_dedup(void)
{
    const uint64_t payload = nissan_v0_test_payload();
    SubGhzNissanV0Decoder decoder;
    SubGhzNissanV0Signal signal;
    subghz_nissan_v0_init(&decoder);
    nissan_v0_test_wire(payload, 64);
    TEST_ASSERT_EQUAL_UINT8(1, feed_nissan_v0(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(payload, signal.data);
    nissan_v0_test_wire(payload, 64);
    TEST_ASSERT_EQUAL_UINT8(0, feed_nissan_v0(&decoder, &signal));
}

static void test_nissan_v0_rejections(void)
{
    const uint64_t payload = nissan_v0_test_payload();
    SubGhzNissanV0Decoder decoder;
    SubGhzNissanV0Signal signal;
    subghz_nissan_v0_init(&decoder);
    nissan_v0_test_wire(payload ^ (1ULL << 60), 64);
    TEST_ASSERT_EQUAL_UINT8(0, feed_nissan_v0(&decoder, &signal));
    nissan_v0_test_wire(payload ^ (1ULL << 11), 64);
    TEST_ASSERT_EQUAL_UINT8(0, feed_nissan_v0(&decoder, &signal));
    nissan_v0_test_wire(payload, 63);
    TEST_ASSERT_EQUAL_UINT8(0, feed_nissan_v0(&decoder, &signal));
}

static void test_nissan_v0_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Nissan V0");
    params.bit_count = 64u;
    params.key_value = nissan_v0_test_payload();
    const uint32_t required = subghz_nissan_v0_required_pairs(&params, 3u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
    SubGhzRawPair out[512];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_nissan_v0_encode(&params, out, 512u, 3u));
    SubGhzNissanV0Decoder decoder;
    SubGhzNissanV0Signal signal;
    subghz_nissan_v0_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_nissan_v0_feed(&decoder, true,
                                                     out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_nissan_v0_feed(&decoder, false,
                                                    out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_nissan_v0_encode(&params, out, required - 1u, 3u));
    params.key_value ^= 1ULL << 60;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_nissan_v0_required_pairs(&params, 3u));
    params.key_value = nissan_v0_test_payload() ^ (1ULL << 11);
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_nissan_v0_required_pairs(&params, 3u));
}

static uint8_t toyota_test_bits(uint8_t *bits, uint32_t hop, uint32_t serial,
                                uint8_t button, uint8_t tail, uint8_t tail_len)
{
    uint8_t count = 0;
    for (int8_t i = 31; i >= 0; i--)
        bits[count++] = (hop >> i) & 1u;
    for (int8_t i = 27; i >= 0; i--)
        bits[count++] = (serial >> i) & 1u;
    for (int8_t i = 3; i >= 0; i--)
        bits[count++] = (button >> i) & 1u;
    for (int8_t i = tail_len - 1; i >= 0; i--)
        bits[count++] = (tail >> i) & 1u;
    return count;
}

static void toyota_c_data(const uint8_t *bits, uint8_t count, uint32_t end)
{
    for (uint8_t i = 0; i < count; i++) {
        emit(true, bits[i] ? 800 : 400);
        emit(false, i + 1u == count ? end : (bits[i] ? 450 : 850));
    }
}

static void toyota_c_frame(const uint8_t *bits, uint8_t count, uint8_t preamble,
                           uint32_t end)
{
    pulse_count = 0;
    emit(false, 10000);
    for (uint8_t i = 0; i < preamble; i++) {
        emit(true, 380);
        emit(false, 440);
    }
    emit(true, 380);
    emit(false, 1250);
    toyota_c_data(bits, count, end);
}

static void toyota_b_frame(const uint8_t *bits, uint8_t count, uint8_t preamble)
{
    pulse_count = 0;
    emit(false, 10000);
    for (uint8_t i = 0; i < preamble; i++) {
        emit(true, 200);
        emit(false, 390);
    }
    emit(true, 200);
    emit(false, 1940);
    for (uint8_t i = 0; i < count; i++)
        emit((i & 1u) == 0u, bits[i] ? 390 : 200);
    emit(!pulses[pulse_count - 1u].level, 10000);
}

static uint8_t feed_toyota_foxfw(SubGhzToyotaFoxfwDecoder *decoder,
                                 SubGhzToyotaFoxfwSignal *last, bool reset_on_hit)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzToyotaFoxfwSignal signal;
        if (subghz_toyota_foxfw_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
            if (reset_on_hit)
                subghz_toyota_foxfw_reset(decoder);
        }
    }
    return found;
}

static void test_toyota_foxfw_reference_variants(void)
{
    static const uint8_t c_buttons[] = {0x0B, 0x0E, 0x0D, 0x07};
    static const uint8_t b_buttons[] = {0x0A, 0x05, 0x0F, 0x04};
    uint8_t bits[69];
    SubGhzToyotaFoxfwDecoder decoder;
    SubGhzToyotaFoxfwSignal signal;
    for (uint8_t len = 66; len <= 68u; len++) {
        const uint8_t tail_len = len - 64u;
        const uint8_t tail = (1u << tail_len) - 1u;
        for (uint8_t i = 0; i < sizeof(c_buttons); i++) {
            TEST_ASSERT_EQUAL_UINT8(len, toyota_test_bits(bits, 0x1234ABCD,
                0x0A5C3E1, c_buttons[i], tail, tail_len));
            subghz_toyota_foxfw_init(&decoder);
            toyota_c_frame(bits, len, 8, 8000);
            TEST_ASSERT_EQUAL_UINT8(1, feed_toyota_foxfw(&decoder, &signal, true));
            TEST_ASSERT_EQUAL_HEX64(0x1234ABCD0A5C3E10ULL | c_buttons[i], signal.data);
            TEST_ASSERT_EQUAL_HEX32(0x0A5C3E1, signal.serial);
            TEST_ASSERT_EQUAL_UINT8(c_buttons[i], signal.button);
            TEST_ASSERT_EQUAL_UINT8(tail, signal.tail);
            TEST_ASSERT_EQUAL_UINT8(2, signal.variant);
        }
    }
    for (uint8_t i = 0; i < sizeof(b_buttons); i++) {
        TEST_ASSERT_EQUAL_UINT8(67, toyota_test_bits(bits, 0x5EED1234,
            0x0BEEF42, b_buttons[i], 3, 3));
        subghz_toyota_foxfw_init(&decoder);
        toyota_b_frame(bits, 67, 12);
        TEST_ASSERT_EQUAL_UINT8(1, feed_toyota_foxfw(&decoder, &signal, true));
        TEST_ASSERT_EQUAL_HEX64(0x5EED12340BEEF420ULL | b_buttons[i], signal.data);
        TEST_ASSERT_EQUAL_UINT8(3, signal.tail);
        TEST_ASSERT_EQUAL_UINT8(1, signal.variant);
    }
    TEST_ASSERT_EQUAL_UINT8(69, toyota_test_bits(bits, 0x1234ABCD,
        0x0A5C3E1, 0x0B, 0x16, 5));
    subghz_toyota_foxfw_init(&decoder);
    toyota_c_frame(bits, 69, 8, 8000);
    TEST_ASSERT_EQUAL_UINT8(1, feed_toyota_foxfw(&decoder, &signal, true));
    TEST_ASSERT_EQUAL_UINT8(68, signal.bit_count);
    TEST_ASSERT_EQUAL_UINT8(11, signal.tail);
}

static void test_toyota_foxfw_rejections(void)
{
    uint8_t bits[69];
    SubGhzToyotaFoxfwDecoder decoder;
    SubGhzToyotaFoxfwSignal signal;
    const uint32_t hops[] = {0x1234ABCD, 0x1234ABCD, 0xFFFFFFFF};
    const uint32_t serials[] = {0x0A5C3E1, 0, 0x0A5C3E1};
    const uint8_t buttons[] = {1, 0x0B, 0x0B};
    for (uint8_t i = 0; i < 3u; i++) {
        const uint8_t count = toyota_test_bits(bits, hops[i], serials[i], buttons[i], 11, 4);
        subghz_toyota_foxfw_init(&decoder);
        toyota_c_frame(bits, count, 8, 8000);
        TEST_ASSERT_EQUAL_UINT8(0, feed_toyota_foxfw(&decoder, &signal, false));
    }
    uint8_t count = toyota_test_bits(bits, 0x1234ABCD, 0x0A5C3E1, 0x0B, 1, 1);
    subghz_toyota_foxfw_init(&decoder);
    toyota_c_frame(bits, count, 8, 8000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_toyota_foxfw(&decoder, &signal, false));
    count = toyota_test_bits(bits, 0x1234ABCD, 0x0A5C3E1, 0x0B, 11, 4);
    subghz_toyota_foxfw_init(&decoder);
    toyota_c_frame(bits, count, 8, 8000);
    pulses[18].duration = 1600;
    TEST_ASSERT_EQUAL_UINT8(0, feed_toyota_foxfw(&decoder, &signal, false));
    subghz_toyota_foxfw_init(&decoder);
    toyota_c_frame(bits, count, 5, 8000);
    TEST_ASSERT_EQUAL_UINT8(0, feed_toyota_foxfw(&decoder, &signal, false));
    count = toyota_test_bits(bits, 0x5EED1234, 0x0BEEF42, 0x0B, 3, 3);
    subghz_toyota_foxfw_init(&decoder);
    toyota_b_frame(bits, count, 12);
    TEST_ASSERT_EQUAL_UINT8(0, feed_toyota_foxfw(&decoder, &signal, false));
    count = toyota_test_bits(bits, 0x5EED1234, 0x0BEEF42, 0x0A, 3, 2);
    subghz_toyota_foxfw_init(&decoder);
    toyota_b_frame(bits, count, 12);
    TEST_ASSERT_EQUAL_UINT8(0, feed_toyota_foxfw(&decoder, &signal, false));
}

static void test_toyota_foxfw_frame_restarts(void)
{
    uint8_t first[69];
    uint8_t second[69];
    uint8_t first_len = toyota_test_bits(first, 0x1234ABCD, 0x0A5C3E1, 0x0B, 11, 4);
    uint8_t second_len = toyota_test_bits(second, 0x1234ABCD, 0x0A5C3E1, 0x0E, 6, 4);
    SubGhzToyotaFoxfwDecoder decoder;
    SubGhzToyotaFoxfwSignal signal;
    subghz_toyota_foxfw_init(&decoder);
    toyota_c_frame(first, first_len, 8, 1250);
    toyota_c_data(second, second_len, 8000);
    TEST_ASSERT_EQUAL_UINT8(2, feed_toyota_foxfw(&decoder, &signal, true));
    TEST_ASSERT_EQUAL_HEX64(0x1234ABCD0A5C3E1EULL, signal.data);
    TEST_ASSERT_EQUAL_UINT8(6, signal.tail);

    first_len = toyota_test_bits(first, 0x1234ABCD, 0x0A5C3E1, 0x0D, 5, 3);
    second_len = toyota_test_bits(second, 0x1234ABCD, 0x0A5C3E1, 0x07, 5, 3);
    subghz_toyota_foxfw_init(&decoder);
    toyota_c_frame(first, first_len, 8, 450);
    emit(true, 1200);
    TestPulse first_pulses[400];
    const uint16_t first_count = pulse_count;
    memcpy(first_pulses, pulses, first_count * sizeof(first_pulses[0]));
    toyota_c_frame(second, second_len, 8, 8000);
    memmove(pulses + first_count, pulses, pulse_count * sizeof(pulses[0]));
    memcpy(pulses, first_pulses, first_count * sizeof(pulses[0]));
    pulse_count += first_count;
    TEST_ASSERT_EQUAL_UINT8(2, feed_toyota_foxfw(&decoder, &signal, true));
    TEST_ASSERT_EQUAL_HEX64(0x1234ABCD0A5C3E17ULL, signal.data);

    first_len = toyota_test_bits(first, 0x1234ABCD, 0x0A5C3E1, 0x07, 2, 2);
    second_len = toyota_test_bits(second, 0x1234ABCD, 0x0A5C3E1, 0x0B, 2, 2);
    subghz_toyota_foxfw_init(&decoder);
    toyota_c_frame(first, first_len, 8, 1020);
    for (uint8_t i = 0; i < 6u; i++) {
        emit(true, i == 0u ? 250 : 380);
        emit(false, 440);
    }
    emit(true, 380);
    emit(false, 1250);
    toyota_c_data(second, second_len, 8000);
    TEST_ASSERT_EQUAL_UINT8(2, feed_toyota_foxfw(&decoder, &signal, true));
    TEST_ASSERT_EQUAL_HEX64(0x1234ABCD0A5C3E1BULL, signal.data);
}

static void test_toyota_foxfw_exact_tx_rx(void)
{
    SubGhzKeyParams variants[2] = {0};
    strcpy(variants[0].protocol, "Toyota (FoxFW)");
    variants[0].bit_count = 67u;
    variants[0].key_value = 0x5EED12340BEEF42AULL;
    variants[0].key2 = 3u;
    variants[0].key2_present = true;
    strcpy(variants[1].protocol, "Toyota");
    variants[1].bit_count = 68u;
    variants[1].key_value = 0x1234ABCD0A5C3E1BULL;
    variants[1].key2 = 0x0Fu;
    variants[1].key2_present = true;
    for (uint8_t variant = 0; variant < 2u; variant++) {
        SubGhzKeyParams *params = &variants[variant];
        const uint32_t required = subghz_toyota_foxfw_required_pairs(params, 1u);
        TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(512u, required);
        SubGhzRawPair out[512];
        TEST_ASSERT_EQUAL_UINT32(required,
            subghz_toyota_foxfw_encode(params, out, 512u, 1u));
        if (variant == 0u) {
            uint8_t bits[67];
            toyota_test_bits(bits, 0x5EED1234, 0x0BEEF42, 0x0A, 3, 3);
            toyota_b_frame(bits, 67, 12);
            const uint16_t reference_count = pulse_count;
            TestPulse reference[256];
            memcpy(reference, pulses, sizeof(reference));
            pulse_count = 0;
            for (uint32_t i = 0; i < required; i++) {
                if (out[i].high_us) emit(true, out[i].high_us);
                if (out[i].low_us) emit(false, out[i].low_us);
            }
            const uint16_t common = reference_count < pulse_count
                ? reference_count : pulse_count;
            for (uint16_t i = 0; i < common; i++) {
                TEST_ASSERT_EQUAL_UINT8(reference[i].level, pulses[i].level);
                TEST_ASSERT_EQUAL_UINT32(reference[i].duration, pulses[i].duration);
            }
            TEST_ASSERT_EQUAL_UINT16(reference_count, pulse_count);
        }
        SubGhzToyotaFoxfwDecoder decoder;
        subghz_toyota_foxfw_init(&decoder);
        SubGhzToyotaFoxfwSignal signal;
        uint8_t found = 0;
        for (uint32_t i = 0; i < required; i++) {
            if (out[i].high_us && subghz_toyota_foxfw_feed(&decoder, true,
                                                            out[i].high_us, &signal))
                found++;
            if (out[i].low_us && subghz_toyota_foxfw_feed(&decoder, false,
                                                           out[i].low_us, &signal))
                found++;
        }
        TEST_ASSERT_EQUAL_UINT8(1u, found);
        TEST_ASSERT_EQUAL_HEX64(params->key_value, signal.data);
        TEST_ASSERT_EQUAL_HEX8(params->key2, signal.tail);
        TEST_ASSERT_EQUAL_UINT8(variant + 1u, signal.variant);
        TEST_ASSERT_EQUAL_UINT32(0u,
            subghz_toyota_foxfw_encode(params, out, required - 1u, 1u));
    }
    variants[0].key_value = 0x0A5C3E1ULL;
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_toyota_foxfw_required_pairs(&variants[0], 1u));
}

static void bmw_v2_test_bits(uint8_t *bits, uint64_t frame, uint8_t count)
{
    for (uint8_t i = 0; i < count; i++)
        bits[i] = (frame >> (count - 1u - i)) & 1u;
}

static void bmw_accumulator_test_frame(const uint8_t *bits, uint8_t count,
                                       uint32_t te_short, uint32_t te_long,
                                       uint32_t start_gap, uint32_t end_gap)
{
    pulse_count = 0;
    emit(false, start_gap);
    emit(true, te_short);
    bool pending = true;
    bool previous = true;
    for (uint8_t index = 0; index < count; index++) {
        bool found = false;
        for (uint8_t pulses_needed = 1; pulses_needed <= 3u && !found; pulses_needed++) {
            for (uint8_t combo = 0; combo < (1u << pulses_needed) && !found; combo++) {
                bool sim_pending = pending;
                bool sim_previous = previous;
                bool chosen_levels[3];
                uint32_t chosen_durations[3];
                int got = -1;
                uint8_t used = 0;
                for (uint8_t k = 0; k < pulses_needed; k++) {
                    sim_previous = !sim_previous;
                    const bool long_pulse = ((combo >> k) & 1u) != 0u;
                    chosen_levels[k] = sim_previous;
                    chosen_durations[k] = long_pulse ? te_long : te_short;
                    used++;
                    if (long_pulse || sim_pending)
                        got = !sim_previous;
                    sim_pending = long_pulse ? sim_pending : !sim_pending;
                    if (got >= 0)
                        break;
                }
                if (got == bits[index]) {
                    for (uint8_t k = 0; k < used; k++)
                        emit(chosen_levels[k], chosen_durations[k]);
                    pending = sim_pending;
                    previous = sim_previous;
                    found = true;
                }
            }
        }
        TEST_ASSERT_TRUE(found);
    }
    emit(!previous, end_gap);
}

static void bmw_v2_test_frame(const uint8_t *bits, uint8_t count)
{
    bmw_accumulator_test_frame(bits, count, 500, 1000, 2000, 3000);
}

static uint8_t feed_bmw_v2(SubGhzBmwV2Decoder *decoder, SubGhzBmwV2Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwV2Signal signal;
        if (subghz_bmw_v2_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_bmw_v2_reference_frames(void)
{
    const uint64_t frame_a = 0x00CF9A3C5E7F213AULL;
    const uint64_t frame_b = 0x00CF01234567893AULL;
    uint8_t bits[65];
    SubGhzBmwV2Decoder decoder;
    SubGhzBmwV2Signal signal;
    subghz_bmw_v2_init(&decoder);
    bmw_v2_test_bits(bits, frame_a, 56);
    bmw_v2_test_frame(bits, 56);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_v2(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(frame_a, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x9A3C5E, signal.serial);
    TEST_ASSERT_EQUAL_HEX16(0x7F21, signal.counter);

    bmw_v2_test_bits(bits, frame_b, 56);
    bmw_v2_test_bits(bits + 56, 0xA, 4);
    subghz_bmw_v2_init(&decoder);
    bmw_v2_test_frame(bits, 60);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_v2(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(frame_b, signal.data);
    bmw_v2_test_bits(bits + 56, 0xA5, 8);
    subghz_bmw_v2_init(&decoder);
    bmw_v2_test_frame(bits, 64);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_v2(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(frame_b, signal.data);
}

static void test_bmw_v2_exact_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "BMW V2");
    params.bit_count = 56u;
    params.key_value = 0x00CF9A3C5E7F213AULL;
    const uint32_t required = subghz_bmw_v2_required_pairs(&params, 1u);
    TEST_ASSERT_GREATER_THAN_UINT32(0u, required);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(256u, required);
    SubGhzRawPair out[256];
    TEST_ASSERT_EQUAL_UINT32(required,
        subghz_bmw_v2_encode(&params, out, 256u, 1u));
    SubGhzBmwV2Decoder decoder;
    subghz_bmw_v2_init(&decoder);
    SubGhzBmwV2Signal signal;
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us && subghz_bmw_v2_feed(&decoder, true,
                                                  out[i].high_us, &signal))
            found++;
        if (out[i].low_us && subghz_bmw_v2_feed(&decoder, false,
                                                 out[i].low_us, &signal))
            found++;
    }
    TEST_ASSERT_EQUAL_UINT8(1u, found);
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0x9A3C5E, signal.serial);
    TEST_ASSERT_EQUAL_HEX16(0x7F21, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0u,
        subghz_bmw_v2_encode(&params, out, required - 1u, 1u));
    params.key_value &= ~(0xFFFFFFULL << 24);
    TEST_ASSERT_EQUAL_UINT32(0u, subghz_bmw_v2_required_pairs(&params, 1u));
}

static void test_bmw_v2_rejections(void)
{
    const uint64_t frame_a = 0x00CF9A3C5E7F213AULL;
    const uint64_t bad[] = {
        frame_a ^ (1ULL << 48), frame_a ^ 1ULL,
        0x00CF555555AAAA3AULL, 0x00CFFFFFFF12343AULL,
        0x00CFAAAAAA12343AULL, 0x00CF00000012343AULL,
    };
    uint8_t bits[65];
    SubGhzBmwV2Decoder decoder;
    SubGhzBmwV2Signal signal;
    for (uint8_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        bmw_v2_test_bits(bits, bad[i], 56);
        subghz_bmw_v2_init(&decoder);
        bmw_v2_test_frame(bits, 56);
        TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v2(&decoder, &signal));
    }
    bmw_v2_test_bits(bits, frame_a, 56);
    bmw_v2_test_bits(bits + 56, 0x1A5, 9);
    subghz_bmw_v2_init(&decoder);
    bmw_v2_test_frame(bits, 65);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v2(&decoder, &signal));
    bmw_v2_test_bits(bits, 0xA, 4);
    bmw_v2_test_bits(bits + 4, frame_a, 56);
    subghz_bmw_v2_init(&decoder);
    bmw_v2_test_frame(bits, 60);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v2(&decoder, &signal));
    bmw_v2_test_bits(bits, frame_a >> 1, 55);
    subghz_bmw_v2_init(&decoder);
    bmw_v2_test_frame(bits, 55);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v2(&decoder, &signal));
}

static uint8_t bmw_v3_test_bits(uint8_t *bits, uint8_t header, uint64_t payload,
                                uint8_t check, uint8_t check_bits)
{
    uint8_t count = 0;
    for (int8_t i = 7; i >= 0; i--)
        bits[count++] = (header >> i) & 1u;
    for (int8_t i = 63; i >= 0; i--)
        bits[count++] = (payload >> i) & 1u;
    for (int8_t i = 7; i >= 8 - check_bits; i--)
        bits[count++] = (check >> i) & 1u;
    return count;
}

static uint8_t feed_bmw_v3(SubGhzBmwV3Decoder *decoder, SubGhzBmwV3Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwV3Signal signal;
        if (subghz_bmw_v3_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_bmw_v3_reference_and_xor(void)
{
    const uint64_t payload_a = 0x04ABCD123456789AULL;
    const uint64_t release = 0x000BFBB766BDD4C3ULL;
    const uint64_t e60 = 0x080BFBB3760EBAC0ULL;
    const struct {
        uint64_t payload;
        uint8_t check;
        uint8_t check_bits;
        bool expected;
        bool checked;
    } cases[] = {
        {payload_a, 0, 0, true, false},
        {0x1001020304050607ULL, 0, 0, true, false},
        {0x02FEDCBA98765432ULL, 0, 0, true, false},
        {0x08F0E1D2C3B4A596ULL, 0, 0, true, false},
        {0x03ABCD123456789AULL, 0, 0, false, false},
        {payload_a, 0xF0, 8, true, true},
        {payload_a, 0xF0, 7, true, true},
        {payload_a, 0xF0, 6, true, false},
        {payload_a, 0xF1, 8, true, false},
        {e60, 0x49, 8, true, true},
        {release, 0x8B, 8, true, true},
        {release, 0, 0, false, false},
        {0x01ABCD123456789AULL, 0xF5, 8, true, true},
        {0x01ABCD123456789AULL, 0x75, 8, false, false},
        {0x41ABCD123456789AULL, 0xB5, 8, true, true},
        {0x21ABCD123456789AULL, 0xD5, 8, false, false},
    };
    uint8_t bits[80];
    SubGhzBmwV3Decoder decoder;
    SubGhzBmwV3Signal signal;
    for (uint8_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint8_t count = bmw_v3_test_bits(bits, 0xCC, cases[i].payload,
            cases[i].check, cases[i].check_bits);
        subghz_bmw_v3_init(&decoder);
        bmw_accumulator_test_frame(bits, count, 95, 190, 500, 500);
        TEST_ASSERT_EQUAL_UINT8(cases[i].expected, feed_bmw_v3(&decoder, &signal));
        if (cases[i].expected) {
            TEST_ASSERT_EQUAL_HEX64(cases[i].payload, signal.data);
            TEST_ASSERT_EQUAL_HEX32((cases[i].payload >> 40) & 0xFFFFu, signal.serial);
            TEST_ASSERT_EQUAL_UINT8(cases[i].payload >> 56, signal.button);
            TEST_ASSERT_EQUAL_UINT8(cases[i].payload & 0xFFu, signal.counter);
            TEST_ASSERT_EQUAL(cases[i].checked, signal.crc_valid);
        }
    }
}

static void test_bmw_v3_rejections_and_flush(void)
{
    const uint64_t payload = 0x1001020304050607ULL;
    uint8_t bits[110];
    uint8_t count = 0;
    SubGhzBmwV3Decoder decoder;
    SubGhzBmwV3Signal signal;
    for (uint8_t i = 0; i < 5u; i++)
        bits[count++] = (0x15u >> (4u - i)) & 1u;
    count += bmw_v3_test_bits(bits + count, 0xCC, payload, 0, 0);
    subghz_bmw_v3_init(&decoder);
    bmw_accumulator_test_frame(bits, count, 95, 190, 500, 500);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_v3(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(payload, signal.data);

    count = bmw_v3_test_bits(bits, 0xCD, payload, 0, 0);
    subghz_bmw_v3_init(&decoder);
    bmw_accumulator_test_frame(bits, count, 95, 190, 500, 500);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v3(&decoder, &signal));
    count = 0;
    for (uint8_t i = 0; i < 30u; i++)
        bits[count++] = (i & 1u) == 0u;
    count += bmw_v3_test_bits(bits + count, 0xCC, payload, 0, 0);
    subghz_bmw_v3_init(&decoder);
    bmw_accumulator_test_frame(bits, count, 95, 190, 500, 500);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v3(&decoder, &signal));
    count = bmw_v3_test_bits(bits, 0xCC, payload >> 1, 0, 0) - 1u;
    subghz_bmw_v3_init(&decoder);
    bmw_accumulator_test_frame(bits, count, 95, 190, 500, 500);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v3(&decoder, &signal));

    const uint64_t e60 = 0x080BFBB3760EBAC0ULL;
    count = bmw_v3_test_bits(bits, 0xCC, e60, 0x49, 7);
    subghz_bmw_v3_init(&decoder);
    bmw_accumulator_test_frame(bits, count, 95, 190, 500, 500);
    pulse_count--;
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_v3(&decoder, &signal));
    TEST_ASSERT_TRUE(subghz_bmw_v3_flush(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(e60, signal.data);
    TEST_ASSERT_TRUE(signal.crc_valid);
    TEST_ASSERT_FALSE(subghz_bmw_v3_flush(&decoder, &signal));
}

static void test_bmw_v3_cas3_counter_primitive(void)
{
    const uint8_t key[6] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};
    const uint8_t wrong[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    const uint32_t uid = 0x1A2B3C4D;
    const uint32_t counter = 0x00010234;
    const uint32_t auth = 0xCEB1DAFB;
    TEST_ASSERT_EQUAL_HEX32(auth, subghz_bmw_v3_authenticator(uid, counter, key));
    uint32_t recovered;
    TEST_ASSERT_TRUE(subghz_bmw_v3_recover_counter(uid, key, auth, 0x34,
                                                    counter - 1, &recovered));
    TEST_ASSERT_EQUAL_HEX32(counter, recovered);
    TEST_ASSERT_TRUE(subghz_bmw_v3_recover_counter(uid, key, auth, 0x34,
                                                    counter - 0x300, &recovered));
    TEST_ASSERT_EQUAL_HEX32(counter, recovered);
    TEST_ASSERT_FALSE(subghz_bmw_v3_recover_counter(uid, key, auth, 0x34,
                                                     counter, &recovered));
    TEST_ASSERT_FALSE(subghz_bmw_v3_recover_counter(uid, key, auth, 0x34,
                                                     counter - 0x1000, &recovered));
    TEST_ASSERT_FALSE(subghz_bmw_v3_recover_counter(uid, wrong, auth, 0x34,
                                                     counter - 1, &recovered));
    uint8_t check;
    const uint64_t frame = subghz_bmw_v3_frame_for_counter(0x5A5A, uid, key,
                                                            0x00ABCD11, 0x08, &check);
    TEST_ASSERT_EQUAL_HEX32(0xEA698C52, (frame >> 8) & 0xFFFFFFFFu);
    TEST_ASSERT_EQUAL_UINT8(subghz_bmw_v3_payload_xor(frame), check);
    TEST_ASSERT_EQUAL_UINT8(0x11, frame & 0xFFu);
}

static void test_bmw_v3_keyed_tx_rx(void)
{
    const uint8_t key[6] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};
    const uint32_t uid = 0x1A2B3C4D;
    const uint32_t counter = 0x00070042;
    uint8_t captured_check;
    const uint64_t captured = subghz_bmw_v3_frame_for_counter(0x5A5A, uid, key,
                                                               counter, 0x08,
                                                               &captured_check);
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "BMW/Mini V3");
    params.key_value = captured;
    params.bit_count = 64;
    memcpy(params.hitag2_key, key, 6);
    params.hitag2_key_present = true;
    params.hitag2_uid = uid;
    params.hitag2_uid_present = true;
    params.hitag2_counter = counter - 1u;
    params.hitag2_counter_present = true;
    const uint32_t required = subghz_bmw_v3_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(required, subghz_bmw_v3_encode(&params, out, required, 1));
    const uint64_t expected = subghz_bmw_v3_frame_for_counter(0x5A5A, uid, key,
                                                               counter + 1u,
                                                               0x08, NULL);
    SubGhzBmwV3Decoder decoder;
    SubGhzBmwV3Signal signal;
    subghz_bmw_v3_init(&decoder);
    uint8_t found = 0;
    for (uint32_t i = 0; i < required; i++) {
        bool hit = false;
        if (out[i].high_us)
            hit = subghz_bmw_v3_feed(&decoder, true, out[i].high_us, &signal);
        if (out[i].low_us && subghz_bmw_v3_feed(&decoder, false, out[i].low_us, &signal))
            hit = true;
        if (hit) {
            found++;
            TEST_ASSERT_EQUAL_HEX64(expected, signal.data);
            TEST_ASSERT_TRUE(signal.crc_valid);
        }
    }
    TEST_ASSERT_EQUAL_UINT8(4, found);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_v3_encode(&params, out, required - 1u, 1));
    free(out);
    params.hitag2_counter_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_v3_required_pairs(&params, 1));
    params.hitag2_counter_present = true;
    params.hitag2_key[0] ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_v3_required_pairs(&params, 1));
    params.hitag2_key[0] ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_v3_required_pairs(&params, 2));
}

static void audi_test_wire(const uint8_t *bits, uint8_t count, uint16_t preamble)
{
    const bool opening = !bits[0];
    pulse_count = 0;
    for (uint16_t i = 0; i < preamble; i++)
        emit(opening == ((preamble - i) % 2u == 0u), 383);
    emit(opening, 766);
    bool current = opening;
    for (uint8_t i = 1; i < count; i++) {
        if (bits[i] == current) {
            emit(!current, 766);
            current = !current;
        } else {
            emit(!current, 383);
            emit(current, 383);
        }
    }
    TEST_ASSERT_LESS_THAN_UINT16(MAX_PULSES, pulse_count);
    pulses[pulse_count].level = false;
    pulses[pulse_count++].duration = 2000;
}

static uint8_t audi_c_bits(uint8_t *bits, uint8_t button, uint64_t hop,
                           uint32_t counter, uint8_t check)
{
    uint8_t count = 0;
    for (int8_t i = 7; i >= 0; i--)
        bits[count++] = (button >> i) & 1u;
    for (int8_t i = 55; i >= 0; i--)
        bits[count++] = (hop >> i) & 1u;
    for (int8_t i = 23; i >= 0; i--)
        bits[count++] = (counter >> i) & 1u;
    for (int8_t i = 7; i >= 0; i--)
        bits[count++] = (check >> i) & 1u;
    return count;
}

static uint8_t audi_bcm2_bits(uint8_t *bits, const uint8_t bytes[12])
{
    uint8_t count = 0;
    bits[count++] = 0;
    for (uint8_t i = 0; i < 12u; i++)
        for (int8_t j = 7; j >= 0; j--)
            bits[count++] = (bytes[i] >> j) & 1u;
    return count;
}

static void audi_bcm2_bytes(uint8_t bytes[12], uint8_t button, uint32_t counter)
{
    const uint8_t mac[6] = {0x3C, 0xA5, 0x0F, 0x96, 0x5A, 0xC3};
    bytes[0] = button;
    memcpy(bytes + 1, mac, 6);
    for (uint8_t i = 0; i < 4u; i++)
        bytes[7 + i] = counter >> (24u - i * 8u);
    bytes[11] = 0;
    for (uint8_t i = 0; i < 11u; i++)
        bytes[11] += bytes[i];
}

static uint8_t feed_audi_v3(SubGhzAudiV3Decoder *decoder,
                            SubGhzAudiV3Signal *last, bool invert)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAudiV3Signal signal;
        if (subghz_audi_v3_feed(decoder, pulses[i].level ^ invert,
                                pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_audi_v3_foxfw_reference(void)
{
    const uint64_t hop = 0x0011223344556677ULL;
    uint8_t bits[97];
    SubGhzAudiV3Decoder decoder;
    SubGhzAudiV3Signal signal;
    uint8_t count = audi_c_bits(bits, 0x0C, hop, 0x00ABCDEF, 0x5A);
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 20);
    TEST_ASSERT_EQUAL_UINT8(1, feed_audi_v3(&decoder, &signal, false));
    TEST_ASSERT_EQUAL_HEX64(0x0C11223344556677ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX64(0x00ABCDEF5AULL, signal.key2);
    TEST_ASSERT_EQUAL_UINT8(0x0C, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0xCDEF, signal.counter);
    TEST_ASSERT_FALSE(signal.crc_valid);
    count = audi_c_bits(bits, 0x0D, 0x0A0B0C0D0E0F10ULL, 0x00000102, 0xC3);
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 33);
    TEST_ASSERT_EQUAL_UINT8(1, feed_audi_v3(&decoder, &signal, false));
    TEST_ASSERT_EQUAL_HEX64(0x0D0A0B0C0D0E0F10ULL, signal.data);
}

static void test_audi_v3_foxfw_rejections(void)
{
    const uint64_t hop = 0x0011223344556677ULL;
    uint8_t bits[97];
    SubGhzAudiV3Decoder decoder;
    SubGhzAudiV3Signal signal;
    const uint8_t buttons[] = {0x0B, 0x0C, 0x0D};
    const uint64_t hops[] = {hop, 0, 0x00FFFFFFFFFFFFFFULL};
    for (uint8_t i = 0; i < 3u; i++) {
        const uint8_t count = audi_c_bits(bits, buttons[i], hops[i], 0x00ABCDEF, 0x5A);
        subghz_audi_v3_init(&decoder);
        audi_test_wire(bits, count, 20);
        TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
    }
    uint8_t count = audi_c_bits(bits, 0x0C, hop, 0x00ABCDEF, 0x5A);
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 19);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 20);
    pulses[20].duration = 1200;
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 20);
    pulses[40].duration = 1500;
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count - 1u, 20);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
}

static void test_audi_v3_bcm2_layouts(void)
{
    uint8_t bits[97];
    uint8_t bytes[12];
    SubGhzAudiV3Decoder decoder;
    SubGhzAudiV3Signal signal;
    uint32_t sequence = 0;
    for (uint8_t key = 0; key < 8u; key++) {
        for (uint8_t status = 0; status < 4u; status++) {
            for (uint8_t button = 0; button < 4u; button++) {
                const uint8_t code = (key << 4) | (status << 2) | button;
                const uint32_t counter = 0x00010005u + sequence++ * 3u;
                audi_bcm2_bytes(bytes, code, counter);
                const uint8_t count = audi_bcm2_bits(bits, bytes);
                subghz_audi_v3_init(&decoder);
                audi_test_wire(bits, count, 274);
                TEST_ASSERT_EQUAL_UINT8(1, feed_audi_v3(&decoder, &signal, false));
                TEST_ASSERT_EQUAL_UINT8(code, signal.button);
                TEST_ASSERT_EQUAL_HEX16(counter & 0xFFFFu, signal.counter);
                TEST_ASSERT_TRUE(signal.crc_valid);
                TEST_ASSERT_EQUAL_HEX64(SUBGHZ_AUDI_V3_BCM2_FLAG |
                    ((uint64_t)(counter & 0xFFFFFFu) << 8) | bytes[11], signal.key2);
            }
        }
    }
    const uint8_t codes[] = {0x0A, 0x08, 0x09};
    for (uint8_t i = 0; i < 3u; i++) {
        audi_bcm2_bytes(bytes, codes[i], 0x00044769u + i * 0x3Fu);
        const uint8_t count = audi_bcm2_bits(bits, bytes);
        for (uint8_t mode = 0; mode < 2u; mode++) {
            subghz_audi_v3_init(&decoder);
            audi_test_wire(bits, count, 274);
            if (mode == 0u) {
                TestPulse whole[600];
                const uint16_t whole_count = pulse_count;
                memcpy(whole, pulses, whole_count * sizeof(whole[0]));
                pulse_count = 0;
                for (uint16_t j = 0; j < whole_count; j++)
                    emit(whole[j].level, whole[j].duration);
            }
            TEST_ASSERT_EQUAL_UINT8_MESSAGE(1,
                feed_audi_v3(&decoder, &signal, mode != 0u),
                mode == 0u ? "lost final bit" : "inverted polarity");
            TEST_ASSERT_EQUAL_UINT8(codes[i], signal.button);
            TEST_ASSERT_TRUE(signal.crc_valid);
        }
    }
}

static void test_audi_v3_bcm2_rejections(void)
{
    uint8_t bits[97];
    uint8_t bytes[12];
    SubGhzAudiV3Decoder decoder;
    SubGhzAudiV3Signal signal;
    audi_bcm2_bytes(bytes, 0x0A, 0x00010005);
    bytes[11] ^= 0x10;
    uint8_t count = audi_bcm2_bits(bits, bytes);
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 274);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
    audi_bcm2_bytes(bytes, 0x88, 0x00010005);
    count = audi_bcm2_bits(bits, bytes);
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 274);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
    memset(bytes, 0, sizeof(bytes));
    count = audi_bcm2_bits(bits, bytes);
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 274);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
    audi_bcm2_bytes(bytes, 0x0A, 0x00010005);
    memset(bytes + 1, 0xFF, 6);
    bytes[11] = 0;
    for (uint8_t i = 0; i < 11u; i++)
        bytes[11] += bytes[i];
    count = audi_bcm2_bits(bits, bytes);
    subghz_audi_v3_init(&decoder);
    audi_test_wire(bits, count, 274);
    TEST_ASSERT_EQUAL_UINT8(0, feed_audi_v3(&decoder, &signal, false));
}

static void test_audi_v3_keyed_tx_rx(void)
{
    const uint8_t key[16] = {
        0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
        0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F,
    };
    const uint8_t car[4] = {0xDE, 0xAD, 0xBE, 0xEF};
    const uint8_t key_id[4] = {1, 2, 3, 4};
    const uint32_t counter = 0x00010005;
    uint8_t mac[6];
    subghz_audi_v3_authenticator(key, car, counter, key_id, 2, mac);
    const uint8_t expected_mac[6] = {0x91, 0x9A, 0xAC, 0x50, 0x13, 0xC8};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected_mac, mac, 6);

    uint8_t captured[12] = {0x1A};
    memcpy(captured + 1, mac, 6);
    for (uint8_t i = 0; i < 4u; i++)
        captured[7 + i] = counter >> (24u - i * 8u);
    for (uint8_t i = 0; i < 11u; i++)
        captured[11] += captured[i];
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Audi V3");
    params.bit_count = 96;
    for (uint8_t i = 0; i < 8u; i++)
        params.key_value = (params.key_value << 8) | captured[i];
    params.key2 = SUBGHZ_AUDI_V3_BCM2_FLAG |
        ((uint64_t)(counter & 0xFFFFFFu) << 8) | captured[11];
    memcpy(params.audi_key, key, 16);
    params.audi_key_present = true;
    params.audi_car_value = 0xDEADBEEF;
    params.audi_car_value_present = true;
    params.audi_key_id = 0x01020304;
    params.audi_key_id_present = true;
    const uint32_t required = subghz_audi_v3_required_pairs(&params, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, required);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(required, subghz_audi_v3_encode(&params, out, required, 1));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us)
            emit(true, out[i].high_us);
        if (out[i].low_us)
            emit(false, out[i].low_us);
    }
    SubGhzAudiV3Decoder decoder;
    SubGhzAudiV3Signal signal;
    subghz_audi_v3_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_audi_v3(&decoder, &signal, false));
    TEST_ASSERT_EQUAL_UINT8(0x1A, signal.button);
    TEST_ASSERT_TRUE(signal.crc_valid);
    const uint32_t next_counter = ((uint32_t)(signal.data & 0xFFu) << 24) |
                                  ((signal.key2 >> 8) & 0xFFFFFFu);
    TEST_ASSERT_EQUAL_HEX32(counter + 3u, next_counter);
    subghz_audi_v3_authenticator(key, car, next_counter, key_id, 2, mac);
    for (uint8_t i = 0; i < 6u; i++)
        TEST_ASSERT_EQUAL_UINT8(mac[i], (signal.data >> (48u - i * 8u)) & 0xFFu);

    params.btn = 2;
    TEST_ASSERT_EQUAL_UINT32(required, subghz_audi_v3_encode(&params, out, required, 1));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        if (out[i].high_us)
            emit(true, out[i].high_us);
        if (out[i].low_us)
            emit(false, out[i].low_us);
    }
    subghz_audi_v3_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_audi_v3(&decoder, &signal, false));
    TEST_ASSERT_EQUAL_UINT8(0x18, signal.button);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_audi_v3_encode(&params, out, required - 1u, 1));
    free(out);
    params.audi_key_id_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_audi_v3_required_pairs(&params, 1));
    params.audi_key_id_present = true;
    params.audi_key[0] ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_audi_v3_required_pairs(&params, 1));
    params.audi_key[0] ^= 1u;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_audi_v3_required_pairs(&params, 2));
}

static void bmw_cas3_test_emit(bool level, uint32_t duration)
{
    TEST_ASSERT_LESS_THAN_UINT16(MAX_PULSES, pulse_count);
    pulses[pulse_count].level = level;
    pulses[pulse_count++].duration = duration;
}

static void bmw_cas3_test_frame(const uint8_t *bits, uint8_t count)
{
    pulse_count = 0;
    bmw_cas3_test_emit(false, 12000);
    bmw_cas3_test_emit(true, 12000);
    for (uint8_t i = 0; i < count; i++) {
        bmw_cas3_test_emit(true, 250);
        bmw_cas3_test_emit(false, bits[i] ? 1500 : 500);
    }
    bmw_cas3_test_emit(true, 250);
    bmw_cas3_test_emit(false, 12000);
}

static uint8_t bmw_cas3_test_bits(uint8_t *bits, uint8_t count)
{
    const uint8_t word[16] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
        0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10,
    };
    for (uint8_t i = 0; i < count; i++)
        bits[i] = (word[i >> 3] >> (7u - (i & 7u))) & 1u;
    return count;
}

static uint8_t feed_bmw_cas3(SubGhzBmwCas3Decoder *decoder,
                             SubGhzBmwCas3Signal *last, bool reset_on_hit)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwCas3Signal signal;
        if (subghz_bmw_cas3_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
            if (reset_on_hit)
                subghz_bmw_cas3_reset(decoder);
        }
    }
    return found;
}

static void test_bmw_cas3_reference_frames(void)
{
    uint8_t bits[128];
    SubGhzBmwCas3Decoder decoder;
    SubGhzBmwCas3Signal signal;
    const struct {
        uint8_t count;
        uint64_t key2;
    } accepted[] = {
        {64, 0}, {100, 0xFEDCBA987ULL}, {128, 0xFEDCBA9876543210ULL},
    };
    for (uint8_t i = 0; i < 3u; i++) {
        bmw_cas3_test_bits(bits, accepted[i].count);
        subghz_bmw_cas3_init(&decoder);
        bmw_cas3_test_frame(bits, accepted[i].count);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(1, feed_bmw_cas3(&decoder, &signal, true),
            i == 0u ? "64 bits" : i == 1u ? "100 bits" : "128 bits");
        TEST_ASSERT_EQUAL_HEX64(0x0123456789ABCDEFULL, signal.data);
        TEST_ASSERT_EQUAL_HEX64(accepted[i].key2, signal.key2);
        TEST_ASSERT_EQUAL_UINT8(accepted[i].count, signal.bit_count);
        TEST_ASSERT_EQUAL_HEX32(0x01234567, signal.serial);
    }
    bmw_cas3_test_bits(bits, 80);
    subghz_bmw_cas3_init(&decoder);
    bmw_cas3_test_frame(bits, 80);
    pulses[2 + 2 * 70].duration = 450;
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_cas3(&decoder, &signal, true));
    TEST_ASSERT_EQUAL_UINT8(70, signal.bit_count);
    TEST_ASSERT_EQUAL_HEX64(0x3F, signal.key2);
    bmw_cas3_test_frame(bits, 80);
    pulses[3 + 2 * 66].duration = 900;
    subghz_bmw_cas3_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(1, feed_bmw_cas3(&decoder, &signal, true));
    TEST_ASSERT_EQUAL_UINT8(66, signal.bit_count);
    TEST_ASSERT_EQUAL_HEX64(3, signal.key2);
}

static void test_bmw_cas3_rejections(void)
{
    uint8_t bits[128];
    bmw_cas3_test_bits(bits, 80);
    SubGhzBmwCas3Decoder decoder;
    SubGhzBmwCas3Signal signal;
    subghz_bmw_cas3_init(&decoder);
    bmw_cas3_test_frame(bits, 63);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_cas3(&decoder, &signal, false));
    bmw_cas3_test_frame(bits, 80);
    pulses[2 + 2 * 50].duration = 450;
    subghz_bmw_cas3_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_cas3(&decoder, &signal, false));
    bmw_cas3_test_frame(bits, 80);
    pulses[3 + 2 * 50].duration = 900;
    subghz_bmw_cas3_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_cas3(&decoder, &signal, false));
    bmw_cas3_test_frame(bits, 80);
    memmove(pulses, pulses + 1, (pulse_count - 1u) * sizeof(pulses[0]));
    pulse_count--;
    subghz_bmw_cas3_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(0, feed_bmw_cas3(&decoder, &signal, false));
}

static void test_bmw_cas3_exact_replay(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "BMW CAS3");
    params.bit_count = 70;
    params.key_value = 0x3F3755BFFEF82E48ULL;
    params.key2 = 0x33;
    params.key2_present = true;
    const uint32_t required = subghz_bmw_cas3_required_pairs(&params, 1);
    TEST_ASSERT_EQUAL_UINT32(216, required);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(required, subghz_bmw_cas3_encode(&params, out, required, 1));
    TEST_ASSERT_EQUAL_UINT32(25000, out[0].high_us);
    TEST_ASSERT_EQUAL_UINT32(20000, out[0].low_us);
    TEST_ASSERT_EQUAL_UINT32(75000, out[71].high_us);
    TEST_ASSERT_EQUAL_UINT32(30000, out[71].low_us);
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        emit(true, out[i].high_us);
        emit(false, out[i].low_us);
    }
    SubGhzBmwCas3Decoder decoder;
    SubGhzBmwCas3Signal signal;
    subghz_bmw_cas3_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(3, feed_bmw_cas3(&decoder, &signal, true));
    TEST_ASSERT_EQUAL_HEX64(params.key_value, signal.data);
    TEST_ASSERT_EQUAL_HEX64(params.key2, signal.key2);
    TEST_ASSERT_EQUAL_UINT8(70, signal.bit_count);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_cas3_encode(&params, out, required - 1u, 1));
    free(out);
    params.bit_count = 63;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_cas3_required_pairs(&params, 1));
    params.bit_count = 129;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_cas3_required_pairs(&params, 1));
    params.bit_count = 80;
    params.key2_present = false;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_bmw_cas3_required_pairs(&params, 1));
    params.bit_count = 64;
    TEST_ASSERT_EQUAL_UINT32(198, subghz_bmw_cas3_required_pairs(&params, 1));
}

static void suzuki_test_cell(bool bit)
{
    emit(true, bit ? 514 : 257);
    emit(false, bit ? 257 : 514);
}

static void suzuki_test_wire(uint64_t data, uint8_t tail)
{
    pulse_count = 0;
    for (uint8_t i = 0; i < 4u; i++)
        suzuki_test_cell(false);
    for (uint8_t copy = 0; copy < 4u; copy++) {
        emit(true, 1028);
        emit(false, 1028);
        for (int8_t i = 63; i >= 0; i--)
            suzuki_test_cell((data >> i) & 1u);
        for (int8_t i = 7; i >= 0; i--)
            suzuki_test_cell((tail >> i) & 1u);
        for (uint8_t i = 0; i < 72u; i++)
            suzuki_test_cell(true);
    }
    emit(true, 257);
    emit(false, 10000);
}

static uint8_t feed_suzuki(SubGhzSuzukiTs002Decoder *decoder,
                           SubGhzSuzukiTs002Signal *last)
{
    uint8_t found = 0;
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSuzukiTs002Signal signal;
        if (subghz_suzuki_ts002_feed(decoder, pulses[i].level, pulses[i].duration, &signal)) {
            *last = signal;
            found++;
        }
    }
    return found;
}

static void test_suzuki_ts002_reference_and_skew(void)
{
    SubGhzSuzukiTs002Decoder decoder;
    SubGhzSuzukiTs002Signal signal;
    subghz_suzuki_ts002_init(&decoder);
    suzuki_test_wire(0x1401ADE9987DE217ULL, 0xC6);
    TEST_ASSERT_EQUAL_UINT8(4, feed_suzuki(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x1401ADE9987DE217ULL, signal.data);
    TEST_ASSERT_EQUAL_HEX32(0xADE998, signal.serial);
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x106, signal.counter);
    TEST_ASSERT_TRUE(signal.crc_valid);
    subghz_suzuki_ts002_init(&decoder);
    suzuki_test_wire(0x1402ADE998A458C2ULL, 0x7B);
    TEST_ASSERT_EQUAL_UINT8(4, feed_suzuki(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX16(0x09D, signal.counter);
    TEST_ASSERT_EQUAL_UINT8(2, signal.button);
    subghz_suzuki_ts002_init(&decoder);
    suzuki_test_wire(0x1401ADE9987DE217ULL, 0xC6);
    for (uint16_t i = 0; i < pulse_count; i++)
        pulses[i].duration += pulses[i].level ? -20 : 20;
    TEST_ASSERT_EQUAL_UINT8(4, feed_suzuki(&decoder, &signal));
}

static void test_suzuki_ts002_rejections(void)
{
    SubGhzSuzukiTs002Decoder decoder;
    SubGhzSuzukiTs002Signal signal;
    subghz_suzuki_ts002_init(&decoder);
    suzuki_test_wire(0x1401ADE9987DE217ULL, 0xC7);
    TEST_ASSERT_EQUAL_UINT8(4, feed_suzuki(&decoder, &signal));
    TEST_ASSERT_FALSE(signal.crc_valid);
    subghz_suzuki_ts002_init(&decoder);
    suzuki_test_wire(0x1401ADE9983DE217ULL, 0xC6);
    TEST_ASSERT_EQUAL_UINT8(0, feed_suzuki(&decoder, &signal));
    subghz_suzuki_ts002_init(&decoder);
    suzuki_test_wire(0x1401FFFFFF000000ULL, 0);
    TEST_ASSERT_EQUAL_UINT8(0, feed_suzuki(&decoder, &signal));
    subghz_suzuki_ts002_init(&decoder);
    suzuki_test_wire(0x1401ADE9987DE217ULL, 0xC6);
    pulse_count = 10u + 2u * 71u;
    TEST_ASSERT_EQUAL_UINT8(0, feed_suzuki(&decoder, &signal));
}

static void test_suzuki_ts002_next_press_tx_rx(void)
{
    SubGhzKeyParams params = {0};
    strcpy(params.protocol, "Suzuki TS002");
    params.bit_count = 72;
    params.key_value = 0x1401ADE9987DE217ULL;
    params.key2 = 0xC6;
    params.key2_present = true;
    params.btn = 1;
    const uint32_t required = subghz_suzuki_ts002_required_pairs(&params, 1);
    TEST_ASSERT_EQUAL_UINT32(585, required);
    SubGhzRawPair *out = malloc(required * sizeof(*out));
    TEST_ASSERT_NOT_NULL(out);
    TEST_ASSERT_EQUAL_UINT32(required, subghz_suzuki_ts002_encode(&params, out, required, 1));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        emit(true, out[i].high_us);
        emit(false, out[i].low_us);
    }
    SubGhzSuzukiTs002Decoder decoder;
    SubGhzSuzukiTs002Signal signal;
    subghz_suzuki_ts002_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(4, feed_suzuki(&decoder, &signal));
    TEST_ASSERT_EQUAL_HEX64(0x1401ADE9980BEEBFULL, signal.data);
    TEST_ASSERT_EQUAL_UINT8(0xB8, signal.tail);
    TEST_ASSERT_EQUAL_HEX16(0x107, signal.counter);
    TEST_ASSERT_TRUE(signal.crc_valid);
    params.key_value = 0x1421ADE9987DE217ULL;
    params.btn = 8;
    TEST_ASSERT_EQUAL_UINT32(required, subghz_suzuki_ts002_encode(&params, out, required, 1));
    pulse_count = 0;
    for (uint32_t i = 0; i < required; i++) {
        emit(true, out[i].high_us);
        emit(false, out[i].low_us);
    }
    subghz_suzuki_ts002_init(&decoder);
    TEST_ASSERT_EQUAL_UINT8(4, feed_suzuki(&decoder, &signal));
    TEST_ASSERT_EQUAL_UINT8(1, signal.button);
    TEST_ASSERT_EQUAL_HEX16(0x107, signal.counter);
    TEST_ASSERT_EQUAL_UINT32(0, subghz_suzuki_ts002_encode(&params, out, required - 1u, 1));
    free(out);
    params.bit_count = 64;
    TEST_ASSERT_EQUAL_UINT32(0, subghz_suzuki_ts002_required_pairs(&params, 1));
}

static void test_registry_adapters_and_capture_width(void)
{
    renault_copy(0x30A84DCF9013E860ULL, 0x11, 3);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_renault_one_button(RENAULT_ONE_BUTTON, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x30A84DCF9013E860ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX64(0x11, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_HEX32(0x0A84DC, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(RENAULT_ONE_BUTTON, 0));
    TEST_ASSERT_EQUAL_UINT8(0, subghz_capture_key2_len(ISUZU_STATIC, 0));

    pulse_count = 0;
    const uint8_t mobis[9] = {0, 0, 0, 0x21, 0x35, 0xDA, 0x9B, 0x0A, 0x9D};
    kia_mobis_burst(mobis, 16);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_kia_mobis(KIA_MOBIS, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x00002135DA9B0A9DULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(2, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(KIA_MOBIS, 0));
    TEST_ASSERT_EQUAL_UINT8(6, subghz_capture_key2_len(KIA_DENSO, 0));
    TEST_ASSERT_EQUAL_UINT8(3, subghz_capture_key2_len(KIA_FORTE, 0));

    SubGhzKeyParams subaru = {0};
    strcpy(subaru.protocol, "Subaru V1");
    subaru.bit_count = 56;
    subaru.key_value = subaru_data(0x12345);
    subaru.btn = 2;
    SubGhzRawPair encoded[1024];
    const uint32_t pairs = subghz_subaru_v1_encode(&subaru, encoded, 1024, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, pairs);
    pulse_count = 0;
    for (uint32_t i = 0; i < pairs; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = encoded[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = encoded[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_subaru_v1(SUBARU_V1, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x5A3C91, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(0x12346, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(3, subghz_capture_key2_len(GM_RFA, 0));

    const uint8_t v2_frame[16] = {
        0xDA, 0xC3, 0x3C, 0xA5, 0x96, 0x69, 0xB4, 0x4B,
        0x12, 0x34, 0x56, 0x78, 0xAB, 0xCD, 0xEF, 0x00,
    };
    pulse_count = 0;
    subaru_v2_burst(v2_frame, 5, 40);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_subaru_v2(SUBARU_V2, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x12345678, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX64(0x12345678ABCDEF00ULL, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(SUBARU_V2, 0));

    pulse_count = 0;
    for (uint8_t i = 0; i < 2u; i++)
        isuzu_rolling_copy(0x6A3502F469186AD7ULL, 0x4A0D2EC, 4, 1);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_isuzu_rolling(ISUZU_ROLLING, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x4A0D2EC, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX64(1, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(ISUZU_ROLLING, 0));

    const uint8_t mitsubishi_raw[12] = {
        0x26, 0x18, 0x75, 0x2E, 0x41, 0x85, 0x52, 0x0E,
        0x03, 0xD7, 0xD7, 0x7C,
    };
    pulse_count = 0;
    mitsubishi_frame_bits(mitsubishi_raw);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_mitsubishi_v0(MITSUBISHI_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x1D234E15, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX64(0x03D7D77C, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_capture_key2_len(MITSUBISHI_V0, 0));

    pulse_count = 0;
    opel_frame(0x333885FA2FEA99A9ULL, 64);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_opel_v0(OPEL_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x333885FA2FEA99A9ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_capture_key2_len(OPEL_V0, 0));

    pulse_count = 0;
    chevrolet_burst(0xB809C5B4779E46A9ULL, 0x3A5C96A3, true);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_chevrolet_v0(CHEVROLET_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0xB809C5, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(0x3A5C96A3, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_capture_key2_len(CHEVROLET_V0, 0));

    SubGhzKeyParams porsche = {0};
    strcpy(porsche.protocol, "Porsche Cayenne");
    porsche.bit_count = 64;
    porsche.serial = 0xABCDEF;
    porsche.serial_present = true;
    porsche.cnt = 5;
    porsche.cnt_present = true;
    porsche.btn = 1;
    SubGhzRawPair porsche_out[552];
    const uint32_t porsche_pairs =
        subghz_porsche_encode(&porsche, porsche_out, 552, 1);
    TEST_ASSERT_EQUAL_UINT32(552, porsche_pairs);
    pulse_count = 0;
    for (uint32_t i = 0; i < porsche_pairs; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = porsche_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = porsche_out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_porsche_cayenne(PORSCHE_CAYENNE, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0xABCDEF, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(6, subghz_decenc_ctl.n32_rollingcode);

    SubGhzKeyParams bmw = {0};
    strcpy(bmw.protocol, "BMW");
    bmw.bit_count = 128;
    bmw.key_value = bmw_high(2);
    bmw.key2 = bmw_low(0x12345);
    bmw.key2_present = true;
    bmw.btn = 1;
    SubGhzRawPair bmw_out[1024];
    const uint32_t bmw_pairs = subghz_bmw_encode(&bmw, bmw_out, 1024, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, bmw_pairs);
    pulse_count = 0;
    for (uint32_t i = 0; i < bmw_pairs; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = bmw_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = bmw_out[i].low_us;
        if (bmw_out[i].low_us >= 400u)
            break;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bmw(BMW, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x12345678, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(0x12345, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(BMW, 0));

    SubGhzKeyParams mazda = {0};
    strcpy(mazda.protocol, "Mazda Siemens");
    mazda.bit_count = 64;
    mazda.key_value = 0x1234567820000539ULL;
    mazda.cnt = 5;
    mazda.cnt_present = true;
    mazda.btn = 2;
    SubGhzRawPair mazda_out[512];
    const uint32_t mazda_pairs = subghz_mazda_siemens_encode(&mazda, mazda_out, 512, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, mazda_pairs);
    pulse_count = 0;
    uint8_t mazda_gaps = 0;
    for (uint32_t i = 0; i < mazda_pairs; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = mazda_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = mazda_out[i].low_us;
        if (mazda_out[i].low_us >= 50000u && ++mazda_gaps == 2u)
            break;
    }
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_mazda_siemens(MAZDA_SIEMENS, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x123456782000063AULL,
                            subghz_decenc_ctl.n64_decodedvalue);

    SubGhzKeyParams sheriff = {0};
    strcpy(sheriff.protocol, "Sheriff CFM");
    sheriff.bit_count = 64;
    sheriff.key_value = sheriff_test_frame(0, 0x10, 0x12345078, 100);
    sheriff.btn = 1;
    SubGhzRawPair sheriff_out[231];
    const uint32_t sheriff_pairs = subghz_sheriff_encode(&sheriff, sheriff_out, 231, 1);
    TEST_ASSERT_EQUAL_UINT32(231, sheriff_pairs);
    pulse_count = 0;
    for (uint8_t i = 0; i < 77u; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = sheriff_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = sheriff_out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_sheriff_cfm(SHERIFF_CFM, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x12345078, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(101, subghz_decenc_ctl.n32_rollingcode);

    pulse_count = 0;
    honda_standard_wire(false);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honda_v5(HONDA_V5, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0xB53EFF72, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX64(0x21001C075C480D69ULL, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(HONDA_V5, 0));

    SubGhzKeyParams mercedes = {0};
    strcpy(mercedes.protocol, "Mercedes V0");
    mercedes.bit_count = 112;
    mercedes.key_value = 0xC5A319E74B2D80F6ULL;
    mercedes.key2 = 0x9D417E2CB308ULL;
    mercedes.key2_present = true;
    mercedes.btn = 1;
    SubGhzRawPair mercedes_out[512];
    const uint32_t mercedes_pairs = subghz_mercedes_encode(&mercedes, mercedes_out, 512, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, mercedes_pairs);
    pulse_count = 0;
    for (uint32_t i = 0; i < mercedes_pairs; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = mercedes_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = mercedes_out[i].low_us;
        if (mercedes_out[i].low_us >= 2000u)
            break;
    }
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_mercedes_v0(MERCEDES_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x9D417E2CB308ULL, subghz_decenc_ctl.n32_key2);

    pulse_count = 0;
    opel_v1_frame(0x0073021234567805ULL, 0x4F2679);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_opel_v1(OPEL_V1, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x4F2679, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(6, subghz_capture_key2_len(MERCEDES_V0, 0));
    TEST_ASSERT_EQUAL_UINT8(4, subghz_capture_key2_len(OPEL_V1, 0));

    uint8_t gm_raw[14];
    gm_test_frame(gm_raw);
    SubGhzKeyParams gm = {0};
    strcpy(gm.protocol, "GM");
    gm.bit_count = 112;
    for (uint8_t i = 0; i < 8u; i++)
        gm.key_value = (gm.key_value << 8) | gm_raw[i];
    for (uint8_t i = 8; i < 14u; i++)
        gm.key2 = (gm.key2 << 8) | gm_raw[i];
    gm.key2_present = true;
    SubGhzRawPair gm_out[113];
    TEST_ASSERT_EQUAL_UINT32(113, subghz_gm_encode(&gm, gm_out, 113, 1));
    pulse_count = 0;
    for (uint8_t i = 0; i < 113u; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = gm_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = gm_out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_gm(GM, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x12345678, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(6, subghz_capture_key2_len(GM, 0));

    uint64_t mercedes_high;
    uint64_t mercedes_low;
    mercedes_v1_test_frame(&mercedes_high, &mercedes_low);
    SubGhzKeyParams mercedes_v1 = {0};
    strcpy(mercedes_v1.protocol, "Mercedes V1");
    mercedes_v1.bit_count = 122;
    mercedes_v1.key_value = mercedes_high;
    mercedes_v1.key2 = mercedes_low >> 6;
    mercedes_v1.key2_present = true;
    mercedes_v1.btn = 2;
    SubGhzRawPair mercedes_v1_out[3000];
    const uint32_t mercedes_v1_pairs =
        subghz_mercedes_v1_encode(&mercedes_v1, mercedes_v1_out, 3000, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, mercedes_v1_pairs);
    uint32_t mercedes_offset = 0;
    uint8_t mercedes_result = 1;
    while (mercedes_offset < mercedes_v1_pairs) {
        pulse_count = 0;
        uint32_t chunk = mercedes_v1_pairs - mercedes_offset;
        if (chunk > 500u)
            chunk = 500;
        for (uint32_t i = 0; i < chunk; i++) {
            const SubGhzRawPair p = mercedes_v1_out[mercedes_offset + i];
            subghz_decenc_ctl.pulse_times[pulse_count++] = p.high_us;
            subghz_decenc_ctl.pulse_times[pulse_count++] = p.low_us;
        }
        mercedes_offset += chunk;
        mercedes_result = subghz_decode_mercedes_v1(MERCEDES_V1, pulse_count);
        if (mercedes_result == 0u)
            break;
    }
    TEST_ASSERT_EQUAL_UINT8(0, mercedes_result);
    TEST_ASSERT_EQUAL_HEX32(0x1A2B3C4D, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(MERCEDES_V1, 0));

    SubGhzKeyParams tesla = {0};
    strcpy(tesla.protocol, "Tesla Charge");
    tesla.bit_count = 50;
    tesla.key_value = 0x00036B5564C725E6ULL;
    SubGhzRawPair tesla_out[512];
    const uint32_t tesla_pairs = subghz_tesla_encode(&tesla, tesla_out, 512, 1);
    TEST_ASSERT_GREATER_THAN_UINT32(0, tesla_pairs);
    pulse_count = 0;
    for (uint32_t i = 0; i < tesla_pairs; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = tesla_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = tesla_out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_tesla_charge(TESLA_CHARGE, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x00036B5564C725E6ULL,
                            subghz_decenc_ctl.n64_decodedvalue);

    pulse_count = 0;
    nidec_wire(0x1234A1B2C353BEEFULL, 64);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_nidec_rke(NIDEC_RKE, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0xA1B2C3, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(2, subghz_capture_key2_len(NIDEC_RKE, 0));

    pulse_count = 0;
    renault_v2_adapter_wire();
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_renault_v2(RENAULT_V2, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x71EA74B0ED2965A1ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x378E1, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT16(82, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(3, subghz_capture_key2_len(RENAULT_V2, 0));

    SubGhzKeyParams rio = {0};
    strcpy(rio.protocol, "Hyundai/Kia RIO");
    rio.bit_count = 64;
    rio.key_value = 0x1A2B3C4D0100D899ULL;
    SubGhzRawPair rio_out[195];
    TEST_ASSERT_EQUAL_UINT32(195,
        subghz_hyundai_kia_rio_encode(&rio, rio_out, 195, 1));
    pulse_count = 0;
    for (uint16_t i = 0; i < 195u; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = rio_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = rio_out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_hyundai_kia_rio(HYUNDAI_KIA_RIO, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(rio.key_value, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x1A2B3C4D, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decenc_ctl.n8_buttonid);

    SubGhzKeyParams santa = {0};
    strcpy(santa.protocol, "SantaFe 13-16");
    santa.bit_count = 80;
    santa.key_value = 0x89ABCDEF12345642ULL;
    santa.rolling = 0x89ABCDEF;
    santa.rolling_present = true;
    santa.serial = 0x123456;
    santa.serial_present = true;
    santa.cnt = 66;
    santa.cnt_present = true;
    santa.btn = 2;
    santa.btn_present = true;
    SubGhzRawPair santa_out[243];
    TEST_ASSERT_EQUAL_UINT32(243, subghz_santa_fe_encode(&santa, santa_out, 243, 1));
    pulse_count = 0;
    for (uint16_t i = 0; i < 243u; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = santa_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = santa_out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_santa_fe(SANTA_FE, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(santa.key_value, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x123456, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x02A3, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(2, subghz_capture_key2_len(SANTA_FE, 0));

    const uint8_t polo[10] = {0xBD, 0x48, 0x89, 0xD7, 0x8A,
                              0xC0, 0x0E, 0xB2, 0xC2, 0x31};
    pulse_count = 0;
    vag_polo_wire(40, 0x3F91, polo);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_vag_polo(VAG_POLO, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x89D78AC00EB2C231ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x4889D78A, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0xBD48, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(2, subghz_capture_key2_len(VAG_POLO, 0));

    pulse_count = 0;
    ducato_wire(0x5A6B7C8D00C0FFE1ULL, 1, 120, 800, 71);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ducato_v0(DUCATO_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x5A6B7C8D00C0FFE1ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0xC0FF, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(DUCATO_V0, 0));

    SubGhzKeyParams honda = {0};
    strcpy(honda.protocol, "Honda V6");
    honda.bit_count = 64;
    honda.key_value = 0x49788F639E3A8795ULL;
    const uint32_t honda_pairs = subghz_honda_v6_required_pairs(&honda, 1);
    SubGhzRawPair *honda_out = malloc(honda_pairs * sizeof(*honda_out));
    TEST_ASSERT_NOT_NULL(honda_out);
    TEST_ASSERT_EQUAL_UINT32(honda_pairs,
        subghz_honda_v6_encode(&honda, honda_out, honda_pairs, 1));
    pulse_count = 0;
    for (uint32_t i = 0; i < honda_pairs; i++) {
        subghz_decenc_ctl.pulse_times[pulse_count++] = honda_out[i].high_us;
        subghz_decenc_ctl.pulse_times[pulse_count++] = honda_out[i].low_us;
    }
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honda_v6(HONDA_V6, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(honda.key_value, subghz_decenc_ctl.n64_decodedvalue);
    free(honda_out);

    pulse_count = 0;
    pulses[0].level = true;
    pulses[0].duration = 1500;
    pulse_count = 1;
    honda_v4_wire(honda_v4_word(0x12345, 0x5C, 0x12A5), 51, 4);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honda_v4(HONDA_V4, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x000123455CA312A5ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x12345, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x12A5, subghz_decenc_ctl.n32_rollingcode);

    uint8_t honda_v7_nat[11];
    honda_v7_natural(5, 0x0ABCDEF1, 0x012345, 0x0B, honda_v7_nat);
    pulse_count = 0;
    honda_v7_wire(honda_v7_nat, 24, 88);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honda_v7(HONDA_V7, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x0ABCDEF1, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x2345, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_HEX32(((uint32_t)honda_v7_nat[8] << 16) | 0xA53C,
                            subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(3, subghz_capture_key2_len(HONDA_V7, 0));

    uint8_t honda_v9_raw[17];
    honda_v9_frame(0x42, 0x9ABCD, 0x12345678, 0x0BEE, honda_v9_raw);
    pulse_count = 0;
    honda_v9_wire(honda_v9_raw, 55, false, 136);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honda_v9(HONDA_V9, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x9ABCD, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x0BEE, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT16(136, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(HONDA_V9, 0));

    const uint8_t honda_v2[19] = {
        0x0E, 0x1E, 0x1E, 0x1E, 0x0D, 0x6C,
        0x12, 0x34, 0x56, 0x41, 0x40, 0, 0, 0x2A,
        0xDE, 0xAD, 0xBE, 0xEF, 0x7E,
    };
    pulse_count = 0;
    honda_v2_v3_wire(honda_v2, sizeof(honda_v2), 96, 3000);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_honda_v2_v3(HONDA_V2_V3, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x123456, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX64(0x1234562ADEADBEEFULL,
                            subghz_decenc_ctl.n64_decodedvalue);

    uint8_t continental_raw[14];
    continental_frame(0x30010883, 1, 0x22BC, 0xDBC2FF92, continental_raw);
    pulse_count = 0;
    continental_wire(continental_raw, 1416);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_continental(CONTINENTAL_KR5V2X, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x30010883, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x22BC, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(6, subghz_capture_key2_len(CONTINENTAL_KR5V2X, 0));
    TEST_ASSERT_EQUAL_UINT8(14, subghz_capture_raw_len(CONTINENTAL_KR5V2X));

    uint8_t honda_v10_raw[12];
    honda_v10_frame(0xA1B2C3, 0x0F, 7, 0x012345, 0x42, 0x0BADF00D,
                    honda_v10_raw);
    pulse_count = 0;
    honda_v10_wire(honda_v10_raw, 30, false, 96);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_honda_v10(HONDA_V10, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0xA1B2C3, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x2345, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_HEX32(0x0BADF00D, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_capture_key2_len(HONDA_V10, 0));

    const uint64_t mitsubishi_v1_hop = 0x2F6CABD5F47ULL;
    pulse_count = 0;
    mitsubishi_v1_wire(0x1260F206E02E46F6ULL, mitsubishi_v1_hop, 8);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_mitsubishi_v1(MITSUBISHI_V1, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x1260F206, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x391, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_HEX64(mitsubishi_v1_hop, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(6, subghz_capture_key2_len(MITSUBISHI_V1, 0));

    pulse_count = 0;
    mazda_v2_test_frame(0x0821C13B8C1C4180ULL, 180, 0xEC);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_mazda_v2(MAZDA_V2, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x0821C13B8C1C4180ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(0, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(0x83, subghz_decenc_ctl.n32_rollingcode);

    uint32_t arf_count;
    SubGhzRawPair *arf = renault_arf_encode_vector(&renault_arf_vectors[0], &arf_count);
    TEST_ASSERT_NOT_NULL(arf);
    pulse_count = 0;
    for (uint32_t i = 0; i < arf_count; i++) {
        emit(true, arf[i].high_us);
        emit(false, arf[i].low_us);
        if (arf[i].low_us == 1500u)
            break;
    }
    free(arf);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_renault_v1_arf(RENAULT_V1_ARF, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(renault_arf_vectors[0].data,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x35352u | (16u << 24), subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_capture_key2_len(RENAULT_V1_ARF, 0));

    datsun_test_frame(0x12345678416A2A5CULL, 0xE7A210, 125);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_datsun_lada(DATSUN_LADA, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x12345678416A2A5CULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x12345678, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(0xE7A210, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(11, subghz_capture_raw_len(DATSUN_LADA));

    pulse_count = 0;
    for (uint16_t i = 0; i < sizeof(rv4_ok) / sizeof(rv4_ok[0]); i++)
        emit((i & 1u) == 0u, rv4_ok[i]);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_renault_v4(RENAULT_V4, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x12AB34CDE55CB279ULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x37718B, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(3, subghz_capture_key2_len(RENAULT_V4, 0));

    opel_test_wire(0xA71597D768EF12BULL, 1);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_opel_rolling(OPEL_ROLLING, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0xA71597D768EF12BULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x71597D, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x421, subghz_decenc_ctl.n32_rollingcode);

    volvo_press(0x2D376746E42A3386ULL, 24, 15900, 64);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_volvo_s40(VOLVO_S40, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x2D376746E42A3386ULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x0A8ECBB8, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(236, subghz_decenc_ctl.n32_rollingcode);

    uint8_t lexus_frame[256];
    lexus_test_frame(lexus_frame, 2, 0xBD58A18FC3D03C6FULL,
                     0x9DCE65C443419258ULL, 0xAFA69C8B);
    lexus_test_wire(lexus_frame, 1);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_lexus_ux(LEXUS_UX, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0xBD58A18FC3D03C6FULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX64(0x9DCE65C443419258ULL, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_HEX32(0xAFA69C8B, subghz_decenc_ctl.n32_serialnumber);

    psa_two_test_wire(0xCEC, 0xB328FDAEA2033C71ULL, 76, 2500);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_psa_two_button(PSA_TWO_BUTTON, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0xB328FDAEA2033C71ULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0xCEC, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(0x0C, subghz_decenc_ctl.n8_buttonid);

    vw1_test_wire(0x025AE2FE837CEF6CULL, 1);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_vw1(VW_1, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x025AE2FE837CEF6CULL, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x2AA93AC5, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(0x5AE2FE, subghz_decenc_ctl.n32_key2);

    uint8_t ldv_raw[16];
    ldv_test_frame(ldv_raw, 0x01020304, 2, 2, 0x155, 0x123456789A, 0xFF);
    ldv_test_wire(ldv_raw, 250, 16, 60);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_ldv_v0(LDV_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x01020304, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(2, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX16(0x155, subghz_decenc_ctl.n32_rollingcode);

    uint8_t mazda_bits[71];
    mazda_v1_test_frame(mazda_bits, 0x26);
    mazda_v1_test_wire(mazda_bits, 71, 1, false);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_mazda_v1(MAZDA_V1, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0xEC26B01579BDE246ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8(0x45, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_HEX32(44, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(24, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(MAZDA_V1, 0));

    subghz_auto_burst_reset();
    mazda_v1_test_frame(mazda_bits, 0x0A);
    mazda_v1_test_wire(mazda_bits, 71, 1, false);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_mazda_v1(MAZDA_V1, pulse_count));
    TEST_ASSERT_EQUAL_UINT16(MAZDA_V2, subghz_decenc_ctl.ndecodedprotocol);
    TEST_ASSERT_EQUAL_HEX64(0x0AB01579BDE2468AULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT8(63, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_HEX32(0, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX32(0, subghz_decenc_ctl.n32_key2);

    subghz_auto_burst_reset();
    bmw_fzv_test_burst(0x30341026DDF240AFULL, 2);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bmw_fzv(BMW_FZV, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x30341026DDF240AFULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x40, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(64, subghz_decenc_ctl.ndecodedbitlength);

    subghz_auto_burst_reset();
    nissan_v0_test_wire(nissan_v0_test_payload(), 64);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_nissan_v0(NISSAN_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(nissan_v0_test_payload(),
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0, subghz_decenc_ctl.n32_serialnumber);

    subghz_auto_burst_reset();
    uint8_t toyota_bits[69];
    const uint8_t toyota_len = toyota_test_bits(toyota_bits, 0x3F2E5098,
        0x07231804, 0x0B, 0x0F, 4);
    toyota_c_frame(toyota_bits, toyota_len, 8, 8000);
    memmove(pulses, pulses + 1, (pulse_count - 1u) * sizeof(pulses[0]));
    pulse_count--;
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_toyota_foxfw(TOYOTA_FOXFW, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x3F2E50987231804BULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x07231804, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0x0F, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(2, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(TOYOTA_FOXFW, 0));

    subghz_auto_burst_reset();
    uint8_t bmw_bits[80];
    bmw_v2_test_bits(bmw_bits, 0x00CF9A3C5E7F213AULL, 56);
    bmw_v2_test_frame(bmw_bits, 56);
    memmove(pulses + 1, pulses, pulse_count * sizeof(pulses[0]));
    pulses[0].level = true;
    pulses[0].duration = 20;
    pulse_count++;
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bmw_v2(BMW_V2, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x00CF9A3C5E7F213AULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x9A3C5E, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x7F21, subghz_decenc_ctl.n32_rollingcode);

    subghz_auto_burst_reset();
    const uint8_t bmw_v3_len = bmw_v3_test_bits(bmw_bits, 0xCC,
        0x080BFBB3760EBAC0ULL, 0x49, 8);
    bmw_accumulator_test_frame(bmw_bits, bmw_v3_len, 95, 190, 500, 500);
    memmove(pulses + 1, pulses, pulse_count * sizeof(pulses[0]));
    pulses[0].level = true;
    pulses[0].duration = 20;
    pulse_count++;
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bmw_v3(BMW_V3, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x080BFBB3760EBAC0ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x0BFB, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0x08, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT8(0xC0, subghz_decenc_ctl.n32_rollingcode);

    subghz_auto_burst_reset();
    uint8_t audi_bits[97];
    const uint8_t audi_len = audi_c_bits(audi_bits, 0x0C,
        0x0011223344556677ULL, 0x00ABCDEF, 0x5A);
    audi_test_wire(audi_bits, audi_len, 20);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_audi_v3(AUDI_V3, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x0C11223344556677ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX64(0x00ABCDEF5AULL, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(0x0C, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX16(0xCDEF, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(5, subghz_capture_key2_len(AUDI_V3, 0));

    subghz_auto_burst_reset();
    SubGhzKeyParams cas3_params = {0};
    cas3_params.bit_count = 64;
    cas3_params.key_value = 0x0123456789ABCDEFULL;
    SubGhzRawPair cas3_out[198];
    TEST_ASSERT_EQUAL_UINT32(198,
        subghz_bmw_cas3_encode(&cas3_params, cas3_out, 198, 1));
    pulse_count = 0;
    for (uint16_t i = 0; i < 66u; i++) {
        emit(true, cas3_out[i].high_us);
        emit(false, cas3_out[i].low_us);
    }
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_bmw_cas3(BMW_CAS3, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x0123456789ABCDEFULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x01234567, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(8, subghz_capture_key2_len(BMW_CAS3, 0));

    subghz_auto_burst_reset();
    suzuki_test_wire(0x1401ADE9987DE217ULL, 0xC6);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_suzuki_ts002(SUZUKI_TS002, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x1401ADE9987DE217ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0xADE998, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x106, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_capture_key2_len(SUZUKI_TS002, 0));

    uint8_t honda_kr_raw[15];
    honda_kr_frame(honda_kr_raw, 0x21);
    pulse_count = 0;
    honda_kr_wire(honda_kr_raw, 30, 60);
    memmove(pulses, pulses + 1, (pulse_count - 1u) * sizeof(pulses[0]));
    pulse_count--;
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_honda_kr5v2x1x(HONDA_KR5V2X1X, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x62088E12A7C42101ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX64(0x02F3DEADBEEF00ULL |
        ((uint64_t)honda_kr_raw[14]), subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_HEX32(0x8E12A7C4, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x02F3, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(0x21, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT8(7, subghz_capture_key2_len(HONDA_KR5V2X1X, 0));

    uint8_t mic_raw[11];
    mic6sc2_test_frame(mic_raw, 0xCAFE0001, 4, 0, 0x2222);
    pulse_count = 0;
    mic6sc2_wire(mic_raw, 80, 250);
    memmove(pulses, pulses + 1, (pulse_count - 1u) * sizeof(pulses[0]));
    pulse_count--;
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_mic6sc2(MIC6SC2, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x2222, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(80, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(2,
        subghz_capture_key2_len_for_bits(MIC6SC2, 0, 80));

    uint8_t mokka_packet[82];
    uint8_t mokka_row[269];
    opel_mokka_packet(mokka_packet, 1074, 26, 0x0123456789ABCDEFULL);
    opel_mokka_message(mokka_row, mokka_packet, mokka_packet);
    pulse_count = 0;
    opel_mokka_wire(mokka_row, 268);
    memmove(pulses, pulses + 1, (pulse_count - 1u) * sizeof(pulses[0]));
    pulse_count--;
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_opel_mokka(OPEL_MOKKA, pulse_count));
    TEST_ASSERT_EQUAL_UINT16(1074, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(26, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(82, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(3, subghz_capture_key2_len(OPEL_MOKKA, 0));

    uint8_t siemens_raw[12];
    uint8_t siemens_row_bits[180];
    siemens_payload(siemens_raw, 0x8D221B7A, 4, 977, 0xD116471E);
    const uint16_t siemens_bits =
        siemens_row(siemens_row_bits, NULL, 0, siemens_raw, 0);
    pulse_count = 0;
    siemens_wire(siemens_row_bits, siemens_bits);
    memmove(pulses, pulses + 1, (pulse_count - 1u) * sizeof(pulses[0]));
    pulse_count--;
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_siemens_5wy72xx(SIEMENS_5WY72XX, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x8D221B7A, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(977, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_HEX32(0x4716D186, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(4, subghz_capture_key2_len(SIEMENS_5WY72XX, 0));

    uint8_t alps_raw[10];
    alps_frame(alps_raw, 0x13579BDF, 0xE, 3, 0x2468, 0xA);
    pulse_count = 0;
    alps_wire(alps_raw, 76, 500);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_alps_fwb1u545(ALPS_FWB1U545, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x5513579BDFE3E324ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX16(0x68A, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_HEX32(0x13579BDF, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(0x2468, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_UINT8(0xE, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT8(10, subghz_capture_raw_len(ALPS_FWB1U545));

    uint8_t code_row[61];
    code_alarm_row(code_row, 0x657E65FD7CULL, false);
    pulse_count = 0;
    code_alarm_wire(code_row, 60);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_code_alarm(CODE_ALARM_FRDPC2002, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x657E65FD7CULL << 1,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0xB1B988, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(6, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(60, subghz_decenc_ctl.ndecodedbitlength);

    pulse_count = 0;
    astrostart_wire(astrostart_frame(0x2B, 0x3410DE88), 326, 526, 10000, 100);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_astrostart(ASTROSTART_2000, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0x02BD43410DE883ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x3410DE88, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0x2B, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(52, subghz_decenc_ctl.ndecodedbitlength);

    const uint64_t chrysler_packet =
        chrysler_car_packet(0x401A7FED, 0x20, false);
    pulse_count = 0;
    chrysler_car_press(chrysler_packet, 48, chrysler_packet, 48);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_chrysler_car_remote(CHRYSLER_CAR_REMOTE, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(chrysler_packet, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x401A7FED, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(2, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(48, subghz_decenc_ctl.ndecodedbitlength);

    const uint64_t compustar_lock = compustar_frame(0x9EB4, 0x0F);
    pulse_count = 0;
    compustar_press(&compustar_lock, &(uint8_t){35}, 1);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_compustar(COMPUSTAR_1WG3R, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(compustar_lock, subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x9EB4, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(0x0F, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(35, subghz_decenc_ctl.ndecodedbitlength);

    pulse_count = 0;
    audiovox_wire(audiovox_frame(0x2EA9, 1, true), 25);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0,
        subghz_decode_audiovox(AUDIOVOX_PROOE3B, pulse_count));
    TEST_ASSERT_EQUAL_HEX64((0xD15654ULL << 1) | 1u,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0x2EA9, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_UINT8(1, subghz_decenc_ctl.n8_buttonid);
    TEST_ASSERT_EQUAL_UINT16(25, subghz_decenc_ctl.ndecodedbitlength);

    subghz_auto_burst_reset();
    lexus_v0_test_wire(0x13579BDF, 224, 40);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_lexus_v0(LEXUS_V0, pulse_count));
    TEST_ASSERT_EQUAL_HEX32(0x13579BDF, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX64(0xA1B2C3D4E5F60718ULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_UINT16(224, subghz_decenc_ctl.ndecodedbitlength);
    TEST_ASSERT_EQUAL_UINT8(28, subghz_decenc_ctl.capture_frame_len);
    TEST_ASSERT_EQUAL_UINT8(0x13, subghz_decenc_ctl.capture_frame[24]);
    TEST_ASSERT_EQUAL_UINT8(0xDF, subghz_decenc_ctl.capture_frame[27]);

    subghz_auto_burst_reset();
    pulse_count = 0;
    hitag2_wire(0xA1B2C3D4, 5, 679, 0x13579BDF, 240, false, 103, 0);
    copy_to_adapter();
    TEST_ASSERT_EQUAL_UINT8(0, subghz_decode_hitag2_rke(HITAG2_RKE, pulse_count));
    TEST_ASSERT_EQUAL_HEX64(0xA1B2C3D45A9C4D5EULL,
                            subghz_decenc_ctl.n64_decodedvalue);
    TEST_ASSERT_EQUAL_HEX32(0xA1B2C3D4, subghz_decenc_ctl.n32_serialnumber);
    TEST_ASSERT_EQUAL_HEX16(679, subghz_decenc_ctl.n32_rollingcode);
    TEST_ASSERT_EQUAL_HEX64(0xE113579BDFULL, subghz_decenc_ctl.n32_key2);
    TEST_ASSERT_EQUAL_UINT8(5, subghz_capture_key2_len(HITAG2_RKE, 0));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_renault_valid_frame_and_fields);
    RUN_TEST(test_renault_rejections_and_repeated_copies);
    RUN_TEST(test_isuzu_requires_matching_nearby_copy);
    RUN_TEST(test_isuzu_rejections);
    RUN_TEST(test_renault_one_button_exact_tx_rx);
    RUN_TEST(test_isuzu_static_exact_tx_rx);
    RUN_TEST(test_kia_mobis_sync_and_polarity);
    RUN_TEST(test_kia_mobis_rejections);
    RUN_TEST(test_kia_denso_identical_copy_gate);
    RUN_TEST(test_kia_denso_five_copies_and_mismatch);
    RUN_TEST(test_kia_forte_repeat_gate_and_fields);
    RUN_TEST(test_kia_forte_rejections);
    RUN_TEST(test_kia_mobis_exact_tx_rx);
    RUN_TEST(test_kia_denso_exact_tx_rx);
    RUN_TEST(test_kia_forte_exact_tx_rx);
    RUN_TEST(test_gm_rfa_fields_and_skew);
    RUN_TEST(test_gm_rfa_rejections);
    RUN_TEST(test_gm_rfa_exact_tx_rx);
    RUN_TEST(test_subaru_v1_tx_rx_and_counter_wrap);
    RUN_TEST(test_subaru_v2_fields_and_twin_sync);
    RUN_TEST(test_subaru_v2_rejections);
    RUN_TEST(test_subaru_v2_exact_tx_rx);
    RUN_TEST(test_isuzu_rolling_fields_and_copies);
    RUN_TEST(test_isuzu_rolling_skew_and_mismatch);
    RUN_TEST(test_isuzu_rolling_exact_tx_rx);
    RUN_TEST(test_mitsubishi_v0_reference_frame);
    RUN_TEST(test_mitsubishi_v0_uniform_rejection);
    RUN_TEST(test_mitsubishi_v0_raw_replay);
    RUN_TEST(test_opel_v0_width_frames);
    RUN_TEST(test_opel_v0_rejects_uniform);
    RUN_TEST(test_opel_v0_exact_tx_rx);
    RUN_TEST(test_chevrolet_v0_fields_and_skew);
    RUN_TEST(test_chevrolet_v0_rejections);
    RUN_TEST(test_chevrolet_v0_exact_tx_rx);
    RUN_TEST(test_porsche_cayenne_tx_rx_and_counter_recovery);
    RUN_TEST(test_bmw_tx_preserves_counter_and_hop);
    RUN_TEST(test_mazda_siemens_tx_rx_reference);
    RUN_TEST(test_sheriff_cfm_models_and_tx);
    RUN_TEST(test_honda_v5_standard_and_bad_crc);
    RUN_TEST(test_honda_v5_alternate);
    RUN_TEST(test_honda_v5_standard_exact_tx_rx);
    RUN_TEST(test_honda_v5_alternate_exact_tx_rx);
    RUN_TEST(test_mercedes_v0_replay_and_unlock_followup);
    RUN_TEST(test_opel_v1_xtea_and_bad_tail);
    RUN_TEST(test_opel_v1_exact_tx_rx);
    RUN_TEST(test_gm_replay_and_checksum);
    RUN_TEST(test_mercedes_v1_tx_rx_fields);
    RUN_TEST(test_tesla_charge_five_copy_tx_rx);
    RUN_TEST(test_nidec_rke_reference_and_sanity);
    RUN_TEST(test_nidec_rke_exact_tx_rx);
    RUN_TEST(test_renault_v2_oracle_and_bad_sync);
    RUN_TEST(test_renault_v2_exact_tx_rx);
    RUN_TEST(test_hyundai_kia_rio_tx_rx_and_field_overrides);
    RUN_TEST(test_hyundai_kia_rio_rejections);
    RUN_TEST(test_santa_fe_tx_rx_and_field_overrides);
    RUN_TEST(test_santa_fe_rejections);
    RUN_TEST(test_vag_polo_reference_and_atlas_buttons);
    RUN_TEST(test_vag_polo_rejections);
    RUN_TEST(test_vag_polo_exact_tx_rx);
    RUN_TEST(test_ducato_v0_reference_and_crc_status);
    RUN_TEST(test_ducato_v0_rejections);
    RUN_TEST(test_ducato_v0_exact_tx_rx);
    RUN_TEST(test_honda_v6_tx_rx_skew_and_damage);
    RUN_TEST(test_honda_v6_foxfw_key_conversion);
    RUN_TEST(test_honda_v4_reference_and_early_completion);
    RUN_TEST(test_honda_v4_rejections);
    RUN_TEST(test_honda_v4_exact_tx_rx);
    RUN_TEST(test_honda_v7_reference_frame);
    RUN_TEST(test_honda_v7_rejections);
    RUN_TEST(test_honda_v7_exact_tx_rx);
    RUN_TEST(test_honda_v9_polarities_and_crc_lengths);
    RUN_TEST(test_honda_v9_rejections);
    RUN_TEST(test_honda_v9_exact_tx_rx);
    RUN_TEST(test_honda_v2_v3_reference_frames);
    RUN_TEST(test_honda_v2_v3_rejections);
    RUN_TEST(test_honda_v2_v3_exact_tx_rx);
    RUN_TEST(test_continental_exact_tx_rx);
    RUN_TEST(test_continental_reference_and_copies);
    RUN_TEST(test_continental_rejections_and_button_zero);
    RUN_TEST(test_honda_v10_reference_and_short_frame);
    RUN_TEST(test_honda_v10_gating_and_continental_suppression);
    RUN_TEST(test_honda_v10_exact_tx_rx);
    RUN_TEST(test_mitsubishi_v1_reference_and_any_fob);
    RUN_TEST(test_mitsubishi_v1_rejections_and_noise_recovery);
    RUN_TEST(test_mitsubishi_v1_same_frame_tx_rx);
    RUN_TEST(test_mazda_v2_next_key_oracle);
    RUN_TEST(test_mazda_v2_reference_rx_and_rejections);
    RUN_TEST(test_mazda_v2_tx_rx_and_fields);
    RUN_TEST(test_renault_arf_oracle_tx_rx);
    RUN_TEST(test_renault_arf_gates_and_capacity);
    RUN_TEST(test_datsun_lada_anchor_and_rolling_tx);
    RUN_TEST(test_datsun_lada_rejections_and_preamble_gate);
    RUN_TEST(test_renault_v4_oracle_and_rejections);
    RUN_TEST(test_renault_v4_exact_tx_rx);
    RUN_TEST(test_opel_rolling_reference_and_held);
    RUN_TEST(test_opel_rolling_next_press_tx_rx);
    RUN_TEST(test_volvo_s40_reference_and_rule);
    RUN_TEST(test_volvo_s40_gates);
    RUN_TEST(test_volvo_s40_exact_tx_rx);
    RUN_TEST(test_lexus_ux_reference_polarity_and_skew);
    RUN_TEST(test_lexus_ux_gate_damage);
    RUN_TEST(test_lexus_ux_exact_tx_rx);
    RUN_TEST(test_psa_two_button_reference_and_replay);
    RUN_TEST(test_psa_two_button_raw_replay_and_gates);
    RUN_TEST(test_vw1_reference_and_next_state);
    RUN_TEST(test_vw1_custom_tx_rx);
    RUN_TEST(test_ldv_v0_reference_and_timing);
    RUN_TEST(test_ldv_v0_rejections);
    RUN_TEST(test_ldv_v0_exact_tx_rx);
    RUN_TEST(test_lexus_v0_reference_and_complement);
    RUN_TEST(test_lexus_v0_rejections);
    RUN_TEST(test_lexus_v0_exact_tx_rx);
    RUN_TEST(test_mazda_v1_oracle_and_delegation);
    RUN_TEST(test_mazda_v1_replay_and_rejections);
    RUN_TEST(test_bmw_fzv_confirmation_and_fields);
    RUN_TEST(test_bmw_fzv_rejections_and_new_press);
    RUN_TEST(test_bmw_fzv_exact_tx_rx);
    RUN_TEST(test_nissan_v0_reference_and_dedup);
    RUN_TEST(test_nissan_v0_rejections);
    RUN_TEST(test_nissan_v0_exact_tx_rx);
    RUN_TEST(test_toyota_foxfw_reference_variants);
    RUN_TEST(test_toyota_foxfw_rejections);
    RUN_TEST(test_toyota_foxfw_frame_restarts);
    RUN_TEST(test_toyota_foxfw_exact_tx_rx);
    RUN_TEST(test_bmw_v2_reference_frames);
    RUN_TEST(test_bmw_v2_exact_tx_rx);
    RUN_TEST(test_bmw_v2_rejections);
    RUN_TEST(test_bmw_v3_reference_and_xor);
    RUN_TEST(test_bmw_v3_rejections_and_flush);
    RUN_TEST(test_bmw_v3_cas3_counter_primitive);
    RUN_TEST(test_bmw_v3_keyed_tx_rx);
    RUN_TEST(test_audi_v3_foxfw_reference);
    RUN_TEST(test_audi_v3_foxfw_rejections);
    RUN_TEST(test_audi_v3_bcm2_layouts);
    RUN_TEST(test_audi_v3_bcm2_rejections);
    RUN_TEST(test_audi_v3_keyed_tx_rx);
    RUN_TEST(test_bmw_cas3_reference_frames);
    RUN_TEST(test_bmw_cas3_rejections);
    RUN_TEST(test_bmw_cas3_exact_replay);
    RUN_TEST(test_suzuki_ts002_reference_and_skew);
    RUN_TEST(test_suzuki_ts002_rejections);
    RUN_TEST(test_suzuki_ts002_next_press_tx_rx);
    RUN_TEST(test_honda_kr5v2x1x_exact_tx_rx);
    RUN_TEST(test_honda_kr5v2x1x_reference_events);
    RUN_TEST(test_honda_kr5v2x1x_rejections);
    RUN_TEST(test_honda_kr5v2x1x_honda_v5_priority);
    RUN_TEST(test_mic6sc2_reference_events_and_copies);
    RUN_TEST(test_mic6sc2_lengths_and_rejections);
    RUN_TEST(test_mic6sc2_exact_tx_rx);
    RUN_TEST(test_opel_mokka_exact_tx_rx);
    RUN_TEST(test_opel_mokka_documented_and_variants);
    RUN_TEST(test_opel_mokka_rejections);
    RUN_TEST(test_siemens_5wy72xx_recorded_frame_and_buttons);
    RUN_TEST(test_siemens_5wy72xx_gates_and_rejections);
    RUN_TEST(test_siemens_5wy72xx_exact_tx_rx);
    RUN_TEST(test_alps_fwb1u545_buttons_and_timing);
    RUN_TEST(test_alps_fwb1u545_rejections);
    RUN_TEST(test_alps_fwb1u545_exact_tx_rx);
    RUN_TEST(test_code_alarm_recorded_lock_and_buttons);
    RUN_TEST(test_code_alarm_exact_tx_rx);
    RUN_TEST(test_code_alarm_rejections);
    RUN_TEST(test_astrostart_recorded_frame_and_buttons);
    RUN_TEST(test_astrostart_gap_windows_and_rejections);
    RUN_TEST(test_astrostart_three_copy_tx_rx);
    RUN_TEST(test_chrysler_car_recorded_two_packet_press);
    RUN_TEST(test_chrysler_car_button_and_multipress_rules);
    RUN_TEST(test_chrysler_car_exact_tx_rx);
    RUN_TEST(test_chrysler_car_rejections_and_row_recovery);
    RUN_TEST(test_compustar_recorded_lock_and_duplicate_suppression);
    RUN_TEST(test_compustar_secondary_mode_batches);
    RUN_TEST(test_compustar_rejections_and_split_points);
    RUN_TEST(test_compustar_three_copy_tx_rx);
    RUN_TEST(test_audiovox_recorded_lock_and_rtl433_pulses);
    RUN_TEST(test_audiovox_buttons_and_rejections);
    RUN_TEST(test_audiovox_three_copy_tx_rx);
    RUN_TEST(test_hitag2_rke_rates_polarity_and_fields);
    RUN_TEST(test_hitag2_rke_recovery_request);
    RUN_TEST(test_hitag2_rke_keyed_tx_and_rejections);
    RUN_TEST(test_hitag2_rke_rejections);
    RUN_TEST(test_registry_adapters_and_capture_width);
    return UNITY_END();
}
