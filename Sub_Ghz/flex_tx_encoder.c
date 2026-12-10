/* See COPYING.txt for license details. */

#include "pager_transmitter.h"
#include <string.h>

#define FLEX_TX_BCH_POLYNOMIAL 0x769UL
#define FLEX_TX_DATA_MASK 0x1FFFFFUL
#define FLEX_TX_PHASE_WORDS 88U
#define FLEX_TX_ERS_CYCLES 24U
#define FLEX_TX_BAUD 1600U

static uint32_t flex_reverse_bits(uint32_t value)
{
    value = ((value >> 1) & 0x55555555UL) | ((value & 0x55555555UL) << 1);
    value = ((value >> 2) & 0x33333333UL) | ((value & 0x33333333UL) << 2);
    value = ((value >> 4) & 0x0F0F0F0FUL) | ((value & 0x0F0F0F0FUL) << 4);
    value = ((value >> 8) & 0x00FF00FFUL) | ((value & 0x00FF00FFUL) << 8);
    return (value >> 16) | (value << 16);
}

static uint32_t flex_encode_word(uint32_t data21)
{
    const uint32_t reversed = flex_reverse_bits(data21) >> 11;
    uint32_t remainder = reversed << 10;
    for (int8_t bit = 30; bit >= 10; bit--)
    {
        if ((remainder & (1UL << bit)) != 0U)
            remainder ^= FLEX_TX_BCH_POLYNOMIAL << (bit - 10);
    }
    uint32_t codeword = ((reversed << 10) | (remainder & 0x3FFUL)) << 1;
    if ((__builtin_popcount(codeword) & 1U) != 0U)
        codeword |= 1U;
    return codeword;
}

static uint32_t flex_checksum(uint32_t data21)
{
    uint32_t sum = (data21 & 0x0FU) + ((data21 >> 4) & 0x0FU) +
                   ((data21 >> 8) & 0x0FU) + ((data21 >> 12) & 0x0FU) +
                   ((data21 >> 16) & 0x0FU) + ((data21 >> 20) & 1U);
    return (data21 & ~0x0FUL) | ((0x0FU - (sum & 0x0FU)) & 0x0FU);
}

static uint32_t flex_fiw(uint8_t cycle, uint8_t frame)
{
    uint32_t word = ((uint32_t)(cycle & 0x0FU) << 4) |
                    ((uint32_t)(frame & 0x7FU) << 8);
    return flex_encode_word(flex_checksum(word));
}

static uint32_t flex_biw1(uint8_t address_start, uint8_t vector_start)
{
    uint32_t word = ((uint32_t)(address_start - 1U) & 0x03U) << 8;
    word |= ((uint32_t)vector_start & 0x3FU) << 10;
    return flex_encode_word(flex_checksum(word));
}

static uint32_t flex_short_address(uint32_t capcode)
{
    return flex_encode_word((capcode + 0x8000UL) & FLEX_TX_DATA_MASK);
}

static uint32_t flex_alpha_vector(uint8_t message_start, uint8_t message_words)
{
    uint32_t word = 5U << 4;
    word |= ((uint32_t)message_start & 0x7FU) << 7;
    word |= ((uint32_t)message_words & 0x7FU) << 14;
    return flex_encode_word(flex_checksum(word));
}

static uint8_t flex_encode_alpha(const char *message, size_t length, uint8_t message_number,
                                 bool retrieval, uint32_t *output, uint8_t capacity)
{
    if (capacity < 2U)
        return 0;
    uint8_t count = 0;
    output[count++] = (3UL << 11) | ((uint32_t)(message_number & 0x3FU) << 13) |
                      ((uint32_t)retrieval << 19);

    size_t character = 0;
    uint32_t word = 0;
    uint8_t value = character < length ? (uint8_t)message[character++] & 0x7FU : 0x03U;
    word |= (uint32_t)value << 7;
    value = character < length ? (uint8_t)message[character++] & 0x7FU : 0x03U;
    word |= (uint32_t)value << 14;
    output[count++] = word;

    while (character < length && count < capacity)
    {
        word = 0;
        for (uint8_t slot = 0; slot < 3U; slot++)
        {
            value = character < length ? (uint8_t)message[character++] & 0x7FU : 0x03U;
            word |= (uint32_t)value << (slot * 7U);
        }
        output[count++] = word;
    }
    if (character < length)
        return 0;

    uint32_t signature = 0;
    for (uint8_t i = 1; i < count; i++)
    {
        for (uint8_t slot = 0; slot < 3U; slot++)
        {
            uint8_t character_value = (output[i] >> (slot * 7U)) & 0x7FU;
            if (character_value != 0x03U)
                signature += character_value;
        }
    }
    output[1] = (output[1] & ~0x7FU) | ((~signature) & 0x7FU);

    uint32_t checksum = 0;
    for (uint8_t i = 0; i < count; i++)
    {
        checksum += output[i] & 0xFFU;
        checksum += (output[i] >> 8) & 0xFFU;
        checksum += (output[i] >> 16) & 0x1FU;
    }
    output[0] |= (~checksum) & 0x3FFU;
    for (uint8_t i = 0; i < count; i++)
        output[i] = flex_encode_word(output[i]);
    return count;
}

static void flex_write_word(uint8_t **output, uint32_t word)
{
    *(*output)++ = (word >> 24) & 0xFFU;
    *(*output)++ = (word >> 16) & 0xFFU;
    *(*output)++ = (word >> 8) & 0xFFU;
    *(*output)++ = word & 0xFFU;
}

static void flex_write_ers(uint8_t **output)
{
    static const uint8_t ers_code[] = { 0xCB, 0x20, 0x59, 0x39 };
    for (uint8_t cycle = 0; cycle < FLEX_TX_ERS_CYCLES; cycle++)
    {
        *(*output)++ = 0xAA;
        *(*output)++ = 0xAA;
        for (size_t i = 0; i < sizeof(ers_code); i++)
            *(*output)++ = ers_code[i];
        *(*output)++ = 0x55;
        *(*output)++ = 0x55;
        for (size_t i = 0; i < sizeof(ers_code); i++)
            *(*output)++ = (uint8_t)~ers_code[i];
    }
}

static void flex_write_interleaved(uint8_t **output, const uint32_t words[8])
{
    for (uint8_t bit = 0; bit < 32U; bit++)
    {
        uint8_t byte = 0;
        for (uint8_t word = 0; word < 8U; word++)
            byte |= ((words[word] >> (31U - bit)) & 1U) << (7U - word);
        *(*output)++ = byte;
    }
}

static void flex_write_radio_bit(uint8_t **output, size_t *bit_index, bool bit)
{
    if ((*bit_index & 7U) == 0U)
        *(*output)++ = 0U;
    if (bit)
        (*output)[-1] |= (uint8_t)(0x80U >> (*bit_index & 7U));
    (*bit_index)++;
}

static void flex_write_four_level_data(uint8_t **output,
                                       const uint32_t words[FLEX_TX_PHASE_WORDS],
                                       bool four_phases)
{
    size_t bit_index = 0U;
    for (uint8_t block = 0; block < 11U; block++)
    {
        for (uint8_t bit = 0; bit < 32U; bit++)
        {
            for (uint8_t word = 0; word < 8U; word++)
            {
                const bool value =
                    ((words[block * 8U + word] >> (31U - bit)) & 1U) != 0U;
                const uint8_t symbols = four_phases ? 2U : 1U;
                for (uint8_t symbol = 0; symbol < symbols; symbol++)
                {
                    flex_write_radio_bit(output, &bit_index, value);
                    flex_write_radio_bit(output, &bit_index, value);
                }
            }
        }
    }
}

static bool flex_write_frame(uint8_t **output, const PagerTxConfig *config,
                             uint8_t cycle, uint8_t frame, uint8_t message_number,
                             bool retrieval)
{
    uint8_t sync1[] = {
        0xAA, 0xAA, 0xAA, 0xAA, 0x78, 0xF3, 0x59,
        0x39, 0x55, 0x55, 0x87, 0x0C, 0xA6, 0xC6,
    };
    static const uint8_t sync2[] = { 0xAE, 0xD8, 0x45, 0x12, 0x7B };
    const bool four_level = pager_tx_config_is_flex4(config);
    uint16_t sync_code = 0x870CU;
    if (config->baud == 3200U)
        sync_code = 0xB068U;
    else if (config->baud == 6400U)
        sync_code = 0xDEA0U;
    sync1[4] = (uint8_t)~(sync_code >> 8);
    sync1[5] = (uint8_t)~sync_code;
    sync1[10] = (uint8_t)(sync_code >> 8);
    sync1[11] = (uint8_t)sync_code;
    for (size_t i = 0; i < sizeof(sync1); i++)
        *(*output)++ = sync1[i];
    flex_write_word(output, flex_fiw(cycle, frame));
    const uint8_t sync_repeats = four_level ? (uint8_t)(config->baud / 1600U) : 1U;
    for (uint8_t repeat = 0; repeat < sync_repeats; repeat++)
    {
        for (size_t i = 0; i < sizeof(sync2); i++)
            *(*output)++ = sync2[i];
    }

    uint32_t message_words[32];
    const size_t message_length = strnlen(config->message, PAGER_TX_MESSAGE_MAX + 1U);
    const uint8_t message_word_count = flex_encode_alpha(
        config->message, message_length, message_number, retrieval,
        message_words, 32U);
    if (message_word_count == 0U)
        return false;

    uint32_t frame_words[FLEX_TX_PHASE_WORDS];
    for (uint8_t i = 0; i < FLEX_TX_PHASE_WORDS; i++)
        frame_words[i] = (i & 1U) ? 0x00000000UL : 0xFFFFFFFFUL;
    const uint8_t address_start = 1U;
    const uint8_t vector_start = 2U;
    const uint8_t message_start = 3U;
    if ((uint16_t)message_start + message_word_count > FLEX_TX_PHASE_WORDS)
        return false;
    frame_words[0] = flex_biw1(address_start, vector_start);
    frame_words[address_start] = flex_short_address(config->ric);
    frame_words[vector_start] = flex_alpha_vector(message_start, message_word_count);
    for (uint8_t i = 0; i < message_word_count; i++)
        frame_words[message_start + i] = message_words[i];

    if (four_level)
    {
        flex_write_four_level_data(output, frame_words, config->baud == 6400U);
    }
    else
    {
        for (uint8_t block = 0; block < 11U; block++)
            flex_write_interleaved(output, &frame_words[block * 8U]);
    }
    for (uint8_t i = 0; i < 4U; i++)
        *(*output)++ = 0xAA;
    return true;
}

bool flex_tx_encoder_prepare(FlexTxEncoder *encoder, const PagerTxConfig *config,
                             uint8_t cycle, uint8_t frame, uint8_t message_number)
{
    if (encoder == NULL || config == NULL || config->protocol != PAGER_TX_PROTOCOL_FLEX ||
        cycle >= 15U || frame >= 128U || message_number >= 64U ||
        !pager_tx_config_validate(config))
        return false;
    memset(encoder, 0, sizeof(*encoder));
    if (message_number == 0U)
        message_number = 1U;

    uint8_t *output = encoder->bytes;
    flex_write_ers(&output);
    if (!flex_write_frame(&output, config, cycle, frame, message_number, true))
        return false;
    const size_t expected = config->baud == 1600U ? 667U :
                            config->baud == 3200U ? 1024U : 1738U;
    if ((size_t)(output - encoder->bytes) != expected)
        return false;

    encoder->byte_count = expected;
    encoder->four_level = pager_tx_config_is_flex4(config);
    if (encoder->four_level)
    {
        for (size_t i = 0; i < expected; i++)
        {
            const bool invert = (i < expected) != config->inverted;
            if (invert)
                encoder->bytes[i] = (uint8_t)~encoder->bytes[i];
        }
    }
    encoder->inverted = config->inverted;
    encoder->lead_in_pending = !config->inverted;
    encoder->tail_pending = true;
    return true;
}

static bool flex_wire_bit(const FlexTxEncoder *encoder, size_t bit_index)
{
    return ((encoder->bytes[bit_index / 8U] >> (7U - (bit_index % 8U))) & 1U) != 0U;
}

PagerTxLevelDuration flex_tx_encoder_next(FlexTxEncoder *encoder)
{
    PagerTxLevelDuration done = {0U, false};
    if (encoder == NULL || encoder->four_level)
        return done;
    if (encoder->lead_in_pending)
    {
        encoder->lead_in_pending = false;
        return (PagerTxLevelDuration){1000000U / FLEX_TX_BAUD, true};
    }

    const size_t total_bits = encoder->byte_count * 8U;
    if (encoder->bit_index >= total_bits)
    {
        if (encoder->tail_pending)
        {
            encoder->tail_pending = false;
            return (PagerTxLevelDuration){1000000U / FLEX_TX_BAUD, !encoder->inverted};
        }
        return done;
    }

    const bool wire_bit = flex_wire_bit(encoder, encoder->bit_index);
    size_t run_bits = 1U;
    while (encoder->bit_index + run_bits < total_bits &&
           flex_wire_bit(encoder, encoder->bit_index + run_bits) == wire_bit)
        run_bits++;
    encoder->bit_index += run_bits;

    bool async_level = encoder->inverted ? wire_bit : !wire_bit;
    return (PagerTxLevelDuration){(1000000U / FLEX_TX_BAUD) * run_bits, async_level};
}
