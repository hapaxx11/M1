/* See COPYING.txt for license details. */

/**
 * @file   m1_ir_quick_remote.c
 * @brief  Quick-Access Category Remote — visual button grid for IR control.
 *
 * Provides Momentum-style category quick-remotes (TV, AC, Audio, Projector,
 * Fan, LED, Blu-ray/DVD, Monitor, Digital Sign) with visual button grids,
 * brute-force power scanning, and
 * last-used device persistence.
 *
 * Hardware-independent: all IR transmission delegates to m1_ir_universal.c
 * and m1_infrared.c via their existing transmit_command() patterns.
 */

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_ir_quick_remote.h"
#include "m1_ir_universal.h"
#include "m1_infrared.h"
#include "m1_display.h"
#include "m1_button_bar.h"
#include "m1_lcd.h"
#include "m1_system.h"
#include "m1_settings.h"
#include "m1_tasks.h"
#include "m1_watchdog.h"
#include "m1_buzzer.h"
#include "m1_scene.h"
#include "m1_submenu.h"
#include "m1_led_indicator.h"
#include "flipper_file.h"
#include "flipper_ir.h"
#include "irsnd.h"
#include "ff.h"
#include "ir_signal_record.h"   /* ir_str_contains_icase(), ir_cmd_parse() (Phase H) */
#include "ir_button_map.h"      /* ir_map_buttons() (Phase H) */

/*************************** D E F I N E S ************************************/

/** Grid layout — dimensions are computed dynamically per orientation. */
#define GRID_COLS          3  /* Standard logical grid width (3×3) */
#define GRID_ROWS          3  /* Standard logical grid height (3×3) */
#define GRID2_COLS         2  /* Compact logical grid width (2×2) */
#define GRID2_ROWS         2  /* Compact logical grid height (2×2) */
#define GRID_SIDEBAR_W     14 /* Left sidebar width: category label column */
#define GRID_BOTTOM_BAR_H  12 /* Reserved for navigation hints at bottom */

/** Last-used device persistence file */
#define IR_LAST_USED_FILE  "0:/System/ir_last_used.txt"

/** Maximum command name length for matching */
#define CMD_MATCH_LEN  24

/** Maximum path length */
#define QR_PATH_MAX    256

/*************************** S T R U C T U R E S *****************************/

/** Button definition for a grid cell */
typedef struct {
    const char *label;               /**< Display label (max 7 chars) */
    const char *cmd_name;            /**< Primary command name to match */
    const char * const *cmd_alts;    /**< NULL-terminated list of fallback names, or NULL */
} ir_grid_button_t;

/** Category layout definition */
typedef struct {
    const char          *title;          /**< Category title for browse screen header */
    const char          *short_label;    /**< 2–3 char sidebar label (e.g. "TV", "AC") */
    const char          *irdb_subdir;    /**< IRDB subdirectory (e.g. "TV") */
    const char          *universal_file; /**< Universal brute-force file */
    uint8_t              cols;           /**< Grid columns */
    uint8_t              rows;           /**< Grid rows */
    uint8_t              btn_count;      /**< Number of active buttons */
    const ir_grid_button_t *buttons;     /**< Button definitions */
} ir_category_layout_t;

/*************************** L A Y O U T S ***********************************/

/* --- TV 3×3 Grid — portrait 2-col order: Power/Mute, OK/Src, Vol+/Ch+, Vol-/Ch-, Menu --- */
static const ir_grid_button_t s_tv_buttons[IR_TV_BTN_COUNT] = {
    [IR_TV_POWER]  = { "Power",  "Power"    },
    [IR_TV_MUTE]   = { "Mute",   "Mute"     },
    [IR_TV_OK]     = { "OK",     "OK"       },
    [IR_TV_SOURCE] = { "Src",    "Source"   },
    [IR_TV_VOL_UP] = { "Vol+",   "Vol_up"   },
    [IR_TV_CH_UP]  = { "Ch+",    "Ch_next"  },
    [IR_TV_VOL_DN] = { "Vol-",   "Vol_dn"   },
    [IR_TV_CH_DN]  = { "Ch-",    "Ch_prev"  },
    [IR_TV_MENU]   = { "Menu",   "Menu"     },
};

/* Fallback candidate names for AC Power (many remotes use "Power" instead of "Off") */
static const char * const s_ac_power_alts[] = { "Power", "Power_on", "On", NULL };

/* --- AC 3×3 Grid — portrait 2-col order: Power/Mode, Swing/Fan, Temp+/Timer, Temp-/Turbo, Sleep --- */
static const ir_grid_button_t s_ac_buttons[IR_AC_BTN_COUNT] = {
    [IR_AC_POWER]   = { "Power",  "Off",       s_ac_power_alts },
    [IR_AC_MODE]    = { "Mode",   "Mode"     },
    [IR_AC_SWING]   = { "Swing",  "Swing"    },
    [IR_AC_FAN]     = { "Fan",    "Fan"      },
    [IR_AC_TEMP_UP] = { "Temp+",  "Temp_up"  },
    [IR_AC_TIMER]   = { "Timer",  "Timer"    },
    [IR_AC_TEMP_DN] = { "Temp-",  "Temp_dn"  },
    [IR_AC_TURBO]   = { "Turbo",  "Turbo"    },
    [IR_AC_SLEEP]   = { "Sleep",  "Sleep"    },
};

/* --- Audio 3×3 Grid — portrait 2-col order: Power/Mute, Src/Play, Vol+/Next, Vol-/Prev, Stop --- */
static const ir_grid_button_t s_aud_buttons[IR_AUD_BTN_COUNT] = {
    [IR_AUD_POWER]  = { "Power",  "Power"    },
    [IR_AUD_MUTE]   = { "Mute",   "Mute"     },
    [IR_AUD_SOURCE] = { "Src",    "Source"   },
    [IR_AUD_PLAY]   = { "Play",   "Play"     },
    [IR_AUD_VOL_UP] = { "Vol+",   "Vol_up"   },
    [IR_AUD_NEXT]   = { "Next",   "Next"     },
    [IR_AUD_VOL_DN] = { "Vol-",   "Vol_dn"   },
    [IR_AUD_PREV]   = { "Prev",   "Prev"     },
    [IR_AUD_STOP]   = { "Stop",   "Stop"     },
};

/* --- Projector 3×2 Grid — portrait 2-col order: Power/Mute, Src/Vol+, OK/Vol- --- */
static const ir_grid_button_t s_prj_buttons[IR_PRJ_BTN_COUNT] = {
    [IR_PRJ_POWER]  = { "Power",  "Power"    },
    [IR_PRJ_MUTE]   = { "Mute",   "Mute"     },
    [IR_PRJ_SOURCE] = { "Src",    "Source"   },
    [IR_PRJ_VOL_UP] = { "Vol+",   "Vol_up"   },
    [IR_PRJ_OK]     = { "OK",     "OK"       },
    [IR_PRJ_VOL_DN] = { "Vol-",   "Vol_dn"   },
};

/* --- Fan 2×2 Grid --- */
static const ir_grid_button_t s_fan_buttons[IR_FAN_BTN_COUNT] = {
    [IR_FAN_POWER]  = { "Power",  "Power"    },
    [IR_FAN_SPEED]  = { "Speed",  "Speed"    },
    [IR_FAN_OSC]    = { "Osc",    "Oscillate"},
    [IR_FAN_TIMER]  = { "Timer",  "Timer"    },
};

/* --- LED 2×2 Grid --- */
static const ir_grid_button_t s_led_buttons[IR_LED_BTN_COUNT] = {
    [IR_LED_ON]     = { "On",     "On"       },
    [IR_LED_OFF]    = { "Off",    "Off"      },
    [IR_LED_BRIGHT] = { "Brt+",   "Brighter" },
    [IR_LED_DIM]    = { "Brt-",   "Darker"   },
};

static const char *const s_bluray_rewind_alts[] = { "Rewind", NULL };
static const char *const s_bluray_forward_alts[] = { "Fast_Fwd", "Next", NULL };
static const ir_grid_button_t s_bluray_buttons[] = {
    { "Power", "Power", NULL }, { "Eject", "Eject", NULL }, { "Play", "Play", NULL },
    { "Pause", "Pause", NULL }, { "Rew", "Fast_ba", s_bluray_rewind_alts },
    { "Fwd", "Fast_fo", s_bluray_forward_alts }, { "OK", "Ok", NULL },
    { "Subt", "Subtitle", NULL },
};
static const char *const s_source_alts[] = { "Input", NULL };
static const ir_grid_button_t s_monitor_buttons[] = {
    { "Power", "Power", NULL }, { "Src", "Source", s_source_alts },
    { "Menu", "Menu", NULL }, { "Exit", "Exit", NULL },
};
static const ir_grid_button_t s_digital_buttons[] = {
    { "Power", "Power", NULL }, { "Src", "Source", s_source_alts },
    { "Play", "Play", NULL }, { "Stop", "Stop", NULL },
};

/* --- Category layout table --- */
static const ir_category_layout_t s_layouts[IR_CAT_COUNT] = {
    [IR_CAT_TV] = {
        .title          = "TV Remote",
        .short_label    = "TV",
        .irdb_subdir    = "TV",
        .universal_file = "0:/IR/TV/Universal_Power.ir",
        .cols = GRID_COLS, .rows = GRID_ROWS,
        .btn_count = IR_TV_BTN_COUNT,
        .buttons   = s_tv_buttons,
    },
    [IR_CAT_AC] = {
        .title          = "AC Remote",
        .short_label    = "AC",
        .irdb_subdir    = "AC",
        .universal_file = NULL,  /* No Universal_Power.ir for AC yet */
        .cols = GRID_COLS, .rows = GRID_ROWS,
        .btn_count = IR_AC_BTN_COUNT,
        .buttons   = s_ac_buttons,
    },
    [IR_CAT_AUDIO] = {
        .title          = "Audio Remote",
        .short_label    = "AUD",
        .irdb_subdir    = "Audio",
        .universal_file = "0:/IR/Audio/Universal_Power.ir",
        .cols = GRID_COLS, .rows = GRID_ROWS,
        .btn_count = IR_AUD_BTN_COUNT,
        .buttons   = s_aud_buttons,
    },
    [IR_CAT_PROJECTOR] = {
        .title          = "Projector",
        .short_label    = "PRJ",
        .irdb_subdir    = "Projector",
        .universal_file = "0:/IR/Projector/Universal_Projector.ir",
        .cols = GRID_COLS, .rows = 2,
        .btn_count = IR_PRJ_BTN_COUNT,
        .buttons   = s_prj_buttons,
    },
    [IR_CAT_FAN] = {
        .title          = "Fan Remote",
        .short_label    = "FAN",
        .irdb_subdir    = "Fan",
        .universal_file = "0:/IR/Fan/Universal_Fan.ir",
        .cols = GRID2_COLS, .rows = GRID2_ROWS,
        .btn_count = IR_FAN_BTN_COUNT,
        .buttons   = s_fan_buttons,
    },
    [IR_CAT_LED] = {
        .title          = "LED Remote",
        .short_label    = "LED",
        .irdb_subdir    = "LED",
        .universal_file = NULL,
        .cols = GRID2_COLS, .rows = GRID2_ROWS,
        .btn_count = IR_LED_BTN_COUNT,
        .buttons   = s_led_buttons,
    },
    [IR_CAT_BLURAY] = {
        .title          = "Blu-ray/DVD",
        .short_label    = "DVD",
        .irdb_subdir    = "Bluray",
        .universal_file = "0:/IR/Bluray/Universal_Bluray.ir",
        .cols = GRID_COLS, .rows = GRID_ROWS,
        .btn_count = sizeof(s_bluray_buttons) / sizeof(s_bluray_buttons[0]),
        .buttons   = s_bluray_buttons,
    },
    [IR_CAT_MONITOR] = {
        .title          = "Monitor",
        .short_label    = "MON",
        .irdb_subdir    = "Monitor",
        .universal_file = "0:/IR/Monitor/Universal_Momentum.ir",
        .cols = GRID2_COLS, .rows = GRID2_ROWS,
        .btn_count = sizeof(s_monitor_buttons) / sizeof(s_monitor_buttons[0]),
        .buttons   = s_monitor_buttons,
    },
    [IR_CAT_DIGITAL_SIGN] = {
        .title          = "Digital Sign",
        .short_label    = "SIG",
        .irdb_subdir    = "DigitalSign",
        .universal_file = "0:/IR/DigitalSign/Universal_Digital_Sign.ir",
        .cols = GRID2_COLS, .rows = GRID2_ROWS,
        .btn_count = sizeof(s_digital_buttons) / sizeof(s_digital_buttons[0]),
        .buttons   = s_digital_buttons,
    },
};

/*************************** S T A T I C  V A R S *****************************/

/** Loaded commands from the selected .ir file */
static ir_universal_cmd_t s_qr_commands[IR_UNIVERSAL_MAX_CMDS];
static uint16_t s_qr_cmd_count;

/** Mapping: grid button index → s_qr_commands[] index.  -1 = not mapped. */
static int8_t s_btn_to_cmd[IR_GRID_MAX_BUTTONS];

/** Current device file path */
static char s_qr_device_path[QR_PATH_MAX];

/** IRMP TX data (reuse structure for transmission) */

/** Raw TX buffer and signal storage */
static flipper_ir_signal_t s_qr_raw_sig;

/********************* P R O T O T Y P E S ***********************************/

static bool load_last_used(ir_category_t cat, char *path, uint16_t path_len);
static void save_last_used(ir_category_t cat, const char *path);
static bool load_device(const char *filepath);
static void draw_grid(const ir_category_layout_t *layout, uint8_t sel,
                      const char *device_name, bool transmitting);
static void qr_transmit(uint8_t btn_idx);
static void qr_transmit_raw(const ir_universal_cmd_t *cmd);
static bool browse_for_device(ir_category_t cat, char *out_path, uint16_t path_len);

/*============================================================================*/
/*
 * Load last-used device path for a category from SD card.
 * File format: one line per category (index = line number).
 */
/*============================================================================*/
static bool load_last_used(ir_category_t cat, char *path, uint16_t path_len)
{
    FIL file;
    if (path_len == 0 || f_open(&file, IR_LAST_USED_FILE, FA_READ) != FR_OK)
        return false;
    for (uint8_t line = 0; line <= (uint8_t)cat; line++) {
        if (!f_gets(path, path_len, &file)) {
            f_close(&file);
            return false;
        }
    }
    f_close(&file);
    size_t length = strlen(path);
    while (length > 0 && (path[length - 1U] == '\r' || path[length - 1U] == '\n'))
        path[--length] = '\0';
    return length > 0;
}

/*============================================================================*/
/*
 * Save last-used device path for a category.
 * Reads existing file, updates the line for this category, writes back.
 */
/*============================================================================*/
static void save_last_used(ir_category_t cat, const char *path)
{
    char lines[IR_CAT_COUNT][QR_PATH_MAX];
    uint8_t i;

    /* Initialize with empty strings */
    for (i = 0; i < IR_CAT_COUNT; i++)
        lines[i][0] = '\0';

    /* Try to read existing file */
    {
        FIL file;
        if (f_open(&file, IR_LAST_USED_FILE, FA_READ) == FR_OK)
        {
            for (i = 0; i < IR_CAT_COUNT; i++)
            {
                if (!f_gets(lines[i], QR_PATH_MAX, &file)) break;
                size_t length = strlen(lines[i]);
                while (length > 0 &&
                       (lines[i][length - 1U] == '\r' || lines[i][length - 1U] == '\n'))
                    lines[i][--length] = '\0';
            }
            f_close(&file);
        }
    }

    /* Update the target category */
    strncpy(lines[(uint8_t)cat], path, QR_PATH_MAX - 1);
    lines[(uint8_t)cat][QR_PATH_MAX - 1] = '\0';

    /* Write back */
    {
        FIL file;
        f_mkdir("0:/System");
        if (f_open(&file, IR_LAST_USED_FILE, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
        {
            for (i = 0; i < IR_CAT_COUNT; i++)
            {
                if (f_puts(lines[i], &file) < 0 || f_puts("\n", &file) < 0) break;
            }
            f_close(&file);
        }
    }
}

/*============================================================================*/
/*
 * Load a Flipper signals or library .ir file into s_qr_commands[] through
 * the loader shared with Universal Remote.
 */
/*============================================================================*/
static bool load_device(const char *filepath)
{
    memset(s_qr_commands, 0, sizeof(s_qr_commands));
    s_qr_cmd_count = flipper_ir_load_commands(
        filepath, s_qr_commands, IR_UNIVERSAL_MAX_CMDS);
    return s_qr_cmd_count > 0;
}

bool ir_quick_remote_cli_list(const char *path)
{
    flipper_file_t ff;
    ir_universal_cmd_t command;
    char names[IR_UNIVERSAL_MAX_CMDS][IR_CMD_NAME_MAX_LEN];
    uint16_t count = 0;

    if (path == NULL || !flipper_ir_open(&ff, path))
        return false;
    printf("Valid signals:\r\n");
    while (count < IR_UNIVERSAL_MAX_CMDS)
    {
        if (!ir_cmd_parse(&flipper_ir_reader, &ff, &command))
        {
            if (ff.eof)
                break;
            continue;
        }
        bool duplicate = false;
        for (uint16_t i = 0; i < count; i++)
            duplicate |= strcmp(names[i], command.name) == 0;
        if (duplicate)
            continue;
        strncpy(names[count], command.name, IR_CMD_NAME_MAX_LEN - 1);
        names[count][IR_CMD_NAME_MAX_LEN - 1] = '\0';
        count++;
        printf("\t%s\r\n", command.name);
    }
    ff_close(&ff);
    return count > 0;
}

/*============================================================================*/
/*
 * Map grid button slots to loaded commands.
 * Phase H: thin wrapper around ir_map_buttons() from ir_button_map.c.
 * Replaces the former try_map_name() + ci_substr() inline logic.
 */
/*============================================================================*/
static void map_buttons_to_commands(const ir_category_layout_t *layout)
{
    ir_button_spec_t   specs[IR_GRID_MAX_BUTTONS];
    const char        *cmd_names[IR_UNIVERSAL_MAX_CMDS];
    uint8_t  b;
    uint16_t i;

    for (b = 0; b < layout->btn_count && b < IR_GRID_MAX_BUTTONS; b++)
    {
        specs[b].cmd_name = layout->buttons[b].cmd_name;
        specs[b].cmd_alts = layout->buttons[b].cmd_alts;
    }
    for (i = 0; i < s_qr_cmd_count; i++)
        cmd_names[i] = s_qr_commands[i].name;

    ir_map_buttons(specs, layout->btn_count,
                   cmd_names, s_qr_cmd_count,
                   s_btn_to_cmd, IR_GRID_MAX_BUTTONS);
}

/*============================================================================*/
/*
 * Return the number of grid columns to use given the current display orientation.
 * In portrait mode (display width < height) we always use 2 columns so that
 * button labels have enough horizontal room.  In landscape the layout's own
 * column count is used.
 */
/*============================================================================*/
static uint8_t effective_cols(const ir_category_layout_t *layout)
{
    if (u8g2_GetDisplayWidth(&m1_u8g2) < u8g2_GetDisplayHeight(&m1_u8g2))
        return 2;
    return layout->cols;
}


static void draw_grid_bottom_bar(u8g2_uint_t disp_w, u8g2_uint_t disp_h)
{
    const u8g2_uint_t gap = 2;
    const u8g2_uint_t button_w = (disp_w - gap) / 2u;
    const u8g2_uint_t button_y = disp_h - GRID_BOTTOM_BAR_H;

    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
    for (uint8_t i = 0; i < 2; i++)
    {
        const char *text = i == 0 ? "Send" : "Hold";
        u8g2_uint_t x = i * (button_w + gap);
        u8g2_uint_t text_w = u8g2_GetStrWidth(&m1_u8g2, text);
        u8g2_uint_t content_w = 8u + 2u + text_w;
        u8g2_uint_t content_x = x + (content_w < button_w ? (button_w - content_w) / 2u : 1u);

        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_DrawRBox(&m1_u8g2, x, button_y, button_w, GRID_BOTTOM_BAR_H, 2);
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
        u8g2_DrawXBMP(&m1_u8g2, content_x, button_y + 2, 8, 8, ok_circle_8x8);
        u8g2_DrawStr(&m1_u8g2, content_x + 10, button_y + 9, text);
    }
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
}

static void draw_grid_single_button(u8g2_uint_t disp_w, u8g2_uint_t disp_h,
                                    const uint8_t *icon, const char *text)
{
    const u8g2_uint_t button_w = disp_w < 42u ? disp_w : 42u;
    const u8g2_uint_t button_x = (disp_w - button_w) / 2u;
    const u8g2_uint_t button_y = disp_h - GRID_BOTTOM_BAR_H;
    const u8g2_uint_t text_w = u8g2_GetStrWidth(&m1_u8g2, text);
    const u8g2_uint_t content_w = 8u + 2u + text_w;
    const u8g2_uint_t content_x = button_x +
        (content_w < button_w ? (button_w - content_w) / 2u : 1u);

    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_DrawRBox(&m1_u8g2, button_x, button_y, button_w, GRID_BOTTOM_BAR_H, 2);
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
    u8g2_DrawXBMP(&m1_u8g2, content_x, button_y + 2, 8, 8, icon);
    u8g2_DrawStr(&m1_u8g2, content_x + 10, button_y + 9, text);
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
}

/*============================================================================*/
/*
 * Draw the visual button grid with a left sidebar showing the category label.
 *
 * The sidebar occupies a GRID_SIDEBAR_W-pixel column on the left.  The
 * category short_label (2–3 chars) is stacked vertically inside it so the
 * user always knows which category they are in — matching the Hapax remote
 * style.  The button grid uses the full remaining width × height, giving
 * substantially taller cells than the old title-bar design.
 */
/*============================================================================*/
static void draw_grid(const ir_category_layout_t *layout, uint8_t sel,
                      const char *device_name, bool transmitting)
{
    u8g2_uint_t disp_w    = u8g2_GetDisplayWidth(&m1_u8g2);
    uint8_t     disp_h    = (uint8_t)u8g2_GetDisplayHeight(&m1_u8g2);
    uint8_t     eff_cols  = effective_cols(layout);
    uint8_t     eff_rows  = (layout->btn_count + eff_cols - 1) / eff_cols;
    uint8_t     grid_h    = (uint8_t)(disp_h - GRID_BOTTOM_BAR_H);
    uint8_t     grid_w    = (uint8_t)(disp_w - GRID_SIDEBAR_W);
    uint8_t     cell_w    = (uint8_t)(grid_w / eff_cols);
    uint8_t     cell_h    = (uint8_t)(grid_h / eff_rows);

    (void)device_name;

    m1_u8g2_firstpage();

    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

    /* ── Left sidebar: category label stacked one char per row ── */
    {
        u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
        const char *lbl     = layout->short_label;
        uint8_t     llen    = (uint8_t)strlen(lbl);
        uint8_t     char_h  = 8;  /* inter-row pitch for NokiaSmallPlain */
        uint8_t     total_h = (uint8_t)(llen * char_h);
        uint8_t     start_y = (uint8_t)((grid_h - total_h) / 2u + (char_h - 1u));

        for (uint8_t ci = 0; ci < llen; ci++)
        {
            char        ch[2]  = { lbl[ci], '\0' };
            u8g2_uint_t cw     = u8g2_GetStrWidth(&m1_u8g2, ch);
            u8g2_uint_t cx     = (u8g2_uint_t)((GRID_SIDEBAR_W - cw) / 2u);
            u8g2_DrawStr(&m1_u8g2, cx,
                         (u8g2_uint_t)(start_y + ci * char_h), ch);
        }

        /* Vertical separator between sidebar and button grid */
        u8g2_DrawVLine(&m1_u8g2, GRID_SIDEBAR_W - 1, 0, (u8g2_uint_t)grid_h);
    }

    /* ── Button grid ── */
    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);

    for (uint8_t b = 0; b < layout->btn_count; b++)
    {
        uint8_t col = b % eff_cols;
        uint8_t row = b / eff_cols;
        uint8_t x   = (uint8_t)(GRID_SIDEBAR_W + col * cell_w);
        uint8_t y   = row * cell_h;

        bool is_selected     = (b == sel);
        bool is_mapped       = (s_btn_to_cmd[b] >= 0);
        bool is_transmitting = transmitting && is_selected;

        /* Button rect with 1 px gap on every side for a discrete-button look */
        u8g2_uint_t bx = (u8g2_uint_t)(x + 1);
        u8g2_uint_t by = (u8g2_uint_t)(y + 1);
        u8g2_uint_t bw = (u8g2_uint_t)(cell_w > 2u ? cell_w - 2u : cell_w);
        u8g2_uint_t bh = (u8g2_uint_t)(cell_h > 2u ? cell_h - 2u : cell_h);
        uint8_t     r  = (bw < 6u || bh < 6u) ? 0u : 2u; /* corner radius */

        if (is_selected)
        {
            /* Filled rounded box — inverted for clear selection */
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
            u8g2_DrawRBox(&m1_u8g2, bx, by, bw, bh, r);
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
        }
        else if (is_mapped)
        {
            /* Rounded frame for mapped (available) buttons */
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
            u8g2_DrawRFrame(&m1_u8g2, bx, by, bw, bh, r);
        }
        else
        {
            /* Square frame for unmapped slots — visually distinct from rounded */
            u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
            u8g2_DrawFrame(&m1_u8g2, bx, by, bw, bh);
        }

        /* Label — horizontally and vertically centred in the cell.
         * NokiaSmallPlain ascent ≈ 7 px; formula: baseline = y + cell_h/2 + 3.
         * If tw >= cell_w, left-align to avoid unsigned-wrap in centering math. */
        const char *label = layout->buttons[b].label;
        if (is_transmitting)
            label = ">>>";
        u8g2_uint_t tw = u8g2_GetStrWidth(&m1_u8g2, label);
        u8g2_uint_t tx;
        if (tw >= (u8g2_uint_t)cell_w)
            tx = (u8g2_uint_t)(x + 1u);  /* left-align when label fills the cell */
        else
            tx = (u8g2_uint_t)(x + (cell_w - tw) / 2u);
        u8g2_uint_t ty = (u8g2_uint_t)(y + cell_h / 2u + 3u);
        u8g2_DrawStr(&m1_u8g2, tx, ty, label);

        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    }

    draw_grid_bottom_bar(disp_w, disp_h);

    m1_u8g2_nextpage();
}

/*============================================================================*/
/*
 * Transmit a parsed IR command from the quick-remote buffer.
 */
/*============================================================================*/
static void qr_transmit(uint8_t btn_idx)
{
    int8_t cmd_idx = s_btn_to_cmd[btn_idx];
    if (cmd_idx < 0 || cmd_idx >= (int8_t)s_qr_cmd_count)
        return;

    const ir_universal_cmd_t *cmd = &s_qr_commands[cmd_idx];
    if (!cmd->valid)
        return;

    if (cmd->is_raw)
    {
        qr_transmit_raw(cmd);
        return;
    }

    m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
    const IRMP_DATA data = {
        .protocol = cmd->protocol,
        .address = cmd->address,
        .command = cmd->command,
        .flags = cmd->flags,
    };
    if (infrared_parsed_start(&data))
        m1_buzzer_notification();
}

/*============================================================================*/
/*
 * Transmit a raw IR command (re-reads file for timing data).
 */
/*============================================================================*/
static void qr_transmit_raw(const ir_universal_cmd_t *cmd)
{
    flipper_file_t ff;
    bool found = false;

    if (!flipper_ir_open(&ff, s_qr_device_path))
        return;

    found = flipper_ir_find_raw(&ff, cmd->name, &s_qr_raw_sig);
    ff_close(&ff);

    if (!found)
        return;

    m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
    if (infrared_raw_start(&s_qr_raw_sig))
        m1_buzzer_notification();
}

/*============================================================================*/
/*
 * Browse IRDB for a device file (simplified directory browser).
 * Returns true if user selected a file, with path in out_path.
 */
/*============================================================================*/
static bool browse_for_device(ir_category_t cat, char *out_path, uint16_t path_len)
{
    char start_dir[QR_PATH_MAX];
    int length = snprintf(start_dir, sizeof(start_dir), "%s/%s",
                          IR_UNIVERSAL_IRDB_ROOT, s_layouts[cat].irdb_subdir);
    if (length <= 0 || length >= (int)sizeof(start_dir)) return false;
    return ir_universal_pick_file(start_dir, 2, out_path, path_len);
}

/*============================================================================*/
/*
 * Extract just the filename (without path and extension) from a path.
 */
/*============================================================================*/
static void extract_device_name(const char *path, char *name, uint16_t name_len)
{
    const char *fname = path;
    const char *p = path;

    while (*p)
    {
        if (*p == '/')
            fname = p + 1;
        p++;
    }

    strncpy(name, fname, name_len - 1);
    name[name_len - 1] = '\0';

    /* Strip .ir extension */
    size_t len = strlen(name);
    if (len >= 3 && strcmp(&name[len - 3], ".ir") == 0)
        name[len - 3] = '\0';
}

/*============================================================================*/
/* Long-press OK popup menu for quick-remote secondary actions.               */
/* Returns IR_GRID_ACT_NONE, IR_GRID_ACT_SCAN, or IR_GRID_ACT_CHANGE.        */
/*============================================================================*/
#define IR_GRID_ACT_NONE   0
#define IR_GRID_ACT_SCAN   1
#define IR_GRID_ACT_CHANGE 2

static uint8_t ir_grid_action_menu(const ir_category_layout_t *layout)
{
    const char *menu_items[2];
    uint8_t menu_actions[2];
    uint8_t count = 0;
    if (layout->universal_file != NULL)
    {
        menu_items[count] = "Power Scan";
        menu_actions[count++] = IR_GRID_ACT_SCAN;
    }
    menu_items[count] = "Change Device";
    menu_actions[count++] = IR_GRID_ACT_CHANGE;
    uint8_t selected = ir_universal_menu_pick("Options", menu_items, count, 0);
    return selected == UINT8_MAX ? IR_GRID_ACT_NONE : menu_actions[selected];
}

/*============================================================================*/
/*
 * Main quick-remote entry point.
 * Blocking function — returns when user presses BACK.
 */
/*============================================================================*/
void ir_quick_remote(ir_category_t category)
{
    S_M1_Buttons_Status btn;
    S_M1_Main_Q_t q_item;
    BaseType_t ret;
    uint8_t sel = 0;
    bool device_loaded = false;
    char device_name[32];
    bool transmitting = false;
    const ir_category_layout_t *layout;

    if ((uint8_t)category >= IR_CAT_COUNT)
        return;

    /* Portrait orientation: IR blaster faces forward regardless of southpaw. */
    uint8_t saved_orient = m1_screen_orientation;
    settings_apply_orientation(M1_ORIENT_REMOTE);

    layout = &s_layouts[category];
    device_name[0] = '\0';

    /* Try loading last-used device */
    if (load_last_used(category, s_qr_device_path, QR_PATH_MAX))
    {
        /* Verify the file still exists */
        FILINFO fno;
        if (f_stat(s_qr_device_path, &fno) == FR_OK)
        {
            if (load_device(s_qr_device_path))
            {
                map_buttons_to_commands(layout);
                extract_device_name(s_qr_device_path, device_name, sizeof(device_name));
                device_loaded = true;
            }
        }
    }

    /* If no last-used device, prompt to browse */
    if (!device_loaded)
    {
        char selected_path[QR_PATH_MAX];
        if (browse_for_device(category, selected_path, QR_PATH_MAX))
        {
            strncpy(s_qr_device_path, selected_path, QR_PATH_MAX - 1);
            s_qr_device_path[QR_PATH_MAX - 1] = '\0';
            if (load_device(s_qr_device_path))
            {
                map_buttons_to_commands(layout);
                extract_device_name(s_qr_device_path, device_name, sizeof(device_name));
                save_last_used(category, s_qr_device_path);
                device_loaded = true;
            }
        }
    }

    if (!device_loaded)
    {
        settings_apply_orientation(saved_orient);
        return;  /* User cancelled browse */
    }

    /* Portrait orientation active (M1_ORIENT_REMOTE) — grid uses 2 columns. */

    /* Effective column count and row count for current orientation */
    uint8_t eff_cols = effective_cols(layout);
    uint8_t eff_rows = (layout->btn_count + eff_cols - 1) / eff_cols;

    /* Draw initial grid */
    draw_grid(layout, sel, device_name, false);

    /* Main event loop */
    while (1)
    {
        ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
        if (ret != pdTRUE)
            continue;

        if (q_item.q_evt_type == Q_EVENT_KEYPAD)
        {
            xQueueReceive(button_events_q_hdl, &btn, 0);

            if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
            {
                xQueueReset(main_q_hdl);
                settings_apply_orientation(saved_orient);
                return;
            }
            else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
            {
                if (sel >= eff_cols)
                    sel -= eff_cols;
                else
                {
                    /* Wrap to last row */
                    uint8_t last_row_start = (eff_rows - 1) * eff_cols;
                    uint8_t target = last_row_start + (sel % eff_cols);
                    if (target >= layout->btn_count)
                        target = layout->btn_count - 1;
                    sel = target;
                }
            }
            else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
            {
                if (sel + eff_cols < layout->btn_count)
                    sel += eff_cols;
                else
                {
                    /* Wrap to first row */
                    sel = sel % eff_cols;
                }
            }
            else if (btn.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
            {
                /* Navigate to previous column within the current row */
                uint8_t cur_col = sel % eff_cols;
                if (cur_col > 0)
                    sel -= 1;
                else
                    sel += (eff_cols - 1);  /* wrap to last column, same row */
                if (sel >= layout->btn_count)
                    sel = layout->btn_count - 1;
            }
            else if (btn.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
            {
                /* Navigate to next column within the current row */
                uint8_t cur_col = sel % eff_cols;
                uint8_t next    = sel + 1;
                if (cur_col < eff_cols - 1 && next < layout->btn_count)
                    sel = next;
                else
                    sel -= cur_col;  /* wrap to first column, same row */
            }
            else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
            {
                if (s_btn_to_cmd[sel] >= 0)
                {
                    transmitting = true;
                    draw_grid(layout, sel, device_name, true);
                    qr_transmit(sel);
                    transmitting = false;
                }
            }
            else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_LCLICK)
            {
                /* Long-press OK → popup menu for secondary actions.
                 * Replaces the old long-press LEFT/RIGHT handlers that
                 * required awkward orientation switches. */
                uint8_t action = ir_grid_action_menu(layout);
                if (action == IR_GRID_ACT_SCAN)
                {
                    ir_brute_force_scan(category);
                }
                else if (action == IR_GRID_ACT_CHANGE)
                {
                    char selected_path[QR_PATH_MAX];
                    if (browse_for_device(category, selected_path, QR_PATH_MAX))
                    {
                        strncpy(s_qr_device_path, selected_path, QR_PATH_MAX - 1);
                        s_qr_device_path[QR_PATH_MAX - 1] = '\0';
                        if (load_device(s_qr_device_path))
                        {
                            map_buttons_to_commands(layout);
                            extract_device_name(s_qr_device_path, device_name, sizeof(device_name));
                            save_last_used(category, s_qr_device_path);
                            device_loaded = true;
                        }
                    }
                    eff_cols = effective_cols(layout);
                    eff_rows = (layout->btn_count + eff_cols - 1) / eff_cols;
                }
            }

            draw_grid(layout, sel, device_name, transmitting);
        }
        else if (q_item.q_evt_type == Q_EVENT_IRRED_TX)
        {
            /* IR TX completed */
            infrared_encode_sys_deinit();
            m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
            transmitting = false;
            draw_grid(layout, sel, device_name, false);
        }
    }
}

/*============================================================================*/
/*
 * Brute-force power scan: iterate through Universal_Power.ir,
 * transmitting each code.  User presses OK when device responds,
 * or BACK to cancel.
 */
/*============================================================================*/
void ir_brute_force_scan(ir_category_t category)
{
    S_M1_Buttons_Status btn;
    S_M1_Main_Q_t q_item;
    BaseType_t ret;
    const ir_category_layout_t *layout;
    uint16_t i;
    char info[40];

    if ((uint8_t)category >= IR_CAT_COUNT)
        return;

    layout = &s_layouts[category];
    if (layout->universal_file == NULL)
        return;

    /* Load the universal file */
    if (!load_device(layout->universal_file))
    {
        m1_u8g2_firstpage();
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        u8g2_DrawStr(&m1_u8g2, 10, 30, "No universal file");
        u8g2_DrawStr(&m1_u8g2, 10, 45, "Press any key");
        m1_u8g2_nextpage();

        ir_wait_key(-1);
        return;
    }

    /* Iterate through all commands */
    for (i = 0; i < s_qr_cmd_count; i++)
    {
        if (!s_qr_commands[i].valid)
            continue;

        /* Skip raw commands — they cannot be transmitted via the brute-force path */
        if (s_qr_commands[i].is_raw)
            continue;

        /* Draw scan progress screen */
        m1_u8g2_firstpage();
        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        u8g2_DrawStr(&m1_u8g2, 2, 9, "Power Scan");
        {
            u8g2_uint_t dw = u8g2_GetDisplayWidth(&m1_u8g2);
            u8g2_DrawHLine(&m1_u8g2, 0, 11, dw);

            u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

            snprintf(info, sizeof(info), "Trying: %s", s_qr_commands[i].name);
            u8g2_DrawStr(&m1_u8g2, 4, 24, info);

            snprintf(info, sizeof(info), "%u / %u", (unsigned)(i + 1), (unsigned)s_qr_cmd_count);
            u8g2_DrawStr(&m1_u8g2, 4, 36, info);

            /* Progress bar — width fitted to display */
            {
                u8g2_uint_t bar_total = dw - 8;  /* 4 px margin each side */
                uint8_t bar_w = (uint8_t)((uint32_t)bar_total * (i + 1) / s_qr_cmd_count);
                u8g2_DrawRFrame(&m1_u8g2, 4, 40, bar_total, 8, 2);
                if (bar_w > 2)
                    u8g2_DrawRBox(&m1_u8g2, 5, 41, bar_w - 2, 6,
                                  bar_w > 4 ? 1 : 0);
            }

            draw_grid_single_button(dw, u8g2_GetDisplayHeight(&m1_u8g2),
                                    ok_circle_8x8, "Found");
        }

        m1_u8g2_nextpage();

        /* Transmit — raw commands are already skipped above */
        {
            const ir_universal_cmd_t *cmd = &s_qr_commands[i];
            const IRMP_DATA data = {
                .protocol = cmd->protocol,
                .address = cmd->address,
                .command = cmd->command,
                .flags = cmd->flags,
            };
            infrared_parsed_start(&data);
        }

        /* Wait for TX complete or user input */
        {
            uint32_t deadline = HAL_GetTick() + 2000;
            bool tx_done = false;
            bool stopped = false;

            while (!tx_done && !stopped)
            {
                uint32_t now = HAL_GetTick();
                uint32_t remaining = (now < deadline) ? (deadline - now) : 0;
                if (remaining == 0) break;

                ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(remaining));
                if (ret != pdTRUE) break;

                if (q_item.q_evt_type == Q_EVENT_IRRED_TX)
                {
                    tx_done = true;
                }
                else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
                {
                    xQueueReceive(button_events_q_hdl, &btn, 0);
                    if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
                    {
                        /* User found the working code! */
                        infrared_encode_sys_deinit();
                        m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

                        /* Show success screen */
                        m1_u8g2_firstpage();
                        u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
                        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
                        u8g2_DrawStr(&m1_u8g2, 10, 20, "Found!");
                        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
                        snprintf(info, sizeof(info), "Code: %s", s_qr_commands[i].name);
                        u8g2_DrawStr(&m1_u8g2, 10, 35, info);
                        u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
                        u8g2_DrawStr(&m1_u8g2, 10, 50, "Press any key");
                        m1_u8g2_nextpage();

                        ir_wait_key(-1);
                        return;
                    }
                    else if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
                    {
                        stopped = true;
                    }
                }
            }

            infrared_encode_sys_deinit();

            if (stopped)
            {
                m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
                xQueueReset(main_q_hdl);
                return;
            }

            /* Brief delay between codes */
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }

    /* Scan complete without user stopping */
    m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 10, 20, "Scan Complete");
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    snprintf(info, sizeof(info), "Tried %u codes", (unsigned)s_qr_cmd_count);
    u8g2_DrawStr(&m1_u8g2, 10, 35, info);
    u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 10, 50, "Press any key");
    m1_u8g2_nextpage();

    ir_wait_key(-1);
    xQueueReset(main_q_hdl);
}
