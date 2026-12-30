#ifndef M1_TASKS_H_STUB
#define M1_TASKS_H_STUB

#include <stdint.h>
#include "FreeRTOS.h"

typedef struct {
    uint32_t q_evt_type;
} S_M1_Main_Q_t;

#define Q_EVENT_UI_LFRFID_RAW_REFILL 1U

extern void *lfrfid_q_hdl;
extern unsigned int test_raw_refill_notifications;

static inline BaseType_t xQueueSendFromISR(void *queue, const S_M1_Main_Q_t *item, BaseType_t *wake)
{
    (void)queue;
    (void)item;
    (void)wake;
    test_raw_refill_notifications++;
    return pdTRUE;
}

#define portYIELD_FROM_ISR(wake) ((void)(wake))

#endif
