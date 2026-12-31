/* See COPYING.txt for license details. */

#include "unity.h"
#include "m1_fw_source.h"

#include <stdio.h>
#include <string.h>

#define MOCK_MAX_CALLS 32
#define MOCK_URL_LEN   256

static const char *s_responses[MOCK_MAX_CALLS];
static http_status_t s_forced_status[MOCK_MAX_CALLS];
static uint8_t s_response_count;
static uint8_t s_call_count;
static char s_urls[MOCK_MAX_CALLS][MOCK_URL_LEN];

http_status_t http_get(const char *url, char *response_buf, uint16_t buf_size,
                       uint8_t timeout_sec)
{
    (void)timeout_sec;
    if (s_call_count >= s_response_count)
        return HTTP_ERR_TIMEOUT;

    uint8_t call = s_call_count;
    snprintf(s_urls[call], sizeof(s_urls[call]), "%s", url);
    s_call_count++;

    size_t len = strlen(s_responses[call]);
    if (len >= buf_size)
    {
        memcpy(response_buf, s_responses[call], buf_size - 1U);
        response_buf[buf_size - 1U] = '\0';
        return HTTP_ERR_RESPONSE_TOO_LARGE;
    }

    memcpy(response_buf, s_responses[call], len + 1U);
    return s_forced_status[call];
}

http_status_t http_get_releases(const char *url, char *response_buf, uint16_t buf_size,
                                uint8_t timeout_sec)
{
    return http_get(url, response_buf, buf_size, timeout_sec);
}

void setUp(void)
{
    s_response_count = 0;
    s_call_count = 0;
    memset(s_responses, 0, sizeof(s_responses));
    memset(s_forced_status, 0, sizeof(s_forced_status));
    memset(s_urls, 0, sizeof(s_urls));
}

void tearDown(void) {}

static void push_response(const char *response)
{
    TEST_ASSERT_LESS_THAN_UINT8(MOCK_MAX_CALLS, s_response_count);
    s_responses[s_response_count++] = response;
}

static void push_response_status(const char *response, http_status_t status)
{
    push_response(response);
    s_forced_status[s_response_count - 1U] = status;
}

static fw_source_t hapax_source(uint8_t max_releases)
{
    fw_source_t source;
    memset(&source, 0, sizeof(source));
    source.type = FW_SOURCE_GITHUB_RELEASE;
    snprintf(source.github.owner, sizeof(source.github.owner), "hapaxx11");
    snprintf(source.github.repo, sizeof(source.github.repo), "M1");
    snprintf(source.asset_filter, sizeof(source.asset_filter), "_wCRC.bin");
    source.max_releases = max_releases;
    return source;
}

static const char s_page_12[] =
    "["
    "{\"tag_name\":\"v1\",\"assets\":[{\"name\":\"M1_v1_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/1\",\"size\":100}]},"
    "{\"tag_name\":\"v2\",\"assets\":[{\"name\":\"M1_v2_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/2\",\"size\":100}]}"
    "]";
static const char s_page_34[] =
    "["
    "{\"tag_name\":\"v3\",\"assets\":[{\"name\":\"M1_v3_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/3\",\"size\":100}]},"
    "{\"tag_name\":\"v4\",\"assets\":[{\"name\":\"M1_v4_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/4\",\"size\":100}]}"
    "]";
static const char s_page_5[] =
    "[{\"tag_name\":\"v5\",\"assets\":[{\"name\":\"M1_v5_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/5\",\"size\":100}]}]";
static const char s_page_empty_assets[] =
    "["
    "{\"tag_name\":\"v1\",\"assets\":[{\"name\":\"notes.txt\",\"browser_download_url\":\"https://example.invalid/notes\",\"size\":10}]},"
    "{\"tag_name\":\"v2\",\"assets\":[]}"
    "]";
static const char s_page_1[] =
    "[{\"tag_name\":\"v1\",\"assets\":[{\"name\":\"M1_v1_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/1\",\"size\":100}]}]";
static const char s_page_2[] =
    "[{\"tag_name\":\"v2\",\"assets\":[{\"name\":\"M1_v2_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/2\",\"size\":100}]}]";
static const char s_page_3[] =
    "[{\"tag_name\":\"v3\",\"assets\":[{\"name\":\"M1_v3_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/3\",\"size\":100}]}]";
static const char s_page_4[] =
    "[{\"tag_name\":\"v4\",\"assets\":[{\"name\":\"M1_v4_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/4\",\"size\":100}]}]";

static void test_fetches_all_releases_across_bounded_pages(void)
{
    TEST_ASSERT_EQUAL_UINT8(10, FW_RELEASE_MAX);
    push_response(s_page_12);
    push_response(s_page_34);
    push_response(s_page_5);

    fw_source_t source = hapax_source(5);
    fw_release_t releases[FW_RELEASE_MAX];
    http_status_t status = HTTP_ERR_TIMEOUT;
    uint8_t count = fw_source_fetch_releases(&source, releases, &status);

    TEST_ASSERT_EQUAL_UINT8(HTTP_OK, status);
    TEST_ASSERT_EQUAL_UINT8(5, count);
    TEST_ASSERT_EQUAL_UINT8(3, s_call_count);
    for (uint8_t i = 0; i < count; i++)
    {
        char tag[8];
        snprintf(tag, sizeof(tag), "v%u", (unsigned)(i + 1U));
        TEST_ASSERT_EQUAL_STRING(tag, releases[i].tag);
    }
    TEST_ASSERT_NOT_NULL(strstr(s_urls[0], "per_page=2"));
    TEST_ASSERT_NOT_NULL(strstr(s_urls[0], "page=1"));
    TEST_ASSERT_NOT_NULL(strstr(s_urls[1], "page=2"));
    TEST_ASSERT_NOT_NULL(strstr(s_urls[2], "page=3"));
}

static void test_page_advances_by_objects_not_matching_assets(void)
{
    push_response(s_page_empty_assets);
    push_response(s_page_3);

    fw_source_t source = hapax_source(3);
    fw_release_t releases[FW_RELEASE_MAX];
    http_status_t status = HTTP_ERR_TIMEOUT;
    uint8_t count = fw_source_fetch_releases(&source, releases, &status);

    TEST_ASSERT_EQUAL_UINT8(HTTP_OK, status);
    TEST_ASSERT_EQUAL_UINT8(1, count);
    TEST_ASSERT_EQUAL_STRING("v3", releases[0].tag);
    TEST_ASSERT_EQUAL_UINT8(2, s_call_count);
    TEST_ASSERT_NOT_NULL(strstr(s_urls[1], "page=2"));
}

static void test_oversized_page_retries_one_release_without_truncating(void)
{
    push_response_status(s_page_12, HTTP_ERR_RESPONSE_TOO_LARGE);
    push_response(s_page_1);
    push_response(s_page_2);
    push_response(s_page_3);
    push_response(s_page_4);
    push_response(s_page_5);

    fw_source_t source = hapax_source(5);
    fw_release_t releases[FW_RELEASE_MAX];
    http_status_t status = HTTP_ERR_TIMEOUT;
    uint8_t count = fw_source_fetch_releases(&source, releases, &status);

    TEST_ASSERT_EQUAL_UINT8(HTTP_OK, status);
    TEST_ASSERT_EQUAL_UINT8(5, count);
    TEST_ASSERT_EQUAL_UINT8(6, s_call_count);
    TEST_ASSERT_NOT_NULL(strstr(s_urls[0], "per_page=2"));
    TEST_ASSERT_NOT_NULL(strstr(s_urls[1], "per_page=1"));
    for (uint8_t i = 0; i < count; i++)
    {
        char tag[8];
        char page[16];
        snprintf(tag, sizeof(tag), "v%u", (unsigned)(i + 1U));
        snprintf(page, sizeof(page), "page=%u", (unsigned)(i + 1U));
        TEST_ASSERT_EQUAL_STRING(tag, releases[i].tag);
        TEST_ASSERT_NOT_NULL(strstr(s_urls[i + 1U], page));
    }
}

static void test_later_oversized_page_retries_at_the_same_offset(void)
{
    push_response(s_page_12);
    push_response_status(s_page_34, HTTP_ERR_RESPONSE_TOO_LARGE);
    push_response(s_page_3);
    push_response(s_page_4);

    fw_source_t source = hapax_source(4);
    fw_release_t releases[FW_RELEASE_MAX];
    http_status_t status = HTTP_ERR_TIMEOUT;
    uint8_t count = fw_source_fetch_releases(&source, releases, &status);

    TEST_ASSERT_EQUAL_UINT8(HTTP_OK, status);
    TEST_ASSERT_EQUAL_UINT8(4, count);
    TEST_ASSERT_EQUAL_UINT8(4, s_call_count);
    TEST_ASSERT_NOT_NULL(strstr(s_urls[2], "per_page=1"));
    TEST_ASSERT_NOT_NULL(strstr(s_urls[2], "page=3"));
    TEST_ASSERT_NOT_NULL(strstr(s_urls[3], "page=4"));
    for (uint8_t i = 0; i < count; i++)
    {
        char tag[8];
        snprintf(tag, sizeof(tag), "v%u", (unsigned)(i + 1U));
        TEST_ASSERT_EQUAL_STRING(tag, releases[i].tag);
    }
}

static void test_missing_assets_stop_at_the_request_ceiling(void)
{
    for (uint8_t i = 0; i < MOCK_MAX_CALLS; i++)
        push_response(s_page_empty_assets);

    fw_source_t source = hapax_source(3);
    snprintf(source.asset_filter, sizeof(source.asset_filter), "_missing.bin");
    fw_release_t releases[FW_RELEASE_MAX];
    http_status_t status = HTTP_ERR_TIMEOUT;
    uint8_t count = fw_source_fetch_releases(&source, releases, &status);

    TEST_ASSERT_EQUAL_UINT8(HTTP_OK, status);
    TEST_ASSERT_EQUAL_UINT8(0, count);
    TEST_ASSERT_EQUAL_UINT8(12, s_call_count);
}

static void test_latest_hapax_release_selects_flash_asset_and_preserves_order(void)
{
    static const char response[] =
        "["
        "{\"tag_name\":\"v10.1\",\"name\":\"Latest\", \"assets\":["
        "{\"name\":\"m1-assets.zip\",\"browser_download_url\":\"https://example.invalid/assets\",\"size\":50},"
        "{\"name\":\"M1_v10.1.bin\",\"browser_download_url\":\"https://example.invalid/plain\",\"size\":100},"
        "{\"name\":\"M1_v10.1.elf\",\"browser_download_url\":\"https://example.invalid/elf\",\"size\":100},"
        "{\"name\":\"M1_v10.1.hex\",\"browser_download_url\":\"https://example.invalid/hex\",\"size\":100},"
        "{\"name\":\"M1_v10.1_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/latest\",\"size\":100}]},"
        "{\"tag_name\":\"v10.0\",\"name\":\"Previous\", \"assets\":["
        "{\"name\":\"M1_v10.0_wCRC.bin\",\"browser_download_url\":\"https://example.invalid/previous\",\"size\":90}]}"
        "]";
    push_response(response);

    fw_source_t source = hapax_source(2);
    fw_release_t releases[FW_RELEASE_MAX];
    http_status_t status = HTTP_ERR_TIMEOUT;
    uint8_t count = fw_source_fetch_releases(&source, releases, &status);

    TEST_ASSERT_EQUAL_UINT8(HTTP_OK, status);
    TEST_ASSERT_EQUAL_UINT8(2, count);
    TEST_ASSERT_EQUAL_STRING("v10.1", releases[0].tag);
    TEST_ASSERT_EQUAL_STRING("M1_v10.1_wCRC.bin", releases[0].asset_name);
    TEST_ASSERT_EQUAL_STRING("https://example.invalid/latest", releases[0].download_url);
    TEST_ASSERT_EQUAL_STRING("v10.0", releases[1].tag);
}

static void test_sin360_release_assets_match_flashable_payloads(void)
{
    fw_source_t source;
    memset(&source, 0, sizeof(source));
    snprintf(source.github.owner, sizeof(source.github.owner), "sincere360");

    snprintf(source.github.repo, sizeof(source.github.repo), "M1_SiN360");
    snprintf(source.asset_filter, sizeof(source.asset_filter), "_SD.bin");
    TEST_ASSERT_TRUE(fw_source_asset_matches_source(&source, "M1_SiN360_v0.9.1.0_SD.bin"));
    TEST_ASSERT_FALSE(fw_source_asset_matches_source(&source, "M1_SiN360_v0.9.1.0.bin"));
    TEST_ASSERT_FALSE(fw_source_asset_matches_source(&source, "M1_SiN360_v0.9.1.0_SD.md5"));

    snprintf(source.github.repo, sizeof(source.github.repo), "M1_SiN360_ESP32");
    snprintf(source.asset_filter, sizeof(source.asset_filter), "m1_esp32_merged.bin");
    TEST_ASSERT_TRUE(fw_source_asset_matches_source(&source, "m1_esp32_merged.bin"));
    TEST_ASSERT_FALSE(fw_source_asset_matches_source(&source, "m1_esp32_merged.md5"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_fetches_all_releases_across_bounded_pages);
    RUN_TEST(test_page_advances_by_objects_not_matching_assets);
    RUN_TEST(test_oversized_page_retries_one_release_without_truncating);
    RUN_TEST(test_later_oversized_page_retries_at_the_same_offset);
    RUN_TEST(test_missing_assets_stop_at_the_request_ceiling);
    RUN_TEST(test_latest_hapax_release_selects_flash_asset_and_preserves_order);
    RUN_TEST(test_sin360_release_assets_match_flashable_payloads);
    return UNITY_END();
}
