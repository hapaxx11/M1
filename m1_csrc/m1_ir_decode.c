/* See COPYING.txt for license details. */

#include "m1_ir_decode.h"

#include <stdio.h>
#include <string.h>

#include "main.h"
#include "flipper_ir.h"

#define IR_DECODE_MAX_MESSAGES 4U

static bool ir_decode_messages(flipper_file_t *output, bool write_output,
                               flipper_ir_signal_t *signal, IRMP_DATA *messages,
                               uint8_t count)
{
    if (!write_output)
        return true;
    for (uint8_t i = 0U; i < count; i++) {
        signal->type = FLIPPER_IR_SIGNAL_PARSED;
        signal->parsed.protocol = messages[i].protocol;
        signal->parsed.address = messages[i].address;
        signal->parsed.command = messages[i].command;
        signal->parsed.flags = messages[i].flags;
        if (!flipper_ir_write_signal(output, signal))
            return false;
    }
    return true;
}

bool m1_ir_decode_file(const char *input_path, const char *output_path)
{
    flipper_file_t input;
    flipper_file_t output;
    flipper_ir_signal_t signal;
    bool write_output = output_path != NULL && output_path[0] != '\0';
    bool output_open = false;
    bool ok = true;
    bool any = false;

    if (input_path == NULL || !flipper_ir_open(&input, input_path))
        return false;
    if (write_output) {
        if (!ff_open_write(&output, output_path)) {
            ff_close(&input);
            return false;
        }
        output_open = true;
        if (!flipper_ir_write_header(&output)) {
            ok = false;
            goto done;
        }
    }

    while (ok && flipper_ir_read_signal(&input, &signal)) {
        if (!signal.valid) {
            ok = false;
            break;
        }
        any = true;
        if (signal.type == FLIPPER_IR_SIGNAL_PARSED) {
            printf("Skipping decoded signal\r\n");
            if (write_output)
                ok = flipper_ir_write_signal(&output, &signal);
            continue;
        }

        printf("Raw signal: %s, %u samples\r\n", signal.name,
               (unsigned)signal.raw.sample_count);
        IRMP_DATA messages[IR_DECODE_MAX_MESSAGES];
        uint8_t count = 0U;
        bool decoded = false;
        uint8_t level = 1U;
        irmp_init();
        for (uint16_t i = 0U; i <= signal.raw.sample_count; i++) {
            uint32_t timing = i < signal.raw.sample_count ?
                              (uint32_t)signal.raw.samples[i] : 20000U;
            if (timing == 0U || timing > 1000000U) {
                ok = false;
                break;
            }
            irmp_data_sampler(timing, i < signal.raw.sample_count ? level : 1U);
            level ^= 1U;
            IRMP_DATA data;
            while (irmp_get_data(&data)) {
                decoded = true;
                printf("Protocol: %s address: 0x%04X command: 0x%04X %s\r\n",
                       irmp_protocol_names[data.protocol], data.address, data.command,
                       (data.flags & IRMP_FLAG_REPETITION) != 0U ? "R" : "");
                if ((data.flags & IRMP_FLAG_REPETITION) == 0U && count < IR_DECODE_MAX_MESSAGES)
                    messages[count++] = data;
            }
            m1_wdt_reset();
        }
        if (!ok)
            break;
        if (decoded)
            ok = ir_decode_messages(&output, write_output, &signal, messages, count);
        else if (write_output)
            ok = flipper_ir_write_signal(&output, &signal);
    }

done:
    if (output_open && !ff_close(&output))
        ok = false;
    if (!ff_close(&input))
        ok = false;
    if (!ok && write_output)
        f_unlink(output_path);
    return ok && any;
}
