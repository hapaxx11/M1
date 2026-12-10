/* See COPYING.txt for license details. */

#ifndef SUBGHZ_FREQ_MASK_H
#define SUBGHZ_FREQ_MASK_H

#include <stdint.h>
#include <stdbool.h>

/** Two-word frequency-preset bitset; indices 0..127 are addressable. */
typedef struct {
    uint64_t words[2];
} SubGhzFreqMask;

static inline SubGhzFreqMask subghz_freq_mask_all(void)
{
    SubGhzFreqMask mask = { { UINT64_MAX, UINT64_MAX } };
    return mask;
}

static inline bool subghz_freq_mask_is_zero(SubGhzFreqMask mask)
{
    return (mask.words[0] | mask.words[1]) == 0;
}

static inline void subghz_freq_mask_set(SubGhzFreqMask *mask, uint8_t idx)
{
    if (mask && idx < 128)
        mask->words[idx >> 6] |= UINT64_C(1) << (idx & 63);
}

static inline bool subghz_freq_mask_test(SubGhzFreqMask mask, uint8_t idx)
{
    return idx < 128 && (mask.words[idx >> 6] & (UINT64_C(1) << (idx & 63))) != 0;
}

#endif /* SUBGHZ_FREQ_MASK_H */
