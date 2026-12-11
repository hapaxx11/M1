/* See COPYING.txt for license details. */

#include "pager_history_format.h"

#include <stdio.h>
#include <string.h>

static bool parse_number(char **cursor, uint32_t *value)
{
    char *text = *cursor;
    if (text == NULL || *text < '0' || *text > '9')
        return false;
    uint32_t parsed = 0U;
    do {
        const uint32_t digit = (uint32_t)(*text - '0');
        if (parsed > (UINT32_MAX - digit) / 10U)
            return false;
        parsed = parsed * 10U + digit;
        text++;
    } while (*text >= '0' && *text <= '9');
    if (*text != '\t')
        return false;
    *cursor = text + 1;
    *value = parsed;
    return true;
}

static int hex_value(char value)
{
    if (value >= '0' && value <= '9')
        return value - '0';
    if (value >= 'A' && value <= 'F')
        return value - 'A' + 10;
    if (value >= 'a' && value <= 'f')
        return value - 'a' + 10;
    return -1;
}

bool pager_history_format_entry(const pager_message_t *message,
                                char *line, size_t line_size)
{
    if (message == NULL || line == NULL || line_size == 0U)
        return false;
    const size_t text_length = strnlen(message->text, PAGER_MESSAGE_TEXT_MAX);
    if (text_length >= PAGER_MESSAGE_TEXT_MAX)
        return false;

    const char phase = message->phase == '\0' ? '-' : message->phase;
    const int prefix = snprintf(line, line_size,
        "E\t%u\t%lu\t%u\t%u\t%u\t%u\t%u\t%c\t%u\t%lu\t%lu\t%u\t",
        message->protocol, (unsigned long)message->ric, message->function,
        message->baud, message->levels, message->cycle, message->frame, phase,
        message->partial ? 1U : 0U, (unsigned long)message->content_hash,
        (unsigned long)message->frequency_hz, message->repeat_count);
    if (prefix < 0 || (size_t)prefix >= line_size)
        return false;
    size_t offset = (size_t)prefix;
    static const char digits[] = "0123456789ABCDEF";
    for (size_t i = 0; i < text_length; i++)
    {
        if (offset + 2U >= line_size)
            return false;
        const uint8_t value = (uint8_t)message->text[i];
        line[offset++] = digits[value >> 4];
        line[offset++] = digits[value & 0x0FU];
    }
    if (offset + 2U > line_size)
        return false;
    line[offset++] = '\n';
    line[offset] = '\0';
    return true;
}

bool pager_history_parse_entry(char *line, pager_message_t *message)
{
    if (line == NULL || message == NULL || line[0] != 'E' || line[1] != '\t')
        return false;
    char *cursor = line + 2;
    uint32_t values[11];
    for (uint8_t i = 0; i < 7U; i++)
    {
        if (!parse_number(&cursor, &values[i]))
            return false;
    }
    const char phase = *cursor++;
    if (*cursor != '\t')
        return false;
    cursor++;
    for (uint8_t i = 7U; i < 11U; i++)
    {
        if (!parse_number(&cursor, &values[i]))
            return false;
    }

    if (values[0] > UINT8_MAX || values[2] > UINT8_MAX ||
        values[3] > UINT16_MAX || values[4] > UINT8_MAX ||
        values[5] > UINT8_MAX || values[6] > UINT8_MAX ||
        values[10] > UINT8_MAX)
        return false;

    pager_message_t parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.protocol = (uint8_t)values[0];
    parsed.ric = values[1];
    parsed.function = (uint8_t)values[2];
    parsed.baud = (uint16_t)values[3];
    parsed.levels = (uint8_t)values[4];
    parsed.cycle = (uint8_t)values[5];
    parsed.frame = (uint8_t)values[6];
    parsed.phase = phase == '-' ? '\0' : phase;
    parsed.partial = values[7] != 0U;
    parsed.content_hash = values[8];
    parsed.frequency_hz = values[9];
    parsed.repeat_count = (uint8_t)values[10];
    if (parsed.protocol > PAGER_PROTOCOL_FLEX || parsed.function > 7U ||
        parsed.baud == 0U || (parsed.levels != 2U && parsed.levels != 4U) ||
        parsed.cycle > 14U || values[7] > 1U || parsed.frequency_hz == 0U ||
        parsed.repeat_count == 0U ||
        (parsed.phase != '\0' && (parsed.phase < 'A' || parsed.phase > 'D')))
        return false;

    size_t length = 0U;
    while (cursor[length] != '\0' && cursor[length] != '\r' && cursor[length] != '\n')
        length++;
    if ((length & 1U) != 0U || length / 2U >= PAGER_MESSAGE_TEXT_MAX)
        return false;
    for (size_t i = 0; i < length; i += 2U)
    {
        const int high = hex_value(cursor[i]);
        const int low = hex_value(cursor[i + 1U]);
        if (high < 0 || low < 0)
            return false;
        parsed.text[i / 2U] = (char)((high << 4) | low);
    }
    parsed.text[length / 2U] = '\0';
    *message = parsed;
    return true;
}
