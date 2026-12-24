/* See COPYING.txt for license details. */

#include "lz4_block.h"

#include <string.h>

static bool read_length(const uint8_t *src, size_t src_size, size_t *src_pos, size_t *length)
{
    uint8_t byte;

    do {
        if (*src_pos >= src_size || *length > SIZE_MAX - 255) {
            return false;
        }
        byte = src[(*src_pos)++];
        *length += byte;
    } while (byte == 255);

    return true;
}

bool lz4_block_decompress(const uint8_t *src, size_t src_size, uint8_t *dst, size_t dst_size)
{
    size_t src_pos = 0;
    size_t dst_pos = 0;

    if (src == NULL || dst == NULL || src_size == 0) {
        return false;
    }

    while (src_pos < src_size) {
        const uint8_t token = src[src_pos++];
        size_t literal_length = token >> 4;
        size_t match_length;

        if (literal_length == 15 && !read_length(src, src_size, &src_pos, &literal_length)) {
            return false;
        }
        if (literal_length > src_size - src_pos || literal_length > dst_size - dst_pos) {
            return false;
        }
        if (literal_length != 0) {
            memcpy(dst + dst_pos, src + src_pos, literal_length);
            src_pos += literal_length;
            dst_pos += literal_length;
        }

        if (src_pos == src_size) {
            return dst_pos == dst_size;
        }
        if (src_size - src_pos < 2) {
            return false;
        }

        const size_t offset = (size_t)src[src_pos] | ((size_t)src[src_pos + 1] << 8);
        src_pos += 2;
        if (offset == 0 || offset > dst_pos) {
            return false;
        }

        match_length = token & 0x0f;
        if (match_length == 15 && !read_length(src, src_size, &src_pos, &match_length)) {
            return false;
        }
        if (match_length > SIZE_MAX - 4) {
            return false;
        }
        match_length += 4;
        if (match_length > dst_size - dst_pos) {
            return false;
        }

        while (match_length-- != 0) {
            dst[dst_pos] = dst[dst_pos - offset];
            dst_pos++;
        }
    }

    return dst_pos == dst_size;
}

bool lz4_block_self_test(void)
{
    static const uint8_t compressed[] = {
        0x48, 'a', 'b', 'c', 'd', 0x04, 0x00, 0x20, 'X', 'Y'
    };
    static const uint8_t expected[] = "abcdabcdabcdabcdXY";
    uint8_t output[sizeof(expected) - 1];

    return lz4_block_decompress(compressed, sizeof(compressed), output, sizeof(output)) &&
           memcmp(output, expected, sizeof(output)) == 0;
}
