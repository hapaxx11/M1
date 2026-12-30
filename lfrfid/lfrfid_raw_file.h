/* See COPYING.txt for license details. */

#ifndef LFRFID_RAW_FILE_H_
#define LFRFID_RAW_FILE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LFRFID_RAW_FILE_MAGIC       0x4C464952UL
#define LFRFID_RAW_FILE_VERSION     1UL
#define LFRFID_RAW_FILE_HEADER_SIZE 20U
#define LFRFID_RAW_VARINT_MAX_SIZE  5U
#define LFRFID_RAW_PAIR_MAX_SIZE    10U
#define LFRFID_RAW_BUFFER_CAP       8192UL
#define LFRFID_RAW_BANK_PULSES      3600U

typedef struct {
    float frequency;
    float duty_cycle;
    uint32_t max_buffer_size;
} lfrfid_raw_header_t;

size_t lfrfid_raw_header_encode(const lfrfid_raw_header_t *header,
                                uint8_t out[LFRFID_RAW_FILE_HEADER_SIZE]);
bool lfrfid_raw_header_decode(lfrfid_raw_header_t *header,
                              const uint8_t *data, size_t length);

size_t lfrfid_raw_varint_encode(uint32_t value,
                                uint8_t out[LFRFID_RAW_VARINT_MAX_SIZE]);
bool lfrfid_raw_varint_decode(const uint8_t *data, size_t length,
                              uint32_t *value, size_t *used);

bool lfrfid_raw_pair_encode(bool level, uint32_t duration,
                            uint8_t out[LFRFID_RAW_PAIR_MAX_SIZE], size_t *length);
bool lfrfid_raw_pair_decode(const uint8_t *data, size_t length,
                            bool *level, uint32_t *duration, size_t *used);

typedef bool (*lfrfid_raw_pulse_callback_t)(bool level, uint32_t duration, void *context);

bool lfrfid_raw_chunk_decode(const uint8_t *data, size_t length,
                             lfrfid_raw_pulse_callback_t callback, void *context);

typedef struct {
    uint8_t pending[LFRFID_RAW_PAIR_MAX_SIZE];
    size_t pending_len;
    uint32_t pulse_count;
} lfrfid_raw_stream_t;

void lfrfid_raw_stream_init(lfrfid_raw_stream_t *stream);
bool lfrfid_raw_stream_push(lfrfid_raw_stream_t *stream, const uint8_t *data, size_t length,
                            lfrfid_raw_pulse_callback_t callback, void *context);
bool lfrfid_raw_stream_finish(const lfrfid_raw_stream_t *stream);

#endif /* LFRFID_RAW_FILE_H_ */
