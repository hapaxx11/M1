/* See COPYING.txt for license details. */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "m1_crypto.h"
#include "stm32h5xx_hal.h"
#include "../NFC/amiibo/tiny_aes.h"

#define UID_WORD0  (*(volatile uint32_t *)(0x08FFF800))
#define UID_WORD1  (*(volatile uint32_t *)(0x08FFF804))
#define UID_WORD2  (*(volatile uint32_t *)(0x08FFF808))

#define KEY_DERIVE_MAGIC  0x4D314B45594D4147ULL
#define IV_PRNG_MAGIC     0x4956474E52414E44ULL

#ifndef M1_CRYPTO_SKIP_UID_FUNCTIONS
static uint32_t s_iv_counter;

static uint64_t splitmix64(uint64_t *state)
{
	uint64_t z;

	*state += 0x9E3779B97F4A7C15ULL;
	z = *state;
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return z ^ (z >> 31);
}

void m1_crypto_derive_key(uint8_t key[M1_CRYPTO_AES_KEY_SIZE])
{
	uint64_t state = ((uint64_t)UID_WORD0 << 32) | (uint64_t)UID_WORD1;
	uint64_t val;

	state ^= KEY_DERIVE_MAGIC;
	state ^= ((uint64_t)UID_WORD2 << 16);
	for (uint8_t i = 0; i < M1_CRYPTO_AES_KEY_SIZE; i += 8)
	{
		val = splitmix64(&state);
		for (uint8_t j = 0; j < 8; j++)
			key[i + j] = (uint8_t)(val >> (56 - 8 * j));
	}
}

void m1_crypto_generate_iv(uint8_t iv[M1_CRYPTO_IV_SIZE])
{
	uint64_t state;
	uint64_t val;

	s_iv_counter++;
	state = ((uint64_t)UID_WORD0 << 32) | (uint64_t)UID_WORD2;
	state ^= IV_PRNG_MAGIC;
	state ^= ((uint64_t)HAL_GetTick() << 16);
	state ^= ((uint64_t)s_iv_counter << 48);
	state ^= (uint64_t)UID_WORD1;

	for (uint8_t i = 0; i < M1_CRYPTO_IV_SIZE; i += 8)
	{
		val = splitmix64(&state);
		for (uint8_t j = 0; j < 8; j++)
			iv[i + j] = (uint8_t)(val >> (56 - 8 * j));
	}
}
#endif /* M1_CRYPTO_SKIP_UID_FUNCTIONS */

uint32_t m1_crypto_encrypt_with_key(uint8_t *buf, uint32_t plaintext_len,
                                    uint32_t buf_size, const uint8_t *key)
{
	return m1_crypto_encrypt_with_key_iv(buf, plaintext_len, buf_size, key, NULL);
}

uint32_t m1_crypto_encrypt_with_key_iv(uint8_t *buf, uint32_t plaintext_len,
                                       uint32_t buf_size, const uint8_t *key,
                                       const uint8_t *provided_iv)
{
	struct AES_ctx ctx;
	uint8_t iv[M1_CRYPTO_IV_SIZE];
	uint8_t pad_byte;
	uint32_t padded_len;
	uint32_t total_out;

	if (buf == NULL || plaintext_len == 0 || key == NULL)
		return 0;

	pad_byte = M1_CRYPTO_AES_BLOCK_SIZE - (plaintext_len % M1_CRYPTO_AES_BLOCK_SIZE);
	padded_len = plaintext_len + pad_byte;
	total_out = M1_CRYPTO_IV_SIZE + padded_len;
	if (total_out > buf_size)
		return 0;

	if (provided_iv)
		memcpy(iv, provided_iv, M1_CRYPTO_IV_SIZE);
	else
		m1_crypto_generate_iv(iv);
	AES256_init_ctx(&ctx, key);
	AES_ctx_set_iv(&ctx, iv);

	for (uint32_t i = plaintext_len; i < padded_len; i++)
		buf[i] = pad_byte;
	for (uint32_t i = padded_len; i > 0; i--)
		buf[i - 1 + M1_CRYPTO_IV_SIZE] = buf[i - 1];
	memcpy(buf, iv, M1_CRYPTO_IV_SIZE);

	AES_CBC_encrypt_buffer(&ctx, buf + M1_CRYPTO_IV_SIZE, padded_len);
	memset(&ctx, 0, sizeof(ctx));
	return total_out;
}

uint32_t m1_crypto_encrypt(uint8_t *buf, uint32_t plaintext_len, uint32_t buf_size)
{
	uint8_t key[M1_CRYPTO_AES_KEY_SIZE];
	uint32_t total_out;

	m1_crypto_derive_key(key);
	total_out = m1_crypto_encrypt_with_key(buf, plaintext_len, buf_size, key);
	memset(key, 0, sizeof(key));
	return total_out;
}

uint32_t m1_crypto_decrypt_with_key(uint8_t *buf, uint32_t total_len,
                                    const uint8_t *key)
{
	struct AES_ctx ctx;
	uint8_t iv[M1_CRYPTO_IV_SIZE];
	uint8_t pad_byte;
	uint32_t ct_len;
	uint32_t plaintext_len;

	if (buf == NULL || key == NULL ||
	    total_len < M1_CRYPTO_IV_SIZE + M1_CRYPTO_AES_BLOCK_SIZE)
		return 0;

	ct_len = total_len - M1_CRYPTO_IV_SIZE;
	if (ct_len % M1_CRYPTO_AES_BLOCK_SIZE != 0)
		return 0;

	memcpy(iv, buf, M1_CRYPTO_IV_SIZE);
	AES256_init_ctx(&ctx, key);
	AES_ctx_set_iv(&ctx, iv);
	AES_CBC_decrypt_buffer(&ctx, buf + M1_CRYPTO_IV_SIZE, ct_len);
	memmove(buf, buf + M1_CRYPTO_IV_SIZE, ct_len);

	pad_byte = buf[ct_len - 1];
	if (pad_byte == 0 || pad_byte > M1_CRYPTO_AES_BLOCK_SIZE)
	{
		memset(&ctx, 0, sizeof(ctx));
		return 0;
	}
	for (uint32_t i = 0; i < pad_byte; i++)
	{
		if (buf[ct_len - 1 - i] != pad_byte)
		{
			memset(&ctx, 0, sizeof(ctx));
			return 0;
		}
	}

	plaintext_len = ct_len - pad_byte;
	memset(&ctx, 0, sizeof(ctx));
	return plaintext_len;
}

uint32_t m1_crypto_decrypt(uint8_t *buf, uint32_t total_len)
{
	uint8_t key[M1_CRYPTO_AES_KEY_SIZE];
	uint32_t plaintext_len;

	m1_crypto_derive_key(key);
	plaintext_len = m1_crypto_decrypt_with_key(buf, total_len, key);
	memset(key, 0, sizeof(key));
	return plaintext_len;
}
