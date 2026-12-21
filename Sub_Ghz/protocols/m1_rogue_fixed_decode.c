/* See COPYING.txt for license details. */

#include "m1_sub_ghz_decenc.h"
#include "subghz_rogue_fixed.h"

static RogueFixedDecoder freezer_decoder;
static RogueFixedDecoder faac_decoder;
static RogueFixedDecoder proteco_decoder;

void subghz_rogue_fixed_reset(void)
{
    rogue_fixed_decoder_reset(&freezer_decoder);
    rogue_fixed_decoder_reset(&faac_decoder);
    rogue_fixed_decoder_reset(&proteco_decoder);
}

static uint8_t rogue_fixed_decode(RogueFixedDecoder *decoder,
                                  RogueFixedProtocol protocol,
                                  uint16_t protocol_index, uint16_t pulse_count)
{
    for (uint16_t i = 0; i < pulse_count; i++) {
        RogueFixedSignal signal;
        if (!rogue_fixed_feed(decoder, protocol, (i & 1u) == 0u,
                              subghz_decenc_ctl.pulse_times[i], &signal))
            continue;
        subghz_decenc_ctl.n64_decodedvalue = signal.data;
        subghz_decenc_ctl.n32_serialnumber = signal.serial;
        subghz_decenc_ctl.n32_rollingcode = 0;
        subghz_decenc_ctl.n32_key2 = 0;
        subghz_decenc_ctl.n8_buttonid = signal.button;
        subghz_decenc_ctl.ndecodedbitlength = signal.bit_count;
        subghz_decenc_ctl.ndecodeddelay = signal.te;
        subghz_decenc_ctl.ndecodedprotocol = protocol_index;
        return 0;
    }
    return 1;
}

uint8_t subghz_decode_freezer(uint16_t p, uint16_t pulsecount)
{
    return rogue_fixed_decode(&freezer_decoder, RogueFixedFreezer, p, pulsecount);
}

uint8_t subghz_decode_faac_tm(uint16_t p, uint16_t pulsecount)
{
    return rogue_fixed_decode(&faac_decoder, RogueFixedFaacTm, p, pulsecount);
}

uint8_t subghz_decode_proteco(uint16_t p, uint16_t pulsecount)
{
    return rogue_fixed_decode(&proteco_decoder, RogueFixedProteco, p, pulsecount);
}
