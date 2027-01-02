/* See COPYING.txt for license details. */

#include "midi_parser.h"
#include <limits.h>
#include <string.h>

typedef struct {
    midi_event_t *events;
    uint32_t capacity;
    uint32_t order;
    midi_song_info_t *info;
} midi_output_t;

typedef struct {
    const uint8_t *data;
    size_t position;
    size_t end;
} midi_track_reader_t;

static bool midi_match4(const uint8_t *data, const char expected[4])
{
    for (uint8_t i = 0; i < 4; i++) {
        if (data[i] != (uint8_t)expected[i])
            return false;
    }
    return true;
}

static uint16_t midi_read_be16(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

static uint32_t midi_read_be32(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
           ((uint32_t)data[2] << 8) | data[3];
}

static bool midi_read_byte(midi_track_reader_t *reader, uint8_t *value)
{
    if (reader->position >= reader->end)
        return false;
    *value = reader->data[reader->position++];
    return true;
}

static bool midi_read_data_byte(midi_track_reader_t *reader, uint8_t *value)
{
    return midi_read_byte(reader, value) && *value < 0x80U;
}

static bool midi_read_varlen(midi_track_reader_t *reader, uint32_t *value)
{
    uint8_t byte = 0;
    *value = 0;
    for (uint8_t i = 0; i < 4; i++) {
        if (!midi_read_byte(reader, &byte))
            return false;
        if (*value > (0x0FFFFFFFUL >> 7))
            return false;
        *value = (*value << 7) | (byte & 0x7FU);
        if ((byte & 0x80U) == 0)
            return true;
    }
    return false;
}

static bool midi_emit(midi_output_t *output, uint32_t tick, uint8_t type,
                      uint8_t channel, uint8_t note, uint8_t velocity,
                      uint32_t value)
{
    uint32_t index = output->info->event_count;
    if ((output->order & 0x00FFFFFFUL) == 0x00FFFFFFUL)
        return false;
    if (output->events) {
        if (index >= output->capacity)
            return false;
        midi_event_t *event = &output->events[index];
        event->tick = tick;
        event->order = output->order;
        event->value = value;
        event->type = type;
        event->channel = channel;
        event->note = note;
        event->velocity = velocity;
    }
    output->order++;
    output->info->event_count = index + 1;
    if (type == MIDI_EVENT_NOTE_ON)
        output->info->note_count++;
    return true;
}

static bool midi_skip(midi_track_reader_t *reader, uint32_t length)
{
    if ((size_t)length > reader->end - reader->position)
        return false;
    reader->position += length;
    return true;
}

static bool midi_parse_track(const uint8_t *data, size_t size,
                             midi_output_t *output)
{
    midi_track_reader_t reader = {data, 0, size};
    uint32_t tick = 0;
    uint8_t running_status = 0;
    bool end_of_track = false;

    while (reader.position < reader.end) {
        uint32_t delta = 0;
        uint8_t first = 0;
        uint8_t status = 0;
        uint8_t data1 = 0;
        if (!midi_read_varlen(&reader, &delta) ||
            UINT32_MAX - tick < delta ||
            !midi_read_byte(&reader, &first))
            return false;
        tick += delta;

        if (first & 0x80U) {
            status = first;
        } else {
            if (running_status == 0)
                return false;
            status = running_status;
            data1 = first;
        }

        if (status < 0xF0U) {
            uint8_t data2 = 0;
            uint8_t kind = status & 0xF0U;
            uint8_t length = (kind == 0xC0U || kind == 0xD0U) ? 1 : 2;
            running_status = status;
            if ((first & 0x80U) && !midi_read_data_byte(&reader, &data1))
                return false;
            if (length == 2 && !midi_read_data_byte(&reader, &data2))
                return false;
            if (kind == 0x80U || kind == 0x90U) {
                midi_event_type_t type =
                    (kind == 0x90U && data2 != 0) ? MIDI_EVENT_NOTE_ON : MIDI_EVENT_NOTE_OFF;
                if (!midi_emit(output, tick, type, status & 0x0FU,
                               data1, data2, 0))
                    return false;
            }
            continue;
        }

        if (status == 0xFFU) {
            uint8_t meta_type = 0;
            uint32_t length = 0;
            running_status = 0;
            if (!midi_read_byte(&reader, &meta_type) ||
                !midi_read_varlen(&reader, &length) ||
                (size_t)length > reader.end - reader.position)
                return false;
            if (meta_type == 0x51U) {
                if (length != 3)
                    return false;
                uint32_t tempo = ((uint32_t)reader.data[reader.position] << 16) |
                                 ((uint32_t)reader.data[reader.position + 1] << 8) |
                                 reader.data[reader.position + 2];
                if (tempo == 0 || !midi_emit(output, tick, MIDI_EVENT_TEMPO,
                                             0, 0, 0, tempo))
                    return false;
            }
            if (meta_type == 0x2FU) {
                if (length != 0 || reader.position != reader.end)
                    return false;
                end_of_track = true;
            }
            reader.position += length;
            continue;
        }

        if (status == 0xF0U || status == 0xF7U) {
            uint32_t length = 0;
            running_status = 0;
            if (!midi_read_varlen(&reader, &length) || !midi_skip(&reader, length))
                return false;
            continue;
        }

        uint8_t length;
        if (status == 0xF1U || status == 0xF3U)
            length = 1;
        else if (status == 0xF2U)
            length = 2;
        else if (status == 0xF6U)
            length = 0;
        else
            return false;
        running_status = 0;
        for (uint8_t i = 0; i < length; i++) {
            if (!midi_read_data_byte(&reader, &data1))
                return false;
        }
    }

    if (!end_of_track)
        return false;
    if (tick > output->info->duration_ticks)
        output->info->duration_ticks = tick;
    return true;
}

static int midi_event_compare(const midi_event_t *a, const midi_event_t *b)
{
    if (a->tick != b->tick)
        return a->tick < b->tick ? -1 : 1;
    if (a->order != b->order)
        return a->order < b->order ? -1 : 1;
    return 0;
}

static void midi_event_swap(midi_event_t *a, midi_event_t *b)
{
    midi_event_t temporary = *a;
    *a = *b;
    *b = temporary;
}

static void midi_sift_down(midi_event_t *events, uint32_t root, uint32_t count)
{
    for (;;) {
        uint32_t child = root * 2U + 1U;
        if (child >= count)
            return;
        if (child + 1U < count &&
            midi_event_compare(&events[child], &events[child + 1U]) < 0)
            child++;
        if (midi_event_compare(&events[root], &events[child]) >= 0)
            return;
        midi_event_swap(&events[root], &events[child]);
        root = child;
    }
}

static void midi_sort_events(midi_event_t *events, uint32_t count)
{
    if (count < 2)
        return;
    for (uint32_t start = count / 2U; start > 0; start--)
        midi_sift_down(events, start - 1U, count);
    for (uint32_t end = count - 1U; end > 0; end--) {
        midi_event_swap(&events[0], &events[end]);
        midi_sift_down(events, 0, end);
    }
}

uint64_t midi_ticks_to_us(uint32_t ticks, uint16_t division, uint32_t tempo_us)
{
    if (division == 0)
        return 0;
    return ((uint64_t)ticks * tempo_us) / division;
}

static uint64_t midi_duration_us(const midi_event_t *events, uint32_t count,
                                 uint16_t division, uint32_t duration_ticks)
{
    uint64_t elapsed = 0;
    uint32_t tick = 0;
    uint32_t tempo = MIDI_DEFAULT_TEMPO_US;
    for (uint32_t i = 0; i < count; i++) {
        elapsed += midi_ticks_to_us(events[i].tick - tick, division, tempo);
        tick = events[i].tick;
        if (events[i].type == MIDI_EVENT_TEMPO)
            tempo = events[i].value;
    }
    if (duration_ticks > tick)
        elapsed += midi_ticks_to_us(duration_ticks - tick, division, tempo);
    return elapsed;
}

static bool midi_parse_pass(const uint8_t *data, size_t size,
                            midi_output_t *output)
{
    if (!data || !output || !output->info || size < 14 ||
        !midi_match4(data, "MThd"))
        return false;

    uint32_t header_length = midi_read_be32(data + 4);
    if (header_length < 6 || header_length > size - 8)
        return false;

    midi_song_info_t *info = output->info;
    uint16_t format = midi_read_be16(data + 8);
    uint16_t tracks = midi_read_be16(data + 10);
    uint16_t division = midi_read_be16(data + 12);
    if (format > 1 || tracks == 0 || tracks > UINT8_MAX ||
        (format == 0 && tracks != 1) || division == 0 || (division & 0x8000U))
        return false;
    memset(info, 0, sizeof(*info));
    info->format = (uint8_t)format;
    info->track_count = (uint8_t)tracks;
    info->division = division;

    size_t offset = 8U + header_length;
    for (uint16_t track = 0; track < tracks; track++) {
        while (offset + 8U <= size && !midi_match4(data + offset, "MTrk")) {
            uint32_t length = midi_read_be32(data + offset + 4U);
            offset += 8U;
            if ((size_t)length > size - offset)
                return false;
            offset += length;
        }
        if (offset + 8U > size)
            return false;
        uint32_t length = midi_read_be32(data + offset + 4U);
        offset += 8U;
        output->order = (uint32_t)track << 24;
        if ((size_t)length > size - offset ||
            !midi_parse_track(data + offset, length, output))
            return false;
        offset += length;
    }
    return true;
}

bool midi_file_scan(const uint8_t *data, size_t size, midi_song_info_t *info)
{
    midi_output_t output = {NULL, 0, 0, info};
    return midi_parse_pass(data, size, &output);
}

bool midi_file_parse(const uint8_t *data, size_t size,
                     midi_event_t *events, uint32_t capacity,
                     midi_song_info_t *info)
{
    if (!events)
        return false;
    midi_output_t output = {events, capacity, 0, info};
    if (!midi_parse_pass(data, size, &output))
        return false;
    midi_sort_events(events, info->event_count);
    uint64_t duration = midi_duration_us(events, info->event_count,
                                        info->division, info->duration_ticks);
    info->duration_ms = duration / 1000U > UINT32_MAX ? UINT32_MAX :
                        (uint32_t)(duration / 1000U);
    return true;
}

uint8_t midi_transpose_note(uint8_t note, int8_t octave)
{
    int16_t transposed = (int16_t)note + (int16_t)octave * 12;
    if (transposed < 0)
        return 0;
    if (transposed > 127)
        return 127;
    return (uint8_t)transposed;
}

uint8_t midi_note_to_fmf_semitone(uint8_t note)
{
    return note < 12U ? 0 : note - 12U;
}

void midi_note_name(uint8_t note, int8_t octave, char out[5])
{
    static const char names[12][3] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    static const char octaves[10] = {
        '0', '1', '2', '3', '4', '5', '6', '7', '8', '9'
    };
    uint8_t transposed = midi_transpose_note(note, octave);
    const char *name = names[transposed % 12U];
    uint8_t number = transposed / 12U;
    uint8_t position = 0;
    out[position++] = name[0];
    if (name[1])
        out[position++] = name[1];
    if (number == 0) {
        out[position++] = '-';
        out[position++] = '1';
    } else {
        out[position++] = octaves[number - 1U];
    }
    out[position] = '\0';
}
