/* See COPYING.txt for license details. */

#include "unity.h"
#include "midi_clock.h"
#include "midi_voice.h"
#include <limits.h>

void setUp(void) { }
void tearDown(void) { }

static void test_voice_tracks_channel_and_pitch_independently(void)
{
    midi_voice_t voice;
    midi_voice_init(&voice);
    midi_voice_note_on(&voice, 0, 60);
    midi_voice_note_on(&voice, 1, 60);
    TEST_ASSERT_EQUAL_UINT8(60, midi_voice_current_note(&voice));

    midi_voice_note_off(&voice, 0, 60);
    TEST_ASSERT_EQUAL_UINT8(60, midi_voice_current_note(&voice));
    TEST_ASSERT_EQUAL_UINT16(188, voice.current);

    midi_voice_note_off(&voice, 0, 60);
    TEST_ASSERT_EQUAL_UINT16(188, voice.current);
    midi_voice_note_off(&voice, 1, 60);
    TEST_ASSERT_EQUAL_UINT16(MIDI_VOICE_NONE, voice.current);
}

static void test_voice_duplicate_notes_require_matching_release_count(void)
{
    midi_voice_t voice;
    midi_voice_init(&voice);
    midi_voice_note_on(&voice, 2, 64);
    midi_voice_note_on(&voice, 2, 64);
    midi_voice_note_off(&voice, 2, 64);
    TEST_ASSERT_EQUAL_UINT8(64, midi_voice_current_note(&voice));
    midi_voice_note_off(&voice, 2, 64);
    TEST_ASSERT_EQUAL_UINT16(MIDI_VOICE_NONE, voice.current);
}

static void test_voice_falls_back_to_an_active_pair(void)
{
    midi_voice_t voice;
    midi_voice_init(&voice);
    midi_voice_note_on(&voice, 0, 60);
    midi_voice_note_on(&voice, 3, 67);
    midi_voice_note_off(&voice, 3, 67);
    TEST_ASSERT_EQUAL_UINT8(60, midi_voice_current_note(&voice));
    TEST_ASSERT_EQUAL_UINT16(60, voice.current);
}

static void test_clock_tracks_elapsed_and_excludes_pause_time(void)
{
    midi_clock_t clock;
    midi_clock_init(&clock, 1000);
    TEST_ASSERT_EQUAL_UINT64(250000, midi_clock_read_us(&clock, 1250));
    midi_clock_set_paused(&clock, true, 1300);
    TEST_ASSERT_EQUAL_UINT64(300000, midi_clock_read_us(&clock, 5000));
    midi_clock_set_paused(&clock, true, 6000);
    TEST_ASSERT_EQUAL_UINT64(300000, midi_clock_read_us(&clock, 6000));
    midi_clock_set_paused(&clock, false, 6000);
    TEST_ASSERT_EQUAL_UINT64(300000, midi_clock_read_us(&clock, 6000));
    TEST_ASSERT_EQUAL_UINT64(301000, midi_clock_read_us(&clock, 6001));
}

static void test_clock_handles_tick_wraparound(void)
{
    midi_clock_t clock;
    midi_clock_init(&clock, UINT32_MAX - 49U);
    TEST_ASSERT_EQUAL_UINT64(74000, midi_clock_read_us(&clock, 24));
    midi_clock_set_paused(&clock, true, 49);
    midi_clock_set_paused(&clock, false, 99);
    TEST_ASSERT_EQUAL_UINT64(99000, midi_clock_read_us(&clock, 99));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_voice_tracks_channel_and_pitch_independently);
    RUN_TEST(test_voice_duplicate_notes_require_matching_release_count);
    RUN_TEST(test_voice_falls_back_to_an_active_pair);
    RUN_TEST(test_clock_tracks_elapsed_and_excludes_pause_time);
    RUN_TEST(test_clock_handles_tick_wraparound);
    return UNITY_END();
}
