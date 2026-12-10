/* See COPYING.txt for license details. */

#ifndef SUBGHZ_CTS_WAIT_H_
#define SUBGHZ_CTS_WAIT_H_

#include <stdbool.h>
#include <stdint.h>

#define SUBGHZ_CTS_WAIT_MAX_POLLS 0xFFFFU

typedef bool (*subghz_cts_ready_fn)(void *context);

uint32_t subghz_cts_wait(subghz_cts_ready_fn ready, void *context);

#endif /* SUBGHZ_CTS_WAIT_H_ */
