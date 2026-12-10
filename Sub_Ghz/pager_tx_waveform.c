/* See COPYING.txt for license details. */

#include "pager_tx_waveform.h"
#include <stdio.h>

static bool emit(PagerTxWriteFn write, void *context, const char *text)
{
    return write(context, text) >= 0;
}

bool pager_tx_waveform_write(PagerTxWriteFn write, void *context,
                             PagerTxEncoder *encoder, uint32_t frequency_hz)
{
    if (write == NULL || encoder == NULL || frequency_hz == 0U)
        return false;

    char line[160];
    int length = snprintf(line, sizeof(line),
        "Filetype: M1 SubGHz NOISE\r\nVersion: 0.9\r\nFrequency: %lu\r\nModulation: FSK\r\n",
        (unsigned long)frequency_hz);
    if (length <= 0 || length >= (int)sizeof(line) || !emit(write, context, line))
        return false;

    int pos = snprintf(line, sizeof(line), "Data:");
    if (pos < 0)
        return false;
    for (;;)
    {
        PagerTxLevelDuration sample = pager_tx_encoder_next(encoder);
        if (sample.duration_us == 0U)
            break;
        if (sample.duration_us > 65535U)
            return false;
        length = snprintf(line + pos, sizeof(line) - (size_t)pos, " %lu",
                          (unsigned long)sample.duration_us);
        if (length < 0 || (size_t)(pos + length) >= sizeof(line))
            return false;
        if (pos + length > 100)
        {
            line[pos] = '\0';
            if (!emit(write, context, line) || !emit(write, context, "\r\n"))
                return false;
            pos = snprintf(line, sizeof(line), "Data:");
            length = snprintf(line + pos, sizeof(line) - (size_t)pos, " %lu",
                              (unsigned long)sample.duration_us);
            if (length < 0)
                return false;
        }
        pos += length;
    }
    return pos <= 5 || (emit(write, context, line) && emit(write, context, "\r\n"));
}
