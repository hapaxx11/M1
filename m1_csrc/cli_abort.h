/* See COPYING.txt for license details. */

#ifndef CLI_ABORT_H_
#define CLI_ABORT_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void cli_abort_set_from_isr(uint8_t value);
void cli_abort_input_from_isr(const uint8_t *data, size_t length, bool rpc_active);
void cli_abort_clear(void);
bool cli_abort_take(void);
int cli_abort_read(void);

#endif
