/* See COPYING.txt for license details. */
#ifndef SHA1_ONEBLOCK_H_
#define SHA1_ONEBLOCK_H_

#include <stdint.h>

void sha1_oneblock(const uint8_t block[64], uint8_t digest[20]);

#endif
