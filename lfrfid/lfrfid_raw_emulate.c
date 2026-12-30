/* See COPYING.txt for license details. */

#include "lfrfid_raw_emulate.h"

#include <stdlib.h>
#include <string.h>

#include "app_freertos.h"
#include "ff.h"
#include "stm32h5xx_hal.h"
#include "lfrfid.h"
#include "lfrfid_hal.h"
#include "m1_tasks.h"

typedef struct {
    FIL file;
    Encoded_Data_t *base;
    uint8_t *chunk;
    uint32_t chunk_size;
    uint32_t chunk_pair_offset;
    uint32_t max_buffer_size;
    uint32_t total_pulses;
    volatile uint16_t bank_len[2];
    volatile uint8_t ready;
    volatile uint8_t active_bank;
    volatile bool active;
    volatile bool refill_pending;
    bool need_rewind;
    bool have_chunk;
    bool opened;
    bool eof;
    bool error;
} lfrfid_raw_player_t;

static lfrfid_raw_player_t s_player;
static const Encoded_Data_t raw_idle[] = {{0x00040000UL, 100U}};

static Encoded_Data_t *raw_bank(uint8_t bank)
{
    return s_player.base + bank * LFRFID_RAW_BANK_PULSES;
}

static uint32_t raw_chunk_size(const uint8_t data[4])
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static bool raw_count_pulse(bool level, uint32_t duration, void *context)
{
    (void)level;
    if (duration == 0 || duration > UINT16_MAX) return false;
    uint32_t *count = context;
    (*count)++;
    return true;
}

static bool raw_wave_append(bool level, uint32_t duration, void *context)
{
    EncodedTx_Data_t *wave = context;
    if (!wave || !wave->data || wave->length >= LFRFID_RAW_BANK_PULSES ||
        duration == 0 || duration > UINT16_MAX)
        return false;
    wave->data[wave->length].bsrr = level ? 0x00000004UL : 0x00040000UL;
    wave->data[wave->length].time_us = (uint16_t)duration;
    wave->length++;
    return true;
}

typedef struct {
    EncodedTx_Data_t *wave;
    uint32_t skip;
} raw_wave_range_t;

static bool raw_wave_append_range(bool level, uint32_t duration, void *context)
{
    raw_wave_range_t *range = context;
    if (range->skip > 0) {
        range->skip--;
        return true;
    }
    return raw_wave_append(level, duration, range->wave);
}

static bool raw_read_chunk(void)
{
    if (s_player.have_chunk) return true;
    if (s_player.eof || s_player.error) return false;

    UINT bytes_read = 0;
    uint8_t encoded_size[4];
    if (f_read(&s_player.file, encoded_size, sizeof(encoded_size), &bytes_read) != FR_OK) {
        s_player.error = true;
    } else if (bytes_read == 0) {
        s_player.eof = true;
    } else if (bytes_read != sizeof(encoded_size)) {
        s_player.error = true;
    } else {
        uint32_t size = raw_chunk_size(encoded_size);
        if (size == 0 || size > s_player.max_buffer_size ||
            f_read(&s_player.file, s_player.chunk, size, &bytes_read) != FR_OK ||
            bytes_read != size) {
            s_player.error = true;
        } else {
            s_player.chunk_size = size;
            s_player.chunk_pair_offset = 0;
            s_player.have_chunk = true;
            return true;
        }
    }
    return false;
}

static bool raw_fill_bank(uint8_t bank)
{
    if (s_player.active && bank == s_player.active_bank) return false;
    EncodedTx_Data_t wave = {.data = raw_bank(bank), .length = 0};

    while (!s_player.eof && !s_player.error && wave.length < LFRFID_RAW_BANK_PULSES) {
        if (!raw_read_chunk()) break;
        uint32_t pairs = 0;
        if (!lfrfid_raw_chunk_decode(s_player.chunk, s_player.chunk_size,
                                     raw_count_pulse, &pairs) || pairs == 0) {
            s_player.error = true;
            break;
        }
        uint32_t remaining = pairs - s_player.chunk_pair_offset;
        uint32_t available = LFRFID_RAW_BANK_PULSES - wave.length;
        raw_wave_range_t range = {.wave = &wave, .skip = s_player.chunk_pair_offset};
        uint16_t before = wave.length;
        bool complete = remaining <= available;
        bool decoded = lfrfid_raw_chunk_decode(s_player.chunk, s_player.chunk_size,
                                               raw_wave_append_range, &range);
        if ((complete && !decoded) || (!complete && wave.length != LFRFID_RAW_BANK_PULSES)) {
            s_player.error = true;
            break;
        }
        if (complete) {
            s_player.have_chunk = false;
            s_player.chunk_pair_offset = 0;
        } else {
            s_player.chunk_pair_offset += wave.length - before;
        }
    }

    if (s_player.error || wave.length == 0) return false;
    s_player.bank_len[bank] = wave.length;
    s_player.ready |= (uint8_t)(1U << bank);
    return true;
}

void lfrfid_raw_emulate_stop(void)
{
    Encoded_Data_t *base = s_player.base ? s_player.base : lfrfid_encoded_data.data;
    s_player.active = false;
    s_player.ready = 0;
    if (s_player.opened) f_close(&s_player.file);
    free(s_player.chunk);
    memset(&s_player, 0, sizeof(s_player));
    lfrfid_encoded_data.data = base;
    lfrfid_encoded_data.length = 0;
    lfrfid_encoded_data.index = 0;
}

bool lfrfid_raw_emulate_load(const char *path, lfrfid_raw_header_t *header,
                             uint32_t *pulse_count)
{
    lfrfid_raw_emulate_stop();
    s_player.base = lfrfid_encoded_data.data;
    bool ok = path && lfrfid_encoded_data.data &&
              f_open(&s_player.file, path, FA_READ) == FR_OK;
    s_player.opened = ok;
    uint8_t encoded_header[LFRFID_RAW_FILE_HEADER_SIZE];
    UINT bytes_read = 0;
    lfrfid_raw_header_t decoded;
    if (ok) {
        ok = f_read(&s_player.file, encoded_header, sizeof(encoded_header), &bytes_read) == FR_OK &&
             bytes_read == sizeof(encoded_header) &&
             lfrfid_raw_header_decode(&decoded, encoded_header, sizeof(encoded_header));
    }
    if (ok) {
        s_player.max_buffer_size = decoded.max_buffer_size;
        s_player.chunk = malloc(decoded.max_buffer_size);
        ok = s_player.chunk != NULL;
    }

    uint32_t scanned_pulses = 0;
    while (ok && raw_read_chunk()) {
        ok = lfrfid_raw_chunk_decode(s_player.chunk, s_player.chunk_size,
                                     raw_count_pulse, &scanned_pulses);
        s_player.have_chunk = false;
    }
    if (ok) ok = s_player.eof && !s_player.error && scanned_pulses > 0;
    if (ok) {
        s_player.total_pulses = scanned_pulses;
        s_player.eof = false;
        s_player.need_rewind = false;
        ok = f_lseek(&s_player.file, LFRFID_RAW_FILE_HEADER_SIZE) == FR_OK &&
             raw_fill_bank(0);
        if (ok) raw_fill_bank(1);
    }
    if (!ok) {
        lfrfid_raw_emulate_stop();
        return false;
    }

    s_player.active_bank = 0;
    s_player.active = true;
    s_player.refill_pending = false;
    lfrfid_encoded_data.data = raw_bank(0);
    lfrfid_encoded_data.length = s_player.bank_len[0];
    lfrfid_encoded_data.index = 0;
    if (header) *header = decoded;
    if (pulse_count) *pulse_count = s_player.total_pulses;
    return true;
}

static void raw_refill_notify(void)
{
    if (s_player.refill_pending) return;
    s_player.refill_pending = true;
    BaseType_t wake = pdFALSE;
    S_M1_Main_Q_t item = {.q_evt_type = Q_EVENT_UI_LFRFID_RAW_REFILL};
    if (xQueueSendFromISR(lfrfid_q_hdl, &item, &wake) != pdTRUE)
        s_player.refill_pending = false;
    portYIELD_FROM_ISR(wake);
}

bool lfrfid_raw_emulate_advance(void)
{
    if (!s_player.active) return false;
    uint8_t next = s_player.active_bank ^ 1U;
    if (s_player.ready & (1U << next)) {
        uint8_t previous = s_player.active_bank;
        s_player.ready &= ~(1U << previous);
        s_player.ready &= ~(1U << next);
        s_player.active_bank = next;
        lfrfid_encoded_data.data = raw_bank(next);
        lfrfid_encoded_data.length = s_player.bank_len[next];
        raw_refill_notify();
        return true;
    }
    if (s_player.eof && s_player.bank_len[s_player.active_bank] == s_player.total_pulses)
        return true;
    if (s_player.eof) s_player.need_rewind = true;
    lfrfid_encoded_data.data = (Encoded_Data_t *)raw_idle;
    lfrfid_encoded_data.length = 1U;
    raw_refill_notify();
    return true;
}

void lfrfid_raw_emulate_refill(void)
{
    if (!s_player.active) return;
    s_player.refill_pending = false;
    if (s_player.need_rewind) {
        s_player.need_rewind = false;
        s_player.eof = false;
        if (f_lseek(&s_player.file, LFRFID_RAW_FILE_HEADER_SIZE) != FR_OK) {
            s_player.error = true;
            return;
        }
    }
    uint8_t bank = s_player.active_bank ^ 1U;
    if (!(s_player.ready & (1U << bank))) raw_fill_bank(bank);
}
