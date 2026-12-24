/* See COPYING.txt for license details. */

#include "nfc_iclass_status.h"
#include "picopass.h"

static bool nfc_iclass_dump_block_valid(const uint8_t *valid_bits,
                                        size_t valid_bits_bytes, uint32_t block)
{
    return valid_bits == NULL ||
           ((block >> 3) < valid_bits_bytes &&
            (valid_bits[block >> 3] & (uint8_t)(1U << (block & 7U))) != 0);
}

bool nfc_iclass_status_from_dump(const uint8_t *blocks, const uint8_t *valid_bits,
                                 size_t valid_bits_bytes, uint32_t block_count,
                                 nfc_iclass_status_t *out)
{
    if(blocks == NULL || out == NULL || block_count == 0 ||
       block_count > PICOPASS_MAX_APP_LIMIT) {
        return false;
    }

    *out = (nfc_iclass_status_t){0};
    for(uint32_t block = 0; block < block_count; block++) {
        if(nfc_iclass_dump_block_valid(valid_bits, valid_bits_bytes, block)) {
            out->read_blocks++;
        }
    }
    out->unread_blocks = (uint16_t)block_count - out->read_blocks;

    if(block_count > PICOPASS_AIA_BLOCK &&
       nfc_iclass_dump_block_valid(valid_bits, valid_bits_bytes, PICOPASS_AIA_BLOCK)) {
        static const uint8_t legacy_aia[PICOPASS_BLOCK_LEN] = {
            0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
        };
        const uint8_t *aia = &blocks[PICOPASS_AIA_BLOCK * PICOPASS_BLOCK_LEN];
        out->legacy_known = true;
        out->legacy = true;
        for(uint8_t i = 0; i < PICOPASS_BLOCK_LEN; i++) {
            if(aia[i] != legacy_aia[i]) {
                out->legacy = false;
                break;
            }
        }
    }

    if(block_count <= PICOPASS_CFG_BLOCK ||
       !nfc_iclass_dump_block_valid(valid_bits, valid_bits_bytes, PICOPASS_CFG_BLOCK)) {
        out->auth = NFC_ICLASS_AUTH_UNKNOWN;
    } else {
        const uint8_t *cfg = &blocks[PICOPASS_CFG_BLOCK * PICOPASS_BLOCK_LEN];
        if(!picopass_security_requires_auth(cfg[7])) {
            out->auth = NFC_ICLASS_AUTH_NOT_REQUIRED;
        } else {
            const uint8_t *kd = &blocks[PICOPASS_KD_BLOCK * PICOPASS_BLOCK_LEN];
            out->auth = block_count > PICOPASS_KD_BLOCK &&
                        nfc_iclass_dump_block_valid(valid_bits, valid_bits_bytes,
                                                    PICOPASS_KD_BLOCK) &&
                        picopass_diversified_key_present(kd)
                            ? NFC_ICLASS_AUTH_OK_KD
                            : NFC_ICLASS_AUTH_FAILED;
        }
    }
    return true;
}

const char *nfc_iclass_auth_status_text(const nfc_iclass_status_t *status)
{
    if(status == NULL) {
        return "Auth Unknown";
    }

    const bool legacy = status->legacy_known && status->legacy;
    switch(status->auth) {
    case NFC_ICLASS_AUTH_NOT_REQUIRED:
        return legacy ? "Auth N/A Legacy" : "Auth N/A";
    case NFC_ICLASS_AUTH_OK_KD:
        return legacy ? "Auth OK Kd Legacy" : "Auth OK Kd";
    case NFC_ICLASS_AUTH_FAILED:
        return legacy ? "Auth Failed Legacy" : "Auth Failed";
    case NFC_ICLASS_AUTH_UNKNOWN:
    default:
        return legacy ? "Auth Unknown Legacy" : "Auth Unknown";
    }
}

const char *nfc_iclass_capacity_text(uint32_t block_count)
{
    return block_count == PICOPASS_MAX_APP_LIMIT ? "iCLASS 2Kbit" : "iCLASS";
}
