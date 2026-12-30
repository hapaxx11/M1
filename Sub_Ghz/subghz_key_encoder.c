/* See COPYING.txt for license details. */

/*
 * subghz_key_encoder.c
 *
 * KEY→RAW OOK PWM encoder — extracted from sub_ghz_replay_flipper_file()
 * in m1_sub_ghz.c (lines 1735-1850).
 *
 * This module is hardware-independent.  It uses only the protocol registry
 * for timing lookup and performs pure arithmetic for signal generation.
 *
 * M1 Project — Hapax fork
 */

#include <string.h>
#include "subghz_key_encoder.h"
#include "subghz_protocol_registry.h"
#include "subghz_proto_pirate.h"
#include "subghz_ppa.h"
#include "subghz_jlr_v2.h"
#include "subghz_chamberlain_code.h"
#include "subghz_rogue_fixed.h"
#include "subghz_home_fixed.h"
#include "subghz_prastel.h"
#include "subghz_edge_s508.h"
#include "subghz_belkorn.h"
#include "subghz_urmet.h"
#include "subghz_nice_variants.h"
#include "subghz_subaru_v1.h"
#include "subghz_mitsubishi_v0.h"
#include "subghz_porsche_cayenne.h"
#include "subghz_bmw.h"
#include "subghz_mazda_siemens.h"
#include "subghz_sheriff_cfm.h"
#include "subghz_mercedes_v0.h"
#include "subghz_gm.h"
#include "subghz_mercedes_v1.h"
#include "subghz_tesla_charge.h"
#include "subghz_hyundai_kia_rio.h"
#include "subghz_santa_fe.h"
#include "subghz_marelli.h"
#include "subghz_honda_v6.h"
#include "subghz_mitsubishi_v1.h"
#include "subghz_mazda_v2.h"
#include "subghz_mazda_v1.h"
#include "subghz_bmw_v3.h"
#include "subghz_audi_v3.h"
#include "subghz_bmw_cas3.h"
#include "subghz_suzuki_ts002.h"
#include "subghz_astrostart_2000.h"
#include "subghz_compustar_1wg3r.h"
#include "subghz_chrysler_car_remote.h"
#include "subghz_code_alarm_frdpc2002.h"
#include "subghz_mic6sc2.h"
#include "subghz_siemens_5wy72xx.h"
#include "subghz_alps_fwb1u545.h"
#include "subghz_audiovox_pro_oe3b.h"
#include "subghz_hitag2_rke.h"
#include "subghz_hcs.h"
#include "subghz_renault_v1_arf.h"
#include "subghz_datsun_lada.h"
#include "subghz_opel_rolling.h"
#include "subghz_psa_two_button.h"
#include "subghz_vw1.h"
#include "subghz_x10_encoder.h"
#include "subghz_auto_burst.h"
#include "subghz_honda_v5.h"
#include "subghz_honda_kr5v2x1x.h"
#include "subghz_opel_mokka.h"
#include "subghz_continental.h"
#include "subghz_renault_v2.h"
#include "subghz_honda_v7.h"
#include "subghz_nidec_rke.h"
#include "subghz_vag_polo.h"
#include "subghz_honda_v4.h"
#include "subghz_ducato_v0.h"
#include "subghz_bmw_v2.h"
#include "subghz_subaru_v2.h"
#include "subghz_toyota_foxfw.h"
#include "subghz_renault_v4.h"
#include "subghz_honda_v10.h"
#include "subghz_honda_v9.h"
#include "subghz_ldv_v0.h"
#include "subghz_volvo_s40.h"
#include "subghz_bmw_fzv.h"
#include "subghz_nissan_v0.h"
#include "subghz_lexus_ux.h"
#include "subghz_lexus_v0.h"
#include "subghz_honda_v2_v3.h"
#include "subghz_rojaflex.h"
#include "subghz_elero.h"
#include "subghz_somfy_iohc.h"
#include "subghz_opel_v1.h"
#include "subghz_opel_v0.h"

static bool renault_arf_params(const SubGhzKeyParams *params)
{
    return params && params->bit_count == 82u &&
        (subghz_ascii_strcasecmp(params->protocol, "Renault V1") == 0 ||
         subghz_ascii_strcasecmp(params->protocol, "Renault V1 (ARF)") == 0);
}

/*============================================================================*/
/* subghz_key_resolve_timing                                                   */
/*============================================================================*/

uint8_t subghz_key_resolve_timing(const SubGhzKeyParams *params, SubGhzKeyTiming *timing)
{
    if (!params || !timing)
        return SUBGHZ_KEY_ERR_UNSUPPORTED;
    int16_t reg_idx = subghz_protocol_find_by_name(params->protocol);

    /* Weather sensors and TPMS — cannot encode. */
    if (reg_idx >= 0)
    {
        const SubGhzProtocolDef *proto = &subghz_protocol_registry[reg_idx];
        if (proto->type == SubGhzProtocolTypeWeather ||
            proto->type == SubGhzProtocolTypeTPMS)
        {
            return SUBGHZ_KEY_ERR_DYNAMIC;
        }

        /* Rolling-code protocols: only allow replay when the registry explicitly
         * marks the protocol as OOK-PWM-replayable via SubGhzProtocolFlag_PwmKeyReplay.
         *
         * Protocols WITHOUT this flag fall through to SUBGHZ_KEY_ERR_DYNAMIC because
         * they are one of:
         *   - Manchester-encoded (FAAC SLH, Somfy Telis/Keytis, Revers_RB2):
         *       the decoded Key: value cannot be re-encoded using PWM timings
         *   - KeeLoq-cipher-based (KeeLoq, Star Line, Jarolift):
         *       requires manufacturer key decryption; raw counter replay is invalid
         *   - AES-128-encrypted (Hormann BiSecur, Beninca ARC):
         *       not feasible to replay without the AES key
         *   - Ternary / 2-sub-packet (Security+ 1.0):
         *       has a dedicated brute-force counter mode; plain PWM re-encode is wrong
         *   - FSK / bidirectional challenge-response (Security+ 2.0):
         *       not OOK; receiver sends a challenge that must be answered
         *   - Special preamble/start encoding (KIA Seed):
         *       preamble + start-bit format is not standard OOK PWM
         *
         * Protocols WITH SubGhzProtocolFlag_PwmKeyReplay (CAME Atomo, Nice FloR-S,
         * Alutech AT-4N, CAME TWEE, KingGates Stylo4k, Scher-Khan Magicar/Logicar,
         * Toyota, DITEC_GOL4) resolve their registry timing. Nice FloR-S uses the
         * custom 16-parcel path for its table cipher and Nice One/O-Code framing. */
        if (proto->type == SubGhzProtocolTypeDynamic)
        {
            if (!(proto->flags & SubGhzProtocolFlag_PwmKeyReplay))
                return SUBGHZ_KEY_ERR_DYNAMIC;
            /* PwmKeyReplay set: fall through to registry-based timing */
        }
    }

    /* Registry-based timing: use actual te_short / te_long from protocol.
     * This now covers both Static and Dynamic (OOK-PWM-encodable rolling) protocols. */
    if (reg_idx >= 0 &&
        (subghz_protocol_registry[reg_idx].type == SubGhzProtocolTypeStatic ||
         subghz_protocol_registry[reg_idx].type == SubGhzProtocolTypeDynamic) &&
        subghz_protocol_registry[reg_idx].timing.te_short > 0 &&
        subghz_protocol_registry[reg_idx].timing.te_long > 0)
    {
        const SubGhzBlockConst *t = &subghz_protocol_registry[reg_idx].timing;
        timing->te_short = (params->te > 0) ? params->te : t->te_short;
        timing->te_long  = (uint32_t)timing->te_short * t->te_long / t->te_short;
        timing->gap_low  = timing->te_short * 30;
    }
    /* Legacy strstr() fallback for unknown protocols */
    else if (strstr(params->protocol, "Princeton") || strstr(params->protocol, "Gate") ||
             strstr(params->protocol, "Holtek") || strstr(params->protocol, "Linear") ||
             strstr(params->protocol, "SMC5326") || strstr(params->protocol, "Power") ||
             strstr(params->protocol, "iDo"))
    {
        /* 1:3 ratio protocols */
        timing->te_short = (params->te > 0) ? params->te : 350;
        timing->te_long  = timing->te_short * 3;
        timing->gap_low  = timing->te_short * 30;
    }
    else if (strstr(params->protocol, "CAME") || strstr(params->protocol, "Nice") ||
             strstr(params->protocol, "Ansonic"))
    {
        /* 1:2 ratio protocols */
        timing->te_short = (params->te > 0) ? params->te : 320;
        timing->te_long  = timing->te_short * 2;
        timing->gap_low  = timing->te_short * 36;
    }
    else if (params->te > 0)
    {
        /* Generic fallback: unknown protocol, but .sub file provides TE.
         * Use the TE value with a 1:3 ratio — this is the default encoding
         * ratio used by Princeton and most OOK PWM garage/gate protocols.
         * The 1:3 ratio is a heuristic; protocols with 1:2 encoding
         * (CAME, Nice FLO) should be added to the registry for accuracy.
         * This fallback enables best-effort emulation of third-party
         * firmware protocols and regional gate systems not in our registry. */
        timing->te_short = params->te;
        timing->te_long  = timing->te_short * 3;
        timing->gap_low  = timing->te_short * 30;
    }
    else
    {
        return SUBGHZ_KEY_ERR_UNSUPPORTED;
    }

    return SUBGHZ_KEY_OK;
}

/*============================================================================*/
/* subghz_key_encode                                                           */
/*============================================================================*/

uint32_t subghz_key_encode(const SubGhzKeyParams *params,
                            const SubGhzKeyTiming *timing,
                            SubGhzRawPair *out,
                            uint32_t max_pairs,
                            uint8_t repetitions)
{
    if (!params || !timing || !out || max_pairs == 0 || repetitions == 0)
        return 0;

    /* Clamp bit count to 64 (uint64_t max) */
    uint32_t bit_count = params->bit_count;
    if (bit_count > 64) bit_count = 64;
    if (bit_count == 0) return 0;

    /* Each repetition = bit_count data pairs + 1 sync gap pair */
    uint32_t pairs_per_rep = bit_count + 1;
    uint32_t total_pairs   = (uint32_t)repetitions * pairs_per_rep;

    if (total_pairs > max_pairs)
        return 0;   /* overflow */

    uint32_t idx = 0;

    for (uint8_t rep = 0; rep < repetitions; rep++)
    {
        uint64_t mask = 1ULL << (bit_count - 1);

        for (uint32_t b = 0; b < bit_count; b++)
        {
            if (params->key_value & mask)
            {
                /* Bit 1: long HIGH, short LOW */
                out[idx].high_us = timing->te_long;
                out[idx].low_us  = timing->te_short;
            }
            else
            {
                /* Bit 0: short HIGH, long LOW */
                out[idx].high_us = timing->te_short;
                out[idx].low_us  = timing->te_long;
            }
            mask >>= 1;
            idx++;
        }

        /* Sync gap: short HIGH pulse + long LOW gap */
        out[idx].high_us = timing->te_short;
        out[idx].low_us  = timing->gap_low;
        idx++;
    }

    return idx;
}

/*============================================================================*/
/* subghz_low_te_calc_reps                                                     */
/*============================================================================*/

uint8_t subghz_low_te_calc_reps(uint32_t key_te)
{
    if (key_te == 0 || key_te >= 250)
        return 3;

    /* Scale so each burst ≈ 140ms (TE=370, 3 reps baseline).
     * Use ceiling division: ceil(3 * 370 / key_te). */
    uint8_t reps = (uint8_t)((3U * 370U + key_te - 1U) / key_te);
    if (reps > 12) reps = 12;
    if (reps < 3)  reps = 3;
    return reps;
}

/*============================================================================*/
/* Protocol-specific encoders                                                  */
/*============================================================================*/

static bool rogue_fixed_protocol(const char *name, RogueFixedProtocol *protocol)
{
    if (!name)
        return false;
    RogueFixedProtocol value;
    if (subghz_ascii_strcasecmp(name, "Freezer") == 0)
        value = RogueFixedFreezer;
    else if (subghz_ascii_strcasecmp(name, "Faac TM") == 0)
        value = RogueFixedFaacTm;
    else if (subghz_ascii_strcasecmp(name, "Proteco") == 0)
        value = RogueFixedProteco;
    else
        return false;
    if (protocol)
        *protocol = value;
    return true;
}

static bool home_fixed_protocol(const char *name, HomeFixedProtocol *protocol)
{
    if (!name)
        return false;
    HomeFixedProtocol value;
    if (subghz_ascii_strcasecmp(name, "Doorbell32") == 0)
        value = HomeFixedDoorbell32;
    else if (subghz_ascii_strcasecmp(name, "KeyFinder2") == 0)
        value = HomeFixedKeyFinder2;
    else if (subghz_ascii_strcasecmp(name, "HT680") == 0)
        value = HomeFixedHt680;
    else
        return false;
    if (protocol)
        *protocol = value;
    return true;
}

bool subghz_key_has_custom_encoder(const char *protocol)
{
    if (!protocol) return false;
    if (rogue_fixed_protocol(protocol, NULL) || home_fixed_protocol(protocol, NULL))
        return true;
    if (subghz_ascii_strcasecmp(protocol, "Prastel") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Cardin S508") == 0)
        return true;
    if (subghz_ascii_strcasecmp(protocol, "Telcoma/Cardin EDGE") == 0 ||
        subghz_ascii_strcasecmp(protocol, "BelKorn") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Urmet") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Nice FloR-S") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Subaru V1") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Mitsubishi V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Porsche Cayenne") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Porsche AG") == 0 ||
        subghz_ascii_strcasecmp(protocol, "BMW") == 0 ||
        subghz_ascii_strcasecmp(protocol, "BMW/Mini V3") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Audi V3") == 0 ||
        subghz_ascii_strcasecmp(protocol, "BMW CAS3") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Suzuki TS002") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Astrostart-2000") == 0 ||
        subghz_ascii_strcasecmp(protocol, "AstroStart 2000") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Compustar-1WG3R") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Compustar") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Chrysler-CarRemote") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Microchip-HCS361") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Microchip-HCS362") == 0 ||
        subghz_ascii_strcasecmp(protocol, "CodeAlarm-FRDPC2002") == 0 ||
        subghz_ascii_strcasecmp(protocol, "MIC6SC2-CarRemote") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Siemens-5WY72XX") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Alps-FWB1U545") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Cardin S508") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Renault 1-Button") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Isuzu Static") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Kia Mobis") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Kia Denso") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Kia Forte") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Honda V5") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Honda-KR5V2X1X") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Opel-Mokka") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Continental-KR5V2X") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Renault V2") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Honda V7") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Nidec RKE") == 0 ||
        subghz_ascii_strcasecmp(protocol, "VAG Polo") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Honda V4") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Fiat Ducato V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "BMW V2") == 0 ||
        subghz_ascii_strcasecmp(protocol, "GM RFA") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Isuzu Rolling") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Chevrolet V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Subaru V2") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Toyota (FoxFW)") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Toyota") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Renault/xHorse V4") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Renault V4") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Honda V10") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Honda V9") == 0 ||
        subghz_ascii_strcasecmp(protocol, "LDV V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Volvo S40") == 0 ||
        subghz_ascii_strcasecmp(protocol, "BMW FZV") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Nissan V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Lexus UX") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Lexus V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "HondaV2&V3") == 0 ||
        subghz_ascii_strcasecmp(protocol, "RojaFlex-Remote") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Elero") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Somfy-IOHC") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Opel V1") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Opel V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Audiovox-PROOE3B") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Audiovox PRO") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Hitag2") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Mazda Siemens") == 0 ||
        subghz_ascii_strcasecmp(protocol, "MazdaSiemens") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Sheriff CFM") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Mercedes V0") == 0 ||
        subghz_ascii_strcasecmp(protocol, "GM") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Mercedes V1") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Tesla Charge") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Hyundai/Kia RIO") == 0 ||
        subghz_ascii_strcasecmp(protocol, "SantaFe 13-16") == 0 ||
        subghz_ascii_strcasecmp(protocol, "MARELLI") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Honda V6") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Mitsubishi V1") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Mazda V2") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Mazda V1") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Renault V1 (ARF)") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Datsun Lada") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Opel Rolling") == 0 ||
        subghz_ascii_strcasecmp(protocol, "PSA 2-Button") == 0 ||
        subghz_ascii_strcasecmp(protocol, "VW-1") == 0 ||
        subghz_ascii_strcasecmp(protocol, "X10") == 0 ||
        subghz_ascii_strcasecmp(protocol, "FireCracker") == 0)
        return true;
    if (subghz_ascii_strcasecmp(protocol, "Magellan") == 0)
        return true;
    if (subghz_ascii_strcasecmp(protocol, "PPA") == 0 ||
        subghz_ascii_strcasecmp(protocol, "JLR V2") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Cham_Code") == 0 ||
        subghz_ascii_strcasecmp(protocol, "Cham_Tristate") == 0)
        return true;
    if (subghz_proto_pirate_is_supported(protocol))
        return true;
    return false;
}


/*
 * Magellan encoder — implements the Magellan alarm/sensor on-air protocol.
 *
 * Magellan protocol uses a unique framing (all timings in µs):
 *   Header:    800µs HIGH + 200µs LOW, then 12× (200µs HIGH + 200µs LOW),
 *              then 200µs HIGH + 400µs LOW
 *   Start bit: 1200µs HIGH + 400µs LOW
 *   Data bits: 32 bits, MSB first:
 *     Bit 1: 200µs HIGH + 400µs LOW  (te_short + te_long) — INVERTED vs standard OOK
 *     Bit 0: 400µs HIGH + 200µs LOW  (te_long  + te_short) — INVERTED vs standard OOK
 *   Stop bit:  200µs HIGH + 40000µs LOW  (te_short + te_long×100)
 *
 * te_short=200, te_long=400
 * Protocol is fixed 32-bit; bit_count must equal 32.
 * Total: 1 + 12 + 1 + 1 + 32 + 1 = 48 pairs per repetition
 */
static uint32_t subghz_key_encode_magellan(const SubGhzKeyParams *params,
                                            SubGhzRawPair *out,
                                            uint32_t max_pairs,
                                            uint8_t repetitions)
{
    /* Magellan protocol is fixed 32-bit; reject any other bit count */
    if (params->bit_count != 32)
        return 0;

    const uint32_t TE_SHORT = 200;
    const uint32_t TE_LONG  = 400;

    uint32_t total_pairs = (uint32_t)SUBGHZ_MAGELLAN_PAIRS_PER_REP * repetitions;
    if (total_pairs > max_pairs)
        return 0;

    uint32_t idx = 0;

    for (uint8_t rep = 0; rep < repetitions; rep++)
    {
        /* Header burst: 800µs HIGH (4×te_short) + 200µs LOW */
        out[idx].high_us = TE_SHORT * 4;
        out[idx].low_us  = TE_SHORT;
        idx++;

        /* Header toggle: 12× (200µs HIGH + 200µs LOW) */
        for (uint8_t i = 0; i < 12; i++)
        {
            out[idx].high_us = TE_SHORT;
            out[idx].low_us  = TE_SHORT;
            idx++;
        }

        /* Header end: 200µs HIGH + 400µs LOW */
        out[idx].high_us = TE_SHORT;
        out[idx].low_us  = TE_LONG;
        idx++;

        /* Start bit: 1200µs HIGH (3×te_long) + 400µs LOW */
        out[idx].high_us = TE_LONG * 3;
        out[idx].low_us  = TE_LONG;
        idx++;

        /* Data bits: MSB first, INVERTED polarity (bit_count validated == 32 above) */
        uint64_t mask = 1ULL << (params->bit_count - 1);
        for (uint32_t b = 0; b < params->bit_count; b++)
        {
            if (params->key_value & mask)
            {
                /* Bit 1: SHORT HIGH + LONG LOW (inverted vs standard OOK PWM) */
                out[idx].high_us = TE_SHORT;
                out[idx].low_us  = TE_LONG;
            }
            else
            {
                /* Bit 0: LONG HIGH + SHORT LOW (inverted vs standard OOK PWM) */
                out[idx].high_us = TE_LONG;
                out[idx].low_us  = TE_SHORT;
            }
            mask >>= 1;
            idx++;
        }

        /* Stop bit: 200µs HIGH + 40000µs LOW (te_long × 100) */
        out[idx].high_us = TE_SHORT;
        out[idx].low_us  = TE_LONG * 100;
        idx++;
    }

    return idx;
}

uint32_t subghz_key_encode_custom(const SubGhzKeyParams *params,
                                   SubGhzRawPair *out,
                                   uint32_t max_pairs,
                                   uint8_t repetitions)
{
    if (!params || !out || max_pairs == 0 || repetitions == 0 || params->protocol[0] == '\0')
        return 0;

    if (subghz_ascii_strcasecmp(params->protocol, "Magellan") == 0)
        return subghz_key_encode_magellan(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "PPA") == 0)
        return subghz_ppa_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "JLR V2") == 0)
        return subghz_jlr_v2_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Cham_Code") == 0)
        return subghz_chamberlain_encode(params, false, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Cham_Tristate") == 0)
        return subghz_chamberlain_encode(params, true, out, max_pairs, repetitions);

    RogueFixedProtocol rogue_protocol;
    if (rogue_fixed_protocol(params->protocol, &rogue_protocol))
        return rogue_fixed_encode(rogue_protocol, params, out, max_pairs,
                                  repetitions);

    HomeFixedProtocol home_protocol;
    if (home_fixed_protocol(params->protocol, &home_protocol))
        return home_fixed_encode(home_protocol, params, out, max_pairs,
                                 repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Prastel") == 0)
        return prastel_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Telcoma/Cardin EDGE") == 0)
        return edge_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BelKorn") == 0)
        return belkorn_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Urmet") == 0)
        return urmet_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Nice FloR-S") == 0)
        return nice_variants_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Subaru V1") == 0)
        return subghz_subaru_v1_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mitsubishi V0") == 0) {
        if (params->bit_count == 61u) {
            SubGhzKeyParams kia = *params;
            strcpy(kia.protocol, "Kia V0");
            return subghz_proto_pirate_encode(&kia, out, max_pairs, repetitions);
        }
        return subghz_mitsubishi_v0_encode(params, out, max_pairs, repetitions);
    }

    if (subghz_ascii_strcasecmp(params->protocol, "Porsche Cayenne") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Porsche AG") == 0)
        return subghz_porsche_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW") == 0)
        return subghz_bmw_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW/Mini V3") == 0)
        return subghz_bmw_v3_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Audi V3") == 0)
        return subghz_audi_v3_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW CAS3") == 0)
        return subghz_bmw_cas3_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Suzuki TS002") == 0)
        return subghz_suzuki_ts002_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Astrostart-2000") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "AstroStart 2000") == 0)
        return subghz_astrostart_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Compustar-1WG3R") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Compustar") == 0)
        return subghz_compustar_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Chrysler-CarRemote") == 0)
        return subghz_chrysler_car_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Microchip-HCS361") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Microchip-HCS362") == 0)
        return hcs_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "CodeAlarm-FRDPC2002") == 0)
        return subghz_code_alarm_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "MIC6SC2-CarRemote") == 0)
        return subghz_mic6sc2_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Siemens-5WY72XX") == 0)
        return subghz_siemens_5wy72xx_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Alps-FWB1U545") == 0)
        return subghz_alps_fwb1u545_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Cardin S508") == 0)
        return s508_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Renault 1-Button") == 0)
        return renault_one_button_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Isuzu Static") == 0)
        return isuzu_static_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Kia Mobis") == 0)
        return kia_mobis_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Kia Denso") == 0)
        return kia_denso_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Kia Forte") == 0)
        return kia_forte_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V5") == 0)
        return subghz_honda_v5_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda-KR5V2X1X") == 0)
        return subghz_honda_kr5v2x1x_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel-Mokka") == 0)
        return subghz_opel_mokka_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Continental-KR5V2X") == 0)
        return subghz_continental_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Renault V2") == 0)
        return subghz_renault_v2_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V7") == 0)
        return subghz_honda_v7_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Nidec RKE") == 0)
        return subghz_nidec_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "VAG Polo") == 0)
        return subghz_vag_polo_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V4") == 0)
        return subghz_honda_v4_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Fiat Ducato V0") == 0)
        return subghz_ducato_v0_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW V2") == 0)
        return subghz_bmw_v2_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "GM RFA") == 0)
        return gm_rfa_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Isuzu Rolling") == 0)
        return isuzu_rolling_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Chevrolet V0") == 0)
        return chevrolet_v0_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Subaru V2") == 0)
        return subghz_subaru_v2_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Toyota (FoxFW)") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Toyota") == 0)
        return subghz_toyota_foxfw_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Renault/xHorse V4") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Renault V4") == 0)
        return subghz_renault_v4_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V10") == 0)
        return subghz_honda_v10_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V9") == 0)
        return subghz_honda_v9_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "LDV V0") == 0)
        return subghz_ldv_v0_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Volvo S40") == 0)
        return subghz_volvo_s40_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW FZV") == 0)
        return subghz_bmw_fzv_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Nissan V0") == 0)
        return subghz_nissan_v0_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Lexus UX") == 0)
        return subghz_lexus_ux_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Lexus V0") == 0)
        return subghz_lexus_v0_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "HondaV2&V3") == 0)
        return subghz_honda_v2_v3_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "RojaFlex-Remote") == 0)
        return rojaflex_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Elero") == 0)
        return elero_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Somfy-IOHC") == 0)
        return somfy_iohc_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel V1") == 0)
        return subghz_opel_v1_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel V0") == 0)
        return subghz_opel_v0_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Audiovox-PROOE3B") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Audiovox PRO") == 0)
        return subghz_audiovox_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Hitag2") == 0)
        return subghz_hitag2_rke_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mazda Siemens") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "MazdaSiemens") == 0)
        return subghz_mazda_siemens_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Sheriff CFM") == 0)
        return subghz_sheriff_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mercedes V0") == 0)
        return subghz_mercedes_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "GM") == 0)
        return subghz_gm_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mercedes V1") == 0)
        return subghz_mercedes_v1_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Tesla Charge") == 0)
        return subghz_tesla_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Hyundai/Kia RIO") == 0)
        return subghz_hyundai_kia_rio_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "SantaFe 13-16") == 0)
        return subghz_santa_fe_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "MARELLI") == 0)
        return subghz_marelli_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V6") == 0)
        return subghz_honda_v6_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mitsubishi V1") == 0)
        return subghz_mitsubishi_v1_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mazda V2") == 0)
        return subghz_mazda_v2_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mazda V1") == 0)
        return subghz_mazda_v1_encode(params, out, max_pairs, repetitions);

    if (renault_arf_params(params))
        return subghz_renault_v1_arf_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Datsun Lada") == 0)
        return subghz_datsun_lada_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel Rolling") == 0)
        return subghz_opel_rolling_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "PSA 2-Button") == 0)
        return subghz_psa_two_button_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "VW-1") == 0)
        return subghz_vw1_encode(params, out, max_pairs, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "X10") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "FireCracker") == 0)
        return subghz_x10_encode(params, out, max_pairs, repetitions);

    if (subghz_proto_pirate_is_supported(params->protocol))
        return subghz_proto_pirate_encode(params, out, max_pairs, repetitions);

    return 0;  /* No custom encoder for this protocol */
}

uint8_t subghz_key_custom_default_repetitions(const SubGhzKeyParams *params)
{
    if (params && params->repeat > 0u && params->repeat <= 255u)
        return (uint8_t)params->repeat;
    if (params && (subghz_ascii_strcasecmp(params->protocol, "Mazda Siemens") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "MazdaSiemens") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "BMW FZV") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Lexus UX") == 0))
        return 4;
    RogueFixedProtocol protocol;
    if (params && rogue_fixed_protocol(params->protocol, &protocol) &&
        protocol == RogueFixedProteco)
        return 10;
    HomeFixedProtocol home_protocol;
    if (params && home_fixed_protocol(params->protocol, &home_protocol)) {
        if (home_protocol == HomeFixedDoorbell32)
            return 10;
        if (home_protocol == HomeFixedKeyFinder2)
            return 5;
    }
    if (params && subghz_ascii_strcasecmp(params->protocol,
                                           "Telcoma/Cardin EDGE") == 0)
        return 6;
    if (params && subghz_ascii_strcasecmp(params->protocol, "Urmet") == 0)
        return 5;
    if (params && (subghz_ascii_strcasecmp(params->protocol, "Nice FloR-S") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Subaru V1") == 0 ||
                   (subghz_ascii_strcasecmp(params->protocol, "Mitsubishi V0") == 0 &&
                    params->bit_count == 96u) ||
                   subghz_ascii_strcasecmp(params->protocol, "Porsche Cayenne") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Porsche AG") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "BMW") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "BMW/Mini V3") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Audi V3") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "BMW CAS3") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Suzuki TS002") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Astrostart-2000") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "AstroStart 2000") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Compustar-1WG3R") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Compustar") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Chrysler-CarRemote") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Audiovox-PROOE3B") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Audiovox PRO") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Sheriff CFM") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Mercedes V0") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "GM") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Mercedes V1") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Tesla Charge") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Hyundai/Kia RIO") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "SantaFe 13-16") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "MARELLI") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Honda V6") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Mitsubishi V1") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Mazda V2") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Mazda V1") == 0 ||
                   renault_arf_params(params) ||
                   subghz_ascii_strcasecmp(params->protocol, "Datsun Lada") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Opel Rolling") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "PSA 2-Button") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "VW-1") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Lexus V0") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "HondaV2&V3") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "RojaFlex-Remote") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Elero") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Somfy-IOHC") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Opel V1") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "Opel V0") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "X10") == 0 ||
                   subghz_ascii_strcasecmp(params->protocol, "FireCracker") == 0))
        return 1;
    return 3;
}

uint32_t subghz_key_custom_required_pairs(const SubGhzKeyParams *params,
                                           uint8_t repetitions)
{
    if (!params || params->protocol[0] == '\0' || repetitions == 0)
        return 0;

    if (subghz_ascii_strcasecmp(params->protocol, "Magellan") == 0)
    {
        if (params->bit_count != 32)
            return 0;  /* Invalid Magellan bit count */
        return (uint32_t)SUBGHZ_MAGELLAN_PAIRS_PER_REP * repetitions;
    }

    if (subghz_ascii_strcasecmp(params->protocol, "PPA") == 0)
        return subghz_ppa_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "JLR V2") == 0)
        return subghz_jlr_v2_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Cham_Code") == 0)
        return subghz_chamberlain_required_pairs(params, false, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Cham_Tristate") == 0)
        return subghz_chamberlain_required_pairs(params, true, repetitions);

    RogueFixedProtocol rogue_protocol;
    if (rogue_fixed_protocol(params->protocol, &rogue_protocol))
        return rogue_fixed_required_pairs(rogue_protocol, params, repetitions);

    HomeFixedProtocol home_protocol;
    if (home_fixed_protocol(params->protocol, &home_protocol))
        return home_fixed_required_pairs(home_protocol, params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Prastel") == 0)
        return prastel_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Telcoma/Cardin EDGE") == 0)
        return edge_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BelKorn") == 0)
        return belkorn_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Urmet") == 0)
        return urmet_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Nice FloR-S") == 0)
        return nice_variants_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Subaru V1") == 0)
        return subghz_subaru_v1_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mitsubishi V0") == 0) {
        if (params->bit_count == 61u) {
            SubGhzKeyParams kia = *params;
            strcpy(kia.protocol, "Kia V0");
            return subghz_proto_pirate_required_pairs(&kia, repetitions);
        }
        return subghz_mitsubishi_v0_required_pairs(params, repetitions);
    }

    if (subghz_ascii_strcasecmp(params->protocol, "Porsche Cayenne") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Porsche AG") == 0)
        return subghz_porsche_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW") == 0)
        return subghz_bmw_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW/Mini V3") == 0)
        return subghz_bmw_v3_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Audi V3") == 0)
        return subghz_audi_v3_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW CAS3") == 0)
        return subghz_bmw_cas3_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Suzuki TS002") == 0)
        return subghz_suzuki_ts002_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Astrostart-2000") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "AstroStart 2000") == 0)
        return subghz_astrostart_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Compustar-1WG3R") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Compustar") == 0)
        return subghz_compustar_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Chrysler-CarRemote") == 0)
        return subghz_chrysler_car_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Microchip-HCS361") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Microchip-HCS362") == 0)
        return hcs_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "CodeAlarm-FRDPC2002") == 0)
        return subghz_code_alarm_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "MIC6SC2-CarRemote") == 0)
        return subghz_mic6sc2_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Siemens-5WY72XX") == 0)
        return subghz_siemens_5wy72xx_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Alps-FWB1U545") == 0)
        return subghz_alps_fwb1u545_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Cardin S508") == 0)
        return s508_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Renault 1-Button") == 0)
        return renault_one_button_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Isuzu Static") == 0)
        return isuzu_static_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Kia Mobis") == 0)
        return kia_mobis_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Kia Denso") == 0)
        return kia_denso_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Kia Forte") == 0)
        return kia_forte_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V5") == 0)
        return subghz_honda_v5_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda-KR5V2X1X") == 0)
        return subghz_honda_kr5v2x1x_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel-Mokka") == 0)
        return subghz_opel_mokka_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Continental-KR5V2X") == 0)
        return subghz_continental_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Renault V2") == 0)
        return subghz_renault_v2_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V7") == 0)
        return subghz_honda_v7_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Nidec RKE") == 0)
        return subghz_nidec_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "VAG Polo") == 0)
        return subghz_vag_polo_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V4") == 0)
        return subghz_honda_v4_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Fiat Ducato V0") == 0)
        return subghz_ducato_v0_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW V2") == 0)
        return subghz_bmw_v2_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "GM RFA") == 0)
        return gm_rfa_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Isuzu Rolling") == 0)
        return isuzu_rolling_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Chevrolet V0") == 0)
        return chevrolet_v0_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Subaru V2") == 0)
        return subghz_subaru_v2_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Toyota (FoxFW)") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Toyota") == 0)
        return subghz_toyota_foxfw_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Renault/xHorse V4") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Renault V4") == 0)
        return subghz_renault_v4_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V10") == 0)
        return subghz_honda_v10_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V9") == 0)
        return subghz_honda_v9_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "LDV V0") == 0)
        return subghz_ldv_v0_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Volvo S40") == 0)
        return subghz_volvo_s40_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "BMW FZV") == 0)
        return subghz_bmw_fzv_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Nissan V0") == 0)
        return subghz_nissan_v0_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Lexus UX") == 0)
        return subghz_lexus_ux_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Lexus V0") == 0)
        return subghz_lexus_v0_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "HondaV2&V3") == 0)
        return subghz_honda_v2_v3_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "RojaFlex-Remote") == 0)
        return rojaflex_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Elero") == 0)
        return elero_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Somfy-IOHC") == 0)
        return somfy_iohc_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel V1") == 0)
        return subghz_opel_v1_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel V0") == 0)
        return subghz_opel_v0_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Audiovox-PROOE3B") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "Audiovox PRO") == 0)
        return subghz_audiovox_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Hitag2") == 0)
        return subghz_hitag2_rke_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mazda Siemens") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "MazdaSiemens") == 0)
        return subghz_mazda_siemens_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Sheriff CFM") == 0)
        return subghz_sheriff_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mercedes V0") == 0)
        return subghz_mercedes_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "GM") == 0)
        return subghz_gm_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mercedes V1") == 0)
        return subghz_mercedes_v1_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Tesla Charge") == 0)
        return subghz_tesla_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Hyundai/Kia RIO") == 0)
        return subghz_hyundai_kia_rio_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "SantaFe 13-16") == 0)
        return subghz_santa_fe_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "MARELLI") == 0)
        return subghz_marelli_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Honda V6") == 0)
        return subghz_honda_v6_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mitsubishi V1") == 0)
        return subghz_mitsubishi_v1_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mazda V2") == 0)
        return subghz_mazda_v2_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Mazda V1") == 0)
        return subghz_mazda_v1_required_pairs(params, repetitions);

    if (renault_arf_params(params))
        return subghz_renault_v1_arf_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Datsun Lada") == 0)
        return subghz_datsun_lada_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "Opel Rolling") == 0)
        return subghz_opel_rolling_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "PSA 2-Button") == 0)
        return subghz_psa_two_button_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "VW-1") == 0)
        return subghz_vw1_required_pairs(params, repetitions);

    if (subghz_ascii_strcasecmp(params->protocol, "X10") == 0 ||
        subghz_ascii_strcasecmp(params->protocol, "FireCracker") == 0)
        return subghz_x10_required_pairs(params, repetitions);

    if (subghz_proto_pirate_is_supported(params->protocol))
        return subghz_proto_pirate_required_pairs(params, repetitions);

    return 0;  /* No custom encoder for this protocol */
}
