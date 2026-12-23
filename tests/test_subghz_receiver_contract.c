/* See COPYING.txt for license details. */

#include "unity.h"
#include "subghz_radio_config.h"
#include "subghz_rx_edge_filter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M1_ROOT
#error "M1_ROOT must be defined by CMake"
#endif

static char *read_file(const char *relpath)
{
    char path[512];
    FILE *fp;
    long size;
    char *buf;

    snprintf(path, sizeof(path), "%s/%s", M1_ROOT, relpath);
    fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_END));
    size = ftell(fp);
    TEST_ASSERT_GREATER_THAN_INT(0, size);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_SET));
    buf = malloc((size_t)size + 1U);
    TEST_ASSERT_NOT_NULL(buf);
    TEST_ASSERT_EQUAL_size_t((size_t)size, fread(buf, 1U, (size_t)size, fp));
    buf[size] = '\0';
    fclose(fp);

    char *src = buf;
    char *dst = buf;
    while (*src != '\0')
    {
        if (*src != '\r')
            *dst++ = *src;
        src++;
    }
    *dst = '\0';
    return buf;
}

static char *slice_between(const char *content, const char *start, const char *end)
{
    const char *first = strstr(content, start);
    const char *last;
    char *slice;
    size_t len;

    TEST_ASSERT_NOT_NULL_MESSAGE(first, start);
    last = strstr(first, end);
    TEST_ASSERT_NOT_NULL_MESSAGE(last, end);
    len = (size_t)(last - first);
    slice = malloc(len + 1U);
    TEST_ASSERT_NOT_NULL(slice);
    memcpy(slice, first, len);
    slice[len] = '\0';
    return slice;
}

void setUp(void) { }
void tearDown(void) { }

void test_initial_hopper_frequency_is_applied_before_rx_start(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_read.c");
    char *start = slice_between(content, "static void start_rx(SubGhzApp *app)\n{",
                                "static void resume_rx(SubGhzApp *app)\n{");

    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(start, "apply_initial_hopper(app);"),
                                 "fresh RX must initialize the first hopper channel");
    free(start);

    char *apply = slice_between(content, "static void apply_initial_hopper(SubGhzApp *app)",
                                "/*============================================================================*/");
    TEST_ASSERT_NOT_NULL_MESSAGE(
        strstr(apply, "subghz_apply_custom_config_ext(app->hopper_freq, app->mod_idx)"),
        "the first hopper frequency must reach the radio before RX starts");
    free(apply);
    free(content);
}

void test_band_conversion_preserves_frequency_and_fsk_family(void)
{
    char *content = read_file("m1_csrc/m1_sub_ghz.c");
    char *opmode = slice_between(
        content,
        "static void sub_ghz_set_opmode(uint8_t opmode, uint8_t band, uint8_t channel, uint8_t tx_power)\n{",
        "static bool sub_ghz_custom_freq_entry(void)");
    TEST_ASSERT_NOT_NULL(strstr(opmode, "band < SUB_GHZ_BAND_EOL"));
    TEST_ASSERT_NOT_NULL(strstr(opmode,
        "subghz_custom_freq_hz = subghz_band_steps[band][0] * 1000000UL"));
    TEST_ASSERT_NOT_NULL(strstr(opmode,
        "if (subghz_scan_config.modulation >= MODULATION_FSK)"));
    TEST_ASSERT_NULL(strstr(opmode,
        "subghz_scan_config.modulation == MODULATION_FSK"));
    free(opmode);
    free(content);
}

void test_named_presets_honor_requested_modulation(void)
{
    char *content = read_file("m1_csrc/m1_sub_ghz.c");
    char *opmode = slice_between(
        content,
        "static void sub_ghz_set_opmode(uint8_t opmode, uint8_t band, uint8_t channel, uint8_t tx_power)\n{",
        "static bool sub_ghz_custom_freq_entry(void)");

    TEST_ASSERT_NOT_NULL_MESSAGE(
        strstr(opmode, "subghz_radio_force_custom_config("),
        "FSK on low bands and OOK on 915 must use the modulation-aware custom path");
    free(opmode);
    free(content);
}

void test_hopper_dwell_covers_slow_protocol_frames(void)
{
    char *presets = read_file("m1_csrc/subghz_freq_presets.h");
    char *scene = read_file("m1_csrc/m1_subghz_scene.c");
    char *hopper = slice_between(scene, "if (app.hopper_active)",
                                   "prev_hopper_active = app.hopper_active;");

    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(presets, "#define SUBGHZ_HOPPER_DWELL_MS  750U"),
                                 "dwell must cover Honda V1 and the slower audited frames");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(hopper, ">= SUBGHZ_HOPPER_DWELL_MS"),
                                 "scene tick must use the shared dwell constant");
    TEST_ASSERT_NULL_MESSAGE(strstr(hopper, ">= 200U"),
                             "200 ms truncates slow preambles and weather frames");
    free(hopper);
    free(scene);
    free(presets);
}

void test_smart_id_selection_replaces_delegate_with_filtered_read(void)
{
    char *wrapper = read_file("m1_csrc/m1_subghz_scene_smart_signal_id.c");
    char *read = read_file("m1_csrc/m1_subghz_scene_read.c");

    TEST_ASSERT_NOT_NULL(strstr(wrapper,
        "subghz_scene_replace(app, SubGhzSceneRead)"));
    TEST_ASSERT_NOT_NULL(strstr(wrapper,
        "app->config_filter_mode = SubGhzConfigFilterFullRegistry"));
    TEST_ASSERT_NOT_NULL(strstr(read, "app->read_handoff_pending = false"));
    TEST_ASSERT_NOT_NULL(strstr(read,
        "subghz_freq_preset_find_hz(app->read_handoff.freq_hz)"));
    TEST_ASSERT_NOT_NULL(strstr(read,
        "subghz_set_user_custom_freq_ext(app->read_handoff.freq_hz)"));
    TEST_ASSERT_NOT_NULL(strstr(read, "app->hopping = false"));

    free(read);
    free(wrapper);
}

void test_guided_hop_uses_full_modem_reconfiguration_and_resets_decoder(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_read.c");
    char *tick = strstr(content, "case SubGhzEventHopperTick:");

    TEST_ASSERT_NOT_NULL(tick);
    TEST_ASSERT_NOT_NULL(strstr(tick, "subghz_pulse_handler_reset()"));
    TEST_ASSERT_NOT_NULL(strstr(tick,
        "subghz_retune_custom_config_ext(entry.freq_hz, entry.mod_idx)"));
    TEST_ASSERT_NOT_NULL(strstr(tick,
        "subghz_retune_freq_hz_ext(entry.freq_hz)"));
    free(content);
}

void test_radio_init_applies_selected_flipper_profile(void)
{
    char *content = read_file("m1_csrc/m1_sub_ghz.c");
    char *opmode = slice_between(
        content,
        "static void sub_ghz_set_opmode(uint8_t opmode, uint8_t band, uint8_t channel, uint8_t tx_power)\n{",
        "static bool sub_ghz_custom_freq_entry(void)");

    TEST_ASSERT_NOT_NULL(strstr(opmode,
        "subghz_modem_profile_resolve(subghz_scan_config.modulation"));
    TEST_ASSERT_NOT_NULL(strstr(opmode, "subghz_scan_config.profile_idx"));
    TEST_ASSERT_NOT_NULL(strstr(opmode,
        "retune_freq_hz = subghz_band_steps[band][0] * 1000000UL"));
    TEST_ASSERT_NOT_NULL(strstr(opmode, "SI446x_Set_Modem_Profile("));
    TEST_ASSERT_NOT_NULL(strstr(opmode,
        "subghz_scan_config.modulation >= MODULATION_FSK"));
    free(opmode);
    free(content);
}

void test_raw_path_heap_storage_is_zero_initialized(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene.c");
    char *run = slice_between(content, "void subghz_scene_app_run(void)",
                              "S_M1_Main_Q_t q_item;");

    TEST_ASSERT_NOT_NULL_MESSAGE(
        strstr(run, "memset(path_storage, 0, 4U * SUBGHZ_SAVED_PATH_MAX);"),
        "raw load/file/TX/saved paths must start empty, not as heap garbage");
    free(run);
    free(content);
}

void test_fsk_decode_edges_use_raw_noise_filter_without_changing_ook(void)
{
    TEST_ASSERT_FALSE(subghz_rx_edge_accept(19, false, true));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept(20, false, true));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept(50, false, true));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept(79, false, true));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept(80, false, true));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept(250, false, true));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept(1, false, false));
    TEST_ASSERT_FALSE(subghz_rx_edge_accept(79, true, false));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept(80, true, false));
}

void test_msk_symbol_edges_pass_rate_aware_filters(void)
{
    const SubGhzModemProfile *msk = subghz_modem_profile_get(5);
    const SubGhzModemProfile *gfsk = subghz_modem_profile_get(6);
    const SubGhzModemProfile *fm238 = subghz_modem_profile_get(2);
    TEST_ASSERT_NOT_NULL(msk);
    TEST_ASSERT_NOT_NULL(gfsk);
    TEST_ASSERT_NOT_NULL(fm238);

    TEST_ASSERT_FALSE(subghz_rx_edge_accept_profile(4, false, msk));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(5, false, msk));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(10, false, msk));
    TEST_ASSERT_FALSE(subghz_rx_edge_accept_profile(4, true, msk));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(5, true, msk));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(10, true, msk));

    TEST_ASSERT_FALSE(subghz_rx_edge_accept_profile(49, true, gfsk));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(50, true, gfsk));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(20, false, gfsk));

    TEST_ASSERT_FALSE(subghz_rx_edge_accept_profile(19, false, fm238));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(20, false, fm238));
    TEST_ASSERT_FALSE(subghz_rx_edge_accept_profile(79, true, fm238));
    TEST_ASSERT_TRUE(subghz_rx_edge_accept_profile(80, true, fm238));
}

void test_fsk_raw_output_and_decode_filter_are_wired(void)
{
    char *profile = read_file(
        "Sub_Ghz/radio_config/m1_sub_ghz_915_rxtx_spc25_bwauto_baud106_dev200_e1_10_fsk.h");
    char *isr = read_file("m1_csrc/m1_int_hdl.c");

    TEST_ASSERT_NOT_NULL(strstr(profile, "#define RF_915_GPIO_PIN_CFG 0x13, 0x14,"));
    TEST_ASSERT_NOT_NULL(strstr(isr,
        "subghz_rx_edge_accept_profile(cap_val, subghz_record_mode_flag,"));
    free(isr);
    free(profile);

    char *api = read_file("Sub_Ghz/m1_sub_ghz_api.c");
    TEST_ASSERT_NOT_NULL(strstr(api,
        "void SI446x_Set_Modem_Profile(const SubGhzModemProfile *profile)"));
    TEST_ASSERT_NOT_NULL(strstr(api, "profile->commands_size"));
    TEST_ASSERT_NOT_NULL(strstr(api, "&profile->commands[offset]"));
    TEST_ASSERT_NOT_NULL(strstr(api, "SI446x_Send_Cmd(command_size, si446x_cmd_buffer)"));
    TEST_ASSERT_NULL(strstr(api, "if (decimation >= 10U)"));
    free(api);
}

void test_345mhz_header_name_matches_its_wds_bandwidth(void)
{
    char *content = read_file(
        "Sub_Ghz/radio_config/si4463_revc2_345_rxtx_spacing250_bw200_baud10_error1_10_OOK.h");
    TEST_ASSERT_NOT_NULL(strstr(content, "RXBW(Hz): 200000"));
    free(content);
}

void test_raw_partial_flush_reaches_displayed_sample_count(void)
{
    char *recording = read_file("m1_csrc/m1_sub_ghz.c");
    char *scene = read_file("m1_csrc/m1_subghz_scene_read_raw.c");
    TEST_ASSERT_NOT_NULL(strstr(recording,
        "uint32_t remaining = ringbuffer_get_data_slots(&subghz_rx_rawdata_rb);"));
    TEST_ASSERT_NOT_NULL(strstr(recording, "while (remaining > 0)"));
    TEST_ASSERT_NOT_NULL(strstr(recording,
        "subghz_read_raw_stop_chunk_size("));
    TEST_ASSERT_NOT_NULL(strstr(recording,
        "subghz_record_total_samples, chunk"));
    TEST_ASSERT_NOT_NULL(strstr(scene,
        "app->raw_sample_count = subghz_read_raw_display_count_update("));
    TEST_ASSERT_NULL(strstr(scene, "s_signal_seen_in_chunk"));
    free(scene);
    free(recording);
}

void test_raw_stop_preserves_chunks_until_sd_accepts_them(void)
{
    char *recording = read_file("m1_csrc/m1_sub_ghz.c");
    char *save = slice_between(recording,
        "static uint8_t sub_ghz_rx_raw_save(bool header_init, bool last_data)\n{",
        "/*============================================================================*/");
    char *peek = strstr(save, "m1_ringbuffer_peek(");
    char *enqueue = strstr(peek, "sub_ghz_rx_raw_sd_write(pfillbuffer");
    char *advance = strstr(save, "m1_ringbuffer_advance_read(");

    TEST_ASSERT_NOT_NULL(peek);
    TEST_ASSERT_NOT_NULL(enqueue);
    TEST_ASSERT_NOT_NULL(advance);
    TEST_ASSERT_TRUE(peek < enqueue);
    TEST_ASSERT_TRUE(enqueue < advance);
    TEST_ASSERT_NOT_NULL(strstr(recording, "subghz_read_raw_sd_write_retry(attempt, ret)"));
    TEST_ASSERT_NOT_NULL(strstr(recording,
        "if (sub_ghz_rx_raw_save(false, true) != 0U)\n\t\t\tbreak;"));
    TEST_ASSERT_NOT_NULL(strstr(recording,
        "subghz_record_total_samples, chunk"));

    char *sd = read_file("m1_csrc/m1_sdcard_man.c");
    TEST_ASSERT_NOT_NULL(strstr(sd, "if ( xQueueSend(sdmtaskqueue, &q_item, 0) != pdPASS )"));
    free(sd);
    free(save);
    free(recording);
}

void test_guided_retune_discards_only_bounded_stale_rx_events(void)
{
    char *recording = read_file("m1_csrc/m1_sub_ghz.c");
    char *drain = slice_between(recording,
        "static void subghz_discard_stale_rx_events(void)\n{",
        "void subghz_retune_custom_config_ext(uint32_t freq_hz, uint8_t mod_idx)");
    char *retune = strstr(recording,
        "void subghz_retune_custom_config_ext(uint32_t freq_hz, uint8_t mod_idx)");

    TEST_ASSERT_NOT_NULL(strstr(drain, "uxQueueMessagesWaiting(main_q_hdl)"));
    TEST_ASSERT_NOT_NULL(strstr(drain, "while (pending-- > 0U)"));
    TEST_ASSERT_NOT_NULL(strstr(drain, "q_item.q_evt_type == Q_EVENT_SUBGHZ_RX"));
    TEST_ASSERT_NOT_NULL(strstr(drain, "xQueueSend(main_q_hdl, &q_item, 0)"));
    TEST_ASSERT_NOT_NULL(strstr(drain, "taskENTER_CRITICAL()"));
    TEST_ASSERT_NOT_NULL(strstr(drain, "taskEXIT_CRITICAL()"));
    TEST_ASSERT_NOT_NULL(strstr(retune, "subghz_discard_stale_rx_events();"));
    free(drain);
    free(recording);
}

void test_raw_recording_and_replay_preserve_exact_profile(void)
{
    char *recording = read_file("m1_csrc/m1_sub_ghz.c");
    char *replay = read_file("m1_csrc/subghz_replay_file.c");
    TEST_ASSERT_NOT_NULL(strstr(recording, "profile->flipper_name"));
    TEST_ASSERT_NOT_NULL(strstr(replay,
        "subghz_modem_profile_find_flipper(preset_name)"));
    TEST_ASSERT_NOT_NULL(strstr(replay,
        "subghz_scan_config.profile_idx = profile_idx"));
    free(replay);
    free(recording);
}

void test_modulation_custom_path_decision_covers_all_profiles(void)
{
    TEST_ASSERT_FALSE(subghz_radio_force_custom_config(false, false));
    TEST_ASSERT_TRUE(subghz_radio_force_custom_config(false, true));
    TEST_ASSERT_TRUE(subghz_radio_force_custom_config(true, false));
    TEST_ASSERT_FALSE(subghz_radio_force_custom_config(true, true));
}

void test_protocol_decode_pulse_batches_leave_task_scheduling_opportunities(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene.c");
    char *decode = slice_between(content,
        "else if (subghz_decenc_ctl.subghz_pulse_handler)",
        "case Q_EVENT_SUBGHZ_TX:");

    TEST_ASSERT_NOT_NULL(strstr(content, "SUBGHZ_RX_PULSE_BATCH_LIMIT 64U"));
    TEST_ASSERT_NOT_NULL(strstr(decode, "for (uint16_t pulse_count = 0;"));
    TEST_ASSERT_NOT_NULL(strstr(decode,
        "pulse_count < SUBGHZ_RX_PULSE_BATCH_LIMIT"));
    TEST_ASSERT_NOT_NULL(strstr(decode,
        "if (pulse_count >= SUBGHZ_RX_PULSE_BATCH_LIMIT)"));
    char *limit = strstr(decode, "if (pulse_count >= SUBGHZ_RX_PULSE_BATCH_LIMIT)");
    char *delay = strstr(limit, "vTaskDelay(pdMS_TO_TICKS(1U));");
    char *peek = strstr(limit, "xQueuePeek(main_q_hdl, &peek, 0)");
    TEST_ASSERT_NOT_NULL(delay);
    TEST_ASSERT_NOT_NULL(peek);
    TEST_ASSERT_TRUE_MESSAGE(limit < delay && delay < peek,
        "sparse pulse batches must reach the next receive without a fixed sleep");
    TEST_ASSERT_NULL_MESSAGE(strstr(decode, "for (;;)"),
        "continuous RX traffic must not trap the receiver task in an unbounded drain");

    free(decode);
    free(content);
}

void test_usb_rpc_priority_matches_realtime_receiver(void)
{
    char *content = read_file("m1_csrc/m1_usb_cdc_msc.c");
    char *attributes = slice_between(content,
        "const osThreadAttr_t Usb2SerTask_attributes = {",
        "const osThreadAttr_t Ser2UsbTask_attributes = {");

    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(attributes,
        ".priority = (osPriority_t)TASK_PRIORITY_SYSTEM_TASK_HANDLER,"),
        "continuous RX must not starve USB RPC parsing and responses");

    free(attributes);
    free(content);
}

void test_tpms_entry_honors_saved_receiver_configuration(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_tpms.c");
    char *enter = slice_between(content, "static void scene_on_enter(SubGhzApp *app)",
                                "static bool scene_on_event(SubGhzApp *app");

    TEST_ASSERT_NULL(strstr(enter, "app->mod_idx = TPMS_MODULATION_AM650;"));
    TEST_ASSERT_NULL(strstr(enter, "app->hopping = true;"));
    TEST_ASSERT_NOT_NULL(strstr(enter, "state->hopper.enabled = app->hopping;"));
    TEST_ASSERT_NOT_NULL(strstr(enter, "subghz_receiver_hopper_select_frequency("));
    TEST_ASSERT_NOT_NULL(strstr(content, "\"Fixed frequency\""));
    TEST_ASSERT_NULL(strstr(content, "\"Fixed: 433.920 MHz\""));

    free(enter);
    free(content);
}

void test_tpms_hopping_retunes_computed_frequency_without_queue_reset(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_tpms.c");
    char *start = slice_between(content, "static void start_rx(SubGhzApp *app)\n{",
                                "static void scene_on_enter(SubGhzApp *app)\n{");
    TEST_ASSERT_NOT_NULL(strstr(start,
        "subghz_apply_custom_config_ext(frequency_hz, app->mod_idx)"));
    TEST_ASSERT_NOT_NULL(strstr(start,
        "subghz_retune_custom_config_ext(frequency_hz, app->mod_idx)"));
    TEST_ASSERT_NULL(strstr(start, "stop_rx(app);"));
    TEST_ASSERT_NULL(strstr(start,
        "subghz_apply_config_ext(app->freq_idx, app->mod_idx)"));
    free(start);

    char *hop = slice_between(content, "case SubGhzEventHopperTick:",
                              "case SubGhzEventRxData:");
    TEST_ASSERT_NOT_NULL(strstr(hop, "start_rx(app);"));
    free(hop);
    free(content);
}

void test_weather_hopping_preserves_custom_frequency_modulation_and_events(void)
{
    char *scene = read_file("m1_csrc/m1_subghz_scene_weather_station.c");
    char *start = slice_between(scene, "static void start_rx(SubGhzApp *app)\n{",
                                "static void scene_on_enter(SubGhzApp *app)\n{");
    TEST_ASSERT_NULL(strstr(start, "subghz_set_user_custom_freq_ext(frequency_hz)"));
    TEST_ASSERT_NULL(strstr(start, "subghz_apply_config_ext(app->freq_idx"));
    char *retune_call = strstr(start,
        "sub_ghz_weather_rx_retune(state->scan.mod, frequency_hz)");
    char *arm_call = strstr(start,
        "sub_ghz_weather_rx_arm(state->scan.mod, frequency_hz)");
    TEST_ASSERT_NOT_NULL(retune_call);
    TEST_ASSERT_NOT_NULL(arm_call);
    TEST_ASSERT_TRUE(retune_call < arm_call);
    free(start);
    free(scene);

    char *radio = read_file("m1_csrc/m1_sub_ghz.c");
    char *retune = slice_between(radio,
        "void sub_ghz_weather_rx_retune(SubGhzWeatherScanMod mod, uint32_t frequency_hz)\n{",
        "/* Rows visible at once in the sensor list. */");
    TEST_ASSERT_NOT_NULL(strstr(retune, "sub_ghz_rx_deinit_impl(false)"));
    TEST_ASSERT_NOT_NULL(strstr(retune, "subghz_discard_stale_rx_events()"));
    TEST_ASSERT_NOT_NULL(strstr(retune,
        "sub_ghz_weather_rx_configure(mod, frequency_hz)"));
    TEST_ASSERT_NULL(strstr(retune, "sub_ghz_rx_deinit();"));
    free(retune);

    char *configure = slice_between(radio,
        "static void sub_ghz_weather_rx_configure(SubGhzWeatherScanMod mod, uint32_t frequency_hz)\n{",
        "void sub_ghz_weather_rx_arm(SubGhzWeatherScanMod mod, uint32_t frequency_hz)");
    TEST_ASSERT_NOT_NULL(strstr(configure, "if (mod == WX_SCAN_MOD_FSK)"));
    TEST_ASSERT_NOT_NULL(strstr(configure, "MODULATION_FSK"));
    TEST_ASSERT_NOT_NULL(strstr(configure, "MODULATION_OOK"));
    free(configure);
    free(radio);
}

void test_weather_config_preserves_automatic_ook_fsk_scan(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_config.c");
    char *value = slice_between(content, "static const char *get_value_text(",
                                "static void change_value(");
    TEST_ASSERT_NOT_NULL(strstr(value,
        "if (cfg_filter_mode == SubGhzConfigFilterWeather)\n"
        "                return \"AUTO\";"));
    free(value);

    char *change = slice_between(content, "static void change_value(",
                                 "/* Scene callbacks");
    TEST_ASSERT_NOT_NULL(strstr(change,
        "case CFG_MODULATION:\n"
        "        {\n"
        "            if (cfg_filter_mode == SubGhzConfigFilterWeather)\n"
        "                break;"));
    free(change);

    char *draw = slice_between(content, "static void draw(SubGhzApp *app)",
                               "const SubGhzSceneHandlers");
    TEST_ASSERT_NOT_NULL(strstr(draw,
        "ri == CFG_MODULATION &&\n"
        "                                cfg_filter_mode == SubGhzConfigFilterWeather"));
    TEST_ASSERT_NOT_NULL(strstr(draw, "if (i == cfg_sel && value_editable)"));
    free(draw);
    free(content);

    char *scene = read_file("m1_csrc/m1_subghz_scene_weather_station.c");
    char *enter = slice_between(scene, "static void scene_on_enter(SubGhzApp *app)",
                                "static bool scene_on_event(SubGhzApp *app");
    TEST_ASSERT_NOT_NULL(strstr(enter, "WX_SCAN_MOD_OOK, true, now"));
    TEST_ASSERT_NOT_NULL(strstr(enter, "subghz_receiver_hopper_select_frequency("));
    TEST_ASSERT_NOT_NULL(strstr(enter, "state->hopper.enabled = app->hopping;"));
    TEST_ASSERT_NULL(strstr(enter, "app->hopping = true;"));
    free(enter);

    char *hop = slice_between(scene, "case SubGhzEventHopperTick:",
                              "case SubGhzEventRxData:");
    TEST_ASSERT_NOT_NULL(strstr(hop,
        "subghz_weather_hopper_ready(app->rssi, state->last_signal_ms, now)"));
    free(hop);

    char *tick = slice_between(scene, "case SubGhzEventTick:",
                               "default:");
    TEST_ASSERT_NOT_NULL(strstr(tick,
        "if (app->rssi > WX_HOPPER_RSSI_THRESHOLD_DBM)"));
    TEST_ASSERT_NOT_NULL(strstr(tick, "subghz_weather_scan_tick(&state->scan, now)"));
    TEST_ASSERT_NULL_MESSAGE(strstr(tick, "subghz_weather_hopper_ready("),
        "continuous activity must not prevent the automatic modulation dwell");
    free(tick);
    free(scene);
}

void test_smart_scan_config_supports_both_read_receivers(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_config.c");
    char *visibility = slice_between(content, "static bool cfg_smart_scan_hidden(void)",
                                    "/* Layout constants");
    TEST_ASSERT_NOT_NULL(strstr(visibility,
        "cfg_filter_mode != SubGhzConfigFilterFullRegistry"));
    TEST_ASSERT_NOT_NULL(strstr(visibility,
        "cfg_filter_mode != SubGhzConfigFilterProtoPirate"));
    TEST_ASSERT_NOT_NULL(strstr(visibility, "cfg_smart_scan_hidden() ? 1U : 0U"));
    TEST_ASSERT_NOT_NULL(strstr(visibility, "real_idx >= CFG_SMART_SCAN"));
    TEST_ASSERT_NOT_NULL(strstr(visibility, "real_idx++"));
    free(visibility);

    char *change = slice_between(content, "static void change_value(",
                                 "/* Scene callbacks");
    TEST_ASSERT_NOT_NULL(strstr(change,
        "case CFG_SMART_SCAN:\n"
        "            if (cfg_smart_scan_hidden())\n"
        "                break;\n"
        "            app->smart_scan = !app->smart_scan;"));
    free(change);
    free(content);
}

void test_proto_pirate_read_keeps_hopping_available(void)
{
    char *config = read_file("m1_csrc/m1_subghz_scene_config.c");
    char *restriction = slice_between(config, "static bool cfg_hopper_restricted(void)",
                                      "static const char *get_value_text(");
    TEST_ASSERT_NOT_NULL(strstr(restriction,
        "if (cfg_filter_mode == SubGhzConfigFilterNone ||\n"
        "        cfg_filter_mode == SubGhzConfigFilterProtoPirate)\n"
        "        return false;"));
    free(restriction);
    free(config);

    char *menu = read_file("m1_csrc/m1_subghz_scene_proto_pirate_menu.c");
    TEST_ASSERT_NOT_NULL(strstr(menu, "app->config_filter_mode = SubGhzConfigFilterProtoPirate;"));
    TEST_ASSERT_NOT_NULL(strstr(menu, "SubGhzSceneRead,"));
    free(menu);
    char *models = read_file("m1_csrc/m1_subghz_scene_proto_pirate_models.c");
    TEST_ASSERT_NOT_NULL(strstr(models, "app->config_filter_mode = SubGhzConfigFilterProtoPirate;"));
    TEST_ASSERT_NOT_NULL(strstr(models, "subghz_scene_push(app, SubGhzSceneRead);"));
    free(models);
}

void test_restaurant_config_uses_restaurant_protocol_mask(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_config.c");
    char *pager = slice_between(content, "case SubGhzConfigFilterPager:",
                                "default:");
    TEST_ASSERT_NOT_NULL(strstr(pager,
        "subghz_protocol_restaurant_pager_mod_mask("));
    TEST_ASSERT_NULL(strstr(pager, "SubGhzProtocolFilter_Industrial"));
    free(pager);
    free(content);
}

void test_weather_legacy_fallback_requires_valid_checksum(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_weather_station.c");
    char *event = slice_between(content, "case SubGhzEventRxData:",
                                "case SubGhzEventTick:");
    TEST_ASSERT_NOT_NULL(strstr(event,
        "valid = legacy->valid &&"));
    free(event);
    free(content);
}

void test_dedicated_receivers_apply_scope_and_ignore_filter(void)
{
    char *content = read_file("Sub_Ghz/m1_sub_ghz_decenc.c");
    char *decode = slice_between(content,
        "static bool decode_try_all_protocols(uint16_t pulsecount)",
        "static bool decode_try_sliding(uint16_t pulsecount)");
    TEST_ASSERT_NOT_NULL(strstr(decode,
        "subghz_decode_protocol_allowed(i, decode_weather_only, decode_tpms_only)"));
    TEST_ASSERT_NULL(strstr(decode, "else if ( subghz_ignore_is_ignored(i) )"));
    free(decode);
    free(content);
}

void test_tpms_hopper_resets_partial_decoder_state(void)
{
    char *content = read_file("m1_csrc/m1_subghz_scene_tpms.c");
    char *start = slice_between(content, "static void start_rx(SubGhzApp *app)\n{",
                                "static void scene_on_enter(SubGhzApp *app)\n{");
    char *active = slice_between(start, "if (state->radio_active)",
                                 "state->radio_active = true;");
    char *reset = strstr(active, "subghz_pulse_handler_reset()");
    char *retune = strstr(active, "subghz_retune_custom_config_ext");
    TEST_ASSERT_NOT_NULL(reset);
    TEST_ASSERT_NOT_NULL(retune);
    TEST_ASSERT_TRUE(reset < retune);
    free(active);
    free(start);
    free(content);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_restaurant_config_uses_restaurant_protocol_mask);
    RUN_TEST(test_weather_config_preserves_automatic_ook_fsk_scan);
    RUN_TEST(test_smart_scan_config_supports_both_read_receivers);
    RUN_TEST(test_proto_pirate_read_keeps_hopping_available);
    RUN_TEST(test_weather_hopping_preserves_custom_frequency_modulation_and_events);
    RUN_TEST(test_tpms_hopping_retunes_computed_frequency_without_queue_reset);
    RUN_TEST(test_tpms_hopper_resets_partial_decoder_state);
    RUN_TEST(test_dedicated_receivers_apply_scope_and_ignore_filter);
    RUN_TEST(test_weather_legacy_fallback_requires_valid_checksum);
    RUN_TEST(test_tpms_entry_honors_saved_receiver_configuration);
    RUN_TEST(test_protocol_decode_pulse_batches_leave_task_scheduling_opportunities);
    RUN_TEST(test_usb_rpc_priority_matches_realtime_receiver);
    RUN_TEST(test_modulation_custom_path_decision_covers_all_profiles);
    RUN_TEST(test_345mhz_header_name_matches_its_wds_bandwidth);
    RUN_TEST(test_raw_partial_flush_reaches_displayed_sample_count);
    RUN_TEST(test_raw_stop_preserves_chunks_until_sd_accepts_them);
    RUN_TEST(test_guided_retune_discards_only_bounded_stale_rx_events);
    RUN_TEST(test_raw_recording_and_replay_preserve_exact_profile);
    RUN_TEST(test_fsk_decode_edges_use_raw_noise_filter_without_changing_ook);
    RUN_TEST(test_msk_symbol_edges_pass_rate_aware_filters);
    RUN_TEST(test_fsk_raw_output_and_decode_filter_are_wired);
    RUN_TEST(test_radio_init_applies_selected_flipper_profile);
    RUN_TEST(test_raw_path_heap_storage_is_zero_initialized);
    RUN_TEST(test_smart_id_selection_replaces_delegate_with_filtered_read);
    RUN_TEST(test_guided_hop_uses_full_modem_reconfiguration_and_resets_decoder);
    RUN_TEST(test_initial_hopper_frequency_is_applied_before_rx_start);
    RUN_TEST(test_named_presets_honor_requested_modulation);
    RUN_TEST(test_band_conversion_preserves_frequency_and_fsk_family);
    RUN_TEST(test_hopper_dwell_covers_slow_protocol_frames);
    return UNITY_END();
}
