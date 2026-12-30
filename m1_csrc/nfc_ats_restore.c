/* See COPYING.txt for license details. */

#include "nfc_ats_restore.h"

#include <stddef.h>
#include <string.h>

bool nfc_ats_restore(const uint8_t *ats, uint8_t len, rfalIsoDepAtsParam *param)
{
    rfalIsoDepAtsParam restored;
    uint8_t t0;
    uint8_t offset = 2U;

    if (ats == NULL || param == NULL || len < 2U || len > NFC_ATS_MAX_LEN || ats[0] != len)
        return false;

    t0 = ats[1];
    if ((t0 & RFAL_ISODEP_ATS_T0_FSCI_MASK) > (uint8_t)RFAL_ISODEP_FSXI_4096)
        return false;

    restored = *param;
    restored.t0 = t0 & (RFAL_ISODEP_ATS_T0_TA_PRESENCE_MASK |
                        RFAL_ISODEP_ATS_T0_TB_PRESENCE_MASK |
                        RFAL_ISODEP_ATS_T0_TC_PRESENCE_MASK);
    restored.fsci = t0 & RFAL_ISODEP_ATS_T0_FSCI_MASK;

    if ((t0 & RFAL_ISODEP_ATS_T0_TA_PRESENCE_MASK) != 0U) {
        if (offset >= len)
            return false;
        restored.ta = ats[offset++];
    }
    if ((t0 & RFAL_ISODEP_ATS_T0_TB_PRESENCE_MASK) != 0U) {
        if (offset >= len)
            return false;
        restored.fwi = (ats[offset] & RFAL_ISODEP_ATS_TB_FWI_MASK) >> 4U;
        restored.sfgi = ats[offset++] & RFAL_ISODEP_ATS_TB_SFGI_MASK;
    }
    if ((t0 & RFAL_ISODEP_ATS_T0_TC_PRESENCE_MASK) != 0U) {
        if (offset >= len)
            return false;
        restored.didSupport = (ats[offset++] & 0x02U) != 0U;
    }

    restored.hbLen = len - offset;
    restored.hb = restored.hbLen > 0U ? (uint8_t *)&ats[offset] : NULL;

    if (!RFAL_SUPPORT_BR_CE_A_212)
        restored.ta &= ~(RFAL_ISODEP_ATS_TA_DPL_212 | RFAL_ISODEP_ATS_TA_DLP_212);
    if (!RFAL_SUPPORT_BR_CE_A_424)
        restored.ta &= ~(RFAL_ISODEP_ATS_TA_DPL_424 | RFAL_ISODEP_ATS_TA_DLP_424);
    if (!RFAL_SUPPORT_BR_CE_A_848)
        restored.ta &= ~(RFAL_ISODEP_ATS_TA_DPL_848 | RFAL_ISODEP_ATS_TA_DLP_848);

    *param = restored;
    return true;
}

uint8_t nfc_ats_compose(const rfalIsoDepAtsParam *param, uint8_t *out, uint16_t capacity)
{
    uint8_t t0;
    uint8_t len;
    uint8_t offset = 2U;

    if (param == NULL || out == NULL || param->fsci > (uint8_t)RFAL_ISODEP_FSXI_4096 ||
        param->hbLen > RFAL_ISODEP_ATS_HB_MAX_LEN || (param->hbLen > 0U && param->hb == NULL))
        return 0U;

    t0 = param->t0 & (RFAL_ISODEP_ATS_T0_TA_PRESENCE_MASK |
                      RFAL_ISODEP_ATS_T0_TB_PRESENCE_MASK |
                      RFAL_ISODEP_ATS_T0_TC_PRESENCE_MASK);
    len = 2U + param->hbLen;
    if ((t0 & RFAL_ISODEP_ATS_T0_TA_PRESENCE_MASK) != 0U)
        len++;
    if ((t0 & RFAL_ISODEP_ATS_T0_TB_PRESENCE_MASK) != 0U)
        len++;
    if ((t0 & RFAL_ISODEP_ATS_T0_TC_PRESENCE_MASK) != 0U)
        len++;
    if (len > capacity)
        return 0U;

    out[0] = len;
    out[1] = t0 | param->fsci;
    if ((t0 & RFAL_ISODEP_ATS_T0_TA_PRESENCE_MASK) != 0U)
        out[offset++] = param->ta;
    if ((t0 & RFAL_ISODEP_ATS_T0_TB_PRESENCE_MASK) != 0U)
        out[offset++] = ((param->fwi & 0x0FU) << 4U) |
                        (param->sfgi & RFAL_ISODEP_ATS_TB_SFGI_MASK);
    if ((t0 & RFAL_ISODEP_ATS_T0_TC_PRESENCE_MASK) != 0U)
        out[offset++] = param->didSupport ? 0x02U : 0U;
    if (param->hbLen > 0U) {
        memcpy(&out[offset], param->hb, param->hbLen);
        offset += param->hbLen;
    }
    return offset;
}
