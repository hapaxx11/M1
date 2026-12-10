/* See COPYING.txt for license details. */

#include "pager_transmitter.h"
#include <string.h>

const char *pager_tx_protocol_name(PagerTxProtocol protocol)
{
    switch (protocol)
    {
        case PAGER_TX_PROTOCOL_POCSAG:
            return "POCSAG";
        case PAGER_TX_PROTOCOL_FLEX:
            return "FLEX";
        default:
            return "?";
    }
}

bool pager_tx_config_validate(const PagerTxConfig *config)
{
    if (config == NULL)
        return false;
    size_t length = strnlen(config->message, PAGER_TX_MESSAGE_MAX + 1U);
    if (length == 0U || length > PAGER_TX_MESSAGE_MAX)
        return false;

    switch (config->protocol)
    {
        case PAGER_TX_PROTOCOL_POCSAG:
            return config->ric <= PAGER_TX_POCSAG_RIC_MAX && config->function <= 3U &&
                   (config->baud == 512U || config->baud == 1200U || config->baud == 2400U);
        case PAGER_TX_PROTOCOL_FLEX:
            return config->ric >= PAGER_TX_FLEX_CAPCODE_MIN &&
                   config->ric <= PAGER_TX_FLEX_CAPCODE_MAX &&
                   (config->baud == 1600U || config->baud == 3200U ||
                    config->baud == 6400U);
        default:
            return false;
    }
}

bool pager_tx_config_from_message(PagerTxConfig *config, const pager_message_t *message)
{
    if (config == NULL || message == NULL)
        return false;

    switch (message->protocol)
    {
        case PAGER_PROTOCOL_POCSAG:
            if ((message->baud != 512U && message->baud != 1200U && message->baud != 2400U) ||
                message->function > 3U)
                return false;
            config->protocol = PAGER_TX_PROTOCOL_POCSAG;
            config->ric = message->ric;
            config->baud = message->baud;
            config->function = message->function;
            return true;
        case PAGER_PROTOCOL_FLEX:
            if (!((message->baud == 1600U && message->levels == 2U) ||
                  ((message->baud == 3200U || message->baud == 6400U) &&
                   message->levels == 4U)) ||
                message->ric < PAGER_TX_FLEX_CAPCODE_MIN ||
                message->ric > PAGER_TX_FLEX_CAPCODE_MAX)
                return false;
            config->protocol = PAGER_TX_PROTOCOL_FLEX;
            config->ric = message->ric;
            config->baud = message->baud;
            return true;
        default:
            return false;
    }
}

bool pager_tx_encoder_prepare(PagerTxEncoder *encoder, const PagerTxConfig *config,
                              uint8_t cycle, uint8_t frame, uint8_t message_number)
{
    if (encoder == NULL || !pager_tx_config_validate(config))
        return false;
    encoder->protocol = config->protocol;
    if (config->protocol == PAGER_TX_PROTOCOL_POCSAG)
        return pocsag_tx_encoder_prepare(&encoder->u.pocsag, config);
    return flex_tx_encoder_prepare(&encoder->u.flex, config, cycle, frame, message_number);
}

PagerTxLevelDuration pager_tx_encoder_next(PagerTxEncoder *encoder)
{
    PagerTxLevelDuration done = {0U, false};
    if (encoder == NULL)
        return done;
    if (encoder->protocol == PAGER_TX_PROTOCOL_POCSAG)
        return pocsag_tx_encoder_next(&encoder->u.pocsag);
    if (encoder->protocol == PAGER_TX_PROTOCOL_FLEX)
        return flex_tx_encoder_next(&encoder->u.flex);
    return done;
}
