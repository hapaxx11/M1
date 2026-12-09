/* See COPYING.txt for license details. */

#ifndef SETTINGS_KEY_VISIBILITY_H_
#define SETTINGS_KEY_VISIBILITY_H_

#include <stdbool.h>
#include <stddef.h>

#define SETTINGS_SHOW_KEY_BLOCKS_LINE_SIZE 18U

bool settings_show_key_blocks(void);
void settings_set_show_key_blocks(bool enabled);
bool settings_show_key_blocks_load(const char *text);
bool settings_show_key_blocks_save(char *buf, size_t buf_size);

#endif /* SETTINGS_KEY_VISIBILITY_H_ */
