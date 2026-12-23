/* See COPYING.txt for license details. */

/*
 * subghz_protocol_registry.c
 *
 * Master protocol registry for M1 Sub-GHz.
 *
 * This single table replaces the three manually-synchronised data structures
 * that previously defined each protocol:
 *
 *   1. The enum in m1_sub_ghz_decenc.h   (protocol indices)
 *   2. subghz_protocols_list[]            (timing parameters)
 *   3. protocol_text[]                    (display names)
 *   4. The switch-case in subghz_decode_protocol()  (dispatch)
 *
 * To add a new protocol you now:
 *   (a) Write the decode function in Sub_Ghz/protocols/m1_<name>_decode.c
 *   (b) Add one entry to the array below
 *   (c) Add the .c file to CMakeLists.txt
 *
 * That's it — no header edits, no switch cases, no manual enum numbering.
 *
 * M1 Project — Hapax fork
 */

#include <string.h>
#include <ctype.h>
#include "subghz_protocol_registry.h"
#include "subghz_signal_format.h"
#include "m1_sub_ghz_decenc.h"
#include "subghz_raw_decoder.h"
#include "subghz_freq_presets.h"

/*============================================================================*/
/* Portable case-insensitive compare (replaces POSIX strcasecmp)              */
/*============================================================================*/

int subghz_ascii_strcasecmp(const char *a, const char *b)
{
    unsigned char ca, cb;
    while (*a && *b) {
        ca = (unsigned char)tolower((unsigned char)*a);
        cb = (unsigned char)tolower((unsigned char)*b);
        if (ca != cb)
            return (int)ca - (int)cb;
        a++;
        b++;
    }
    ca = (unsigned char)tolower((unsigned char)*a);
    cb = (unsigned char)tolower((unsigned char)*b);
    return (int)ca - (int)cb;
}

/*============================================================================*/
/* Forward-declare ALL decoder functions so the table compiles.               */
/*                                                                            */
/* These match the existing signatures in m1_sub_ghz_decenc.h — nothing is    */
/* renamed.  When porting a new Flipper/Momentum protocol, add the forward    */
/* declaration here and the entry in the registry below.                       */
/*============================================================================*/

/* Original Monstatek protocols */
extern uint8_t subghz_decode_princeton(uint16_t, uint16_t);
extern uint8_t subghz_decode_security_plus_20(uint16_t, uint16_t);
extern uint8_t subghz_decode_came(uint16_t, uint16_t);
extern uint8_t subghz_decode_nice_flo(uint16_t, uint16_t);
extern uint8_t subghz_decode_linear(uint16_t, uint16_t);
extern uint8_t subghz_decode_holtek(uint16_t, uint16_t);
extern uint8_t subghz_decode_keeloq(uint16_t, uint16_t);
extern uint8_t subghz_decode_oregon_v2(uint16_t, uint16_t);
extern uint8_t subghz_decode_acurite(uint16_t, uint16_t);
extern uint8_t subghz_decode_lacrosse_tx(uint16_t, uint16_t);
extern uint8_t subghz_decode_faac_slh(uint16_t, uint16_t);
extern uint8_t subghz_decode_hormann(uint16_t, uint16_t);
extern uint8_t subghz_decode_marantec(uint16_t, uint16_t);
extern uint8_t subghz_decode_somfy_telis(uint16_t, uint16_t);
extern uint8_t subghz_decode_starline(uint16_t, uint16_t);
extern uint8_t subghz_decode_gate_tx(uint16_t, uint16_t);
extern uint8_t subghz_decode_smc5326(uint16_t, uint16_t);
extern uint8_t subghz_decode_power_smart(uint16_t, uint16_t);
extern uint8_t subghz_decode_ido(uint16_t, uint16_t);
extern uint8_t subghz_decode_ansonic(uint16_t, uint16_t);
extern uint8_t subghz_decode_infactory(uint16_t, uint16_t);
extern uint8_t subghz_decode_schrader(uint16_t, uint16_t);

/* Community-contributed protocols */
extern uint8_t subghz_decode_security_plus_10(uint16_t, uint16_t);
extern uint8_t subghz_decode_clemsa(uint16_t, uint16_t);
extern uint8_t subghz_decode_doitrand(uint16_t, uint16_t);
extern uint8_t subghz_decode_bett(uint16_t, uint16_t);
extern uint8_t subghz_decode_nero(uint16_t, uint16_t);
extern uint8_t subghz_decode_firefly(uint16_t, uint16_t);
extern uint8_t subghz_decode_came_twee(uint16_t, uint16_t);
extern uint8_t subghz_decode_came_atomo(uint16_t, uint16_t);
extern uint8_t subghz_decode_nice_flor_s(uint16_t, uint16_t);
extern uint8_t subghz_decode_alutech(uint16_t, uint16_t);
extern uint8_t subghz_decode_centurion(uint16_t, uint16_t);
extern uint8_t subghz_decode_kinggates(uint16_t, uint16_t);
extern uint8_t subghz_decode_megacode(uint16_t, uint16_t);
extern uint8_t subghz_decode_mastercode(uint16_t, uint16_t);
extern uint8_t subghz_decode_chamberlain_7bit(uint16_t, uint16_t);
extern uint8_t subghz_decode_chamberlain_8bit(uint16_t, uint16_t);
extern uint8_t subghz_decode_chamberlain_9bit(uint16_t, uint16_t);
extern uint8_t subghz_decode_dooya(uint16_t, uint16_t);
extern uint8_t subghz_decode_honeywell(uint16_t, uint16_t);
extern uint8_t subghz_decode_intertechno(uint16_t, uint16_t);
extern uint8_t subghz_decode_elro(uint16_t, uint16_t);
extern uint8_t subghz_decode_ambient_weather(uint16_t, uint16_t);
extern uint8_t subghz_decode_bresser_3ch(uint16_t, uint16_t);
extern uint8_t subghz_decode_bresser_5in1(uint16_t, uint16_t);
extern uint8_t subghz_decode_bresser_6in1(uint16_t, uint16_t);
extern uint8_t subghz_decode_tfa_dostmann(uint16_t, uint16_t);
extern uint8_t subghz_decode_nexus_th(uint16_t, uint16_t);
extern uint8_t subghz_decode_thermopro_tx2(uint16_t, uint16_t);
extern uint8_t subghz_decode_gt_wt03(uint16_t, uint16_t);
extern uint8_t subghz_decode_scher_khan_magicar(uint16_t, uint16_t);
extern uint8_t subghz_decode_scher_khan_logicar(uint16_t, uint16_t);
extern uint8_t subghz_decode_toyota(uint16_t, uint16_t);
extern uint8_t subghz_decode_bin_raw(uint16_t, uint16_t);

/* Flipper compatibility protocols */
extern uint8_t subghz_decode_dickert_mahs(uint16_t, uint16_t);
extern uint8_t subghz_decode_feron(uint16_t, uint16_t);
extern uint8_t subghz_decode_gangqi(uint16_t, uint16_t);
extern uint8_t subghz_decode_hay21(uint16_t, uint16_t);
extern uint8_t subghz_decode_hollarm(uint16_t, uint16_t);
extern uint8_t subghz_decode_holtek_base(uint16_t, uint16_t);
extern uint8_t subghz_decode_intertechno_v3(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_seed(uint16_t, uint16_t);
extern uint8_t subghz_decode_legrand(uint16_t, uint16_t);
extern uint8_t subghz_decode_linear_delta3(uint16_t, uint16_t);
extern uint8_t subghz_decode_magellan(uint16_t, uint16_t);
extern uint8_t subghz_decode_marantec24(uint16_t, uint16_t);
extern uint8_t subghz_decode_nero_sketch(uint16_t, uint16_t);
extern uint8_t subghz_decode_phoenix_v2(uint16_t, uint16_t);
extern uint8_t subghz_decode_allstar_firefly(uint16_t, uint16_t);
extern uint8_t subghz_decode_scher_khan_magic_code(uint16_t, uint16_t);
extern uint8_t subghz_decode_revers_rb2(uint16_t, uint16_t);
extern uint8_t subghz_decode_roger(uint16_t, uint16_t);
extern uint8_t subghz_decode_somfy_keytis(uint16_t, uint16_t);

/* Specialty protocols */
extern uint8_t subghz_decode_treadmill37(uint16_t, uint16_t);
extern uint8_t subghz_decode_pocsag(uint16_t, uint16_t);
extern uint8_t subghz_decode_tpms_generic(uint16_t, uint16_t);
extern uint8_t subghz_decode_pcsg_generic(uint16_t, uint16_t);

/* Weather/Sensor protocols */
extern uint8_t subghz_decode_auriol_ahfl(uint16_t, uint16_t);
extern uint8_t subghz_decode_auriol_hg0601a(uint16_t, uint16_t);
extern uint8_t subghz_decode_gt_wt02(uint16_t, uint16_t);
extern uint8_t subghz_decode_kedsum_th(uint16_t, uint16_t);
extern uint8_t subghz_decode_solight_te44(uint16_t, uint16_t);
extern uint8_t subghz_decode_thermopro_tx4(uint16_t, uint16_t);
extern uint8_t subghz_decode_vauno_en8822c(uint16_t, uint16_t);
extern uint8_t subghz_decode_acurite_606tx(uint16_t, uint16_t);
extern uint8_t subghz_decode_acurite_609txc(uint16_t, uint16_t);
extern uint8_t subghz_decode_emos_e601x(uint16_t, uint16_t);
extern uint8_t subghz_decode_lacrosse_tx141thbv2(uint16_t, uint16_t);
extern uint8_t subghz_decode_wendox_w6726(uint16_t, uint16_t);

/* Remote/Gate/Automation protocols */
extern uint8_t subghz_decode_ditec_gol4(uint16_t, uint16_t);
extern uint8_t subghz_decode_elplast(uint16_t, uint16_t);
extern uint8_t subghz_decode_honeywell_wdb(uint16_t, uint16_t);
extern uint8_t subghz_decode_keyfinder(uint16_t, uint16_t);
extern uint8_t subghz_decode_x10(uint16_t, uint16_t);

/* Advanced weather protocols */
extern uint8_t subghz_decode_acurite_592txr(uint16_t, uint16_t);
extern uint8_t subghz_decode_acurite_986(uint16_t, uint16_t);
extern uint8_t subghz_decode_acurite_5n1(uint16_t, uint16_t);
extern uint8_t subghz_decode_tx_8300(uint16_t, uint16_t);
extern uint8_t subghz_decode_oregon_v1(uint16_t, uint16_t);
extern uint8_t subghz_decode_oregon3(uint16_t, uint16_t);

/* Additional rolling-code protocols */
extern uint8_t subghz_decode_jarolift(uint16_t, uint16_t);
extern uint8_t subghz_decode_beninca_arc(uint16_t, uint16_t);
extern uint8_t subghz_decode_hormann_bisecur(uint16_t, uint16_t);

/* FireCracker / CM17A home-automation RF */
extern uint8_t subghz_decode_firecracker_cm17a(uint16_t, uint16_t);
extern uint8_t subghz_decode_nord_ice(uint16_t, uint16_t);

/* Generic decoders (used as delegates by simple protocols) */
extern uint8_t subghz_decode_generic_pwm(uint16_t, uint16_t);
extern uint8_t subghz_decode_generic_manchester(uint16_t, uint16_t);
extern uint8_t subghz_decode_generic_ppm(uint16_t, uint16_t);

/* ProtoPirate automotive keyfob protocols (TX-only emulation for now) */
extern uint8_t subghz_decode_ford_v0(uint16_t, uint16_t);
extern uint8_t subghz_decode_mazda_v0(uint16_t, uint16_t);
extern uint8_t subghz_decode_honda_static(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v0(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v1(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v2(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v7(uint16_t, uint16_t);
extern uint8_t subghz_decode_renault_v0(uint16_t, uint16_t);
extern uint8_t subghz_decode_chrysler_v0(uint16_t, uint16_t);
extern uint8_t subghz_decode_fiat_v0(uint16_t, uint16_t);
extern uint8_t subghz_decode_subaru_pp(uint16_t, uint16_t);
extern uint8_t subghz_decode_honda_v1(uint16_t, uint16_t);
extern uint8_t subghz_decode_honda_v2(uint16_t, uint16_t);
extern uint8_t subghz_decode_ford_v1(uint16_t, uint16_t);
extern uint8_t subghz_decode_ford_v2(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v3(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v4(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v5(uint16_t, uint16_t);
extern uint8_t subghz_decode_fiat_v1(uint16_t, uint16_t);
extern uint8_t subghz_decode_fiat_v2(uint16_t, uint16_t);
extern uint8_t subghz_decode_renault_v1(uint16_t, uint16_t);
extern uint8_t subghz_decode_psa(uint16_t, uint16_t);
extern uint8_t subghz_decode_ford_v3(uint16_t, uint16_t);
extern uint8_t subghz_decode_vag(uint16_t, uint16_t);
extern uint8_t subghz_decode_kia_v6(uint16_t, uint16_t);
extern uint8_t subghz_decode_ppa(uint16_t, uint16_t);
extern uint8_t subghz_decode_jlr_v2(uint16_t, uint16_t);
extern uint8_t subghz_decode_chamberlain_tristate(uint16_t, uint16_t);
extern uint8_t subghz_decode_freezer(uint16_t, uint16_t);
extern uint8_t subghz_decode_faac_tm(uint16_t, uint16_t);
extern uint8_t subghz_decode_proteco(uint16_t, uint16_t);
extern uint8_t subghz_decode_doorbell32(uint16_t, uint16_t);
extern uint8_t subghz_decode_keyfinder2(uint16_t, uint16_t);
extern uint8_t subghz_decode_ht680(uint16_t, uint16_t);
extern uint8_t subghz_decode_prastel(uint16_t, uint16_t);
extern uint8_t subghz_decode_telcoma_edge(uint16_t, uint16_t);
extern uint8_t subghz_decode_cardin_s508(uint16_t, uint16_t);
extern uint8_t subghz_decode_belkorn(uint16_t, uint16_t);
extern uint8_t subghz_decode_urmet(uint16_t, uint16_t);
extern uint8_t subghz_decode_elero(uint16_t, uint16_t);
extern uint8_t subghz_decode_somfy_iohc(uint16_t, uint16_t);
extern uint8_t subghz_decode_rojaflex(uint16_t, uint16_t);
extern uint8_t subghz_decode_hcs361(uint16_t, uint16_t);
extern uint8_t subghz_decode_hcs362(uint16_t, uint16_t);

/*============================================================================*/
/* Shorthand flags for common protocol profiles                                */
/*============================================================================*/

#define F_STATIC_433  (SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM | \
                       SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save | \
                       SubGhzProtocolFlag_Send)

/* 300 MHz only — Linear and LinearDelta3 operate exclusively at 300 MHz */
#define F_STATIC_300  (SubGhzProtocolFlag_300 | SubGhzProtocolFlag_AM | \
                       SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save | \
                       SubGhzProtocolFlag_Send)

/* 315 + 433 MHz dual-band — no 868 variant (e.g. Magellan/GE sensors) */
#define F_STATIC_315_433 (SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 | \
                          SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable | \
                          SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send)

/* 315 + 433 + 868 MHz multi-band — protocols genuinely active on all three */
#define F_STATIC_MULTI (SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 | \
                        SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM | \
                        SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save | \
                        SubGhzProtocolFlag_Send)

/* 300 + 315 + 433 + 868 MHz multi-band (e.g. Princeton, KeeLoq) */
#define F_STATIC_300_MULTI (SubGhzProtocolFlag_300 | SubGhzProtocolFlag_315 | \
                            SubGhzProtocolFlag_433 | SubGhzProtocolFlag_868 | \
                            SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable | \
                            SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send)

#define F_ROLLING_433 (SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM | \
                       SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save)

/* OOK-PWM-replayable rolling-code protocols (no cipher, no Manchester, no FSK).
 * These macros include SubGhzProtocolFlag_PwmKeyReplay, which tells the key
 * encoder that a saved Key: value can be faithfully retransmitted using the
 * registry te_short/te_long timings.  Use these instead of F_ROLLING_433 for
 * protocols whose rolling counter carries no per-code encryption. */
#define F_ROLLING_433_PWM (F_ROLLING_433 | SubGhzProtocolFlag_PwmKeyReplay)
#define F_ROLLING_MULTI_PWM (SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 | \
                             SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM | \
                             SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save | \
                             SubGhzProtocolFlag_PwmKeyReplay)

#define F_ROLLING_MULTI (SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 | \
                         SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM | \
                         SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save)

/* 300 + 315 + 433 + 868 MHz multi-band rolling (e.g. KeeLoq) */
#define F_ROLLING_300_MULTI (SubGhzProtocolFlag_300 | SubGhzProtocolFlag_315 | \
                             SubGhzProtocolFlag_433 | SubGhzProtocolFlag_868 | \
                             SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable | \
                             SubGhzProtocolFlag_Save)

#define F_WEATHER     (SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM | \
                       SubGhzProtocolFlag_Decodable)

/*============================================================================*/
/* MASTER REGISTRY                                                             */
/*                                                                             */
/* ORDER MATTERS — protocol indices are positional.  For backwards             */
/* compatibility with existing .sub files and history, new protocols must be   */
/* appended at the end.  Never reorder or remove entries.                       */
/*                                                                             */
/* Each entry maps 1:1 with what was previously spread across:                 */
/*   - the anonymous enum in m1_sub_ghz_decenc.h                              */
/*   - subghz_protocols_list[] timing values                                   */
/*   - protocol_text[] name strings                                            */
/*   - the switch-case in subghz_decode_protocol()                             */
/*============================================================================*/

const SubGhzProtocolDef subghz_protocol_registry[] = {

    /* ── Original Monstatek protocols (indices 0..21) ───────────────────── */

    [PRINCETON] = {
        .name   = "Princeton",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_300_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=370, .te_long=1140, .te_tolerance_pct=30, .min_count_bit_for_found=24 },
        .decode = subghz_decode_princeton,
    },
    [SECURITY_PLUS_20] = {
        .name   = "Security+ 2.0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=110, .min_count_bit_for_found=62 },
        .decode = subghz_decode_security_plus_20,
    },
    [CAME_12BIT] = {
        .name   = "CAME",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433 | SubGhzProtocolFlag_868,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=320, .te_long=640, .te_tolerance_pct=20, .min_count_bit_for_found=12 },
        .decode = subghz_decode_came,
    },
    [NICE_FLO] = {
        .name   = "Nice FLO",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433 | SubGhzProtocolFlag_868,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=700, .te_long=1400, .te_tolerance_pct=20, .min_count_bit_for_found=12 },
        .decode = subghz_decode_nice_flo,
    },
    [LINEAR_10BIT] = {
        .name   = "Linear",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_300,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1500, .te_delta=350, .min_count_bit_for_found=10 },
        .decode = subghz_decode_linear,
    },
    [HOLTEK_HT12E] = {
        .name   = "Holtek_HT12X",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=340, .te_long=1020, .te_tolerance_pct=25, .min_count_bit_for_found=12 },
        .decode = subghz_decode_holtek,
    },
    [SHERIFF_CFM] = {
        .name   = "Sheriff CFM",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=140,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_sheriff_cfm,
    },
    [KEELOQ] = {
        .name   = "KeeLoq",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_300_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=180, .min_count_bit_for_found=64 },
        .decode = subghz_decode_keeloq,
    },
    [OREGON_V2] = {
        .name   = "Oregon2",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=1000, .te_delta=200, .min_count_bit_for_found=32 },
        .decode = subghz_decode_oregon_v2,
    },
    [ACURITE] = {
        .name   = "Acurite",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=200, .te_long=400, .te_delta=90, .min_count_bit_for_found=56 },
        .decode = subghz_decode_acurite,
    },
    [LACROSSE_TX] = {
        .name   = "LaCrosse_TX",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=550, .te_long=1300, .te_delta=120, .min_count_bit_for_found=40 },
        .decode = subghz_decode_lacrosse_tx,
    },
    [FAAC_SLH] = {
        .name   = "Faac SLH",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=255, .te_long=595, .te_delta=100, .min_count_bit_for_found=64 },
        .decode = subghz_decode_faac_slh,
    },
    [HORMANN] = {
        .name   = "Hormann HSM",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433 | SubGhzProtocolFlag_868,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=200, .min_count_bit_for_found=44 },
        .decode = subghz_decode_hormann,
    },
    [MARANTEC] = {
        .name   = "Marantec",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433 | SubGhzProtocolFlag_868,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1000, .te_long=2000, .te_delta=200, .min_count_bit_for_found=49 },
        .decode = subghz_decode_marantec,
    },
    [SOMFY_TELIS] = {
        .name   = "Somfy Telis",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=640, .te_long=1280, .te_delta=250, .min_count_bit_for_found=56 },
        .decode = subghz_decode_somfy_telis,
    },
    [STAR_LINE] = {
        .name   = "Star Line",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=120, .min_count_bit_for_found=64 },
        .decode = subghz_decode_starline,
    },
    [GATE_TX] = {
        .name   = "GateTX",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=350, .te_long=700, .te_tolerance_pct=20, .min_count_bit_for_found=24 },
        .decode = subghz_decode_gate_tx,
    },
    [SMC5326] = {
        .name   = "SMC5326",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=900, .te_delta=200, .min_count_bit_for_found=25 },
        .decode = subghz_decode_smc5326,
    },
    [POWER_SMART] = {
        .name   = "Power Smart",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=225, .te_long=450, .te_delta=100, .min_count_bit_for_found=64 },
        .decode = subghz_decode_power_smart,
    },
    [IDO] = {
        .name   = "iDo 117/111",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=450, .te_long=1450, .te_delta=150, .min_count_bit_for_found=48 },
        .decode = subghz_decode_ido,
    },
    [ANSONIC] = {
        .name   = "Ansonic",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=555, .te_long=1110, .te_tolerance_pct=20, .min_count_bit_for_found=12 },
        .decode = subghz_decode_ansonic,
    },
    [INFACTORY] = {
        .name   = "inFactory-TH",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .preamble_bits=4, .min_count_bit_for_found=40 },
        .decode = subghz_decode_infactory,
    },
    [SCHRADER_TPMS] = {
        .name   = "Schrader TPMS",
        .type   = SubGhzProtocolTypeTPMS,
        /* m1_schrader_decode.c supports both OOK and FSK demodulation. */
        .flags  = F_WEATHER | SubGhzProtocolFlag_FM,
        .filter = SubGhzProtocolFilter_TPMS,
        .timing = { .te_short=120, .te_long=240, .te_tolerance_pct=25, .preamble_bits=8, .min_count_bit_for_found=64 },
        .decode = subghz_decode_schrader,
    },

    /* ── Community-contributed protocols (indices 22..56) ─────────────── */

    [SECURITY_PLUS_10] = {
        .name   = "Security+ 1.0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1500, .te_tolerance_pct=20, .min_count_bit_for_found=40 },
        .decode = subghz_decode_security_plus_10,
    },
    [CLEMSA] = {
        .name   = "Clemsa",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=385, .te_long=2695, .te_delta=150, .min_count_bit_for_found=18 },
        .decode = subghz_decode_clemsa,
    },
    [DOITRAND] = {
        .name   = "Doitrand",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=1100, .te_delta=150, .min_count_bit_for_found=37 },
        .decode = subghz_decode_doitrand,
    },
    [BETT] = {
        .name   = "BETT",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=340, .te_long=2000, .te_delta=150, .min_count_bit_for_found=18 },
        .decode = subghz_decode_bett,
    },
    [NERO_RADIO] = {
        .name   = "Nero Radio",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=330, .te_long=990, .te_tolerance_pct=25, .min_count_bit_for_found=36 },
        .decode = subghz_decode_nero,
    },
    [FIREFLY] = {
        .name   = "FireFly",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=900, .te_tolerance_pct=25, .min_count_bit_for_found=10 },
        .decode = subghz_decode_firefly,
    },
    [CAME_TWEE] = {
        .name   = "CAME TWEE",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=250, .min_count_bit_for_found=54 },
        .decode = subghz_decode_came_twee,
    },
    [CAME_ATOMO] = {
        .name   = "CAME Atomo",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=600, .te_long=1200, .te_delta=250, .min_count_bit_for_found=62 },
        .decode = subghz_decode_came_atomo,
    },
    [NICE_FLOR_S] = {
        .name   = "Nice FloR-S",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_tolerance_pct=20, .min_count_bit_for_found=52 },
        .decode = subghz_decode_nice_flor_s,
    },
    [ALUTECH_AT4N] = {
        .name   = "Alutech AT-4N",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=140, .min_count_bit_for_found=72 },
        .decode = subghz_decode_alutech,
    },
    [CENTURION] = {
        .name   = "Centurion",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=336, .te_long=672, .te_tolerance_pct=20, .min_count_bit_for_found=24 },
        .decode = subghz_decode_centurion,
    },
    [KINGGATES_STYLO] = {
        .name   = "KingGates Stylo4k",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=1200, .te_tolerance_pct=20, .min_count_bit_for_found=60 },
        .decode = subghz_decode_kinggates,
    },
    [MEGACODE] = {
        .name   = "MegaCode",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1000, .te_long=1000, .te_delta=200, .min_count_bit_for_found=24 },
        .decode = subghz_decode_megacode,
    },
    [MASTERCODE] = {
        .name   = "Mastercode",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1072, .te_long=2145, .te_delta=150, .min_count_bit_for_found=36 },
        .decode = subghz_decode_mastercode,
    },
    [CHAMBERLAIN_7BIT] = {
        .name   = "Cham_Code",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1000, .te_long=3000, .te_delta=200, .min_count_bit_for_found=7 },
        .decode = subghz_decode_chamberlain_7bit,
    },
    [CHAMBERLAIN_8BIT] = {
        .name   = "Cham_Code",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1000, .te_long=3000, .te_delta=200, .min_count_bit_for_found=8 },
        .decode = subghz_decode_chamberlain_8bit,
    },
    [CHAMBERLAIN_9BIT] = {
        .name   = "Cham_Code",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1000, .te_long=3000, .te_delta=200, .min_count_bit_for_found=9 },
        .decode = subghz_decode_chamberlain_9bit,
    },
    [DOOYA] = {
        .name   = "Dooya",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=366, .te_long=733, .te_delta=120, .min_count_bit_for_found=40 },
        .decode = subghz_decode_dooya,
    },
    [HONEYWELL] = {
        .name   = "Honeywell Sec",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_315_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=143, .te_long=280, .te_delta=51, .min_count_bit_for_found=64 },
        .decode = subghz_decode_honeywell,
    },
    [INTERTECHNO] = {
        .name   = "Intertechno",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=750, .te_tolerance_pct=25, .min_count_bit_for_found=32 },
        .decode = subghz_decode_intertechno,
    },
    [ELRO] = {
        .name   = "Elro",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=330, .te_long=990, .te_tolerance_pct=25, .min_count_bit_for_found=32 },
        .decode = subghz_decode_elro,
    },
    [AMBIENT_WEATHER] = {
        .name   = "Ambient_Weather",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=1000, .te_delta=120, .min_count_bit_for_found=48 },
        .decode = subghz_decode_ambient_weather,
    },
    [BRESSER_3CH] = {
        .name   = "Bresser-3CH",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=250, .te_long=500, .te_tolerance_pct=25, .min_count_bit_for_found=40 },
        .decode = subghz_decode_bresser_3ch,
    },
    [BRESSER_5IN1] = {
        .name   = "Bresser 5in1",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER | SubGhzProtocolFlag_FM,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=124, .te_long=124, .te_delta=60, .min_count_bit_for_found=208 },
        .decode = subghz_decode_bresser_5in1,
    },
    [BRESSER_6IN1] = {
        .name   = "Bresser 6in1",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER | SubGhzProtocolFlag_FM,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=124, .te_long=124, .te_delta=60, .min_count_bit_for_found=144 },
        .decode = subghz_decode_bresser_6in1,
    },
    [TFA_DOSTMANN] = {
        .name   = "TFA Dostmann",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=1000, .te_tolerance_pct=25, .min_count_bit_for_found=48 },
        .decode = subghz_decode_tfa_dostmann,
    },
    [NEXUS_TH] = {
        .name   = "Nexus-TH",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=490, .te_long=1980, .te_delta=150, .min_count_bit_for_found=36 },
        .decode = subghz_decode_nexus_th,
    },
    [THERMOPRO_TX2] = {
        .name   = "ThermoPro TX-2",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=250, .te_long=500, .te_tolerance_pct=25, .min_count_bit_for_found=37 },
        .decode = subghz_decode_thermopro_tx2,
    },
    [GT_WT03] = {
        .name   = "GT-WT03",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=285, .te_long=570, .te_delta=120, .min_count_bit_for_found=41 },
        .decode = subghz_decode_gt_wt03,
    },
    [SCHER_KHAN_MAGICAR] = {
        .name   = "Scher-Khan",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_tolerance_pct=20, .min_count_bit_for_found=64 },
        .decode = subghz_decode_scher_khan_magicar,
    },
    [SCHER_KHAN_LOGICAR] = {
        .name   = "Scher-Khan",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=1200, .te_tolerance_pct=20, .min_count_bit_for_found=64 },
        .decode = subghz_decode_scher_khan_logicar,
    },
    [TOYOTA] = {
        .name   = "Toyota",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=750, .te_tolerance_pct=20, .min_count_bit_for_found=56 },
        .decode = subghz_decode_toyota,
    },
    [BIN_RAW] = {
        .name   = "BinRAW",
        .type   = SubGhzProtocolTypeRAW,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=100, .te_long=300, .te_tolerance_pct=30, .min_count_bit_for_found=64 },
        .decode = subghz_decode_bin_raw,
    },

    /* ── Flipper compatibility protocols (indices 57..73) ────────────── */

    [DICKERT_MAHS] = {
        .name   = "Dickert_MAHS",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=100, .min_count_bit_for_found=36 },
        .decode = subghz_decode_dickert_mahs,
    },
    [FERON] = {
        .name   = "Feron",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=350, .te_long=750, .te_tolerance_pct=20, .min_count_bit_for_found=32 },
        .decode = subghz_decode_feron,
    },
    [GANGQI] = {
        .name   = "GangQi",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1200, .te_tolerance_pct=20, .min_count_bit_for_found=34 },
        .decode = subghz_decode_gangqi,
    },
    [HAY21] = {
        .name   = "Hay21",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=700, .te_tolerance_pct=20, .min_count_bit_for_found=21 },
        .decode = subghz_decode_hay21,
    },
    [HOLLARM] = {
        .name   = "Hollarm",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=1000, .te_delta=200, .min_count_bit_for_found=42 },
        .decode = subghz_decode_hollarm,
    },
    [HOLTEK_BASE] = {
        .name   = "Holtek",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=430, .te_long=870, .te_delta=100, .min_count_bit_for_found=40 },
        .decode = subghz_decode_holtek_base,
    },
    [INTERTECHNO_V3] = {
        .name   = "Intertechno_V3",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=275, .te_long=1375, .te_delta=150, .min_count_bit_for_found=32 },
        .decode = subghz_decode_intertechno_v3,
    },
    [KIA_SEED] = {
        .name   = "KIA Seed",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100, .min_count_bit_for_found=61 },
        .decode = subghz_decode_kia_seed,
    },
    [LEGRAND] = {
        .name   = "Legrand",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=375, .te_long=1125, .te_delta=150, .min_count_bit_for_found=18 },
        .decode = subghz_decode_legrand,
    },
    [LINEAR_DELTA3] = {
        .name   = "LinearDelta3",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_300,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .min_count_bit_for_found=8 },
        .decode = subghz_decode_linear_delta3,
    },
    [MAGELLAN] = {
        .name   = "Magellan",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_315_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_tolerance_pct=20, .min_count_bit_for_found=32 },
        .decode = subghz_decode_magellan,
    },
    [MARANTEC24] = {
        .name   = "Marantec24",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433 | SubGhzProtocolFlag_868,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=800, .te_long=1600, .te_delta=200, .min_count_bit_for_found=24 },
        .decode = subghz_decode_marantec24,
    },
    [NERO_SKETCH] = {
        .name   = "Nero Sketch",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=330, .te_long=660, .te_delta=150, .min_count_bit_for_found=40 },
        .decode = subghz_decode_nero_sketch,
    },
    [PHOENIX_V2] = {
        .name   = "Phoenix_V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=427, .te_long=853, .te_delta=100, .min_count_bit_for_found=52 },
        .decode = subghz_decode_phoenix_v2,
    },
    [REVERS_RB2] = {
        .name   = "Revers_RB2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_tolerance_pct=25, .min_count_bit_for_found=64 },
        .decode = subghz_decode_revers_rb2,
    },
    [ROGER] = {
        .name   = "Roger",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_tolerance_pct=25, .min_count_bit_for_found=28 },
        .decode = subghz_decode_roger,
    },
    [SOMFY_KEYTIS] = {
        .name   = "Somfy Keytis",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=640, .te_long=1280, .te_tolerance_pct=25, .min_count_bit_for_found=80 },
        .decode = subghz_decode_somfy_keytis,
    },

    /* ── Weather/Sensor protocols ──────────────────────────────────────── */

    [AURIOL_AHFL] = {
        .name   = "Auriol AHFL",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .min_count_bit_for_found=42 },
        .decode = subghz_decode_auriol_ahfl,
    },
    [AURIOL_HG0601A] = {
        .name   = "Auriol HG06061",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .min_count_bit_for_found=37 },
        .decode = subghz_decode_auriol_hg0601a,
    },
    [GT_WT02] = {
        .name   = "GT-WT02",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .min_count_bit_for_found=37 },
        .decode = subghz_decode_gt_wt02,
    },
    [KEDSUM_TH] = {
        .name   = "Kedsum-TH",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .min_count_bit_for_found=42 },
        .decode = subghz_decode_kedsum_th,
    },
    [SOLIGHT_TE44] = {
        .name   = "Solight TE44",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=490, .te_long=3000, .te_delta=150, .min_count_bit_for_found=36 },
        .decode = subghz_decode_solight_te44,
    },
    [THERMOPRO_TX4] = {
        .name   = "ThermoPRO-TX4",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .min_count_bit_for_found=37 },
        .decode = subghz_decode_thermopro_tx4,
    },
    [VAUNO_EN8822C] = {
        .name   = "Vauno-EN8822C",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=1940, .te_delta=150, .min_count_bit_for_found=42 },
        .decode = subghz_decode_vauno_en8822c,
    },
    [ACURITE_606TX] = {
        .name   = "Acurite-606TX",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=2000, .te_delta=150, .min_count_bit_for_found=32 },
        .decode = subghz_decode_acurite_606tx,
    },
    [ACURITE_609TXC] = {
        .name   = "Acurite-609TXC",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=1000, .te_delta=150, .min_count_bit_for_found=40 },
        .decode = subghz_decode_acurite_609txc,
    },
    [EMOS_E601X] = {
        .name   = "EMOS E601x",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=260, .te_long=800, .te_delta=100, .min_count_bit_for_found=24 },
        .decode = subghz_decode_emos_e601x,
    },
    [LACROSSE_TX141THBV2] = {
        .name   = "TX141THBv2",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=208, .te_long=417, .te_delta=120, .min_count_bit_for_found=40 },
        .decode = subghz_decode_lacrosse_tx141thbv2,
    },
    [WENDOX_W6726] = {
        .name   = "Wendox W6726",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=1955, .te_long=5865, .te_delta=300, .min_count_bit_for_found=29 },
        .decode = subghz_decode_wendox_w6726,
    },

    /* ── Remote/Gate/Automation protocols ──────────────────────────────── */

    [DITEC_GOL4] = {
        .name   = "Ditec GOL4",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433_PWM,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=1100, .te_delta=200, .min_count_bit_for_found=54 },
        .decode = subghz_decode_ditec_gol4,
    },
    [ELPLAST] = {
        .name   = "Elplast",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=230, .te_long=1550, .te_delta=160, .min_count_bit_for_found=18 },
        .decode = subghz_decode_elplast,
    },
    [HONEYWELL_WDB] = {
        .name   = "Honeywell",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_MULTI,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=160, .te_long=320, .te_delta=60, .min_count_bit_for_found=48 },
        .decode = subghz_decode_honeywell_wdb,
    },
    [KEYFINDER] = {
        .name   = "KeyFinder",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=1200, .te_delta=150, .min_count_bit_for_found=24 },
        .decode = subghz_decode_keyfinder,
    },
    [X10] = {
        .name   = "X10",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Load |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=600, .te_long=1800, .te_delta=100, .min_count_bit_for_found=32 },
        .decode = subghz_decode_x10,
    },

    /* --- Specialty protocols --- */
    [TREADMILL37] = {
        .name   = "Treadmill37",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=900, .te_tolerance_pct=25, .min_count_bit_for_found=37 },
        .decode = subghz_decode_treadmill37,
    },
    [POCSAG] = {
        .name   = "POCSAG",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Industrial,
        .timing = { .te_short=833, .te_long=833, .te_tolerance_pct=15, .min_count_bit_for_found=32 },
        .decode = subghz_decode_pocsag,
    },
    [TPMS_GENERIC] = {
        .name   = "TPMS Generic",
        .type   = SubGhzProtocolTypeTPMS,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_315 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable,
        .filter = SubGhzProtocolFilter_TPMS,
        .timing = { .te_short=52, .te_long=104, .te_tolerance_pct=30, .min_count_bit_for_found=32 },
        .decode = subghz_decode_tpms_generic,
    },
    [PCSG_GENERIC] = {
        .name   = "PCSG Generic",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Industrial,
        .timing = { .te_short=833, .te_long=1666, .te_tolerance_pct=20, .min_count_bit_for_found=32 },
        .decode = subghz_decode_pcsg_generic,
    },

    /* --- Advanced weather protocols --- */
    [ACURITE_592TXR] = {
        .name   = "Acurite 592TXR",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=200, .te_long=400, .te_delta=90, .min_count_bit_for_found=56 },
        .decode = subghz_decode_acurite_592txr,
    },
    [ACURITE_986] = {
        .name   = "Acurite-986",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=800, .te_long=1750, .te_delta=50, .min_count_bit_for_found=40 },
        .decode = subghz_decode_acurite_986,
    },
    [ACURITE_5N1] = {
        .name   = "Acurite 5n1",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=200, .te_long=400, .te_delta=90, .min_count_bit_for_found=64 },
        .decode = subghz_decode_acurite_5n1,
    },
    [TX_8300] = {
        .name   = "TX8300",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=1940, .te_long=3880, .te_delta=250, .min_count_bit_for_found=72 },
        .decode = subghz_decode_tx_8300,
    },
    [OREGON_V1] = {
        .name   = "Oregon-v1",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=1465, .te_long=2930, .te_delta=350, .min_count_bit_for_found=32 },
        .decode = subghz_decode_oregon_v1,
    },
    [OREGON3] = {
        .name   = "Oregon3",
        .type   = SubGhzProtocolTypeWeather,
        .flags  = F_WEATHER,
        .filter = SubGhzProtocolFilter_Weather,
        .timing = { .te_short=500, .te_long=1100, .te_delta=300, .min_count_bit_for_found=32 },
        .decode = subghz_decode_oregon3,
    },

    /* ── Additional rolling-code protocols ─────────────────────────────── */

    [JAROLIFT] = {
        .name   = "Jarolift",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        /* KeeLoq-based: 72-bit OOK PWM, te=400 µs, 1:2 ratio, 12 preamble pulses */
        .timing = { .te_short=400, .te_long=800, .te_delta=167,
                    .preamble_bits=12, .min_count_bit_for_found=72 },
        .decode = subghz_decode_jarolift,
    },
    [BENINCA_ARC] = {
        .name   = "Beninca ARC",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        /* AES-128 encrypted: 128-bit OOK PWM, te=300 µs, 1:2 ratio */
        .timing = { .te_short=300, .te_long=600, .te_delta=155,
                    .preamble_bits=0, .min_count_bit_for_found=128 },
        .decode = subghz_decode_beninca_arc,
    },
    [HORMANN_BISECUR] = {
        .name   = "Hormann BiSecur",
        .type   = SubGhzProtocolTypeDynamic,
        /* BiSecur operates at 868 MHz (FM Manchester) */
        .flags  = SubGhzProtocolFlag_868 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        /* Manchester: 176-bit, te=208 µs, te_long=416 µs */
        .timing = { .te_short=208, .te_long=416, .te_delta=104,
                    .preamble_bits=0, .min_count_bit_for_found=176 },
        .decode = subghz_decode_hormann_bisecur,
    },

    /* ── FireCracker / CM17A home-automation RF ─────────────────────── */

    [FIRECRACKER_CM17A] = {
        /*
         * FireCracker (CM17A) X10 home-automation RF protocol.
         * 40-bit packet: [0xD5AA header][16-bit data][0xAD footer]
         * Physical layer matches standard X10 RF (same OOK PWM timing).
         * Frequency: 310 MHz (North America) / 433.92 MHz (Europe)
         * Ref: https://github.com/evilpete/flipper_toolbox/raw/refs/heads/main/subghz/firecracker_spec.txt
         *
         * TX uses the dedicated X10/CM17A encoder with constant short HIGH
         * and bit-dependent LOW durations; generic OOK PWM is incompatible.
         */
        .name   = "FireCracker",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM  | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=562, .te_long=1688, .te_delta=100,
                    .min_count_bit_for_found=40 },
        .decode = subghz_decode_firecracker_cm17a,
    },

    /* ── Nord ICE gate/garage remote (Momentum Firmware, 2026-03) ──────── */

    [NORD_ICE] = {
        /*
         * Nord ICE 33-bit OOK PWM gate/garage remote.
         * Frequency: 433.92 MHz
         * Packet: 33 bits, no fixed preamble — GAP-triggered (7500 µs).
         *   bits 32-15: 18-bit serial (upper)
         *   bits 14- 9:  6-bit button code
         *   bits  8- 0:  9-bit serial (lower)
         * Reference: Momentum Firmware nord_ice.c, @xMasterX (MMX) 2026-03
         */
        .name   = "Nord ICE",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Load |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=800, .te_delta=150,
                    .min_count_bit_for_found=33 },
        .decode = subghz_decode_nord_ice,
    },

    /* ── ProtoPirate automotive keyfob protocols ─────────────────────── */

    [FORD_V0] = {
        .name   = "Ford V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_ford_v0,
    },
    [MAZDA_V0] = {
        .name   = "Mazda V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_mazda_v0,
    },
    [HONDA_V5] = {
        .name   = "Honda V5",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=63, .te_long=126, .te_delta=20,
                    .min_count_bit_for_found=135 },
        .decode = subghz_decode_honda_v5,
    },
    [HONDA_STATIC] = {
        .name   = "Honda Static",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=63, .te_long=126, .te_delta=35,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_honda_static,
    },
    [KIA_V0] = {
        .name   = "Kia V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=61 },
        .decode = subghz_decode_kia_v0,
    },
    [KIA_V1] = {
        .name   = "Kia V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=800, .te_long=1600, .te_delta=200,
                    .min_count_bit_for_found=57 },
        .decode = subghz_decode_kia_v1,
    },
    [KIA_V2] = {
        .name   = "Kia V2",
        .type   = SubGhzProtocolTypeDynamic,
        /* AM is the upstream registry route; real captures also use FM476. */
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=150,
                    .min_count_bit_for_found=53 },
        .decode = subghz_decode_kia_v2,
    },
    [KIA_V7] = {
        .name   = "Kia V7",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_kia_v7,
    },
    [RENAULT_V0] = {
        .name   = "Renault V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=125, .te_long=250, .te_delta=69,
                    .min_count_bit_for_found=82 },
        .decode = subghz_decode_renault_v0,
    },
    [CHRYSLER_V0] = {
        .name   = "Chrysler V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        /* te_short 300; the long marks are 3400/3700 us (variant A/B) —
         * the registry carries the A value for display/TE fallback. */
        .timing = { .te_short=300, .te_long=3400, .te_delta=150,
                    .min_count_bit_for_found=80 },
        .decode = subghz_decode_chrysler_v0,
    },
    [FIAT_V0] = {
        .name   = "Fiat V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_delta=100,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_fiat_v0,
    },
    [SUBARU_PP] = {
        .name   = "Subaru",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=800, .te_long=1600, .te_delta=200,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_subaru_pp,
    },

    /* ── ProtoPirate Tier-B automotive keyfob protocols ───────────────── */

    [HONDA_V1] = {
        .name   = "Honda V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1000, .te_long=2000, .te_delta=400,
                    .min_count_bit_for_found=68 },
        .decode = subghz_decode_honda_v1,
    },
    [HONDA_V2] = {
        .name   = "Honda V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=81 },
        .decode = subghz_decode_honda_v2,
    },
    [FORD_V1] = {
        .name   = "Ford V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=65, .te_long=130, .te_delta=39,
                    .min_count_bit_for_found=136 },
        .decode = subghz_decode_ford_v1,
    },
    [FORD_V2] = {
        .name   = "Ford V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_delta=260,
                    .min_count_bit_for_found=104 },
        .decode = subghz_decode_ford_v2,
    },
    [KIA_V3] = {
        .name   = "Kia V3/V4",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=150,
                    .min_count_bit_for_found=68 },
        .decode = subghz_decode_kia_v3,
    },
    [KIA_V4] = {
        .name   = "Kia V4",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=150,
                    .min_count_bit_for_found=68 },
        .decode = subghz_decode_kia_v4,
    },
    [KIA_V5] = {
        .name   = "Kia V5",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=150,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_kia_v5,
    },
    [FIAT_V1] = {
        .name   = "Fiat V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        /* Variant A timings here (250/500); the decoder also handles the
         * 100/200 variant B cell windows internally.  102 logical bits. */
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=102 },
        .decode = subghz_decode_fiat_v1,
    },
    [FIAT_V2] = {
        .name   = "Fiat V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=210, .te_long=420, .te_delta=100,
                    .min_count_bit_for_found=112 },
        .decode = subghz_decode_fiat_v2,
    },
    [RENAULT_V1] = {
        .name   = "Renault V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=125, .te_long=250, .te_delta=60,
                    .min_count_bit_for_found=104 },
        .decode = subghz_decode_renault_v1,
    },
    [PSA] = {
        .name   = "PSA",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=80 },
        .decode = subghz_decode_psa,
    },
    [FORD_V3] = {
        .name   = "Ford V3",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=240, .te_long=480, .te_delta=90,
                    .min_count_bit_for_found=104 },
        .decode = subghz_decode_ford_v3,
    },
    [VAG] = {
        .name   = "VAG",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=600, .te_delta=120,
                    .min_count_bit_for_found=95 },
        .decode = subghz_decode_vag,
    },
    [KIA_V6] = {
        .name   = "Kia V6",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_delta=100,
                    .min_count_bit_for_found=144 },
        .decode = subghz_decode_kia_v6,
    },
    [ALLSTAR_FIREFLY] = {
        .name   = "Allstar Firefly",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Load |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=600, .te_long=4000, .te_delta=300,
                    .min_count_bit_for_found=18 },
        .decode = subghz_decode_allstar_firefly,
    },
    [SCHER_KHAN_MAGIC_CODE] = {
        .name   = "Scher-Khan",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=750, .te_long=1100, .te_delta=160,
                    .min_count_bit_for_found=35 },
        .decode = subghz_decode_scher_khan_magic_code,
    },
    [PPA] = {
        .name   = "PPA",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=220,
                    .min_count_bit_for_found=28 },
        .decode = subghz_decode_ppa,
    },
    [JLR_V2] = {
        .name   = "JLR V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=63, .te_long=127, .te_delta=30,
                    .min_count_bit_for_found=144 },
        .decode = subghz_decode_jlr_v2,
    },
    [CHAM_TRISTATE] = {
        .name   = "Cham_Tristate",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_315_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1000, .te_long=3000, .te_delta=200,
                    .min_count_bit_for_found=10 },
        .decode = subghz_decode_chamberlain_tristate,
    },
    [FREEZER] = {
        .name   = "Freezer",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=120,
                    .min_count_bit_for_found=24 },
        .decode = subghz_decode_freezer,
    },
    [FAAC_TM] = {
        .name   = "Faac TM",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433 | SubGhzProtocolFlag_868,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=120,
                    .min_count_bit_for_found=12 },
        .decode = subghz_decode_faac_tm,
    },
    [PROTECO] = {
        .name   = "Proteco",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=440, .te_long=880, .te_delta=150,
                    .min_count_bit_for_found=24 },
        .decode = subghz_decode_proteco,
    },
    [DOORBELL32] = {
        .name   = "Doorbell32",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=515, .te_long=1545, .te_delta=200,
                    .min_count_bit_for_found=32 },
        .decode = subghz_decode_doorbell32,
    },
    [KEYFINDER2] = {
        .name   = "KeyFinder2",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=350, .te_long=1020, .te_delta=150,
                    .min_count_bit_for_found=11 },
        .decode = subghz_decode_keyfinder2,
    },
    [HT680] = {
        .name   = "HT680",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=600, .te_delta=200,
                    .min_count_bit_for_found=36 },
        .decode = subghz_decode_ht680,
    },
    [PRASTEL] = {
        .name   = "Prastel",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=320, .te_long=640, .te_delta=150,
                    .min_count_bit_for_found=42 },
        .decode = subghz_decode_prastel,
    },
    [TELCOMA_EDGE] = {
        .name   = "Telcoma/Cardin EDGE",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1270, .te_long=2540, .te_delta=520,
                    .min_count_bit_for_found=32 },
        .decode = subghz_decode_telcoma_edge,
    },
    [CARDIN_S508] = {
        .name   = "Cardin S508",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_868 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=100, .te_long=200, .te_delta=50,
                    .min_count_bit_for_found=128 },
        .decode = subghz_decode_cardin_s508,
    },
    [BELKORN] = {
        .name   = "BelKorn",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=481, .te_long=962, .te_delta=180,
                    .min_count_bit_for_found=118 },
        .decode = subghz_decode_belkorn,
    },
    [URMET] = {
        .name   = "Urmet",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=5500, .te_delta=150,
                    .min_count_bit_for_found=128 },
        .decode = subghz_decode_urmet,
    },
    [ELERO] = {
        .name   = "Elero",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_868 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=13, .te_long=13, .te_delta=3,
                    .min_count_bit_for_found=232 },
        .decode = subghz_decode_elero,
    },
    [SOMFY_IOHC] = {
        .name   = "Somfy-IOHC",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_868 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=26, .te_long=26, .te_delta=6,
                    .min_count_bit_for_found=88 },
        .decode = subghz_decode_somfy_iohc,
    },
    [ROJAFLEX] = {
        .name   = "RojaFlex-Remote",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=100, .te_long=100, .te_delta=25,
                    .min_count_bit_for_found=72 },
        .decode = subghz_decode_rojaflex,
    },
    [MICROCHIP_HCS361] = {
        .name   = "Microchip-HCS361",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_delta=140,
                    .min_count_bit_for_found=67 },
        .decode = subghz_decode_hcs361,
    },
    [MICROCHIP_HCS362] = {
        .name   = "Microchip-HCS362",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_delta=50,
                    .min_count_bit_for_found=69 },
        .decode = subghz_decode_hcs362,
    },
    [RENAULT_ONE_BUTTON] = {
        .name   = "Renault 1-Button",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = F_ROLLING_433 | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=473, .te_long=946, .te_delta=120,
                    .min_count_bit_for_found=72 },
        .decode = subghz_decode_renault_one_button,
    },
    [ISUZU_STATIC] = {
        .name   = "Isuzu Static",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = F_STATIC_433,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=523, .te_long=1046, .te_delta=120,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_isuzu_static,
    },
    [KIA_MOBIS] = {
        .name   = "Kia Mobis",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=195, .te_long=390, .te_delta=60,
                    .min_count_bit_for_found=72 },
        .decode = subghz_decode_kia_mobis,
    },
    [KIA_DENSO] = {
        .name   = "Kia Denso",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=175, .te_long=350, .te_delta=55,
                    .min_count_bit_for_found=112 },
        .decode = subghz_decode_kia_denso,
    },
    [KIA_FORTE] = {
        .name   = "Kia Forte",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=490, .te_long=980, .te_delta=150,
                    .min_count_bit_for_found=88 },
        .decode = subghz_decode_kia_forte,
    },
    [GM_RFA] = {
        .name   = "GM RFA",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=118, .te_long=236, .te_delta=59,
                    .min_count_bit_for_found=84 },
        .decode = subghz_decode_gm_rfa,
    },
    [SUBARU_V1] = {
        .name   = "Subaru V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=122, .te_long=244, .te_delta=60,
                    .min_count_bit_for_found=56 },
        .decode = subghz_decode_subaru_v1,
    },
    [SUBARU_V2] = {
        .name   = "Subaru V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=700, .te_long=1400, .te_delta=300,
                    .min_count_bit_for_found=128 },
        .decode = subghz_decode_subaru_v2,
    },
    [ISUZU_ROLLING] = {
        .name   = "Isuzu Rolling",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=406, .te_long=812, .te_delta=203,
                    .min_count_bit_for_found=105 },
        .decode = subghz_decode_isuzu_rolling,
    },
    [MITSUBISHI_V0] = {
        .name   = "Mitsubishi V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_868 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=96 },
        .decode = subghz_decode_mitsubishi_v0,
    },
    [OPEL_V0] = {
        .name   = "Opel V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=830, .te_long=5400, .te_delta=300,
                    .min_count_bit_for_found=62 },
        .decode = subghz_decode_opel_v0,
    },
    [CHEVROLET_V0] = {
        .name   = "Chevrolet V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=120, .te_long=240, .te_delta=71,
                    .min_count_bit_for_found=96 },
        .decode = subghz_decode_chevrolet_v0,
    },
    [PORSCHE_CAYENNE] = {
        .name   = "Porsche Cayenne",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=1680, .te_long=3370, .te_delta=500,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_porsche_cayenne,
    },
    [BMW] = {
        .name   = "BMW",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=62, .te_long=124, .te_delta=25,
                    .min_count_bit_for_found=128 },
        .decode = subghz_decode_bmw,
    },
    [MAZDA_SIEMENS] = {
        .name   = "Mazda Siemens",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=100,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_mazda_siemens,
    },
    [MERCEDES_V0] = {
        .name   = "Mercedes V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=150,
                    .min_count_bit_for_found=112 },
        .decode = subghz_decode_mercedes_v0,
    },
    [OPEL_V1] = {
        .name   = "Opel V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=120, .te_long=240, .te_delta=70,
                    .min_count_bit_for_found=93 },
        .decode = subghz_decode_opel_v1,
    },
    [GM] = {
        .name   = "GM",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=500, .te_delta=120,
                    .min_count_bit_for_found=112 },
        .decode = subghz_decode_gm,
    },
    [MERCEDES_V1] = {
        .name   = "Mercedes V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=50, .te_long=100, .te_delta=30,
                    .min_count_bit_for_found=122 },
        .decode = subghz_decode_mercedes_v1,
    },
    [TESLA_CHARGE] = {
        .name   = "Tesla Charge",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=140,
                    .min_count_bit_for_found=50 },
        .decode = subghz_decode_tesla_charge,
    },
    [NIDEC_RKE] = {
        .name   = "Nidec RKE",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=120,
                    .min_count_bit_for_found=56 },
        .decode = subghz_decode_nidec_rke,
    },
    [RENAULT_V2] = {
        .name   = "Renault V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=230, .te_long=460, .te_delta=60,
                    .min_count_bit_for_found=82 },
        .decode = subghz_decode_renault_v2,
    },
    [HYUNDAI_KIA_RIO] = {
        .name   = "Hyundai/Kia RIO",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=312, .te_long=728, .te_delta=150,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_hyundai_kia_rio,
    },
    [SANTA_FE] = {
        .name   = "SantaFe 13-16",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=125, .te_long=375, .te_delta=100,
                    .min_count_bit_for_found=80 },
        .decode = subghz_decode_santa_fe,
    },
    [MARELLI] = {
        .name   = "MARELLI",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Load | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=260, .te_long=520, .te_delta=80,
                    .min_count_bit_for_found=80 },
        .decode = NULL,
    },
    [VAG_POLO] = {
        .name   = "VAG Polo",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=590, .te_delta=130,
                    .min_count_bit_for_found=80 },
        .decode = subghz_decode_vag_polo,
    },
    [DUCATO_V0] = {
        .name   = "Fiat Ducato V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_delta=99,
                    .min_count_bit_for_found=71 },
        .decode = subghz_decode_ducato_v0,
    },
    [HONDA_V6] = {
        .name   = "Honda V6",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=800, .te_long=1600, .te_delta=170,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_honda_v6,
    },
    [HONDA_V4] = {
        .name   = "Honda V4",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=750, .te_long=1100, .te_delta=200,
                    .min_count_bit_for_found=51 },
        .decode = subghz_decode_honda_v4,
    },
    [HONDA_V7] = {
        .name   = "Honda V7",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=480, .te_delta=100,
                    .min_count_bit_for_found=88 },
        .decode = subghz_decode_honda_v7,
    },
    [HONDA_V9] = {
        .name   = "Honda V9",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=63, .te_long=126, .te_delta=25,
                    .min_count_bit_for_found=134 },
        .decode = subghz_decode_honda_v9,
    },
    [HONDA_V2_V3] = {
        .name   = "HondaV2&V3",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=96, .te_long=192, .te_delta=50,
                    .min_count_bit_for_found=100 },
        .decode = subghz_decode_honda_v2_v3,
    },
    [CONTINENTAL_KR5V2X] = {
        .name   = "Continental-KR5V2X",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=100, .te_long=200, .te_delta=25,
                    .min_count_bit_for_found=112 },
        .decode = subghz_decode_continental,
    },
    [HONDA_V10] = {
        .name   = "Honda V10",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=104, .te_long=208, .te_delta=35,
                    .min_count_bit_for_found=96 },
        .decode = subghz_decode_honda_v10,
    },
    [MITSUBISHI_V1] = {
        .name   = "Mitsubishi V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=200, .te_long=400, .te_delta=100,
                    .min_count_bit_for_found=96 },
        .decode = subghz_decode_mitsubishi_v1,
    },
    [MAZDA_V2] = {
        .name   = "Mazda V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=250,
                    .min_count_bit_for_found=63 },
        .decode = subghz_decode_mazda_v2,
    },
    [RENAULT_V1_ARF] = {
        .name   = "Renault V1 (ARF)",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=125, .te_long=250, .te_delta=69,
                    .min_count_bit_for_found=82 },
        .decode = subghz_decode_renault_v1_arf,
    },
    [DATSUN_LADA] = {
        .name   = "Datsun Lada",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=110,
                    .min_count_bit_for_found=88 },
        .decode = subghz_decode_datsun_lada,
    },
    [RENAULT_V4] = {
        .name   = "Renault/xHorse V4",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=125, .te_long=250, .te_delta=70,
                    .min_count_bit_for_found=88 },
        .decode = subghz_decode_renault_v4,
    },
    [OPEL_ROLLING] = {
        .name   = "Opel Rolling",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=450, .te_delta=60,
                    .min_count_bit_for_found=32 },
        .decode = subghz_decode_opel_rolling,
    },
    [VOLVO_S40] = {
        .name   = "Volvo S40",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=300, .te_long=3400, .te_delta=150,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_volvo_s40,
    },
    [LEXUS_UX] = {
        .name   = "Lexus UX",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=348, .te_long=696, .te_delta=174,
                    .min_count_bit_for_found=256 },
        .decode = subghz_decode_lexus_ux,
    },
    [PSA_TWO_BUTTON] = {
        .name   = "PSA 2-Button",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=207, .te_long=414, .te_delta=103,
                    .min_count_bit_for_found=76 },
        .decode = subghz_decode_psa_two_button,
    },
    [VW_1] = {
        .name   = "VW-1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=250,
                    .min_count_bit_for_found=60 },
        .decode = subghz_decode_vw1,
    },
    [LDV_V0] = {
        .name   = "LDV V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=120,
                    .min_count_bit_for_found=128 },
        .decode = subghz_decode_ldv_v0,
    },
    [LEXUS_V0] = {
        .name   = "Lexus V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=350, .te_long=700, .te_delta=150,
                    .min_count_bit_for_found=224 },
        .decode = subghz_decode_lexus_v0,
    },
    [MAZDA_V1] = {
        .name   = "Mazda V1",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=505, .te_long=1010, .te_delta=200,
                    .min_count_bit_for_found=71 },
        .decode = subghz_decode_mazda_v1,
    },
    [BMW_FZV] = {
        .name   = "BMW FZV",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=200,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_bmw_fzv,
    },
    [NISSAN_V0] = {
        .name   = "Nissan V0",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=200,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_nissan_v0,
    },
    [TOYOTA_FOXFW] = {
        .name   = "Toyota (FoxFW)",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=400, .te_long=800, .te_delta=100,
                    .min_count_bit_for_found=66 },
        .decode = subghz_decode_toyota_foxfw,
    },
    [BMW_V2] = {
        .name   = "BMW V2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=150,
                    .min_count_bit_for_found=56 },
        .decode = subghz_decode_bmw_v2,
    },
    [BMW_V3] = {
        .name   = "BMW/Mini V3",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=95, .te_long=190, .te_delta=40,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_bmw_v3,
    },
    [AUDI_V3] = {
        .name   = "Audi V3",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=383, .te_long=766, .te_delta=180,
                    .min_count_bit_for_found=96 },
        .decode = subghz_decode_audi_v3,
    },
    [BMW_CAS3] = {
        .name   = "BMW CAS3",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_868 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=1500, .te_delta=400,
                    .min_count_bit_for_found=64 },
        .decode = subghz_decode_bmw_cas3,
    },
    [SUZUKI_TS002] = {
        .name   = "Suzuki TS002",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=257, .te_long=514, .te_delta=110,
                    .min_count_bit_for_found=72 },
        .decode = subghz_decode_suzuki_ts002,
    },
    [HONDA_KR5V2X1X] = {
        .name   = "Honda-KR5V2X1X",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_FM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=60, .te_long=120, .te_delta=30,
                    .min_count_bit_for_found=120 },
        .decode = subghz_decode_honda_kr5v2x1x,
    },
    [MIC6SC2] = {
        .name   = "MIC6SC2-CarRemote",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=250, .te_long=500, .te_delta=125,
                    .min_count_bit_for_found=48 },
        .decode = subghz_decode_mic6sc2,
    },
    [OPEL_MOKKA] = {
        .name   = "Opel-Mokka",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=100, .te_long=200, .te_delta=50,
                    .min_count_bit_for_found=82 },
        .decode = subghz_decode_opel_mokka,
    },
    [SIEMENS_5WY72XX] = {
        .name   = "Siemens-5WY72XX",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=220, .te_long=440, .te_delta=110,
                    .min_count_bit_for_found=113 },
        .decode = subghz_decode_siemens_5wy72xx,
    },
    [ALPS_FWB1U545] = {
        .name   = "Alps-FWB1U545",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_FM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=500, .te_long=1000, .te_delta=250,
                    .min_count_bit_for_found=76 },
        .decode = subghz_decode_alps_fwb1u545,
    },
    [CODE_ALARM_FRDPC2002] = {
        .name   = "CodeAlarm-FRDPC2002",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_433 |
                  SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable |
                  SubGhzProtocolFlag_Save | SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=550, .te_long=1100, .te_delta=100,
                    .min_count_bit_for_found=60 },
        .decode = subghz_decode_code_alarm,
    },
    [ASTROSTART_2000] = {
        .name   = "Astrostart-2000",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_300 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=326, .te_long=526, .te_delta=80,
                    .min_count_bit_for_found=52 },
        .decode = subghz_decode_astrostart,
    },
    [CHRYSLER_CAR_REMOTE] = {
        .name   = "Chrysler-CarRemote",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_315 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=350, .te_long=700, .te_delta=100,
                    .min_count_bit_for_found=48 },
        .decode = subghz_decode_chrysler_car_remote,
    },
    [COMPUSTAR_1WG3R] = {
        .name   = "Compustar-1WG3R",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=708, .te_long=1076, .te_delta=0,
                    .min_count_bit_for_found=35 },
        .decode = subghz_decode_compustar,
    },
    [AUDIOVOX_PROOE3B] = {
        .name   = "Audiovox-PROOE3B",
        .type   = SubGhzProtocolTypeStatic,
        .flags  = SubGhzProtocolFlag_300 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=445, .te_long=895, .te_delta=0,
                    .min_count_bit_for_found=25 },
        .decode = subghz_decode_audiovox,
    },
    [HITAG2_RKE] = {
        .name   = "Hitag2",
        .type   = SubGhzProtocolTypeDynamic,
        .flags  = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM |
                  SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_Save |
                  SubGhzProtocolFlag_Send,
        .filter = SubGhzProtocolFilter_Auto,
        .timing = { .te_short=240, .te_long=480, .te_delta=120,
                    .min_count_bit_for_found=88 },
        .decode = subghz_decode_hitag2_rke,
    },
};

const uint16_t subghz_protocol_registry_count =
    sizeof(subghz_protocol_registry) / sizeof(subghz_protocol_registry[0]);

/*
 * Build-time check: ensure registry does not exceed legacy array capacity.
 * LEGACY_PROTOCOL_MAX is defined in m1_sub_ghz_decenc.c as 224.
 * If the registry grows beyond this, increase LEGACY_PROTOCOL_MAX or remove
 * legacy array support.
 */
_Static_assert(
    sizeof(subghz_protocol_registry) / sizeof(subghz_protocol_registry[0]) <= 224,
    "Protocol registry exceeds LEGACY_PROTOCOL_MAX (224) — increase the limit");

/*============================================================================*/
/* Registry Lookup Implementations                                             */
/*============================================================================*/

static int subghz_name_compare_normalized(const char *a, const char *b)
{
    unsigned char ca = 0, cb = 0;
    for (;;)
    {
        while (*a && !isalnum((unsigned char)*a)) a++;
        while (*b && !isalnum((unsigned char)*b)) b++;
        ca = (unsigned char)tolower((unsigned char)*a);
        cb = (unsigned char)tolower((unsigned char)*b);
        if (ca != cb || ca == '\0' || cb == '\0')
            return (int)ca - (int)cb;
        a++;
        b++;
    }
}

int16_t subghz_protocol_find_by_name(const char *name)
{
    if (!name) return -1;
    for (uint16_t i = 0; i < subghz_protocol_registry_count; i++) {
        if (subghz_protocol_registry[i].name &&
            subghz_ascii_strcasecmp(subghz_protocol_registry[i].name, name) == 0) {
            return (int16_t)i;
        }
    }
    for (uint16_t i = 0; i < subghz_protocol_registry_count; i++) {
        if (subghz_protocol_registry[i].name &&
            subghz_name_compare_normalized(subghz_protocol_registry[i].name, name) == 0) {
            return (int16_t)i;
        }
    }
    static const struct { const char *alias, *canonical; } aliases[] = {
        { "Auriol_HG0601A", "Auriol HG06061" },
        { "Infactory", "inFactory-TH" },
        { "LaCrosse_TX141THBv2", "TX141THBv2" },
        { "Oregon v2", "Oregon2" },
        { "Honeywell Sec", "Honeywell" },
        { "Continental RKE", "Continental-KR5V2X" },
        { "Continental KR5V2X Car Remote", "Continental-KR5V2X" },
    };
    for (uint32_t a = 0; a < sizeof(aliases) / sizeof(aliases[0]); a++) {
        if (subghz_name_compare_normalized(aliases[a].alias, name) != 0)
            continue;
        for (uint16_t i = 0; i < subghz_protocol_registry_count; i++) {
            if (subghz_protocol_registry[i].name &&
                subghz_name_compare_normalized(subghz_protocol_registry[i].name,
                                               aliases[a].canonical) == 0) {
                return (int16_t)i;
            }
        }
    }
    return -1;
}

const SubGhzProtocolDef* subghz_protocol_get(uint16_t index)
{
    if (index >= subghz_protocol_registry_count) return NULL;
    return &subghz_protocol_registry[index];
}

SubGhzGetStringFn subghz_protocol_get_string_fn(uint16_t index)
{
    switch (index) {
    case KEELOQ:
    case STAR_LINE:
    case JAROLIFT:
        return subghz_signal_format_keeloq_info;
    case CAME_ATOMO:
        return subghz_signal_format_came_atomo_info;
    case NICE_FLOR_S:
        return subghz_signal_format_nice_flor_s_info;
    case ALUTECH_AT4N:
        return subghz_signal_format_alutech_at_4n_info;
    case PHOENIX_V2:
        return subghz_signal_format_phoenix_v2_info;
    default:
        return NULL;
    }
}

const char* subghz_protocol_get_name(uint16_t index)
{
    if (index >= subghz_protocol_registry_count) return NULL;
    return subghz_protocol_registry[index].name;
}

bool subghz_protocol_is_weather(uint16_t index)
{
    const SubGhzProtocolDef *proto = subghz_protocol_get(index);
    return proto != NULL && proto->type == SubGhzProtocolTypeWeather;
}

bool subghz_protocol_is_tpms(uint16_t index)
{
    const SubGhzProtocolDef *proto = subghz_protocol_get(index);
    return proto != NULL && proto->type == SubGhzProtocolTypeTPMS;
}

/*============================================================================*/
/* Registry capability filtering                                               */
/*============================================================================*/

/* M1 modulation presets (indices 0..8). Kept in sync with m1_sub_ghz.c:
 *   0 = AM270, 1 = AM650 → OOK; 2–8 = FSK/GFSK/MSK */
#include "subghz_modem_profile.h"

/* Map a modulation preset index to the registry modulation flag. */
static uint32_t mod_idx_to_flag(uint8_t mod_idx)
{
    if (mod_idx <= 1)
        return SubGhzProtocolFlag_AM;   /* AM270 / AM650 → OOK/AM */
    if (mod_idx < SUBGHZ_MOD_PRESET_COUNT)
        return SubGhzProtocolFlag_FM;   /* FSK/GFSK/MSK variants */
    return 0;
}

/* Map a registry band flag to the [lo, hi] Hz range of the preset table
 * section it corresponds to, so every real preset in that section is kept
 * (e.g. Magellan at 319.5 MHz, Somfy Telis at 433.42 MHz), not just the
 * single preset nearest the nominal centre frequency. */
static bool band_flag_to_hz_range(uint32_t flag, uint32_t *lo_hz, uint32_t *hi_hz)
{
    switch (flag)
    {
        case SubGhzProtocolFlag_300:
        case SubGhzProtocolFlag_315:
            *lo_hz = 300000000UL;
            *hi_hz = 350000000UL;
            return true;
        case SubGhzProtocolFlag_433:
            *lo_hz = 387000000UL;
            *hi_hz = 468000000UL;
            return true;
        case SubGhzProtocolFlag_868:
            *lo_hz = 779000000UL;
            *hi_hz = 928000000UL;
            return true;
        default:
            return false;
    }
}

uint32_t subghz_protocol_mod_mask_for_registry(const SubGhzProtocolDef *registry,
                                                uint16_t count)
{
    uint32_t mask = 0;
    if (!registry || count == 0)
        return mask;

    for (uint16_t i = 0; i < count; i++)
    {
        if (registry[i].flags & SubGhzProtocolFlag_AM)
        {
            mask |= (1u << 0) | (1u << 1);  /* AM270, AM650 */
        }
        if (registry[i].flags & SubGhzProtocolFlag_FM)
        {
            for (uint8_t mod_idx = 2; mod_idx < SUBGHZ_MOD_PRESET_COUNT; mod_idx++)
                mask |= 1u << mod_idx;
        }
    }
    return mask;
}

uint32_t subghz_protocol_mod_mask_for_app_filter(
    const SubGhzProtocolDef *registry,
    uint16_t count,
    SubGhzProtocolFilter app_filter)
{
    uint32_t mask = 0;
    if (!registry || count == 0)
        return mask;

    for (uint16_t i = 0; i < count; i++)
    {
        bool matches = false;
        switch (app_filter)
        {
            case SubGhzProtocolFilter_Weather:
                matches = registry[i].type == SubGhzProtocolTypeWeather;
                break;
            case SubGhzProtocolFilter_TPMS:
                matches = registry[i].type == SubGhzProtocolTypeTPMS;
                break;
            case SubGhzProtocolFilter_Industrial:
                matches = registry[i].filter == SubGhzProtocolFilter_Industrial;
                break;
            default:
                break;
        }
        if (!matches)
            continue;

        if (registry[i].flags & SubGhzProtocolFlag_AM)
            mask |= (1u << 0) | (1u << 1);
        if (registry[i].flags & SubGhzProtocolFlag_FM)
        {
            for (uint8_t mod_idx = 2;
                 mod_idx < SUBGHZ_MOD_PRESET_FORD_FM24K;
                 mod_idx++)
                mask |= 1u << mod_idx;
        }
    }

    /* The Weather Station's receive loop explicitly alternates OOK/2FSK.
     * The generic weather registry flags do not encode that FSK dwell. */
    if (app_filter == SubGhzProtocolFilter_Weather)
        mask |= 1u << SUBGHZ_MOD_PRESET_FM476;

    return mask;
}

uint32_t subghz_protocol_restaurant_pager_mod_mask(
    const SubGhzProtocolDef *registry, uint16_t count)
{
    uint32_t mask = 0;
    if (!registry)
        return mask;

    /* m1_subghz_scene_restaurant_pager.c accepts these two protocols. */
    for (uint16_t i = 0; i < count; i++)
    {
        const char *name = registry[i].name;
        if (name && (strcmp(name, "Princeton") == 0 ||
                     strcmp(name, "SMC5326") == 0))
            mask |= subghz_protocol_mod_mask_for_registry(&registry[i], 1);
    }
    return mask & ((1u << SUBGHZ_MOD_PRESET_FORD_FM24K) - 1u);
}

SubGhzFreqMask subghz_protocol_freq_mask_for_registry(const SubGhzProtocolDef *registry,
                                                       uint16_t count,
                                                       uint8_t mod_idx)
{
    SubGhzFreqMask mask = {0};
    if (!registry || count == 0 || mod_idx >= SUBGHZ_MOD_PRESET_COUNT)
        return mask;

    uint32_t mod_flag = mod_idx_to_flag(mod_idx);
    if (mod_flag == 0)
        return mask;

    /* Build a set of band flags used by any protocol that matches the
     * selected modulation. */
    uint32_t band_flags = 0;
    for (uint16_t i = 0; i < count; i++)
    {
        if ((registry[i].flags & mod_flag) == 0)
            continue;
        band_flags |= registry[i].flags & (SubGhzProtocolFlag_300 |
                                           SubGhzProtocolFlag_315 |
                                           SubGhzProtocolFlag_433 |
                                           SubGhzProtocolFlag_868);
    }

    /* For each used band flag, include every real preset whose frequency
     * falls within that band's section of the table — not just the preset
     * nearest the nominal centre frequency — so protocols like Magellan
     * (319.5 MHz) and Somfy Telis (433.42 MHz) remain selectable. */
    static const uint32_t all_band_flags[] = {
        SubGhzProtocolFlag_300,
        SubGhzProtocolFlag_315,
        SubGhzProtocolFlag_433,
        SubGhzProtocolFlag_868,
    };
    for (uint8_t b = 0; b < 4; b++)
    {
        if (!(band_flags & all_band_flags[b]))
            continue;
        uint32_t lo_hz, hi_hz;
        if (!band_flag_to_hz_range(all_band_flags[b], &lo_hz, &hi_hz))
            continue;
        for (uint16_t p = 0; p < SUBGHZ_FREQ_PRESET_COUNT; p++)
        {
            uint32_t f = subghz_freq_presets[p].freq_hz;
            if (f >= lo_hz && f <= hi_hz)
                subghz_freq_mask_set(&mask, (uint8_t)p);
        }
    }

    /* Always allow the Custom entry so the user can still tune manually.
     * If the modulation itself is unsupported by the registry the mask
     * remains zero, which callers treat as "no frequencies allowed". */
    if (!subghz_freq_mask_is_zero(mask))
        subghz_freq_mask_set(&mask, (uint8_t)SUBGHZ_FREQ_PRESET_CUSTOM);

    return mask;
}

uint32_t subghz_protocol_proto_pirate_mod_mask(void)
{
    return subghz_protocol_mod_mask_for_registry(
        &subghz_protocol_registry[FORD_V0], KIA_V6 - FORD_V0 + 1);
}

SubGhzFreqMask subghz_protocol_proto_pirate_freq_mask(uint8_t mod_idx)
{
    return subghz_protocol_freq_mask_for_registry(
        &subghz_protocol_registry[FORD_V0], KIA_V6 - FORD_V0 + 1, mod_idx);
}

/* subghz_registry_decode_try_fn() has been extracted to subghz_decode_try_fn.c
 * to enable isolated unit testing with a minimal stub registry.  The function
 * is declared in subghz_raw_decoder.h and linked from either this production
 * build or from subghz_decode_try_fn.c. */
