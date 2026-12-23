/* See COPYING.txt for license details. */

#ifndef M1_BUTTON_BAR_H_
#define M1_BUTTON_BAR_H_

#include <stdint.h>

extern const uint8_t arrowleft_8x8[];
extern const uint8_t arrowright_8x8[];
extern const uint8_t arrowdown_8x8[];
extern const uint8_t ok_circle_8x8[];
extern const uint8_t check_10x10[];

void m1_button_bar_draw(
    const uint8_t *left_icon, const char *left_text,
    const uint8_t *center_icon, const char *center_text,
    const uint8_t *right_icon, const char *right_text);

#endif
