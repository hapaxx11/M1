/* See COPYING.txt for license details. */

/*
 * m1_badbt.c
 *
 * Bad-BT — BLE HID keyboard injection with DuckyScript parser.
 * Reads script files from SD card and types keystrokes via BLE HID.
 * Same DuckyScript format as BadUSB, but wireless over Bluetooth.
 */

/*************************** I N C L U D E S **********************************/
#include "app_freertos.h"
#include "cmsis_os.h"
#include "main.h"
#include "m1_lcd.h"
#include "m1_display.h"
#include "m1_button_bar.h"
#include "m1_file_browser.h"
#include "m1_menu.h"
#include "m1_tasks.h"
#include "m1_system.h"
#include "m1_sdcard.h"
#include "m1_compile_cfg.h"
#include "m1_badbt.h"
#include "badusb_parser.h"
#include "m1_esp32_hal.h"
#include "m1_esp32_hal_lifecycle.h"
#include "m1_esp32_cmd.h"
#include "m1_esp32_caps.h"
#include "esp32_feature_map.h"
#include "esp_app_main.h"
#include "m1_esp32_rpc_features.h"
#include "ctrl_api.h"
#include "m1_log_debug.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdio.h>

#ifdef M1_APP_BADBT_ENABLE

/*************************** D E F I N E S ************************************/

#define M1_LOGDB_TAG  "BBT"

/* Timing */
#define BADBT_KEY_PRESS_MS        30    /* Hold key down (BLE is slower than USB) */
#define BADBT_KEY_RELEASE_MS      30    /* Delay after release */
#define BADBT_INTER_CHAR_MS       10    /* Between characters in STRING */
#define BADBT_CONNECT_TIMEOUT     120   /* Seconds to wait for BLE connection */

/* HID Modifier bits (same as USB HID) */
#define HID_MOD_LCTRL   0x01
#define HID_MOD_LSHIFT  0x02
#define HID_MOD_LALT    0x04
#define HID_MOD_LGUI    0x08

/* HID Keyboard scancodes */
#define KEY_NONE                  0x00
#define KEY_A                     0x04
#define KEY_B                     0x05
#define KEY_C                     0x06
#define KEY_D                     0x07
#define KEY_E                     0x08
#define KEY_F                     0x09
#define KEY_G                     0x0A
#define KEY_H                     0x0B
#define KEY_I                     0x0C
#define KEY_J                     0x0D
#define KEY_K                     0x0E
#define KEY_L                     0x0F
#define KEY_M                     0x10
#define KEY_N                     0x11
#define KEY_O                     0x12
#define KEY_P                     0x13
#define KEY_Q                     0x14
#define KEY_R                     0x15
#define KEY_S                     0x16
#define KEY_T                     0x17
#define KEY_U                     0x18
#define KEY_V                     0x19
#define KEY_W                     0x1A
#define KEY_X                     0x1B
#define KEY_Y                     0x1C
#define KEY_Z                     0x1D
#define KEY_1                     0x1E
#define KEY_2                     0x1F
#define KEY_3                     0x20
#define KEY_4                     0x21
#define KEY_5                     0x22
#define KEY_6                     0x23
#define KEY_7                     0x24
#define KEY_8                     0x25
#define KEY_9                     0x26
#define KEY_0                     0x27
#define KEY_ENTER                 0x28
#define KEY_ESCAPE                0x29
#define KEY_BACKSPACE             0x2A
#define KEY_TAB                   0x2B
#define KEY_SPACE                 0x2C
#define KEY_MINUS                 0x2D
#define KEY_EQUAL                 0x2E
#define KEY_LEFTBRACE             0x2F
#define KEY_RIGHTBRACE            0x30
#define KEY_BACKSLASH             0x31
#define KEY_SEMICOLON             0x33
#define KEY_APOSTROPHE            0x34
#define KEY_GRAVE                 0x35
#define KEY_COMMA                 0x36
#define KEY_DOT                   0x37
#define KEY_SLASH                 0x38
#define KEY_CAPSLOCK              0x39
#define KEY_F1                    0x3A
#define KEY_F2                    0x3B
#define KEY_F3                    0x3C
#define KEY_F4                    0x3D
#define KEY_F5                    0x3E
#define KEY_F6                    0x3F
#define KEY_F7                    0x40
#define KEY_F8                    0x41
#define KEY_F9                    0x42
#define KEY_F10                   0x43
#define KEY_F11                   0x44
#define KEY_F12                   0x45
#define KEY_PRINTSCREEN           0x46
#define KEY_SCROLLLOCK            0x47
#define KEY_PAUSE                 0x48
#define KEY_INSERT                0x49
#define KEY_HOME                  0x4A
#define KEY_PAGEUP                0x4B
#define KEY_DELETE                0x4C
#define KEY_END                   0x4D
#define KEY_PAGEDOWN              0x4E
#define KEY_RIGHT                 0x4F
#define KEY_LEFT                  0x50
#define KEY_DOWN                  0x51
#define KEY_UP                    0x52
#define KEY_NUMLOCK               0x53
#define KEY_MENU                  0x65

/************************** S T R U C T U R E S *******************************/

/* ASCII to HID scancode + shift modifier mapping */
typedef struct
{
    uint8_t keycode;
    uint8_t shift;    /* 1 = shift required */
} ascii_hid_map_t;

/***************************** V A R I A B L E S ******************************/

static badbt_state_t badbt_state;
static ctrl_cmd_t badbt_req;  /* initialized via CTRL_CMD_DEFAULT_REQ() before use */

/* Set to true when running on SiN360 binary-SPI firmware.
 * AT path (ble_hid_*) is used when false; binary CMD_BLE_HID_* when true. */
static bool s_use_spi_hid = false;


/********************* F U N C T I O N   P R O T O T Y P E S ******************/

static void badbt_send_key(uint8_t modifier, uint8_t keycode);
static void badbt_release_all(void);
static void badbt_type_char(char c);
static void badbt_type_string(const char *str);
static bool badbt_parse_line(const char *line);
static uint8_t badbt_parse_key_name(const char *name);
static uint8_t badbt_parse_modifier(const char *name, const char **remainder);
static uint16_t badbt_count_lines(const char *buf, uint32_t len);
static void badbt_show_progress(const char *filename);
static bool badbt_check_abort(void);

/*************** B I N A R Y   S P I   H I D   H E L P E R S *****************/

/* HID boot keyboard report: [modifier, reserved, key1..key6] — 8 bytes */
#define BADBT_SPI_REPORT_LEN  8u

/*============================================================================*/
/**
  * @brief  Start BLE HID advertising via binary SPI (SiN360 path)
  * @param  name  Device name string to advertise (null-terminated)
  * @retval 0 on success, non-zero on error
  */
/*============================================================================*/
static int badbt_spi_hid_init(const char *name)
{
    m1_cmd_t  cmd;
    m1_resp_t resp;

    memset(&cmd, 0, sizeof(cmd));
    cmd.magic       = M1_CMD_MAGIC;
    cmd.cmd_id      = CMD_BLE_HID_START;
    if (name && name[0])
    {
        size_t nlen = strlen(name);
        if (nlen >= M1_MAX_CMD_PAYLOAD)
            nlen = M1_MAX_CMD_PAYLOAD - 1u;
        memcpy(cmd.payload, name, nlen);
        cmd.payload[nlen] = '\0';
        cmd.payload_len   = (uint8_t)(nlen + 1u);
    }

    int rc = m1_esp32_send_cmd(&cmd, &resp, 3000);
    if (rc != 0 || resp.status != RESP_OK)
        return -1;
    return 0;
}


/*============================================================================*/
/**
  * @brief  Stop BLE HID via binary SPI (SiN360 path)
  */
/*============================================================================*/
static void badbt_spi_hid_stop(void)
{
    m1_resp_t resp;
    (void)m1_esp32_simple_cmd(CMD_BLE_HID_STOP, &resp, 2000);
}


/*============================================================================*/
/**
  * @brief  Query BLE HID connection status via binary SPI (SiN360 path)
  * @retval true if a host device is connected
  */
/*============================================================================*/
static bool badbt_spi_hid_is_connected(void)
{
    m1_resp_t resp;
    int rc = m1_esp32_simple_cmd(CMD_BLE_HID_STATUS, &resp, 1000);
    if (rc != 0 || resp.status != RESP_OK || resp.payload_len < 1u)
        return false;
    /* payload[0] bit flags: bit0=active, bit1=connected, bit2=notify_en, bit3=advertising */
    return (resp.payload[0] & 0x02u) != 0u;
}


/*============================================================================*/
/**
  * @brief  Send a standard 8-byte HID keyboard boot report via binary SPI
  * @param  modifier  HID modifier byte (Ctrl/Shift/Alt/GUI)
  * @param  keycode   HID key scancode (0x00 = no key / release)
  */
/*============================================================================*/
static void badbt_spi_hid_send_kb(uint8_t modifier, uint8_t keycode)
{
    m1_cmd_t  cmd;
    m1_resp_t resp;

    memset(&cmd, 0, sizeof(cmd));
    cmd.magic          = M1_CMD_MAGIC;
    cmd.cmd_id         = CMD_BLE_HID_REPORT;
    cmd.payload_len    = BADBT_SPI_REPORT_LEN;
    cmd.payload[0]     = modifier;
    cmd.payload[1]     = 0x00;  /* reserved */
    cmd.payload[2]     = keycode;
    /* payload[3..7] remain 0 (no additional keys in the 6-key rollover slots) */

    (void)m1_esp32_send_cmd(&cmd, &resp, 500);
}

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/**
  * @brief  Send a key press via BLE HID, wait, then release
  */
/*============================================================================*/
static void badbt_send_key(uint8_t modifier, uint8_t keycode)
{
    if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC) {
        uint8_t keys[1] = { keycode };
        (void)m1_esp32_rpc_ble_hid_key(modifier, keys, keycode ? 1u : 0u);
    } else if (s_use_spi_hid)
        badbt_spi_hid_send_kb(modifier, keycode);
    else
        ble_hid_send_kb(&badbt_req, modifier, keycode);
    osDelay(BADBT_KEY_PRESS_MS);

    badbt_release_all();
    osDelay(BADBT_KEY_RELEASE_MS);
}


/*============================================================================*/
/**
  * @brief  Release all keys (send empty HID report)
  */
/*============================================================================*/
static void badbt_release_all(void)
{
    if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
        (void)m1_esp32_rpc_ble_hid_key(0u, NULL, 0u);
    else if (s_use_spi_hid)
        badbt_spi_hid_send_kb(0, 0);
    else
        ble_hid_send_kb(&badbt_req, 0, 0);
}


/*============================================================================*/
/**
  * @brief  Type a single ASCII character via BLE HID keyboard
  */
/*============================================================================*/
static void badbt_type_char(char c)
{
    if (c < 0x20 || c > 0x7E)
    {
        if (c == '\n' || c == '\r')
        {
            badbt_send_key(0, KEY_ENTER);
        }
        else if (c == '\t')
        {
            badbt_send_key(0, KEY_TAB);
        }
        return;
    }

    const busb_ascii_hid_map_t *entry = busb_ascii_to_hid(c);
    uint8_t mod = entry->shift ? HID_MOD_LSHIFT : 0;
    badbt_send_key(mod, entry->keycode);
}


/*============================================================================*/
/**
  * @brief  Type a string character by character via BLE HID
  */
/*============================================================================*/
static void badbt_type_string(const char *str)
{
    uint8_t count = 0;
    while (*str && badbt_state.running)
    {
        badbt_type_char(*str++);
        osDelay(BADBT_INTER_CHAR_MS);

        /* Check for abort every 4 characters */
        if (++count >= 4)
        {
            count = 0;
            if (badbt_check_abort())
            {
                badbt_state.running = 0;
                break;
            }
        }
    }
}


/*============================================================================*/
/**
  * @brief  Parse a named key to HID scancode
  * @retval HID keycode or KEY_NONE if not recognized
  */
/*============================================================================*/
static uint8_t badbt_parse_key_name(const char *name)
{
    return busb_parse_key_name(name);
}


/*============================================================================*/
/**
  * @brief  Parse a modifier keyword and return its HID modifier bit
  */
/*============================================================================*/
static uint8_t badbt_parse_modifier(const char *name, const char **remainder)
{
    return busb_parse_modifier(name, remainder);
}


/*============================================================================*/
/**
  * @brief  Parse and execute a single DuckyScript line (BLE HID transport)
  * @retval true if line was valid, false on error
  */
/*============================================================================*/
static bool badbt_parse_line(const char *line)
{
    /* Skip leading whitespace */
    while (*line == ' ' || *line == '\t') line++;

    /* Skip empty lines */
    if (*line == '\0' || *line == '\n' || *line == '\r')
        return true;

    /* REM — comment */
    if (strncmp(line, "REM ", 4) == 0 || strncmp(line, "REM\r", 4) == 0 ||
        strncmp(line, "REM\n", 4) == 0 || strcmp(line, "REM") == 0)
        return true;

    /* DELAY <ms> — broken into 100ms chunks for abort responsiveness */
    if (strncmp(line, "DELAY ", 6) == 0)
    {
        uint32_t ms = (uint32_t)atoi(line + 6);
        while (ms > 0 && badbt_state.running)
        {
            uint32_t chunk = (ms > 100) ? 100 : ms;
            osDelay(chunk);
            ms -= chunk;
            if (badbt_check_abort())
            {
                badbt_state.running = 0;
                break;
            }
        }
        return true;
    }

    /* DEFAULT_DELAY <ms> */
    if (strncmp(line, "DEFAULT_DELAY ", 14) == 0 ||
        strncmp(line, "DEFAULTDELAY ", 13) == 0)
    {
        const char *p = line + (line[7] == '_' ? 14 : 13);
        badbt_state.default_delay_ms = (uint16_t)atoi(p);
        return true;
    }

    /* STRING <text> */
    if (strncmp(line, "STRING ", 7) == 0)
    {
        badbt_type_string(line + 7);
        return true;
    }

    /* MOUSE_MOVE <dx> <dy>  — relative pointer movement (dx dy as integers) */
    if (strncmp(line, "MOUSE_MOVE ", 11) == 0)
    {
        if (!s_use_spi_hid)
        {
            const char *args = line + 11;
            char *next;
            long dx = strtol(args, &next, 10);
            if (next == args) return true;
            args = next;
            long dy = strtol(args, &next, 10);
            if (next == args) return true;
            if (dx < -127) dx = -127;
            if (dx >  127) dx =  127;
            if (dy < -127) dy = -127;
            if (dy >  127) dy =  127;
            ble_hid_send_mouse(&badbt_req, 0, (int8_t)dx, (int8_t)dy, 0);
            osDelay(BADBT_KEY_RELEASE_MS);
        }
        return true;
    }

    /* MOUSE_CLICK [LEFT|RIGHT|MIDDLE]  — click a mouse button */
    if (strncmp(line, "MOUSE_CLICK", 11) == 0)
    {
        if (!s_use_spi_hid)
        {
            uint8_t btn = 0x01; /* default: left */
            const char *arg = line + 11;
            while (*arg == ' ') arg++;
            if (strncmp(arg, "RIGHT",  5) == 0) btn = 0x02;
            else if (strncmp(arg, "MIDDLE", 6) == 0) btn = 0x04;
            ble_hid_send_mouse(&badbt_req, btn, 0, 0, 0);
            osDelay(BADBT_KEY_PRESS_MS);
            ble_hid_send_mouse(&badbt_req, 0, 0, 0, 0);
            osDelay(BADBT_KEY_RELEASE_MS);
        }
        return true;
    }

    /* MOUSE_SCROLL <amount>  — scroll wheel (+up, -down) */
    if (strncmp(line, "MOUSE_SCROLL ", 13) == 0)
    {
        if (!s_use_spi_hid)
        {
            int wheel = atoi(line + 13);
            if (wheel < -127) wheel = -127;
            if (wheel >  127) wheel =  127;
            ble_hid_send_mouse(&badbt_req, 0, 0, 0, (int8_t)wheel);
            osDelay(BADBT_KEY_RELEASE_MS);
            /* Release */
            ble_hid_send_mouse(&badbt_req, 0, 0, 0, 0);
        }
        return true;
    }

    /* MEDIA <action>  — Consumer Control HID usage */
    if (strncmp(line, "MEDIA ", 6) == 0)
    {
        if (!s_use_spi_hid)
        {
            const char *action = line + 6;
            uint16_t usage = 0;
            if      (strncmp(action, "PLAY_PAUSE",  10) == 0) usage = 0x00CD;
            else if (strncmp(action, "NEXT",         4) == 0) usage = 0x00B5;
            else if (strncmp(action, "PREVIOUS",     8) == 0) usage = 0x00B6;
            else if (strncmp(action, "PREV",         4) == 0) usage = 0x00B6;
            else if (strncmp(action, "STOP",         4) == 0) usage = 0x00B7;
            else if (strncmp(action, "MUTE",         4) == 0) usage = 0x00E2;
            else if (strncmp(action, "VOLUME_UP",    9) == 0) usage = 0x00E9;
            else if (strncmp(action, "VOLUME_DOWN", 11) == 0) usage = 0x00EA;
            else if (strncmp(action, "VOL_UP",       6) == 0) usage = 0x00E9;
            else if (strncmp(action, "VOL_DOWN",     8) == 0) usage = 0x00EA;
            if (usage != 0)
            {
                ble_hid_send_media(&badbt_req, usage);
                osDelay(BADBT_KEY_PRESS_MS);
                ble_hid_send_media(&badbt_req, 0); /* release */
                osDelay(BADBT_KEY_RELEASE_MS);
            }
        }
        return true;
    }

    /* REPEAT <n> */
    if (strncmp(line, "REPEAT ", 7) == 0)
    {
        int count = atoi(line + 7);
        if (count > 0 && badbt_state.last_line[0] != '\0')
        {
            for (int i = 0; i < count && badbt_state.running; i++)
            {
                badbt_parse_line(badbt_state.last_line);
                if (badbt_state.default_delay_ms > 0)
                    osDelay(badbt_state.default_delay_ms);
            }
        }
        return true;
    }

    /* Try as modifier combo: CTRL x, GUI r, ALT F4, SHIFT INSERT, etc. */
    {
        uint8_t mod_accum = 0;
        const char *cur = line;
        const char *rest = NULL;

        while (cur && *cur)
        {
            uint8_t m = badbt_parse_modifier(cur, &rest);
            if (m == 0)
                break;
            mod_accum |= m;
            cur = rest;
        }

        if (mod_accum != 0)
        {
            if (cur != NULL && *cur != '\0')
            {
                char keybuf[32];
                strncpy(keybuf, cur, sizeof(keybuf) - 1);
                keybuf[sizeof(keybuf) - 1] = '\0';
                int kl = (int)strlen(keybuf);
                while (kl > 0 && (keybuf[kl-1] == '\r' || keybuf[kl-1] == '\n' ||
                       keybuf[kl-1] == ' '))
                    keybuf[--kl] = '\0';

                uint8_t keycode = badbt_parse_key_name(keybuf);
                if (keycode != KEY_NONE)
                {
                    if (strlen(keybuf) == 1 && keybuf[0] >= 0x20 && keybuf[0] <= 0x7E)
                    {
                        uint8_t char_mod = busb_ascii_to_hid(keybuf[0])->shift ?
                                           HID_MOD_LSHIFT : 0;
                        mod_accum |= char_mod;
                    }
                    badbt_send_key(mod_accum, keycode);
                }
                else
                {
                    badbt_send_key(mod_accum, KEY_NONE);
                }
            }
            else
            {
                badbt_send_key(mod_accum, KEY_NONE);
            }
            return true;
        }
    }

    /* Try as standalone key name */
    {
        char keybuf[32];
        strncpy(keybuf, line, sizeof(keybuf) - 1);
        keybuf[sizeof(keybuf) - 1] = '\0';
        int kl = (int)strlen(keybuf);
        while (kl > 0 && (keybuf[kl-1] == '\r' || keybuf[kl-1] == '\n' ||
               keybuf[kl-1] == ' '))
            keybuf[--kl] = '\0';

        uint8_t keycode = badbt_parse_key_name(keybuf);
        if (keycode != KEY_NONE)
        {
            badbt_send_key(0, keycode);
            return true;
        }
    }

    M1_LOG_W(M1_LOGDB_TAG, "Unknown cmd: %s\r\n", line);
    return true;
}


/*============================================================================*/
/**
  * @brief  Count lines in a text buffer
  */
/*============================================================================*/
static uint16_t badbt_count_lines(const char *buf, uint32_t len)
{
    return busb_count_lines(buf, len);
}


/*============================================================================*/
/**
  * @brief  Show execution progress on LCD
  */
/*============================================================================*/
static void badbt_show_progress(const char *filename)
{
    char buf[32];

    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

    m1_draw_text(&m1_u8g2, 2, 10, 124, "Bad-BT", TEXT_ALIGN_CENTER);

    /* Show filename (truncated) */
    char name_buf[24];
    strncpy(name_buf, filename, sizeof(name_buf) - 1);
    name_buf[sizeof(name_buf) - 1] = '\0';
    m1_draw_text(&m1_u8g2, 2, 24, 124, name_buf, TEXT_ALIGN_CENTER);

    /* Progress */
    snprintf(buf, sizeof(buf), "Line %d / %d",
             badbt_state.current_line, badbt_state.total_lines);
    m1_draw_text(&m1_u8g2, 2, 38, 124, buf, TEXT_ALIGN_CENTER);

    if (badbt_state.running)
        m1_draw_text(&m1_u8g2, 2, 52, 124, "Running...", TEXT_ALIGN_CENTER);
    else
        m1_draw_text(&m1_u8g2, 2, 52, 124, "Done", TEXT_ALIGN_CENTER);

    m1_button_bar_draw(NULL, NULL, ok_circle_8x8,
                       badbt_state.running ? "Stop" : "OK",
                       NULL, NULL);

    m1_u8g2_nextpage();
}


/*============================================================================*/
/**
  * @brief  Check if user pressed BACK to abort
  * @retval true if abort requested
  */
/*============================================================================*/
static bool badbt_check_abort(void)
{
    S_M1_Main_Q_t q_item;
    S_M1_Buttons_Status btn;

    if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
    {
        if (q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            if (xQueueReceive(button_events_q_hdl, &btn, 0) == pdTRUE)
            {
                if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
                 || btn.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK
                 || btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
                 || btn.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
                {
                    return true;
                }
            }
        }
    }
    return false;
}


/*============================================================================*/
/**
  * @brief  Show "waiting for connection" screen with abort check
  * @retval true if connected, false if aborted or timeout
  */
/*============================================================================*/
static bool badbt_wait_for_connection(void)
{
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    m1_draw_text(&m1_u8g2, 2, 10, 124, "Bad-BT", TEXT_ALIGN_CENTER);
    m1_draw_text(&m1_u8g2, 2, 26, 124, m1_badbt_name, TEXT_ALIGN_CENTER);
    m1_draw_text(&m1_u8g2, 2, 42, 124, "Connecting...", TEXT_ALIGN_CENTER);
    m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Stop", NULL, NULL);
    m1_u8g2_nextpage();

    /* Poll for connection with user abort check */
    uint32_t t0 = osKernelGetTickCount();
    uint8_t dots = 0;

    while ((osKernelGetTickCount() - t0) < (BADBT_CONNECT_TIMEOUT * 1000))
    {
        /* Check for connection (1-second polls) */
        bool connected_now;
        if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
        {
            osDelay(1000);
            connected_now = m1_esp32_rpc_ble_hid_is_connected();
        }
        else if (s_use_spi_hid)
        {
            osDelay(1000);
            connected_now = badbt_spi_hid_is_connected();
        }
        else
        {
            uint8_t ret = ble_hid_wait_connect(&badbt_req, 1);
            connected_now = (ret == SUCCESS);
        }

        if (connected_now)
        {
            badbt_state.connected = 1;
            return true;
        }

        /* Check for user abort */
        if (badbt_check_abort())
            return false;

        /* Update screen with animated dots */
        dots = (dots + 1) % 4;
        char dot_str[8];
        memset(dot_str, '.', dots);
        dot_str[dots] = '\0';

        m1_u8g2_firstpage();
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        m1_draw_text(&m1_u8g2, 2, 10, 124, "Bad-BT", TEXT_ALIGN_CENTER);
        m1_draw_text(&m1_u8g2, 2, 24, 124, m1_badbt_name, TEXT_ALIGN_CENTER);

        char wait_str[24];
        snprintf(wait_str, sizeof(wait_str), "Pair from target%s", dot_str);
        m1_draw_text(&m1_u8g2, 2, 38, 124, wait_str, TEXT_ALIGN_CENTER);

        /* Show elapsed time */
        uint32_t elapsed = (osKernelGetTickCount() - t0) / 1000;
        char time_str[16];
        snprintf(time_str, sizeof(time_str), "%lus / %ds", (unsigned long)elapsed, BADBT_CONNECT_TIMEOUT);
        m1_draw_text(&m1_u8g2, 2, 50, 124, time_str, TEXT_ALIGN_CENTER);

        m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Stop", NULL, NULL);
        m1_u8g2_nextpage();
    }

    return false;
}


/*============================================================================*/
/**
  * @brief  Execute a DuckyScript file over BLE HID (assumes already connected)
  * @param  filepath: full path to script on SD card
  * @retval true on success, false on error/abort
  */
/*============================================================================*/
static bool badbt_execute_file(const char *filepath)
{
    FIL fp;
    FRESULT fres;
    UINT bytes_read;
    char script_buf[BADBT_MAX_SCRIPT_SIZE];
    char line_buf[BADBT_MAX_LINE_LEN];

    /* Read script file */
    fres = f_open(&fp, filepath, FA_READ);
    if (fres != FR_OK)
    {
        M1_LOG_E(M1_LOGDB_TAG, "Failed to open: %s (err=%d)\r\n", filepath, fres);
        return false;
    }

    fres = f_read(&fp, script_buf, BADBT_MAX_SCRIPT_SIZE - 1, &bytes_read);
    f_close(&fp);

    if (fres != FR_OK || bytes_read == 0)
    {
        M1_LOG_E(M1_LOGDB_TAG, "Read failed (err=%d, bytes=%lu)\r\n", fres, (unsigned long)bytes_read);
        return false;
    }
    script_buf[bytes_read] = '\0';

    /* Init execution state */
    memset(&badbt_state, 0, sizeof(badbt_state));
    badbt_state.running   = 1;
    badbt_state.connected = 1;
    badbt_state.total_lines = badbt_count_lines(script_buf, bytes_read);

    const char *fname = strrchr(filepath, '/');
    if (fname) fname++; else fname = filepath;

    /* Execute script lines */
    const char *p = script_buf;
    const char *end = script_buf + bytes_read;

    while (p < end && badbt_state.running)
    {
        const char *line_end = p;
        while (line_end < end && *line_end != '\n')
            line_end++;

        size_t line_len = (size_t)(line_end - p);
        if (line_len >= BADBT_MAX_LINE_LEN)
            line_len = BADBT_MAX_LINE_LEN - 1;

        memcpy(line_buf, p, line_len);
        line_buf[line_len] = '\0';

        /* Trim trailing CR */
        if (line_len > 0 && line_buf[line_len - 1] == '\r')
            line_buf[line_len - 1] = '\0';

        badbt_state.current_line++;

        /* Execute the line */
        badbt_parse_line(line_buf);

        /* Save for REPEAT */
        if (strncmp(line_buf, "REPEAT ", 7) != 0)
        {
            strncpy(badbt_state.last_line, line_buf,
                    sizeof(badbt_state.last_line) - 1);
            badbt_state.last_line[sizeof(badbt_state.last_line) - 1] = '\0';
        }

        /* Default delay between commands */
        if (badbt_state.default_delay_ms > 0)
            osDelay(badbt_state.default_delay_ms);

        /* Update progress display every 4 lines */
        if ((badbt_state.current_line & 3) == 0)
            badbt_show_progress(fname);

        /* Check for abort */
        if (badbt_check_abort())
        {
            badbt_state.running = 0;
            break;
        }

        /* Advance past newline */
        p = line_end;
        if (p < end && *p == '\n')
            p++;
    }

    /* Ensure all keys released */
    badbt_release_all();

    /* Show final progress */
    badbt_state.running = 0;
    badbt_show_progress(fname);
    osDelay(500);

    return true;
}


/*============================================================================*/
/**
  * @brief  (Re)init file browser pointed directly at the BadUSB folder.
  *         Deinit first if needed, then init fresh at BADBT_DIR.
  */
/*============================================================================*/
static void badbt_init_file_browser(void)
{
    S_M1_file_browser_hdl *fb = m1_fb_init(&m1_u8g2);

    /* Point directly at BadUSB folder instead of root */
    free(fb->info.dir_name);
    fb->info.dir_name = malloc(strlen(BADBT_DIR) + 1);
    if (!fb->info.dir_name) { m1_fb_deinit(); return; }
    strcpy(fb->info.dir_name, BADBT_DIR);
    fb->dir_level = 1;
    {
        uint16_t *tmp_l = realloc(fb->listing_index_buffer, 2 * sizeof(uint16_t));
        uint16_t *tmp_r = realloc(fb->row_index_buffer, 2 * sizeof(uint16_t));
        if (!tmp_l || !tmp_r)
        {
            if (tmp_l) fb->listing_index_buffer = tmp_l;
            if (tmp_r) fb->row_index_buffer = tmp_r;
            m1_fb_deinit();
            return;
        }
        fb->listing_index_buffer = tmp_l;
        fb->row_index_buffer = tmp_r;
    }
    fb->listing_index_buffer[0] = 0;
    fb->row_index_buffer[0] = 0;
    fb->listing_index_buffer[1] = 0;
    fb->row_index_buffer[1] = 0;

    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
    m1_u8g2_nextpage();

    m1_fb_display(NULL);
}


/*============================================================================*/
/**
  * @brief  Bad-BT menu entry point
  *
  * Flow: Init HID → Wait for BLE connection → File browser loop
  *       (select & execute payloads, stay connected) → Back = disconnect
  */
/*============================================================================*/
void badbt_run(void)
{
    S_M1_Buttons_Status this_button_status;
    S_M1_Main_Q_t q_item;
    S_M1_file_info *f_info;
    BaseType_t ret;
    char filepath[128];

    /* ---- Phase 1: Init ESP32 & BLE HID ---- */

    {
        ctrl_cmd_t tmp = CTRL_CMD_DEFAULT_REQ();
        badbt_req = tmp;
    }

    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    m1_draw_text(&m1_u8g2, 2, 10, 124, "Bad-BT", TEXT_ALIGN_CENTER);
    m1_draw_text(&m1_u8g2, 2, 30, 124, "Init BLE HID...", TEXT_ALIGN_CENTER);
    m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, NULL, NULL);
    m1_u8g2_nextpage();

    /* Ensure ESP32 hardware and SPI task are initialized */
    if ( !m1_esp32_get_init_status() )
        m1_esp32_init();

    if (m1_esp32_lifecycle_at_task_required(m1_esp32_active_transport()) &&
        !get_esp32_main_init_status())
        esp32_main_init();

    if (m1_esp32_lifecycle_at_task_required(m1_esp32_active_transport()) &&
        !get_esp32_main_init_status())
    {
        m1_message_box(&m1_u8g2, "Bad-BT", "ESP32 not", "ready", " OK ");
        m1_esp32_deinit();
        return;
    }

    /* Detect firmware type using the esp32_feature_map classifier (Phase C).
     * esp32_firmware_is_sin360() encodes: BLE_HID present AND WIFI_JOIN absent
     * — a positive indicator that guards against a transient caps-probe failure
     * (bitmap=0) silently routing AT firmware into the SPI HID path. */
    s_use_spi_hid = esp32_firmware_is_sin360(m1_esp32_caps_get_bitmap());

    if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
    {
        /* brain CD3 M1_RPC path: BLE_HID_INIT then wait for advertising. */
        if (m1_esp32_rpc_ble_hid_init(m1_badbt_name) != M1_ESP32_RPC_OK)
        {
            m1_message_box(&m1_u8g2, "Bad-BT", "BLE HID init", "RPC failed", " OK ");
            m1_esp32_deinit();
            return;
        }
    }
    else if (s_use_spi_hid)
    {
        /* SiN360 binary-SPI path: CMD_BLE_HID_START */
        int init_ret = badbt_spi_hid_init(m1_badbt_name);
        if (init_ret != 0)
        {
            char step_msg[16];
            snprintf(step_msg, sizeof(step_msg), "fail rc %d", init_ret);
            m1_message_box(&m1_u8g2, "Bad-BT", "BLE HID init", step_msg, " OK ");
            m1_esp32_deinit();
            return;
        }
    }
    else
    {
        /* AT firmware path: ble_hid_init() */
        uint8_t init_ret = ble_hid_init(&badbt_req, m1_badbt_name);
        if (init_ret != SUCCESS)
        {
            char step_msg[16];
            snprintf(step_msg, sizeof(step_msg), "fail step %d", init_ret);
            m1_message_box(&m1_u8g2, "Bad-BT", "BLE HID init", step_msg, " OK ");
            m1_esp32_deinit();
            return;
        }
    }

    /* ---- Phase 2: Wait for target device to pair ---- */

    memset(&badbt_state, 0, sizeof(badbt_state));

    if (!badbt_wait_for_connection())
    {
        if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
            (void)m1_esp32_rpc_ble_hid_deinit();
        else if (s_use_spi_hid)
            badbt_spi_hid_stop();
        else
            ble_hid_deinit(&badbt_req);
        if (!badbt_state.connected)
            m1_message_box(&m1_u8g2, "Bad-BT", "Connection", "timeout", " OK ");
        m1_esp32_deinit();
        return;
    }

    /* Brief settle delay after connection */
    osDelay(1000);

    /* ---- Phase 3: Connected — file browser loop ---- */

    /* Check SD card */
    if (m1_sdcard_get_status() != SD_access_OK)
    {
        if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
            (void)m1_esp32_rpc_ble_hid_deinit();
        else if (s_use_spi_hid)
            badbt_spi_hid_stop();
        else
            ble_hid_deinit(&badbt_req);
        m1_message_box(&m1_u8g2, "Bad-BT", "SD card not", "available", " OK ");
        m1_esp32_deinit();
        return;
    }

    /* Ensure BadUSB directory exists (shared with BadUSB) */
    if (!m1_fb_check_existence(BADBT_DIR))
        m1_fb_make_dir(BADBT_DIR);

    /* Init file browser and navigate directly to BadUSB folder */
    badbt_init_file_browser();

    /* File browser event loop — stays connected until BACK */
    while (1)
    {
        ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(M1_FB_SCROLL_WAIT_MS));
        if (ret != pdTRUE)
        {
            m1_fb_animate();
            continue;
        }

        if (q_item.q_evt_type != Q_EVENT_KEYPAD)
            continue;

        ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
        if (ret != pdTRUE)
            continue;

        /* BACK/LEFT = disconnect & exit */
        if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
         || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
        {
            m1_fb_deinit();
            break;
        }

        /* Pass button events to file browser */
        f_info = m1_fb_display(&this_button_status);
        if (f_info->status == FB_OK && f_info->file_is_selected)
        {
            /* Build full file path */
            snprintf(filepath, sizeof(filepath), "%s/%s",
                     f_info->dir_name, f_info->file_name);

            /* Show confirmation */
            char msg_line[28];
            strncpy(msg_line, f_info->file_name, sizeof(msg_line) - 1);
            msg_line[sizeof(msg_line) - 1] = '\0';

            m1_u8g2_firstpage();
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
            u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
            m1_draw_text(&m1_u8g2, 2, 10, 124, "Run script?", TEXT_ALIGN_CENTER);
            m1_draw_text(&m1_u8g2, 2, 28, 124, msg_line, TEXT_ALIGN_CENTER);
            m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Run", NULL, NULL);
            m1_u8g2_nextpage();

            /* Wait for OK or BACK */
            bool confirmed = false;
            while (1)
            {
                ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
                if (ret != pdTRUE) continue;
                if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

                ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
                if (ret != pdTRUE) continue;

                if (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK ||
                    this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
                {
                    confirmed = true;
                    break;
                }
                if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK ||
                    this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
                {
                    break;
                }
            }

            if (confirmed)
            {
                bool ok = badbt_execute_file(filepath);
                if (ok)
                    m1_message_box(&m1_u8g2, "Bad-BT", "Script", "complete", " OK ");
                else
                    m1_message_box(&m1_u8g2, "Bad-BT", "Script", "error", " OK ");
            }

            /* Return to BadUSB folder — full reinit for clean state */
            m1_fb_deinit();
            badbt_init_file_browser();
        }
    }

    /* ---- Phase 4: Disconnect & cleanup ---- */
    if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
        (void)m1_esp32_rpc_ble_hid_deinit();
    else if (s_use_spi_hid)
        badbt_spi_hid_stop();
    else
        ble_hid_deinit(&badbt_req);
    m1_esp32_deinit();
}

#endif /* M1_APP_BADBT_ENABLE */
