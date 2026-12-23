/* See COPYING.txt for license details. */

/*
*
*  m1_sub_ghz_decenc.h
*
*  M1 sub-ghz decoding encoding
*
* M1 Project
*
*/
#ifndef _M1_SUB_GHZ_DECENC_H
#define _M1_SUB_GHZ_DECENC_H

#include <stdint.h>
#include <stdbool.h>
#include "m1_sub_ghz.h"

#define SUBGHZ_RAW_DATA_PULSE_COUNT_MAX		20

#define INTERPACKET_GAP_MIN					1500 // uS
/*
 * Packet-boundary gap used while the Weather Station scene is active.
 * Weather PPM protocols encode a data bit as a gap of up to ~4 ms (e.g.
 * infactory/Kedsum bit '1' = 4000 us), which is far above the generic
 * 1.5 ms threshold — with the generic value every weather frame was split
 * into fragments and never decoded.  Sensor sync gaps are 8-9 ms, so 5 ms
 * separates frames while keeping their bit gaps inside one packet.
 */
#define WEATHER_INTERPACKET_GAP_MIN			5000 // uS
/*
 * Maximum number of sliding start offsets (one bit period = two pulses each)
 * tried when decoding a weather burst that failed to decode at offset 0.
 */
#define WEATHER_DECODE_MAX_OFFSETS			8
#define INTERPACKET_GAP_MAX					80000//5000 // uS
#define PACKET_PULSE_TIME_MIN				50  // uS — admits short automotive symbols
                                                //   variants with te≈125µs whose Flipper-recorded
                                                //   RAW files contain jitter-shortened gaps (~104µs)
/* Minimum pulse count to trigger decode.  Set to 40 so that Security+ 1.0
 * sub-packets (41-42 pulses each) are captured.  Princeton 24-bit generates
 * 48 pulses so is unaffected.  Shorter protocols (CAME 12-bit = 24 pulses)
 * still fall below this threshold unless they repeat within one capture window. */
#define PACKET_PULSE_COUNT_MIN				40 // was 48 (24 bits)
#define PACKET_PULSE_COUNT_MAX				1280 // includes ProtoPirate Honda V2/Ford V1 full
                                                 //   preambles + terminal gap, and gapless
                                                 //   Kia V2 two-burst uploads

#define PACKET_PULSE_TIME_TOLERANCE20		20 // percentage
#define PACKET_PULSE_TIME_TOLERANCE25		25
#define PACKET_PULSE_TIME_TOLERANCE30		30

/* Several automotive keyfobs carry intra-frame symbols longer than the
 * generic 1.5 ms packet boundary (Kia V1 te_long = 1.6 ms, Honda V1
 * te_long = 2 ms, Ford V0 has a 3.5 ms mid-frame gap).  When such a pulse
 * arrives but the accumulated buffer did not decode, the capture stays
 * open across the gap instead of resetting; a gap of INTERPACKET_REOPEN_MAX
 * or longer still hard-separates captures (the affected fobs use repeat
 * gaps of 25 ms and up). */
#define INTERPACKET_REOPEN_MAX				16000 // uS

typedef struct SubGHz_protocol
{
    uint16_t te_short;
    uint16_t te_long;
    uint8_t te_tolerance;
    uint8_t preamble_bits;
    uint16_t data_bits;
} SubGHz_protocol_t;


typedef struct
{
    bool (*subghz_data_ready)(void);
    bool (*subghz_raw_data_ready)(void);
    void (*subghz_reset_data)(void);
    uint64_t (*subghz_get_decoded_value)(void);
    uint16_t (*subghz_get_decoded_bitlength)(void);
    uint16_t (*subghz_get_decoded_delay)(void);
    uint16_t (*subghz_get_decoded_protocol)(void);
    int16_t (*subghz_get_decoded_rssi)(void);
    uint16_t *(*subghz_get_rawdata)(void);
    uint8_t (*subghz_pulse_handler)(uint16_t duration);
    bool (*subghz_decode_protocol)(const uint16_t p, uint16_t changeCount);

    uint64_t n64_decodedvalue;
    uint32_t n32_serialnumber;
    uint32_t n32_rollingcode;
    uint64_t n32_key2;   /* Protocol-specific 2nd key word; Ford V1 uses all 64 bits */
    uint8_t n8_buttonid;
    int16_t ndecodedrssi;
    uint16_t ndecodedbitlength;
    uint16_t ndecodeddelay;
    uint16_t ndecodedprotocol;
    uint16_t npulsecount;
    uint16_t ntx_raw_repeat;
    uint32_t ntx_raw_len;
    uint32_t ntx_raw_src;
    uint32_t ntx_raw_dest;
    volatile uint8_t pulse_det_stat; // Updated in interrupt
    volatile uint8_t pulse_det_pol; // Updated in interrupt
    uint16_t pulse_times[PACKET_PULSE_COUNT_MAX];
    uint8_t capture_frame[40];
    uint8_t capture_frame_len;
} SubGHz_DecEnc_t;

typedef struct
{
    uint32_t frequency;
    uint64_t key;
    uint16_t protocol;
    int16_t rssi;
    uint16_t *raw_data;
    uint16_t te;
    uint16_t bit_len;
    bool raw;
    uint8_t capture_frame[40];
    uint8_t capture_frame_len;
    /* Extended fields — populated by protocol decoders that set them */
    uint32_t serial_number;
    uint32_t rolling_code;
    uint64_t key2;        /* Protocol-specific auxiliary key/tail; 0 otherwise */
    uint8_t  button_id;
} SubGHz_Dec_Info_t;

/*============================================================================*/
/* Signal History Ring Buffer                                                  */
/*============================================================================*/
#define SUBGHZ_HISTORY_MAX   50   /* Maximum signals stored in history */

typedef struct {
    SubGHz_Dec_Info_t info;       /* Decoded signal data (no raw_data ptr) */
    uint32_t frequency;           /* Capture frequency in Hz */
    uint8_t  count;               /* Duplicate reception count (1 = first) */
} SubGHz_History_Entry_t;

typedef struct {
    SubGHz_History_Entry_t entries[SUBGHZ_HISTORY_MAX];
    uint8_t  count;               /* Number of valid entries (0..SUBGHZ_HISTORY_MAX) */
    uint8_t  head;                /* Next write position (circular) */
} SubGHz_History_t;

void subghz_history_reset(SubGHz_History_t *hist);

/**
 * Default-behaviour insertion: equivalent to subghz_history_add_ex() with
 * remove_duplicates=true and delete_old_signals=true.  Kept as the legacy
 * 3-arg API so existing callers (and host unit tests covering the default
 * semantics) do not need to change.
 */
uint8_t subghz_history_add(SubGHz_History_t *hist, const SubGHz_Dec_Info_t *info, uint32_t freq_hz);

/**
 * Toggle-aware insertion used by the Read scene.
 *
 * @param remove_duplicates  When true, a reception that matches the most
 *                           recent entry on (protocol, key, bit_len) is
 *                           merged into that entry (count++ / refresh RSSI)
 *                           instead of producing a new row.  When false,
 *                           every reception adds a new row.
 * @param delete_old_signals When true, a new entry inserted into a full ring
 *                           evicts the oldest entry (the existing wrap
 *                           behaviour).  When false, a full ring drops the
 *                           new entry instead, preserving the oldest
 *                           captures.
 *
 * Returns the post-insert entry count.
 */
uint8_t subghz_history_add_ex(SubGHz_History_t *hist, const SubGHz_Dec_Info_t *info,
                              uint32_t freq_hz,
                              bool remove_duplicates, bool delete_old_signals);

const SubGHz_History_Entry_t *subghz_history_get(const SubGHz_History_t *hist, uint8_t idx);

enum {
	PRINCETON = 0,
	SECURITY_PLUS_20,
	CAME_12BIT,
	NICE_FLO,
	LINEAR_10BIT,
	HOLTEK_HT12E,
	KEELOQ,
	OREGON_V2,
	ACURITE,
	LACROSSE_TX,
	FAAC_SLH,
	HORMANN,
	MARANTEC,
	SOMFY_TELIS,
	STAR_LINE,
	GATE_TX,
	SMC5326,
	POWER_SMART,
	IDO,
	ANSONIC,
	INFACTORY,
	SCHRADER_TPMS,
	/* --- New protocols (added after original 23) --- */
	SECURITY_PLUS_10,
	CLEMSA,
	DOITRAND,
	BETT,
	NERO_RADIO,
	FIREFLY,
	CAME_TWEE,
	CAME_ATOMO,
	NICE_FLOR_S,
	ALUTECH_AT4N,
	CENTURION,
	KINGGATES_STYLO,
	MEGACODE,
	MASTERCODE,
	CHAMBERLAIN_7BIT,
	CHAMBERLAIN_8BIT,
	CHAMBERLAIN_9BIT,
	DOOYA,
	HONEYWELL,
	INTERTECHNO,
	ELRO,
	AMBIENT_WEATHER,
	BRESSER_3CH,
	BRESSER_5IN1,
	BRESSER_6IN1,
	TFA_DOSTMANN,
	NEXUS_TH,
	THERMOPRO_TX2,
	GT_WT03,
	SCHER_KHAN_MAGICAR,
	SCHER_KHAN_LOGICAR,
	TOYOTA,
	BIN_RAW,
	/* --- Flipper compatibility protocols --- */
	DICKERT_MAHS,
	FERON,
	GANGQI,
	HAY21,
	HOLLARM,
	HOLTEK_BASE,
	INTERTECHNO_V3,
	KIA_SEED,
	LEGRAND,
	LINEAR_DELTA3,
	MAGELLAN,
	MARANTEC24,
	NERO_SKETCH,
	PHOENIX_V2,
	REVERS_RB2,
	ROGER,
	SOMFY_KEYTIS,
	/* --- Weather/Sensor protocols --- */
	AURIOL_AHFL,
	AURIOL_HG0601A,
	GT_WT02,
	KEDSUM_TH,
	SOLIGHT_TE44,
	THERMOPRO_TX4,
	VAUNO_EN8822C,
	ACURITE_606TX,
	ACURITE_609TXC,
	EMOS_E601X,
	LACROSSE_TX141THBV2,
	WENDOX_W6726,
	/* --- Remote/Gate/Automation protocols --- */
	DITEC_GOL4,
	ELPLAST,
	HONEYWELL_WDB,
	KEYFINDER,
	X10,
	/* --- Specialty protocols --- */
	TREADMILL37,
	POCSAG,
	TPMS_GENERIC,
	PCSG_GENERIC,

	/* --- Advanced weather protocols --- */
	ACURITE_592TXR,
	ACURITE_986,
	ACURITE_5N1,
	TX_8300,
	OREGON_V1,
	OREGON3,

	/* --- Additional rolling-code protocols --- */
	JAROLIFT,          /* KeeLoq-based 72-bit rolling code (detect-only) */
	BENINCA_ARC,       /* AES-128 encrypted 128-bit rolling code (detect-only) */
	HORMANN_BISECUR,   /* Manchester 176-bit AES rolling code at 868 MHz (detect-only) */

	/* --- FireCracker / CM17A home-automation RF --- */
	FIRECRACKER_CM17A,

	/* --- Nord ICE gate/garage remote (Momentum, 2026) --- */
	NORD_ICE,

	/* --- ProtoPirate automotive keyfob protocols --- */
	FORD_V0,
	MAZDA_V0,
	HONDA_STATIC,
	KIA_V0,
	KIA_V1,
	KIA_V2,
	KIA_V7,
	RENAULT_V0,
	CHRYSLER_V0,
	FIAT_V0,
	SUBARU_PP,

	/* --- ProtoPirate Tier-B automotive keyfob protocols --- */
	HONDA_V1,
	HONDA_V2,
	FORD_V1,
	FORD_V2,
	KIA_V3,
	KIA_V4,
	KIA_V5,
	FIAT_V1,

	/* --- Fiat V2 (FCA) — real decoder (Manchester 112-bit, ProtoPirate) --- */
	FIAT_V2,

	/* --- ProtoPirate automotive — real (cipher-free) decoders --- */
	RENAULT_V1,   /* HITAG2 frame, XOR8 checksum */
	PSA,          /* Direct-XOR (type 0x23) path */
	FORD_V3,      /* structural validation (US/EU variants) */
	VAG,          /* T12 prefix/type/button; optional AUT64/TEA field decode */
	KIA_V6,       /* 144-bit Manchester AES-128 frame */
	ALLSTAR_FIREFLY,
	SCHER_KHAN_MAGIC_CODE,
	PPA,
	JLR_V2,
	CHAM_TRISTATE,
	FREEZER,
	FAAC_TM,
	PROTECO,
	DOORBELL32,
	KEYFINDER2,
	HT680,
	PRASTEL,
	TELCOMA_EDGE,
	CARDIN_S508,
	BELKORN,
	URMET,
	ELERO,
	SOMFY_IOHC,
	ROJAFLEX,
	MICROCHIP_HCS361,
	MICROCHIP_HCS362,
	RENAULT_ONE_BUTTON,
	ISUZU_STATIC,
	KIA_MOBIS,
	KIA_DENSO,
	KIA_FORTE,
	GM_RFA,
	SUBARU_V1,
	SUBARU_V2,
	ISUZU_ROLLING,
	MITSUBISHI_V0,
	OPEL_V0,
	CHEVROLET_V0,
	PORSCHE_CAYENNE,
	BMW,
	MAZDA_SIEMENS,
	SHERIFF_CFM,
	HONDA_V5,
	MERCEDES_V0,
	OPEL_V1,
	GM,
	MERCEDES_V1,
	TESLA_CHARGE,
	NIDEC_RKE,
	RENAULT_V2,
	HYUNDAI_KIA_RIO,
	SANTA_FE,
	MARELLI,
	VAG_POLO,
	DUCATO_V0,
	HONDA_V6,
	HONDA_V4,
	HONDA_V7,
	HONDA_V9,
	HONDA_V2_V3,
	CONTINENTAL_KR5V2X,
	HONDA_V10,
	MITSUBISHI_V1,
	MAZDA_V2,
	RENAULT_V1_ARF,
	DATSUN_LADA,
	RENAULT_V4,
	OPEL_ROLLING,
	VOLVO_S40,
	LEXUS_UX,
	PSA_TWO_BUTTON,
	VW_1,
	LDV_V0,
	LEXUS_V0,
	MAZDA_V1,
	BMW_FZV,
	NISSAN_V0,
	TOYOTA_FOXFW,
	BMW_V2,
	BMW_V3,
	AUDI_V3,
	BMW_CAS3,
	SUZUKI_TS002,
	HONDA_KR5V2X1X,
	MIC6SC2,
	OPEL_MOKKA,
	SIEMENS_5WY72XX,
	ALPS_FWB1U545,
	CODE_ALARM_FRDPC2002,
	ASTROSTART_2000,
	CHRYSLER_CAR_REMOTE,
	COMPUSTAR_1WG3R,
	AUDIOVOX_PROOE3B,
	HITAG2_RKE,
};

/* Weather station decoded data */
typedef struct {
    uint32_t id;            /* Sensor ID */
    uint8_t  channel;       /* Channel (1-8) */
    int16_t  temp_raw;      /* Temperature in 0.1 deg C units */
    uint8_t  humidity;      /* Humidity 0-100% */
    uint8_t  battery_low;   /* 1 = battery low */
    uint8_t  valid;         /* 1 = checksum/CRC passed */
} SubGHz_Weather_Data_t;

extern SubGHz_DecEnc_t subghz_decenc_ctl;

/*
 * Legacy compatibility: protocol_text[] and subghz_protocols_list[] are now
 * populated at init time from the protocol registry (subghz_protocol_registry.h).
 * These pointers provide backward-compatible array-style indexing:
 *   protocol_text[i]           → protocol name string
 *   subghz_protocols_list[i]   → timing parameters
 *
 * For new code, prefer subghz_protocol_registry[i].name and .timing directly.
 */
extern const char **protocol_text_ptr;
extern SubGHz_protocol_t *subghz_protocols_list_ptr;

/* Redirect old names to pointers so existing code compiles unchanged */
#define protocol_text          protocol_text_ptr
#define subghz_protocols_list  subghz_protocols_list_ptr

void subghz_decenc_init(void);
void subghz_pulse_handler_reset(void);

/**
 * Restrict (or release) the live-decode protocol scope to weather-typed
 * protocols only.  Used by the Weather Station scene so that generic
 * gate/remote protocols earlier in the registry cannot consume a weather
 * burst before the weather decoders get to see it.  Must be cleared again
 * when leaving the scene.
 */
void subghz_decenc_set_weather_only(bool weather_only);
bool subghz_decenc_get_weather_only(void);
void subghz_decenc_set_tpms_only(bool tpms_only);
bool subghz_decenc_get_tpms_only(void);

/**
 * PSA TEA-mode (type 0x36) frames cannot be field-decoded on the receive
 * path; the PSA decoder surfaces them with serial_number == 0 (a Direct-XOR
 * decode never yields serial 0) and the 16-bit Key_2 word in the
 * rolling_code slot.  This predicate marks such captures so save paths can
 * persist `Key_2:` and the UI/Proto Pirate tools can offer the TEA
 * brute-force key search (Sub_Ghz/subghz_psa_bruteforce.c).
 */
static inline bool subghz_psa_capture_needs_bruteforce(uint16_t protocol,
                                                       uint32_t serial_number)
{
    return protocol == (uint16_t)PSA && serial_number == 0u;
}

/**
 * Capture Key_2 persistence dispatch (pure; host-testable).
 *
 * Returns how many auxiliary bytes a decoded capture carries (0 = none):
 *  - PSA TEA-mode captures (serial==0 marker): 2 bytes, stored in
 *    rolling_code by the decoder.
 *  - Renault V0: 3 bytes (the 18-bit "Key2" tail word), stored in key2.
 *  - Renault V1: 3 bytes (frame bytes 8..10), stored in the key2 field.
 *  - Mazda V1: 1 byte (the seven-bit frame tail), stored in key2.
 *  - Toyota FoxFW: 1 byte (up to four trailing bits), stored in key2.
 *  - Suzuki TS002: 1 byte (the final eight code bits), stored in key2.
 *  - Audi V3: 5 bytes (24-bit counter, check, BCM2 layout flag), stored in key2.
 *  - BMW CAS3: 8 bytes (bits beyond the first 64), stored in key2/Data.
 *  - Chrysler V0: 2 bytes (the 16-bit second wire word), stored in key2.
 *  - Ford V1: 8 bytes (full Key_2), stored in the key2 field.
 *  - Ford V2: 5 bytes (TailRaw), stored in the key2 field.
 *  - JLR V2: 6 bytes (type, flags, folded ID and CRC), stored in key2.
 *  - LDV V0: 8 bytes (the second 64-bit frame word), stored in key2.
 *  - PSA 2-Button: 2 bytes (the 12-bit auxiliary word), stored in key2.
 *  - Elero: 8 bytes (the final command/CRC portion), stored in key2.
 *  - Somfy Keytis: 3 bytes (Duration_Counter), stored in the key2 field.
 *  - Fiat V1: 8 bytes (m1_fiat_v1_pack_key2: 6-byte matched Hitag2 key,
 *    TE variant, tail bits, known-key-valid flag, frame XOR), stored in
 *    the key2 field.
 */
static inline uint8_t subghz_capture_key2_len(uint16_t protocol,
                                              uint32_t serial_number)
{
    if (subghz_psa_capture_needs_bruteforce(protocol, serial_number))
        return 2u;
    if (protocol == (uint16_t)NIDEC_RKE || protocol == (uint16_t)SANTA_FE ||
        protocol == (uint16_t)VAG_POLO || protocol == (uint16_t)PSA_TWO_BUTTON)
        return 2u;
    if (protocol == (uint16_t)RENAULT_V0)
        return 3u;
    if (protocol == (uint16_t)RENAULT_V1 || protocol == (uint16_t)RENAULT_V2 ||
        protocol == (uint16_t)RENAULT_V4)
        return 3u;
    if (protocol == (uint16_t)RENAULT_ONE_BUTTON ||
        protocol == (uint16_t)KIA_MOBIS || protocol == (uint16_t)ISUZU_ROLLING ||
        protocol == (uint16_t)DUCATO_V0 || protocol == (uint16_t)MAZDA_V1 ||
        protocol == (uint16_t)TOYOTA_FOXFW || protocol == (uint16_t)SUZUKI_TS002)
        return 1u;
    if (protocol == (uint16_t)HONDA_KR5V2X1X)
        return 7u;
    if (protocol == (uint16_t)KIA_DENSO || protocol == (uint16_t)MERCEDES_V0 ||
        protocol == (uint16_t)GM || protocol == (uint16_t)CONTINENTAL_KR5V2X ||
        protocol == (uint16_t)MITSUBISHI_V1)
        return 6u;
    if (protocol == (uint16_t)KIA_FORTE || protocol == (uint16_t)GM_RFA ||
        protocol == (uint16_t)HONDA_V7 || protocol == (uint16_t)OPEL_MOKKA)
        return 3u;
    if (protocol == (uint16_t)MITSUBISHI_V0 || protocol == (uint16_t)CHEVROLET_V0 ||
        protocol == (uint16_t)OPEL_V0 || protocol == (uint16_t)OPEL_V1 ||
        protocol == (uint16_t)HONDA_V10 ||
        protocol == (uint16_t)RENAULT_V1_ARF ||
        protocol == (uint16_t)SIEMENS_5WY72XX)
        return 4u;
    if (protocol == (uint16_t)CHRYSLER_V0)
        return 2u;
    if (protocol == (uint16_t)FIAT_V1)
        return 8u;
    if (protocol == (uint16_t)FORD_V1)
        return 8u;
    if (protocol == (uint16_t)FORD_V2 || protocol == (uint16_t)AUDI_V3 ||
        protocol == (uint16_t)HITAG2_RKE)
        return 5u;
    if (protocol == (uint16_t)JLR_V2)
        return 6u;
    if (protocol == (uint16_t)CARDIN_S508 ||
        protocol == (uint16_t)BELKORN || protocol == (uint16_t)ELERO ||
        protocol == (uint16_t)SOMFY_IOHC || protocol == (uint16_t)ROJAFLEX ||
        protocol == (uint16_t)SUBARU_V2 || protocol == (uint16_t)BMW ||
        protocol == (uint16_t)HONDA_V5 || protocol == (uint16_t)MERCEDES_V1 ||
        protocol == (uint16_t)HONDA_V9 || protocol == (uint16_t)BMW_CAS3 ||
        protocol == (uint16_t)LEXUS_UX || protocol == (uint16_t)LDV_V0)
        return 8u;
    if (protocol == (uint16_t)SOMFY_KEYTIS)
        return 3u;
    if (protocol == (uint16_t)ALUTECH_AT4N ||
        protocol == (uint16_t)MICROCHIP_HCS361 ||
        protocol == (uint16_t)MICROCHIP_HCS362 ||
        protocol == (uint16_t)NICE_FLOR_S)
        return 1u;
    if (protocol == (uint16_t)JAROLIFT || protocol == (uint16_t)BENINCA_ARC ||
        protocol == (uint16_t)HORMANN_BISECUR || protocol == (uint16_t)SECURITY_PLUS_20)
        return 8u;
    return 0u;
}

static inline uint8_t subghz_capture_key2_len_for_bits(uint16_t protocol,
                                                       uint32_t serial_number,
                                                       uint16_t bit_count)
{
    if (protocol == (uint16_t)MIC6SC2)
        return bit_count > 64u ? (bit_count - 64u + 7u) / 8u : 0u;
    if (protocol == (uint16_t)HONDA_V2_V3) {
        if (bit_count == 120u)
            return 8u;
        if (bit_count == 148u)
            return 5u;
        return 0u;
    }
    return subghz_capture_key2_len(protocol, serial_number);
}

/** Complete-wire-frame lengths for protocols that save an upstream Raw field. */
static inline uint8_t subghz_capture_raw_len(uint16_t protocol)
{
    if (protocol == (uint16_t)FIAT_V2)
        return 14u;
    if (protocol == (uint16_t)FORD_V3)
        return 13u;
    if (protocol == (uint16_t)CONTINENTAL_KR5V2X)
        return 14u;
    if (protocol == (uint16_t)DATSUN_LADA)
        return 11u;
    if (protocol == (uint16_t)ALPS_FWB1U545)
        return 10u;
    return 0u;
}

static inline uint8_t subghz_capture_raw_len_for_bits(uint16_t protocol,
                                                       uint16_t bit_count)
{
    if (protocol == (uint16_t)HONDA_V5 && bit_count == 168u)
        return 22u;
    if (protocol == (uint16_t)LEXUS_V0 && bit_count == 224u)
        return 28u;
    if (protocol == (uint16_t)HONDA_V2_V3 && bit_count == 120u)
        return 15u;
    if (protocol == (uint16_t)ELERO && bit_count >= 232u && bit_count <= 320u &&
        (bit_count & 7u) == 0u)
        return bit_count / 8u;
    if (protocol == (uint16_t)SOMFY_IOHC && bit_count >= 88u && bit_count <= 272u &&
        (bit_count & 7u) == 0u)
        return bit_count / 8u;
    return subghz_capture_raw_len(protocol);
}

/** Pack complete frames without adding storage to the 50-entry history. */
static inline uint8_t subghz_capture_raw_bytes(const SubGHz_Dec_Info_t *info,
                                               uint8_t *out)
{
    const uint8_t len = subghz_capture_raw_len_for_bits(info->protocol, info->bit_len);
    if (len == 0)
        return 0;
    if (info->protocol == (uint16_t)LEXUS_V0 && info->bit_len == 224u) {
        if (info->capture_frame_len != 28u)
            return 0;
        for (uint8_t i = 0; i < 28u; i++)
            out[i] = info->capture_frame[i];
        return len;
    }
    if (info->protocol == (uint16_t)HONDA_V2_V3 && info->bit_len == 120u) {
        if (info->capture_frame_len != 15u)
            return 0;
        for (uint8_t i = 0; i < 15u; i++)
            out[i] = info->capture_frame[i];
        return len;
    }
    if (info->protocol == (uint16_t)ELERO || info->protocol == (uint16_t)SOMFY_IOHC) {
        if (info->capture_frame_len != len)
            return 0;
        for (uint8_t i = 0; i < len; i++)
            out[i] = info->capture_frame[i];
        return len;
    }
    for (uint8_t i = 0; i < 8u; i++)
        out[i] = (uint8_t)(info->key >> (56u - i * 8u));
    if (info->protocol == (uint16_t)HONDA_V5 && info->bit_len == 168u) {
        if (info->capture_frame_len != 6u)
            return 0;
        for (uint8_t i = 8u; i < 16u; i++)
            out[i] = (uint8_t)(info->key2 >> ((15u - i) * 8u));
        for (uint8_t i = 0; i < 6u; i++)
            out[16u + i] = info->capture_frame[i];
        return len;
    }
    for (uint8_t i = 8u; i < len; i++)
        out[i] = (uint8_t)(info->key2 >> ((len - 1u - i) * 8u));
    return len;
}

static inline uint8_t subghz_capture_ford_v3_variant(const SubGHz_Dec_Info_t *info)
{
    if (info->protocol != (uint16_t)FORD_V3)
        return 0u;
    const uint8_t marker = (uint8_t)(info->key >> 56);
    const uint8_t button = (uint8_t)(info->key >> 8);
    return marker == 0xFFu &&
           (button == 1u || button == 2u || button == 6u || button == 7u)
               ? 1u
               : 0u;
}

/** Value companion of subghz_capture_key2_len(): the auxiliary word to persist. */
static inline uint64_t subghz_capture_key2_value(const SubGHz_Dec_Info_t *info)
{
    return subghz_psa_capture_needs_bruteforce(info->protocol,
                                               info->serial_number)
               ? (info->rolling_code & 0xFFFFu)
               : info->key2;
}

bool subghz_decenc_read(SubGHz_Dec_Info_t *received, bool raw);
uint16_t get_diff(uint16_t n_a, uint16_t n_b);

/* Protocol decoders */
uint8_t subghz_decode_princeton(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_security_plus_20(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_came(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nice_flo(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_linear(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_holtek(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_keeloq(uint16_t p, uint16_t pulsecount);

/* Weather station decoders */
uint8_t subghz_decode_oregon_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_acurite(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_lacrosse_tx(uint16_t p, uint16_t pulsecount);

/* Additional protocol decoders */
uint8_t subghz_decode_faac_slh(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hormann(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_marantec(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_somfy_telis(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_starline(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gate_tx(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_smc5326(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_power_smart(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ido(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ansonic(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_infactory(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_schrader(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bin_raw(uint16_t p, uint16_t pulsecount);

/* Generic decoders */
uint8_t subghz_decode_generic_pwm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_generic_manchester(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_generic_ppm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_generic_pcm(uint16_t p, uint16_t pulsecount,
                                  uint64_t sync, uint8_t sync_bits,
                                  uint8_t *payload, uint16_t payload_bits);

/* Advanced weather protocols */
uint8_t subghz_decode_acurite_592txr(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_acurite_986(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_tx_8300(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_oregon_v1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_oregon3(uint16_t p, uint16_t pulsecount);

/* New protocol decoders */
uint8_t subghz_decode_security_plus_10(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_clemsa(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_doitrand(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bett(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nero(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_firefly(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_came_twee(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_came_atomo(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nice_flor_s(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_alutech(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_centurion(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_kinggates(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_megacode(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mastercode(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_chamberlain_7bit(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_chamberlain_8bit(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_chamberlain_9bit(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_chamberlain_tristate(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_freezer(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_faac_tm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_proteco(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_doorbell32(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_keyfinder2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ht680(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_prastel(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_telcoma_edge(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_cardin_s508(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_belkorn(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_urmet(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_elero(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_somfy_iohc(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_rojaflex(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hcs361(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hcs362(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_renault_one_button(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_isuzu_static(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_kia_mobis(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_kia_denso(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_kia_forte(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gm_rfa(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_subaru_v1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_subaru_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_isuzu_rolling(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mitsubishi_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_opel_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_chevrolet_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_porsche_cayenne(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bmw(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mazda_siemens(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_sheriff_cfm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_v5(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mercedes_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_opel_v1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mercedes_v1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_tesla_charge(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nidec_rke(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_renault_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hyundai_kia_rio(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_santa_fe(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_vag_polo(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ducato_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_v6(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_v4(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_v7(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_v9(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_v2_v3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_continental(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_v10(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mitsubishi_v1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mazda_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mazda_v1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_renault_v1_arf(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_datsun_lada(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_renault_v4(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_opel_rolling(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_volvo_s40(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_lexus_ux(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_psa_two_button(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_vw1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ldv_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_lexus_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bmw_fzv(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nissan_v0(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_toyota_foxfw(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bmw_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bmw_v3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_audi_v3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bmw_cas3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_suzuki_ts002(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honda_kr5v2x1x(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_mic6sc2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_opel_mokka(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_siemens_5wy72xx(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_alps_fwb1u545(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_code_alarm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_astrostart(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_chrysler_car_remote(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_compustar(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_audiovox(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hitag2_rke(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_dooya(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_honeywell(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_intertechno(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_elro(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ambient_weather(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bresser_3ch(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bresser_5in1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_bresser_6in1(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_tfa_dostmann(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nexus_th(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_thermopro_tx2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gt_wt03(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_scher_khan_magicar(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_scher_khan_magic_code(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_ppa(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_jlr_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_scher_khan_logicar(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_toyota(uint16_t p, uint16_t pulsecount);

/* Flipper compatibility protocol decoders */
uint8_t subghz_decode_dickert_mahs(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_feron(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_gangqi(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hay21(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hollarm(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_holtek_base(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_intertechno_v3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_kia_seed(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_legrand(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_linear_delta3(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_magellan(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_marantec24(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_nero_sketch(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_phoenix_v2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_revers_rb2(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_roger(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_somfy_keytis(uint16_t p, uint16_t pulsecount);

/* Additional rolling-code protocols */
uint8_t subghz_decode_jarolift(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_beninca_arc(uint16_t p, uint16_t pulsecount);
uint8_t subghz_decode_hormann_bisecur(uint16_t p, uint16_t pulsecount);

/* Weather data access */
const SubGHz_Weather_Data_t* subghz_get_weather_data(void);

uint8_t m1_secplus_v2_decode(uint32_t fixed[], uint8_t half_codes[][10], uint32_t *rolling_code, uint64_t *out_bits);
uint8_t m1_secplus_v2_decode_half(uint64_t in_bits, uint8_t *half_code, uint32_t *out_bits);

#endif // #ifndef _M1_SUB_GHZ_DECENC_H
