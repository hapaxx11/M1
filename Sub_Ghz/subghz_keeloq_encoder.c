/* See COPYING.txt for license details. */

/**
 * @file  subghz_keeloq_encoder.c
 * @brief KeeLoq counter-mode rolling-code encoder implementation.
 *
 * Supports KeeLoq, Star Line, and Jarolift (64-bit Flipper format).
 *
 * Flipper keys are bit-reversed over the 64-bit frame. After reversal:
 * KeeLoq/Jarolift use FIX = button << 28 | serial, followed by HOP.
 * Star Line uses button << 24 | serial, followed by HOP.
 */

#include "subghz_keeloq_encoder.h"
#include "subghz_protocol_registry.h"

#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "FreeRTOS.h"

/*============================================================================*/
/* Protocol detection                                                          */
/*============================================================================*/

bool keeloq_is_keeloq_protocol(const char *protocol)
{
    if (!protocol) return false;

    /* Case-insensitive prefix/full-string comparison helper */
    struct { const char *name; } kl_protos[] = {
        { "KeeLoq"    },
        { "Star Line" },
        { "Jarolift"  },
    };
    /* Simple case-insensitive compare */
    for (size_t i = 0; i < sizeof(kl_protos)/sizeof(kl_protos[0]); i++) {
        const char *a = protocol;
        const char *b = kl_protos[i].name;
        while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
            a++; b++;
        }
        if (*b == '\0' && (*a == '\0' || *a == ' '))
            return true;
    }
    return false;
}

/*============================================================================*/
/* Field extraction                                                            */
/*============================================================================*/

/**
 * Extract HOP and serial from a 64-bit key value based on the protocol.
 *
 * The input key is reversed before splitting FIX and HOP. Star Line uses
 * a 24-bit serial and an 8-bit button field; KeeLoq/Jarolift use 28/4 bits.
 */
static void extract_fields(const char *protocol, uint64_t key,
                            uint32_t *hop, uint32_t *serial, uint8_t *button)
{
    bool is_starline = false;
    const char *a = protocol ? protocol : "";
    const char *b = "Star Line";
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        a++; b++;
    }
    is_starline = (*b == '\0');

    uint64_t reversed = subghz_protocol_blocks_reverse_key(key, 64);
    uint32_t fixed = (uint32_t)(reversed >> 32);
    *hop = (uint32_t)reversed;
    if (is_starline) {
        *serial = fixed & 0x00FFFFFFUL;
        *button = (uint8_t)(fixed >> 24);
    } else {
        *serial = fixed & 0x0FFFFFFFUL;
        *button = (uint8_t)(fixed >> 28);
    }
}

/**
 * Reconstruct a 64-bit key from fields for encoding.
 */
static uint64_t reconstruct_key(const char *protocol, uint32_t new_hop,
                                 uint32_t serial, uint8_t button)
{
    bool is_starline = false;
    const char *a = protocol ? protocol : "";
    const char *b = "Star Line";
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        a++; b++;
    }
    is_starline = (*b == '\0');

    if (is_starline) {
        return ((uint64_t)(button & 0xFFU) << 56) |
               ((uint64_t)(serial & 0x00FFFFFFUL) << 32) |
               (uint64_t)new_hop;
    } else {
        return ((uint64_t)(button & 0x0FU) << 60) |
               ((uint64_t)(serial & 0x0FFFFFFFUL) << 32) |
               (uint64_t)new_hop;
    }
}

/*============================================================================*/
/* OOK PWM encoding                                                            */
/*============================================================================*/

uint32_t keeloq_pairs_per_rep(uint32_t preamble_pulses, uint32_t data_bits)
{
    /* Preamble, sync, data, status, and terminal guard pairs. */
    return preamble_pulses + data_bits + 3U;
}

/**
 * Encode a single KeeLoq repetition into @p out.
 *
 * Preamble: preamble_count pulses of te_short HIGH + te_short LOW (50% duty).
 * Data is sent MSB first with 1 = short HIGH + long LOW and
 * 0 = long HIGH + short LOW, followed by status and terminal guard pairs.
 *
 * @return number of pairs written.
 */
static uint32_t encode_one_rep(SubGhzRawPair *out,
                                uint64_t key,
                                uint32_t bits,
                                uint32_t te_short_us,
                                uint32_t te_long_us,
                                uint32_t preamble_count,
                                uint32_t guard_low_us)
{
    uint32_t pos = 0;
    for (uint32_t i = 0; i < preamble_count; i++) {
        out[pos].high_us = te_short_us;
        out[pos].low_us = te_short_us;
        pos++;
    }

    out[pos].high_us = te_short_us;
    out[pos].low_us = te_short_us * 10U;
    pos++;

    for (int32_t bit_idx = (int32_t)bits - 1; bit_idx >= 0; bit_idx--) {
        bool one = ((key >> bit_idx) & 1U) != 0;
        out[pos].high_us = one ? te_short_us : te_long_us;
        out[pos].low_us = one ? te_long_us : te_short_us;
        pos++;
    }

    out[pos].high_us = te_short_us;
    out[pos].low_us = te_long_us;
    pos++;
    out[pos].high_us = te_short_us;
    out[pos].low_us = guard_low_us;
    pos++;
    return pos;
}

/*============================================================================*/
/* Main encoder API                                                            */
/*============================================================================*/

KeeLoqEncResult keeloq_encode_replay(
    const KeeLoqEncParams *params,
    SubGhzRawPair        **pairs_out,
    uint32_t              *npairs_out,
    uint8_t                reps)
{
    if (!params || !pairs_out || !npairs_out) return KEELOQ_ENC_BAD_PROTOCOL;

    *pairs_out  = NULL;
    *npairs_out = 0;

    /* Validate protocol */
    if (!keeloq_is_keeloq_protocol(params->protocol))
        return KEELOQ_ENC_BAD_PROTOCOL;

    /* We support 64-bit key format (Flipper-compatible) */
    if (params->bit_count != 64)
        return KEELOQ_ENC_BAD_BITS;

    /* Must have a manufacture name to look up the MK */
    if (!params->manufacture || params->manufacture[0] == '\0')
        return KEELOQ_ENC_NO_KEY;

    /* Find manufacturer key */
    KeeLoqMfrEntry mfr;
    if (!keeloq_mfkeys_find(params->manufacture, &mfr))
        return KEELOQ_ENC_NO_KEY;

    /* Extract packet fields */
    uint32_t hop, serial;
    uint8_t  button;
    extract_fields(params->protocol, params->key_value, &hop, &serial, &button);

    /* Derive device key */
    uint64_t device_key;
    switch (mfr.learn_type) {
    case KEELOQ_LEARN_NORMAL:
        device_key = keeloq_learn_normal(serial, mfr.key);
        break;
    case KEELOQ_LEARN_SIMPLE:
        device_key = keeloq_learn_simple(serial, mfr.key);
        break;
    case KEELOQ_LEARN_SECURE:
        /* Secure learning requires a seed, which is not available from the
         * encoded file data handled here. Refuse to generate an invalid hop
         * word instead of silently falling back to normal learning. */
        return KEELOQ_ENC_BAD_PROTOCOL;
    case KEELOQ_LEARN_MAGIC_XOR_TYPE1:
        device_key = keeloq_learn_magic_xor_type1(serial, mfr.key);
        break;
    case KEELOQ_LEARN_MAGIC_SERIAL_TYPE1:
        device_key = keeloq_learn_magic_serial_type1(
            ((uint32_t)button << 28) | serial, mfr.key);
        break;
    case KEELOQ_LEARN_MAGIC_SERIAL_TYPE2:
        device_key = keeloq_learn_magic_serial_type2(
            ((uint32_t)button << 28) | serial, mfr.key);
        break;
    case KEELOQ_LEARN_MAGIC_SERIAL_TYPE3:
        device_key = keeloq_learn_magic_serial_type3(
            ((uint32_t)button << 28) | serial, mfr.key);
        break;
    case KEELOQ_LEARN_FAAC_SLH:
        /* FAAC SLH requires a seed from the captured data that is not
         * available in this encoder path. */
        return KEELOQ_ENC_BAD_PROTOCOL;
    default:
        return KEELOQ_ENC_BAD_PROTOCOL;
    }

    /* Counter-mode policy:
     *   Increment mode (default): decrypt → +1 → re-encrypt
     *   Static    mode          : re-emit captured hop verbatim
     * The manufacturer-key derivation path always runs so that field
     * extraction and key reassembly use the same logic in both modes.
     */
    uint32_t new_hop;
    if (params->static_counter) {
        new_hop = hop;
    } else {
        new_hop = keeloq_increment_hop(hop, device_key);
    }

    /* Sync HOP-plaintext button bits [31:28] with the FIX-portion button
     * nibble before re-encrypting.  Without this, a packet whose FIX
     * button was mutated by subghz_button_override_apply() would
     * transmit FIX-button=new but HOP-plaintext-button=captured, which
     * a real receiver will reject (the redundant button transmission is
     * how KeeLoq-family receivers detect tampering).  For an untouched
     * capture this is a no-op because FIX-button == HOP-button by
     * construction on a real remote. */
    {
        uint32_t plain = keeloq_decrypt(new_hop, device_key);
        plain = (plain & 0x0FFFFFFFU) |
                ((uint32_t)(button & 0x0FU) << 28);
        new_hop = keeloq_encrypt(plain, device_key);
    }

    /* Reconstruct the 64-bit key with the new hop word */
    uint64_t new_key = subghz_protocol_blocks_reverse_key(
        reconstruct_key(params->protocol, new_hop, serial, button), 64);

    /* TE timing */
    uint32_t te_short_us = (params->te > 0) ? params->te : KEELOQ_TE_SHORT;
    uint32_t te_long_us  = te_short_us * 2U;

    /* Allocate output buffer */
    uint32_t per_rep  = keeloq_pairs_per_rep(KEELOQ_PREAMBLE_PULSES, 64U);
    uint32_t total    = per_rep * (uint32_t)reps;
    SubGhzRawPair *buf = (SubGhzRawPair *)pvPortMalloc(total * sizeof(SubGhzRawPair));
    if (!buf) return KEELOQ_ENC_NOMEM;

    /* Encode @p reps repetitions */
    uint32_t written = 0;
    const uint32_t guard_low_us = te_short_us *
        (strcmp(params->manufacture, "Sommer") == 0 ? 29U : 40U);
    for (uint8_t r = 0; r < reps; r++) {
        written += encode_one_rep(buf + written, new_key, 64U,
                                  te_short_us, te_long_us,
                                  KEELOQ_PREAMBLE_PULSES, guard_low_us);
    }

    *pairs_out  = buf;
    *npairs_out = written;
    return KEELOQ_ENC_OK;
}
