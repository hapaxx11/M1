/* See COPYING.txt for license details. */

/*
 *
 *  m1_settings.c
 *
 *  M1 RFID functions
 *
 * M1 Project
 *
 */

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "m1_compile_cfg.h"
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_settings.h"
#include "m1_buzzer.h"
#include "m1_lcd.h"
#include "m1_infrared.h"
#include "m1_lp5814.h"
#include "m1_display.h"
#include "ff.h"
#include "m1_log_debug.h"
#include "m1_system.h"
#include "m1_file_util.h"
#include "m1_scene.h"
#include "m1_virtual_kb.h"
#include "m1_clock_util.h"
#include "subghz_protocol_ignore.h"
#include "subghz_freq_presets.h"
#include "subghz_modem_profile.h"
#include "text_scroll.h"
#ifdef M1_APP_RPC_ENABLE
#include "m1_rpc.h"
#endif
#ifdef M1_APP_WIFI_CONNECT_ENABLE
#include "m1_wifi.h"
#include "m1_wifi_cred.h"
#endif
#if M1_HAS_RGB_BACKLIGHT
#include "m1_rgb_backlight.h"
#endif

/*************************** D E F I N E S ************************************/

#define SETTINGS_TAG              "SETT"
#define SETTINGS_FILE_PATH        "0:/System/settings.cfg"
#define SETTINGS_FILE_MAX_SIZE    768
#define RGB_BACKLIGHT_COLOR_KEY   "rgb_backlight_color="

/* LCD & Notifications menu items */
#if M1_HAS_RGB_BACKLIGHT
#define LCD_SETTINGS_ITEMS   14
#else
#define LCD_SETTINGS_ITEMS   13
#endif
#define LCD_SET_BRIGHTNESS   0
#define LCD_SET_BUZZER       1
#define LCD_SET_LED          2
#define LCD_SET_LED_COLOR    3
#define LCD_SET_LOWBATT_CLR  4
#define LCD_SET_ORIENT       5
#define LCD_SET_SLEEP        6
#define LCD_SET_TEXT_SIZE    7
#define LCD_SET_DARK_MODE    8
#define LCD_SET_TZ_OFFSET    9
#if M1_HAS_RGB_BACKLIGHT
#define LCD_SET_RGB_BACKLIGHT 10
#define LCD_SET_IR_EXT        11
#else
#define LCD_SET_IR_EXT        10
#endif
#define LCD_SET_SHOW_KEYS     (LCD_SET_IR_EXT + 1)
#define LCD_SET_TEXT_SCROLL   (LCD_SET_SHOW_KEYS + 1)

//************************** S T R U C T U R E S *******************************\n
/***************************** V A R I A B L E S ******************************/

static const uint8_t s_brightness_values[] = { 0, 64, 128, 192, 255 };
static const char *s_brightness_text[] = { "Off", "Low", "Med", "High", "Max" };
static const char *s_orient_text[] = { "Normal", "Southpaw", "Remote" };
static const char *s_sleep_text[] = { "30s", "1 min", "5 min", "10 min", "15 min", "Never" };
static const char *s_text_size_text[] = { "Small", "Medium", "Large" };
static bool s_bluetooth_direct_enabled;

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

void menu_settings_init(void);
void menu_settings_exit(void);
void settings_save_to_sd(void);
#if M1_HAS_RGB_BACKLIGHT
void app_rgb_backlight_run(void);
#endif

/* Sub-GHz save format accessors (defined in m1_sub_ghz.c) */
extern uint8_t subghz_get_save_fmt_ext(void);
extern void    subghz_set_save_fmt_ext(uint8_t fmt);

/* Sub-GHz radio config accessors (defined in m1_sub_ghz.c) */
extern uint8_t subghz_get_freq_idx_ext(void);
extern void    subghz_set_freq_idx_ext(uint8_t idx);
extern uint8_t subghz_get_mod_idx_ext(void);
extern void    subghz_set_mod_idx_ext(uint8_t idx);
extern bool    subghz_get_hopping_ext(void);
extern void    subghz_set_hopping_ext(bool v);
extern bool    subghz_get_smart_scan_ext(void);
extern void    subghz_set_smart_scan_ext(bool v);
extern bool    subghz_get_sound_ext(void);
extern void    subghz_set_sound_ext(bool v);
extern bool    subghz_get_autosave_ext(void);
extern void    subghz_set_autosave_ext(bool v);
extern uint8_t subghz_get_tx_power_idx_ext(void);
extern void    subghz_set_tx_power_idx_ext(uint8_t idx);
extern int8_t  subghz_get_rssi_threshold_ext(void);
extern void    subghz_set_rssi_threshold_ext(int8_t v);
extern uint32_t subghz_get_user_custom_freq_ext(void);
extern void     subghz_set_user_custom_freq_ext(uint32_t hz);

/* Receiver history quality-of-life toggles */
extern bool    subghz_get_remove_duplicates_ext(void);
extern void    subghz_set_remove_duplicates_ext(bool v);
extern bool    subghz_get_delete_old_signals_ext(void);
extern void    subghz_set_delete_old_signals_ext(bool v);

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void menu_settings_init(void)
{
	;
} // void menu_settings_init(void)


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void menu_settings_exit(void)
{
	;
} // void menu_settings_exit(void)

bool settings_bluetooth_direct_enabled(void)
{
    return s_bluetooth_direct_enabled;
}

void settings_set_bluetooth_direct_enabled(bool enabled)
{
    s_bluetooth_direct_enabled = enabled;
}

/*============================================================================*/
/**
  * @brief  Apply screen orientation and sync m1_southpaw_mode
  */
/*============================================================================*/
void settings_apply_orientation(uint8_t orient)
{
    m1_screen_orientation = orient;
    m1_southpaw_mode = (orient == M1_ORIENT_SOUTHPAW) ? 1 : 0;

    if (orient == M1_ORIENT_SOUTHPAW)
        m1_lcd_set_rotation(U8G2_R0);
    else if (orient == M1_ORIENT_REMOTE)
        m1_lcd_set_rotation(U8G2_R1);
    else
        m1_lcd_set_rotation(U8G2_R2);
}

/*============================================================================*/
/**
  * @brief  LCD & Notifications settings — config-style menu matching the
  *         SubGhz Config scene layout: no bottom bar, < > arrows on the
  *         selected item to indicate L/R cycling, 8px rows from y=12.
  */
/*============================================================================*/

/* Layout constants — aligned with SubGhz Config scene */
#define LCD_CFG_AREA_TOP     12   /* Y below title + separator line      */
#define LCD_CFG_TEXT_W      122   /* Highlight / text area width           */
#define LCD_CFG_SCROLLBAR_X 124   /* Scrollbar left edge (3px wide)       */
#define LCD_CFG_SCROLLBAR_W   3   /* Scrollbar track width                */

static const char *const lcd_cfg_labels[LCD_SETTINGS_ITEMS] = {
    "Brightness:",
    "Buzzer:",
    "LED Notify:",
    "LED Color:",
    "LowBatt Clr:",
    "Orientation:",
    "Sleep After:",
    "Text Size:",
    "Dark Mode:",
    "Local TZ:",
#if M1_HAS_RGB_BACKLIGHT
    "RGB Backlight:",
#endif
    "External IR:",
    "Show Keys:",
    "Text Scroll:",
};

static char led_color_buf[8]; /* "#RRGGBB" + NUL */
static char lowbatt_color_buf[8]; /* "#RRGGBB" + NUL */
static char tz_label_buf[8]; /* "UTC+14" + NUL */

static const char *lcd_cfg_get_value(uint8_t item)
{
    switch (item)
    {
    case LCD_SET_BRIGHTNESS: return s_brightness_text[m1_brightness_level];
    case LCD_SET_BUZZER:     return m1_buzzer_on ? "On" : "Off";
    case LCD_SET_LED:        return m1_led_notify_on ? "On" : "Off";
    case LCD_SET_LED_COLOR:
        snprintf(led_color_buf, sizeof(led_color_buf), "#%02X%02X%02X",
                 m1_led_color_r, m1_led_color_g, m1_led_color_b);
        return led_color_buf;
    case LCD_SET_LOWBATT_CLR:
        snprintf(lowbatt_color_buf, sizeof(lowbatt_color_buf), "#%02X%02X%02X",
                 m1_led_lowbatt_r, m1_led_lowbatt_g, m1_led_lowbatt_b);
        return lowbatt_color_buf;
    case LCD_SET_ORIENT:     return s_orient_text[m1_screen_orientation];
    case LCD_SET_SLEEP:      return s_sleep_text[m1_sleep_timeout_idx];
    case LCD_SET_TEXT_SIZE:
        switch (m1_menu_style)
        {
        case 1:  return s_text_size_text[1];
        case 2:  return s_text_size_text[2];
        case 0:
        default: return s_text_size_text[0];
        }
    case LCD_SET_DARK_MODE:  return m1_dark_mode ? "On" : "Off";
    case LCD_SET_TZ_OFFSET:
        clock_tz_label(m1_clock_tz_offset, tz_label_buf, sizeof(tz_label_buf));
        return tz_label_buf;
#if M1_HAS_RGB_BACKLIGHT
    case LCD_SET_RGB_BACKLIGHT:
        return rgb_backlight_is_installed() ? "Configured" : "Not found";
#endif
    case LCD_SET_IR_EXT:     return m1_ir_ext_on ? "On" : "Off";
    case LCD_SET_SHOW_KEYS:  return settings_show_key_blocks() ? "On" : "Off";
    case LCD_SET_TEXT_SCROLL: return text_scroll_marquee() ? "Marquee" : "Standard";
    default:                 return "";
    }
}

/*============================================================================*/
/**
  * @brief  Parse a hex color string "#RRGGBB" or "RRGGBB" into r, g, b.
  * @retval 1 on success, 0 on invalid input.
  */
/*============================================================================*/
uint8_t settings_parse_hex_color(const char *str, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (str == NULL || r == NULL || g == NULL || b == NULL) return 0;
    if (str[0] == '#') str++;
    if (strlen(str) < 6) return 0;

    uint32_t val = 0;
    for (uint8_t i = 0; i < 6; i++)
    {
        char c = str[i];
        uint8_t nib;
        if (c >= '0' && c <= '9')      nib = c - '0';
        else if (c >= 'A' && c <= 'F')  nib = c - 'A' + 10;
        else if (c >= 'a' && c <= 'f')  nib = c - 'a' + 10;
        else return 0;
        val = (val << 4) | nib;
    }
    *r = (val >> 16) & 0xFF;
    *g = (val >> 8) & 0xFF;
    *b = val & 0xFF;
    return 1;
}


void settings_lcd_and_notifications(void)
{
    S_M1_Buttons_Status this_button_status;
    S_M1_Main_Q_t q_item;
    BaseType_t ret;

    uint8_t sel = 0;
    uint8_t scroll = 0;
    uint8_t needs_redraw = 1;

    while (1)
    {
        if (needs_redraw)
        {
            needs_redraw = 0;

            const uint8_t item_h   = m1_menu_item_h();
            const uint8_t text_ofs = item_h - 1;
            const uint8_t visible  = M1_MENU_VIS(LCD_SETTINGS_ITEMS);

            m1_u8g2_firstpage();
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

            /* Title */
            u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
            m1_draw_text(&m1_u8g2, 2, 9, 120, "LCD & Notifications", TEXT_ALIGN_CENTER);

            /* Separator line */
            u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);

            /* Config items */
            u8g2_SetFont(&m1_u8g2, m1_menu_font());

            /* Compute value x-position so the longest label never abuts
             * its value — in medium/large fonts labels are wider, but
             * keep it inside the text area so long values and arrows
             * still fit before the scrollbar. */
            u8g2_uint_t max_lw = 0;
            for (uint8_t j = 0; j < LCD_SETTINGS_ITEMS; j++)
            {
                u8g2_uint_t w = u8g2_GetStrWidth(&m1_u8g2, lcd_cfg_labels[j]);
                if (w > max_lw) max_lw = w;
            }
            u8g2_uint_t val_x_pref = 4 + max_lw + 4;   /* label start + max width + gap */
            u8g2_uint_t val_x_max  = LCD_CFG_TEXT_W - 18; /* keep value/arrows within text area */
            u8g2_uint_t val_x      = (val_x_pref < val_x_max) ? val_x_pref : val_x_max;
            u8g2_uint_t arrow_x    = val_x - 6;         /* "<" one glyph-cell left       */

            for (uint8_t v = 0; v < visible && (scroll + v) < LCD_SETTINGS_ITEMS; v++)
            {
                uint8_t i = scroll + v;
                uint8_t y = LCD_CFG_AREA_TOP + v * item_h;
                const char *val = lcd_cfg_get_value(i);
                bool compact = (i == LCD_SET_TEXT_SCROLL);
                u8g2_SetFont(&m1_u8g2, compact ? M1_DISP_SUB_MENU_FONT_N : m1_menu_font());
                u8g2_uint_t row_val_x = val_x;
                u8g2_uint_t row_arrow_x = arrow_x;
                u8g2_uint_t vw = u8g2_GetStrWidth(&m1_u8g2, val);
                if (compact)
                {
                    row_val_x = text_scroll_value_x(LCD_CFG_TEXT_W, vw);
                    row_arrow_x = (row_val_x >= 6) ? row_val_x - 6 : 0;
                }

                if (i == sel)
                {
                    /* Highlight selected row — rounded corners */
                    u8g2_DrawRBox(&m1_u8g2, 1, y, LCD_CFG_TEXT_W, item_h, 2);
                    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
                }

                /* Label on left */
                u8g2_DrawStr(&m1_u8g2, 4, y + text_ofs, lcd_cfg_labels[i]);

                /* Value on right with < > arrows for selected item */
                if (i == sel)
                {
                    u8g2_DrawStr(&m1_u8g2, row_arrow_x, y + text_ofs, "<");
                    u8g2_DrawStr(&m1_u8g2, row_val_x, y + text_ofs, val);
                    u8g2_DrawStr(&m1_u8g2, row_val_x + vw + 2, y + text_ofs, ">");
                }
                else
                {
                    u8g2_DrawStr(&m1_u8g2, row_val_x, y + text_ofs, val);
                }

                u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
            }

            /* Scrollbar — only when items exceed visible area */
            if (LCD_SETTINGS_ITEMS > visible)
            {
                uint8_t sb_area_h   = visible * item_h;
                uint8_t sb_handle_h = sb_area_h / LCD_SETTINGS_ITEMS;
                if (sb_handle_h < 6) sb_handle_h = 6;
                uint8_t sb_travel_h = (sb_area_h > sb_handle_h) ? (sb_area_h - sb_handle_h) : 0;
                uint8_t sb_handle_y = LCD_CFG_AREA_TOP;
                if (LCD_SETTINGS_ITEMS > 1)
                    sb_handle_y += (uint8_t)((uint16_t)sb_travel_h * sel / (LCD_SETTINGS_ITEMS - 1));

                u8g2_DrawVLine(&m1_u8g2, LCD_CFG_SCROLLBAR_X + LCD_CFG_SCROLLBAR_W / 2,
                               LCD_CFG_AREA_TOP, sb_area_h);
                u8g2_DrawRBox(&m1_u8g2, LCD_CFG_SCROLLBAR_X, sb_handle_y,
                              LCD_CFG_SCROLLBAR_W, sb_handle_h, 1);
            }

            m1_u8g2_nextpage();
        }

        ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
        if (ret != pdTRUE) continue;
        if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

        ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
        if (ret != pdTRUE) continue;

        /* Back — save and exit */
        if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
        {
            settings_save_to_sd();
            xQueueReset(main_q_hdl);
            break;
        }

        /* LED Color / Low Batt Color editor — allow OK/LEFT/RIGHT so UI cues match behavior */
        if ((sel == LCD_SET_LED_COLOR || sel == LCD_SET_LOWBATT_CLR) &&
            (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK ||
             this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK ||
             this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK))
        {
            uint8_t *cr, *cg, *cb;
            const char *prompt;
            if (sel == LCD_SET_LED_COLOR)
            {
                cr = &m1_led_color_r; cg = &m1_led_color_g; cb = &m1_led_color_b;
                prompt = "LED Color (hex)";
            }
            else
            {
                cr = &m1_led_lowbatt_r; cg = &m1_led_lowbatt_g; cb = &m1_led_lowbatt_b;
                prompt = "LowBatt Clr (hex)";
            }
            char cur_hex[8];
            char new_hex[8];
            snprintf(cur_hex, sizeof(cur_hex), "%02X%02X%02X", *cr, *cg, *cb);
            if (m1_vkb_get_text(prompt, cur_hex, new_hex, sizeof(new_hex)))
            {
                uint8_t r, g, b;
                if (settings_parse_hex_color(new_hex, &r, &g, &b))
                {
                    *cr = r; *cg = g; *cb = b;
                }
            }
            this_button_status.event[BUTTON_OK_KP_ID] = BUTTON_EVENT_IDLE;
            this_button_status.event[BUTTON_LEFT_KP_ID] = BUTTON_EVENT_IDLE;
            this_button_status.event[BUTTON_RIGHT_KP_ID] = BUTTON_EVENT_IDLE;
            needs_redraw = 1;
            continue;
        }

#if M1_HAS_RGB_BACKLIGHT
        if (sel == LCD_SET_RGB_BACKLIGHT &&
            this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
        {
            app_rgb_backlight_run();
            this_button_status.event[BUTTON_OK_KP_ID] = BUTTON_EVENT_IDLE;
            needs_redraw = 1;
            continue;
        }
#endif

        /* External IR: OK runs a TX self-test (solid 38 kHz carrier on PA9 +
           register readout) to diagnose the external transmitter. */
        if (sel == LCD_SET_IR_EXT &&
            this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
        {
            infrared_ext_tx_selftest();
            this_button_status.event[BUTTON_OK_KP_ID] = BUTTON_EVENT_IDLE;
            needs_redraw = 1;
            continue;
        }

        /* Up/Down — navigate with scroll */
        if (this_button_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
        {
            sel = (sel == 0) ? (LCD_SETTINGS_ITEMS - 1) : (sel - 1);
            if (sel < scroll)
                scroll = sel;
            if (sel == LCD_SETTINGS_ITEMS - 1)
            {
                uint8_t vis = M1_MENU_VIS(LCD_SETTINGS_ITEMS);
                scroll = (LCD_SETTINGS_ITEMS > vis) ? LCD_SETTINGS_ITEMS - vis : 0;
            }
            needs_redraw = 1;
        }
        if (this_button_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
        {
            sel = (sel + 1) % LCD_SETTINGS_ITEMS;
            {
                uint8_t vis = M1_MENU_VIS(LCD_SETTINGS_ITEMS);
                if (sel >= scroll + vis)
                    scroll = sel - vis + 1;
            }
            if (sel == 0)
                scroll = 0;
            needs_redraw = 1;
        }

        /* Left — decrement selected setting */
        if (this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
        {
            if (sel == LCD_SET_BRIGHTNESS)
            {
                m1_brightness_level = (m1_brightness_level == 0) ? 4 : (m1_brightness_level - 1);
                lp5814_backlight_on(s_brightness_values[m1_brightness_level]);
            }
            else if (sel == LCD_SET_BUZZER)
                m1_buzzer_on = !m1_buzzer_on;
            else if (sel == LCD_SET_LED)
                m1_led_notify_on = !m1_led_notify_on;
            else if (sel == LCD_SET_ORIENT)
                settings_apply_orientation((m1_screen_orientation == 0) ? 2 : (m1_screen_orientation - 1));
            else if (sel == LCD_SET_SLEEP)
                m1_sleep_timeout_idx = (m1_sleep_timeout_idx == 0) ? 5 : (m1_sleep_timeout_idx - 1);
            else if (sel == LCD_SET_TEXT_SIZE)
            {
                uint8_t menu_style = (m1_menu_style <= 2) ? m1_menu_style : 0;
                m1_menu_style = (menu_style == 0) ? 2 : (menu_style - 1);
                uint8_t vis = M1_MENU_VIS(LCD_SETTINGS_ITEMS);
                if (sel >= scroll + vis)
                    scroll = sel - vis + 1;
                else if (LCD_SETTINGS_ITEMS <= vis)
                    scroll = 0;
            }
            else if (sel == LCD_SET_DARK_MODE)
                m1_lcd_set_dark_mode(!m1_dark_mode);
            else if (sel == LCD_SET_TZ_OFFSET)
                m1_clock_tz_offset = (m1_clock_tz_offset <= -12) ? 14 : (int8_t)(m1_clock_tz_offset - 1);
            else if (sel == LCD_SET_SHOW_KEYS)
                settings_set_show_key_blocks(!settings_show_key_blocks());
            else if (sel == LCD_SET_TEXT_SCROLL)
                text_scroll_set_marquee(!text_scroll_marquee());
            else if (sel == LCD_SET_IR_EXT)
            {
                m1_ir_ext_on = !m1_ir_ext_on;
                infrared_ext_power(m1_ir_ext_on); /* power the modules while enabled */
            }
            needs_redraw = 1;
        }

        /* Right — increment selected setting */
        if (this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
        {
            if (sel == LCD_SET_BRIGHTNESS)
            {
                m1_brightness_level = (m1_brightness_level >= 4) ? 0 : (m1_brightness_level + 1);
                lp5814_backlight_on(s_brightness_values[m1_brightness_level]);
            }
            else if (sel == LCD_SET_BUZZER)
            {
                m1_buzzer_on = !m1_buzzer_on;
                if (m1_buzzer_on) m1_buzzer_notification();
            }
            else if (sel == LCD_SET_LED)
                m1_led_notify_on = !m1_led_notify_on;
            else if (sel == LCD_SET_ORIENT)
                settings_apply_orientation((m1_screen_orientation + 1) % 3);
            else if (sel == LCD_SET_SLEEP)
                m1_sleep_timeout_idx = (m1_sleep_timeout_idx >= 5) ? 0 : (m1_sleep_timeout_idx + 1);
            else if (sel == LCD_SET_TEXT_SIZE)
            {
                m1_menu_style = (m1_menu_style >= 2) ? 0 : (m1_menu_style + 1);
                uint8_t vis = M1_MENU_VIS(LCD_SETTINGS_ITEMS);
                if (sel >= scroll + vis)
                    scroll = sel - vis + 1;
                else if (LCD_SETTINGS_ITEMS <= vis)
                    scroll = 0;
            }
            else if (sel == LCD_SET_DARK_MODE)
                m1_lcd_set_dark_mode(!m1_dark_mode);
            else if (sel == LCD_SET_TZ_OFFSET)
                m1_clock_tz_offset = (m1_clock_tz_offset >= 14) ? -12 : (int8_t)(m1_clock_tz_offset + 1);
            else if (sel == LCD_SET_SHOW_KEYS)
                settings_set_show_key_blocks(!settings_show_key_blocks());
            else if (sel == LCD_SET_TEXT_SCROLL)
                text_scroll_set_marquee(!text_scroll_marquee());
            else if (sel == LCD_SET_IR_EXT)
            {
                m1_ir_ext_on = !m1_ir_ext_on;
                infrared_ext_power(m1_ir_ext_on); /* power the modules while enabled */
            }
            needs_redraw = 1;
        }
    }
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void settings_buzzer(void)
{
	//buzzer_demo_play();
} // void settings_sound(void)


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void settings_power(void)
{
	;
} // void settings_power(void)


/*============================================================================*/
/**
  * @brief  Save user settings to SD card (0:/System/settings.cfg)
  */
/*============================================================================*/
void settings_save_to_sd(void)
{
    FIL fp;
    FRESULT fres;
    UINT bw;
    char buf[64];

    /* Ensure System directory exists */
    f_mkdir("0:/System");

    fres = f_open(&fp, SETTINGS_FILE_PATH, FA_WRITE | FA_CREATE_ALWAYS);
    if (fres != FR_OK)
    {
        M1_LOG_W(SETTINGS_TAG, "Save failed (err=%d)\r\n", fres);
        return;
    }

    bool write_ok = true;

#define SETTINGS_WRITE(fmt, ...) \
    do { \
        if (write_ok) { \
            snprintf(buf, sizeof(buf), fmt, __VA_ARGS__); \
            size_t _sw_len = strlen(buf); \
            if (f_write(&fp, buf, _sw_len, &bw) != FR_OK || bw != _sw_len) \
                write_ok = false; \
        } \
    } while (0)

    SETTINGS_WRITE("brightness=%d\n", m1_brightness_level);

    SETTINGS_WRITE("buzzer=%d\n", m1_buzzer_on);

    SETTINGS_WRITE("led_notify=%d\n", m1_led_notify_on);

    SETTINGS_WRITE("led_color=%02X%02X%02X\n",
             m1_led_color_r, m1_led_color_g, m1_led_color_b);

    SETTINGS_WRITE("led_lowbatt=%02X%02X%02X\n",
             m1_led_lowbatt_r, m1_led_lowbatt_g, m1_led_lowbatt_b);

    SETTINGS_WRITE("orientation=%d\n", m1_screen_orientation);

    SETTINGS_WRITE("sleep_timeout=%d\n", m1_sleep_timeout_idx);

    SETTINGS_WRITE("menu_style=%d\n", m1_menu_style);

    SETTINGS_WRITE("dark_mode=%d\n", m1_dark_mode);

    {
        char show_keys_line[SETTINGS_SHOW_KEY_BLOCKS_LINE_SIZE];
        if (settings_show_key_blocks_save(show_keys_line, sizeof(show_keys_line)))
            SETTINGS_WRITE("%s", show_keys_line);
        else
            write_ok = false;
    }

    {
        char text_scroll_line[SETTINGS_TEXT_SCROLL_LINE_SIZE];
        if (text_scroll_save(text_scroll_line, sizeof(text_scroll_line)))
            SETTINGS_WRITE("%s", text_scroll_line);
        else
            write_ok = false;
    }

    SETTINGS_WRITE("ir_external=%d\n", m1_ir_ext_on);

    SETTINGS_WRITE("ism_region=%d\n", m1_device_stat.config.ism_band_region);

    SETTINGS_WRITE("subghz_save_fmt=%d\n", subghz_get_save_fmt_ext());

    SETTINGS_WRITE("subghz_freq_idx=%d\n", subghz_get_freq_idx_ext());
    SETTINGS_WRITE("subghz_freq_presets_v4=%d\n", 1);

    SETTINGS_WRITE("subghz_mod_idx=%d\n", subghz_get_mod_idx_ext());

    SETTINGS_WRITE("subghz_hopping=%d\n", subghz_get_hopping_ext() ? 1 : 0);

    SETTINGS_WRITE("subghz_smart_scan=%d\n", subghz_get_smart_scan_ext() ? 1 : 0);

    SETTINGS_WRITE("subghz_sound=%d\n", subghz_get_sound_ext() ? 1 : 0);

    SETTINGS_WRITE("subghz_autosave=%d\n", subghz_get_autosave_ext() ? 1 : 0);

    SETTINGS_WRITE("subghz_tx_power=%d\n", subghz_get_tx_power_idx_ext());

    SETTINGS_WRITE("subghz_rssi_threshold=%d\n", (int)subghz_get_rssi_threshold_ext());

    SETTINGS_WRITE("subghz_custom_freq=%lu\n", (unsigned long)subghz_get_user_custom_freq_ext());

    /* Receiver history quality-of-life toggles */
    SETTINGS_WRITE("subghz_remove_duplicates=%d\n", subghz_get_remove_duplicates_ext() ? 1 : 0);
    SETTINGS_WRITE("subghz_delete_old_signals=%d\n", subghz_get_delete_old_signals_ext() ? 1 : 0);

    /* Protocol Filter — ignored groups as a big-endian hex bitmask.
     * 8 hex chars for the 32-bit group mask; fits easily in the 64-byte line. */
    {
        char ign_hex[SUBGHZ_IGNORE_HEX_BUFSZ];
        if (subghz_ignore_serialize_hex(ign_hex, sizeof(ign_hex)) > 0)
            SETTINGS_WRITE("subghz_ignore=%s\n", ign_hex);
    }

    SETTINGS_WRITE("clock_tz_offset=%d\n", (int)m1_clock_tz_offset);
    SETTINGS_WRITE("bluetooth_direct=%u\n",
                   s_bluetooth_direct_enabled ? 1u : 0u);

#ifdef M1_APP_WIFI_CONNECT_ENABLE
    {
        wifi_boot_config_t wifi_config = wifi_boot_config_get();
        SETTINGS_WRITE("wifi_auto_connect=%u\n", wifi_config.auto_connect ? 1u : 0u);
        SETTINGS_WRITE("wifi_primary_idx=%u\n", (unsigned)wifi_config.primary_index);
    }
#endif

#if M1_HAS_RGB_BACKLIGHT
    {
        rgb_backlight_color_t c = rgb_backlight_get_color();
        rgb_backlight_hw_config_t cfg = rgb_backlight_get_config();
        SETTINGS_WRITE("rgb_backlight_installed=%d\n",
                 rgb_backlight_is_installed() ? 1 : 0);
        SETTINGS_WRITE("rgb_backlight_mode=%d\n",
                 (int)rgb_backlight_get_mode());
        SETTINGS_WRITE("rgb_backlight_brightness=%u\n",
                 (unsigned)rgb_backlight_get_brightness());
        SETTINGS_WRITE("rgb_backlight_color=%02X%02X%02X\n",
                 c.r, c.g, c.b);
        SETTINGS_WRITE("rgb_backlight_leds=%u\n", (unsigned)cfg.led_count);
        SETTINGS_WRITE("rgb_backlight_order=%d\n", (int)cfg.color_order);
    }
#endif

#ifdef M1_APP_BADBT_ENABLE
    SETTINGS_WRITE("badbt_name=%s\n", m1_badbt_name);
#endif

#undef SETTINGS_WRITE

    if (!write_ok)
    {
        M1_LOG_W(SETTINGS_TAG, "Write error during save\r\n");
    }

    f_close(&fp);
}


/*============================================================================*/
/**
  * @brief  Load user settings from SD card (0:/System/settings.cfg)
  *         Sets m1_southpaw_mode and applies display rotation.
  */
/*============================================================================*/
void settings_load_from_sd(void)
{
    FIL fp;
    FRESULT fres;
    UINT br;
    char buf[SETTINGS_FILE_MAX_SIZE];
    char *p;
    int val;
    s_bluetooth_direct_enabled = false;
    settings_show_key_blocks_load(NULL);
    text_scroll_load(NULL);
#ifdef M1_APP_WIFI_CONNECT_ENABLE
    bool wifi_auto_connect = false;
    long wifi_primary_index = WIFI_BOOT_PRIMARY_NONE;
    wifi_boot_config_t wifi_config;

    wifi_boot_config_reset(&wifi_config);
    wifi_boot_config_set(wifi_config);
#endif

    fres = f_open(&fp, SETTINGS_FILE_PATH, FA_READ);
    if (fres != FR_OK)
        goto apply;  /* No settings file yet — apply defaults */

    fres = f_read(&fp, buf, sizeof(buf) - 1, &br);
    f_close(&fp);

    if (fres != FR_OK || br == 0)
        goto apply;

    buf[br] = '\0';

    /* Parse "brightness=X" */
    p = strstr(buf, "brightness=");
    if (p != NULL)
    {
        val = (int)(*(p + 11) - '0');
        if (val >= 0 && val <= 4)
            m1_brightness_level = (uint8_t)val;
    }

    /* Parse "buzzer=X" */
    p = strstr(buf, "buzzer=");
    if (p != NULL)
    {
        val = (int)(*(p + 7) - '0');
        if (val == 0 || val == 1)
            m1_buzzer_on = (uint8_t)val;
    }

    /* Parse "led_notify=X" */
    p = strstr(buf, "led_notify=");
    if (p != NULL)
    {
        val = (int)(*(p + 11) - '0');
        if (val == 0 || val == 1)
            m1_led_notify_on = (uint8_t)val;
    }

    /* Parse "led_color=RRGGBB" */
    p = strstr(buf, "led_color=");
    if (p != NULL)
    {
        uint8_t r, g, b;
        if (settings_parse_hex_color(p + 10, &r, &g, &b))
        {
            m1_led_color_r = r;
            m1_led_color_g = g;
            m1_led_color_b = b;
        }
    }

    /* Parse "led_lowbatt=RRGGBB" */
    p = strstr(buf, "led_lowbatt=");
    if (p != NULL)
    {
        uint8_t r, g, b;
        if (settings_parse_hex_color(p + 12, &r, &g, &b))
        {
            m1_led_lowbatt_r = r;
            m1_led_lowbatt_g = g;
            m1_led_lowbatt_b = b;
        }
    }

    /* Parse "orientation=X" */
    p = strstr(buf, "orientation=");
    if (p != NULL)
    {
        val = (int)(*(p + 12) - '0');
        if (val >= 0 && val <= 2)
            m1_screen_orientation = (uint8_t)val;
    }

    /* Parse "sleep_timeout=X" */
    p = strstr(buf, "sleep_timeout=");
    if (p != NULL)
    {
        val = (int)(*(p + 14) - '0');
        if (val >= 0 && val <= 5)
            m1_sleep_timeout_idx = (uint8_t)val;
    }

    /* Parse "menu_style=X" */
    p = strstr(buf, "menu_style=");
    if (p != NULL)
    {
        val = (int)(*(p + 11) - '0');
        if (val >= 0 && val <= 2)
            m1_menu_style = (uint8_t)val;
    }

    /* Parse "dark_mode=X" */
    p = strstr(buf, "dark_mode=");
    if (p != NULL)
    {
        val = (int)(*(p + 10) - '0');
        if (val == 0 || val == 1)
            m1_dark_mode = (uint8_t)val;
    }

    settings_show_key_blocks_load(buf);
    text_scroll_load(buf);

    /* Parse "ir_external=X" */
    p = strstr(buf, "ir_external=");
    if (p != NULL)
    {
        val = (int)(*(p + 12) - '0');
        if (val == 0 || val == 1)
            m1_ir_ext_on = (uint8_t)val;
    }

    /* Parse "bluetooth_direct=X" */
    p = strstr(buf, "bluetooth_direct=");
    if (p != NULL)
    {
        val = (int)(*(p + 17) - '0');
        if (val == 0 || val == 1)
            s_bluetooth_direct_enabled = (val != 0);
    }

    /* Parse "ism_region=X" */
    p = strstr(buf, "ism_region=");
    if (p != NULL)
    {
        val = (int)(*(p + 11) - '0');
        if (val >= 0 && val <= 3)
            m1_device_stat.config.ism_band_region = (uint8_t)val;
    }

    /* Parse "subghz_save_fmt=X" */
    p = strstr(buf, "subghz_save_fmt=");
    if (p != NULL)
    {
        val = (int)(*(p + 16) - '0');
        if (val == 0 || val == 1)
            subghz_set_save_fmt_ext((uint8_t)val);
    }

    /* Migrate the saved index through each preset-table insertion once. */
    uint8_t freq_presets_version = 0;
    if (strstr(buf, "subghz_freq_presets_v4=1") != NULL)
        freq_presets_version = 4;
    else if (strstr(buf, "subghz_freq_presets_v3=1") != NULL)
        freq_presets_version = 3;
    else if (strstr(buf, "subghz_freq_presets_v2=1") != NULL)
        freq_presets_version = 2;
    p = strstr(buf, "subghz_freq_idx=");
    if (p != NULL)
    {
        char *end;
        long lval = strtol(p + 16, &end, 10);
        if (end != p + 16 && (*end == '\n' || *end == '\r' || *end == '\0' || *end == ' '))
            subghz_set_freq_idx_ext(subghz_freq_preset_migrate_index_version(
                (uint8_t)lval, freq_presets_version));
    }

    /* Parse "subghz_mod_idx=X" (all compiled general presets) */
    p = strstr(buf, "subghz_mod_idx=");
    if (p != NULL)
    {
        val = (int)(*(p + 15) - '0');
        if (val >= 0 && val < SUBGHZ_MOD_PRESET_COUNT)
            subghz_set_mod_idx_ext((uint8_t)val);
    }

    /* Parse "subghz_hopping=X" (0 or 1) */
    p = strstr(buf, "subghz_hopping=");
    if (p != NULL)
    {
        val = (int)(*(p + 15) - '0');
        if (val == 0 || val == 1)
            subghz_set_hopping_ext(val == 1);
    }

    /* Parse "subghz_smart_scan=X" (0 or 1) */
    p = strstr(buf, "subghz_smart_scan=");
    if (p != NULL)
    {
        val = (int)(*(p + 18) - '0');
        if (val == 0 || val == 1)
            subghz_set_smart_scan_ext(val == 1);
    }

    /* Parse "subghz_sound=X" (0 or 1) */
    p = strstr(buf, "subghz_sound=");
    if (p != NULL)
    {
        val = (int)(*(p + 13) - '0');
        if (val == 0 || val == 1)
            subghz_set_sound_ext(val == 1);
    }

    /* Parse "subghz_autosave=X" (0 or 1) */
    p = strstr(buf, "subghz_autosave=");
    if (p != NULL)
    {
        val = (int)(*(p + 16) - '0');
        if (val == 0 || val == 1)
            subghz_set_autosave_ext(val == 1);
    }

    /* Parse "subghz_tx_power=X" (0–3) */
    p = strstr(buf, "subghz_tx_power=");
    if (p != NULL)
    {
        val = (int)(*(p + 16) - '0');
        if (val >= 0 && val <= 3)
            subghz_set_tx_power_idx_ext((uint8_t)val);
    }

    /* Parse "subghz_rssi_threshold=N" (-50 to -100) */
    p = strstr(buf, "subghz_rssi_threshold=");
    if (p != NULL)
    {
        char *end;
        long lval = strtol(p + 22, &end, 10);
        if (end != p + 22 &&
            (*end == '\n' || *end == '\r' || *end == '\0') &&
            lval >= -100 && lval <= -50)
        {
            subghz_set_rssi_threshold_ext((int8_t)lval);
        }
    }

    /* Parse "subghz_remove_duplicates=X" (0 or 1) */
    p = strstr(buf, "subghz_remove_duplicates=");
    if (p != NULL)
    {
        val = (int)(*(p + 25) - '0');
        if (val == 0 || val == 1)
            subghz_set_remove_duplicates_ext(val == 1);
    }

    /* Parse "subghz_delete_old_signals=X" (0 or 1) */
    p = strstr(buf, "subghz_delete_old_signals=");
    if (p != NULL)
    {
        val = (int)(*(p + 26) - '0');
        if (val == 0 || val == 1)
            subghz_set_delete_old_signals_ext(val == 1);
    }

    /* Parse "subghz_ignore=HHHH..." — Protocol Filter ignored-group bitmask.
     * Copy the hex run into a local buffer (bounded) and hand it to the
     * deserializer, which clears the set first and tolerates short strings. */
    p = strstr(buf, "subghz_ignore=");
    if (p != NULL)
    {
        p += 14;   /* skip "subghz_ignore=" */
        char ign_hex[SUBGHZ_IGNORE_HEX_BUFSZ];
        size_t k = 0;
        while (k < sizeof(ign_hex) - 1 &&
               ((p[k] >= '0' && p[k] <= '9') ||
                (p[k] >= 'a' && p[k] <= 'f') ||
                (p[k] >= 'A' && p[k] <= 'F')))
        {
            ign_hex[k] = p[k];
            k++;
        }
        ign_hex[k] = '\0';
        subghz_ignore_deserialize_hex(ign_hex);
    }

    /* Parse "subghz_custom_freq=N" (Hz, 300000000–932000000) */
    p = strstr(buf, "subghz_custom_freq=");
    if (p != NULL)
    {
        char *end;
        unsigned long uval = strtoul(p + 19, &end, 10);
        if (end != p + 19 &&
            (*end == '\n' || *end == '\r' || *end == '\0') &&
            uval >= 300000000UL && uval <= 932000000UL)
        {
            subghz_set_user_custom_freq_ext((uint32_t)uval);
        }
    }

    /* Parse "clock_tz_offset=N" (-12..+14) */
    p = strstr(buf, "clock_tz_offset=");
    if (p != NULL)
    {
        char *end;
        long lval = strtol(p + 16, &end, 10);
        if (end != p + 16 &&
            (*end == '\n' || *end == '\0') &&
            lval >= -12 && lval <= 14)
        {
            m1_clock_tz_offset = (int8_t)lval;
        }
    }

#ifdef M1_APP_WIFI_CONNECT_ENABLE
    p = strstr(buf, "wifi_auto_connect=");
    if (p != NULL)
    {
        char *end;
        long parsed = strtol(p + 18, &end, 10);
        if (end != p + 18 && (parsed == 0 || parsed == 1) &&
            (*end == '\n' || *end == '\r' || *end == '\0' || *end == ' '))
            wifi_auto_connect = parsed == 1;
    }

    p = strstr(buf, "wifi_primary_idx=");
    if (p != NULL)
    {
        char *end;
        long parsed = strtol(p + 17, &end, 10);
        if (end != p + 17 && parsed >= 0 && parsed <= WIFI_BOOT_PRIMARY_NONE &&
            (*end == '\n' || *end == '\r' || *end == '\0' || *end == ' '))
            wifi_primary_index = parsed;
    }

    if (wifi_primary_index < WIFI_CRED_MAX_STORED)
        (void)wifi_boot_config_set_primary(&wifi_config,
                                            (uint8_t)wifi_primary_index,
                                            WIFI_CRED_MAX_STORED);
    wifi_boot_config_set_enabled(&wifi_config, wifi_auto_connect);
    wifi_boot_config_set(wifi_config);
#endif

#if M1_HAS_RGB_BACKLIGHT
    p = strstr(buf, "rgb_backlight_installed=");
    if (p != NULL)
    {
        char *end;
        long lval = strtol(p + 24, &end, 10);
        if (end != p + 24 && (*end == '\n' || *end == '\r' || *end == '\0'))
        {
            rgb_backlight_set_installed(lval == 1);
        }
    }

    p = strstr(buf, "rgb_backlight_mode=");
    if (p != NULL)
    {
        char *end;
        long lval = strtol(p + 19, &end, 10);
        if (end != p + 19 && (*end == '\n' || *end == '\r' || *end == '\0') &&
            lval >= 0 && lval < RGB_BACKLIGHT_MODE_COUNT)
        {
            rgb_backlight_set_mode((rgb_backlight_mode_t)lval);
        }
    }

    p = strstr(buf, "rgb_backlight_brightness=");
    if (p != NULL)
    {
        char *end;
        long lval = strtol(p + 25, &end, 10);
        if (end != p + 25 && (*end == '\n' || *end == '\r' || *end == '\0') &&
            lval >= 0 && lval <= 255)
        {
            rgb_backlight_set_brightness((uint8_t)lval);
        }
    }

    p = strstr(buf, RGB_BACKLIGHT_COLOR_KEY);
    if (p != NULL)
    {
        uint8_t r, g, b;
        if (settings_parse_hex_color(p + strlen(RGB_BACKLIGHT_COLOR_KEY), &r, &g, &b))
        {
            rgb_backlight_set_color(r, g, b);
        }
    }

    p = strstr(buf, "rgb_backlight_leds=");
    if (p != NULL)
    {
        rgb_backlight_hw_config_t cfg = rgb_backlight_get_config();
        char *end;
        long lval = strtol(p + 19, &end, 10);
        if (end != p + 19 && (*end == '\n' || *end == '\r' || *end == '\0') &&
            lval >= 1 && lval <= RGB_BACKLIGHT_MAX_LEDS)
        {
            cfg.led_count = (uint8_t)lval;
            rgb_backlight_set_config(&cfg);
        }
    }

    p = strstr(buf, "rgb_backlight_order=");
    if (p != NULL)
    {
        rgb_backlight_hw_config_t cfg = rgb_backlight_get_config();
        char *end;
        long lval = strtol(p + 20, &end, 10);
        if (end != p + 20 && (*end == '\n' || *end == '\r' || *end == '\0') &&
            (lval == RGB_BACKLIGHT_ORDER_GRB || lval == RGB_BACKLIGHT_ORDER_RGB))
        {
            cfg.color_order = (rgb_backlight_color_order_t)lval;
            rgb_backlight_set_config(&cfg);
        }
    }
#endif

    /* Legacy: migrate "southpaw=1" if no orientation key found */
    if (strstr(buf, "orientation=") == NULL)
    {
        p = strstr(buf, "southpaw=");
        if (p != NULL && *(p + 9) == '1')
            m1_screen_orientation = M1_ORIENT_SOUTHPAW;
    }

#ifdef M1_APP_BADBT_ENABLE
    /* Parse "badbt_name=XYZ" */
    p = strstr(buf, "badbt_name=");
    if (p != NULL)
    {
        p += 11;  /* skip "badbt_name=" */
        char *end = strchr(p, '\n');
        if (!end) end = p + strlen(p);
        uint8_t len = end - p;
        if (len > BADBT_NAME_MAX_LEN) len = BADBT_NAME_MAX_LEN;
        if (len > 0)
        {
            memcpy(m1_badbt_name, p, len);
            m1_badbt_name[len] = '\0';
        }
    }
#endif

apply:
    /* Warm the ignore-group cache before any Sub-GHz RX decode path runs. */
    subghz_ignore_cache_warmup();

    /* Apply brightness */
    lp5814_backlight_on(s_brightness_values[m1_brightness_level]);

#if M1_HAS_RGB_BACKLIGHT
    rgb_backlight_init();
#endif

    /* Apply dark mode — sends the ST7567 hardware inverse display command
     * so the LCD matches the persisted m1_dark_mode value on boot. */
    m1_lcd_set_dark_mode(m1_dark_mode);

    /* Apply orientation */
    settings_apply_orientation(m1_screen_orientation);

    /* Power the external IR module rails if the feature is enabled, so the
     * HX-53 (+5_EXT) and HX-M121 (EXT3V3) are live from boot. */
    infrared_ext_power(m1_ir_ext_on);
#ifdef M1_APP_RPC_ENABLE
    m1_rpc_bluetooth_direct_setting_changed();
#endif
}


/*============================================================================*/
/**
  * @brief  Ensure all module SD card directories exist
  *         Call once after SD card is mounted (e.g. after settings_load_from_sd)
  */
/*============================================================================*/
void settings_ensure_sd_folders(void)
{
    static const char * const dirs[] = {
        "0:/NFC",
        "0:/RFID",
        "0:/SUBGHZ",
        "0:/IR",
        "0:/BadUSB",
        "0:/BT",
        "0:/System",
        "0:/apps"
    };

    for (uint8_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++)
    {
        fs_directory_ensure(dirs[i]);
    }
}
