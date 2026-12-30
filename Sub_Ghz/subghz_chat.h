/* See COPYING.txt for license details. */

#ifndef SUBGHZ_CHAT_H_
#define SUBGHZ_CHAT_H_

#include <stddef.h>
#include <stdint.h>

void subghz_cli_chat(uint32_t frequency_hz, const char *message,
                     char *output, size_t capacity);

#endif
