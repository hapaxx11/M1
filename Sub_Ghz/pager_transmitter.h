/* See COPYING.txt for license details. */

#ifndef PAGER_TRANSMITTER_H
#define PAGER_TRANSMITTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "pager_message.h"

#define PAGER_TX_MESSAGE_MAX 80U
#define PAGER_TX_POCSAG_RIC_MAX 2097151UL
#define PAGER_TX_FLEX_CAPCODE_MIN 1UL
#define PAGER_TX_FLEX_CAPCODE_MAX 1933312UL
#define FLEX_TX_MAX_BYTES 1738U
#define FLEX_TX_HEADER_BYTES 306U

typedef enum {
    PAGER_TX_PROTOCOL_POCSAG = 0,
    PAGER_TX_PROTOCOL_FLEX,
} PagerTxProtocol;

typedef struct {
    PagerTxProtocol protocol;
    uint32_t ric;
    uint16_t baud;
    uint8_t function;
    bool inverted;
    char message[PAGER_TX_MESSAGE_MAX + 1U];
} PagerTxConfig;

typedef struct {
    uint32_t duration_us;
    bool level;
} PagerTxLevelDuration;

typedef struct {
    uint32_t words[69];
    size_t word_count;
    size_t bit_index;
    uint32_t bit_duration_us;
    bool inverted;
    bool lead_in_pending;
    bool tail_pending;
} PocsagTxEncoder;

typedef struct {
    uint8_t bytes[FLEX_TX_MAX_BYTES];
    size_t byte_count;
    size_t bit_index;
    bool inverted;
    bool lead_in_pending;
    bool tail_pending;
    bool four_level;
} FlexTxEncoder;

typedef struct {
    PagerTxProtocol protocol;
    union {
        PocsagTxEncoder pocsag;
        FlexTxEncoder flex;
    } u;
} PagerTxEncoder;

const char *pager_tx_protocol_name(PagerTxProtocol protocol);
static inline bool pager_tx_config_is_flex4(const PagerTxConfig *config)
{
    return config != NULL && config->protocol == PAGER_TX_PROTOCOL_FLEX &&
           (config->baud == 3200U || config->baud == 6400U);
}
bool pager_tx_config_validate(const PagerTxConfig *config);
bool pager_tx_config_from_message(PagerTxConfig *config, const pager_message_t *message);

bool pager_tx_encoder_prepare(PagerTxEncoder *encoder, const PagerTxConfig *config,
                              uint8_t cycle, uint8_t frame, uint8_t message_number);
PagerTxLevelDuration pager_tx_encoder_next(PagerTxEncoder *encoder);

bool pocsag_tx_encoder_prepare(PocsagTxEncoder *encoder, const PagerTxConfig *config);
PagerTxLevelDuration pocsag_tx_encoder_next(PocsagTxEncoder *encoder);

bool flex_tx_encoder_prepare(FlexTxEncoder *encoder, const PagerTxConfig *config,
                             uint8_t cycle, uint8_t frame, uint8_t message_number);
PagerTxLevelDuration flex_tx_encoder_next(FlexTxEncoder *encoder);

#endif /* PAGER_TRANSMITTER_H */
