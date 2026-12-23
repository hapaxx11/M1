/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_auto_burst.h"
#include "subghz_subaru_v1.h"
#include "subghz_subaru_v2.h"
#include "subghz_mitsubishi_v0.h"
#include "subghz_opel_v0.h"
#include "subghz_porsche_cayenne.h"
#include "subghz_bmw.h"
#include "subghz_mazda_siemens.h"
#include "subghz_sheriff_cfm.h"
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
#include "subghz_mazda_v1.h"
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
#include <string.h>

#define RENAULT_ONE_BUTTON_TE 473u
#define ISUZU_STATIC_TE 523u
#define KIA_MOBIS_TE 195u
#define KIA_DENSO_TE 175u
#define KIA_FORTE_TE 490u

static RenaultOneButtonDecoder renault_decoder;
static IsuzuStaticDecoder isuzu_decoder;
static KiaMobisDecoder mobis_decoder;
static KiaDensoDecoder denso_decoder;
static KiaForteDecoder forte_decoder;
static GmRfaDecoder gm_decoder;
static SubGhzSubaruV1Decoder subaru_decoder;
static SubGhzSubaruV2Decoder subaru_v2_decoder;
static IsuzuRollingDecoder isuzu_rolling_decoder;
static SubGhzMitsubishiV0Decoder mitsubishi_decoder;
static SubGhzOpelV0Decoder opel_decoder;
static ChevroletV0Decoder chevrolet_decoder;
static SubGhzPorscheDecoder porsche_decoder;
static SubGhzBmwDecoder bmw_decoder;
static SubGhzMazdaSiemensDecoder mazda_decoder;
static SubGhzSheriffDecoder sheriff_decoder;
static SubGhzHondaV5Decoder honda_v5_decoder;
static SubGhzMercedesDecoder mercedes_decoder;
static SubGhzOpelV1Decoder opel_v1_decoder;
static SubGhzGmDecoder gm_ppm_decoder;
static SubGhzMercedesV1Decoder mercedes_v1_decoder;
static SubGhzTeslaDecoder tesla_decoder;
static SubGhzNidecDecoder nidec_decoder;
static SubGhzRenaultV2Decoder renault_v2_decoder;
static SubGhzHyundaiKiaRioDecoder rio_decoder;
static SubGhzSantaFeDecoder santa_fe_decoder;
static SubGhzVagPoloDecoder vag_polo_decoder;
static SubGhzDucatoV0Decoder ducato_decoder;
static SubGhzHondaV6Decoder honda_v6_decoder;
static SubGhzHondaV4Decoder honda_v4_decoder;
static SubGhzHondaV7Decoder honda_v7_decoder;
static SubGhzHondaV9Decoder honda_v9_decoder;
static SubGhzHondaV2V3Decoder honda_v2_v3_decoder;
static SubGhzContinentalDecoder continental_decoder;
static SubGhzHondaV10Decoder honda_v10_decoder;
static SubGhzMitsubishiV1Decoder mitsubishi_v1_decoder;
static SubGhzMazdaV2Decoder mazda_v2_decoder;
static SubGhzMazdaV1Decoder mazda_v1_decoder;
static SubGhzRenaultV1ArfDecoder renault_v1_arf_decoder;
static SubGhzDatsunLadaDecoder datsun_lada_decoder;
static SubGhzRenaultV4Decoder renault_v4_decoder;
static SubGhzOpelRollingDecoder opel_rolling_decoder;
static SubGhzVolvoS40Decoder volvo_s40_decoder;
static SubGhzLexusUxDecoder lexus_ux_decoder;
static SubGhzPsaTwoButtonDecoder psa_two_button_decoder;
static SubGhzVw1Decoder vw1_decoder;
static SubGhzLdvV0Decoder ldv_v0_decoder;
static SubGhzLexusV0Decoder lexus_v0_decoder;
static SubGhzBmwFzvDecoder bmw_fzv_decoder;
static SubGhzNissanV0Decoder nissan_v0_decoder;
static SubGhzToyotaFoxfwDecoder toyota_foxfw_decoder;
static SubGhzBmwV2Decoder bmw_v2_decoder;
static SubGhzBmwV3Decoder bmw_v3_decoder;
static SubGhzAudiV3Decoder audi_v3_decoder;
static SubGhzBmwCas3Decoder bmw_cas3_decoder;
static SubGhzSuzukiTs002Decoder suzuki_ts002_decoder;
static SubGhzHondaKr5v2x1xDecoder honda_kr5v2x1x_decoder;
static SubGhzMic6sc2Decoder mic6sc2_decoder;
static SubGhzOpelMokkaDecoder opel_mokka_decoder;
static SubGhzSiemens5wy72xxDecoder siemens_5wy72xx_decoder;
static SubGhzAlpsFwb1u545Decoder alps_fwb1u545_decoder;
static SubGhzCodeAlarmDecoder code_alarm_decoder;
static SubGhzAstrostartDecoder astrostart_decoder;
static SubGhzChryslerCarDecoder chrysler_car_decoder;
static SubGhzCompustarDecoder compustar_decoder;
static SubGhzAudiovoxDecoder audiovox_decoder;
static SubGhzHitag2RkeDecoder hitag2_rke_decoder;
static bool initialized;

static void auto_burst_init(void)
{
    if (initialized)
        return;
    renault_one_button_init(&renault_decoder);
    isuzu_static_init(&isuzu_decoder);
    kia_mobis_init(&mobis_decoder);
    kia_denso_init(&denso_decoder);
    kia_forte_init(&forte_decoder);
    gm_rfa_init(&gm_decoder);
    subghz_subaru_v1_init(&subaru_decoder);
    subghz_subaru_v2_init(&subaru_v2_decoder);
    isuzu_rolling_init(&isuzu_rolling_decoder);
    subghz_mitsubishi_v0_init(&mitsubishi_decoder);
    subghz_opel_v0_init(&opel_decoder);
    chevrolet_v0_init(&chevrolet_decoder);
    subghz_porsche_init(&porsche_decoder);
    subghz_bmw_init(&bmw_decoder);
    subghz_mazda_siemens_init(&mazda_decoder);
    subghz_sheriff_init(&sheriff_decoder);
    subghz_honda_v5_init(&honda_v5_decoder);
    subghz_mercedes_init(&mercedes_decoder);
    subghz_opel_v1_init(&opel_v1_decoder);
    subghz_gm_init(&gm_ppm_decoder);
    subghz_mercedes_v1_init(&mercedes_v1_decoder);
    subghz_tesla_init(&tesla_decoder);
    subghz_nidec_init(&nidec_decoder);
    subghz_renault_v2_init(&renault_v2_decoder);
    subghz_hyundai_kia_rio_init(&rio_decoder);
    subghz_santa_fe_init(&santa_fe_decoder);
    subghz_vag_polo_init(&vag_polo_decoder);
    subghz_ducato_v0_init(&ducato_decoder);
    subghz_honda_v6_init(&honda_v6_decoder);
    subghz_honda_v4_init(&honda_v4_decoder);
    subghz_honda_v7_init(&honda_v7_decoder);
    subghz_honda_v9_init(&honda_v9_decoder);
    subghz_honda_v2_v3_init(&honda_v2_v3_decoder);
    subghz_continental_init(&continental_decoder);
    subghz_honda_v10_init(&honda_v10_decoder);
    subghz_mitsubishi_v1_init(&mitsubishi_v1_decoder);
    subghz_mazda_v2_init(&mazda_v2_decoder);
    subghz_mazda_v1_init(&mazda_v1_decoder);
    subghz_renault_v1_arf_init(&renault_v1_arf_decoder);
    subghz_datsun_lada_init(&datsun_lada_decoder);
    subghz_renault_v4_init(&renault_v4_decoder);
    subghz_opel_rolling_init(&opel_rolling_decoder);
    subghz_volvo_s40_init(&volvo_s40_decoder);
    subghz_lexus_ux_init(&lexus_ux_decoder);
    subghz_psa_two_button_init(&psa_two_button_decoder);
    subghz_vw1_init(&vw1_decoder);
    subghz_ldv_v0_init(&ldv_v0_decoder);
    subghz_lexus_v0_init(&lexus_v0_decoder);
    subghz_bmw_fzv_init(&bmw_fzv_decoder);
    subghz_nissan_v0_init(&nissan_v0_decoder);
    subghz_toyota_foxfw_init(&toyota_foxfw_decoder);
    subghz_bmw_v2_init(&bmw_v2_decoder);
    subghz_bmw_v3_init(&bmw_v3_decoder);
    subghz_audi_v3_init(&audi_v3_decoder);
    subghz_bmw_cas3_reset(&bmw_cas3_decoder);
    subghz_suzuki_ts002_init(&suzuki_ts002_decoder);
    subghz_honda_kr5v2x1x_init(&honda_kr5v2x1x_decoder);
    subghz_mic6sc2_init(&mic6sc2_decoder);
    subghz_opel_mokka_init(&opel_mokka_decoder);
    subghz_siemens_5wy72xx_init(&siemens_5wy72xx_decoder);
    subghz_alps_fwb1u545_init(&alps_fwb1u545_decoder);
    subghz_code_alarm_init(&code_alarm_decoder);
    subghz_astrostart_init(&astrostart_decoder);
    subghz_chrysler_car_init(&chrysler_car_decoder);
    subghz_compustar_init(&compustar_decoder);
    subghz_audiovox_init(&audiovox_decoder);
    subghz_hitag2_rke_init(&hitag2_rke_decoder);
    initialized = true;
}

void subghz_auto_burst_reset(void)
{
    renault_one_button_init(&renault_decoder);
    isuzu_static_init(&isuzu_decoder);
    kia_mobis_init(&mobis_decoder);
    kia_denso_init(&denso_decoder);
    kia_forte_init(&forte_decoder);
    gm_rfa_init(&gm_decoder);
    subghz_subaru_v1_init(&subaru_decoder);
    subghz_subaru_v2_init(&subaru_v2_decoder);
    isuzu_rolling_init(&isuzu_rolling_decoder);
    subghz_mitsubishi_v0_init(&mitsubishi_decoder);
    subghz_opel_v0_init(&opel_decoder);
    chevrolet_v0_init(&chevrolet_decoder);
    subghz_porsche_init(&porsche_decoder);
    subghz_bmw_init(&bmw_decoder);
    subghz_mazda_siemens_init(&mazda_decoder);
    subghz_sheriff_init(&sheriff_decoder);
    subghz_honda_v5_init(&honda_v5_decoder);
    subghz_mercedes_init(&mercedes_decoder);
    subghz_opel_v1_init(&opel_v1_decoder);
    subghz_gm_init(&gm_ppm_decoder);
    subghz_mercedes_v1_init(&mercedes_v1_decoder);
    subghz_tesla_init(&tesla_decoder);
    subghz_nidec_init(&nidec_decoder);
    subghz_renault_v2_init(&renault_v2_decoder);
    subghz_hyundai_kia_rio_init(&rio_decoder);
    subghz_santa_fe_init(&santa_fe_decoder);
    subghz_vag_polo_init(&vag_polo_decoder);
    subghz_ducato_v0_init(&ducato_decoder);
    subghz_honda_v6_init(&honda_v6_decoder);
    subghz_honda_v4_init(&honda_v4_decoder);
    subghz_honda_v7_init(&honda_v7_decoder);
    subghz_honda_v9_init(&honda_v9_decoder);
    subghz_honda_v2_v3_init(&honda_v2_v3_decoder);
    subghz_continental_init(&continental_decoder);
    subghz_honda_v10_init(&honda_v10_decoder);
    subghz_mitsubishi_v1_init(&mitsubishi_v1_decoder);
    subghz_mazda_v2_init(&mazda_v2_decoder);
    subghz_mazda_v1_init(&mazda_v1_decoder);
    subghz_renault_v1_arf_reset(&renault_v1_arf_decoder);
    subghz_datsun_lada_init(&datsun_lada_decoder);
    subghz_renault_v4_init(&renault_v4_decoder);
    subghz_opel_rolling_init(&opel_rolling_decoder);
    subghz_volvo_s40_init(&volvo_s40_decoder);
    subghz_lexus_ux_init(&lexus_ux_decoder);
    subghz_psa_two_button_init(&psa_two_button_decoder);
    subghz_vw1_init(&vw1_decoder);
    subghz_ldv_v0_init(&ldv_v0_decoder);
    subghz_lexus_v0_reset(&lexus_v0_decoder);
    subghz_bmw_fzv_init(&bmw_fzv_decoder);
    subghz_nissan_v0_init(&nissan_v0_decoder);
    subghz_toyota_foxfw_reset(&toyota_foxfw_decoder);
    subghz_bmw_v2_init(&bmw_v2_decoder);
    subghz_bmw_v3_init(&bmw_v3_decoder);
    subghz_audi_v3_init(&audi_v3_decoder);
    subghz_bmw_cas3_reset(&bmw_cas3_decoder);
    subghz_suzuki_ts002_init(&suzuki_ts002_decoder);
    subghz_honda_kr5v2x1x_init(&honda_kr5v2x1x_decoder);
    subghz_mic6sc2_init(&mic6sc2_decoder);
    subghz_opel_mokka_init(&opel_mokka_decoder);
    subghz_siemens_5wy72xx_init(&siemens_5wy72xx_decoder);
    subghz_alps_fwb1u545_init(&alps_fwb1u545_decoder);
    subghz_code_alarm_init(&code_alarm_decoder);
    subghz_astrostart_init(&astrostart_decoder);
    subghz_chrysler_car_init(&chrysler_car_decoder);
    subghz_compustar_init(&compustar_decoder);
    subghz_audiovox_init(&audiovox_decoder);
    subghz_hitag2_rke_init(&hitag2_rke_decoder);
    initialized = true;
}

static uint8_t publish(uint16_t protocol, const SubGhzAutoBurstSignal *signal,
                       uint16_t delay)
{
    subghz_decenc_ctl.n64_decodedvalue = signal->data;
    subghz_decenc_ctl.n32_key2 = signal->key2;
    subghz_decenc_ctl.n32_serialnumber = signal->serial;
    subghz_decenc_ctl.n32_rollingcode = signal->counter;
    subghz_decenc_ctl.n8_buttonid = signal->button;
    subghz_decenc_ctl.ndecodedbitlength = signal->bit_count;
    subghz_decenc_ctl.ndecodeddelay = delay;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
    return 0;
}

uint8_t subghz_decode_renault_one_button(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (renault_one_button_feed(&renault_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, RENAULT_ONE_BUTTON_TE);
    }
    return 1;
}

uint8_t subghz_decode_isuzu_static(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (isuzu_static_feed(&isuzu_decoder, (i & 1u) == 0u,
                              subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, ISUZU_STATIC_TE);
    }
    return 1;
}

uint8_t subghz_decode_kia_mobis(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (kia_mobis_feed(&mobis_decoder, (i & 1u) == 0u,
                           subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, KIA_MOBIS_TE);
    }
    return 1;
}

uint8_t subghz_decode_kia_denso(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (kia_denso_feed(&denso_decoder, (i & 1u) == 0u,
                           subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, KIA_DENSO_TE);
    }
    return 1;
}

uint8_t subghz_decode_kia_forte(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (kia_forte_feed(&forte_decoder, (i & 1u) == 0u,
                           subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, KIA_FORTE_TE);
    }
    return 1;
}

uint8_t subghz_decode_gm_rfa(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (gm_rfa_feed(&gm_decoder, (i & 1u) == 0u,
                        subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, 118);
    }
    return 1;
}

uint8_t subghz_decode_subaru_v1(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSubaruV1Signal signal;
        if (!subghz_subaru_v1_feed(&subaru_decoder, (i & 1u) == 0u,
                                   subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 56;
        subghz_decenc_ctl.ndecodeddelay = 122;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_subaru_v2(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSubaruV2Signal signal;
        if (!subghz_subaru_v2_feed(&subaru_v2_decoder, (i & 1u) == 0u,
                                   subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 128;
        subghz_decenc_ctl.ndecodeddelay = 700;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_isuzu_rolling(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (isuzu_rolling_feed(&isuzu_rolling_decoder, (i & 1u) == 0u,
                               subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, 406);
    }
    return 1;
}

uint8_t subghz_decode_mitsubishi_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMitsubishiV0Signal signal;
        if (!subghz_mitsubishi_v0_feed(&mitsubishi_decoder, (i & 1u) == 0u,
                                       subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 96;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_opel_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzOpelV0Signal signal;
        if (!subghz_opel_v0_feed(&opel_decoder, (i & 1u) == 0u,
                                 subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 830;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_chevrolet_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (chevrolet_v0_feed(&chevrolet_decoder, (i & 1u) == 0u,
                              subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, 120);
    }
    return 1;
}

uint8_t subghz_decode_porsche_cayenne(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzPorscheSignal signal;
        if (!subghz_porsche_feed(&porsche_decoder, (i & 1u) == 0u,
                                 subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 1680;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_bmw(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwSignal signal;
        if (!subghz_bmw_feed(&bmw_decoder, (i & 1u) == 0u,
                             subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 128;
        subghz_decenc_ctl.ndecodeddelay = 62;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_mazda_siemens(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMazdaSiemensSignal signal;
        if (!subghz_mazda_siemens_feed(&mazda_decoder, (i & 1u) == 0u,
                                       subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_sheriff_cfm(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSheriffSignal signal;
        if (!subghz_sheriff_feed(&sheriff_decoder, (i & 1u) == 0u,
                                 subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 400;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_honda_v5(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV5Signal signal;
        if (!subghz_honda_v5_feed(&honda_v5_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 63;
        subghz_decenc_ctl.capture_frame_len = signal.bit_count == 168u ? 6u : 0u;
        if (signal.bit_count == 168u)
            memcpy(subghz_decenc_ctl.capture_frame, signal.tail, 6u);
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_honda_kr5v2x1x(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaKr5v2x1xSignal signal;
        if (!subghz_honda_kr5v2x1x_feed(&honda_kr5v2x1x_decoder, (i & 1u) == 0u,
                                        subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 120;
        subghz_decenc_ctl.ndecodeddelay = 60;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_mic6sc2(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMic6sc2Signal signal;
        if (!subghz_mic6sc2_feed(&mic6sc2_decoder, (i & 1u) == 0u,
                                 subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_opel_mokka(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzOpelMokkaSignal signal;
        if (!subghz_opel_mokka_feed(&opel_mokka_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 82;
        subghz_decenc_ctl.ndecodeddelay = 100;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_siemens_5wy72xx(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSiemens5wy72xxSignal signal;
        if (!subghz_siemens_5wy72xx_feed(&siemens_5wy72xx_decoder, (i & 1u) == 0u,
                                         subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 96;
        subghz_decenc_ctl.ndecodeddelay = 220;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_alps_fwb1u545(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAlpsFwb1u545Signal signal;
        if (!subghz_alps_fwb1u545_feed(&alps_fwb1u545_decoder, (i & 1u) == 0u,
                                       subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 76;
        subghz_decenc_ctl.ndecodeddelay = 500;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_code_alarm(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzCodeAlarmSignal signal;
        if (!subghz_code_alarm_feed(&code_alarm_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 60;
        subghz_decenc_ctl.ndecodeddelay = 550;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_astrostart(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAstrostartSignal signal;
        if (!subghz_astrostart_feed(&astrostart_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 52;
        subghz_decenc_ctl.ndecodeddelay = 326;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_chrysler_car_remote(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzChryslerCarSignal signal;
        if (!subghz_chrysler_car_feed(&chrysler_car_decoder, (i & 1u) == 0u,
                                      subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 48;
        subghz_decenc_ctl.ndecodeddelay = 350;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_compustar(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzCompustarSignal signal;
        if (!subghz_compustar_feed(&compustar_decoder, (i & 1u) == 0u,
                                   subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 35;
        subghz_decenc_ctl.ndecodeddelay = 708;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_audiovox(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAudiovoxSignal signal;
        if (!subghz_audiovox_feed(&audiovox_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 25;
        subghz_decenc_ctl.ndecodeddelay = 445;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_hitag2_rke(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHitag2RkeSignal signal;
        if (!subghz_hitag2_rke_feed(&hitag2_rke_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 103;
        subghz_decenc_ctl.ndecodeddelay = 240;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_mercedes_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMercedesSignal signal;
        if (!subghz_mercedes_feed(&mercedes_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 112;
        subghz_decenc_ctl.ndecodeddelay = 500;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_opel_v1(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzOpelV1Signal signal;
        if (!subghz_opel_v1_feed(&opel_v1_decoder, (i & 1u) == 0u,
                                 subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 93;
        subghz_decenc_ctl.ndecodeddelay = 120;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_gm(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzGmSignal signal;
        if (!subghz_gm_feed(&gm_ppm_decoder, (i & 1u) == 0u,
                            subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 112;
        subghz_decenc_ctl.ndecodeddelay = 300;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_mercedes_v1(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMercedesV1Signal signal;
        if (!subghz_mercedes_v1_feed(&mercedes_v1_decoder, (i & 1u) == 0u,
                                     subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 122;
        subghz_decenc_ctl.ndecodeddelay = 50;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_tesla_charge(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        if (!subghz_tesla_feed(&tesla_decoder, (i & 1u) == 0u,
                               subghz_decenc_ctl.pulse_times[i]))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = 0x00036B5564C725E6ULL;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 50;
        subghz_decenc_ctl.ndecodeddelay = 400;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_nidec_rke(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzNidecSignal signal;
        if (!subghz_nidec_feed(&nidec_decoder, (i & 1u) == 0u,
                               subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.security;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_renault_v2(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzRenaultV2Signal signal;
        if (!subghz_renault_v2_feed(&renault_v2_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 82;
        subghz_decenc_ctl.ndecodeddelay = 230;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_hyundai_kia_rio(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHyundaiKiaRioSignal signal;
        if (!subghz_hyundai_kia_rio_feed(&rio_decoder, (i & 1u) == 0u,
                                         subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 312;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_santa_fe(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSantaFeSignal signal;
        if (!subghz_santa_fe_feed(&santa_fe_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 80;
        subghz_decenc_ctl.ndecodeddelay = 125;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_vag_polo(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzVagPoloSignal signal;
        if (!subghz_vag_polo_feed(&vag_polo_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.header;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 80;
        subghz_decenc_ctl.ndecodeddelay = 300;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_ducato_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzDucatoV0Signal signal;
        if (!subghz_ducato_v0_feed(&ducato_decoder, (i & 1u) == 0u,
                                   subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.crc;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 71;
        subghz_decenc_ctl.ndecodeddelay = 200;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_honda_v6(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        uint64_t data;
        if (!subghz_honda_v6_feed(&honda_v6_decoder,
                                  subghz_decenc_ctl.pulse_times[i], &data))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 800;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_honda_v4(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV4Signal signal;
        if (!subghz_honda_v4_feed(&honda_v4_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 51;
        subghz_decenc_ctl.ndecodeddelay = 750;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_honda_v7(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV7Signal signal;
        if (!subghz_honda_v7_feed(&honda_v7_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 88;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_honda_v9(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV9Signal signal;
        if (!subghz_honda_v9_feed(&honda_v9_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 63;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_honda_v2_v3(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV2V3Signal signal;
        if (!subghz_honda_v2_v3_feed(&honda_v2_v3_decoder, (i & 1u) == 0u,
                                     subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = signal.bit_count == 148u ? 96 : 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        if (signal.bit_count == 120u) {
            memcpy(subghz_decenc_ctl.capture_frame, signal.raw, sizeof(signal.raw));
            subghz_decenc_ctl.capture_frame_len = sizeof(signal.raw);
        }
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_continental(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzContinentalSignal signal;
        if (!subghz_continental_feed(&continental_decoder, (i & 1u) == 0u,
                                     subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 112;
        subghz_decenc_ctl.ndecodeddelay = 100;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    SubGhzContinentalSignal signal;
    if (!subghz_continental_flush(&continental_decoder, &signal))
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_key2 = signal.extra;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = signal.counter;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = 112;
    subghz_decenc_ctl.ndecodeddelay = 100;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
    return 0;
}

uint8_t subghz_decode_honda_v10(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzHondaV10Signal signal;
        if (!subghz_honda_v10_feed(&honda_v10_decoder, (i & 1u) == 0u,
                                   subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 96;
        subghz_decenc_ctl.ndecodeddelay = 104;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_mitsubishi_v1(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMitsubishiV1Signal signal;
        if (!subghz_mitsubishi_v1_feed(&mitsubishi_v1_decoder, (i & 1u) == 0u,
                                       subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.hop;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 96;
        subghz_decenc_ctl.ndecodeddelay = 200;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_mazda_v2(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMazdaV2Signal signal;
        if (!subghz_mazda_v2_feed(&mazda_v2_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 63;
        subghz_decenc_ctl.ndecodeddelay = 500;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_mazda_v1(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzMazdaV1Signal signal;
        if (!subghz_mazda_v1_feed(&mazda_v1_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.mazda_v2 ? 0 : signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 505;
        subghz_decenc_ctl.ndecodedprotocol = signal.mazda_v2 ? MAZDA_V2 : protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_bmw_fzv(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwFzvSignal signal;
        if (!subghz_bmw_fzv_feed(&bmw_fzv_decoder, (i & 1u) == 0u,
                                 subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 500;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_nissan_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzNissanV0Signal signal;
        if (!subghz_nissan_v0_feed(&nissan_v0_decoder, (i & 1u) == 0u,
                                   subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 500;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_toyota_foxfw(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzToyotaFoxfwSignal signal;
        if (!subghz_toyota_foxfw_feed(&toyota_foxfw_decoder, (i & 1u) == 0u,
                                      subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.variant;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = signal.variant == 1u ? 200 : 400;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_bmw_v2(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwV2Signal signal;
        if (!subghz_bmw_v2_feed(&bmw_v2_decoder, (i & 1u) == 0u,
                                subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 56;
        subghz_decenc_ctl.ndecodeddelay = 500;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_bmw_v3(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwV3Signal signal;
        if (!subghz_bmw_v3_feed(&bmw_v3_decoder, (i & 1u) == 0u,
                                subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 95;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_audi_v3(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAudiV3Signal signal;
        if (!subghz_audi_v3_feed(&audi_v3_decoder, (i & 1u) == 0u,
                                 subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 96;
        subghz_decenc_ctl.ndecodeddelay = 383;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_bmw_cas3(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzBmwCas3Signal signal;
        if (!subghz_bmw_cas3_feed(&bmw_cas3_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_suzuki_ts002(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzSuzukiTs002Signal signal;
        if (!subghz_suzuki_ts002_feed(&suzuki_ts002_decoder, (i & 1u) == 0u,
                                      subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 72;
        subghz_decenc_ctl.ndecodeddelay = 257;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_renault_v1_arf(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzRenaultV1ArfSignal signal;
        if (!subghz_renault_v1_arf_feed(&renault_v1_arf_decoder, (i & 1u) == 0u,
                                        subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2 | ((uint32_t)signal.preamble << 24);
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 82;
        subghz_decenc_ctl.ndecodeddelay = signal.preamble == 12u ? 140 : 125;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_datsun_lada(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzDatsunLadaSignal signal;
        if (!subghz_datsun_lada_feed(&datsun_lada_decoder, (i & 1u) == 0u,
                                     subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.key2;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 88;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_renault_v4(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzRenaultV4Signal signal;
        if (!subghz_renault_v4_feed(&renault_v4_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.tail;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 88;
        subghz_decenc_ctl.ndecodeddelay = 125;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_opel_rolling(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    SubGhzOpelRollingSignal signal;
    bool found = false;
    for (uint16_t i = 0; i < pulse_count && !found; i++)
        found = subghz_opel_rolling_feed(&opel_rolling_decoder, (i & 1u) == 0u,
                                         subghz_decenc_ctl.pulse_times[i], &signal);
    if (!found)
        found = subghz_opel_rolling_flush(&opel_rolling_decoder, &signal);
    if (!found)
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_key2 = 0;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = signal.counter;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
    subghz_decenc_ctl.ndecodeddelay = 150;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
    return 0;
}

uint8_t subghz_decode_volvo_s40(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzVolvoS40Signal signal;
        if (!subghz_volvo_s40_feed(&volvo_s40_decoder, (i & 1u) == 0u,
                                   subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 64;
        subghz_decenc_ctl.ndecodeddelay = 300;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_lexus_ux(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    SubGhzLexusUxSignal signal;
    bool found = false;
    for (uint16_t i = 0; i < pulse_count && !found; i++)
        found = subghz_lexus_ux_feed(&lexus_ux_decoder, (i & 1u) == 0u,
                                     subghz_decenc_ctl.pulse_times[i], &signal);
    if (!found)
        found = subghz_lexus_ux_flush(&lexus_ux_decoder, &signal);
    if (!found)
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_key2 = signal.extra;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = 0;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = 256;
    subghz_decenc_ctl.ndecodeddelay = 348;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
    return 0;
}

uint8_t subghz_decode_psa_two_button(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzPsaTwoButtonSignal signal;
        if (!subghz_psa_two_button_feed(&psa_two_button_decoder, (i & 1u) == 0u,
                                        subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = 0;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 76;
        subghz_decenc_ctl.ndecodeddelay = 207;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_vw1(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    SubGhzVw1Signal signal;
    bool found = false;
    for (uint16_t i = 0; i < pulse_count && !found; i++)
        found = subghz_vw1_feed(&vw1_decoder, (i & 1u) == 0u,
                                subghz_decenc_ctl.pulse_times[i], &signal);
    if (!found)
        found = subghz_vw1_flush(&vw1_decoder, &signal);
    if (!found)
        return 1;
    subghz_decenc_ctl.n64_decodedvalue = signal.data;
    subghz_decenc_ctl.n32_key2 = signal.state;
    subghz_decenc_ctl.n32_serialnumber = signal.serial;
    subghz_decenc_ctl.n32_rollingcode = 0;
    subghz_decenc_ctl.n8_buttonid = signal.button;
    subghz_decenc_ctl.ndecodedbitlength = 60;
    subghz_decenc_ctl.ndecodeddelay = 500;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
    return 0;
}

uint8_t subghz_decode_ldv_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzLdvV0Signal signal;
        if (!subghz_ldv_v0_feed(&ldv_v0_decoder, (i & 1u) == 0u,
                                subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.extra;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = signal.counter;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = 128;
        subghz_decenc_ctl.ndecodeddelay = 250;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_lexus_v0(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzLexusV0Signal signal;
        if (!subghz_lexus_v0_feed(&lexus_v0_decoder, (i & 1u) == 0u,
                                  subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_key2 = signal.complement;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n8_buttonid = 0;
        subghz_decenc_ctl.ndecodedbitlength = 224;
        subghz_decenc_ctl.ndecodeddelay = 350;
        subghz_decenc_ctl.ndecodedprotocol = protocol;
        memcpy(subghz_decenc_ctl.capture_frame, signal.raw, sizeof(signal.raw));
        subghz_decenc_ctl.capture_frame_len = sizeof(signal.raw);
        return 0;
    }
    return 1;
}
