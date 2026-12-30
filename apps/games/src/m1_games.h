/* See COPYING.txt for license details. */

#ifndef M1_GAMES_H_
#define M1_GAMES_H_

#include <stdint.h>
#include <stdbool.h>
#include "m1app.h"

#define GAME_SCREEN_W M1APP_SCREEN_W
#define GAME_SCREEN_H M1APP_SCREEN_H

#define M1_DISP_DRAW_COLOR_BG 0
#define M1_DISP_DRAW_COLOR_TXT 1
#define M1_DISP_SUB_MENU_FONT_N u8g2_font_NokiaSmallPlain_tf
#define M1_DISP_FUNC_MENU_FONT_N u8g2_font_profont12_mr
#define M1_DISP_RUN_MENU_FONT_B u8g2_font_squeezed_b7_tr
#define M1_LCD_DISPLAY_WIDTH M1APP_SCREEN_W
#define M1_DISP_LARGE_FONT_1B u8g2_font_profont17_tr
#define M1_DISP_LARGE_FONT_2B u8g2_font_profont17_tr

extern const uint8_t u8g2_font_profont12_mr[];

#define m1_u8g2 (*m1app_get_u8g2())
#define m1_u8g2_firstpage() m1app_display_begin()
#define m1_u8g2_nextpage() m1app_display_flush()
#define pdMS_TO_TICKS(value) (value)
#define BUZZER_FREQ_01_KHZ 1000u
#define BUZZER_FREQ_04_KHZ 400u
#define u8g2_DrawXBMP u8g2_DrawXBM
#define malloc m1app_malloc
#define free m1app_free

typedef unsigned int UINT;
typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    uint8_t weekday;
} m1_time_t;
extern void m1_get_datetime(m1_time_t *dt);

typedef m1app_button_t game_button_t;
#define GAME_BTN_NONE M1APP_BTN_NONE
#define GAME_BTN_UP M1APP_BTN_UP
#define GAME_BTN_DOWN M1APP_BTN_DOWN
#define GAME_BTN_LEFT M1APP_BTN_LEFT
#define GAME_BTN_RIGHT M1APP_BTN_RIGHT
#define GAME_BTN_OK M1APP_BTN_OK
#define GAME_BTN_BACK M1APP_BTN_BACK

#endif
