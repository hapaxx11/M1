/* Minimal ISO-DEP definitions for host-side ATS tests. */
#ifndef RFAL_ISODEP_H_
#define RFAL_ISODEP_H_

#include <stdbool.h>
#include <stdint.h>

#define RFAL_ISODEP_ATS_HB_MAX_LEN 15U
#define RFAL_ISODEP_ATS_TA_DPL_212 0x01U
#define RFAL_ISODEP_ATS_TA_DPL_424 0x02U
#define RFAL_ISODEP_ATS_TA_DPL_848 0x04U
#define RFAL_ISODEP_ATS_TA_DLP_212 0x10U
#define RFAL_ISODEP_ATS_TA_DLP_424 0x20U
#define RFAL_ISODEP_ATS_TA_DLP_848 0x40U
#define RFAL_ISODEP_ATS_TA_SAME_D 0x80U
#define RFAL_ISODEP_ATS_TB_FWI_MASK 0xF0U
#define RFAL_ISODEP_ATS_TB_SFGI_MASK 0x0FU
#define RFAL_ISODEP_ATS_T0_TA_PRESENCE_MASK 0x10U
#define RFAL_ISODEP_ATS_T0_TB_PRESENCE_MASK 0x20U
#define RFAL_ISODEP_ATS_T0_TC_PRESENCE_MASK 0x40U
#define RFAL_ISODEP_ATS_T0_FSCI_MASK 0x0FU
#define RFAL_ISODEP_DEFAULT_FSCI 8U
#define RFAL_ISODEP_DEFAULT_FWI 8U
#define RFAL_ISODEP_DEFAULT_SFGI 0U
#define RFAL_SUPPORT_BR_CE_A_212 false
#define RFAL_SUPPORT_BR_CE_A_424 false
#define RFAL_SUPPORT_BR_CE_A_848 false

typedef enum {
    RFAL_ISODEP_FSXI_16 = 0,
    RFAL_ISODEP_FSXI_4096 = 12
} rfalIsoDepFSxI;

typedef struct {
    uint8_t fsci;
    uint8_t fwi;
    uint8_t sfgi;
    bool didSupport;
    uint8_t ta;
    uint8_t t0;
    uint8_t *hb;
    uint8_t hbLen;
} rfalIsoDepAtsParam;

#endif
