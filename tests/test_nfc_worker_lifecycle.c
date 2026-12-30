/* See COPYING.txt for license details. */

#include "unity.h"

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifndef M1_ROOT
#error "M1_ROOT must be defined by CMake"
#endif

void setUp(void) {}
void tearDown(void) {}

static char *read_file(const char *relpath)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", M1_ROOT, relpath);
    FILE *fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL(fp);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_END));
    long size = ftell(fp);
    TEST_ASSERT_GREATER_THAN_INT(0, size);
    TEST_ASSERT_EQUAL_INT(0, fseek(fp, 0, SEEK_SET));
    char *content = malloc((size_t)size + 1U);
    TEST_ASSERT_NOT_NULL(content);
    TEST_ASSERT_EQUAL_size_t((size_t)size, fread(content, 1U, (size_t)size, fp));
    content[size] = '\0';
    fclose(fp);
    return content;
}

static char *function_body(char *source, const char *signature)
{
    char *start = source;
    char *open;
    for (;;) {
        start = strstr(start, signature);
        TEST_ASSERT_NOT_NULL_MESSAGE(start, signature);
        open = strchr(start, '{');
        char *semicolon = strchr(start, ';');
        if (open && (!semicolon || open < semicolon)) break;
        start += strlen(signature);
    }
    int depth = 1;
    char *cursor = open + 1;
    while (*cursor && depth > 0) {
        if (*cursor == '{') depth++;
        if (*cursor == '}') depth--;
        cursor++;
    }
    TEST_ASSERT_EQUAL_INT(0, depth);
    cursor[-1] = '\0';
    return open + 1;
}

static size_t count_occurrences(const char *content, const char *needle)
{
    size_t count = 0;
    size_t length = strlen(needle);
    const char *cursor = content;
    while ((cursor = strstr(cursor, needle)) != NULL) {
        count++;
        cursor += length;
    }
    return count;
}

void test_emulation_data_preserves_10_byte_uid_length(void)
{
    char *driver = read_file("NFC/NFC_drv/legacy/nfc_driver.c");
    char *body = function_body(driver,
        "void Emu_SetNfcA(const uint8_t* uid, uint8_t uid_len");
    TEST_ASSERT_NOT_NULL(strstr(body, "g_emuA.uid_len = nfc_listener_uid_bytes(uid_len);"));
    TEST_ASSERT_NOT_NULL(strstr(body, "memcpy(g_emuA.uid, uid, g_emuA.uid_len);"));
    free(driver);
}

void test_role_switch_defers_initialization_to_worker(void)
{
    char *driver = read_file("NFC/NFC_drv/legacy/nfc_driver.c");
    size_t init_calls = count_occurrences(driver, "NfcRole.nfc_init_func();");
    char *switch_body = function_body(driver, "bool NFC_SwitchRole(NfcRole_e role)");
    TEST_ASSERT_NULL(strstr(switch_body, "nfc_init_func("));
    TEST_ASSERT_EQUAL_size_t(1, init_calls);
    free(driver);
}

void test_only_real_card_detections_notify_the_ui(void)
{
    char *app = read_file("NFC/app_x-cube-nfcx.c");
    char *deinit_body = function_body(app, "void NFC_Polling_DeInit(void)");
    TEST_ASSERT_NULL(strstr(deinit_body, "Q_EVENT_NFC_READ_COMPLETE"));
    free(app);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "void ReadCycle(void)");
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "m1_app_send_q_message(main_q_hdl, Q_EVENT_NFC_READ_COMPLETE)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE)"));
    free(poller);
}

void test_module_exit_uses_bounded_worker_shutdown(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *menu_body = function_body(nfc, "void menu_nfc_deinit(void)");
    TEST_ASSERT_NOT_NULL(strstr(menu_body, "nfc_worker_shutdown();"));
    free(nfc);

    char *driver = read_file("NFC/NFC_drv/legacy/nfc_driver.c");
    char *shutdown_body = function_body(driver, "void nfc_worker_shutdown(void)");
    char *stop = strstr(shutdown_body, "nfc_worker_stop_and_wait");
    char *delete_task = strstr(shutdown_body, "vTaskDelete");
    char *cleanup = strstr(shutdown_body, "NfcRole.nfc_deinit_func");
    TEST_ASSERT_NOT_NULL(stop);
    TEST_ASSERT_NOT_NULL(delete_task);
    TEST_ASSERT_NOT_NULL(cleanup);
    TEST_ASSERT_TRUE(stop < delete_task);
    TEST_ASSERT_TRUE(delete_task < cleanup);
    TEST_ASSERT_NOT_NULL(strstr(shutdown_body, "NFC_STATE_WAIT"));
    TEST_ASSERT_NOT_NULL(strstr(shutdown_body, "NFC_SetRole(NFC_ROLE_POLLER)"));
    free(driver);
}

void test_detect_reader_partial_card_path_is_wired(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *detect_body = function_body(nfc, "void nfc_detect_reader(void)");
    TEST_ASSERT_NOT_NULL(strstr(detect_body, "nfc_detect_reader_card_usable"));
    TEST_ASSERT_NOT_NULL(strstr(detect_body, "m1_rng_get"));
    TEST_ASSERT_NULL(strstr(detect_body, "c->dump.has_dump"));
    TEST_ASSERT_NOT_NULL(strstr(detect_body, "NFC_SetRole(NFC_ROLE_LISTENER)"));
    free(nfc);

    char *listener = read_file("NFC/NFC_drv/legacy/nfc_listener.c");
    char *auth_body = function_body(listener, "static bool CeHandleMfcCmdRx(");
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "nfc_mfc_listener_auth_permitted"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "if (!s_mfcCe.key_valid)"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "ceDirectTxEncryptedParity"));
    free(listener);
}

void test_ulc_custom_key_action_is_wired(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *unlock_body = function_body(nfc, "static void nfc_tool_unlock_ulc(void)");
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "nfc_ulc_prompt_key"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "nfc_extra_read_ul_common(key, 16U, M1NFC_FAM_ULTRALIGHT)"));
    free(nfc);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *prompt_body = function_body(nfc, "static bool nfc_ulc_prompt_key(");
    TEST_ASSERT_NOT_NULL(strstr(prompt_body, "nfc_ulc_parse_key_line"));
    free(nfc);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "settings_show_key_blocks()"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_ctx_clear_auth_key()"));
    free(nfc);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *poller_body = function_body(poller, "static void m1_t2t_read_ntag(");
    TEST_ASSERT_NOT_NULL(strstr(poller_body, "nfc_poller_ulc_authenticate_session"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *session_body = function_body(poller, "nfc_ulc_auth_result_t nfc_poller_ulc_authenticate_session(");
    TEST_ASSERT_NOT_NULL(strstr(session_body, "nfc_ctx_get_auth_key"));
    TEST_ASSERT_NOT_NULL(strstr(session_body, "nfc_ctx_clear_auth_key"));
    free(poller);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *write_body = function_body(nfc, "static void nfc_tool_write_ndef(void)");
    TEST_ASSERT_NOT_NULL(strstr(write_body, "nfc_poller_ulc_authenticate_session"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "nfc_ulc_ndef_write_range_valid"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "nfc_ndef_key_parse"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "nfc_poller_pwd_auth"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "ntag_i2c_version_page_count(version, version_len)"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "nfc_poller_t2t_write_linear(page_count, i2c, 4U + p"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "4U + pages_needed <= (page_count == 485U"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "nfc_poller_t4t_write_ndef(ndef_record, ndef_message_size)"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "settings_show_key_blocks()"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "NULL, \"Key\", ok_circle_8x8, \"Write\""));
    free(nfc);
}

void test_ulc_dictionary_attack_uses_bounded_fresh_read_sessions(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *attack_body = function_body(nfc, "static void nfc_tool_ulc_dict_attack(void)");
    TEST_ASSERT_NOT_NULL(strstr(attack_body, "mf_ultralight_c_dict_user.nfc"));
    TEST_ASSERT_NOT_NULL(strstr(attack_body, "mf_ultralight_c_dict.nfc"));
    TEST_ASSERT_NOT_NULL(strstr(attack_body, "nfc_ulc_dict_try_key"));
    free(nfc);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *attempt_body = function_body(nfc, "static nfc_ulc_dict_attempt_t nfc_ulc_dict_try_key(");
    TEST_ASSERT_NOT_NULL(strstr(attempt_body, "Q_EVENT_NFC_START_READ"));
    TEST_ASSERT_NOT_NULL(strstr(attempt_body, "Q_EVENT_NFC_STOP"));
    TEST_ASSERT_NOT_NULL(strstr(attempt_body, "pdMS_TO_TICKS(5000)"));
    TEST_ASSERT_NOT_NULL(strstr(attempt_body, "nfc_ctx_get_ulc_auth_status"));
    free(nfc);
}

void test_mfc_user_dictionary_precedes_system_and_rewinds_to_user(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    TEST_ASSERT_NOT_NULL(strstr(poller, "NFC/system/mf_classic_dict_user.nfc"));
    char *open_body = function_body(poller, "static bool mfc_key_iter_open(mfc_key_iter_t *it)");
    TEST_ASSERT_NOT_NULL(strstr(open_body, "source = 0"));
    TEST_ASSERT_NOT_NULL(strstr(open_body, "mfc_key_iter_open_source"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *next_body = function_body(poller, "static bool mfc_key_iter_next(");
    TEST_ASSERT_NOT_NULL(strstr(next_body, "source_index != 0U"));
    TEST_ASSERT_NOT_NULL(strstr(next_body, "mfc_key_iter_open_source(it, 1U)"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *rewind_body = function_body(poller, "static void mfc_key_iter_rewind(");
    TEST_ASSERT_NOT_NULL(strstr(rewind_body, "mfc_key_iter_open(it)"));
    free(poller);
}

void test_desfire_custom_key_uses_shared_apdu_and_bounded_read(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Unlock DESFire\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read DESFire\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "case 16: nfc_tool_unlock_desfire();"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "case 17: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_DESFIRE)"));
    char *unlock_body = function_body(nfc, "static void nfc_tool_unlock_desfire(void)");
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "nfc_ulc_parse_key_sized"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "nfc_extra_read_ul_common(key, key_size, M1NFC_FAM_DESFIRE)"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "Enter 16 or 24 hex bytes"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "memset(key, 0"));
    free(nfc);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_ctx_set_auth_key_sized(ulc_key, key_size, NFC_AUTH_KEY_DESFIRE)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_ctx_set_auth_key(ulc_key, NFC_AUTH_KEY_ULC)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_ctx_clear_auth_key"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "settings_show_key_blocks()"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "if (!nfc_extra_wait_read())"));
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "else if (expected_family == M1NFC_FAM_ULTRALIGHT && !xiaomi)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "!valid_family"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_read_more_options_save()"));
    free(nfc);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *probe_body = function_body(poller, "static uint8_t nxp_read_version(");
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "desfire_native_command"));
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "i == 0 ? 0x60 : 0xAF"));
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "uint8_t response[260]"));
    char *command_body = function_body(poller, "static ReturnCode desfire_native_command_payload(");
    TEST_ASSERT_NOT_NULL(strstr(command_body, "uint8_t tx[NFC_DESFIRE_AES_REQUEST_SIZE + 6U]"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *metadata_body = function_body(poller, "static void desfire_read_metadata(");
    TEST_ASSERT_NOT_NULL(strstr(metadata_body, "nfc_ctx_get_auth_key_sized"));
    TEST_ASSERT_NOT_NULL(strstr(metadata_body, "auth_key_size != 0U ? custom_key : default_key"));
    TEST_ASSERT_NOT_NULL(strstr(metadata_body, "desfire_authenticate_any(dev, auth_key, auth_key_size)"));
    TEST_ASSERT_NOT_NULL(strstr(metadata_body, "nfc_ctx_clear_auth_key()"));
    TEST_ASSERT_NOT_NULL(strstr(metadata_body, "memset(custom_key, 0"));
    char *auth_body = function_body(poller, "static bool desfire_authenticate_any(");
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "desfire_authenticate(dev, 0, 0x1A, key)"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "key_size == NFC_ULC_AUTH_KEY_SIZE_3KEY"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "desfire_authenticate_ex(dev, 0, 0x1A, key, key_size)"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "dev, 0, 0x0A, key, NFC_ULC_AUTH_KEY_SIZE_SINGLE"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "desfire_authenticate_aes(dev, key)"));
    free(poller);

    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    TEST_ASSERT_NOT_NULL(strstr(ctx, "memset(g_nfc_ctx.auth.key + key_size, 0"));
    TEST_ASSERT_NOT_NULL(strstr(ctx, "if (size > capacity) size = 0;"));
    TEST_ASSERT_NOT_NULL(strstr(ctx, "g_nfc_ctx.auth.key_size = 0;"));
    free(ctx);
}

void test_ntag4xx_detection_model_and_persistence_are_wired(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *fill_body = function_body(poller, "static void nfc_a_fill_uid_and_family(");
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "nxp_read_version(dev, ctx->desfire.version, true)"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "nxp_read_version(dev, ctx->desfire.version, false)"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "ntag4xx_type_name"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "M1NFC_FAM_NTAG4XX"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "desfire_read_metadata"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *probe_body = function_body(poller, "static uint8_t nxp_read_version(");
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "version[NFC_DESFIRE_VERSION_SIZE] = 0"));
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "memcpy(&version[chunk_offsets[i]], response, data_len)"));
    free(poller);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "faminfo->family == M1NFC_FAM_NTAG4XX"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"PICC Version\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "ntag4xx_version_valid"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "c->desfire.version[NFC_DESFIRE_VERSION_SIZE] = 0"));
    free(storage);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "devtype = \"NTAG4xx\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"PICC Version\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "ctx->head.family == M1NFC_FAM_NTAG4XX ?"));
    TEST_ASSERT_NOT_NULL(strstr(save_body,
        "sizeof(ctx->desfire.version) : NFC_DESFIRE_VERSION_SIZE"));
    free(file);

    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    char *refresh_body = function_body(ctx, "void nfc_ctx_refresh_ui(void)");
    TEST_ASSERT_NOT_NULL(strstr(refresh_body, "ntag4xx_type_name"));
    free(ctx);

    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *info_body = function_body(nfc, "void m1_nfc_info_more_draw(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_body, "M1NFC_FAM_NTAG4XX"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "ntag4xx_type_name"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Storage: %02X  Proto: %02X\""));
    free(nfc);
}

void test_t4t_ndef_poller_write_is_bounded_and_commits_length_last(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *write_body = function_body(poller, "ReturnCode nfc_poller_t4t_write_ndef(");
    TEST_ASSERT_NOT_NULL(strstr(write_body, "rfalNfcGetActiveDevice"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "select_cc"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "nfc_ndef_t4t_write_capacity"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "max_write"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "chunk > 32U"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "offset + 2U"));
    TEST_ASSERT_NOT_NULL(strstr(write_body, "commit_len"));
    TEST_ASSERT_TRUE(strstr(write_body, "while (offset < length)") <
                     strstr(write_body, "commit_len[]"));
    free(poller);
}

void test_t4t_ndef_persistence_and_info_are_wired(void)
{
    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "NDEF Data Size: %u"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "NDEF Data"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "chunk > 16U"));
    free(file);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    char *load_body = function_body(storage, "static bool nfc_t4t_load_ndef(");
    TEST_ASSERT_NOT_NULL(strstr(load_body, "NDEF Data Size"));
    TEST_ASSERT_NOT_NULL(strstr(load_body, "NFC_T2T_NDEF_MAX_LEN"));
    TEST_ASSERT_NOT_NULL(strstr(load_body, "nfcfio_getline"));
    TEST_ASSERT_NOT_NULL(strstr(load_body, "nfc_parse_hex_bytes"));
    TEST_ASSERT_NOT_NULL(strstr(load_body, "offset == expected"));
    free(storage);

    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *info_body = function_body(nfc, "void m1_nfc_info_more_draw(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Type 4A NDEF"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NDEF message: %u bytes"));
    free(nfc);
}

void test_mfc_restore_authenticates_and_verifies_each_block(void)
{
    char *restore = read_file("m1_csrc/nfc_t2t_restore.c");
    char *mfc_body = function_body(restore, "static void restore_mfc_dump(");
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "m1_message_box_choice"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "MFC_AUTH_CMD_A"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "MFC_AUTH_CMD_B"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "if (block == 0) continue"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "mfc_write_block_crypto"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "mfc_read_block_crypto"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "memcmp(readback, data"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "restore_cancelled"));
    TEST_ASSERT_NOT_NULL(strstr(mfc_body, "mfc_sector_block_count"));
    free(restore);

    restore = read_file("m1_csrc/nfc_t2t_restore.c");
    char *dispatch_body = function_body(restore, "void nfc_tool_restore_dump(void)");
    TEST_ASSERT_NOT_NULL(strstr(dispatch_body, "M1NFC_FAM_CLASSIC"));
    TEST_ASSERT_NOT_NULL(strstr(dispatch_body, "restore_mfc_dump(ctx)"));
    free(restore);
}

void test_mfc_plus_sl2_identity_and_storage_are_wired(void)
{
    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    char *fill_body = function_body(ctx, "uint8_t FillNfcContextFromDevice(");
    char *refresh_body = function_body(ctx, "void nfc_ctx_refresh_ui(void)");
    TEST_ASSERT_NOT_NULL(strstr(refresh_body, "nfc_mfc_plus_identify_card"));
    TEST_ASSERT_NOT_NULL(strstr(refresh_body, "Plus %s SL%u"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "activation.A.Listener.ATSLen"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "activation.A.Listener.ATS"));
    free(ctx);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "devtype = \"Mifare Plus\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "nfc_mfc_plus_identify"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "Card Type: Mifare Plus %s"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "Security Level: SL%u"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "Memory Size: %uK"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"ATS\""));
    free(file);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "strncmp(data.buf, \"Mifare Plus\", 11)"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Security Level\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "strcmp(data.buf, \"SL1\")"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "strcmp(data.buf, \"SL2\")"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "faminfo->family = M1NFC_FAM_CLASSIC"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "faminfo->unit_size = 16"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "plus_device"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_mfc_plus_ev_identify"));
    free(storage);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    fill_body = function_body(poller, "static void nfc_a_fill_uid_and_family(");
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "nxp_read_version"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "nfc_mfc_plus_ev_identify"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "static uint8_t nxp_read_version(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "t4t_native_transceive"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "i == 0 ? 0x60 : 0xAF"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "response, 16U, &rx_len"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *native_body = function_body(poller, "static ReturnCode t4t_native_transceive(");
    TEST_ASSERT_NOT_NULL(strstr(native_body, "rfalIsoDepStartTransceive"));
    TEST_ASSERT_NOT_NULL(strstr(native_body, "nfc_copy_bounded"));
    TEST_ASSERT_NOT_NULL(strstr(native_body, "chained"));
    free(poller);
}

void test_desfire_file_discovery_is_persistent_and_navigable(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "static void desfire_read_metadata(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "desfire_native_command_payload(dev, 0x5A"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "desfire_native_command(dev, 0x6F"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "desfire_native_command_payload(dev, 0xF5"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_desfire_file_settings_parse"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "desfire_read_key_versions"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "desfire_read_file_data"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "desfire_authenticate_any"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "key0_authenticated"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_desfire_file_data_readable"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "app_key_valid"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "m1_wdt_reset"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *versions_body = function_body(poller, "static void desfire_read_key_versions(");
    TEST_ASSERT_NOT_NULL(strstr(versions_body, "desfire_native_command_payload(dev, 0x64"));
    TEST_ASSERT_NOT_NULL(strstr(versions_body, "NFC_DESFIRE_KEY_MAX"));
    TEST_ASSERT_NOT_NULL(strstr(versions_body, "nfc_desfire_key_version_parse"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *data_body = function_body(poller, "static uint16_t desfire_read_file_data(");
    TEST_ASSERT_NOT_NULL(strstr(data_body, "0x6C"));
    TEST_ASSERT_NOT_NULL(strstr(data_body, "0xBD"));
    TEST_ASSERT_NOT_NULL(strstr(data_body, "0xBB"));
    TEST_ASSERT_NOT_NULL(strstr(data_body, "desfire_read_file_chunk"));
    TEST_ASSERT_NOT_NULL(strstr(data_body, "nfc_desfire_read_data_request"));
    TEST_ASSERT_NOT_NULL(strstr(data_body, "NFC_DESFIRE_FILE_DATA_MAX"));
    TEST_ASSERT_NOT_NULL(strstr(data_body, "if (chunk > NFC_DESFIRE_READ_CHUNK)"));
    TEST_ASSERT_NOT_NULL(strstr(data_body, "nfc_desfire_record_chunk"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *auth_body = function_body(poller, "static bool desfire_authenticate_ex(");
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "desfire_native_command_payload(dev, command"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "0xAF"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "m1_rng_get"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "nfc_ulc_auth_request"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "nfc_ulc_auth_verify"));
    free(poller);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"App %02X files\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"App %02X file %02X settings\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"App %02X key settings\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"App %02X key %02X version\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"DESFire key %02X version\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"App %02X file %02X data\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "NFC_DESFIRE_READ_CHUNK"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "NFC_DESFIRE_FILE_DATA_MAX"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_desfire_load_file_data"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "if (faminfo->family == M1NFC_FAM_DESFIRE)"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "offset == expected"));
    TEST_ASSERT_NOT_NULL(strstr(storage,
        "nfc_desfire_load_key_metadata(&c->desfire, file_path, 0xFFU)"));
    TEST_ASSERT_NOT_NULL(strstr(storage,
        "nfc_desfire_load_key_metadata(&c->desfire, file_path, app)"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_desfire_file_settings_parse"));
    free(storage);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    TEST_ASSERT_NOT_NULL(strstr(file, "\"App %02X files\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"App %02X file %02X settings\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "nfc_desfire_format_hex_line"));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"App %02X key settings\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"App %02X key %02X version\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"App %02X file %02X data\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "NFC_DESFIRE_FILE_DATA_MAX"));
    TEST_ASSERT_NOT_NULL(strstr(file, "offset += NFC_DESFIRE_READ_CHUNK"));
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    char *desfire_type = strstr(save_body, "devtype = \"Mifare DESFire\"");
    char *ats_type = strstr(save_body, "ats_len > 0");
    TEST_ASSERT_NOT_NULL(desfire_type);
    TEST_ASSERT_NOT_NULL(ats_type);
    TEST_ASSERT_TRUE(desfire_type < ats_type);
    free(file);

    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *info_keys = function_body(nfc, "static int nfc_info_kp_handler(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "uint8_t pages = (nfc_info_clipper_parse"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "nfc_info_opal_parse(ctx, &result)"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "? 2U : 5U"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "s_info_detail_page + 1U) % pages"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "s_info_detail_page >= 2U"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "s_info_desfire_app++"));
    free(nfc);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *info_draw = function_body(nfc, "void m1_nfc_info_more_draw(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "nfc_desfire_detail_header"));
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "\"DESFire files\""));
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "\"DESFire app keys\""));
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "nfc_desfire_type_name(&version)"));
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "app_key_version_counts"));
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "\"DESFire data\""));
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "file_data_lengths"));
    TEST_ASSERT_NOT_NULL(strstr(info_draw, "types[settings.type]"));
    TEST_ASSERT_EQUAL_size_t(5, count_occurrences(
        info_draw, "felica_ctx->head.tech == M1NFC_TECH_F &&"));
    free(nfc);
}

void test_st25tb_typed_read_and_persistence_are_wired(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "static void m1_st25tb_read(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_st25tb_identify_uid"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "features->blocks_total"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "NFC_ST25TB_SYSTEM_OTP_BLOCK"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "ctx->st25tb.system_otp_valid = true"));
    free(poller);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"ST25TB Type\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"System OTP Block\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "features->type_name"));
    free(storage);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"ST25TB Type: %s\\r\\n\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"System OTP Block\""));
    free(file);

    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    char *refresh_body = function_body(ctx, "void nfc_ctx_refresh_ui(void)");
    TEST_ASSERT_NOT_NULL(strstr(refresh_body, "t = features->type_name"));
    free(ctx);
}

void test_slix_identification_reaches_live_and_saved_titles(void)
{
    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    char *refresh_body = function_body(ctx, "void nfc_ctx_refresh_ui(void)");
    TEST_ASSERT_NOT_NULL(strstr(refresh_body, "nfc_slix_type_name"));
    TEST_ASSERT_NOT_NULL(strstr(refresh_body, "g_nfc_ctx.head.uid"));
    free(ctx);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "static void m1_nfcv_read(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_ctx_refresh_ui"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "rfalNfcvPollerTransceiveReq(0xAB"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "rfalNfcvPollerTransceiveReq(0xBD"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_slix_nxp_info_parse"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_slix_signature_parse"));
    free(poller);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "GetPrivateProfileHex(&data, \"Signature\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_slix2_present"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Protection Pointer\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Protection Condition\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_slix_bool_parse"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "c->head.uid[0] == 0xE0U"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_uid_reverse(c->head.uid"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Password Privacy\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Privacy Mode\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Capabilities\""));
    free(storage);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Signature\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "ctx->slix_signature_valid"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Protection Pointer: %02X"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Lock EAS: %s"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "NFC_SLIX_LOCK_PPL"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "uint8_t saved_uid[10]"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "nfc_uid_reverse(saved_uid"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Password Privacy\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Capabilities: %s"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "nfc_slix_privacy_supported"));
    free(file);
}

void test_st25tb_restore_is_confirmed_bounded_and_verified(void)
{
    char *source = read_file("m1_csrc/nfc_t2t_restore.c");
    char *restore_body = function_body(source, "static void restore_st25tb_dump(");
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "nfc_st25tb_features"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "m1_message_box_choice"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "ctx->dump.valid_bits"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "restore_cancelled"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "rfalSt25tbPollerWriteBlock"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "OTP not written"));
    free(source);

    source = read_file("m1_csrc/nfc_t2t_restore.c");
    char *entry_body = function_body(source, "void nfc_tool_restore_dump(");
    TEST_ASSERT_NOT_NULL(strstr(entry_body, "M1NFC_FAM_ST25TB"));
    TEST_ASSERT_NOT_NULL(strstr(entry_body, "restore_st25tb_dump(ctx)"));
    free(source);
}

void test_nfcv_restore_writes_and_verifies_each_valid_block(void)
{
    char *source = read_file("m1_csrc/nfc_t2t_restore.c");
    char *restore_body = function_body(source, "static void restore_nfcv_dump(");
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "m1_message_box_choice"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "ctx->dump.valid_bits"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "restore_cancelled"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "rfalNfcvPollerWriteSingleBlock"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "rfalNfcvPollerReadSingleBlock"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "rx_len != ctx->dump.unit_size + 1U"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "memcmp(&readback[1], data"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "nfc_slix_write_protected"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "restore_nfcv_write_auth(ctx)"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "NFC_SLIX_PASSWORD_WRITE"));
    char *auth_body = function_body(source, "static bool restore_nfcv_write_auth(");
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "0xB2"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "0xB3"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "ctx->head.uid"));
    TEST_ASSERT_NOT_NULL(strstr(auth_body, "rx_len == 1U"));
    free(source);

    source = read_file("m1_csrc/nfc_t2t_restore.c");
    char *entry_body = function_body(source, "void nfc_tool_restore_dump(");
    TEST_ASSERT_NOT_NULL(strstr(entry_body, "M1NFC_FAM_15693"));
    TEST_ASSERT_NOT_NULL(strstr(entry_body, "restore_nfcv_dump(ctx)"));
    free(source);
}

void test_slix_unlock_uses_random_number_then_set_password(void)
{
    char *source = read_file("m1_csrc/m1_nfc.c");
    char *unlock_body = function_body(source, "static void nfc_extra_unlock_slix(");
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "0xB2"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "0xB3"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "nfc_slix_random_number_parse"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "nfc_slix_set_password_payload"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "rcvLen != 1U"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body,
        "memcpy(c->slix_passwords[NFC_SLIX_PASSWORD_PRIVACY], pwd_bytes"));
    TEST_ASSERT_NOT_NULL(strstr(unlock_body, "c->slix_privacy = false"));
    TEST_ASSERT_NULL(strstr(unlock_body, "RFAL_NFCV_CMD_PRESENT_PASSWORD"));
    free(source);
}

void test_felica_read_captures_momentum_id_block_after_data_blocks(void)
{
    char *source = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(source, "static void m1_felica_read(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "felica_read_block(dev, services[i], blk)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "any_read && felica_read_block(dev, service, FELICA_ID_BLOCK_INDEX)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "g_nfc_valid_bits[FELICA_ID_BLOCK_INDEX >> 3]"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "max_seen = FELICA_ID_BLOCK_INDEX"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_ctx_set_dump"));
    free(source);
}

void test_aic_saved_info_uses_bounded_sd_tables(void)
{
    char *source = read_file("m1_csrc/m1_nfc.c");
    char *read_body = function_body(source, "static bool nfc_aic_table_read(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "offset >= NFC_AIC_TABLES_SIZE"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "f_lseek"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "m1_fb_read_from_file"));
    free(source);

    source = read_file("m1_csrc/m1_nfc.c");
    char *parse_body = function_body(source, "static bool nfc_info_aic_parse(");
    TEST_ASSERT_NOT_NULL(strstr(parse_body, "nfc_supported_parse_felica"));
    TEST_ASSERT_NOT_NULL(strstr(parse_body, "aic_tables.bin"));
    TEST_ASSERT_NOT_NULL(strstr(parse_body, "nfc_aic_decrypt_spad"));
    TEST_ASSERT_NOT_NULL(strstr(parse_body, "nfc_aic_decode_access"));
    TEST_ASSERT_NOT_NULL(strstr(parse_body, "m1_fb_close_file"));
    free(source);
}

void test_felica_restore_uses_rfal_update_and_readback(void)
{
    char *source = read_file("m1_csrc/nfc_t2t_restore.c");
    char *restore_body = function_body(source, "static void restore_felica_dump(");
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "m1_message_box_choice"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "ctx->dump.valid_bits"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "restore_cancelled"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "rfalNfcfPollerUpdate"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "felica_build_read_without_encryption"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "felica_parse_read_without_encryption"));
    TEST_ASSERT_NOT_NULL(strstr(restore_body, "memcmp(readback, data"));
    free(source);

    source = read_file("m1_csrc/nfc_t2t_restore.c");
    char *entry_body = function_body(source, "void nfc_tool_restore_dump(");
    TEST_ASSERT_NOT_NULL(strstr(entry_body, "M1NFC_FAM_FELICA"));
    TEST_ASSERT_NOT_NULL(strstr(entry_body, "restore_felica_dump(ctx)"));
    free(source);
}

void test_supported_card_info_renderers_are_wired(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *info_body = function_body(nfc, "void m1_nfc_info_more_draw(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_supported_parse"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_info_myki_parse"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_info_itso_parse"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"myki\""));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"ITSO card\""));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_TRT"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Balance\", result.balance, \"RMB\", 26"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SONICARE_HEAD_WHITE"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_ALL_IN_ONE"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Rides left: %u"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Time: %02lu:%02lu:%02lu"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_info_mykey_parse"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "MyKey activity"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Operations: %lu"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "No history available"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_supported_parse_classic"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "CSC Service Works"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Balance\", result.balance, \"USD\", 30"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Top-up\", result.refill_balance, \"USD\", 40"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_HWORLD"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "H World hotel key"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "In:  %04u-%02u-%02u %02u:%02u"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Out: %04u-%02u-%02u %02u:%02u"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_METROMONEY"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Balance\", result.balance, \"GEL\", 46"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_WASHCITY"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Balance\", result.balance, \"EUR\", 46"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_MICROEL"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Current\", result.balance, \"EUR\", 38"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Previous\", result.previous_balance, \"EUR\", 54"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_MIZIP"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"MiZIP\""));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_HI"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "HI! card"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_AIME"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_AIC"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_info_aic_parse"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_supported_aic_vendor"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Amusement IC"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "AIC access"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "aic_serial_valid"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Access code:"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Checksum: %s"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_TWO_CITIES"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Troika + Plantain"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "PN: %llu"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "TB: %lu RUB"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_BANAPASS"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Blank access block"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Invalid value block"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Banapass data"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "NFC_SUPPORTED_UMARSH"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Umarsh dates"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "\"Balance\", result.balance, \"RUR\", 58"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_info_date"));
    char *desfire_file = function_body(nfc, "static bool nfc_info_desfire_file(");
    TEST_ASSERT_NOT_NULL(strstr(desfire_file, "length > NFC_DUMP_BUF_SIZE - offset"));
    TEST_ASSERT_NOT_NULL(strstr(desfire_file, "nfc_desfire_file_settings_parse"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_supported_parse"));
    char *money = function_body(nfc, "static void nfc_info_money(");
    TEST_ASSERT_NOT_NULL(strstr(money, "\"%s: %lu.%02lu %s\""));
    char *info_keys = function_body(nfc, "static int nfc_info_kp_handler(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "s_info_mykey_transaction + 1U < result.history_count"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "result.type == NFC_SUPPORTED_BANAPASS"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "result.type == NFC_SUPPORTED_UMARSH"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "pages = 5U"));
    free(nfc);
}

void test_felica_listener_rfal_polling_and_block_tx_are_wired(void)
{
    char *listener = read_file("NFC/NFC_drv/legacy/nfc_listener.c");
    TEST_ASSERT_NOT_NULL(strstr(listener, "discParam.techs2Find = RFAL_NFC_LISTEN_TECH_F"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "discParam.lmConfigPF.SENSF_RES"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "discParam.lmConfigPF.SC"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "CeHandleFelicaRx(s_ceRxData, rxBits)"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "felica_listener_handle_request"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "rfalConvBytesToBits(g_ceTxLenBytes)"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "head.tech != M1NFC_TECH_F"));
    free(listener);

    char *features = read_file("Drivers/BSP/Components/ST25R3916/rfal_features.h");
    TEST_ASSERT_NOT_NULL(strstr(features, "RFAL_SUPPORT_MODE_LISTEN_NFCF              true"));
    free(features);
}

void test_emv_live_poller_selects_and_reads_bounded_records(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *emv_body = function_body(poller, "static bool m1_emv_read(");
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "select_ppse"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "NFC_EMV_FIELD_AID"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "nfc_emv_build_gpo"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "0xB2"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "records < 32U"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "first > last"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "nfc_ctx_refresh_ui"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "m1_emv_get_data(dev, 0x9F4F"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "nfc_emv_log_decode"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "count > NFC_EMV_TRANSACTION_MAX"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "records_read"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "sfi <= 3U"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "record <= 5U"));
    TEST_ASSERT_NOT_NULL(strstr(emv_body, "goto extra"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *family_body = function_body(poller, "static void nfc_a_fill_uid_and_family(");
    TEST_ASSERT_NOT_NULL(strstr(family_body, "m1_emv_read(dev)"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "void ReadCycle(void)");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "head.family != M1NFC_FAM_EMV"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "memcpy(NFC_ID, nfcDevice->nfcid, NFC_ID_LEN)"));
    TEST_ASSERT_NULL(strstr(read_body, "i < 20"));
    free(poller);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    TEST_ASSERT_NOT_NULL(strstr(file, "devtype = \"EMV\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"Cardholder name\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"PAN length: %u\\r\\n\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"Application interchange profile\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"PIN try counter\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "NFC_EMV_SAVE_UINT"));
    free(file);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_emv_load(c, file_path)"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "data.v.u32 > capacity"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "data.v.hex.out_len != *length"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Effective day\""));
    free(storage);

    char *nfc = read_file("m1_csrc/m1_nfc.c");
    char *info_body = function_body(nfc, "void m1_nfc_info_more_draw(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_body, "M1NFC_FAM_EMV"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "nfc_emv_format_pan"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Exp:%02X/%02X PIN:%u"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Record %u/%u ATC:%u"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "Amount:%llu"));
    TEST_ASSERT_NOT_NULL(strstr(info_body, "No transaction logs"));
    free(nfc);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *info_keys = function_body(nfc, "static int nfc_info_kp_handler(void)");
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "M1NFC_FAM_EMV"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "% 2U"));
    TEST_ASSERT_NOT_NULL(strstr(info_keys, "s_info_emv_transaction + 1U < ctx->emv.transaction_count"));
    free(nfc);
}

void test_nfcb_metadata_and_iso_dep_ndef_read_are_wired(void)
{
    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    char *fill_body = function_body(ctx, "uint8_t FillNfcContextFromDevice(");
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "sensbRes.appData"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "sensbRes.protInfo"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "c->head.b.is_iso_dep"));
    TEST_ASSERT_NOT_NULL(strstr(fill_body, "RFAL_NFC_INTERFACE_ISODEP"));
    free(ctx);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "void ReadCycle(void)");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "SET_FAMILY(\"ISO14443-4B\")"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "m1_t4t_read_ndef(nfcDevice)"));
    free(poller);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "nfc_nfcb_parse_metadata"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Application data\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Protocol info\""));
    free(storage);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "devtype = \"ISO14443-4B\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Application data\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Protocol info\""));
    free(file);
}

void test_nfcv_security_capture_and_persistence_are_bounded(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "static void m1_nfcv_read(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "rfalNfcvPollerTransceiveReq(0x2C"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfcv_parse_security_status"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "total = blockCount > 256U"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "ctx->nfcv_dsfid = memory_info.dsfid"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "ctx->nfcv_afi = memory_info.afi"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "ctx->nfcv_ic_ref = memory_info.ic_ref"));
    free(poller);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Block Count\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Security Status:\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "loaded == expected"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"Block size\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"DSFID\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"AFI\""));
    TEST_ASSERT_NOT_NULL(strstr(storage, "\"IC Reference\""));
    free(storage);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Block Count: %lu"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "Block Size: %u"));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"Security Status\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"DSFID\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"AFI\""));
    TEST_ASSERT_NOT_NULL(strstr(save_body, "\"IC Reference\""));
    free(file);
}

void test_cli_dump_save_is_non_overwriting(void)
{
    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "bool nfc_profile_save(");
    TEST_ASSERT_NOT_NULL(strstr(save_body, "FA_CREATE_ALWAYS"));
    free(file);
    file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *new_body = function_body(file, "bool nfc_profile_save_new(");
    TEST_ASSERT_NOT_NULL(strstr(new_body, "FA_CREATE_NEW"));
    free(file);

    char *cli = read_file("m1_csrc/m1_cli.c");
    char *dump_body = function_body(cli, "static cli_nfc_dump_result_t cli_nfc_dump_run(");
    bool wired = strstr(dump_body, "nfc_read_sync(request->timeout_ms)") != NULL &&
                 strstr(dump_body, "nfc_profile_save_new(path, ctx)") != NULL &&
                 strstr(dump_body, "nfc_ctx_set_manual_pwd(request->key)") != NULL &&
                 strstr(dump_body, "NFC_AUTH_KEY_ULC") != NULL &&
                 strstr(dump_body, "nfc_ctx_clear_manual_pwd();") != NULL &&
                 strstr(dump_body, "nfc_ctx_clear_auth_key();") != NULL &&
                 strstr(dump_body, "nfc_dump_protocol_matches(request->protocol") != NULL &&
                 strstr(dump_body, "nfc_dump_protocol_is_nfca(request->protocol)") != NULL &&
                 strstr(dump_body, "nfc_poller_set_profile(NFC_POLL_PROFILE_NORMAL);") != NULL;
    free(cli);
    TEST_ASSERT_TRUE(wired);
}

void test_skylanders_live_read_uses_derived_keys_with_dictionary_fallback(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "static void m1_read_mifareclassic(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "bool skylanders = false"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_supported_skylanders_key(uid4, 0, key)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "skylanders = true"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "else if (skylanders || disney || saflok)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_supported_skylanders_key(uid4, (uint8_t)sector, key)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "memset(key, 0, sizeof(key))"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "while (!sectorAuthed && mfc_key_iter_next(&iter, key))"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "bool disney = false"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "dev->nfcidLen == 7U"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_supported_disney_key(dev->nfcid, key)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "auth_cmd = auth_a ? MFC_AUTH_CMD_A : MFC_AUTH_CMD_B"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "bool saflok = false"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_supported_saflok_key(uid4, key)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "else if (saflok) memset(key, 0xFF, sizeof(key))"));
    free(poller);
}

void test_mfc_key_cache_read_and_save_lifecycle(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_body = function_body(poller, "static void m1_read_mifareclassic(");
    char *cached = strstr(read_body, "mfc_cached_auth(cache_path");
    char *rewind = strstr(read_body, "mfc_key_iter_rewind(&iter)");
    TEST_ASSERT_NOT_NULL(cached);
    TEST_ASSERT_NOT_NULL(rewind);
    TEST_ASSERT_TRUE(cached < rewind);
    TEST_ASSERT_NOT_NULL(strstr(read_body, "mfc_key_cache_path(dev->nfcid"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "key_a_mask |= UINT64_C(1) << sector"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "key_b_mask |= UINT64_C(1) << sector"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "ctx->mfc_key_a_mask = key_a_mask"));
    free(poller);

    poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *cache_body = function_body(poller, "static bool mfc_cached_auth(");
    TEST_ASSERT_NOT_NULL(strstr(cache_body, "nfcfio_open_read"));
    TEST_ASSERT_NOT_NULL(strstr(cache_body, "mfc_key_cache_parse_record"));
    TEST_ASSERT_NOT_NULL(strstr(cache_body, "cached_sector != sector"));
    TEST_ASSERT_NOT_NULL(strstr(cache_body, "mfc_auth(cstate"));
    TEST_ASSERT_NOT_NULL(strstr(cache_body, "nfcfio_close(&io)"));
    free(poller);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *cache_save = function_body(file, "static bool nfc_mfc_key_cache_save(");
    TEST_ASSERT_NOT_NULL(strstr(cache_save, "ctx->file.source_kind != LIVE_CARD"));
    TEST_ASSERT_NOT_NULL(strstr(cache_save, "Filetype: Flipper NFC keys"));
    TEST_ASSERT_NOT_NULL(strstr(cache_save, "Key %c map: %08lX%08lX"));
    TEST_ASSERT_NOT_NULL(strstr(cache_save, "Key %c sector %u: %s"));
    TEST_ASSERT_NOT_NULL(strstr(cache_save, "mfc_sector_block_count"));
    TEST_ASSERT_NOT_NULL(strstr(cache_save, "if (!ok) f_unlink(path)"));
    free(file);

    file = read_file("NFC/NFC_drv/common/nfc_file.c");
    char *save_body = function_body(file, "static bool nfc_profile_save_mode(");
    char *close = strstr(save_body, "m1_fb_close_file(&nfc_file)");
    char *save = strstr(save_body, "(void)nfc_mfc_key_cache_save(ctx)");
    TEST_ASSERT_NOT_NULL(close);
    TEST_ASSERT_NOT_NULL(save);
    TEST_ASSERT_TRUE(close < save);
    free(file);

    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    char *clear_body = function_body(ctx, "void nfc_ctx_clear_dump(");
    TEST_ASSERT_NOT_NULL(strstr(clear_body, "g_nfc_ctx.mfc_key_a_mask"));
    TEST_ASSERT_NOT_NULL(strstr(clear_body, "g_nfc_ctx.mfc_key_b_mask"));
    free(ctx);
}

void test_cli_scanner_uses_bounded_version_probe_and_new_children(void)
{
    char *cli = read_file("m1_csrc/m1_cli.c");
    char *run_body = function_body(cli, "static ReturnCode cli_nfc_scanner_run(");
    TEST_ASSERT_NOT_NULL(strstr(run_body, "nfc_poller_nxp_read_version(dev, version, true)"));
    TEST_ASSERT_NOT_NULL(strstr(run_body, "dev->type == RFAL_NFC_LISTEN_TYPE_NFCA"));
    TEST_ASSERT_NOT_NULL(strstr(run_body, "RFAL_NFC_INTERFACE_ISODEP"));
    TEST_ASSERT_NOT_NULL(strstr(run_body, "NFC_Polling_DeInit()"));
    TEST_ASSERT_NOT_NULL(strstr(run_body, "nfc_scanner_protocols_ex"));
    TEST_ASSERT_NOT_NULL(strstr(run_body, "cli_nfc_scanner_apdu_probe(dev)"));
    free(cli);

    cli = read_file("m1_csrc/m1_cli.c");
    char *probe_body = function_body(cli, "static uint16_t cli_nfc_scanner_apdu_probe(");
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "nfc_poller_t4t_apdu_exchange"));
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "nfc_scanner_apdu_success"));
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "NFC_SCANNER_TYPE4_TAG"));
    TEST_ASSERT_NOT_NULL(strstr(probe_body, "NFC_SCANNER_EMV"));
    free(cli);

    cli = read_file("m1_csrc/m1_cli.c");
    char *print_body = function_body(cli, "static void cli_nfc_scanner_print(");
    TEST_ASSERT_NOT_NULL(strstr(print_body, "i < 15U"));
    free(cli);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *nxp_body = function_body(poller, "uint8_t nfc_poller_nxp_read_version(");
    TEST_ASSERT_NOT_NULL(strstr(nxp_body, "return nxp_read_version(dev, version, wrapped)"));
    free(poller);
}

void test_xiaomi_auth_action_and_uid_session_are_wired(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Auth as Xiaomi\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "case 18: nfc_tool_auth_xiaomi()"));
    char *action = function_body(nfc, "static void nfc_tool_auth_xiaomi(void)");
    TEST_ASSERT_NOT_NULL(strstr(action, "nfc_ctx_set_auth_owner(NFC_AUTH_KEY_XIAOMI)"));
    TEST_ASSERT_NOT_NULL(strstr(action, "nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_ULTRALIGHT)"));
    free(nfc);

    nfc = read_file("m1_csrc/m1_nfc.c");
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_ctx_auth_pending(NFC_AUTH_KEY_XIAOMI)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "expected_family == M1NFC_FAM_ULTRALIGHT && !xiaomi"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "\"Xiaomi auth\""));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "desfire || xiaomi"));
    free(nfc);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_tag = function_body(poller, "static void m1_t2t_read_ntag(");
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "ntag_generate_xiaomi_pwd(ctx->head.uid"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "PwdAuth_Ntag(pwd, pack_rx)"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "nfc_ctx_clear_auth_key()"));
    free(poller);
}

void test_type4_specific_read_uses_shared_worker_and_save(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read Type 4 Tag\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 19: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_T4T)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "!valid_family"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "expected_family == M1NFC_FAM_T4T"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "\"NDEF: %u B\""));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "if (!nfc_extra_wait_read())"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_read_more_options_save()"));
    free(nfc);
}

void test_emv_specific_read_uses_shared_worker_and_save(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read EMV\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 20: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_EMV)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "expected_family == M1NFC_FAM_EMV"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->emv.transaction_count"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "\"Logs: %u\""));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "!valid_family"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_read_more_options_save()"));
    free(nfc);
}

void test_ntag4xx_specific_read_uses_shared_worker_and_save(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read NTAG4xx\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 21: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_NTAG4XX)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "expected_family == M1NFC_FAM_NTAG4XX"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "\"Version: OK\""));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "!valid_family"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_read_more_options_save()"));
    free(nfc);
}

void test_specific_read_wait_and_key_formatting_are_shared(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "nfc_extra_wait_read()) return;"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "static bool nfc_extra_wait_read(void)"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "Q_EVENT_NFC_START_READ"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "Q_EVENT_NFC_READ_COMPLETE"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "Q_EVENT_KEYPAD"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "return false"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "return true"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "static void nfc_extra_read_ul_common("));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "if (!nfc_extra_wait_read())"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "nfc_desfire_format_hex(key_row"));
    TEST_ASSERT_EQUAL_UINT(3, count_occurrences(nfc, "nfc_extra_draw_prompt("));
    TEST_ASSERT_EQUAL_UINT(3, count_occurrences(nfc, "nfc_extra_draw_result("));
    free(nfc);
}

void test_felica_specific_read_uses_shared_worker_and_save(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read FeliCa\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 22: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_FELICA)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "expected_family == M1NFC_FAM_FELICA"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "\"Blocks: %u\""));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->dump.unit_count"));
    free(nfc);
}

void test_st25tb_specific_read_uses_shared_worker_and_save(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read ST25TB\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 23: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_ST25TB)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "expected_family == M1NFC_FAM_ST25TB"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "\"Blocks: %u\""));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->dump.unit_count"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_read_more_options_save()"));
    free(nfc);
}

void test_slix_specific_read_rejects_generic_nfcv(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read SLIX\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 24: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_15693)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "bool slix_read = expected_family == M1NFC_FAM_15693"));
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "!nfc_slix_type_name(c->head.uid, c->head.uid_len)"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "\"Blocks: %u\""));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->dump.unit_count"));
    free(nfc);
}

void test_mfc_plus_specific_read_requires_plus_identity(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read MIFARE Plus\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 25: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_PLUS)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "bool plus_read = expected_family == NFC_EXTRA_READ_PLUS"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "nfc_mfc_plus_identify_card(c->head.a.sak"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->head.a.ats, c->head.a.ats_len"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->desfire.version_valid ? NFC_DESFIRE_VERSION_SIZE"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "plus_read || nfcv_read || expected_family == M1NFC_FAM_FELICA"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->dump.unit_count"));
    free(nfc);
}

void test_nfcv_specific_read_accepts_base_technology(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Read ISO15693-3\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "case 26: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_NFCV)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "bool nfcv_read = expected_family == NFC_EXTRA_READ_NFCV"));
    TEST_ASSERT_NOT_NULL(strstr(read_body,
        "nfcv_read ? c->head.tech == M1NFC_TECH_V"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "plus_read || nfcv_read"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->dump.unit_count"));
    free(nfc);
}

void test_iso14443_base_reads_validate_activation(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "NFC_EXTRA_ACTIONS_COUNT  31"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "case 27: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_3A)"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "case 28: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_3B)"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "case 29: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_4A)"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "case 30: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_4B)"));
    char *read_body = function_body(nfc, "static void nfc_extra_read_ul_common(");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "bool base_read = expected_family >= NFC_EXTRA_READ_3A"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->head.tech == M1NFC_TECH_A"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->head.family != M1NFC_FAM_ST25TB"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->head.a.ats_len > 0U"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "c->head.b.is_iso_dep"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "base_read ? \"Base read OK\""));
    free(nfc);
}

void test_manual_classic_mini_uses_momentum_layout(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "#define NFC_ADD_TYPE_COUNT 17"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Mifare Classic Mini\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "{0x08, 0x00}, /* MFC Mini */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "0x09, /* MFC Mini */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "20,  /* MFC Mini: 20 blocks */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "uid_byte_count == 7U"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "atqa0 |= 0x40U"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "mfc_generate_dump(g_nfc_dump_buf, units"));
    free(nfc);
}

void test_manual_ntag203_has_typed_pages_and_defaults(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "#define NFC_ADD_TYPE_COUNT 17"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"NTAG203\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "42,  /* NTAG203: 42 pages */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "if (type_sel == NFC_ADD_NTAG203)"));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "ntag203_apply_defaults(g_nfc_dump_buf, (size_t)units * usize)"));
    free(nfc);
}

void test_manual_original_ultralight_has_16_pages_and_defaults(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Mifare Ultralight\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "16,  /* Ultralight: 16 pages */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "if (type_sel == NFC_ADD_ULTRALIGHT)"));
    TEST_ASSERT_NOT_NULL(strstr(nfc,
        "mf_ultralight_apply_defaults(g_nfc_dump_buf, (size_t)units * usize)"));
    free(nfc);
}

void test_manual_ultralight_ev1_versions_are_persistent(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Mifare Ultralight EV1 11\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Mifare Ultralight EV1 H11\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Mifare Ultralight EV1 21\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"Mifare Ultralight EV1 H21\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "type_sel <= NFC_ADD_UL_EV1_H21"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "mf_ultralight_ev1_apply_defaults(g_nfc_dump_buf"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "nfc_ctx_set_t2t_version(version, sizeof(version))"));
    free(nfc);

    char *ctx = read_file("NFC/NFC_drv/common/nfc_ctx.c");
    TEST_ASSERT_NOT_NULL(strstr(ctx, "s_t2t_version_len = 0;"));
    free(ctx);

    char *file = read_file("NFC/NFC_drv/common/nfc_file.c");
    TEST_ASSERT_NOT_NULL(strstr(file, "nfc_ctx_get_t2t_version(version) == sizeof(version)"));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"Mifare version\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "ctx->t2t.signature"));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"Counter %u: %lu\\r\\n\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"Tearing %u\""));
    TEST_ASSERT_NOT_NULL(strstr(file, "\"Failed authentication attempts: %lu\\r\\n\""));
    free(file);

    char *storage = read_file("NFC/NFC_drv/common/nfc_storage.c");
    TEST_ASSERT_NOT_NULL(strstr(storage, "c->t2t.counters[i] = data.v.u32"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "data.buf = &c->t2t.tearing[i]"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "data.buf = c->t2t.signature"));
    TEST_ASSERT_NOT_NULL(strstr(storage, "c->t2t.auth_attempts = data.v.u32"));
    free(storage);
}

void test_nfc_rpc_read_shares_bounded_worker_lifecycle(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "bool nfc_read_sync(uint32_t timeout_ms)"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "int nfc_rpc_read(uint8_t *result, size_t capacity"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "m1_rpc_nfc_read_format(result, capacity"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "m1_device_stat.op_mode == M1_OPERATION_MODE_SUB_FUNC_RUNNING"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "ReturnCode nfc_apdu_session_start(uint8_t protocol, bool raw_mode"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "int nfc_rpc_apdu(uint8_t protocol"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "nfc_apdu_session_stop();"));
    char *read_body = function_body(nfc, "bool nfc_read_sync(uint32_t timeout_ms)");
    TEST_ASSERT_NOT_NULL(strstr(read_body, "menu_nfc_deinit();"));
    TEST_ASSERT_NOT_NULL(strstr(read_body, "Q_EVENT_NFC_READ_COMPLETE"));
    free(nfc);

    char *cli = read_file("m1_csrc/m1_cli.c");
    TEST_ASSERT_NOT_NULL(strstr(cli, "bool read_complete = nfc_read_sync(request->timeout_ms);"));
    TEST_ASSERT_NOT_NULL(strstr(cli, "nfc_apdu_session_start(request->protocol, request->raw_mode, &dev)"));
    TEST_ASSERT_NOT_NULL(strstr(cli, "else if (!rfalNfcIsDevActivated(rfalNfcGetState()) ||"));
    TEST_ASSERT_NOT_NULL(strstr(cli, "rfalNfcGetActiveDevice(&dev) != RFAL_ERR_NONE || !dev"));
    free(cli);

    char *rpc = read_file("m1_csrc/m1_rpc.c");
    TEST_ASSERT_NOT_NULL(strstr(rpc, "case RPC_CMD_NFC_READ:"));
    TEST_ASSERT_NOT_NULL(strstr(rpc, "nfc_rpc_read(response, sizeof(response), 5000U)"));
    TEST_ASSERT_NOT_NULL(strstr(rpc, "m1_rpc_send_frame(RPC_CMD_NFC_READ_RESP"));
    TEST_ASSERT_NOT_NULL(strstr(rpc, "case RPC_CMD_NFC_APDU:"));
    TEST_ASSERT_NOT_NULL(strstr(rpc, "m1_rpc_nfc_apdu_parse(f->payload"));
    TEST_ASSERT_NOT_NULL(strstr(rpc, "m1_rpc_send_frame(RPC_CMD_NFC_APDU_RESP"));
    free(rpc);
}

void test_raw_keep_field_requires_success_and_current_activation(void)
{
    char *cli = read_file("m1_csrc/m1_cli.c");
    char *cleanup = function_body(cli, "static ReturnCode cli_nfc_apdu_run(");
    TEST_ASSERT_NOT_NULL(strstr(cleanup, "request->keep_field && err == RFAL_ERR_NONE"));
    TEST_ASSERT_NOT_NULL(strstr(cleanup,
        "rfalNfcGetActiveDevice(&dev) == RFAL_ERR_NONE && dev"));
    TEST_ASSERT_NOT_NULL(strstr(cleanup, "cli_nfc_polling_stop();"));
    free(cli);
}

void test_listener_uses_direct_t2t_loop_and_shared_cleanup(void)
{
    char *listener = read_file("NFC/NFC_drv/legacy/nfc_listener.c");
    TEST_ASSERT_NOT_NULL(strstr(listener, "g_persona = EMU_PERSONA_NFCV"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "rfalNfcvPollerInitialize()"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfcv_listener_handle_request("));
    TEST_ASSERT_NOT_NULL(strstr(listener, "s_nfcv_listener.block_access = nfc_slix_listener_block_access"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "s_nfcv_listener.custom_handler = nfc_slix_listener_handle"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "s_nfcv_listener.privacy = ctx->slix_privacy"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "if (g_persona == EMU_PERSONA_NFCV)"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "ceT2TDirectLoop(s_ceRxData, firstCmdLen)"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "ntag_sector_select_step(&sector, i2c, cmd, cmdLen)"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "ntag_i2c_page(pageCnt, sector.sector, cmd[1])"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_mfu_version_capabilities(version, sizeof(version), &caps)"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_mfu_counter_add(&nfc_ctx_get()->t2t.counters[cmd[1]]"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_ctx_get()->t2t.tearing[cmd[1]]"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_ctx_get()->t2t.signature"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_mfu_authenticate("));
    TEST_ASSERT_NOT_NULL(strstr(listener, "ceT2TWritePage(page, sector.sector, cmd[1]"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_mfu_prepare_write(access, page_count"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "case 0xA0:"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "access.write_pending"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "cmdLen == 16U"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "case 0xA6:"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "cmdLen != 67U"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "cmd[1] != 0xF0U || cmd[2] != 0xFFU"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_mfu_single_counter_read(&access"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "case 0x4B:"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "cmdLen != 21U"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "access.vctid"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_mfu_mirror_start(&access"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_mfu_mirror_page(&access"));
    TEST_ASSERT_NOT_NULL(strstr(listener, "nfc_ctx_get_t2t_page(pageCnt - 1U, password)"));
    TEST_ASSERT_NULL(strstr(listener, "CeHandleT2TCmdRx"));
    free(listener);

    char *app = read_file("NFC/app_x-cube-nfcx.c");
    char *deinit = function_body(app, "void NFC_Listening_DeInit(void)");
    TEST_ASSERT_NOT_NULL(strstr(deinit, "rfalNfcDeactivate(RFAL_NFC_DEACTIVATE_IDLE)"));
    free(app);
}

void test_t2t_rejected_commands_reset_password_and_ulc_auth(void)
{
    char *listener = read_file("NFC/NFC_drv/legacy/nfc_listener.c");
    char *loop = function_body(listener, "static __attribute__((noinline)) void ceT2TDirectLoop(");
    TEST_ASSERT_NOT_NULL(strstr(loop, "command_silent:"));
    TEST_ASSERT_NOT_NULL(strstr(loop, "command_nak:"));
    TEST_ASSERT_TRUE(count_occurrences(loop, "access.authenticated = false;") >= 2);
    TEST_ASSERT_TRUE(count_occurrences(loop,
        "nfc_ulc_listener_auth_reset(&s_ulc_listener_auth);") >= 2);
    TEST_ASSERT_EQUAL_UINT(1, count_occurrences(loop, "ceDirectTxShort(0x00)"));
    TEST_ASSERT_TRUE(count_occurrences(loop, "goto command_nak;") >= 10);
    TEST_ASSERT_TRUE(count_occurrences(loop, "goto command_silent;") >= 10);
    free(listener);
}

void test_i2c_restore_uses_linear_order_and_verified_sector_writes(void)
{
    char *restore = read_file("m1_csrc/nfc_t2t_restore.c");
    char *body = function_body(restore, "void nfc_tool_restore_dump(void)");
    TEST_ASSERT_NOT_NULL(strstr(body, "ntag_i2c_model(page_count, version)"));
    TEST_ASSERT_NOT_NULL(strstr(body, "ntag_i2c_restore_page(page_count, index)"));
    TEST_ASSERT_NOT_NULL(strstr(body,
        "nfc_poller_t2t_write_linear(page_count, i2c, page, data, &sector)"));
    free(restore);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *write = function_body(poller, "ReturnCode nfc_poller_t2t_write_linear(");
    TEST_ASSERT_NOT_NULL(strstr(write, "ntag_i2c_poller_page(page_count, page"));
    TEST_ASSERT_NOT_NULL(strstr(write, "rfalT2TPollerSectorSelect(selected_sector)"));
    TEST_ASSERT_NOT_NULL(strstr(write, "rfalT2TPollerWrite(write_page, data)"));
    TEST_ASSERT_NOT_NULL(strstr(write, "memcmp(readback, data, 4U)"));
    free(poller);
}

void test_mfu_default_password_and_successful_credentials_are_captured(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_tag = function_body(poller, "static void m1_t2t_read_ntag(");
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "caps.password_auth"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "(dump[access_offset] & 0x07U) == 0U"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "memset(pwd, 0xFF, sizeof(pwd))"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "authenticated = PwdAuth_Ntag(pwd, pack_rx) == RFAL_ERR_NONE"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "ntag_capture_password(dump, dumpSize, max_page, i2c, pwd, pack_rx"));
    free(poller);
}

void test_legacy_ultralight_fallback_probes_ntag203_page_41(void)
{
    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    char *read_tag = function_body(poller, "static void m1_t2t_read_ntag(");
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "nfc_poller_ulc_authenticate_session()"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "rfalT2TPollerRead(41U, buf, sizeof(buf), &rcvLen)"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "ntag_legacy_page_count(page_41_read)"));
    TEST_ASSERT_NOT_NULL(strstr(read_tag, "page_41_read ? \"NTAG203\" : \"Mifare Ultralight\""));
    free(poller);
}

void test_manual_ntag_i2c_variants_share_bounded_generator(void)
{
    char *nfc = read_file("m1_csrc/m1_nfc.c");
    TEST_ASSERT_NOT_NULL(strstr(nfc, "#define NFC_ADD_TYPE_COUNT 17"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"NTAG I2C 1k\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"NTAG I2C 2k\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"NTAG I2C Plus 1k\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "\"NTAG I2C Plus 2k\""));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "231, /* NTAG I2C 1k */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "485, /* NTAG I2C 2k */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "236, /* NTAG I2C Plus 1k */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "492, /* NTAG I2C Plus 2k */"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "ntag_i2c_apply_defaults(g_nfc_dump_buf"));
    TEST_ASSERT_NOT_NULL(strstr(nfc, "type_sel >= NFC_ADD_NTAG_I2C_PLUS_1K"));
    free(nfc);

    char *poller = read_file("NFC/NFC_drv/legacy/nfc_poller.c");
    TEST_ASSERT_NOT_NULL(strstr(poller, "ntag_i2c_version_page_count(version"));
    TEST_ASSERT_NOT_NULL(strstr(poller, "ntag_i2c_poller_page(max_page, blk"));
    TEST_ASSERT_NOT_NULL(strstr(poller, "rfalT2TPollerSectorSelect(selected_sector)"));
    TEST_ASSERT_NOT_NULL(strstr(poller, "for (uint16_t blk = 0; blk < max_page;)"));
    TEST_ASSERT_NOT_NULL(strstr(poller, "nfc_poller_mfu_capture_metadata(version, ver_ok ? sizeof(version)"));
    TEST_ASSERT_NOT_NULL(strstr(poller, "ctx->t2t.metadata_valid |= NFC_MFU_SIGNATURE_VALID"));
    TEST_ASSERT_NOT_NULL(strstr(poller, "rfalT2TPollerRead((uint8_t)(pages - 3U), response"));
    free(poller);

    char *cli = read_file("m1_csrc/m1_cli.c");
    TEST_ASSERT_NOT_NULL(strstr(cli, "nfc_poller_mfu_capture_metadata(version, version_len, false)"));
    TEST_ASSERT_NOT_NULL(strstr(cli, "ctx->t2t.metadata_valid & NFC_MFU_SIGNATURE_VALID"));
    TEST_ASSERT_NOT_NULL(strstr(cli, "&ctx->t2t.tearing[caps.counter_first]"));
    free(cli);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_emulation_data_preserves_10_byte_uid_length);
    RUN_TEST(test_role_switch_defers_initialization_to_worker);
    RUN_TEST(test_only_real_card_detections_notify_the_ui);
    RUN_TEST(test_module_exit_uses_bounded_worker_shutdown);
    RUN_TEST(test_detect_reader_partial_card_path_is_wired);
    RUN_TEST(test_ulc_custom_key_action_is_wired);
    RUN_TEST(test_ulc_dictionary_attack_uses_bounded_fresh_read_sessions);
    RUN_TEST(test_mfc_user_dictionary_precedes_system_and_rewinds_to_user);
    RUN_TEST(test_desfire_custom_key_uses_shared_apdu_and_bounded_read);
    RUN_TEST(test_ntag4xx_detection_model_and_persistence_are_wired);
    RUN_TEST(test_t4t_ndef_poller_write_is_bounded_and_commits_length_last);
    RUN_TEST(test_t4t_ndef_persistence_and_info_are_wired);
    RUN_TEST(test_mfc_restore_authenticates_and_verifies_each_block);
    RUN_TEST(test_mfc_plus_sl2_identity_and_storage_are_wired);
    RUN_TEST(test_desfire_file_discovery_is_persistent_and_navigable);
    RUN_TEST(test_st25tb_typed_read_and_persistence_are_wired);
    RUN_TEST(test_slix_identification_reaches_live_and_saved_titles);
    RUN_TEST(test_st25tb_restore_is_confirmed_bounded_and_verified);
    RUN_TEST(test_nfcv_restore_writes_and_verifies_each_valid_block);
    RUN_TEST(test_slix_unlock_uses_random_number_then_set_password);
    RUN_TEST(test_felica_read_captures_momentum_id_block_after_data_blocks);
    RUN_TEST(test_aic_saved_info_uses_bounded_sd_tables);
    RUN_TEST(test_felica_restore_uses_rfal_update_and_readback);
    RUN_TEST(test_supported_card_info_renderers_are_wired);
    RUN_TEST(test_felica_listener_rfal_polling_and_block_tx_are_wired);
    RUN_TEST(test_emv_live_poller_selects_and_reads_bounded_records);
    RUN_TEST(test_nfcb_metadata_and_iso_dep_ndef_read_are_wired);
    RUN_TEST(test_nfcv_security_capture_and_persistence_are_bounded);
    RUN_TEST(test_cli_dump_save_is_non_overwriting);
    RUN_TEST(test_skylanders_live_read_uses_derived_keys_with_dictionary_fallback);
    RUN_TEST(test_mfc_key_cache_read_and_save_lifecycle);
    RUN_TEST(test_cli_scanner_uses_bounded_version_probe_and_new_children);
    RUN_TEST(test_xiaomi_auth_action_and_uid_session_are_wired);
    RUN_TEST(test_type4_specific_read_uses_shared_worker_and_save);
    RUN_TEST(test_emv_specific_read_uses_shared_worker_and_save);
    RUN_TEST(test_ntag4xx_specific_read_uses_shared_worker_and_save);
    RUN_TEST(test_specific_read_wait_and_key_formatting_are_shared);
    RUN_TEST(test_felica_specific_read_uses_shared_worker_and_save);
    RUN_TEST(test_st25tb_specific_read_uses_shared_worker_and_save);
    RUN_TEST(test_slix_specific_read_rejects_generic_nfcv);
    RUN_TEST(test_mfc_plus_specific_read_requires_plus_identity);
    RUN_TEST(test_nfcv_specific_read_accepts_base_technology);
    RUN_TEST(test_iso14443_base_reads_validate_activation);
    RUN_TEST(test_manual_classic_mini_uses_momentum_layout);
    RUN_TEST(test_manual_ntag203_has_typed_pages_and_defaults);
    RUN_TEST(test_manual_original_ultralight_has_16_pages_and_defaults);
    RUN_TEST(test_manual_ultralight_ev1_versions_are_persistent);
    RUN_TEST(test_t2t_rejected_commands_reset_password_and_ulc_auth);
    RUN_TEST(test_i2c_restore_uses_linear_order_and_verified_sector_writes);
    RUN_TEST(test_mfu_default_password_and_successful_credentials_are_captured);
    RUN_TEST(test_legacy_ultralight_fallback_probes_ntag203_page_41);
    RUN_TEST(test_manual_ntag_i2c_variants_share_bounded_generator);
    RUN_TEST(test_nfc_rpc_read_shares_bounded_worker_lifecycle);
    RUN_TEST(test_raw_keep_field_requires_success_and_current_activation);
    RUN_TEST(test_listener_uses_direct_t2t_loop_and_shared_cleanup);
    return UNITY_END();
}
