/* See COPYING.txt for license details. */

#include "sha1_oneblock.h"

static uint32_t rol32(uint32_t value, uint8_t bits)
{
    return (value << bits) | (value >> (32U - bits));
}

void sha1_oneblock(const uint8_t block[64], uint8_t digest[20])
{
    uint32_t words[16];
    for (uint8_t i = 0; i < 16U; i++) {
        words[i] = ((uint32_t)block[i * 4U] << 24U) |
                   ((uint32_t)block[i * 4U + 1U] << 16U) |
                   ((uint32_t)block[i * 4U + 2U] << 8U) | block[i * 4U + 3U];
    }
    uint32_t h0 = 0x67452301UL, h1 = 0xEFCDAB89UL, h2 = 0x98BADCFEUL;
    uint32_t h3 = 0x10325476UL, h4 = 0xC3D2E1F0UL;
    uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
    for (uint8_t i = 0; i < 80U; i++) {
        if (i >= 16U) {
            uint32_t value = words[(i - 3U) & 15U] ^ words[(i - 8U) & 15U] ^
                             words[(i - 14U) & 15U] ^ words[i & 15U];
            words[i & 15U] = rol32(value, 1);
        }
        uint32_t f, k;
        if (i < 20U) {
            f = (b & c) | (~b & d);
            k = 0x5A827999UL;
        } else if (i < 40U) {
            f = b ^ c ^ d;
            k = 0x6ED9EBA1UL;
        } else if (i < 60U) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8F1BBCDCUL;
        } else {
            f = b ^ c ^ d;
            k = 0xCA62C1D6UL;
        }
        uint32_t next = rol32(a, 5) + f + e + k + words[i & 15U];
        e = d;
        d = c;
        c = rol32(b, 30);
        b = a;
        a = next;
    }
    uint32_t hash[] = {h0 + a, h1 + b, h2 + c, h3 + d, h4 + e};
    for (uint8_t i = 0; i < 5U; i++) {
        digest[i * 4U] = hash[i] >> 24U;
        digest[i * 4U + 1U] = hash[i] >> 16U;
        digest[i * 4U + 2U] = hash[i] >> 8U;
        digest[i * 4U + 3U] = hash[i];
    }
}
