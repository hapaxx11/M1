/* See COPYING.txt for license details. */

#include "pager_transmitter.h"
#include <string.h>

#define POCSAG_SYNC_WORD 0x7CD215D8UL
#define POCSAG_IDLE_WORD 0x7A89C197UL
#define POCSAG_PREAMBLE_WORD 0xAAAAAAAAUL
#define POCSAG_PREAMBLE_WORDS 18U
#define POCSAG_BATCH_WORDS 16U
#define POCSAG_MAX_BATCHES 3U
#define POCSAG_BCH_POLYNOMIAL 0x769UL

static uint32_t pocsag_encode_codeword(uint32_t data21)
{
    uint32_t work = data21 << 10;
    for (int8_t bit = 30; bit >= 10; bit--)
    {
        if ((work & (1UL << bit)) != 0U)
            work ^= POCSAG_BCH_POLYNOMIAL << (bit - 10);
    }
    uint32_t codeword = ((data21 << 10) | (work & 0x3FFUL)) << 1;
    if ((__builtin_popcount(codeword) & 1U) != 0U)
        codeword |= 1U;
    return codeword;
}

static uint8_t pocsag_reverse_nibble(uint8_t value)
{
    return (uint8_t)(((value & 1U) << 3) | ((value & 2U) << 1) |
                     ((value & 4U) >> 1) | ((value & 8U) >> 3));
}

static int8_t pocsag_numeric_digit(char value)
{
    static const char extra[] = "*U -)(";
    if (value >= '0' && value <= '9')
        return (int8_t)(value - '0');
    for (uint8_t i = 0; i < sizeof(extra) - 1U; i++)
        if (value == extra[i])
            return (int8_t)(10U + i);
    return -1;
}

bool pocsag_tx_encoder_prepare(PocsagTxEncoder *encoder, const PagerTxConfig *config)
{
    if (encoder == NULL || config == NULL || config->protocol != PAGER_TX_PROTOCOL_POCSAG ||
        !pager_tx_config_validate(config))
        return false;
    memset(encoder, 0, sizeof(*encoder));

    const size_t message_length = strnlen(config->message, PAGER_TX_MESSAGE_MAX + 1U);
    const size_t address_offset = (config->ric & 7U) * 2U;
    const size_t message_words = config->function == 0U
                                     ? (message_length + 4U) / 5U
                                     : config->function == 1U
                                           ? 0U : (message_length * 7U + 19U) / 20U;
    const size_t used_data_words = address_offset + 1U + message_words + 1U;
    const size_t batch_count = (used_data_words + POCSAG_BATCH_WORDS - 1U) / POCSAG_BATCH_WORDS;
    if (batch_count == 0U || batch_count > POCSAG_MAX_BATCHES)
        return false;

    uint32_t data_words[POCSAG_MAX_BATCHES * POCSAG_BATCH_WORDS];
    for (size_t i = 0; i < POCSAG_MAX_BATCHES * POCSAG_BATCH_WORDS; i++)
        data_words[i] = POCSAG_IDLE_WORD;
    data_words[address_offset] = pocsag_encode_codeword(((config->ric >> 3) << 2) | config->function);

    for (size_t word = 0; word < message_words; word++)
    {
        uint32_t payload = 0;
        if (config->function == 0U)
        {
            for (uint8_t digit = 0; digit < 5U; digit++)
            {
                const size_t index = word * 5U + digit;
                const int8_t value = index < message_length
                                         ? pocsag_numeric_digit(config->message[index]) : 12;
                if (value < 0)
                    return false;
                payload |= (uint32_t)pocsag_reverse_nibble((uint8_t)value)
                           << (16U - digit * 4U);
            }
        }
        else
        {
            for (uint8_t bit = 0; bit < 20U; bit++)
            {
                size_t stream_bit = word * 20U + bit;
                if (stream_bit < message_length * 7U)
                {
                    uint8_t character = (uint8_t)config->message[stream_bit / 7U] & 0x7FU;
                    bool value = ((character >> (stream_bit % 7U)) & 1U) != 0U;
                    payload |= (uint32_t)value << (19U - bit);
                }
            }
        }
        data_words[address_offset + 1U + word] =
            pocsag_encode_codeword((1UL << 20) | payload);
    }

    size_t output = 0;
    for (size_t i = 0; i < POCSAG_PREAMBLE_WORDS; i++)
        encoder->words[output++] = POCSAG_PREAMBLE_WORD;
    for (size_t batch = 0; batch < batch_count; batch++)
    {
        encoder->words[output++] = POCSAG_SYNC_WORD;
        for (size_t word = 0; word < POCSAG_BATCH_WORDS; word++)
            encoder->words[output++] = data_words[batch * POCSAG_BATCH_WORDS + word];
    }
    encoder->word_count = output;
    encoder->bit_duration_us = (1000000U + config->baud / 2U) / config->baud;
    encoder->inverted = config->inverted;
    encoder->lead_in_pending = !config->inverted;
    encoder->tail_pending = true;
    return true;
}

static bool pocsag_wire_bit(const PocsagTxEncoder *encoder, size_t bit_index)
{
    uint32_t word = encoder->words[bit_index / 32U];
    return ((word >> (31U - (bit_index % 32U))) & 1U) != 0U;
}

PagerTxLevelDuration pocsag_tx_encoder_next(PocsagTxEncoder *encoder)
{
    PagerTxLevelDuration done = {0U, false};
    if (encoder == NULL)
        return done;
    if (encoder->lead_in_pending)
    {
        encoder->lead_in_pending = false;
        return (PagerTxLevelDuration){encoder->bit_duration_us, true};
    }

    const size_t total_bits = encoder->word_count * 32U;
    if (encoder->bit_index >= total_bits)
    {
        if (encoder->tail_pending)
        {
            encoder->tail_pending = false;
            return (PagerTxLevelDuration){encoder->bit_duration_us, !encoder->inverted};
        }
        return done;
    }

    const bool wire_bit = pocsag_wire_bit(encoder, encoder->bit_index);
    size_t run_bits = 1U;
    while (encoder->bit_index + run_bits < total_bits &&
           pocsag_wire_bit(encoder, encoder->bit_index + run_bits) == wire_bit)
        run_bits++;
    encoder->bit_index += run_bits;

    bool async_level = encoder->inverted ? wire_bit : !wire_bit;
    return (PagerTxLevelDuration){encoder->bit_duration_us * run_bits, async_level};
}
