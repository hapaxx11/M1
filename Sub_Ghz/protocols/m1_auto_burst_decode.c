/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_auto_burst.h"

#define RENAULT_ONE_BUTTON_TE 473u
#define ISUZU_STATIC_TE 523u

static RenaultOneButtonDecoder renault_decoder;
static IsuzuStaticDecoder isuzu_decoder;
static bool initialized;

static void auto_burst_init(void)
{
    if (initialized)
        return;
    renault_one_button_init(&renault_decoder);
    isuzu_static_init(&isuzu_decoder);
    initialized = true;
}

void subghz_auto_burst_reset(void)
{
    renault_one_button_init(&renault_decoder);
    isuzu_static_init(&isuzu_decoder);
    initialized = true;
}

static uint8_t publish(uint16_t protocol, const SubGhzAutoBurstSignal *signal,
                       uint16_t delay)
{
    subghz_decenc_ctl.n64_decodedvalue = signal->data;
    subghz_decenc_ctl.n32_key2 = signal->key2;
    subghz_decenc_ctl.n32_serialnumber = signal->serial;
    subghz_decenc_ctl.n32_rollingcode = 0;
    subghz_decenc_ctl.n8_buttonid = signal->button;
    subghz_decenc_ctl.ndecodedbitlength = signal->bit_count;
    subghz_decenc_ctl.ndecodeddelay = delay;
    subghz_decenc_ctl.ndecodedprotocol = protocol;
    return 0;
}

uint8_t subghz_decode_renault_one_button(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (renault_one_button_feed(&renault_decoder, (i & 1u) == 0u,
                                    subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, RENAULT_ONE_BUTTON_TE);
    }
    return 1;
}

uint8_t subghz_decode_isuzu_static(uint16_t protocol, uint16_t pulse_count)
{
    auto_burst_init();
    for (uint16_t i = 0; i < pulse_count; i++) {
        SubGhzAutoBurstSignal signal;
        if (isuzu_static_feed(&isuzu_decoder, (i & 1u) == 0u,
                              subghz_decenc_ctl.pulse_times[i], &signal))
            return publish(protocol, &signal, ISUZU_STATIC_TE);
    }
    return 1;
}
