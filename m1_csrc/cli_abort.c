/* See COPYING.txt for license details. */

#include "cli_abort.h"

static volatile bool s_abort;
static uint8_t s_input[64];
static volatile uint8_t s_input_head;
static volatile uint8_t s_input_tail;

void cli_abort_set_from_isr(uint8_t value)
{
    if (value == 0x03U) {
        __atomic_store_n(&s_abort, true, __ATOMIC_RELEASE);
        return;
    }
    uint8_t head = __atomic_load_n(&s_input_head, __ATOMIC_RELAXED);
    uint8_t next = (head + 1U) & 63U;
    if (next == __atomic_load_n(&s_input_tail, __ATOMIC_ACQUIRE)) return;
    s_input[head] = value;
    __atomic_store_n(&s_input_head, next, __ATOMIC_RELEASE);
}

void cli_abort_input_from_isr(const uint8_t *data, size_t length, bool rpc_active)
{
    if (!data) return;
    if (rpc_active) {
        if (length == 1U && data[0] == 0x03U) {
            cli_abort_set_from_isr(data[0]);
            return;
        }
        for (size_t i = 0; i < length; i++) {
            uint8_t c = data[i];
            if ((c < 0x20U || c > 0x7EU) && c != '\r' && c != '\n' &&
                c != '\b' && c != 0x7FU)
                return;
        }
    }
    for (size_t i = 0; i < length; i++) cli_abort_set_from_isr(data[i]);
}

void cli_abort_clear(void)
{
    __atomic_store_n(&s_input_tail, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_input_head, 0U, __ATOMIC_RELEASE);
    __atomic_store_n(&s_abort, false, __ATOMIC_RELEASE);
}

bool cli_abort_take(void)
{
    return __atomic_exchange_n(&s_abort, false, __ATOMIC_ACQUIRE);
}

int cli_abort_read(void)
{
    uint8_t tail = __atomic_load_n(&s_input_tail, __ATOMIC_RELAXED);
    if (tail == __atomic_load_n(&s_input_head, __ATOMIC_ACQUIRE)) return -1;
    int value = s_input[tail];
    __atomic_store_n(&s_input_tail, (tail + 1U) & 63U, __ATOMIC_RELEASE);
    return value;
}
