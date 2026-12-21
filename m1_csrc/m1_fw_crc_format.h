/* See COPYING.txt for license details. */

#ifndef M1_FW_CRC_FORMAT_H
#define M1_FW_CRC_FORMAT_H

#include <stdint.h>
#include <stdbool.h>

#define FW_CRC_HEADER_MAGIC       ((uint32_t)0x43524332)
#define FW_CRC_STOCK_REGION_SIZE  ((uint32_t)0x000FFC14)

typedef enum {
    FW_CRC_FORMAT_STOCK = 0,
    FW_CRC_FORMAT_C3,
    FW_CRC_FORMAT_HAPAX,
} fw_crc_format_t;

typedef struct {
    fw_crc_format_t format;
    uint32_t image_size;
    uint32_t stored_crc;
    uint32_t stored_crc_offset;
} fw_crc_plan_t;

typedef enum {
    FW_CRC_VERIFY_ERROR = 0,
    FW_CRC_VERIFY_SKIP,
    FW_CRC_VERIFY_RUN,
} fw_crc_verify_action_t;

static inline fw_crc_verify_action_t
fw_crc_verify_action(bool header_read, fw_crc_format_t format)
{
    if (!header_read)
        return FW_CRC_VERIFY_ERROR;
    if (format == FW_CRC_FORMAT_STOCK)
        return FW_CRC_VERIFY_SKIP;
    return FW_CRC_VERIFY_RUN;
}

static inline void fw_crc_plan_from_header(fw_crc_plan_t *plan,
                                           const uint32_t header[4])
{
    if (header[1] == FW_CRC_HEADER_MAGIC)
    {
        plan->format = FW_CRC_FORMAT_HAPAX;
        plan->image_size = header[2];
        plan->stored_crc = header[3];
        plan->stored_crc_offset = 0x000FFC20;
    }
    else if (header[0] == FW_CRC_HEADER_MAGIC)
    {
        plan->format = FW_CRC_FORMAT_C3;
        plan->image_size = header[1];
        plan->stored_crc = header[2];
        plan->stored_crc_offset = 0x000FFC1C;
    }
    else
    {
        plan->format = FW_CRC_FORMAT_STOCK;
        plan->image_size = FW_CRC_STOCK_REGION_SIZE;
        plan->stored_crc = header[0];
        plan->stored_crc_offset = 0x000FFC14;
    }
}

#endif /* M1_FW_CRC_FORMAT_H */
