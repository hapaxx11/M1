/* See COPYING.txt for license details. */

#include "pager_flex4_selftest.h"

#include "pager_transmitter.h"
#include "flex_receiver.h"
#include "subghz_flex4_serial.h"

#include <stdlib.h>
#include <string.h>

#define PAGER_FLEX4_SELFTEST_TEXT "M1 FLEX4 TEST"

typedef struct {
    PagerTxEncoder encoder;
    flex_receiver_t receiver;
    pager_message_t message;
    uint8_t message_count;
} PagerFlex4Selftest;

static void capture_message(void *context, const pager_message_t *message)
{
    PagerFlex4Selftest *selftest = context;
    selftest->message = *message;
    selftest->message_count++;
}

bool pager_flex4_loopback_selftest(uint16_t baud)
{
    if (baud != 3200U && baud != 6400U)
        return false;
    PagerFlex4Selftest *selftest = malloc(sizeof(*selftest));
    if (selftest == NULL)
        return false;
    memset(selftest, 0, sizeof(*selftest));

    PagerTxConfig config = {
        .protocol = PAGER_TX_PROTOCOL_FLEX,
        .ric = 12345UL,
        .baud = baud,
        .function = 5U,
    };
    strcpy(config.message, PAGER_FLEX4_SELFTEST_TEXT);
    bool valid = pager_tx_encoder_prepare(&selftest->encoder, &config, 2U, 7U, 3U);
    flex_receiver_init(&selftest->receiver, capture_message, selftest);
    if (valid)
    {
        for (size_t bit = 0; bit < FLEX_TX_HEADER_BYTES * 8U; bit++)
        {
            const bool level = ((selftest->encoder.u.flex.bytes[bit / 8U] >>
                                 (7U - bit % 8U)) & 1U) != 0U;
            flex_receiver_feed_symbol(&selftest->receiver, level ? 3U : 0U, 1000U);
        }
        for (size_t bit = FLEX_TX_HEADER_BYTES * 8U;
             bit < selftest->encoder.u.flex.byte_count * 8U; bit += 2U)
        {
            const bool first = ((selftest->encoder.u.flex.bytes[bit / 8U] >>
                                 (7U - bit % 8U)) & 1U) != 0U;
            const bool second = ((selftest->encoder.u.flex.bytes[(bit + 1U) / 8U] >>
                                  (7U - (bit + 1U) % 8U)) & 1U) != 0U;
            flex_receiver_feed_symbol(&selftest->receiver,
                subghz_flex4_symbol_from_bits(first, second), 1000U);
        }
    }

    valid = valid && selftest->message_count == 1U &&
            selftest->message.ric == config.ric && selftest->message.baud == baud &&
            selftest->message.levels == 4U && !selftest->message.partial &&
            strcmp(selftest->message.text, PAGER_FLEX4_SELFTEST_TEXT) == 0;
    free(selftest);
    return valid;
}
