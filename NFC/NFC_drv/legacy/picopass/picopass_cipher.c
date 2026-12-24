/* See COPYING.txt for license details. */

/*
 * PicoPass / iCLASS key diversification and authentication MACs.
 *
 * Adapted from bettse/picopass and Proxmark3 loclass:
 * https://github.com/bettse/picopass/tree/main/lib/loclass
 * https://github.com/RfidResearchGroup/proxmark3
 * Copyright (C) 2014 Martin Holst Swende
 * Copyright (C) Proxmark3 contributors
 * Licensed under GPLv3.
 */

#include "picopass_cipher.h"
#include "picopass_des.h"
#include <string.h>

static void des_crypt_block(const uint8_t input[8], const uint8_t key[8],
                            uint8_t output[8], bool decrypt)
{
    des_context context;
    if(decrypt) des_setkey_dec(&context, key);
    else des_setkey_enc(&context, key);
    des_crypt_ecb(&context, input, output);
}

static uint64_t pp_bytes_to_num(const uint8_t *data, size_t len)
{
    uint64_t value = 0;
    while(len--) {
        value = (value << 8) | *data;
        data++;
    }
    return value;
}

static const uint8_t pp_pi[35] = {
    0x0F,0x17,0x1B,0x1D,0x1E,0x27,0x2B,0x2D,0x2E,
    0x33,0x35,0x39,0x36,0x3A,0x3C,0x47,0x4B,0x4D,
    0x4E,0x53,0x55,0x56,0x59,0x5A,0x5C,0x63,0x65,
    0x66,0x69,0x6A,0x6C,0x71,0x72,0x74,0x78
};

static uint8_t pp_get_six(uint64_t value, int index)
{
    return (value >> (42 - 6 * index)) & 0x3F;
}

static void pp_put_six(uint64_t *value, uint8_t part, int index)
{
    uint64_t masked = (uint64_t)(part & 0x3F) << (42 - 6 * index);
    uint64_t eraser = ~((uint64_t)0x3F << (42 - 6 * index));
    *value = (*value & eraser) | masked;
}

static uint64_t pp_swap_z(uint64_t value)
{
    uint64_t swapped = 0;
    for(int i = 0; i < 8; i++) pp_put_six(&swapped, pp_get_six(value, i), 7 - i);
    return swapped | (value & 0xFFFF000000000000ULL);
}

static uint64_t pp_ck(int i, int j, uint64_t z)
{
    if(i == 1 && j == -1) return z;
    if(j == -1) return pp_ck(i - 1, i - 2, z);

    if(pp_get_six(z, i) == pp_get_six(z, j)) {
        uint64_t updated = 0;
        for(int c = 0; c < 4; c++) {
            pp_put_six(&updated, c == i ? (uint8_t)j : pp_get_six(z, c), c);
        }
        return pp_ck(i, j - 1, updated);
    }
    return pp_ck(i, j - 1, z);
}

static uint64_t pp_check(uint64_t z)
{
    uint64_t first = pp_ck(3, 2, z);
    uint64_t second = pp_ck(3, 2, z << 24);
    first &= 0x00000000FFFFFF000000ULL;
    second &= 0x00000000FFFFFF000000ULL;
    return first | (second >> 24);
}

typedef struct {
    const uint8_t *buffer;
    uint8_t numbits;
    uint8_t position;
} PpBitInput;

typedef struct {
    uint8_t *buffer;
    uint8_t numbits;
    uint8_t position;
} PpBitOutput;

static int pp_bits_left(PpBitInput *input)
{
    return input->numbits - input->position;
}

static bool pp_tail_bit(PpBitInput *input)
{
    int bit = input->numbits - 1 - input->position++;
    return (input->buffer[bit >> 3] >> (7 - (bit & 7))) & 1;
}

static void pp_push_bit(PpBitOutput *output, bool bit)
{
    int byte = output->position >> 3;
    int shift = 7 - (output->position & 7);
    output->buffer[byte] |= (uint8_t)bit << shift;
    output->position++;
    output->numbits++;
}

static void pp_push_six(PpBitOutput *output, uint8_t value)
{
    for(int bit = 5; bit >= 0; bit--) pp_push_bit(output, (value >> bit) & 1);
}

static void pp_hash0_permute(PpBitInput *input, uint64_t z, int left, int right,
                             PpBitOutput *output)
{
    if(pp_bits_left(input) == 0) return;
    if(pp_tail_bit(input)) {
        pp_push_six(output, pp_get_six(z, left) + 1);
        pp_hash0_permute(input, z, left + 1, right, output);
    } else {
        pp_push_six(output, pp_get_six(z, right));
        pp_hash0_permute(input, z, left, right + 1, output);
    }
}

static void pp_hash0(uint64_t value, uint8_t key[8])
{
    value = pp_swap_z(value);
    uint8_t x = value >> 56;
    uint8_t y = value >> 48;
    uint64_t zp = 0;

    for(int i = 0; i < 4; i++) {
        pp_put_six(&zp, (pp_get_six(value, i) % (63 - i)) + i, i);
        pp_put_six(&zp, (pp_get_six(value, i + 4) % (64 - i)) + i, i + 4);
    }

    uint64_t z_caret = pp_check(zp);
    uint8_t p = pp_pi[x % 35];
    if(x & 1) p = ~p;

    PpBitInput input = {&p, 8, 0};
    uint8_t outbuffer[8] = {0};
    PpBitOutput output = {outbuffer, 0, 0};
    pp_hash0_permute(&input, z_caret, 0, 4, &output);

    uint64_t z_tilde = pp_bytes_to_num(outbuffer, sizeof(outbuffer)) >> 16;
    for(int i = 0; i < 8; i++) {
        uint8_t z = pp_get_six(z_tilde, i) << 1;
        uint8_t p_i = (p >> i) & 1;
        key[i] = (y << (7 - i)) & 0x80;
        if(key[i]) {
            key[i] |= ~z & 0x7E;
            key[i] |= p_i;
            key[i]++;
        } else {
            key[i] |= z & 0x7E;
            key[i] |= (~p_i) & 1;
        }
    }
}

static const uint8_t pp_select_lut[256] = {
    00,03,02,01,02,03,00,01,04,07,07,04,06,07,05,04,01,02,03,00,02,03,00,01,
    05,06,06,05,06,07,05,04,06,05,04,07,04,05,06,07,06,05,05,06,04,05,07,06,
    07,04,05,06,04,05,06,07,07,04,04,07,04,05,07,06,06,05,04,07,04,05,06,07,
    02,01,01,02,00,01,03,02,03,00,01,02,00,01,02,03,07,04,04,07,04,05,07,06,
    00,03,02,01,02,03,00,01,00,03,03,00,02,03,01,00,05,06,07,04,06,07,04,05,
    05,06,06,05,06,07,05,04,02,01,00,03,00,01,02,03,06,05,05,06,04,05,07,06,
    03,00,01,02,00,01,02,03,07,04,04,07,04,05,07,06,02,01,00,03,00,01,02,03,
    02,01,01,02,00,01,03,02,03,00,01,02,00,01,02,03,03,00,00,03,00,01,03,02,
    04,07,06,05,06,07,04,05,00,03,03,00,02,03,01,00,01,02,03,00,02,03,00,01,
    05,06,06,05,06,07,05,04,04,07,06,05,06,07,04,05,04,07,07,04,06,07,05,04,
    01,02,03,00,02,03,00,01,01,02,02,01,02,03,01,00
};

typedef struct {
    uint8_t l;
    uint8_t r;
    uint8_t b;
    uint16_t t;
} PpCipherState;

static void pp_cipher_successor(const uint8_t key[8], PpCipherState *state, uint8_t y)
{
    uint16_t tt = state->t & 0xC533;
    tt ^= tt >> 1;
    tt ^= tt >> 4;
    tt ^= tt >> 10;
    tt ^= tt >> 8;

    state->t >>= 1;
    state->t |= (tt ^ (state->r >> 7) ^ (state->r >> 3)) << 15;

    uint8_t next_b = state->b;
    next_b ^= state->b >> 6;
    next_b ^= state->b >> 5;
    next_b ^= state->b >> 4;
    state->b >>= 1;
    state->b |= (next_b ^ state->r) << 7;

    uint8_t select = pp_select_lut[state->r] ^ (tt & 1) ^
                     (((tt & 1) ^ (y & 1)) << 1);
    uint8_t old_r = state->r;
    state->r = (key[select] ^ state->b) + state->l;
    state->l = state->r + old_r;
}

static void pp_cipher_feed(const uint8_t key[8], PpCipherState *state,
                           const uint8_t *data, uint8_t len, bool add_zeroes)
{
    for(uint8_t i = 0; i < len; i++) {
        uint8_t head = data[i];
        for(uint8_t bit = 0; bit < 8; bit++) {
            pp_cipher_successor(key, state, head);
            head >>= 1;
        }
    }
    if(add_zeroes) {
        for(uint8_t i = 0; i < 32; i++) pp_cipher_successor(key, state, 0);
    }
}

static void pp_cipher_output(const uint8_t key[8], PpCipherState *state, uint8_t mac[4])
{
    for(uint8_t i = 0; i < 4; i++) {
        uint8_t out = 0;
        out |= (state->r & 4) >> 2;
        pp_cipher_successor(key, state, 0);
        out |= (state->r & 4) >> 1;
        pp_cipher_successor(key, state, 0);
        out |= state->r & 4;
        pp_cipher_successor(key, state, 0);
        out |= (state->r & 4) << 1;
        pp_cipher_successor(key, state, 0);
        out |= (state->r & 4) << 2;
        pp_cipher_successor(key, state, 0);
        out |= (state->r & 4) << 3;
        pp_cipher_successor(key, state, 0);
        out |= (state->r & 4) << 4;
        pp_cipher_successor(key, state, 0);
        out |= (state->r & 4) << 5;
        pp_cipher_successor(key, state, 0);
        mac[i] = out;
    }
}

static void pp_mac_n(const uint8_t *data, uint8_t len, const uint8_t key[8],
                     uint8_t mac[4], bool tag)
{
    PpCipherState state = {
        ((key[0] ^ 0x4C) + 0xEC) & 0xFF,
        ((key[0] ^ 0x4C) + 0x21) & 0xFF,
        0x4C,
        0xE012,
    };
    pp_cipher_feed(key, &state, data, len, tag);
    pp_cipher_output(key, &state, mac);
}

void picopass_iclass_calc_div_key(const uint8_t csn[8], const uint8_t key[8],
                                  uint8_t div_key[8])
{
    uint8_t encrypted[8];
    des_crypt_block(csn, key, encrypted, false);
    pp_hash0(pp_bytes_to_num(encrypted, sizeof(encrypted)), div_key);
}

void picopass_iclass_calc_mac(const uint8_t ccnr[12], const uint8_t div_key[8],
                              uint8_t mac[4])
{
    pp_mac_n(ccnr, 12, div_key, mac, false);
}

void picopass_iclass_calc_tag_mac(const uint8_t ccnr[12], const uint8_t div_key[8],
                                  uint8_t mac[4])
{
    pp_mac_n(ccnr, 12, div_key, mac, true);
}

static uint8_t pp_rotate_right(uint8_t value)
{
    return (value >> 1) | ((value & 1) << 7);
}

static uint8_t pp_rotate_left(uint8_t value)
{
    return (value << 1) | ((value & 0x80) >> 7);
}

static uint8_t pp_swap_nibbles(uint8_t value)
{
    return (value >> 4) | (value << 4);
}

void picopass_iclass_hash1(const uint8_t csn[8], uint8_t indices[8])
{
    indices[0] = csn[0] ^ csn[1] ^ csn[2] ^ csn[3] ^ csn[4] ^ csn[5] ^ csn[6] ^ csn[7];
    indices[1] = csn[0] + csn[1] + csn[2] + csn[3] + csn[4] + csn[5] + csn[6] + csn[7];
    indices[2] = pp_rotate_right(pp_swap_nibbles(csn[2] + indices[1]));
    indices[3] = pp_rotate_left(pp_swap_nibbles(csn[3] + indices[0]));
    indices[4] = ~pp_rotate_right(csn[4] + indices[2]) + 1;
    indices[5] = ~pp_rotate_left(csn[5] + indices[3]) + 1;
    indices[6] = pp_rotate_right(csn[6] + (indices[4] ^ 0x3C));
    indices[7] = pp_rotate_left(csn[7] + (indices[5] ^ 0xC3));
    for(uint8_t i = 0; i < 8; i++) indices[i] &= 0x7F;
}

void picopass_iclass_permute_key_rev(const uint8_t key[8], uint8_t dest[8])
{
    for(int i = 0; i < 8; i++) {
        dest[7 - i] = (((key[0] & (0x80 >> i)) >> (7 - i)) << 7) |
                      (((key[1] & (0x80 >> i)) >> (7 - i)) << 6) |
                      (((key[2] & (0x80 >> i)) >> (7 - i)) << 5) |
                      (((key[3] & (0x80 >> i)) >> (7 - i)) << 4) |
                      (((key[4] & (0x80 >> i)) >> (7 - i)) << 3) |
                      (((key[5] & (0x80 >> i)) >> (7 - i)) << 2) |
                      (((key[6] & (0x80 >> i)) >> (7 - i)) << 1) |
                      ((key[7] & (0x80 >> i)) >> (7 - i));
    }
}

static void pp_rotate_key(const uint8_t key[8], uint8_t count, uint8_t output[8])
{
    memcpy(output, key, 8);
    while(count--) {
        for(uint8_t i = 0; i < 8; i++) output[i] = pp_rotate_left(output[i]);
    }
}

static void pp_des_iclass(const uint8_t iclass_key[8], const uint8_t input[8],
                          uint8_t output[8], bool decrypt)
{
    uint8_t standard_key[8];
    picopass_iclass_permute_key_rev(iclass_key, standard_key);
    des_crypt_block(input, standard_key, output, decrypt);
}

static void pp_hash2(const uint8_t key[8], uint8_t keytable[128])
{
    uint8_t negated[8];
    uint8_t z[8][8] = {{0}};
    uint8_t y[8][8] = {{0}};
    uint8_t rotated[8];

    for(uint8_t i = 0; i < 8; i++) negated[i] = ~key[i];
    pp_des_iclass(key, negated, z[0], false);
    pp_des_iclass(z[0], negated, y[0], true);

    for(uint8_t i = 1; i < 8; i++) {
        pp_rotate_key(key, i, rotated);
        pp_des_iclass(rotated, z[i - 1], z[i], true);
        pp_des_iclass(rotated, y[i - 1], y[i], false);
    }

    for(uint8_t i = 0; i < 8; i++) {
        memcpy(keytable + i * 16, y[i], 8);
        memcpy(keytable + 8 + i * 16, z[i], 8);
    }
}

void picopass_iclass_calc_div_key_elite(const uint8_t csn[8], const uint8_t key[8],
                                        uint8_t div_key[8])
{
    uint8_t keytable[128];
    uint8_t indices[8];
    uint8_t selected[8];
    uint8_t selected_permuted[8];

    pp_hash2(key, keytable);
    picopass_iclass_hash1(csn, indices);
    for(uint8_t i = 0; i < 8; i++) selected[i] = keytable[indices[i]];
    picopass_iclass_permute_key_rev(selected, selected_permuted);
    picopass_iclass_calc_div_key(csn, selected_permuted, div_key);
}

bool picopass_iclass_calculate_master_key(const uint8_t first16[16], uint8_t key[8])
{
    uint8_t z0_standard[8];
    uint8_t negated[8];
    uint8_t recovered[8];
    uint8_t verification[8];

    picopass_iclass_permute_key_rev(&first16[8], z0_standard);
    des_crypt_block(first16, z0_standard, negated, false);
    for(uint8_t i = 0; i < 8; i++) recovered[i] = (uint8_t)~negated[i];
    pp_des_iclass(recovered, negated, verification, false);
    if(memcmp(&first16[8], verification, 8) != 0) return false;
    memcpy(key, recovered, 8);
    return true;
}

void picopass_iclass_calc_update_mac(uint8_t block_num, const uint8_t data[8],
                                     const uint8_t div_key[8], uint8_t mac[4])
{
    uint8_t input[9];
    input[0] = block_num;
    memcpy(&input[1], data, 8);
    pp_mac_n(input, sizeof(input), div_key, mac, false);
}
