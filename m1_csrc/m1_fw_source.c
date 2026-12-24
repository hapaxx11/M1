/* See COPYING.txt for license details. */

/*
 * m1_fw_source.c
 *
 * Firmware download source configuration and management.
 *
 * M1 Project
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_fw_source.h"
#include "m1_http_client.h"
#include "m1_json_mini.h"
#include "m1_file_browser.h"
#include "m1_log_debug.h"
#include "flipper_file.h"

#define FW_SRC_TAG "FW_SRC"

/* GitHub API URL template — releases list (returns JSON array) */
#define GITHUB_API_RELEASES_FMT "https://api.github.com/repos/%s/%s/releases?per_page=%u&page=%u"
#define GITHUB_RELEASES_PER_PAGE 2
#define GITHUB_MAX_REQUESTS 12

/*
 * GitHub API response buffer.
 *
 * Each GitHub release JSON object includes the full author/uploader objects
 * and all release assets with download URLs.  The size varies with the
 * number of assets per release:
 *   - Hapax (4 assets: .elf, .bin, .hex, _wCRC.bin): ~5-6 KB per release
 *   - C3 (1 asset: _wCRC.bin): ~3 KB per release
 *   - Monstatek (1-2 assets): ~2-3 KB per release
 *
 * Requests are limited to two releases per page. If a page still exceeds the
 * buffer, the same page is retried with one release instead of parsing a
 * truncated response.
 */
#define API_RESPONSE_BUF_SIZE  32768
static char s_api_buf[API_RESPONSE_BUF_SIZE];

/*
 * Default source configuration written when fw_sources.txt is missing.
 */
static const char s_default_config[] =
	"# M1 Firmware Download Sources\n"
	"# Edit this file to add or modify download sources.\n"
	"# Supported Type values: github_release\n"
	"# Category: firmware (M1 STM32 firmware) or esp32 (ESP32-C6 coprocessor firmware)\n"
	"#\n"
	"# Each source block starts with 'Source:' and ends at the next 'Source:' or EOF.\n"
	"# Fields: Source, Type, Owner, Repo, Asset_filter, Exclude_filter, Category, Max_releases\n"
	"\n"
	"Source: Monstatek Official\n"
	"Type: github_release\n"
	"Owner: Monstatek\n"
	"Repo: M1\n"
	"Asset_filter: .bin\n"
	"Exclude_filter:\n"
	"Category: firmware\n"
	"Max_releases: 10\n"
	"\n"
	"Source: Hapax\n"
	"Type: github_release\n"
	"Owner: hapaxx11\n"
	"Repo: M1\n"
	"Asset_filter: _wCRC.bin\n"
	"Exclude_filter: .elf .hex\n"
	"Category: firmware\n"
	"Max_releases: 10\n"
	"\n"
	"Source: C3\n"
	"Type: github_release\n"
	"Owner: bedge117\n"
	"Repo: M1\n"
	"Asset_filter: _wCRC.bin\n"
	"Exclude_filter:\n"
	"Category: firmware\n"
	"Max_releases: 10\n"
	"\n"
	"Source: SiN360\n"
	"Type: github_release\n"
	"Owner: sincere360\n"
	"Repo: M1_SiN360\n"
	"Asset_filter: _SD.bin\n"
	"Exclude_filter:\n"
	"Category: firmware\n"
	"Max_releases: 10\n"
	"\n"
	"Source: Hapax SPI Brain\n"
	"Type: github_release\n"
	"Owner: hapaxx11\n"
	"Repo: m1-esp32-brain\n"
	"Asset_filter: factory_ESP32C6-SPI.bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n"
	"\n"
	"Source: C3 SPI Brain\n"
	"Type: github_release\n"
	"Owner: bedge117\n"
	"Repo: m1-esp32-brain\n"
	"Asset_filter: factory_ESP32C6-SPI.bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n"
	"\n"
	"Source: SiN360 ESP32\n"
	"Type: github_release\n"
	"Owner: sincere360\n"
	"Repo: M1_SiN360_ESP32\n"
	"Asset_filter: m1_esp32_merged.bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n"
	"\n"
	"Source: Deauth ESP32 AT\n"
	"Type: github_release\n"
	"Owner: neddy299\n"
	"Repo: esp32-at-monstatek-m1\n"
	"Asset_filter: .bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n";

bool fw_source_create_defaults(void)
{
	FIL file;
	FRESULT fr;
	UINT bw;

	/* Ensure System directory exists */
	m1_fb_make_dir("0:/System");

	fr = f_open(&file, FW_SOURCES_CONFIG_PATH, FA_CREATE_ALWAYS | FA_WRITE);
	if (fr != FR_OK)
		return false;

	uint16_t len = strlen(s_default_config);
	fr = f_write(&file, s_default_config, len, &bw);
	f_close(&file);

	return (fr == FR_OK && bw == len);
}

/*
 * Per-category default source blocks appended to an existing fw_sources.txt
 * that predates category support.  FA_OPEN_APPEND is used so the existing
 * content (including any user customisations) is never overwritten.
 */
static const char s_default_firmware_append[] =
	"\n"
	"# Auto-added: 'firmware' category defaults\n"
	"Source: Monstatek Official\n"
	"Type: github_release\n"
	"Owner: Monstatek\n"
	"Repo: M1\n"
	"Asset_filter: .bin\n"
	"Exclude_filter:\n"
	"Category: firmware\n"
	"Max_releases: 10\n"
	"\n"
	"Source: Hapax\n"
	"Type: github_release\n"
	"Owner: hapaxx11\n"
	"Repo: M1\n"
	"Asset_filter: _wCRC.bin\n"
	"Exclude_filter: .elf .hex\n"
	"Category: firmware\n"
	"Max_releases: 10\n"
	"\n"
	"Source: C3\n"
	"Type: github_release\n"
	"Owner: bedge117\n"
	"Repo: M1\n"
	"Asset_filter: _wCRC.bin\n"
	"Exclude_filter:\n"
	"Category: firmware\n"
	"Max_releases: 10\n"
	"\n"
	"Source: SiN360\n"
	"Type: github_release\n"
	"Owner: sincere360\n"
	"Repo: M1_SiN360\n"
	"Asset_filter: _SD.bin\n"
	"Exclude_filter:\n"
	"Category: firmware\n"
	"Max_releases: 10\n";

static const char s_default_esp32_append[] =
	"\n"
	"# Auto-added: 'esp32' category defaults\n"
	"Source: Hapax SPI Brain\n"
	"Type: github_release\n"
	"Owner: hapaxx11\n"
	"Repo: m1-esp32-brain\n"
	"Asset_filter: factory_ESP32C6-SPI.bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n"
	"\n"
	"Source: C3 SPI Brain\n"
	"Type: github_release\n"
	"Owner: bedge117\n"
	"Repo: m1-esp32-brain\n"
	"Asset_filter: factory_ESP32C6-SPI.bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n"
	"\n"
	"Source: SiN360 ESP32\n"
	"Type: github_release\n"
	"Owner: sincere360\n"
	"Repo: M1_SiN360_ESP32\n"
	"Asset_filter: m1_esp32_merged.bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n"
	"\n"
	"Source: Deauth ESP32 AT\n"
	"Type: github_release\n"
	"Owner: neddy299\n"
	"Repo: esp32-at-monstatek-m1\n"
	"Asset_filter: .bin\n"
	"Exclude_filter:\n"
	"Category: esp32\n"
	"Max_releases: 10\n";

bool fw_source_append_category_defaults(const char *category)
{
	FIL file;
	FRESULT fr;
	UINT bw;
	const char *text = NULL;
	uint16_t len;

	if (!category)
		return false;

	if (strcmp(category, "firmware") == 0)
		text = s_default_firmware_append;
	else if (strcmp(category, "esp32") == 0)
		text = s_default_esp32_append;
	else
		return false;

	fr = f_open(&file, FW_SOURCES_CONFIG_PATH, FA_OPEN_APPEND | FA_WRITE);
	if (fr != FR_OK)
		return false;

	len = (uint16_t)strlen(text);
	fr = f_write(&file, text, len, &bw);
	f_close(&file);

	return (fr == FR_OK && bw == len);
}

bool fw_source_append_hapax_brain(void)
{
	static const char text[] =
		"\n"
		"# Auto-added: preferred Hapax ESP32 source\n"
		"Source: Hapax SPI Brain\n"
		"Type: github_release\n"
		"Owner: hapaxx11\n"
		"Repo: m1-esp32-brain\n"
		"Asset_filter: factory_ESP32C6-SPI.bin\n"
		"Exclude_filter:\n"
		"Category: esp32\n"
		"Max_releases: 10\n";
	FIL file;
	UINT bw;
	FRESULT fr = f_open(&file, FW_SOURCES_CONFIG_PATH, FA_OPEN_APPEND | FA_WRITE);
	if (fr != FR_OK)
		return false;
	uint16_t len = (uint16_t)strlen(text);
	fr = f_write(&file, text, len, &bw);
	f_close(&file);
	return fr == FR_OK && bw == len;
}

static bool fw_source_append_sin360(const char *category)
{
	static const char firmware_text[] =
		"\n"
		"# Auto-added: SiN360 STM32 source\n"
		"Source: SiN360\n"
		"Type: github_release\n"
		"Owner: sincere360\n"
		"Repo: M1_SiN360\n"
		"Asset_filter: _SD.bin\n"
		"Exclude_filter:\n"
		"Category: firmware\n"
		"Max_releases: 10\n";
	static const char esp32_text[] =
		"\n"
		"# Auto-added: SiN360 ESP32 source\n"
		"Source: SiN360 ESP32\n"
		"Type: github_release\n"
		"Owner: sincere360\n"
		"Repo: M1_SiN360_ESP32\n"
		"Asset_filter: m1_esp32_merged.bin\n"
		"Exclude_filter:\n"
		"Category: esp32\n"
		"Max_releases: 10\n";
	const char *text = strcmp(category, "firmware") == 0 ? firmware_text :
	                   strcmp(category, "esp32") == 0 ? esp32_text : NULL;
	if (!text)
		return false;

	FIL file;
	UINT bw;
	FRESULT fr = f_open(&file, FW_SOURCES_CONFIG_PATH, FA_OPEN_APPEND | FA_WRITE);
	if (fr != FR_OK)
		return false;
	uint16_t len = (uint16_t)strlen(text);
	fr = f_write(&file, text, len, &bw);
	f_close(&file);
	return fr == FR_OK && bw == len;
}

/* Apply default category to a source that has none set */
static void fw_source_finalize(fw_source_t *src)
{
	if (src && !src->category[0])
		strncpy(src->category, "firmware", FW_SOURCE_CATEGORY_LEN - 1);
}

uint8_t fw_source_load_config(fw_source_t *sources)
{
	flipper_file_t ff;
	uint8_t count = 0;
	fw_source_t *cur = NULL;

	if (!sources)
		return 0;

	memset(sources, 0, sizeof(fw_source_t) * FW_SOURCE_MAX);

	/* Check if config file exists, create defaults if not */
	if (!m1_fb_check_existence(FW_SOURCES_CONFIG_PATH))
	{
		if (!fw_source_create_defaults())
			return 0;
	}

	if (!ff_open(&ff, FW_SOURCES_CONFIG_PATH))
		return 0;

	while (ff_read_line(&ff))
	{
		if (!ff_parse_kv(&ff))
			continue;

		const char *key = ff_get_key(&ff);
		const char *val = ff_get_value(&ff);

		if (strcmp(key, "Source") == 0)
		{
			/* Finalize previous source: default category if empty */
			fw_source_finalize(cur);
			/* Start a new source entry only when it fits, but keep parsing
			 * every remaining line so the last in-capacity entry is complete. */
			if (count < FW_SOURCE_MAX)
			{
				cur = &sources[count];
				memset(cur, 0, sizeof(fw_source_t));
				strncpy(cur->name, val, FW_SOURCE_NAME_LEN - 1);
				cur->max_releases = FW_RELEASE_MAX;
				count++;
			}
			else
				cur = NULL;
		}
		else if (cur)
		{
			if (strcmp(key, "Type") == 0)
			{
				if (strcmp(val, "github_release") == 0)
					cur->type = FW_SOURCE_GITHUB_RELEASE;
			}
			else if (strcmp(key, "Owner") == 0)
				strncpy(cur->github.owner, val, FW_SOURCE_OWNER_LEN - 1);
			else if (strcmp(key, "Repo") == 0)
				strncpy(cur->github.repo, val, FW_SOURCE_REPO_LEN - 1);
			else if (strcmp(key, "Asset_filter") == 0)
				strncpy(cur->asset_filter, val, FW_SOURCE_FILTER_LEN - 1);
			else if (strcmp(key, "Exclude_filter") == 0)
				strncpy(cur->exclude_filter, val, FW_SOURCE_EXCLUDE_LEN - 1);
			else if (strcmp(key, "Category") == 0)
				strncpy(cur->category, val, FW_SOURCE_CATEGORY_LEN - 1);
			else if (strcmp(key, "Max_releases") == 0)
			{
				int n = atoi(val);
				if (n > 0 && n <= FW_RELEASE_MAX)
					cur->max_releases = (uint8_t)n;
			}
		}
	}

	/* Finalize last source */
	fw_source_finalize(cur);

	ff_close(&ff);
	fw_source_prefer_hapax_brain(sources, count);
	return count;
}

static bool fw_source_file_has_source(const char *owner, const char *repo)
{
	flipper_file_t ff;
	bool has_source = false;
	bool owner_match = false;
	bool repo_match = false;

	if (!ff_open(&ff, FW_SOURCES_CONFIG_PATH))
		return false;

	while (ff_read_line(&ff))
	{
		if (!ff_parse_kv(&ff))
			continue;

		const char *key = ff_get_key(&ff);
		const char *val = ff_get_value(&ff);
		if (strcmp(key, "Source") == 0)
		{
			if (owner_match && repo_match)
			{
				has_source = true;
				break;
			}
			owner_match = false;
			repo_match = false;
		}
		else if (strcmp(key, "Owner") == 0)
			owner_match = strcmp(val, owner) == 0;
		else if (strcmp(key, "Repo") == 0)
			repo_match = strcmp(val, repo) == 0;
	}

	if (owner_match && repo_match)
		has_source = true;
	ff_close(&ff);
	return has_source;
}

uint8_t fw_source_load_config_filtered(fw_source_t *sources, const char *category)
{
	uint8_t total, out = 0;

	if (!sources || !category)
		return 0;

	memset(sources, 0, sizeof(fw_source_t) * FW_SOURCE_MAX);
	total = fw_source_load_config(sources);
	bool reload = false;
	if (strcmp(category, "esp32") == 0 &&
	    !fw_source_file_has_source("hapaxx11", "m1-esp32-brain") &&
	    total < FW_SOURCE_MAX)
	{
		reload = fw_source_append_hapax_brain();
		if (reload)
			total = fw_source_load_config(sources);
	}
	const bool sin360_firmware = strcmp(category, "firmware") == 0;
	const bool sin360_esp32 = strcmp(category, "esp32") == 0;
	if ((sin360_firmware || sin360_esp32) && total < FW_SOURCE_MAX &&
	    !fw_source_file_has_source("sincere360",
	                               sin360_firmware ? "M1_SiN360" : "M1_SiN360_ESP32"))
	{
		if (fw_source_append_sin360(category))
			reload = true;
	}
	if (reload)
		total = fw_source_load_config(sources);

	for (uint8_t i = 0; i < total && out < FW_SOURCE_MAX; i++)
	{
		if (strcmp(sources[i].category, category) == 0)
		{
			if (out != i)
				memmove(&sources[out], &sources[i], sizeof(fw_source_t));
			out++;
		}
	}

	if (out < total)
		memset(&sources[out], 0, sizeof(fw_source_t) * (FW_SOURCE_MAX - out));

	return out;
}

/*
 * Check if an asset name matches the filter criteria.
 * Returns true if the asset should be included.
 */
bool fw_source_asset_matches_filter(const char *asset_name,
                                     const char *include_filter,
                                     const char *exclude_filter)
{
	size_t alen;

	if (!asset_name || !asset_name[0])
		return false;

	alen = strlen(asset_name);

	/* Must match include filter (suffix) */
	if (include_filter && include_filter[0])
	{
		size_t flen = strlen(include_filter);
		if (alen < flen)
			return false;
		if (strcmp(asset_name + alen - flen, include_filter) != 0)
			return false;
	}

	/* Must not match any exclude filter (space-separated suffixes) */
	if (exclude_filter && exclude_filter[0])
	{
		char excl_copy[FW_SOURCE_EXCLUDE_LEN];
		strncpy(excl_copy, exclude_filter, sizeof(excl_copy) - 1);
		excl_copy[sizeof(excl_copy) - 1] = '\0';

		char *tok = strtok(excl_copy, " ");
		while (tok)
		{
			size_t tlen = strlen(tok);
			if (alen >= tlen && strcmp(asset_name + alen - tlen, tok) == 0)
				return false;
			tok = strtok(NULL, " ");
		}
	}

	return true;
}

bool fw_source_asset_matches_source(const fw_source_t *source,
                                    const char *asset_name)
{
	if (!source)
		return false;
	if (fw_source_asset_matches_filter(asset_name, source->asset_filter,
	                                   source->exclude_filter))
		return true;

	/* Brain releases renamed the factory image. Accept both names with either
	 * configured filter so old and new catalogs work with every release. */
	if ((strcmp(source->github.owner, "bedge117") == 0 ||
	     strcmp(source->github.owner, "hapaxx11") == 0) &&
	    strcmp(source->github.repo, "m1-esp32-brain") == 0)
	{
		if (strcmp(source->asset_filter, "factory_m1-esp32-brain.bin") == 0)
			return fw_source_asset_matches_filter(asset_name, "factory_ESP32C6-SPI.bin",
			                                      source->exclude_filter);
		if (strcmp(source->asset_filter, "factory_ESP32C6-SPI.bin") == 0)
			return fw_source_asset_matches_filter(asset_name, "factory_m1-esp32-brain.bin",
			                                      source->exclude_filter);
	}
	return false;
}

/*
 * Fetch releases from GitHub Releases API.
 * Parses the JSON response to extract release metadata and matching assets.
 */
static bool github_parse_release_page(const fw_source_t *source,
                                       const char *json,
                                       fw_release_t *releases,
                                       uint8_t capacity,
                                       uint8_t *out_count,
                                       uint8_t *out_objects)
{
	const char *p = json;
	uint8_t count = 0;
	uint8_t objects = 0;

	*out_count = 0;
	*out_objects = 0;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
	if (*p++ != '[')
		return false;

	while (*p)
	{
		while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
		if (*p == ']') break;
		if (*p == ',') { p++; continue; }
		if (*p != '{') return false;

		const char *obj_end = json_object_end(p);
		if (!obj_end) return false;

		fw_release_t rel;
		memset(&rel, 0, sizeof(rel));
		json_get_string(p, "tag_name", rel.tag, FW_RELEASE_TAG_LEN);
		json_get_string(p, "name", rel.name, FW_RELEASE_NAME_LEN);

		const char *assets = json_find_array(p, "assets");
		if (assets)
		{
			const char *ap = assets;
			while (ap && ap < obj_end)
			{
				if (*ap != '{')
				{
					ap = json_array_next(ap);
					continue;
				}

				char aname[FW_RELEASE_ASSET_LEN];
				aname[0] = '\0';
				json_get_string(ap, "name", aname, sizeof(aname));
				if (aname[0] && fw_source_asset_matches_source(source, aname))
				{
					strncpy(rel.asset_name, aname, FW_RELEASE_ASSET_LEN - 1);
					json_get_string(ap, "browser_download_url", rel.download_url,
					                FW_RELEASE_URL_LEN);
					int32_t size_val = 0;
					if (json_get_int(ap, "size", &size_val))
						rel.asset_size = (uint32_t)size_val;
					break;
				}
				ap = json_array_next(ap);
			}
		}

		if (rel.download_url[0] && count < capacity)
			releases[count++] = rel;
		objects++;
		p = obj_end;
	}

	*out_count = count;
	*out_objects = objects;
	return true;
}

static uint8_t github_fetch_releases(const fw_source_t *source, fw_release_t *releases,
                                      http_status_t *out_status)
{
	char url[256];
	uint8_t count = 0;
	uint8_t requests = 0;
	uint16_t offset = 0;
	uint8_t page_size = GITHUB_RELEASES_PER_PAGE;

	while (count < source->max_releases && requests < GITHUB_MAX_REQUESTS)
	{
		uint16_t page = offset / page_size + 1;
		snprintf(url, sizeof(url), GITHUB_API_RELEASES_FMT,
		         source->github.owner, source->github.repo, page_size, page);
		http_status_t status = http_get(url, s_api_buf, sizeof(s_api_buf), 30);
		requests++;
		if (out_status) *out_status = status;

		if (status == HTTP_ERR_RESPONSE_TOO_LARGE && page_size > 1)
		{
			page_size = 1;
			continue;
		}
		if (status != HTTP_OK)
			return 0;

		uint8_t page_count = 0;
		uint8_t objects = 0;
		if (!github_parse_release_page(source, s_api_buf, &releases[count],
		                               source->max_releases - count,
		                               &page_count, &objects))
		{
			if (out_status) *out_status = HTTP_ERR_PARSE_FAIL;
			return 0;
		}
		count += page_count;
		offset += objects;
		if (objects < page_size)
			break;
	}

	return count;
}

uint8_t fw_source_fetch_releases(const fw_source_t *source, fw_release_t *releases,
                                  http_status_t *out_status)
{
	if (!source || !releases)
		return 0;

	memset(releases, 0, sizeof(fw_release_t) * FW_RELEASE_MAX);

	switch (source->type)
	{
		case FW_SOURCE_GITHUB_RELEASE:
			return github_fetch_releases(source, releases, out_status);

		default:
			return 0;
	}
}
