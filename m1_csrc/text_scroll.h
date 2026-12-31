/* See COPYING.txt for license details. */

#ifndef TEXT_SCROLL_H_
#define TEXT_SCROLL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEXT_SCROLL_INTERVAL_MS 333U
#define TEXT_SCROLL_PAUSE_STEPS 3U
#define SETTINGS_TEXT_SCROLL_LINE_SIZE 15U

bool text_scroll_marquee(void);
void text_scroll_set_marquee(bool enabled);
bool text_scroll_load(const char *text);
bool text_scroll_save(char *buf, size_t buf_size);
typedef size_t (*text_scroll_width_fn)(const char *text, void *context);
size_t text_scroll_hidden(const char *text, size_t width,
                          text_scroll_width_fn measure, void *context);
size_t text_scroll_offset(size_t position, size_t hidden, bool marquee);
uint32_t text_scroll_advance(uint32_t counter, uint32_t elapsed_ms);
uint8_t text_scroll_value_x(uint8_t area_width, uint8_t value_width);
bool text_scroll_compact_row(uint8_t area_width, uint8_t label_width,
                             uint8_t value_width);

#endif /* TEXT_SCROLL_H_ */
