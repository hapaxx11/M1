/* See COPYING.txt for license details. */

#ifndef PAGER_HISTORY_FORMAT_H
#define PAGER_HISTORY_FORMAT_H

#include "pager_message.h"

#include <stdbool.h>
#include <stddef.h>

#define PAGER_HISTORY_LINE_MAX 700U
#define PAGER_HISTORY_HEADER "M1 Pager History 1\n"

bool pager_history_format_entry(const pager_message_t *message,
                                char *line, size_t line_size);
bool pager_history_parse_entry(char *line, pager_message_t *message);

#endif /* PAGER_HISTORY_FORMAT_H */
