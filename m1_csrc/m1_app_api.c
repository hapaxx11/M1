/* See COPYING.txt for license details. */

/*
*
*  m1_app_api.c
*
*  Firmware API symbol table for M1 external apps (.m1app)
*
*  This module builds a sorted hash table of firmware function pointers
*  that external apps can call. At init time, hashes are computed from
*  symbol name strings, the table is sorted, and a binary search is
*  used at load time to resolve external references.
*
* M1 Project
*
*/

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include "stm32h5xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "m1_elf_loader.h"
#include "m1_app_api.h"
#include "m1_app_manager.h"
#include "m1_games.h"
#include "m1_log_debug.h"
#include "u8g2.h"
#include "ff.h"
#include "m1_app_dir.h"
#include "m1_buzzer.h"
#include "m1_gpio.h"
#include "m1_lp5814.h"
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_file_util.h"
#include "m1_crypto.h"
#include "m1_rng.h"
#include "m1_i2c.h"
#include "m1_rf_spi.h"
#include "m1_lib.h"
#include "m1_virtual_kb.h"
#include "m1_power_ctl.h"
#include "m1_sdcard.h"
#include "m1_infrared.h"
#include "flipper_file.h"
#include "flipper_ir.h"
#include "flipper_nfc.h"
#include "flipper_rfid.h"
#include "flipper_subghz.h"
#include "m1_wifi.h"
#include "m1_field_detect.h"
#include "m1_usb_cdc_msc.h"
#include "m1_badusb.h"
#include "m1_uart_app.h"
#include "m1_scene.h"
#include "m1_storage.h"

/*************************** D E F I N E S ************************************/

#define TAG "API"

/* Maximum number of exported API symbols */
#define API_MAX_SYMBOLS  128

/********************* T Y P E S *********************************************/

/* Entry used during initialization (name string + function pointer) */
typedef struct {
    const char *name;
    void       *address;
} api_name_entry_t;

/***************************** V A R I A B L E S ******************************/

/* The final sorted hash table used at runtime */
static m1_api_sym_t s_api_table[API_MAX_SYMBOLS];
static uint16_t s_api_count = 0;
static bool s_api_initialized = false;

static m1_api_interface_t s_api_interface = {
    .table = s_api_table,
    .count = 0,
    .api_version = M1_APP_API_VERSION
};

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

static void api_sort_table(void);

/*************** W R A P P E R   F U N C T I O N S ***************************/

/*
 * Wrapper for m1_u8g2_nextpage — apps call this as "m1app_display_flush"
 * to push their framebuffer to the display.
 */
static uint8_t m1app_display_flush(void)
{
    return m1_u8g2_nextpage();
}

/*
 * Wrapper for m1_u8g2_firstpage
 */
static void m1app_display_begin(void)
{
    m1_u8g2_firstpage();
}

/*
 * Wrapper to give apps access to the u8g2 handle
 */
static u8g2_t *m1app_get_u8g2(void)
{
    return &m1_u8g2;
}

static uint32_t m1app_file_size(FIL *file)
{
    return f_size(file);
}

/*
 * Wrapper for pvPortMalloc — apps call "m1app_malloc"
 */
static void *m1app_malloc(size_t size)
{
    return pvPortMalloc(size);
}

/*
 * Wrapper for vPortFree — apps call "m1app_free"
 */
static void m1app_free(void *ptr)
{
    vPortFree(ptr);
}

/*
 * Wrapper for vTaskDelay in ms
 */
static void m1app_delay(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms));
}

/*
 * Wrapper for HAL_GetTick
 */
static uint32_t m1app_get_tick(void)
{
    return HAL_GetTick();
}

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/


/*============================================================================*/
/*
 * @brief  Initialize the API table: compute hashes and sort
 */
/*============================================================================*/
void m1_app_api_init(void)
{
    uint16_t i;

    if (s_api_initialized)
        return;

    /*
     * Define all exported symbols. The string name is what the app's
     * compiler will emit as an external reference. The address is the
     * actual function pointer in firmware.
     */
    static const api_name_entry_t entries[] = {

        /* ===== Display — u8g2 drawing functions ===== */
        { "u8g2_DrawStr",      (void *)u8g2_DrawStr },
        { "u8g2_DrawBox",      (void *)u8g2_DrawBox },
        { "u8g2_DrawFrame",    (void *)u8g2_DrawFrame },
        { "u8g2_DrawPixel",    (void *)u8g2_DrawPixel },
        { "u8g2_DrawLine",     (void *)u8g2_DrawLine },
        { "u8g2_DrawCircle",   (void *)u8g2_DrawCircle },
        { "u8g2_DrawDisc",     (void *)u8g2_DrawDisc },
        { "u8g2_DrawHLine",    (void *)u8g2_DrawHLine },
        { "u8g2_DrawVLine",    (void *)u8g2_DrawVLine },
        { "u8g2_DrawRBox",     (void *)u8g2_DrawRBox },
        { "u8g2_DrawRFrame",   (void *)u8g2_DrawRFrame },
        { "u8g2_DrawXBM",      (void *)u8g2_DrawXBM },
        { "u8g2_SetDrawColor", (void *)u8g2_SetDrawColor },
        { "u8g2_SetFont",      (void *)u8g2_SetFont },
        { "u8g2_GetStrWidth",  (void *)u8g2_GetStrWidth },

        /* ===== Display — M1 wrappers ===== */
        { "m1app_display_begin",  (void *)m1app_display_begin },
        { "m1app_display_flush",  (void *)m1app_display_flush },
        { "m1app_get_u8g2",       (void *)m1app_get_u8g2 },

        /* ===== Display — M1 UI helpers ===== */
        { "m1_message_box",       (void *)m1_message_box },
        { "m1_draw_bottom_bar",   (void *)m1_draw_bottom_bar },
        { "m1_menu_item_h",       (void *)m1_menu_item_h },
        { "m1_menu_max_visible",  (void *)m1_menu_max_visible },
        { "m1_menu_font",         (void *)m1_menu_font },

        /* ===== Timing and delays ===== */
        { "m1app_delay",       (void *)m1app_delay },
        { "m1app_get_tick",    (void *)m1app_get_tick },
        { "vTaskDelay",        (void *)vTaskDelay },
        { "HAL_GetTick",       (void *)HAL_GetTick },

        /* ===== Real-Time Clock (RTC) ===== */
        { "m1_get_datetime",   (void *)m1_get_datetime },

        /* ===== Memory management ===== */
        { "m1app_malloc",      (void *)m1app_malloc },
        { "m1app_free",        (void *)m1app_free },
        { "pvPortMalloc",      (void *)pvPortMalloc },
        { "vPortFree",         (void *)vPortFree },

        /* ===== Input ===== */
        { "game_poll_button",  (void *)game_poll_button },
        { "m1_poll_button_ex", (void *)m1_poll_button_ex },
        { "game_rand_seed",    (void *)game_rand_seed },
        { "game_rand_range",   (void *)game_rand_range },

        /* ===== Virtual keyboard ===== */
        { "m1_vkb_get_text",     (void *)m1_vkb_get_text },
        { "m1app_set_keyboard_service_callback", (void *)m1app_set_keyboard_service_callback },
        { "m1app_set_cleanup_callback", (void *)m1app_set_cleanup_callback },

        /* ===== Audio / Buzzer ===== */
        { "m1_buzzer_notification",  (void *)m1_buzzer_notification },
        { "m1_buzzer_notification2", (void *)m1_buzzer_notification2 },
        { "m1_buzzer_set",           (void *)m1_buzzer_set },
        { "m1_buzzer_tone_start",    (void *)m1_buzzer_tone_start },
        { "m1_buzzer_tone_stop",     (void *)m1_buzzer_tone_stop },
        { "m1app_file_size",         (void *)m1app_file_size },

        /* ===== LED (RGB notification LED) ===== */
        { "lp5814_led_on_Blue",      (void *)lp5814_led_on_Blue },
        { "lp5814_all_off_RGB",      (void *)lp5814_all_off_RGB },

        /* ===== Header UART ===== */
        { "m1_uart_app_init",      (void *)m1_uart_app_init },
        { "m1_uart_app_deinit",    (void *)m1_uart_app_deinit },
        { "m1_uart_app_read",      (void *)m1_uart_app_read },
        { "m1_uart_app_write",     (void *)m1_uart_app_write },

        /* ===== FDCAN ===== */
        { "hfdcan1",                    (void *)&hfdcan1 },
        { "HAL_FDCAN_Start",            (void *)HAL_FDCAN_Start },
        { "HAL_FDCAN_Stop",             (void *)HAL_FDCAN_Stop },
        { "HAL_FDCAN_DeInit",           (void *)HAL_FDCAN_DeInit },
        { "HAL_FDCAN_Init",             (void *)HAL_FDCAN_Init },
        { "HAL_FDCAN_ConfigGlobalFilter",(void *)HAL_FDCAN_ConfigGlobalFilter },
        { "HAL_FDCAN_GetRxMessage",     (void *)HAL_FDCAN_GetRxMessage },
        { "HAL_FDCAN_AddMessageToTxFifoQ",(void *)HAL_FDCAN_AddMessageToTxFifoQ },


        /* ===== FatFS — file operations ===== */
        { "f_open",     (void *)f_open },
        { "f_close",    (void *)f_close },
        { "f_read",     (void *)f_read },
        { "f_write",    (void *)f_write },
        { "f_lseek",    (void *)f_lseek },

        /* ===== FatFS — directory operations ===== */
        { "f_mkdir",    (void *)f_mkdir },
        { "m1app_dir_read", (void *)m1app_dir_read },

        /* ===== File utilities ===== */
        { "fu_get_filename",             (void *)fu_get_filename },
        { "fs_file_exists",              (void *)fs_file_exists },
        { "fs_directory_ensure",         (void *)fs_directory_ensure },

        /* ===== Flipper file format parser ===== */
        { "ff_open",              (void *)ff_open },
        { "ff_close",             (void *)ff_close },
        { "ff_read_line",         (void *)ff_read_line },
        { "ff_parse_kv",          (void *)ff_parse_kv },
        { "ff_get_key",           (void *)ff_get_key },
        { "ff_get_value",         (void *)ff_get_value },
        { "ff_validate_header",   (void *)ff_validate_header },

        /* ===== Crypto ===== */
        { "m1_crypto_random_bytes", (void *)m1_crypto_random_bytes },

        /* ===== u8g2 font data used by bundled apps ===== */
        { "u8g2_font_4x6_tr",              (void *)u8g2_font_4x6_tr },
        { "u8g2_font_5x8_tr",              (void *)u8g2_font_5x8_tr },
        { "u8g2_font_6x10_tr",             (void *)u8g2_font_5x8_tr },
        { "u8g2_font_squeezed_b7_tr",      (void *)u8g2_font_squeezed_b7_tr },
        { "u8g2_font_finderskeepers_tf",   (void *)u8g2_font_squeezed_b7_tr },
        { "u8g2_font_NokiaSmallPlain_tf",  (void *)u8g2_font_squeezed_r7_tr },
        { "u8g2_font_profont12_mr",        (void *)u8g2_font_profont12_mr },
        { "u8g2_font_profont17_tr",         (void *)u8g2_font_profont17_tr },
        { "u8g2_font_VCR_OSD_tu",           (void *)u8g2_font_profont17_tr },
        { "u8g2_font_courB08_tf",           (void *)u8g2_font_squeezed_b7_tr },
        { "u8g2_font_helvB08_tr",           (void *)u8g2_font_squeezed_b7_tr },


        /* ===== C library ===== */
        { "memset",    (void *)memset },
        { "memcpy",    (void *)memcpy },
        { "strlen",    (void *)strlen },
        { "strcmp",     (void *)strcmp },
        { "strncmp",   (void *)strncmp },
        { "strncpy",   (void *)strncpy },
        { "strcpy",    (void *)strcpy },
        { "strchr",    (void *)strchr },
        { "snprintf",  (void *)snprintf },
        { "vsnprintf", (void *)vsnprintf },
        { "atoi",      (void *)atoi },
        { "rand",      (void *)rand },
    };

    uint16_t num_entries = sizeof(entries) / sizeof(entries[0]);

    if (num_entries > API_MAX_SYMBOLS)
    {
        M1_LOG_E(TAG, "Too many API symbols (%u > %u)", num_entries, API_MAX_SYMBOLS);
        num_entries = API_MAX_SYMBOLS;
    }

    /* Compute hashes and populate the table */
    for (i = 0; i < num_entries; i++)
    {
        s_api_table[i].hash = elf_gnu_hash(entries[i].name);
        s_api_table[i].address = entries[i].address;
    }

    s_api_count = num_entries;

    /* Sort by hash for binary search */
    api_sort_table();

    s_api_interface.table = s_api_table;
    s_api_interface.count = s_api_count;
    s_api_interface.api_version = M1_APP_API_VERSION;

    s_api_initialized = true;

    M1_LOG_I(TAG, "API initialized: %u symbols, version %u",
             s_api_count, M1_APP_API_VERSION);
}


/*============================================================================*/
/*
 * @brief  Sort the API table by hash value (insertion sort — small table)
 */
/*============================================================================*/
static void api_sort_table(void)
{
    uint16_t i, j;
    m1_api_sym_t temp;

    for (i = 1; i < s_api_count; i++)
    {
        temp = s_api_table[i];
        j = i;
        while (j > 0 && s_api_table[j - 1].hash > temp.hash)
        {
            s_api_table[j] = s_api_table[j - 1];
            j--;
        }
        s_api_table[j] = temp;
    }

    /* Check for hash collisions (debug build only) */
    for (i = 1; i < s_api_count; i++)
    {
        if (s_api_table[i].hash == s_api_table[i - 1].hash)
        {
            M1_LOG_W(TAG, "Hash collision at index %u (hash=0x%08lX)",
                     i, (unsigned long)s_api_table[i].hash);
        }
    }
}


/*============================================================================*/
/*
 * @brief  Get the firmware API interface
 * @retval const m1_api_interface_t*  Pointer to the API interface
 */
/*============================================================================*/
const m1_api_interface_t *m1_app_get_api(void)
{
    if (!s_api_initialized)
    {
        m1_app_api_init();
    }
    return &s_api_interface;
}
