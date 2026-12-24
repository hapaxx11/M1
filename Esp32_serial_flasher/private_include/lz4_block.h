/* See COPYING.txt for license details. */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool lz4_block_decompress(const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_size);
bool lz4_block_self_test(void);
