/* See COPYING.txt for license details. */

#ifndef PAGER_TX_WAVEFORM_H
#define PAGER_TX_WAVEFORM_H

#include "pager_transmitter.h"

typedef int (*PagerTxWriteFn)(void *context, const char *text);

bool pager_tx_waveform_write(PagerTxWriteFn write, void *context,
                             PagerTxEncoder *encoder, uint32_t frequency_hz);

#endif /* PAGER_TX_WAVEFORM_H */
