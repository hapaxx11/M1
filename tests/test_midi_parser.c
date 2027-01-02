/* See COPYING.txt for license details. */

#include "unity.h"
#include "midi_parser.h"
#include <string.h>

void setUp(void) { }
void tearDown(void) { }

static const uint8_t simple_song[] = {
    'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0x01,0xE0,
    'M','T','r','k', 0,0,0,20,
    0x00,0xFF,0x51,0x03,0x07,0xA1,0x20,
    0x00,0x90,0x3C,0x40,
    0x81,0x00,0x80,0x3C,0x40,
    0x00,0xFF,0x2F,0x00,
};

static const uint8_t running_song[] = {
    'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0x01,0xE0,
    'M','T','r','k', 0,0,0,17,
    0x00,0x90,0x3C,0x40,
    0x00,0x3E,0x40,
    0x00,0x3C,0x00,
    0x00,0x3E,0x00,
    0x00,0xFF,0x2F,0x00,
};

static const uint8_t multi_track_song[] = {
    'M','T','h','d', 0,0,0,6, 0,1, 0,2, 0x01,0xE0,
    'M','T','r','k', 0,0,0,19,
    0x00,0xFF,0x51,0x03,0x07,0xA1,0x20,
    0x83,0x60,0xFF,0x51,0x03,0x03,0xD0,0x90,
    0x00,0xFF,0x2F,0x00,
    'M','T','r','k', 0,0,0,20,
    0x00,0x90,0x40,0x40,
    0x83,0x60,0x40,0x00,
    0x83,0x60,0x90,0x42,0x40,
    0x00,0x42,0x00,
    0x00,0xFF,0x2F,0x00,
};

static const uint8_t same_tick_tempo_song[] = {
    'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0x01,0xE0,
    'M','T','r','k', 0,0,0,18,
    0x00,0xFF,0x51,0x03,0x07,0xA1,0x20,
    0x00,0xFF,0x51,0x03,0x03,0xD0,0x90,
    0x00,0xFF,0x2F,0x00,
};

static const uint8_t sysex_meta_song[] = {
    'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0x01,0xE0,
    'M','T','r','k', 0,0,0,28,
    0x00,0xF0,0x03,0x01,0x02,0x03,
    0x00,0x90,0x3C,0x40,
    0x00,0xFF,0x01,0x01,0x41,
    0x00,0x80,0x3C,0x00,
    0x00,0xF7,0x02,0x01,0x02,
    0x00,0xFF,0x2F,0x00,
};

static void assert_scan(const uint8_t *data, size_t size,
                        uint32_t events, uint32_t notes)
{
    midi_song_info_t info;
    TEST_ASSERT_TRUE(midi_file_scan(data, size, &info));
    TEST_ASSERT_EQUAL_UINT32(events, info.event_count);
    TEST_ASSERT_EQUAL_UINT32(notes, info.note_count);
}

static void assert_parse(const uint8_t *data, size_t size,
                         midi_event_t *events, uint32_t capacity,
                         midi_song_info_t *info)
{
    TEST_ASSERT_TRUE(midi_file_scan(data, size, info));
    TEST_ASSERT_TRUE(midi_file_parse(data, size, events, capacity, info));
}

static void test_simple_song_scan_and_parse(void)
{
    midi_event_t events[3];
    midi_song_info_t info;
    assert_parse(simple_song, sizeof(simple_song), events, 3, &info);
    TEST_ASSERT_EQUAL_UINT8(0, info.format);
    TEST_ASSERT_EQUAL_UINT8(1, info.track_count);
    TEST_ASSERT_EQUAL_UINT16(480, info.division);
    TEST_ASSERT_EQUAL_UINT32(3, info.event_count);
    TEST_ASSERT_EQUAL_UINT32(1, info.note_count);
    TEST_ASSERT_EQUAL_UINT32(128, info.duration_ticks);
    TEST_ASSERT_EQUAL_UINT32(133, info.duration_ms);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_TEMPO, events[0].type);
    TEST_ASSERT_EQUAL_UINT32(500000, events[0].value);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_ON, events[1].type);
    TEST_ASSERT_EQUAL_UINT8(60, events[1].note);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_OFF, events[2].type);
    TEST_ASSERT_EQUAL_UINT32(128, events[2].tick);
}

static void test_running_status_and_zero_velocity_note_off(void)
{
    midi_event_t events[4];
    midi_song_info_t info;
    assert_parse(running_song, sizeof(running_song), events, 4, &info);
    TEST_ASSERT_EQUAL_UINT32(2, info.note_count);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_ON, events[0].type);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_ON, events[1].type);
    TEST_ASSERT_EQUAL_UINT8(60, events[0].note);
    TEST_ASSERT_EQUAL_UINT8(62, events[1].note);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_OFF, events[2].type);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_OFF, events[3].type);
    TEST_ASSERT_EQUAL_UINT8(62, events[3].note);
}

static void test_multi_track_sort_and_tempo_duration(void)
{
    midi_event_t events[6];
    midi_song_info_t info;
    assert_parse(multi_track_song, sizeof(multi_track_song), events, 6, &info);
    TEST_ASSERT_EQUAL_UINT8(1, info.format);
    TEST_ASSERT_EQUAL_UINT8(2, info.track_count);
    TEST_ASSERT_EQUAL_UINT32(2, info.note_count);
    TEST_ASSERT_EQUAL_UINT32(960, info.duration_ticks);
    TEST_ASSERT_EQUAL_UINT32(750, info.duration_ms);
    TEST_ASSERT_EQUAL_UINT32(0, events[0].tick);
    TEST_ASSERT_EQUAL_UINT32(0, events[1].tick);
    TEST_ASSERT_EQUAL_UINT32(480, events[2].tick);
    TEST_ASSERT_EQUAL_UINT32(480, events[3].tick);
    TEST_ASSERT_EQUAL_UINT32(960, events[4].tick);
    TEST_ASSERT_EQUAL_UINT32(960, events[5].tick);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_TEMPO, events[2].type);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_OFF, events[3].type);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_ON, events[4].type);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_OFF, events[5].type);
}

static void test_sysex_and_meta_allow_fresh_channel_status(void)
{
    midi_event_t events[2];
    midi_song_info_t info;
    assert_parse(sysex_meta_song, sizeof(sysex_meta_song), events, 2, &info);
    TEST_ASSERT_EQUAL_UINT32(1, info.note_count);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_ON, events[0].type);
    TEST_ASSERT_EQUAL_UINT8(MIDI_EVENT_NOTE_OFF, events[1].type);
}

static void test_same_tick_events_keep_source_order(void)
{
    midi_event_t events[2];
    midi_song_info_t info;
    assert_parse(same_tick_tempo_song, sizeof(same_tick_tempo_song), events, 2, &info);
    TEST_ASSERT_EQUAL_UINT32(500000, events[0].value);
    TEST_ASSERT_EQUAL_UINT32(250000, events[1].value);
    TEST_ASSERT_EQUAL_UINT32(0, events[0].order);
    TEST_ASSERT_EQUAL_UINT32(1, events[1].order);
}

static void test_meta_and_sysex_cancel_running_status(void)
{
    uint8_t data[sizeof(sysex_meta_song)];
    midi_song_info_t info;
    memcpy(data, sysex_meta_song, sizeof(data));
    data[29] = 0x3C;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
    memcpy(data, sysex_meta_song, sizeof(data));
    data[38] = 0x3C;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
}

static void test_end_of_track_is_required_at_chunk_boundary(void)
{
    uint8_t data[sizeof(simple_song) + 1];
    midi_song_info_t info;
    memcpy(data, simple_song, sizeof(simple_song));
    data[21] = 16;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(simple_song) - 4, &info));

    memcpy(data, simple_song, 29);
    memcpy(data + 29, simple_song + 38, 4);
    memcpy(data + 33, simple_song + 29, 9);
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(simple_song), &info));

    memcpy(data, simple_song, sizeof(simple_song));
    data[21] = 21;
    data[41] = 1;
    data[42] = 0;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(simple_song) + 1, &info));
}

static void test_unknown_chunks_are_skipped(void)
{
    uint8_t data[sizeof(simple_song) + 12];
    memcpy(data, simple_song, 14);
    memcpy(data + 14, "LIST", 4);
    memset(data + 18, 0, 4);
    data[21] = 4;
    memcpy(data + 22, "test", 4);
    memcpy(data + 26, simple_song + 14, sizeof(simple_song) - 14);
    assert_scan(data, sizeof(data), 3, 1);
}

static void test_parse_rejects_insufficient_capacity(void)
{
    midi_event_t events[1];
    midi_song_info_t info;
    TEST_ASSERT_FALSE(midi_file_parse(simple_song, sizeof(simple_song),
                                      events, 1, &info));
}

static void test_empty_track_has_zero_duration(void)
{
    const uint8_t data[] = {
        'M','T','h','d', 0,0,0,6, 0,0, 0,1, 0x01,0xE0,
        'M','T','r','k', 0,0,0,4, 0x00,0xFF,0x2F,0x00,
    };
    midi_event_t events[1];
    midi_song_info_t info;
    assert_parse(data, sizeof(data), events, 1, &info);
    TEST_ASSERT_EQUAL_UINT32(0, info.event_count);
    TEST_ASSERT_EQUAL_UINT32(0, info.duration_ms);
}

static void test_rejects_bad_header_and_format(void)
{
    uint8_t data[sizeof(simple_song)];
    memcpy(data, simple_song, sizeof(data));
    midi_song_info_t info;
    data[3] = 'X';
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
    memcpy(data, simple_song, sizeof(data));
    data[9] = 2;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
    memcpy(data, simple_song, sizeof(data));
    data[11] = 2;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
    memcpy(data, simple_song, sizeof(data));
    data[8] = 1;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
    memcpy(data, simple_song, sizeof(data));
    data[12] = data[13] = 0;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
    memcpy(data, simple_song, sizeof(data));
    data[12] = 0x80;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
}

static void test_rejects_truncated_track_and_bad_chunk_length(void)
{
    uint8_t data[sizeof(simple_song)];
    memcpy(data, simple_song, sizeof(data));
    midi_song_info_t info;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data) - 1, &info));
    data[21] = 0x7F;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
}

static void test_rejects_invalid_running_status_and_tempo(void)
{
    uint8_t running_data[sizeof(running_song)];
    uint8_t tempo_data[sizeof(simple_song)];
    uint8_t short_tempo[sizeof(simple_song) - 1];
    midi_song_info_t info;
    memcpy(running_data, running_song, sizeof(running_data));
    running_data[23] = 0;
    TEST_ASSERT_FALSE(midi_file_scan(running_data, sizeof(running_data), &info));

    memcpy(short_tempo, simple_song, 28);
    memcpy(short_tempo + 28, simple_song + 29, sizeof(simple_song) - 29);
    short_tempo[21] = 19;
    short_tempo[25] = 2;
    TEST_ASSERT_FALSE(midi_file_scan(short_tempo, sizeof(short_tempo), &info));

    memcpy(tempo_data, simple_song, sizeof(tempo_data));
    tempo_data[26] = tempo_data[27] = tempo_data[28] = 0;
    TEST_ASSERT_FALSE(midi_file_scan(tempo_data, sizeof(tempo_data), &info));
}

static void test_rejects_unterminated_varlen(void)
{
    uint8_t data[sizeof(simple_song)];
    memcpy(data, simple_song, sizeof(data));
    midi_song_info_t info;
    data[22] = data[23] = data[24] = data[25] = 0x80;
    TEST_ASSERT_FALSE(midi_file_scan(data, sizeof(data), &info));
}

static void test_truncated_and_mutated_inputs_stay_bounded(void)
{
    uint8_t data[sizeof(simple_song)];
    midi_event_t events[8];
    midi_song_info_t info;
    for (size_t length = 0; length <= sizeof(simple_song); length++) {
        if (midi_file_scan(simple_song, length, &info) && info.event_count <= 8)
            midi_file_parse(simple_song, length, events, 8, &info);
    }
    for (size_t i = 0; i < sizeof(simple_song); i++) {
        memcpy(data, simple_song, sizeof(data));
        data[i] ^= 0x80U;
        if (midi_file_scan(data, sizeof(data), &info) && info.event_count <= 8)
            midi_file_parse(data, sizeof(data), events, 8, &info);
    }
}

static void test_tick_timing(void)
{
    TEST_ASSERT_EQUAL_UINT64(500000, midi_ticks_to_us(480, 480, 500000));
    TEST_ASSERT_EQUAL_UINT64(250000, midi_ticks_to_us(240, 480, 500000));
    TEST_ASSERT_EQUAL_UINT64(1000000, midi_ticks_to_us(480, 480, 1000000));
    TEST_ASSERT_EQUAL_UINT64(0, midi_ticks_to_us(480, 0, 500000));
}

static void test_octave_transpose_clamps_to_midi_range(void)
{
    TEST_ASSERT_EQUAL_UINT8(72, midi_transpose_note(60, 1));
    TEST_ASSERT_EQUAL_UINT8(48, midi_transpose_note(60, -1));
    TEST_ASSERT_EQUAL_UINT8(0, midi_transpose_note(0, -1));
    TEST_ASSERT_EQUAL_UINT8(127, midi_transpose_note(127, 1));
}

static void test_midi_note_to_fmf_semitone_is_octave_correct(void)
{
    TEST_ASSERT_EQUAL_UINT8(57, midi_note_to_fmf_semitone(69));
    TEST_ASSERT_EQUAL_UINT8(48, midi_note_to_fmf_semitone(60));
    TEST_ASSERT_EQUAL_UINT8(0, midi_note_to_fmf_semitone(0));
    TEST_ASSERT_EQUAL_UINT8(0, midi_note_to_fmf_semitone(11));
    TEST_ASSERT_EQUAL_UINT8(115, midi_note_to_fmf_semitone(127));
}

static void test_note_names_use_midi_octave_numbers(void)
{
    char name[5];
    midi_note_name(0, 0, name);
    TEST_ASSERT_EQUAL_STRING("C-1", name);
    midi_note_name(60, 0, name);
    TEST_ASSERT_EQUAL_STRING("C4", name);
    midi_note_name(61, 0, name);
    TEST_ASSERT_EQUAL_STRING("C#4", name);
    midi_note_name(60, 1, name);
    TEST_ASSERT_EQUAL_STRING("C5", name);
    midi_note_name(127, 0, name);
    TEST_ASSERT_EQUAL_STRING("G9", name);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_simple_song_scan_and_parse);
    RUN_TEST(test_running_status_and_zero_velocity_note_off);
    RUN_TEST(test_multi_track_sort_and_tempo_duration);
    RUN_TEST(test_sysex_and_meta_allow_fresh_channel_status);
    RUN_TEST(test_same_tick_events_keep_source_order);
    RUN_TEST(test_meta_and_sysex_cancel_running_status);
    RUN_TEST(test_end_of_track_is_required_at_chunk_boundary);
    RUN_TEST(test_unknown_chunks_are_skipped);
    RUN_TEST(test_parse_rejects_insufficient_capacity);
    RUN_TEST(test_empty_track_has_zero_duration);
    RUN_TEST(test_rejects_bad_header_and_format);
    RUN_TEST(test_rejects_truncated_track_and_bad_chunk_length);
    RUN_TEST(test_rejects_invalid_running_status_and_tempo);
    RUN_TEST(test_rejects_unterminated_varlen);
    RUN_TEST(test_truncated_and_mutated_inputs_stay_bounded);
    RUN_TEST(test_tick_timing);
    RUN_TEST(test_octave_transpose_clamps_to_midi_range);
    RUN_TEST(test_midi_note_to_fmf_semitone_is_octave_correct);
    RUN_TEST(test_note_names_use_midi_octave_numbers);
    return UNITY_END();
}
