/* See COPYING.txt for license details. */

#include "subghz_chat.h"

#include <stdio.h>
#include <string.h>

#include "cli_abort.h"
#include "main.h"
#include "m1_system.h"
#include "m1_tasks.h"
#include "m1_wdt_hw.h"
#include "m1_sub_ghz.h"
#include "m1_sub_ghz_api.h"
#include "subghz_models_db.h"
#include "subghz_replay_file.h"

extern void sub_ghz_set_opmode_ext(uint8_t opmode, uint8_t band,
                                   uint8_t channel, uint8_t tx_power);
extern uint8_t sub_ghz_fcc_ism_band_check_ext(uint8_t band, uint8_t channel);

static bool subghz_chat_transmit(const uint8_t *data, uint8_t length)
{
    bool ok = SI446x_Send_Packet((uint8_t *)data, length);
    printf(ok ? "TX: %u bytes\r\n" : "TX failed\r\n", (unsigned)length);
    SI446x_Start_Rx(0U);
    return ok;
}

void subghz_cli_chat(uint32_t frequency_hz, const char *message,
                     char *output, size_t capacity)
{
    const SubGhzModemProfile *profile = subghz_modem_profile_get(SUBGHZ_MODEL_MOD_GFSK10K);
    if (!profile) {
        snprintf(output, capacity, "Chat unavailable\r\n");
        return;
    }
    subghz_custom_freq_hz = frequency_hz;
    if (sub_ghz_fcc_ism_band_check_ext(SUB_GHZ_BAND_CUSTOM, 0U) != 0U) {
        snprintf(output, capacity, "Frequency is RX-only here\r\n");
        return;
    }

    S_M1_SubGHz_Band band = subghz_freq_hz_to_band(frequency_hz);
    menu_sub_ghz_init();
    SI446x_Set_Modem_Profile(profile);
    if (!SI446x_Configure_Chat()) {
        sub_ghz_set_opmode_ext(SUB_GHZ_OPMODE_ISOLATED, band, 0U, 0U);
        menu_sub_ghz_exit();
        snprintf(output, capacity, "Chat setup failed\r\n");
        return;
    }
    SI446x_Change_State(SI446X_CMD_CHANGE_STATE_ARG_NEXT_STATE1_NEW_STATE_ENUM_READY);
    SI446x_Set_Frequency(frequency_hz);
    SI446x_Select_Frontend(band);
    radio_set_antenna_mode(RADIO_ANTENNA_MODE_RX);
    SI446x_Get_IntStatus(0U, 0U, 0U);
    SI446x_Start_Rx(0U);

    bool ok = true;
    if (*message)
        ok = subghz_chat_transmit((const uint8_t *)message, (uint8_t)strlen(message));
    printf("Enter sends; Ctrl+C/BACK stop\r\n> ");
    cli_abort_clear();
    uint8_t line[60];
    uint8_t line_length = 0U;
    while (!cli_abort_take()) {
        int input;
        while ((input = cli_abort_read()) >= 0) {
            if (input == '\r') {
                printf("\r\n");
                if (line_length > 0U) {
                    if (!subghz_chat_transmit(line, line_length)) ok = false;
                    line_length = 0U;
                }
                printf("> ");
            } else if (input == '\b' || input == 0x7F) {
                if (line_length > 0U) {
                    line_length--;
                    printf("\b \b");
                }
            } else if (input >= 0x20 && input <= 0x7E && line_length < sizeof(line)) {
                line[line_length++] = (uint8_t)input;
                printf("%c", input);
            }
        }

        uint8_t data[60];
        uint8_t length = SI446x_Read_Packet(data, sizeof(data));
        if (length > 0U) {
            printf("\r\nRX: ");
            for (uint8_t i = 0U; i < length; i++)
                printf("%c", data[i] >= 0x20U && data[i] <= 0x7EU ? data[i] : '.');
            printf("\r\n> ");
            printf("%.*s", (int)line_length, (const char *)line);
        }
        S_M1_Main_Q_t q_item;
        if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE &&
            q_item.q_evt_type == Q_EVENT_KEYPAD) {
            S_M1_Buttons_Status buttons;
            if (xQueueReceive(button_events_q_hdl, &buttons, 0) == pdTRUE &&
                buttons.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
                break;
        }
        m1_wdt_reset();
        vTaskDelay(1U);
    }
    sub_ghz_set_opmode_ext(SUB_GHZ_OPMODE_ISOLATED, band, 0U, 0U);
    menu_sub_ghz_exit();
    xQueueReset(main_q_hdl);
    cli_abort_clear();
    snprintf(output, capacity, ok ? "Chat complete\r\n" : "Chat failed\r\n");
}
