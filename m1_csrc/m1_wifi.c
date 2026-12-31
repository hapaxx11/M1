/* See COPYING.txt for license details. */

/*
*
* m1_wifi.c
*
* Library for M1 Wifi
*
* M1 Project
*
*/

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_wifi.h"
#include "m1_esp32_hal.h"
#include "m1_esp32_hal_lifecycle.h"
#include "m1_esp32_cmd.h"
#include "esp32_feature_map.h"
#include "m1_storage.h"
#include "m1_file_browser.h"
#include "m1_virtual_kb.h"
#include "m1_lib.h"
#include "ff.h"
#include "m1_pcap_capture.h"
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_compile_cfg.h"
#include "m1_scene.h"
#include "m1_button_bar.h"
#include "m1_wifi_cred.h"
#include "wifi_ap_record.h"
#include "wifi_mac_utils.h"
#include "wifi_ch_analysis.h"
#include "wifi_file_utils.h"
#include "wifi_status_msg.h"
#include "wifi_sta_record.h"
#include "wifi_selection.h"
#include "wifi_ap_cycle.h"
#include "wifi_deauth_cmd.h"
#include "wifi_multi_target.h"
#include "wifi_at_scan.h"
#include "wifi_scan_fail_msg.h"
#include "wifi_scan_wait.h"
#include "wifi_ntp_parse.h"
#include "wifi_hotspot_config.h"
#include "m1_esp32_caps.h"
#include "esp_app_main.h"
#include "m1_esp32_rpc_features.h"
#include "m1_system.h"
#include "m1_settings.h"
#include "m1_wdt_hw.h"
#include "m1_tasks.h"
#include "wifi_boot_config.h"
#include "wifi_pmkid_capture.h"

/*************************** D E F I N E S ************************************/

static inline bool wifi_use_at_transport(void)
{
	return M1_ESP32_AT_ENABLE && m1_esp32_active_transport() == ESP32_TRANSPORT_AT;
}

#define M1_LOGDB_TAG	"Wifi"

#define WIFI_CMD_TIMEOUT_MS	15000  /* Scan can take up to 15 seconds */
#define WIFI_NEXT_TIMEOUT_MS 1000
#define WIFI_SNTP_SYNC_TIMEOUT_MS 15000

#define M1_GUI_ROW_SPACING	1

#define WIFI_AP_MAX	64
/* DEAUTH_MULTI_MAX_TARGETS and DEAUTH_MULTI_TARGET_BYTES are defined in wifi_deauth_cmd.h */
#define WIFI_JOIN_PASS_MAX 63

//************************** S T R U C T U R E S *******************************

/* wifi_ap_t is defined in wifi_ap_record.h (extracted pure-logic module) */

/***************************** V A R I A B L E S ******************************/

static wifi_ap_t *ap_list = NULL;
static uint16_t ap_count = 0;
static uint16_t ap_view_idx = 0;

/* Persistent station state shared by connection reporting and RTC sync. */
#ifdef M1_APP_WIFI_CONNECT_ENABLE
static volatile uint8_t s_wifi_connection_state = WIFI_BOOT_CONNECT_IDLE;
static char s_wifi_stub_ssid[33] = {0};
static wifi_boot_config_t s_wifi_boot_config = {
	.primary_index = WIFI_BOOT_PRIMARY_NONE,
	.auto_connect = false,
};

static void wifi_set_connection_active(bool connected)
{
	taskENTER_CRITICAL();
	s_wifi_connection_state = connected ? WIFI_BOOT_CONNECTED : WIFI_BOOT_CONNECT_IDLE;
	taskEXIT_CRITICAL();
	m1_esp32_background_owner_set(M1_ESP32_BG_OWNER_WIFI_STA, connected);
}

static void wifi_set_connected_state(const char *ssid)
{
	if (ssid != NULL)
	{
		strncpy(s_wifi_stub_ssid, ssid, sizeof(s_wifi_stub_ssid) - 1u);
		s_wifi_stub_ssid[sizeof(s_wifi_stub_ssid) - 1u] = '\0';
	}
	else
	{
		memset(s_wifi_stub_ssid, 0, sizeof(s_wifi_stub_ssid));
	}
	wifi_set_connection_active(ssid != NULL);
}
#endif

typedef struct {
	const char *stage;
	int spi_ret;
	uint8_t status;
	uint8_t batch;
} beacon_load_diag_t;

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

void menu_wifi_init(void);
void menu_wifi_exit(void);
void wifi_scan_ap(void);

static void wifi_deauth_run(uint8_t *bssid, uint8_t channel, const char *ssid);

/* Set by wifi_scan_ap() when the user presses OK on a non-connected AP so
 * the Scan & Connect scene delegate can open the selected-network Target
 * context (WiFi cleanup plan §3.2).  Reset at the start of every scan and
 * consumed (cleared) by wifi_scan_ap_target_selected(). */
static bool s_wifi_target_selected = false;

static uint16_t wifi_ap_list_print(bool up_dir);
static void wifi_ap_list_draw(void);
static void wifi_ap_list_free(void);

/* Context label for the OK button in wifi_ap_list_draw().
 * NULL → auto-select "Connect" / "Discon." based on connection state.
 * Set to a non-NULL string (e.g. "Deauth") before calling draw for
 * context-specific AP selection screens. */
static const char *s_ap_ok_label = NULL;
static void wifi_draw_ap_info(void);
/* wifi_selected_ap_count() and wifi_selected_sta_count() provided by wifi_selection.h */
static bool wifi_join_choose_password(char *password, size_t password_len);
static void wifi_connect_selected_ap(void);
static void ensure_esp32_ready(void);
static void pmkid_save_to_sd(const uint8_t *src, const uint8_t *bssid, const uint8_t *pmkid_bytes);

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/


void menu_wifi_init(void)
{
	;
}

void menu_wifi_exit(void)
{
	;
}


/*============================================================================*/
/**
  * @brief Perform WiFi AP scan using the binary SPI protocol
  * @retval Number of APs found, 0 on error
  */
/*============================================================================*/
/**
 * @brief  Perform AP scan using AT+CWLAP (dag/T-800 AT firmware).
 *
 * Called by wifi_do_scan() when M1_ESP32_CAP_WIFI_JOIN is present, which
 * indicates an AT-based firmware (dag/T-800, bedge117) rather than the SiN360
 * binary-SPI firmware.  The AT+CWLAP response is parsed with
 * wifi_at_cwlap_parse() and the results are stored into the shared ap_list[]/
 * ap_count globals used by the rest of the scan UI.
 *
 * @retval Number of APs found, 0 on error.
 */
static uint16_t wifi_do_scan_at(void)
{
	static char resp_buf[2048];
	wifi_at_ap_t *at_aps;
	uint8_t at_count;
	uint16_t i;

	wifi_ap_list_free();

	/* Clear any stale responses queued from the capability-probe AT exchange. */
	(void)esp32_queue_reset_locked();

	/* Ensure Station mode before scanning.  dag/T-800 may boot with WiFi
	 * disabled or in AP mode; AT+CWLAP returns ERROR unless the radio is in
	 * STA mode (CWMODE=1).  Mirrors the sequence in wifi_ap_scan_list()
	 * (esp_app_main.c).  Ignore the reply — the mode may already be correct. */
	memset(resp_buf, 0, sizeof(resp_buf));
	(void)spi_AT_send_recv("AT+CWMODE=1\r\n", resp_buf, sizeof(resp_buf), 2);

	memset(resp_buf, 0, sizeof(resp_buf));
	(void)spi_AT_send_recv("AT+CWLAP\r\n", resp_buf, sizeof(resp_buf),
	                        (int)(WIFI_CMD_TIMEOUT_MS / 1000));

	at_aps = (wifi_at_ap_t *)malloc(WIFI_AT_CWLAP_MAX_APS * sizeof(wifi_at_ap_t));
	if (!at_aps)
		return 0;
	memset(at_aps, 0, WIFI_AT_CWLAP_MAX_APS * sizeof(wifi_at_ap_t));

	at_count = wifi_at_cwlap_parse(resp_buf, at_aps, WIFI_AT_CWLAP_MAX_APS);
	if (at_count == 0)
	{
		free(at_aps);
		return 0;
	}

	ap_list = (wifi_ap_t *)malloc((uint16_t)at_count * sizeof(wifi_ap_t));
	if (!ap_list)
	{
		free(at_aps);
		ap_count = 0;
		return 0;
	}
	memset(ap_list, 0, (uint16_t)at_count * sizeof(wifi_ap_t));
	ap_count = at_count;

	for (i = 0; i < at_count; i++)
	{
		strncpy(ap_list[i].ssid, at_aps[i].ssid, sizeof(ap_list[i].ssid) - 1);
		ap_list[i].ssid[sizeof(ap_list[i].ssid) - 1] = '\0';
		memcpy(ap_list[i].bssid, at_aps[i].bssid, 6);
		wifi_bssid_fmt(at_aps[i].bssid, ap_list[i].bssid_str);
		ap_list[i].rssi    = at_aps[i].rssi;
		ap_list[i].channel = at_aps[i].channel;
		/* auth_mode: AT+CWLAP ECN field not captured by wifi_at_cwlap_parse */
		ap_list[i].auth_mode = 0;
	}

	free(at_aps);
	wifi_ap_list_sort_rssi(ap_list, ap_count);
	return ap_count;
}


/* brain-CD3 async scan job.  The worker task keeps touching the job (ctx,
 * entries buffer, done-semaphore) until it finishes, so the job must NEVER
 * be freed before the worker has signalled completion — freeing it after a
 * drain-timeout while the worker is still blocked (its transaction-mutex
 * wait is not interruptible) is a use-after-free.  A job whose worker
 * outlives the cancel+drain window is orphaned onto this list instead, and
 * reaped on the next scan once the worker has signalled. */
typedef struct wifi_scan_job_s {
	m1_esp32_rpc_wifi_scan_async_t ctx;
	m1_esp32_rpc_wifi_scan_result_t *entries;
	struct wifi_scan_job_s *next;
} wifi_scan_job_t;

static wifi_scan_job_t *s_orphan_scan_jobs;

/* Free orphaned jobs whose workers have since signalled completion.  The
 * worker ends with xSemaphoreGive + vTaskDelete and never touches the job
 * after the give, so polling true means every job resource is dead. */
static void wifi_scan_job_reap_orphans(void)
{
	wifi_scan_job_t **pp = &s_orphan_scan_jobs;
	while (*pp) {
		wifi_scan_job_t *job = *pp;
		if (m1_esp32_rpc_wifi_scan_async_poll(&job->ctx)) {
			m1_esp32_rpc_wifi_scan_async_cleanup(&job->ctx);
			free(job->entries);
			*pp = job->next;
			free(job);
		} else {
			pp = &job->next;
		}
	}
}

static void wifi_scan_job_orphan(wifi_scan_job_t *job)
{
	job->next = s_orphan_scan_jobs;
	s_orphan_scan_jobs = job;
}


static uint16_t wifi_do_scan(void)
{
	m1_resp_t resp;
	int ret;

	/* Classify firmware immediately after bringing up the SPI HAL, before
	 * the host AT task starts — so a brain-CD3 device is probed over M1_RPC
	 * without any AT task contention on SPI3.  esp32_main_init() below is
	 * only called when the classification has already fallen through to the
	 * AT path (not brain CD3), so the AT task never races the M1 Link
	 * transfer (issue #719 Phase 1 ordering regression). */
	m1_esp32_ensure_init();
	if (!m1_esp32_caps_is_queried() && m1_esp32_get_init_status())
		m1_esp32_caps_init();

	/* Start the host AT RTOS task only for AT firmware. Native RPC and
	 * SiN360 use their own direct transports and must not be reset here. */
	if (m1_esp32_lifecycle_at_task_required(m1_esp32_active_transport()) &&
	    !get_esp32_main_init_status())
		esp32_main_init();

	/* brain CD3 (binary M1_RPC): use WIFI_SCAN opcode via async worker so
	 * the calling task is not blocked for the full 10 s scan window. */
	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC) {
		wifi_ap_list_free();
		wifi_scan_job_reap_orphans();

		wifi_scan_job_t *job = (wifi_scan_job_t *)malloc(sizeof(wifi_scan_job_t));
		if (!job)
			return 0u;
		job->entries =
		    (m1_esp32_rpc_wifi_scan_result_t *)malloc(WIFI_AP_MAX * sizeof(m1_esp32_rpc_wifi_scan_result_t));
		if (!job->entries) {
			free(job);
			return 0u;
		}
		if (!m1_esp32_rpc_wifi_scan_async_start(&job->ctx, job->entries, WIFI_AP_MAX)) {
			free(job->entries);
			free(job);
			return 0u;
		}

		/* Bound the wait: if the worker dies without signalling (e.g. stack
		 * overflow), an unbounded poll would hang the UI task forever.  Allow
		 * the full scan timeout plus transport margin, then cancel and drain
		 * briefly. */
		const uint32_t scan_bound_ms =
		    ((uint32_t)M1_ESP32_RPC_WIFI_SCAN_TIMEOUT_S + 10u) * 1000u;
		uint32_t waited_ms = 0u;
		bool done_in_bound = false;
		bool done_in_drain = false;
		while (!(done_in_bound = m1_esp32_rpc_wifi_scan_async_poll(&job->ctx))) {
			vTaskDelay(pdMS_TO_TICKS(50));
			waited_ms += 50u;
			if (waited_ms >= scan_bound_ms)
				break;
		}
		if (!done_in_bound) {
			m1_esp32_rpc_wifi_scan_async_cancel(&job->ctx);
			uint32_t drain_ms = 0u;
			while (!(done_in_drain = m1_esp32_rpc_wifi_scan_async_poll(&job->ctx)) &&
			       drain_ms < 2000u) {
				vTaskDelay(pdMS_TO_TICKS(50));
				drain_ms += 50u;
			}
		}

		if (wifi_scan_wait_decide(done_in_bound, done_in_drain) ==
		    WIFI_SCAN_WAIT_ORPHANED) {
			/* The worker outlived the cancel+drain window: it may still be
			 * blocked in its (uninterruptible) transaction-mutex wait and
			 * will touch the job when it resumes.  Keep every resource alive
			 * and orphan the job; it is reaped on the next scan once the
			 * worker signals. */
			wifi_scan_job_orphan(job);
			return 0u;
		}

		uint8_t rpc_count = job->ctx.count;
		m1_esp32_rpc_status_t rpc_st = job->ctx.status;
		m1_esp32_rpc_wifi_scan_result_t *rpc_entries = job->entries;
		m1_esp32_rpc_wifi_scan_async_cleanup(&job->ctx);
		free(job);

		if (rpc_st != M1_ESP32_RPC_OK || rpc_count == 0u) {
			free(rpc_entries);
			return 0u;
		}

		ap_list = (wifi_ap_t *)malloc(rpc_count * sizeof(wifi_ap_t));
		if (!ap_list) {
			free(rpc_entries);
			return 0u;
		}
		memset(ap_list, 0, rpc_count * sizeof(wifi_ap_t));

		for (uint8_t i = 0u; i < rpc_count; i++) {
			const m1_esp32_rpc_wifi_scan_result_t *e = &rpc_entries[i];
			ap_list[i].rssi      = e->rssi;
			ap_list[i].channel   = e->channel;
			ap_list[i].auth_mode = e->authmode;
			memcpy(ap_list[i].bssid, e->bssid, 6u);
			wifi_bssid_fmt(e->bssid, ap_list[i].bssid_str);
			memcpy(ap_list[i].ssid, e->ssid, sizeof(ap_list[i].ssid));
		}
		free(rpc_entries);
		ap_count = rpc_count;
		wifi_ap_list_sort_rssi(ap_list, ap_count);
		return ap_count;
	}

	/* On AT firmware (dag/T-800, bedge117), use AT+CWLAP instead of binary
	 * SPI scan commands which are SiN360-only.  M1_ESP32_CAP_WIFI_JOIN is
	 * set by the AT+CMD? probe for any firmware that supports AT+CWJAP. */
	if (wifi_use_at_transport())
		return wifi_do_scan_at();

	/* Free any previous results */
	wifi_ap_list_free();

	/* Start scan — this blocks on ESP32 side until scan completes */
	ret = m1_esp32_simple_cmd(CMD_WIFI_SCAN_START, &resp, WIFI_CMD_TIMEOUT_MS);
	if (ret != 0 || resp.status != RESP_OK)
	{
		M1_LOG_I(M1_LOGDB_TAG, "Scan start failed: ret=%d status=%d\n\r", ret, resp.status);
		return 0;
	}

	/* Parse AP count from response payload */
	ap_count = resp.payload[0] | ((uint16_t)resp.payload[1] << 8);
	if (ap_count == 0)
		return 0;

	if (ap_count > WIFI_AP_MAX)
		ap_count = WIFI_AP_MAX;

	ap_list = (wifi_ap_t *)malloc(ap_count * sizeof(wifi_ap_t));
	if (!ap_list)
	{
		ap_count = 0;
		return 0;
	}
	memset(ap_list, 0, ap_count * sizeof(wifi_ap_t));

	/* Fetch each AP record */
	for (uint16_t i = 0; i < ap_count; i++)
	{
		ret = m1_esp32_simple_cmd(CMD_WIFI_SCAN_NEXT, &resp, WIFI_NEXT_TIMEOUT_MS);
		if (ret != 0 || resp.status != RESP_OK)
		{
			ap_count = i;
			break;
		}

		if (!wifi_ap_record_parse_one(resp.payload, resp.payload_len,
		                              &ap_list[i]))
		{
			ap_count = i;
			break;
		}
	}

	wifi_ap_list_sort_rssi(ap_list, ap_count);
	return ap_count;
}


/*============================================================================*/
/**
  * @brief Display AP info for current index
  */
/*============================================================================*/
/*============================================================================*/
/**
  * @brief Draw AP info for current ap_view_idx (no index change).
  */
/*============================================================================*/
static void wifi_ap_list_draw(void)
{
	char prn_msg[25];

	if (!ap_list || !ap_count)
		return;

	if (ap_view_idx >= ap_count)
		ap_view_idx = 0;

	m1_u8g2_firstpage();

	/* Title bar — standard non-inverted header */
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 9, "WiFi Networks");
	sprintf(prn_msg, "%d/%d", ap_view_idx + 1, ap_count);
	u8g2_DrawStr(&m1_u8g2, M1_LCD_DISPLAY_WIDTH - 6 * M1_GUI_FONT_WIDTH, 9, prn_msg);
	u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);

	/* Content — use compact font so all 5 rows fit above the button bar (y<52) */
#define AP_ROW_Y_START  (M1_MENU_AREA_TOP + 7)  /* 12 + 7 = 19 (first baseline) */
#define AP_ROW_STEP     8                        /* 7px ascent + 1px gap        */
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);

	/* SSID */
	if (ap_list[ap_view_idx].ssid[0] == 0x00)
		strcpy(prn_msg, "*hidden*");
	else
		strncpy(prn_msg, ap_list[ap_view_idx].ssid, M1_LCD_DISPLAY_WIDTH / M1_GUI_FONT_WIDTH);
	prn_msg[M1_LCD_DISPLAY_WIDTH / M1_GUI_FONT_WIDTH] = '\0';
	u8g2_DrawStr(&m1_u8g2, 2, AP_ROW_Y_START,                 prn_msg);

	/* BSSID */
	u8g2_DrawStr(&m1_u8g2, 2, AP_ROW_Y_START + AP_ROW_STEP,   ap_list[ap_view_idx].bssid_str);

	/* RSSI */
	sprintf(prn_msg, "RSSI: %ddBm", ap_list[ap_view_idx].rssi);
	u8g2_DrawStr(&m1_u8g2, 2, AP_ROW_Y_START + 2 * AP_ROW_STEP, prn_msg);

	/* Channel */
	sprintf(prn_msg, "Channel: %d", ap_list[ap_view_idx].channel);
	u8g2_DrawStr(&m1_u8g2, 2, AP_ROW_Y_START + 3 * AP_ROW_STEP, prn_msg);

	/* Auth mode */
	sprintf(prn_msg, "Auth mode: %d", ap_list[ap_view_idx].auth_mode);
	u8g2_DrawStr(&m1_u8g2, 2, AP_ROW_Y_START + 4 * AP_ROW_STEP, prn_msg);
#undef AP_ROW_Y_START
#undef AP_ROW_STEP

	/* Bottom bar: context-specific label for the OK button.
	 * s_ap_ok_label overrides the default "Connect"/"Discon." choice. */
	if (s_ap_ok_label)
	{
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, s_ap_ok_label, NULL, NULL);
	}
#ifdef M1_APP_WIFI_CONNECT_ENABLE
	else if (wifi_is_connected() &&
	         strncmp(s_wifi_stub_ssid, ap_list[ap_view_idx].ssid, sizeof(s_wifi_stub_ssid)) == 0)
	{
		m1_button_bar_draw(NULL, "Scan", ok_circle_8x8, "Discon.", NULL, NULL);
	}
#endif
	else
	{
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Connect", NULL, NULL);
	}

	m1_u8g2_nextpage();
}


static uint16_t wifi_ap_list_print(bool up_dir)
{
	if (!ap_list || !ap_count)
	{
		ap_view_idx = 0;
		return 0;
	}

	if (up_dir)
	{
		if (ap_view_idx == 0)
			ap_view_idx = ap_count - 1;
		else
			ap_view_idx--;
	}
	else
	{
		ap_view_idx++;
		if (ap_view_idx >= ap_count)
			ap_view_idx = 0;
	}

	wifi_ap_list_draw();
	return ap_count;
}


static void wifi_ap_list_free(void)
{
	if (ap_list)
	{
		free(ap_list);
		ap_list = NULL;
	}
	ap_count = 0;
	ap_view_idx = 0;
}

/**
 * @brief  Wait for the user to press Back or OK before returning.
 *
 * Replaces blocking HAL_Delay status screens: the message stays visible until
 * the user explicitly dismisses it, so buttons are responsive and other RTOS
 * tasks (battery, LED) keep running during the wait.
 *
 * Must be called from a blocking delegate context (not from on_event).
 */
static void wifi_wait_dismiss(void)
{
	S_M1_Main_Q_t q_item;
	S_M1_Buttons_Status btn;
	while (1)
	{
		if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) == pdTRUE &&
		    q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK ||
			    btn.event[BUTTON_OK_KP_ID]   == BUTTON_EVENT_CLICK)
				break;
		}
	}
}

/**
 * @brief  Escape a string for use in an ESP-AT quoted parameter.
 *
 * ESP-AT treats '\', '"', and ',' as special within quoted strings.
 * Each special character is prefixed with a backslash.
 *
 * @param src   Input string (null-terminated).
 * @param dst   Output buffer (null-terminated result).
 * @param dsize Output buffer capacity in bytes (including null terminator).
 */
static void at_escape_str(const char *src, char *dst, size_t dsize)
{
	size_t i = 0;
	while (*src && i + 2 < dsize)
	{
		if (*src == '\\' || *src == '"' || *src == ',')
			dst[i++] = '\\';
		dst[i++] = *src++;
	}
	dst[i] = '\0';
}

/**
 * @brief  Draw a status screen and return immediately (no key wait).
 *
 * Use this for a transient "in progress" status shown right before a blocking
 * action — e.g. "Scanning APs..." before wifi_do_scan(), or "Connecting..."
 * before CMD_WIFI_JOIN.  The action then runs and the result is shown.
 *
 * Do NOT use the blocking variant (which waits for a key) for these: it leaves
 * the device sitting on e.g. "Scanning APs..." forever, waiting for a key press
 * the user does not know to give, so the scan/connect never starts.
 */
static void wifi_draw_status_screen(const char *title, const char *line1,
                                    const char *line2, bool in_progress)
{
	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 6, 12, title);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	if (in_progress)
		u8g2_DrawXBMP(&m1_u8g2, 4, 23, 18, 32, hourglass_18x32);
	u8g2_DrawStr(&m1_u8g2, in_progress ? 28 : 6,
	             in_progress ? 30 : 30, line1 ? line1 : "");
	u8g2_DrawStr(&m1_u8g2, in_progress ? 28 : 6,
	             in_progress ? 43 : 42, line2 ? line2 : "");
	m1_u8g2_nextpage();
}

static void wifi_draw_message(const char *title, const char *line1, const char *line2)
{
	wifi_draw_status_screen(title, line1, line2, true);
}

static void wifi_draw_result_message(const char *title, const char *line1,
                                     const char *line2)
{
	wifi_draw_status_screen(title, line1, line2, false);
}

/**
 * @brief  Draw a status screen and wait until the user presses OK/Back.
 *
 * For terminal messages the user should acknowledge ("No APs found",
 * "Connected", errors) — never for an in-progress status before an action.
 */
static void wifi_show_message(const char *title, const char *line1, const char *line2)
{
	wifi_draw_result_message(title, line1, line2);
	wifi_wait_dismiss();
}

static void wifi_show_progress_message(const char *title, const char *line1,
                                      const char *line2)
{
	wifi_draw_message(title, line1, line2);
	wifi_wait_dismiss();
}


static bool wifi_wait_rpc_connected(const char *ssid, uint32_t *out_ip)
{
	uint32_t started = HAL_GetTick();
	while ((HAL_GetTick() - started) < 20000u)
	{
		bool connected = false;
		if (m1_esp32_rpc_wifi_get_status(&connected, out_ip) == M1_ESP32_RPC_OK &&
		    connected)
		{
#ifdef M1_APP_WIFI_CONNECT_ENABLE
			wifi_set_connected_state(ssid);
#endif
			return true;
		}
		m1_wdt_reset();
		vTaskDelay(pdMS_TO_TICKS(250));
	}
	return false;
}

/*============================================================================*/
/**
  * @brief Attempt to connect to the currently-selected AP.
  *        Prompts for a password, then sends CMD_WIFI_JOIN.
  *        Shows an informative message if the ESP firmware does not support
  *        the connect command (e.g. SiN360 binary firmware).
  */
/*============================================================================*/
static void wifi_connect_selected_ap(void)
{
	char password[WIFI_JOIN_PASS_MAX + 1];
	m1_cmd_t cmd;
	m1_resp_t resp;
	char line[26];
	uint8_t ssid_len;
	uint8_t pass_len;
	int ret;

	if (!ap_list || ap_view_idx >= ap_count)
		return;

	if (ap_list[ap_view_idx].ssid[0] == '\0')
	{
		wifi_show_message("Connect", "Hidden SSID", "not supported");
		return;
	}

	/* Check for saved credentials before prompting for a password */
	{
		wifi_credential_t saved;
		if (wifi_cred_find(ap_list[ap_view_idx].ssid, &saved))
		{
			strncpy(password, saved.password, WIFI_JOIN_PASS_MAX);
			password[WIFI_JOIN_PASS_MAX] = '\0';
			memset(&saved, 0, sizeof(saved));
		}
		else
		{
			if (!wifi_join_choose_password(password, sizeof(password)))
				return;
		}
	}

	ssid_len = (uint8_t)strnlen(ap_list[ap_view_idx].ssid, 32);
	pass_len = (uint8_t)strnlen(password, WIFI_JOIN_PASS_MAX);

	if ((uint16_t)2 + ssid_len + pass_len > M1_MAX_CMD_PAYLOAD)
	{
		wifi_show_message("Connect", "Credentials too long", NULL);
		memset(password, 0, sizeof(password));
		return;
	}

	ensure_esp32_ready();

	/* ---- brain CD3 M1_RPC path ---- */
	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		wifi_draw_message("Connect", "Connecting...", ap_list[ap_view_idx].ssid);
		uint32_t assigned_ip = 0u;
		m1_esp32_rpc_status_t st =
		    m1_esp32_rpc_wifi_connect(ap_list[ap_view_idx].ssid, password, &assigned_ip);
		if (st != M1_ESP32_RPC_OK)
		{
			memset(password, 0, sizeof(password));
			wifi_show_message("Connect", "Connect failed", "Check password");
			return;
		}
		if (!wifi_wait_rpc_connected(ap_list[ap_view_idx].ssid, &assigned_ip))
		{
			memset(password, 0, sizeof(password));
			wifi_show_message("Connect", "Connect failed", "Association timeout");
			return;
		}
#ifdef M1_APP_WIFI_CONNECT_ENABLE
		if (!wifi_cred_save(ap_list[ap_view_idx].ssid, password))
			wifi_show_message("Connect", "Warning", "Credentials not saved");
		wifi_set_connected_state(ap_list[ap_view_idx].ssid);
#endif
		memset(password, 0, sizeof(password));
		wifi_show_message("Connect", "Connected!", ap_list[ap_view_idx].ssid);
		return;
	}

	/* ---- AT firmware path (dag/T-800, bedge117) ---- */
	if (wifi_use_at_transport())
	{
		static char at_resp[512];
		/* Buffer sized for worst-case fully-escaped SSID (32*2=64) +
		 * password (63*2=126) + AT+CWJAP="",""\r\n (18) + NUL (1) = 209 */
		char at_cmd[256];
		/* Escaped SSID/password buffers: each char can expand to 2 chars */
		char ssid_esc[65];
		char pass_esc[127];
		bool got_ip;

		at_escape_str(ap_list[ap_view_idx].ssid, ssid_esc, sizeof(ssid_esc));
		at_escape_str(password, pass_esc, sizeof(pass_esc));

		/* AT+CWJAP="ssid","password" — ESP-AT standard command.
		 * Timeout: 20 s (connection establishment can take up to ~15 s). */
		snprintf(at_cmd, sizeof(at_cmd),
		         "AT+CWJAP=\"%s\",\"%s\"\r\n",
		         ssid_esc, pass_esc);

		wifi_draw_message("Connect", "Connecting...", ap_list[ap_view_idx].ssid);
		memset(at_resp, 0, sizeof(at_resp));
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 20);

		bool timeout_or_senderr = (strstr(at_resp, "TIMEOUT(") != NULL) ||
		                         (strstr(at_resp, "SEND_ERR=") != NULL);
		bool has_error = (strstr(at_resp, "ERROR") != NULL);
		bool has_fail  = (strstr(at_resp, "FAIL") != NULL) || has_error || timeout_or_senderr;
		const char *reason = "Check password";
		if (timeout_or_senderr) reason = "ESP32 no response";
		else if (has_error)    reason = "AT error";

		got_ip = strstr(at_resp, "WIFI GOT IP") != NULL;
		if (!got_ip || has_fail)
		{
			memset(password, 0, sizeof(password));
			wifi_show_message("Connect", "Connect failed", reason);
			return;
		}

#ifdef M1_APP_WIFI_CONNECT_ENABLE
		if (!wifi_cred_save(ap_list[ap_view_idx].ssid, password))
			wifi_show_message("Connect", "Warning", "Credentials not saved");
		wifi_set_connected_state(ap_list[ap_view_idx].ssid);
#endif
		memset(password, 0, sizeof(password));
		wifi_show_message("Connect", "Connected!", ap_list[ap_view_idx].ssid);
#ifdef M1_APP_WIFI_CONNECT_ENABLE
		wifi_sync_rtc();
#endif
		return;
	}

	/* ---- Binary SPI path (SiN360) ---- */
	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_WIFI_JOIN;
	cmd.payload[0] = ssid_len;
	cmd.payload[1] = pass_len;
	memcpy(&cmd.payload[2], ap_list[ap_view_idx].ssid, ssid_len);
	memcpy(&cmd.payload[2 + ssid_len], password, pass_len);
	cmd.payload_len = 2 + ssid_len + pass_len;

	wifi_draw_message("Connect", "Connecting...", ap_list[ap_view_idx].ssid);
	ret = m1_esp32_send_cmd(&cmd, &resp, 10000);
	if (ret != 0)
	{
		memset(password, 0, sizeof(password));
		wifi_show_message("Connect", "No ESP32 response", "Flash ESP32 FW?");
		return;
	}
	if (resp.status == RESP_ERR)
	{
		memset(password, 0, sizeof(password));
		wifi_show_message("Connect", "Connect failed", "Check password");
		return;
	}

	if (resp.status == RESP_BUSY)
	{
		memset(password, 0, sizeof(password));
		wifi_show_progress_message("Connect", "Connecting...", "Check status");
		return;
	}

	/* Successful connect — save credentials and update state */
#ifdef M1_APP_WIFI_CONNECT_ENABLE
	if (!wifi_cred_save(ap_list[ap_view_idx].ssid, password))
		wifi_show_message("Connect", "Warning", "Credentials not saved");
	wifi_set_connected_state(ap_list[ap_view_idx].ssid);
#endif
	memset(password, 0, sizeof(password));

	if (resp.payload_len >= 2)
	{
		snprintf(line, sizeof(line), "CH:%d RSSI:%ddBm",
			resp.payload[0], (int8_t)resp.payload[1]);
		wifi_show_message("Connect", "Connected!", line);
	}
	else
	{
		wifi_show_message("Connect", "Connected!", ap_list[ap_view_idx].ssid);
	}

#ifdef M1_APP_WIFI_CONNECT_ENABLE
	/* Sync RTC via NTP if supported by the current ESP firmware.
	 * wifi_sync_rtc() is gated by M1_APP_WIFI_CONNECT_ENABLE in m1_wifi.h;
	 * this guard keeps the call site consistent.  With SiN360 firmware the
	 * stub is a no-op; with AT firmware it performs the actual NTP sync. */
	wifi_sync_rtc();
#endif
}


/*============================================================================*/
/**
  * @brief Scans for wifi access point list
  */
/*============================================================================*/
void wifi_scan_ap(void)
{
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint16_t list_count;

	/* Reset the pending-target flag for this scan session. */
	s_wifi_target_selected = false;

	/* Initialize ESP32 if needed */
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	if (!m1_esp32_get_init_status())
	{
		m1_esp32_init();
		wifi_draw_message("WiFi", "Starting ESP32...", NULL);

		HAL_GPIO_WritePin(ESP32_EN_GPIO_Port, ESP32_EN_Pin, GPIO_PIN_RESET);
		vTaskDelay(pdMS_TO_TICKS(200));
		HAL_GPIO_WritePin(ESP32_EN_GPIO_Port, ESP32_EN_Pin, GPIO_PIN_SET);
		vTaskDelay(pdMS_TO_TICKS(2000));
	}

	/* Only AT firmware needs the legacy task for capability probing. */
	if (m1_esp32_lifecycle_at_task_required(m1_esp32_active_transport()) &&
	    !get_esp32_main_init_status())
		esp32_main_init();

	/* Show scanning status */
	wifi_draw_message("WiFi", "Scanning AP...", NULL);

	/* Perform the scan */
	list_count = wifi_do_scan();

	if (list_count)
	{
		ap_view_idx = 0;
		wifi_ap_list_draw();
	}
	else
	{
		m1_u8g2_firstpage();
		u8g2_DrawStr(&m1_u8g2, 6, 15, M1_WIFI_SCAN_FAIL_LINE_1);
		u8g2_DrawXBMP(&m1_u8g2, M1_LCD_DISPLAY_WIDTH / 2 - 32 / 2,
			M1_LCD_DISPLAY_HEIGHT / 2 - 2, 32, 32, wifi_error_32x32);
		u8g2_DrawStr(&m1_u8g2, 6, 15 + M1_GUI_ROW_SPACING + M1_GUI_FONT_HEIGHT,
			M1_WIFI_SCAN_FAIL_LINE_2);
		m1_u8g2_nextpage();
	}

	/* Main UI loop */
	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE)
		{
			if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			{
				ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
					if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
					{
						/* CMD_WIFI_SCAN_STOP is a SiN360 binary-SPI command;
						 * AT firmware (dag/T-800) has no equivalent because
						 * AT+CWLAP is blocking and already complete. */
						if (!wifi_use_at_transport())
						{
							m1_resp_t resp;
							m1_esp32_simple_cmd(CMD_WIFI_SCAN_STOP, &resp, 1000);
						}

						xQueueReset(main_q_hdl);
						break;
					}
				else if (this_button_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
				{
					if (list_count)
						wifi_ap_list_print(true);
				}
				else if (this_button_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
				{
					if (list_count)
						wifi_ap_list_print(false);
				}
#ifdef M1_APP_WIFI_CONNECT_ENABLE
				else if (this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
				{
					/* "Scan" button — available only when viewing the connected AP */
					if (list_count && ap_list && ap_view_idx < ap_count &&
					    wifi_is_connected() &&
					    strncmp(s_wifi_stub_ssid, ap_list[ap_view_idx].ssid,
					            sizeof(s_wifi_stub_ssid)) == 0)
					{
						uint8_t choice = m1_message_box_choice(
							&m1_u8g2, "Net Scan", NULL, NULL,
							"Ping\nARP\nSSH\nPorts");
						if (choice == 1)      wifi_scan_ping();
						else if (choice == 2) wifi_scan_arp();
						else if (choice == 3) wifi_scan_ssh();
						else if (choice == 4) wifi_scan_ports();
						wifi_ap_list_draw();
					}
				}
#endif
				else if (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					if (list_count && ap_list && ap_view_idx < ap_count)
					{
#ifdef M1_APP_WIFI_CONNECT_ENABLE
						if (wifi_is_connected() &&
						    strncmp(s_wifi_stub_ssid, ap_list[ap_view_idx].ssid,
						            sizeof(s_wifi_stub_ssid)) == 0)
						{
							wifi_disconnect();
							/* Redraw AP list after returning from disconnect */
							wifi_ap_list_draw();
						}
						else
#endif
						{
							/* Open the selected-network Target context
							 * (Target + Connect groups, plan §3.2): flag the
							 * selection and hand control back to the Scan &
							 * Connect scene delegate, which pushes the Target
							 * menu for ap_list[ap_view_idx]. */
							s_wifi_target_selected = true;
							xQueueReset(main_q_hdl);
							break;
						}
					}
				}
			}
		}
	}
}

/*============================================================================*/
/*  WiFi Sniffer / Packet Monitor UI                                         */
/*============================================================================*/

#define SNIFF_POLL_MS       200
#define SNIFF_CMD_TIMEOUT   5000
#define STA_SCAN_DURATION   10000

/* Content font: 5x8 pixel, fits 25 chars/line, 5-6 content lines below title */
#define SF_Y_START  22
#define SF_Y_STEP   9

/* ---- ESP32 init helper ---- */
static void ensure_esp32_ready_with_status(bool show_status)
{
	if (show_status)
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	if (!m1_esp32_get_init_status())
	{
		m1_esp32_init();
		if (show_status)
			wifi_draw_message("WiFi", "Starting ESP32...", NULL);

		HAL_GPIO_WritePin(ESP32_EN_GPIO_Port, ESP32_EN_Pin, GPIO_PIN_RESET);
		vTaskDelay(pdMS_TO_TICKS(200));
		HAL_GPIO_WritePin(ESP32_EN_GPIO_Port, ESP32_EN_Pin, GPIO_PIN_SET);
		vTaskDelay(pdMS_TO_TICKS(2000));
	}
	if (m1_esp32_lifecycle_at_task_required(m1_esp32_active_transport()) &&
	    !get_esp32_main_init_status())
		esp32_main_init();
}

static void ensure_esp32_ready(void)
{
	ensure_esp32_ready_with_status(true);
}

/* ---- Sniffer packet display ---- */
static void sniffer_draw_packet(const m1_resp_t *resp, const char *title,
	uint16_t count, bool paused)
{
	char ln[26];
	uint8_t ptype = resp->payload[0];
	int8_t rssi = (int8_t)resp->payload[1];
	uint8_t ch = resp->payload[2];
	uint8_t dlen = resp->payload[3];
	const uint8_t *d = &resp->payload[4];

	m1_u8g2_firstpage();

	/* Title bar */
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 10,
		paused ? "[PAUSED]" : title);
	sprintf(ln, "#%d", count);
	u8g2_DrawStr(&m1_u8g2, 128 - strlen(ln) * M1_GUI_FONT_WIDTH,
		10, ln);
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

	/* Content with smaller font */
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	uint8_t y = SF_Y_START;

	switch (ptype) {
	case SNIFF_BEACON:
	case SNIFF_PWNAGOTCHI:
		if (dlen >= 8) {
			uint8_t sl = d[7];
			if (sl > 24) sl = 24;
			if (sl > 0) { memcpy(ln, &d[8], sl); ln[sl] = '\0'; }
			else strcpy(ln, "*hidden*");
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "%02X:%02X:%02X:%02X:%02X:%02X",
				d[0], d[1], d[2], d[3], d[4], d[5]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "RSSI:%ddBm CH:%d", rssi, ch);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			const char *auth = "Open";
			if (d[6] == 2) auth = "WPA";
			else if (d[6] >= 3) auth = "WPA2+";
			sprintf(ln, "Auth: %s", auth);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln);
		}
		break;

	case SNIFF_PROBE_REQ:
		if (dlen >= 7) {
			sprintf(ln, "%02X:%02X:%02X:%02X:%02X:%02X",
				d[0], d[1], d[2], d[3], d[4], d[5]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			uint8_t sl = d[6];
			if (sl > 0) {
				if (sl > 24) sl = 24;
				memcpy(ln, &d[7], sl); ln[sl] = '\0';
			} else {
				strcpy(ln, "*broadcast*");
			}
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "RSSI:%ddBm CH:%d", rssi, ch);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln);
		}
		break;

	case SNIFF_DEAUTH:
		if (dlen >= 14) {
			sprintf(ln, "S>%02X:%02X:%02X:%02X:%02X:%02X",
				d[0], d[1], d[2], d[3], d[4], d[5]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "D>%02X:%02X:%02X:%02X:%02X:%02X",
				d[6], d[7], d[8], d[9], d[10], d[11]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			uint16_t reason = d[12] | (d[13] << 8);
			sprintf(ln, "Reason:%d CH:%d", reason, ch);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "RSSI: %ddBm", rssi);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln);
		}
		break;

	case SNIFF_EAPOL:
		if (dlen >= 21) {
			sprintf(ln, "S>%02X:%02X:%02X:%02X:%02X:%02X",
				d[0], d[1], d[2], d[3], d[4], d[5]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "AP:%02X:%02X:%02X:%02X:%02X:%02X",
				d[12], d[13], d[14], d[15], d[16], d[17]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			uint16_t ki = d[18] | (d[19] << 8);
			sprintf(ln, "Key:%04X CH:%d", ki, ch);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "PMKID:%s %ddBm",
				d[20] ? "YES!" : "no", rssi);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln);
		}
		break;

	case SNIFF_SAE:
		if (dlen >= 22) {
			sprintf(ln, "S>%02X:%02X:%02X:%02X:%02X:%02X",
				d[0], d[1], d[2], d[3], d[4], d[5]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "D>%02X:%02X:%02X:%02X:%02X:%02X",
				d[6], d[7], d[8], d[9], d[10], d[11]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			uint16_t alg = d[18] | (d[19] << 8);
			uint16_t seq = d[20] | (d[21] << 8);
			snprintf(ln, sizeof(ln), "A:%d S:%d CH:%d", alg, seq, ch);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "RSSI: %ddBm", rssi);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln);
		}
		break;

	default: /* SNIFF_ALL / raw */
		if (dlen >= 1) {
			const char *ft = "Other";
			uint8_t fc = d[0];
			if (fc == 0x80) ft = "Beacon";
			else if (fc == 0x40) ft = "ProbeReq";
			else if (fc == 0x50) ft = "ProbeRsp";
			else if (fc == 0xC0) ft = "Deauth";
			else if (fc == 0xA0) ft = "Disassoc";
			else if (fc == 0xB0) ft = "Auth";
			else if ((fc & 0x0C) == 0x08) ft = "Data";
			sprintf(ln, "Type: %s", ft);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
		}
		if (dlen >= 7) {
			sprintf(ln, "S>%02X:%02X:%02X:%02X:%02X:%02X",
				d[1], d[2], d[3], d[4], d[5], d[6]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
		}
		if (dlen >= 13) {
			sprintf(ln, "D>%02X:%02X:%02X:%02X:%02X:%02X",
				d[7], d[8], d[9], d[10], d[11], d[12]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
		}
		if (dlen >= 15) {
			uint16_t flen = d[13] | (d[14] << 8);
			sprintf(ln, "L:%d CH:%d %ddBm", flen, ch, rssi);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln);
		}
		break;
	}

	m1_u8g2_nextpage();
}


/* ---- Generic sniffer runner ---- */
/* Build a SiN360-style m1_resp_t from a CD3 monitor-read frame so the
 * existing sniffer UI (sniffer_draw_packet / wifi_mac_track_resp_match)
 * can render it without knowing the transport.  The binary-SPI format is:
 *   resp.payload[0] = sniff_type
 *   resp.payload[1] = rssi
 *   resp.payload[2] = channel
 *   resp.payload[3] = frame length
 *   resp.payload[4..] = frame bytes
 */
static void wifi_sniffer_resp_from_monitor_frame(uint8_t sniff_type,
                                                 const uint8_t *frame,
                                                 uint16_t frame_len,
                                                 int8_t rssi,
                                                 uint8_t channel,
                                                 m1_resp_t *out_resp)
{
	memset(out_resp, 0, sizeof(*out_resp));
	out_resp->magic = M1_CMD_MAGIC;
	out_resp->cmd_id = CMD_PKTMON_NEXT;
	out_resp->status = RESP_OK;

	uint16_t plen = (uint16_t)(1u + 1u + 1u + 1u + frame_len);
	if (plen > M1_MAX_RESP_PAYLOAD)
		plen = M1_MAX_RESP_PAYLOAD;
	out_resp->payload_len = (uint8_t)plen;

	out_resp->payload[0] = sniff_type;
	out_resp->payload[1] = (uint8_t)rssi;
	out_resp->payload[2] = channel;
	out_resp->payload[3] = (uint8_t)(plen - 4u);
	if (frame && frame_len > 0u) {
		uint16_t copy = (uint16_t)(plen - 4u);
		if (copy > frame_len)
			copy = frame_len;
		memcpy(&out_resp->payload[4], frame, copy);
	}
}

static void wifi_sniffer_run(uint8_t sniff_type, const char *title)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp;
	m1_resp_t last_resp;
	int spi_ret;
	uint16_t pkt_count = 0;
	bool paused = false;
	bool has_pkt = false;
	bool use_rpc = (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC);
	m1_pcap_session_t cap_sess = {0};
	uint8_t *rpc_frame = NULL;

	ensure_esp32_ready();

	wifi_draw_message(title, "Starting...", NULL);

	if (use_rpc)
	{
		/* Full-size buffer so monitor_read reports the true frame length;
		 * the capture session does the snaplen truncation. */
		rpc_frame = (uint8_t *)malloc(M1_ESP32_RPC_RESP_FRAME_MAX);
		if (!rpc_frame)
			goto start_fail;
		if (m1_esp32_rpc_monitor_start(0u) != M1_ESP32_RPC_OK)
			goto start_fail;

		/* The RPC monitor transport delivers true raw 802.11 frames, so we
		 * can mirror MonstaShark and save a Wireshark-openable PCAPNG to SD.
		 * Best-effort: a missing/full SD card just disables the recording. */
		(void)m1_pcap_session_open(&cap_sess);
	}
	else
	{
		/* Build and send start command */
		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_PKTMON_START;
		cmd.payload_len = 3;
		cmd.payload[0] = sniff_type;
		cmd.payload[1] = 0; /* channel 0 = hop all */
		cmd.payload[2] = 5; /* 500ms hop interval */

		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
			goto start_fail;
	}

	/* Show waiting for packets */
	m1_u8g2_firstpage();
	u8g2_DrawStr(&m1_u8g2, 2, 10, title);
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 35, "Listening...");
	if (m1_pcap_session_active(&cap_sess))
		u8g2_DrawStr(&m1_u8g2, 2, 50, "REC pcapng");
	m1_u8g2_nextpage();

	/* Main sniffing loop */
	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(SNIFF_POLL_MS));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (use_rpc)
					(void)m1_esp32_rpc_monitor_stop();
				else
					m1_esp32_simple_cmd(CMD_PKTMON_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
			if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				paused = !paused;
				if (has_pkt)
					sniffer_draw_packet(&last_resp, title, pkt_count, paused);
			}
		}

		if (paused) continue;

		if (use_rpc)
		{
			uint8_t *frame = rpc_frame;
			uint16_t flen = 0u;
			uint8_t ch = 0u;
			int8_t rssi = 0;
			m1_esp32_rpc_status_t rst = m1_esp32_rpc_monitor_read(
			    frame, M1_ESP32_RPC_RESP_FRAME_MAX, &flen, &ch, &rssi);
			if (rst != M1_ESP32_RPC_OK || flen == 0u)
				continue;
			/* Save the full raw frame to the PCAPNG file (if recording). */
			if (m1_pcap_session_active(&cap_sess))
				(void)m1_pcap_session_write(&cap_sess, frame, flen, ch, rssi,
				                            (uint64_t)HAL_GetTick() * 1000u);
			wifi_sniffer_resp_from_monitor_frame(sniff_type, frame, flen,
			                                     rssi, ch, &resp);
		}
		else
		{
			/* Poll for next packet */
			spi_ret = m1_esp32_simple_cmd(CMD_PKTMON_NEXT, &resp, WIFI_NEXT_TIMEOUT_MS);
			if (spi_ret != 0 || resp.status != RESP_OK || resp.payload_len == 0)
				continue;
		}

		pkt_count++;
		memcpy(&last_resp, &resp, sizeof(m1_resp_t));
		has_pkt = true;
		sniffer_draw_packet(&last_resp, title, pkt_count, false);
	}
	m1_pcap_session_close(&cap_sess);
	free(rpc_frame);
	return;

start_fail:
	m1_pcap_session_close(&cap_sess);
	free(rpc_frame);
	m1_u8g2_firstpage();
	u8g2_DrawStr(&m1_u8g2, 6, 15, title);
	u8g2_DrawXBMP(&m1_u8g2, M1_LCD_DISPLAY_WIDTH / 2 - 32 / 2,
		M1_LCD_DISPLAY_HEIGHT / 2 - 2, 32, 32, wifi_error_32x32);
	u8g2_DrawStr(&m1_u8g2, 6, 15 + M1_GUI_ROW_SPACING + M1_GUI_FONT_HEIGHT,
		"Start failed!");
	m1_u8g2_nextpage();
	wifi_wait_dismiss();
}


/*============================================================================*/
/*  Signal Monitor UI                                                        */
/*============================================================================*/
void wifi_signal_monitor(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp;
	int spi_ret;
	uint8_t scroll_top = 1; /* first channel shown */
	char ln[26];

	ensure_esp32_ready();

	/* Start signal monitor */
	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_PKTMON_START;
	cmd.payload_len = 3;
	cmd.payload[0] = SNIFF_SIGNAL;
	cmd.payload[1] = 0;
	cmd.payload[2] = 5;

	spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
	if (spi_ret != 0 || resp.status != RESP_OK)
	{
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		m1_u8g2_firstpage();
		u8g2_DrawStr(&m1_u8g2, 6, 15, "Signal Monitor");
		u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
		m1_u8g2_nextpage();
		wifi_wait_dismiss();
		return;
	}

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_esp32_simple_cmd(CMD_PKTMON_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
			if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK && scroll_top > 1)
				scroll_top--;
			if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK && scroll_top < 9)
				scroll_top++;
		}

		/* Poll channel stats */
		spi_ret = m1_esp32_simple_cmd(CMD_PKTMON_NEXT, &resp, 500);
		if (spi_ret != 0 || resp.status != RESP_OK || resp.payload_len < 2)
			continue;

		uint8_t num_ch = resp.payload[0];
		if (num_ch > 13) num_ch = 13;

		/* Parse channel data: [ch(1) + count_lo(1) + count_hi(1) + avg_rssi(1)] */
		uint16_t counts[14] = {0};
		int8_t   rssis[14]  = {0};
		for (uint8_t i = 0; i < num_ch; i++)
		{
			uint8_t off = 1 + i * 4;
			if (off + 3 >= resp.payload_len) break;
			uint8_t c = resp.payload[off];
			if (c >= 1 && c <= 13)
			{
				counts[c] = resp.payload[off + 1] | (resp.payload[off + 2] << 8);
				rssis[c] = (int8_t)resp.payload[off + 3];
			}
		}

		/* Find max count for bar scaling */
		uint16_t max_cnt = 1;
		for (uint8_t i = 1; i <= 13; i++)
			if (counts[i] > max_cnt) max_cnt = counts[i];

		/* Draw */
		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10,
			"Signal Monitor");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		uint8_t y = SF_Y_START;

		for (uint8_t c = scroll_top; c < scroll_top + 5 && c <= 13; c++)
		{
			/* Channel number + bar + count + RSSI */
			sprintf(ln, "%2d", c);
			u8g2_DrawStr(&m1_u8g2, 0, y, ln);

			/* Draw bar: 40px max width starting at x=14 */
			if (counts[c] > 0)
			{
				uint8_t bar_w = (uint8_t)((uint32_t)counts[c] * 40 / max_cnt);
				if (bar_w < 1) bar_w = 1;
				u8g2_DrawBox(&m1_u8g2, 14, y - 6, bar_w, 6);
			}

			/* Count and RSSI text after bar area */
			if (counts[c] > 0)
				sprintf(ln, "%d %ddB", counts[c], rssis[c]);
			else
				sprintf(ln, "0");
			u8g2_DrawStr(&m1_u8g2, 58, y, ln);

			y += SF_Y_STEP;
		}

		m1_u8g2_nextpage();
	}
}

/* wifi_sta_t is defined in wifi_sta_record.h (extracted pure-logic module). */

/* WIFI_STA_MAX is defined in wifi_sta_record.h */

static wifi_sta_t *sta_list_data = NULL;
static uint16_t sta_total = 0;
static uint16_t sta_view_idx = 0;

/* wifi_mac_is_zero(), wifi_mac_format(), wifi_mac_match() are provided by
 * wifi_mac_utils.h (extracted pure-logic module). */

static bool wifi_mac_track_pick_selected(uint8_t target[6], char *label, size_t label_len)
{
	if (sta_list_data)
	{
		for (uint16_t i = 0; i < sta_total; i++)
		{
			if (!sta_list_data[i].selected) continue;
			memcpy(target, sta_list_data[i].mac, 6);
			snprintf(label, label_len, "STA %d/%d", i + 1, sta_total);
			return true;
		}
	}

	if (ap_list)
	{
		for (uint16_t i = 0; i < ap_count; i++)
		{
			if (!ap_list[i].selected) continue;
			memcpy(target, ap_list[i].bssid, 6);
			snprintf(label, label_len, "AP %d/%d", i + 1, ap_count);
			return true;
		}
	}

	return false;
}

static bool wifi_mac_track_pick_manual(uint8_t target[6], char *label, size_t label_len)
{
	char data[18] = "00 00 00 00 00 00";

	if (m1_vkbs_get_data("Track MAC:", data) == 0)
	{
		return false;
	}

	memset(target, 0, 6);
	if (m1_strtob_with_base(data, target, 6, 16) != 6 || wifi_mac_is_zero(target))
	{
		wifi_show_message("MAC Track", "Need 6 bytes", "Example: AA BB...");
		return false;
	}

	snprintf(label, label_len, "Manual");
	return true;
}

static bool wifi_mac_track_resp_match(const m1_resp_t *resp, const uint8_t target[6],
	const char **ptype_out, const char **role_out, int8_t *rssi_out, uint8_t *ch_out)
{
	uint8_t ptype;
	uint8_t dlen;
	const uint8_t *d;

	if (!resp || resp->payload_len < 4)
	{
		return false;
	}

	ptype = resp->payload[0];
	dlen = resp->payload[3];
	d = &resp->payload[4];
	if (rssi_out) *rssi_out = (int8_t)resp->payload[1];
	if (ch_out) *ch_out = resp->payload[2];
	if (ptype_out) *ptype_out = "Other";
	if (role_out) *role_out = "Seen";

	switch (ptype)
	{
	case SNIFF_BEACON:
	case SNIFF_PWNAGOTCHI:
		if (ptype_out) *ptype_out = (ptype == SNIFF_PWNAGOTCHI) ? "Pwnagotchi" : "Beacon";
		if (dlen >= 6 && wifi_mac_match(&d[0], target))
		{
			if (role_out) *role_out = "BSSID";
			return true;
		}
		break;

	case SNIFF_PROBE_REQ:
		if (ptype_out) *ptype_out = "Probe";
		if (dlen >= 6 && wifi_mac_match(&d[0], target))
		{
			if (role_out) *role_out = "Client";
			return true;
		}
		break;

	case SNIFF_DEAUTH:
		if (ptype_out) *ptype_out = "Deauth";
		if (dlen >= 12)
		{
			if (wifi_mac_match(&d[0], target))
			{
				if (role_out) *role_out = "Source";
				return true;
			}
			if (wifi_mac_match(&d[6], target))
			{
				if (role_out) *role_out = "Dest";
				return true;
			}
		}
		break;

	case SNIFF_EAPOL:
		if (ptype_out) *ptype_out = "EAPOL";
		if (dlen >= 18)
		{
			if (wifi_mac_match(&d[0], target))
			{
				if (role_out) *role_out = "Source";
				return true;
			}
			if (wifi_mac_match(&d[6], target))
			{
				if (role_out) *role_out = "Dest";
				return true;
			}
			if (wifi_mac_match(&d[12], target))
			{
				if (role_out) *role_out = "BSSID";
				return true;
			}
		}
		break;

	case SNIFF_SAE:
		if (ptype_out) *ptype_out = "SAE";
		if (dlen >= 18)
		{
			if (wifi_mac_match(&d[0], target))
			{
				if (role_out) *role_out = "Source";
				return true;
			}
			if (wifi_mac_match(&d[6], target))
			{
				if (role_out) *role_out = "Dest";
				return true;
			}
			if (wifi_mac_match(&d[12], target))
			{
				if (role_out) *role_out = "BSSID";
				return true;
			}
		}
		break;

	default:
		if (ptype_out) *ptype_out = "Raw";
		if (dlen >= 13)
		{
			if (wifi_mac_match(&d[1], target))
			{
				if (role_out) *role_out = "Source";
				return true;
			}
			if (wifi_mac_match(&d[7], target))
			{
				if (role_out) *role_out = "Dest";
				return true;
			}
		}
		break;
	}

	return false;
}

/*============================================================================*/
/*  2.4 GHz Channel Survey (ported from dagnazty/M1_T-1000)                  */
/*============================================================================*/
/**
  * @brief  Scan visible APs and display a 2.4 GHz channel environment summary.
  *
  * Shows a bar chart of APs per channel (1–13) plus key statistics: total AP
  * count, busiest channel, best (least-congested) channel, and strongest RSSI.
  * Uses the existing SiN360 binary SPI scan infrastructure (wifi_do_scan).
  * Ported from dagnazty/M1_T-1000; adapted to Hapax scene architecture.
  */
void wifi_survey_24g(void)
{
	wifi_ch_analysis_t  ana;
	char     buf[32];
	uint16_t count;

	ensure_esp32_ready();

	/* Show scanning status (non-blocking draw) */
	wifi_draw_message("2.4G Survey", "Scanning APs...", "");

	count = wifi_do_scan();

	if (count == 0)
	{
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		m1_u8g2_firstpage();
		u8g2_DrawStr(&m1_u8g2, 2, 8, "2.4G Survey");
		u8g2_DrawHLine(&m1_u8g2, 0, 10, 128);
		u8g2_DrawStr(&m1_u8g2, 4, 30, "No APs found");
		m1_u8g2_nextpage();
		wifi_wait_dismiss();
		return;
	}

	/* Extract channel + RSSI arrays from ap_list for the pure-logic helper */
	{
		uint8_t  ch_arr[WIFI_AP_MAX];
		int8_t   rs_arr[WIFI_AP_MAX];
		uint16_t n = (count > WIFI_AP_MAX) ? WIFI_AP_MAX : count;
		for (uint16_t i = 0; i < n; i++)
		{
			ch_arr[i] = ap_list[i].channel;
			rs_arr[i] = ap_list[i].rssi;
		}
		wifi_ch_analysis_compute(ch_arr, rs_arr, n, &ana);
	}

	/* ---- Draw results ---- */
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	m1_u8g2_firstpage();

	/* Title bar */
	u8g2_DrawStr(&m1_u8g2, 2, 8, "2.4G Survey");
	u8g2_DrawHLine(&m1_u8g2, 0, 10, 128);

	/* Channel bar chart: channels 1-13, bar=8px wide, gap=1px, chart 28px tall
	 * Region: x=1..117, chart top y=11, baseline y=39                          */
	{
		const uint8_t chart_top  = 11;
		const uint8_t chart_h    = 28;
		const uint8_t bar_w      =  8;
		const uint8_t bar_step   =  9; /* bar_w + 1 px gap */

		for (uint8_t ch = 1; ch <= 13; ch++)
		{
			uint8_t bar_h = wifi_ch_bar_height(
				ana.ch_count[ch], ana.busiest_count, chart_h);
			uint8_t bx = 1 + (ch - 1) * bar_step;
			if (bar_h > 0)
				u8g2_DrawBox(&m1_u8g2, bx,
				             chart_top + chart_h - bar_h,
				             bar_w, bar_h);
		}

		/* Baseline */
		u8g2_DrawHLine(&m1_u8g2, 1, chart_top + chart_h,
		               13 * bar_step - 1);

		/* Small downward arrow below the best (quietest) channel bar */
		{
			uint8_t ax = 1 + (ana.best_ch - 1) * bar_step + bar_w / 2;
			uint8_t ay = chart_top + chart_h + 1;
			u8g2_DrawPixel(&m1_u8g2, ax,     ay);
			u8g2_DrawPixel(&m1_u8g2, ax - 1, ay + 1);
			u8g2_DrawPixel(&m1_u8g2, ax + 1, ay + 1);
			u8g2_DrawPixel(&m1_u8g2, ax,     ay + 1);
		}
	}

	/* Summary text — 2 lines below chart */
	snprintf(buf, sizeof(buf), "%u APs   Best: ch %u", ana.total_aps, ana.best_ch);
	u8g2_DrawStr(&m1_u8g2, 0, 51, buf);
	snprintf(buf, sizeof(buf), "Busy: ch %u (%u)   %d dBm",
	         ana.busiest_ch, ana.busiest_count, (int)ana.strongest_rssi);
	u8g2_DrawStr(&m1_u8g2, 0, 62, buf);

	m1_u8g2_nextpage();
	wifi_wait_dismiss();
}

void wifi_mac_track(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp;
	uint8_t target[6] = {0};
	char target_str[18];
	char target_label[18];
	char ln[26];
	const char *last_type = "None";
	const char *last_role = "";
	int8_t last_rssi = 0;
	uint8_t last_ch = 0;
	uint32_t start_tick;
	uint32_t packets = 0;
	uint32_t hits = 0;
	int spi_ret;
	bool use_rpc = (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC);

	ensure_esp32_ready();

	if (!wifi_mac_track_pick_selected(target, target_label, sizeof(target_label)))
	{
		if (!wifi_mac_track_pick_manual(target, target_label, sizeof(target_label)))
		{
			return;
		}
	}
	wifi_mac_format(target, target_str, sizeof(target_str));

	if (use_rpc)
	{
		if (m1_esp32_rpc_monitor_start(0u) != M1_ESP32_RPC_OK)
		{
			wifi_show_message("MAC Track", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}
	else
	{
		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_PKTMON_START;
		cmd.payload_len = 3;
		cmd.payload[0] = SNIFF_ALL;
		cmd.payload[1] = 0;
		cmd.payload[2] = 3; /* faster hop for tracking */

		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			wifi_show_message("MAC Track", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}

	start_tick = HAL_GetTick();

	while (1)
	{
		uint32_t elapsed = (HAL_GetTick() - start_tick) / 1000;

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10, "MAC TRACK");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		snprintf(ln, sizeof(ln), "%s", target_str);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START, ln);
		snprintf(ln, sizeof(ln), "Hits:%lu Pkts:%lu",
			(unsigned long)hits, (unsigned long)packets);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);
		snprintf(ln, sizeof(ln), "%s %s", last_type, last_role);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, ln);
		snprintf(ln, sizeof(ln), "CH:%u RSSI:%ddBm", last_ch, last_rssi);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 3 * SF_Y_STEP, ln);
		snprintf(ln, sizeof(ln), "%s %lus", target_label, (unsigned long)elapsed);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 4 * SF_Y_STEP, ln);
		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(SNIFF_POLL_MS));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (use_rpc)
					(void)m1_esp32_rpc_monitor_stop();
				else
					m1_esp32_simple_cmd(CMD_PKTMON_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
		}

		if (use_rpc)
		{
			uint8_t frame[M1_MAX_RESP_PAYLOAD];
			uint16_t flen = 0u;
			uint8_t ch = 0u;
			int8_t rssi = 0;
			m1_esp32_rpc_status_t rst = m1_esp32_rpc_monitor_read(
			    frame, sizeof(frame), &flen, &ch, &rssi);
			if (rst != M1_ESP32_RPC_OK || flen == 0u)
				continue;
			wifi_sniffer_resp_from_monitor_frame(SNIFF_ALL, frame, flen,
			                                     rssi, ch, &resp);
		}
		else
		{
			spi_ret = m1_esp32_simple_cmd(CMD_PKTMON_NEXT, &resp, WIFI_NEXT_TIMEOUT_MS);
			if (spi_ret != 0 || resp.status != RESP_OK || resp.payload_len == 0)
			{
				continue;
			}
		}

		packets++;
		if (wifi_mac_track_resp_match(&resp, target, &last_type, &last_role, &last_rssi, &last_ch))
		{
			hits++;
		}
	}
}


/*============================================================================*/
/*  Station Scan UI                                                          */
/*============================================================================*/

static void sta_list_free(void)
{
	if (sta_list_data) { free(sta_list_data); sta_list_data = NULL; }
	sta_total = 0;
	sta_view_idx = 0;
}

static uint16_t sta_do_scan(void)
{
	m1_cmd_t cmd;
	m1_resp_t resp;
	int ret;
	bool use_rpc = (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC);

	sta_list_free();

	if (use_rpc)
	{
		/* CD3 station scan: target is the currently selected AP.  The UI
		 * expects results after a fixed countdown, so start the scan, wait,
		 * then fetch results. */
		wifi_ap_t *ap = (ap_list && ap_count && ap_view_idx < ap_count)
		                ? &ap_list[ap_view_idx] : NULL;
		uint8_t bssid[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
		uint8_t channel = 0u;
		if (ap) {
			memcpy(bssid, ap->bssid, 6u);
			channel = ap->channel;
		}
		const uint8_t dur_s = (uint8_t)(STA_SCAN_DURATION / 1000u);
		if (m1_esp32_rpc_sta_scan_start(bssid, channel, dur_s) != M1_ESP32_RPC_OK)
			return 0u;

		/* Show scanning screen with countdown — Back-press aborts early */
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		for (int sec = STA_SCAN_DURATION / 1000; sec > 0; sec--)
		{
			char msg[25];
			S_M1_Main_Q_t q_evt;
			S_M1_Buttons_Status btn_s;

			sprintf(msg, "%ds remaining", sec);
			wifi_draw_message("Station Scan", "Scanning...", msg);

			if (xQueueReceive(main_q_hdl, &q_evt, pdMS_TO_TICKS(1000)) == pdTRUE &&
			    q_evt.q_evt_type == Q_EVENT_KEYPAD)
			{
				xQueueReceive(button_events_q_hdl, &btn_s, 0);
				if (btn_s.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					return 0u;
				}
			}
		}

		m1_esp32_rpc_sta_entry_t entries[WIFI_STA_MAX];
		uint8_t rpc_count = 0u;
		if (m1_esp32_rpc_sta_scan_results(entries, WIFI_STA_MAX, &rpc_count) != M1_ESP32_RPC_OK
		    || rpc_count == 0u)
			return 0u;

		sta_total = rpc_count;
		sta_list_data = (wifi_sta_t *)malloc(sta_total * sizeof(wifi_sta_t));
		if (!sta_list_data) { sta_total = 0; return 0; }
		memset(sta_list_data, 0, sta_total * sizeof(wifi_sta_t));

		for (uint8_t i = 0u; i < rpc_count; i++)
		{
			memcpy(sta_list_data[i].mac, entries[i].mac, 6u);
			sta_list_data[i].rssi = entries[i].rssi;
			sta_list_data[i].channel = channel ? channel : 1u;
			if (ap)
				memcpy(sta_list_data[i].bssid, ap->bssid, 6u);
			sta_list_data[i].ssid[0] = '\0';

			sprintf(sta_list_data[i].mac_str, "%02X:%02X:%02X:%02X:%02X:%02X",
				sta_list_data[i].mac[0], sta_list_data[i].mac[1],
				sta_list_data[i].mac[2], sta_list_data[i].mac[3],
				sta_list_data[i].mac[4], sta_list_data[i].mac[5]);
		}
		return sta_total;
	}

	/* Start station scan with channel hopping */
	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_STA_SCAN_START;
	cmd.payload_len = 1;
	cmd.payload[0] = 0; /* hop all channels */

	ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
	if (ret != 0 || resp.status != RESP_OK)
		return 0;

	/* Show scanning screen with countdown — Back-press aborts early */
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	for (int sec = STA_SCAN_DURATION / 1000; sec > 0; sec--)
	{
		char msg[25];
		S_M1_Main_Q_t q_evt;
		S_M1_Buttons_Status btn_s;

		sprintf(msg, "%ds remaining", sec);
		wifi_draw_message("Station Scan", "Scanning...", msg);

		if (xQueueReceive(main_q_hdl, &q_evt, pdMS_TO_TICKS(1000)) == pdTRUE &&
		    q_evt.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn_s, 0);
			if (btn_s.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_esp32_simple_cmd(CMD_STA_SCAN_STOP, &resp, SNIFF_CMD_TIMEOUT);
				return 0;
			}
		}
	}

	/* Stop scan — returns count and resets index */
	ret = m1_esp32_simple_cmd(CMD_STA_SCAN_STOP, &resp, SNIFF_CMD_TIMEOUT);
	if (ret != 0 || resp.status != RESP_OK)
		return 0;

	sta_total = resp.payload[0] | ((uint16_t)resp.payload[1] << 8);
	if (sta_total == 0)
		return 0;
	if (sta_total > WIFI_STA_MAX)
		sta_total = WIFI_STA_MAX;

	sta_list_data = (wifi_sta_t *)malloc(sta_total * sizeof(wifi_sta_t));
	if (!sta_list_data) { sta_total = 0; return 0; }
	memset(sta_list_data, 0, sta_total * sizeof(wifi_sta_t));

	/* Fetch each station record */
	for (uint16_t i = 0; i < sta_total; i++)
	{
		ret = m1_esp32_simple_cmd(CMD_STA_SCAN_NEXT, &resp, WIFI_NEXT_TIMEOUT_MS);
		if (ret != 0 || resp.status != RESP_OK || resp.payload_len < 15)
		{
			sta_total = i;
			break;
		}

		/* Unpack: mac(6) + rssi(1) + ch(1) + bssid(6) + ssid_len(1) + ssid(N) + remaining(2) */
		memcpy(sta_list_data[i].mac, &resp.payload[0], 6);
		sta_list_data[i].rssi = (int8_t)resp.payload[6];
		sta_list_data[i].channel = resp.payload[7];
		memcpy(sta_list_data[i].bssid, &resp.payload[8], 6);

		uint8_t sl = resp.payload[14];
		if (sl > 32) sl = 32;
		if (sl > 0)
			memcpy(sta_list_data[i].ssid, &resp.payload[15], sl);
		sta_list_data[i].ssid[sl] = '\0';

		sprintf(sta_list_data[i].mac_str, "%02X:%02X:%02X:%02X:%02X:%02X",
			sta_list_data[i].mac[0], sta_list_data[i].mac[1],
			sta_list_data[i].mac[2], sta_list_data[i].mac[3],
			sta_list_data[i].mac[4], sta_list_data[i].mac[5]);
	}

	return sta_total;
}

static uint16_t sta_list_print(bool up_dir)
{
	char ln[25];
	uint8_t y;

	if (!sta_list_data || !sta_total)
	{
		sta_view_idx = 0;
		return 0;
	}

	if (up_dir)
	{
		if (sta_view_idx == 0) sta_view_idx = sta_total - 1; else sta_view_idx--;
	}
	else
	{
		sta_view_idx++;
		if (sta_view_idx >= sta_total) sta_view_idx = 0;
	}

	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 10, "Stations:");

	sprintf(ln, "%d", sta_total);
	u8g2_DrawStr(&m1_u8g2, 2 + strlen("Stations: ") * M1_GUI_FONT_WIDTH + 2,
		10, ln);

	sprintf(ln, "%s%d/%d", sta_list_data[sta_view_idx].selected ? "*" : "", sta_view_idx + 1, sta_total);
	u8g2_DrawStr(&m1_u8g2, M1_LCD_DISPLAY_WIDTH - 6 * M1_GUI_FONT_WIDTH,
		10, ln);
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	y = SF_Y_START;

	/* MAC address */
	u8g2_DrawStr(&m1_u8g2, 2, y, sta_list_data[sta_view_idx].mac_str);
	y += SF_Y_STEP;

	/* SSID or probe target */
	if (sta_list_data[sta_view_idx].ssid[0])
	{
		strncpy(ln, sta_list_data[sta_view_idx].ssid, 24);
		ln[24] = '\0';
	}
	else
		strcpy(ln, "*no probe*");
	u8g2_DrawStr(&m1_u8g2, 2, y, ln);
	y += SF_Y_STEP;

	/* Associated AP BSSID */
	uint8_t *b = sta_list_data[sta_view_idx].bssid;
	if (b[0] || b[1] || b[2] || b[3] || b[4] || b[5])
	{
		sprintf(ln, "AP:%02X:%02X:%02X:%02X:%02X:%02X",
			b[0], b[1], b[2], b[3], b[4], b[5]);
	}
	else
		strcpy(ln, "AP: unknown");
	u8g2_DrawStr(&m1_u8g2, 2, y, ln);
	y += SF_Y_STEP;

	/* RSSI and channel */
	sprintf(ln, "RSSI:%ddBm CH:%d", sta_list_data[sta_view_idx].rssi,
		sta_list_data[sta_view_idx].channel);
	u8g2_DrawStr(&m1_u8g2, 2, y, ln);

	m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Select", NULL, NULL);
	m1_u8g2_nextpage();
	return sta_total;
}


void wifi_station_scan(void)
{
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint16_t list_count;

	ensure_esp32_ready();

	list_count = sta_do_scan();

	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	if (list_count)
	{
		sta_list_print(true);
	}
	else
	{
		m1_u8g2_firstpage();
		u8g2_DrawStr(&m1_u8g2, 6, 15, "Station Scan");
		u8g2_DrawXBMP(&m1_u8g2, M1_LCD_DISPLAY_WIDTH / 2 - 32 / 2,
			M1_LCD_DISPLAY_HEIGHT / 2 - 2, 32, 32, wifi_error_32x32);
		u8g2_DrawStr(&m1_u8g2, 6, 15 + M1_GUI_ROW_SPACING + M1_GUI_FONT_HEIGHT,
			"No stations found");
		m1_u8g2_nextpage();
	}

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &this_button_status, 0);
				if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					xQueueReset(main_q_hdl);
					break;
				}
			else if (this_button_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (list_count) sta_list_print(true);
			}
			else if (this_button_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
				{
					if (list_count) sta_list_print(false);
				}
				else if (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					if (list_count && sta_list_data && sta_view_idx < sta_total)
					{
						sta_list_data[sta_view_idx].selected = !sta_list_data[sta_view_idx].selected;
						sta_list_print(true);
						sta_list_print(false);
					}
				}
			}
		}
	}


/*============================================================================*/
/*  Sniffer menu entry wrappers                                              */
/*============================================================================*/
void wifi_sniff_all(void)        { wifi_sniffer_run(SNIFF_ALL, "All Packets"); }
void wifi_sniff_beacon(void)     { wifi_sniffer_run(SNIFF_BEACON, "Beacons"); }
void wifi_sniff_probe(void)      { wifi_sniffer_run(SNIFF_PROBE_REQ, "Probe Req"); }
void wifi_sniff_deauth(void)     { wifi_sniffer_run(SNIFF_DEAUTH, "Deauth"); }
void wifi_sniff_pwnagotchi(void) { wifi_sniffer_run(SNIFF_PWNAGOTCHI, "Pwnagotchi"); }
void wifi_sniff_sae(void)        { wifi_sniffer_run(SNIFF_SAE, "SAE/WPA3"); }


/*============================================================================*/
/*  PMKID Capture — dag T-800 AT path (AT+CWLAP + AT+M1PMKID)               */
/*============================================================================*/

/*
 * wifi_pmkid_at() uses the dag T-800 AT firmware to actively solicit the
 * PMKID from a chosen AP.  Transport: spi_AT_send_recv() with AT text
 * commands — not the SiN360 binary protocol.  Gated on M1_ESP32_CAP_BEACON
 * which is the T-800 fingerprint bit.
 *
 * Blocking: AT+CWLAP up to 12 s; AT+M1PMKID up to 18 s.  Both durations
 * are bounded and short enough that no cancel mechanism is needed.
 */

/* Draw one AT-scan AP entry for the selection list (one at a time). */
static void pmkid_at_draw_ap(const wifi_at_ap_t *aps, uint8_t idx, uint8_t total)
{
	char ln[26];

	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	snprintf(ln, sizeof(ln), "PMKID - %d/%d", idx + 1, total);
	u8g2_DrawStr(&m1_u8g2, 2, 9, ln);
	u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);

	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);

	/* SSID (truncated) */
	char ssid_buf[21];
	if (aps[idx].ssid[0] == '\0')
		snprintf(ssid_buf, sizeof(ssid_buf), "*hidden*");
	else {
		strncpy(ssid_buf, aps[idx].ssid, 20);
		ssid_buf[20] = '\0';
	}
	u8g2_DrawStr(&m1_u8g2, 2, 22, ssid_buf);

	/* BSSID */
	char bssid_str[18];
	wifi_at_format_bssid(aps[idx].bssid, bssid_str);
	u8g2_DrawStr(&m1_u8g2, 2, 30, bssid_str);

	/* RSSI and channel */
	snprintf(ln, sizeof(ln), "RSSI: %ddBm  Ch: %d",
	         (int)aps[idx].rssi, (int)aps[idx].channel);
	u8g2_DrawStr(&m1_u8g2, 2, 38, ln);

	/* Bottom bar — OK = Grab, UP/DOWN to scroll */
	m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Grab", NULL, NULL);
	m1_u8g2_nextpage();
}

void wifi_pmkid_at(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	/* Keep resp_buf off the stack — 2 KB would consume the task's stack budget. */
	static char resp_buf[2048];
	wifi_at_ap_t *aps = NULL;
	uint8_t ap_cnt = 0;
	uint8_t sel_idx = 0;

	/* Bring up the SPI transport and AT task *before* checking the T-800
	 * capability gate below.  m1_esp32_has_cap() only probes when the SPI
	 * transport is already initialised (m1_esp32_get_init_status()); if
	 * this function is entered directly (e.g. fresh navigation into
	 * Attacks -> PMKID Grab without a prior WiFi scan), the transport and
	 * AT task would otherwise never have been started, causing the gate
	 * to fail with "Requires T-800" even on genuine dag T-800 firmware. */
	ensure_esp32_ready();
	if (!get_esp32_main_init_status())
		esp32_main_init();

	/* T-800 capability gate */
	if (!m1_esp32_has_cap(M1_ESP32_CAP_BEACON)) {
		wifi_show_message("PMKID Grab", "Requires T-800", "Flash dag firmware");
		return;
	}

	if (!get_esp32_main_init_status()) {
		wifi_show_message("PMKID Grab", "ESP32 not ready", NULL);
		return;
	}

	/* Step 1: Scan APs via AT+CWLAP */
	wifi_draw_message("PMKID Grab", "Scanning WiFi...", NULL);

	/* Ensure Station mode before scanning — same rationale as wifi_do_scan_at(). */
	(void)esp32_queue_reset_locked();
	memset(resp_buf, 0, sizeof(resp_buf));
	(void)spi_AT_send_recv("AT+CWMODE=1\r\n", resp_buf, sizeof(resp_buf), 2);

	memset(resp_buf, 0, sizeof(resp_buf));
	(void)spi_AT_send_recv("AT+CWLAP\r\n", resp_buf, sizeof(resp_buf), 12);

	aps = (wifi_at_ap_t *)malloc(WIFI_AT_CWLAP_MAX_APS * sizeof(wifi_at_ap_t));
	if (!aps) {
		wifi_show_message("PMKID Grab", "Out of memory", NULL);
		return;
	}
	memset(aps, 0, WIFI_AT_CWLAP_MAX_APS * sizeof(wifi_at_ap_t));

	ap_cnt = wifi_at_cwlap_parse(resp_buf, aps, WIFI_AT_CWLAP_MAX_APS);
	if (ap_cnt == 0) {
		wifi_show_message("PMKID Grab", "No APs found", "Try again?");
		free(aps);
		return;
	}

	/* Step 2: AP selection loop */
	pmkid_at_draw_ap(aps, sel_idx, ap_cnt);
	while (1) {
		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(200));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD) {
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				free(aps);
				return;
			}
			else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				break;  /* AP selected */
			}
			else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				sel_idx = (sel_idx > 0) ? sel_idx - 1 : ap_cnt - 1;
				pmkid_at_draw_ap(aps, sel_idx, ap_cnt);
			}
			else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				sel_idx = (sel_idx + 1 < ap_cnt) ? sel_idx + 1 : 0;
				pmkid_at_draw_ap(aps, sel_idx, ap_cnt);
			}
		}
	}

	/* Step 3: Build and send AT+M1PMKID=<bssid>,<channel> */
	char bssid_str[18];
	wifi_at_format_bssid(aps[sel_idx].bssid, bssid_str);

	char at_cmd[64];
	snprintf(at_cmd, sizeof(at_cmd), "AT+M1PMKID=%s,%d\r\n",
	         bssid_str, (int)aps[sel_idx].channel);

	/* Show progress screen while probe runs (up to 15 s) */
	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 10, "PMKID Grab");
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 6, 28, "Probing AP...");
	u8g2_DrawStr(&m1_u8g2, 6, 38, "Up to 15s");
	m1_u8g2_nextpage();

	memset(resp_buf, 0, sizeof(resp_buf));
	(void)spi_AT_send_recv(at_cmd, resp_buf, sizeof(resp_buf), 18);

	/* Step 4: Parse AT+M1PMKID response */
	uint8_t resp_bssid[6]  = {0};
	uint8_t pmkid_bytes[16] = {0};
	bool ok = wifi_at_pmkid_parse(resp_buf, resp_bssid, pmkid_bytes);

	if (ok) {
		/* STA MAC is not provided by AT+M1PMKID — use zeros.
		 * Hashcat WPA*01 format only requires PMKID and AP MAC for cracking. */
		static const uint8_t zero_mac[6] = {0};
		pmkid_save_to_sd(zero_mac, resp_bssid, pmkid_bytes);
		wifi_show_message("PMKID Grab", "PMKID saved!", "pmkid/captures.22000");
	} else {
		const char *err = strstr(resp_buf, "+M1PMKID:ERR:");
		if (err) {
			char errmsg[22];
			strncpy(errmsg, err + 13, 21);
			errmsg[21] = '\0';
			char *nl = strchr(errmsg, '\r');
			if (!nl) nl = strchr(errmsg, '\n');
			if (nl) *nl = '\0';
			wifi_show_message("PMKID Grab", "Failed:", errmsg);
		} else {
			wifi_show_message("PMKID Grab", "No PMKID received", "AP unsupported?");
		}
	}

	free(aps);
}

#define NETSCAN_MODE_SSH    0
#define NETSCAN_MODE_TELNET 1
#define NETSCAN_MODE_COMMON 2
#define NETSCAN_MODE_PING   3
#define NETSCAN_MODE_ARP    4
#define NETSCAN_RESULTS_MAX 32

typedef struct {
	uint8_t ip[4];
	uint16_t port;
	uint8_t mac[6];
	bool has_mac;
} wifi_netscan_result_t;

static void wifi_netscan_run(uint8_t mode, const char *title)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp;
	wifi_netscan_result_t results[NETSCAN_RESULTS_MAX];
	uint8_t result_count = 0;
	uint8_t view_idx = 0;
	uint8_t progress = 0;
	bool done = false;
	uint8_t base_ip[4] = {0};
	char ln[26];
	int spi_ret;

	ensure_esp32_ready();

	memset(results, 0, sizeof(results));
	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_NETSCAN_START;
	cmd.payload[0] = mode;
	cmd.payload[1] = (mode == NETSCAN_MODE_PING || mode == NETSCAN_MODE_ARP) ? 150 : 80;
	cmd.payload_len = 2;

	bool use_rpc = m1_esp32_active_transport() == ESP32_TRANSPORT_RPC;
	if (use_rpc)
	{
		uint8_t rpc_resp[16];
		uint16_t rlen = 0;
		m1_esp32_rpc_status_t st = m1_esp32_rpc_call(
			M1_ESP32_RPC_NETSCAN_START, cmd.payload, 2,
			rpc_resp, sizeof(rpc_resp), &rlen, 2u);
		if (st != M1_ESP32_RPC_OK)
		{
			snprintf(ln, sizeof(ln), "Start failed (%u)", (unsigned)st);
			wifi_show_message(title, ln, "Join WiFi or update FW");
			return;
		}
		if (rlen >= 4) memcpy(base_ip, rpc_resp, 4);
	}
	else
	{
		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			wifi_show_message(title, "Start failed", "Join WiFi or update FW");
			return;
		}
		if (resp.payload_len >= 4) memcpy(base_ip, resp.payload, 4);
	}

	while (1)
	{
		if (use_rpc)
		{
			uint16_t rlen = 0;
			spi_ret = m1_esp32_rpc_call(M1_ESP32_RPC_NETSCAN_NEXT, NULL, 0,
			                            resp.payload, sizeof(resp.payload), &rlen, 1u) ==
			          M1_ESP32_RPC_OK ? 0 : -1;
			resp.payload_len = rlen;
			resp.status = RESP_OK;
		}
		else
		{
			spi_ret = m1_esp32_simple_cmd(CMD_NETSCAN_NEXT, &resp, 1000);
		}
		if (spi_ret == 0 && resp.status == RESP_OK && resp.payload_len >= 1)
		{
			if (resp.payload[0] == 1 && resp.payload_len >= 9)
			{
				if (result_count < NETSCAN_RESULTS_MAX)
				{
					memcpy(results[result_count].ip, &resp.payload[1], 4);
					results[result_count].port = resp.payload[5] | ((uint16_t)resp.payload[6] << 8);
					if (resp.payload_len >= 16 && resp.payload[9])
					{
						results[result_count].has_mac = true;
						memcpy(results[result_count].mac, &resp.payload[10], 6);
					}
					result_count++;
				}
				progress = resp.payload[8];
			}
			else if (resp.payload[0] == 2 && resp.payload_len >= 3)
			{
				done = true;
				progress = resp.payload[2];
			}
			else if (resp.payload[0] == 0 && resp.payload_len >= 3)
			{
				progress = resp.payload[2];
			}
		}

		if (view_idx >= result_count && result_count > 0)
		{
			view_idx = result_count - 1;
		}

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10, title);
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		snprintf(ln, sizeof(ln), "%s F:%d H:%d", done ? "Done" : "Scan", result_count, progress);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START, ln);

		if (result_count == 0)
		{
			if (base_ip[0])
			{
				snprintf(ln, sizeof(ln), "%d.%d.%d.0/24",
					base_ip[0], base_ip[1], base_ip[2]);
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);
			}
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP,
				done ? ((mode == NETSCAN_MODE_SSH || mode == NETSCAN_MODE_TELNET ||
					mode == NETSCAN_MODE_COMMON) ? "No open ports" : "No hosts found") : "Waiting...");
		}
		else
		{
			if (mode == NETSCAN_MODE_ARP && results[view_idx].has_mac)
			{
				wifi_netscan_result_t *r = &results[view_idx];
				snprintf(ln, sizeof(ln), "%d.%d.%d.%d",
					r->ip[0], r->ip[1], r->ip[2], r->ip[3]);
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);
				snprintf(ln, sizeof(ln), "%02X:%02X:%02X:%02X:%02X:%02X",
					r->mac[0], r->mac[1], r->mac[2], r->mac[3], r->mac[4], r->mac[5]);
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, ln);
			}
			else
			{
				for (uint8_t i = 0; i < 3 && view_idx + i < result_count; i++)
				{
					wifi_netscan_result_t *r = &results[view_idx + i];
					if (mode == NETSCAN_MODE_PING || mode == NETSCAN_MODE_ARP)
					{
						snprintf(ln, sizeof(ln), "%d.%d.%d.%d",
							r->ip[0], r->ip[1], r->ip[2], r->ip[3]);
					}
					else
					{
						snprintf(ln, sizeof(ln), "%d.%d.%d.%d:%d",
							r->ip[0], r->ip[1], r->ip[2], r->ip[3], r->port);
					}
					u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + (i + 1) * SF_Y_STEP, ln);
				}
			}
		}

		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(400));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (use_rpc)
				{
					uint16_t rlen = 0;
					(void)m1_esp32_rpc_call(M1_ESP32_RPC_NETSCAN_STOP, NULL, 0,
					                        resp.payload, sizeof(resp.payload), &rlen, 1u);
				}
				else
				{
					m1_esp32_simple_cmd(CMD_NETSCAN_STOP, &resp, 1000);
				}
				xQueueReset(main_q_hdl);
				break;
			}
			else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (view_idx > 0) view_idx--;
			}
			else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (view_idx + 1 < result_count) view_idx++;
			}
		}
	}
}

void wifi_scan_ping(void)   { wifi_netscan_run(NETSCAN_MODE_PING, "PING SCAN"); }
void wifi_scan_arp(void)    { wifi_netscan_run(NETSCAN_MODE_ARP, "ARP SCAN"); }
void wifi_scan_ssh(void)    { wifi_netscan_run(NETSCAN_MODE_SSH, "SSH SCAN"); }
void wifi_scan_telnet(void) { wifi_netscan_run(NETSCAN_MODE_TELNET, "TELNET SCAN"); }
void wifi_scan_ports(void)  { wifi_netscan_run(NETSCAN_MODE_COMMON, "PORT SCAN"); }


/*============================================================================*/
/*  EAPOL sniffer with PMKID save to SD                                      */
/*============================================================================*/

static void pmkid_save_to_sd(const uint8_t *src, const uint8_t *bssid,
	const uint8_t *pmkid_bytes)
{
	/* Try to find SSID from cached AP scan results */
	char ssid_hex[65] = {0};
	bool found_ssid = false;

	if (ap_list && ap_count)
	{
		for (uint16_t i = 0; i < ap_count; i++)
		{
			if (memcmp(ap_list[i].bssid, bssid, 6) == 0 && ap_list[i].ssid[0])
			{
				uint8_t sl = (uint8_t)strnlen(ap_list[i].ssid, 32);
				for (uint8_t j = 0; j < sl; j++)
					sprintf(&ssid_hex[j * 2], "%02x", (uint8_t)ap_list[i].ssid[j]);
				found_ssid = true;
				break;
			}
		}
	}

	if (!found_ssid)
		strcpy(ssid_hex, "");

	/* Format: WPA*01*PMKID*MAC_AP*MAC_STA*ESSID_HEX */
	char line[200];
	snprintf(line, sizeof(line),
		"WPA*01*"
		"%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x*"
		"%02x%02x%02x%02x%02x%02x*"
		"%02x%02x%02x%02x%02x%02x*"
		"%s\n",
		pmkid_bytes[0], pmkid_bytes[1], pmkid_bytes[2], pmkid_bytes[3],
		pmkid_bytes[4], pmkid_bytes[5], pmkid_bytes[6], pmkid_bytes[7],
		pmkid_bytes[8], pmkid_bytes[9], pmkid_bytes[10], pmkid_bytes[11],
		pmkid_bytes[12], pmkid_bytes[13], pmkid_bytes[14], pmkid_bytes[15],
		bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5],
		src[0], src[1], src[2], src[3], src[4], src[5],
		ssid_hex);

	/* Create /pmkid directory if needed, append to captures file */
	f_mkdir("pmkid");
	FIL fil;
	if (f_open(&fil, "pmkid/captures.22000", FA_WRITE | FA_OPEN_APPEND) == FR_OK)
	{
		UINT bw;
		FRESULT wr = f_write(&fil, line, strlen(line), &bw);
		if (wr != FR_OK || bw != strlen(line))
			M1_LOG_W("WIFI", "PMKID write failed (err=%d)\r\n", wr);
		f_close(&fil);
	}
}


void wifi_sniff_eapol(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp, last_resp;
	int spi_ret;
	uint16_t pkt_count = 0;
	uint16_t pmkid_count = 0;
	bool paused = false;
	bool has_pkt = false;
	char ln[26];

	ensure_esp32_ready();

	wifi_draw_message("EAPOL Sniffer", "Starting...", NULL);

	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_PKTMON_START;
	cmd.payload_len = 3;
	cmd.payload[0] = SNIFF_EAPOL;
	cmd.payload[1] = 0;
	cmd.payload[2] = 5;

	spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
	if (spi_ret != 0 || resp.status != RESP_OK)
	{
		m1_u8g2_firstpage();
		u8g2_DrawStr(&m1_u8g2, 6, 15, "EAPOL");
		u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
		m1_u8g2_nextpage();
		wifi_wait_dismiss();
		return;
	}

	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 10, "EAPOL");
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 35, "Listening for handshakes..");
	m1_u8g2_nextpage();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(SNIFF_POLL_MS));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_esp32_simple_cmd(CMD_PKTMON_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
			if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				paused = !paused;
				if (has_pkt)
					sniffer_draw_packet(&last_resp, "EAPOL", pkt_count, paused);
			}
		}

		if (paused) continue;

		spi_ret = m1_esp32_simple_cmd(CMD_PKTMON_NEXT, &resp, WIFI_NEXT_TIMEOUT_MS);
		if (spi_ret != 0 || resp.status != RESP_OK || resp.payload_len == 0)
			continue;

		pkt_count++;
		memcpy(&last_resp, &resp, sizeof(m1_resp_t));
		has_pkt = true;

		/* Check for PMKID and auto-save */
		uint8_t dlen = resp.payload[3];
		const uint8_t *d = &resp.payload[4];
		if (dlen >= 37 && d[20] == 1) /* has_pmkid flag */
		{
			pmkid_count++;
			pmkid_save_to_sd(d, &d[12], &d[21]);
		}

		/* Draw with PMKID counter in title */
		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10,
			paused ? "[PAUSED]" : "EAPOL");
		sprintf(ln, "#%d", pkt_count);
		u8g2_DrawStr(&m1_u8g2, 128 - strlen(ln) * M1_GUI_FONT_WIDTH,
			10, ln);
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		uint8_t y = SF_Y_START;

		if (dlen >= 21) {
			sprintf(ln, "S>%02X:%02X:%02X:%02X:%02X:%02X",
				d[0], d[1], d[2], d[3], d[4], d[5]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			sprintf(ln, "AP:%02X:%02X:%02X:%02X:%02X:%02X",
				d[12], d[13], d[14], d[15], d[16], d[17]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			uint16_t ki = d[18] | (d[19] << 8);
			sprintf(ln, "Key:%04X CH:%d", ki, resp.payload[2]);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			if (d[20])
				sprintf(ln, "PMKID:YES! Saved:%d", pmkid_count);
			else
				sprintf(ln, "PMKID:no  Total:%d", pmkid_count);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln);
		}

		m1_u8g2_nextpage();
	}
}


/*============================================================================*/
/*  Deauth Attack UI                                                         */
/*============================================================================*/

static void wifi_deauth_run(uint8_t *bssid, uint8_t channel, const char *ssid)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp;
	int spi_ret;
	char ln[26];
	uint32_t start_tick;
	bool use_at = wifi_use_at_transport();

	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		/* brain CD3 M1_RPC path */
		m1_esp32_rpc_deauth_req_t req;
		memcpy(req.bssid, bssid, 6u);
		req.channel     = channel;
		memset(req.station, 0xFF, 6u);  /* broadcast */
		req.count       = 0u;           /* continuous */
		req.interval_ms = 0u;           /* fastest */
		if (m1_esp32_rpc_deauth_start(&req) != M1_ESP32_RPC_OK)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Deauth");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}
	else if (use_at)
	{
		/* AT path — dag T-800: AT+M1DEAUTH=<bssid>,<channel> */
		char at_cmd[48];
		char at_resp[64];
		snprintf(at_cmd, sizeof(at_cmd),
			"AT+M1DEAUTH=%02X:%02X:%02X:%02X:%02X:%02X,%d\r\n",
			bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5],
			channel);
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Deauth");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}
	else
	{
		/* Binary SPI path — SiN360 */
		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_DEAUTH_START;
		cmd.payload_len = 7;
		memcpy(cmd.payload, bssid, 6);
		cmd.payload[6] = channel;

		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Deauth");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}

	start_tick = HAL_GetTick();

	/* Deauth running loop */
	while (1)
	{
		uint32_t elapsed = (HAL_GetTick() - start_tick) / 1000;

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10,
			"DEAUTH ACTIVE");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		uint8_t y = SF_Y_START;

		/* Target SSID */
		if (ssid && ssid[0])
		{
			strncpy(ln, ssid, 24);
			ln[24] = '\0';
		}
		else
			strcpy(ln, "*hidden*");
		u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

		/* Target BSSID */
		sprintf(ln, "%02X:%02X:%02X:%02X:%02X:%02X",
			bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
		u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

		sprintf(ln, "Channel: %d", channel);
		u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

		sprintf(ln, "Time: %lus", elapsed);
		u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
					(void)m1_esp32_rpc_deauth_stop();
				else if (use_at)
				{
					char at_stop_resp[32];
					(void)spi_AT_send_recv("AT+M1DEAUTHSTOP\r\n",
						at_stop_resp, sizeof(at_stop_resp), 3);
				}
				else
					m1_esp32_simple_cmd(CMD_DEAUTH_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
		}
	}
}

/* wifi_mac_is_nonzero() is provided by wifi_ap_record.h */

/* wifi_deauth_add_target() and wifi_build_selected_deauth_cmd() are provided
 * by wifi_deauth_cmd.h (extracted pure-logic module). */

static void wifi_deauth_selected_run(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp;
	uint8_t target_count;
	uint8_t ap_targets;
	uint8_t sta_targets;
	uint16_t selected_total;
	int spi_ret;
	char ln[26];
	uint32_t start_tick;
	bool use_at = wifi_use_at_transport();

	target_count = wifi_build_selected_deauth_cmd(&cmd, ap_list, ap_count,
		sta_list_data, sta_total, &ap_targets, &sta_targets, &selected_total);
	if (target_count == 0)
	{
		wifi_show_message("Deauth", "No usable targets", "Need BSSID/channel");
		return;
	}

	if (use_at)
	{
		/* AT path only supports deauthing a single AP BSSID.
		 * If the user selected only STA targets (no AP targets), the AT
		 * command cannot be used — show a clear error instead of failing
		 * silently with a generic "Start failed" message. */
		if (ap_targets == 0)
		{
			wifi_show_message("Deauth", "AT: select an AP", "STA-only not supported");
			return;
		}

		/* AT path — send AT+M1DEAUTH for first selected AP target.
		 * Multi-target rotation is not supported via AT; the command
		 * deauths a single AP continuously until AT+M1DEAUTHSTOP. */
		char at_cmd[48];
		char at_resp[64];
		bool found = false;
		for (uint16_t i = 0; i < ap_count && !found; i++)
		{
			if (ap_list[i].selected)
			{
				snprintf(at_cmd, sizeof(at_cmd),
					"AT+M1DEAUTH=%02X:%02X:%02X:%02X:%02X:%02X,%d\r\n",
					ap_list[i].bssid[0], ap_list[i].bssid[1],
					ap_list[i].bssid[2], ap_list[i].bssid[3],
					ap_list[i].bssid[4], ap_list[i].bssid[5],
					ap_list[i].channel);
				(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
				found = true;
			}
		}
		if (!found || strstr(at_resp, "OK") == NULL)
		{
			wifi_show_message("Deauth", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}
	else
	{
		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			wifi_show_message("Deauth", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}

	start_tick = HAL_GetTick();

	while (1)
	{
		uint32_t elapsed = (HAL_GetTick() - start_tick) / 1000;

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10,
			"DEAUTH SELECTED");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		snprintf(ln, sizeof(ln), "Targets:%d/%d", target_count, selected_total);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START, ln);
		snprintf(ln, sizeof(ln), "AP:%d  STA:%d", ap_targets, sta_targets);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);
		if (selected_total > target_count)
		{
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, "Limit: 4 per run");
		}
		else
		{
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, "Rotating targets");
		}
		snprintf(ln, sizeof(ln), "Time: %lus", elapsed);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 3 * SF_Y_STEP, ln);
		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (use_at)
				{
					char at_stop_resp[32];
					(void)spi_AT_send_recv("AT+M1DEAUTHSTOP\r\n",
						at_stop_resp, sizeof(at_stop_resp), 3);
				}
				else
					m1_esp32_simple_cmd(CMD_DEAUTH_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
		}
	}
}

/* Standalone deauth: scan first if no cached results, then select target */
void wifi_attack_deauth(void)
{
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint16_t list_count;

	ensure_esp32_ready();

	if (wifi_selected_ap_count(ap_list, ap_count) > 0 || wifi_selected_sta_count(sta_list_data, sta_total) > 0)
	{
		wifi_deauth_selected_run();
		return;
	}

	/* If no cached AP results, do a fresh scan */
	if (!ap_list || ap_count == 0)
	{
		wifi_draw_message("Deauth Attack", "Scanning...", NULL);

		list_count = wifi_do_scan();
	}
	else
		list_count = ap_count;

	if (!list_count)
	{
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		m1_u8g2_firstpage();
		u8g2_DrawStr(&m1_u8g2, 6, 15, "Deauth Attack");
		u8g2_DrawXBMP(&m1_u8g2, M1_LCD_DISPLAY_WIDTH / 2 - 32 / 2,
			M1_LCD_DISPLAY_HEIGHT / 2 - 2, 32, 32, wifi_error_32x32);
		u8g2_DrawStr(&m1_u8g2, 6, 30, "No targets found");
		m1_u8g2_nextpage();
		wifi_wait_dismiss();
		return;
	}

	/* Show AP list for target selection — label OK as "Deauth" */
	s_ap_ok_label = "Deauth";
	ap_view_idx = 0;
	wifi_ap_list_draw();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &this_button_status, 0);
			if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				s_ap_ok_label = NULL;
				xQueueReset(main_q_hdl);
				break;
			}
			else if (this_button_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
				wifi_ap_list_print(true);
			else if (this_button_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
				wifi_ap_list_print(false);
			else if (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (ap_list && ap_view_idx < ap_count)
				{
					wifi_deauth_run(ap_list[ap_view_idx].bssid,
						ap_list[ap_view_idx].channel,
						ap_list[ap_view_idx].ssid);
					wifi_ap_list_draw();
				}
			}
		}
	}
}


/*============================================================================*/
/*  Beacon Spam — shared batch-load + run helpers                            */
/*============================================================================*/

static void beacon_load_diag_set(beacon_load_diag_t *diag, const char *stage,
	int spi_ret, uint8_t status, uint8_t batch)
{
	if (diag == NULL)
	{
		return;
	}

	diag->stage = stage;
	diag->spi_ret = spi_ret;
	diag->status = status;
	diag->batch = batch;
}

static uint8_t beacon_resp_status(int spi_ret, const m1_resp_t *resp)
{
	return (spi_ret == 0) ? resp->status : 0xFF;
}

static void beacon_load_failed_screen(const char *title, const beacon_load_diag_t *diag)
{
	char ln[26];

	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 6, 12, title);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 6, 25, "Load failed!");
	snprintf(ln, sizeof(ln), "Stage:%s", (diag && diag->stage) ? diag->stage : "?");
	u8g2_DrawStr(&m1_u8g2, 6, 36, ln);
	snprintf(ln, sizeof(ln), "SPI:%d ST:%u", diag ? diag->spi_ret : -9,
		diag ? diag->status : 0);
	u8g2_DrawStr(&m1_u8g2, 6, 47, ln);
	if (diag && diag->spi_ret == 0 && diag->status == RESP_ERR)
	{
		u8g2_DrawStr(&m1_u8g2, 6, 58, "Flash ESP32 FW");
	}
	else
	{
		u8g2_DrawStr(&m1_u8g2, 6, 58, "Check ESP32/SPI");
	}
	m1_u8g2_nextpage();
}

static uint8_t beacon_batch_load(const char **ssids, uint8_t count, beacon_load_diag_t *diag)
{
	m1_cmd_t cmd;
	m1_resp_t resp;
	int spi_ret;
	uint8_t batch = 0;

	beacon_load_diag_set(diag, "OK", 0, RESP_OK, 0);

	spi_ret = m1_esp32_simple_cmd(CMD_SSID_CLEAR, &resp, 1000);
	if (spi_ret != 0 || resp.status != RESP_OK)
	{
		beacon_load_diag_set(diag, "CLEAR", spi_ret, beacon_resp_status(spi_ret, &resp), 0);
		return 0;
	}

	uint8_t pos = 0;
	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_SSID_ADD;

	for (uint8_t i = 0; i < count; i++)
	{
		uint8_t sl = (uint8_t)strnlen(ssids[i], 32);
		if (pos + sl + 1 > 61)
		{
			cmd.payload_len = pos;
			spi_ret = m1_esp32_send_cmd(&cmd, &resp, 1000);
			if (spi_ret != 0 || resp.status != RESP_OK)
			{
				beacon_load_diag_set(diag, "ADD", spi_ret, beacon_resp_status(spi_ret, &resp), batch);
				return 0;
			}
			batch++;
			pos = 0;
			memset(cmd.payload, 0, 61);
		}
		memcpy(&cmd.payload[pos], ssids[i], sl);
		pos += sl;
		cmd.payload[pos++] = '\0';
	}
	if (pos > 0)
	{
		cmd.payload_len = pos;
		spi_ret = m1_esp32_send_cmd(&cmd, &resp, 1000);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			beacon_load_diag_set(diag, "ADD", spi_ret, beacon_resp_status(spi_ret, &resp), batch);
			return 0;
		}
	}

	spi_ret = m1_esp32_simple_cmd(CMD_SSID_COUNT, &resp, 500);
	if (spi_ret != 0 || resp.status != RESP_OK || resp.payload_len < 1)
	{
		beacon_load_diag_set(diag, "COUNT", spi_ret, beacon_resp_status(spi_ret, &resp), batch);
		return 0;
	}

	return resp.payload[0];
}

static void beacon_set_flags(uint8_t flags)
{
	m1_cmd_t cmd;
	m1_resp_t resp;

	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_BEACON_SET_FLAGS;
	cmd.payload[0] = flags;
	cmd.payload_len = 1;
	m1_esp32_send_cmd(&cmd, &resp, 1000);
}

static void beacon_run_loop(const char *title, const char **ssids, uint8_t ssid_count,
	uint8_t total_loaded, bool auto_scroll, bool use_at)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_resp_t resp;
	char ln[26];
	uint32_t start_tick = HAL_GetTick();
	uint32_t last_scroll_tick = start_tick;
	uint8_t display_offset = 0;

	while (1)
	{
		uint32_t now = HAL_GetTick();
		uint32_t elapsed = (now - start_tick) / 1000;

		if (auto_scroll && ssid_count > 3 && (now - last_scroll_tick) >= 1500)
		{
			display_offset++;
			if (display_offset >= ssid_count)
			{
				display_offset = 0;
			}
			last_scroll_tick = now;
		}

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10, title);
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		uint8_t y = SF_Y_START;

		snprintf(ln, sizeof(ln), "SSIDs:%d  Time:%lus", total_loaded, elapsed);
		u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

		for (int i = 0; i < 3 && (display_offset + i) < ssid_count; i++)
		{
			strncpy(ln, ssids[display_offset + i], 24);
			ln[24] = '\0';
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
		}

		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (use_at)
				{
					char at_stop_resp[32];
					(void)spi_AT_send_recv("AT+M1BEACON=0,0,\"\",\"\"\r\n",
						at_stop_resp, sizeof(at_stop_resp), 3);
				}
				else
					m1_esp32_simple_cmd(CMD_BEACON_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
			else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (display_offset >= 3) display_offset -= 3;
				else display_offset = 0;
				last_scroll_tick = HAL_GetTick();
			}
			else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (display_offset + 3 < ssid_count) display_offset += 3;
				else display_offset = 0;
				last_scroll_tick = HAL_GetTick();
			}
		}
	}
}

/*============================================================================*/
/*  Beacon Spam (SD-backed SSID lists)                                       */
/*============================================================================*/

#define BEACON_LIST_MAX_SSIDS 32
#define BEACON_LIST_LINE_MAX  96
#define BEACON_RANDOM_PICK_N  16

typedef enum {
	BEACON_LIST_ALL = 0,
	BEACON_LIST_SHUFFLE,
	BEACON_LIST_RANDOM
} beacon_list_mode_t;

static char beacon_file_ssids[BEACON_LIST_MAX_SSIDS][33];
static const char *beacon_file_ptrs[BEACON_LIST_MAX_SSIDS];

/* wifi_ascii_lower() → wifi_ascii_lower() in wifi_file_utils.h
 * wifi_ext_is_ssid_list() → wifi_ext_is_ssid_list() in wifi_file_utils.h */

static void beacon_message(const char *title, const char *line1, const char *line2)
{
	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 6, 12, title);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	if (line1) u8g2_DrawStr(&m1_u8g2, 6, 30, line1);
	if (line2) u8g2_DrawStr(&m1_u8g2, 6, 42, line2);
	m1_u8g2_nextpage();
	wifi_wait_dismiss();
}

static char *beacon_trim_line(char *line)
{
	char *p = line;
	while (*p == ' ' || *p == '\t') p++;

	int len = strlen(p);
	while (len > 0)
	{
		char c = p[len - 1];
		if (c != '\r' && c != '\n' && c != ' ' && c != '\t')
		{
			break;
		}
		p[--len] = '\0';
	}

	return p;
}

static bool beacon_ssid_exists(uint8_t count, const char *ssid)
{
	for (uint8_t i = 0; i < count; i++)
	{
		if (strcmp(beacon_file_ssids[i], ssid) == 0)
		{
			return true;
		}
	}
	return false;
}

static bool beacon_make_fullpath(const S_M1_file_info *f_info, char *path, size_t path_len)
{
	int dlen;

	if (!f_info || !f_info->file_is_selected || !path || path_len == 0)
	{
		return false;
	}

	dlen = strlen(f_info->dir_name);
	if (dlen > 0 && f_info->dir_name[dlen - 1] == '/')
	{
		snprintf(path, path_len, "%s%s", f_info->dir_name, f_info->file_name);
	}
	else
	{
		snprintf(path, path_len, "%s/%s", f_info->dir_name, f_info->file_name);
	}

	return true;
}

static uint8_t beacon_load_list_file(const S_M1_file_info *f_info)
{
	FIL fil;
	char path[128];
	char line[BEACON_LIST_LINE_MAX];
	uint8_t count = 0;

	if (!beacon_make_fullpath(f_info, path, sizeof(path)))
	{
		return 0;
	}

	if (f_open(&fil, path, FA_READ) != FR_OK)
	{
		return 0;
	}

	memset(beacon_file_ssids, 0, sizeof(beacon_file_ssids));
	memset(beacon_file_ptrs, 0, sizeof(beacon_file_ptrs));

	while (count < BEACON_LIST_MAX_SSIDS && f_gets(line, sizeof(line), &fil) != NULL)
	{
		char *ssid = beacon_trim_line(line);
		uint8_t len;

		if (ssid[0] == '\0' || ssid[0] == '#' || ssid[0] == ';')
		{
			continue;
		}

		len = (uint8_t)strnlen(ssid, 32);
		if (len == 0)
		{
			continue;
		}

		ssid[len] = '\0';
		if (beacon_ssid_exists(count, ssid))
		{
			continue;
		}

		strncpy(beacon_file_ssids[count], ssid, 32);
		beacon_file_ssids[count][32] = '\0';
		beacon_file_ptrs[count] = beacon_file_ssids[count];
		count++;
	}

	f_close(&fil);
	return count;
}

static uint32_t beacon_list_random_next(uint32_t *seed)
{
	*seed ^= *seed << 13;
	*seed ^= *seed >> 17;
	*seed ^= *seed << 5;
	return *seed;
}

static void beacon_list_shuffle_ptrs(const char **ptrs, uint8_t count)
{
	uint32_t seed = HAL_GetTick() ^ 0xA53C19EF;

	for (int i = count - 1; i > 0; i--)
	{
		int j = beacon_list_random_next(&seed) % (i + 1);
		const char *tmp = ptrs[i];
		ptrs[i] = ptrs[j];
		ptrs[j] = tmp;
	}
}

static bool beacon_select_mode(beacon_list_mode_t *mode)
{
	static const char *items[] = {"All in Order", "Shuffle All", "Random 16"};
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t selected = 0;
	const uint8_t n = 3;

	while (1)
	{
		const uint8_t item_h   = m1_menu_item_h();
		const uint8_t text_ofs = item_h - 1;
		const uint8_t max_vis  = m1_menu_max_visible();

		m1_u8g2_firstpage();
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		m1_draw_text(&m1_u8g2, 2, 9, 120, "BEACON SPAM", TEXT_ALIGN_CENTER);
		u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, m1_menu_font());
		for (uint8_t i = 0; i < max_vis && i < n; i++)
		{
			uint8_t y = M1_MENU_AREA_TOP + i * item_h;
			if (i == selected)
			{
				u8g2_DrawRBox(&m1_u8g2, 1, y, M1_MENU_TEXT_W, item_h, 2);
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
			}
			u8g2_DrawStr(&m1_u8g2, 4, y + text_ofs, items[i]);
			if (i == selected)
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		}
		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				xQueueReset(main_q_hdl);
				return false;
			}
			else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				selected = (selected == 0) ? 2 : selected - 1;
			}
			else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				selected++;
				if (selected >= 3) selected = 0;
			}
			else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				*mode = (beacon_list_mode_t)selected;
				xQueueReset(main_q_hdl);
				return true;
			}
		}
	}
}

void wifi_attack_beacon(void)
{
	m1_resp_t resp;
	m1_cmd_t cmd;
	beacon_load_diag_t load_diag;
	beacon_list_mode_t mode;
	S_M1_file_info *f_info;
	uint8_t list_count;
	uint8_t tx_count;
	bool shuffle_beacons;
	bool use_at = wifi_use_at_transport();

	ensure_esp32_ready();

	if (!beacon_select_mode(&mode))
	{
		return;
	}

	f_info = storage_browse(NULL);
	if (!f_info || !f_info->file_is_selected)
	{
		return;
	}

	if (!wifi_ext_is_ssid_list(f_info->file_name))
	{
		beacon_message("Beacon Spam", "Use .txt/.lst", "1 SSID per line");
		return;
	}

	list_count = beacon_load_list_file(f_info);
	if (list_count == 0)
	{
		beacon_message("Beacon Spam", "No SSIDs loaded", "Check list file");
		return;
	}

	tx_count = list_count;
	shuffle_beacons = false;

	if (mode == BEACON_LIST_SHUFFLE)
	{
		shuffle_beacons = true;
	}
	else if (mode == BEACON_LIST_RANDOM)
	{
		beacon_list_shuffle_ptrs(beacon_file_ptrs, list_count);
		tx_count = (list_count > BEACON_RANDOM_PICK_N) ? BEACON_RANDOM_PICK_N : list_count;
		shuffle_beacons = true;
	}

	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		/* brain CD3 M1_RPC path: beacon_file_ssids already holds the SSID data
		 * that beacon_file_ptrs points into, so pass it directly. */
		uint8_t rpc_count = list_count < BEACON_LIST_MAX_SSIDS
		                    ? list_count : BEACON_LIST_MAX_SSIDS;
		if (m1_esp32_rpc_beacon_start((const char (*)[33])beacon_file_ssids,
		                              rpc_count) != M1_ESP32_RPC_OK)
		{
			beacon_message("Beacon Spam", "Start failed!", NULL);
			return;
		}
		beacon_run_loop("BEACON SPAM", beacon_file_ptrs, rpc_count, rpc_count, false, true);
		(void)m1_esp32_rpc_beacon_stop();
	}
	else if (use_at)
	{
		/* AT path — dag T-800: AT+M1BEACON=1,<ch>,"<ssid>","<bssid>"
		 * AT command supports only a single SSID; use the first from the list. */
		char at_cmd[96];
		char at_resp[64];
		snprintf(at_cmd, sizeof(at_cmd),
			"AT+M1BEACON=1,6,\"%.32s\",\"FF:FF:FF:FF:FF:FF\"\r\n",
			beacon_file_ptrs[0]);
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			beacon_message("Beacon Spam", "Start failed!", NULL);
			return;
		}
		beacon_run_loop("BEACON SPAM", beacon_file_ptrs, 1, 1, false, true);
	}
	else
	{
		uint8_t total = beacon_batch_load(beacon_file_ptrs, tx_count, &load_diag);
		if (total == 0)
		{
			beacon_load_failed_screen("Beacon Spam", &load_diag);
			wifi_wait_dismiss();
			return;
		}

		beacon_set_flags(shuffle_beacons ? 0x01 : 0x00);

		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_BEACON_START;
		cmd.payload_len = 0;
		int spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			beacon_message("Beacon Spam", "Start failed!", NULL);
			return;
		}

		beacon_run_loop("BEACON SPAM", beacon_file_ptrs, tx_count, total, false, false);
	}
}

/*============================================================================*/
/*  WiFi General / Config                                                     */
/*============================================================================*/

#define WIFI_AP_CACHE_DIR  "wifi"
#define WIFI_AP_CACHE_FILE "wifi/aps.tsv"
#define WIFI_AP_CACHE_LINE_MAX 128
#define EP_HTML_MAX_BYTES 32768
#define EP_HTML_CHUNK_BYTES M1_MAX_PAYLOAD

static char wifi_portal_ssid[33] = "Free WiFi";

/* wifi_ext_is_ap_cache() and wifi_ext_is_html() are provided by
 * wifi_file_utils.h (extracted pure-logic module). */

/* wifi_sanitize_field() and wifi_csv_quote_field() are provided by
 * wifi_ap_record.h (extracted pure-logic module). */

#define WIFI_WARDRIVE_AP_FILE      "wifi/wardrive_aps.csv"
#define WIFI_WARDRIVE_STA_FILE     "wifi/wardrive_stations.csv"

static bool wifi_append_header_if_new(FIL *fil, const char *path, const char *header)
{
	FILINFO info;
	UINT bw;
	bool new_file = (f_stat(path, &info) != FR_OK || info.fsize == 0);

	if (f_open(fil, path, FA_WRITE | FA_OPEN_APPEND) != FR_OK)
	{
		return false;
	}

	if (new_file && header)
	{
		size_t hlen = strlen(header);
		if (f_write(fil, header, hlen, &bw) != FR_OK || bw != hlen)
		{
			f_close(fil);
			return false;
		}
	}

	return true;
}

void wifi_wardrive(void)
{
	FIL fil;
	UINT bw;
	char line[160];
	char ssid[70];

	ensure_esp32_ready();
	wifi_draw_message("Wardrive", "Scanning APs...", NULL);
	if (wifi_do_scan() == 0)
	{
		wifi_show_message("Wardrive", "No APs found", NULL);
		return;
	}

	f_mkdir(WIFI_AP_CACHE_DIR);
	if (!wifi_append_header_if_new(&fil, WIFI_WARDRIVE_AP_FILE,
		"ssid,bssid,channel,rssi,auth\r\n"))
	{
		wifi_show_message("Wardrive", "File open failed", NULL);
		return;
	}

	for (uint16_t i = 0; i < ap_count; i++)
	{
		wifi_csv_quote_field(ssid, ap_list[i].ssid[0] ? ap_list[i].ssid : "*hidden*", sizeof(ssid));
		int len = snprintf(line, sizeof(line), "%s,%s,%u,%d,%u\r\n",
			ssid, ap_list[i].bssid_str, ap_list[i].channel,
			ap_list[i].rssi, ap_list[i].auth_mode);
		if (len > 0)
		{
			if (f_write(&fil, line, len, &bw) != FR_OK || bw != (UINT)len)
				break;
		}
	}
	f_close(&fil);

	snprintf(line, sizeof(line), "Saved %d APs", ap_count);
	wifi_show_message("Wardrive", line, WIFI_WARDRIVE_AP_FILE);
}

void wifi_station_wardrive(void)
{
	FIL fil;
	UINT bw;
	char line[180];
	char ssid[70];

	ensure_esp32_ready();
	if (sta_do_scan() == 0)
	{
		wifi_show_message("Station Wardrive", "No stations found", NULL);
		return;
	}

	f_mkdir(WIFI_AP_CACHE_DIR);
	if (!wifi_append_header_if_new(&fil, WIFI_WARDRIVE_STA_FILE,
		"mac,bssid,channel,rssi,ssid\r\n"))
	{
		wifi_show_message("Station Wardrive", "File open failed", NULL);
		return;
	}

	for (uint16_t i = 0; i < sta_total; i++)
	{
		wifi_csv_quote_field(ssid, sta_list_data[i].ssid[0] ? sta_list_data[i].ssid : "", sizeof(ssid));
		int len = snprintf(line, sizeof(line),
			"%s,%02X:%02X:%02X:%02X:%02X:%02X,%u,%d,%s\r\n",
			sta_list_data[i].mac_str,
			sta_list_data[i].bssid[0], sta_list_data[i].bssid[1],
			sta_list_data[i].bssid[2], sta_list_data[i].bssid[3],
			sta_list_data[i].bssid[4], sta_list_data[i].bssid[5],
			sta_list_data[i].channel, sta_list_data[i].rssi, ssid);
		if (len > 0)
		{
			if (f_write(&fil, line, len, &bw) != FR_OK || bw != (UINT)len)
				break;
		}
	}
	f_close(&fil);

	snprintf(line, sizeof(line), "Saved %d STAs", sta_total);
	wifi_show_message("Station Wardrive", line, WIFI_WARDRIVE_STA_FILE);
}

/* wifi_bssid_parse() is provided by wifi_ap_record.h (extracted pure-logic
 * module); formerly this was the local static wifi_bssid_parse(). */

/* wifi_selected_ap_count() and wifi_selected_sta_count() are provided by
 * wifi_selection.h (extracted pure-logic module). */

static void wifi_draw_ap_select(void)
{
	char ln[26];
	uint8_t y;

	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 10, "SELECT AP");
	snprintf(ln, sizeof(ln), "%s%d/%d", ap_list[ap_view_idx].selected ? "*" : "",
		ap_view_idx + 1, ap_count);
	u8g2_DrawStr(&m1_u8g2, 128 - strlen(ln) * M1_GUI_FONT_WIDTH,
		10, ln);
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	y = SF_Y_START;

	if (ap_list[ap_view_idx].ssid[0] == '\0') strcpy(ln, "*hidden*");
	else
	{
		strncpy(ln, ap_list[ap_view_idx].ssid, 24);
		ln[24] = '\0';
	}
	u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
	u8g2_DrawStr(&m1_u8g2, 2, y, ap_list[ap_view_idx].bssid_str); y += SF_Y_STEP;
	snprintf(ln, sizeof(ln), "CH:%d RSSI:%ddBm",
		ap_list[ap_view_idx].channel, ap_list[ap_view_idx].rssi);
	u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
	snprintf(ln, sizeof(ln), "Selected:%d", wifi_selected_ap_count(ap_list, ap_count));
	u8g2_DrawStr(&m1_u8g2, 2, y, ln);
	m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Select", NULL, NULL);
	m1_u8g2_nextpage();
}

static void wifi_draw_sta_select(void)
{
	char ln[26];
	uint8_t y;
	uint8_t *b;

	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 10, "SELECT STA");
	snprintf(ln, sizeof(ln), "%s%d/%d", sta_list_data[sta_view_idx].selected ? "*" : "",
		sta_view_idx + 1, sta_total);
	u8g2_DrawStr(&m1_u8g2, 128 - strlen(ln) * M1_GUI_FONT_WIDTH,
		10, ln);
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	y = SF_Y_START;
	u8g2_DrawStr(&m1_u8g2, 2, y, sta_list_data[sta_view_idx].mac_str); y += SF_Y_STEP;
	if (sta_list_data[sta_view_idx].ssid[0])
	{
		strncpy(ln, sta_list_data[sta_view_idx].ssid, 24);
		ln[24] = '\0';
	}
	else strcpy(ln, "*no probe*");
	u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
	b = sta_list_data[sta_view_idx].bssid;
	snprintf(ln, sizeof(ln), "AP:%02X:%02X:%02X:%02X:%02X:%02X",
		b[0], b[1], b[2], b[3], b[4], b[5]);
	u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
	snprintf(ln, sizeof(ln), "Selected:%d", wifi_selected_sta_count(sta_list_data, sta_total));
	u8g2_DrawStr(&m1_u8g2, 2, y, ln);
	m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Select", NULL, NULL);
	m1_u8g2_nextpage();
}

void wifi_general_select_aps(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	if (!ap_list || ap_count == 0)
	{
		wifi_show_message("Select APs", "No AP cache", "Scan or Load APs");
		return;
	}

	if (ap_view_idx >= ap_count) ap_view_idx = 0;
	wifi_draw_ap_select();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				xQueueReset(main_q_hdl);
				break;
			}
			else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				ap_view_idx = (ap_view_idx == 0) ? ap_count - 1 : ap_view_idx - 1;
				wifi_draw_ap_select();
			}
			else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				ap_view_idx++;
				if (ap_view_idx >= ap_count) ap_view_idx = 0;
				wifi_draw_ap_select();
			}
			else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				ap_list[ap_view_idx].selected = !ap_list[ap_view_idx].selected;
				wifi_draw_ap_select();
			}
		}
	}
}

void wifi_general_select_stations(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	if (!sta_list_data || sta_total == 0)
	{
		wifi_show_message("Select Stations", "No station cache", "Scan Stations first");
		return;
	}

	if (sta_view_idx >= sta_total) sta_view_idx = 0;
	wifi_draw_sta_select();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				xQueueReset(main_q_hdl);
				break;
			}
			else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				sta_view_idx = (sta_view_idx == 0) ? sta_total - 1 : sta_view_idx - 1;
				wifi_draw_sta_select();
			}
			else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				sta_view_idx++;
				if (sta_view_idx >= sta_total) sta_view_idx = 0;
				wifi_draw_sta_select();
			}
			else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				sta_list_data[sta_view_idx].selected = !sta_list_data[sta_view_idx].selected;
				wifi_draw_sta_select();
			}
		}
	}
}

static void wifi_draw_ap_info(void)
{
	char ln[26];
	uint8_t y;

	m1_u8g2_firstpage();
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 10, "AP INFO");
	snprintf(ln, sizeof(ln), "%d/%d", ap_view_idx + 1, ap_count);
	u8g2_DrawStr(&m1_u8g2, 128 - strlen(ln) * M1_GUI_FONT_WIDTH,
		10, ln);
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	y = SF_Y_START;

	if (ap_list[ap_view_idx].ssid[0] == '\0')
	{
		strcpy(ln, "*hidden*");
	}
	else
	{
		strncpy(ln, ap_list[ap_view_idx].ssid, 24);
		ln[24] = '\0';
	}
	u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

	u8g2_DrawStr(&m1_u8g2, 2, y, ap_list[ap_view_idx].bssid_str); y += SF_Y_STEP;
	snprintf(ln, sizeof(ln), "CH:%d RSSI:%ddBm",
		ap_list[ap_view_idx].channel, ap_list[ap_view_idx].rssi);
	u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
	snprintf(ln, sizeof(ln), "Auth:%d", ap_list[ap_view_idx].auth_mode);
	u8g2_DrawStr(&m1_u8g2, 2, y, ln);
	m1_u8g2_nextpage();
}

void wifi_general_view_ap_info(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	if (!ap_list || ap_count == 0)
	{
		wifi_show_message("View AP Info", "No AP cache", "Scan or Load APs");
		return;
	}

	if (ap_view_idx >= ap_count) ap_view_idx = 0;
	wifi_draw_ap_info();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				xQueueReset(main_q_hdl);
				break;
			}
			else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				ap_view_idx = (ap_view_idx == 0) ? ap_count - 1 : ap_view_idx - 1;
				wifi_draw_ap_info();
			}
			else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				ap_view_idx++;
				if (ap_view_idx >= ap_count) ap_view_idx = 0;
				wifi_draw_ap_info();
			}
		}
	}
}

void wifi_general_save_aps(void)
{
	FIL fil;
	UINT bw;
	char line[WIFI_AP_CACHE_LINE_MAX];

	if (!ap_list || ap_count == 0)
	{
		ensure_esp32_ready();
		wifi_draw_message("Save APs", "Scanning APs...", NULL);
		if (wifi_do_scan() == 0)
		{
			wifi_show_message("Save APs", "No APs found", NULL);
			return;
		}
	}

	f_mkdir(WIFI_AP_CACHE_DIR);
	if (f_open(&fil, WIFI_AP_CACHE_FILE, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK)
	{
		wifi_show_message("Save APs", "File open failed", NULL);
		return;
	}

	const char *hdr = "# ssid\tbssid\tchannel\trssi\tauth\r\n";
	FRESULT wr = f_write(&fil, hdr, strlen(hdr), &bw);
	if (wr != FR_OK || bw != strlen(hdr))
	{
		f_close(&fil);
		wifi_show_message("Save APs", "Header write failed", NULL);
		return;
	}
	for (uint16_t i = 0; i < ap_count; i++)
	{
		char ssid[33];
		wifi_sanitize_field(ssid, ap_list[i].ssid, sizeof(ssid));
		int len = snprintf(line, sizeof(line), "%s\t%s\t%d\t%d\t%d\r\n",
			ssid, ap_list[i].bssid_str, ap_list[i].channel,
			ap_list[i].rssi, ap_list[i].auth_mode);
		if (len > 0)
		{
			if (f_write(&fil, line, len, &bw) != FR_OK || bw != (UINT)len)
				break;
		}
	}
	f_close(&fil);

	snprintf(line, sizeof(line), "Saved %d APs", ap_count);
	wifi_show_message("Save APs", line, WIFI_AP_CACHE_FILE);
}

void wifi_general_load_aps(void)
{
	S_M1_file_info *f_info;
	FIL fil;
	char path[128];
	char line[WIFI_AP_CACHE_LINE_MAX];
	wifi_ap_t *new_list;
	uint16_t new_count = 0;

	f_info = storage_browse(NULL);
	if (!f_info || !f_info->file_is_selected)
	{
		return;
	}

	if (!wifi_ext_is_ap_cache(f_info->file_name))
	{
		wifi_show_message("Load APs", "Use .tsv/.txt", "AP cache format");
		return;
	}

	if (!beacon_make_fullpath(f_info, path, sizeof(path)))
	{
		wifi_show_message("Load APs", "Bad path", NULL);
		return;
	}

	if (f_open(&fil, path, FA_READ) != FR_OK)
	{
		wifi_show_message("Load APs", "File open failed", NULL);
		return;
	}

	new_list = (wifi_ap_t *)malloc(WIFI_AP_MAX * sizeof(wifi_ap_t));
	if (!new_list)
	{
		f_close(&fil);
		wifi_show_message("Load APs", "No memory", NULL);
		return;
	}
	memset(new_list, 0, WIFI_AP_MAX * sizeof(wifi_ap_t));

	while (new_count < WIFI_AP_MAX && f_gets(line, sizeof(line), &fil) != NULL)
	{
		char *ssid;
		char *bssid_s;
		char *ch_s;
		char *rssi_s;
		char *auth_s;
		wifi_ap_t *ap;

		ssid = beacon_trim_line(line);
		if (ssid[0] == '\0' || ssid[0] == '#' || ssid[0] == ';')
		{
			continue;
		}

		bssid_s = strchr(ssid, '\t');
		if (!bssid_s) continue;
		*bssid_s++ = '\0';
		ch_s = strchr(bssid_s, '\t');
		if (!ch_s) continue;
		*ch_s++ = '\0';
		rssi_s = strchr(ch_s, '\t');
		if (!rssi_s) continue;
		*rssi_s++ = '\0';
		auth_s = strchr(rssi_s, '\t');
		if (!auth_s) continue;
		*auth_s++ = '\0';

		ap = &new_list[new_count];
		strncpy(ap->ssid, ssid, 32);
		ap->ssid[32] = '\0';
		if (!wifi_bssid_parse(bssid_s, ap->bssid))
		{
			continue;
		}
		strncpy(ap->bssid_str, bssid_s, sizeof(ap->bssid_str) - 1);
		ap->bssid_str[sizeof(ap->bssid_str) - 1] = '\0';
		ap->channel = (uint8_t)atoi(ch_s);
		ap->rssi = (int8_t)atoi(rssi_s);
		ap->auth_mode = (uint8_t)atoi(auth_s);
		new_count++;
	}
	f_close(&fil);

	if (new_count == 0)
	{
		free(new_list);
		wifi_show_message("Load APs", "No APs loaded", NULL);
		return;
	}

	wifi_ap_list_free();
	ap_list = new_list;
	ap_count = new_count;
	ap_view_idx = 0;

	snprintf(line, sizeof(line), "Loaded %d APs", ap_count);
	wifi_show_message("Load APs", line, NULL);
}

void wifi_general_clear_aps(void)
{
	wifi_ap_list_free();
	wifi_show_message("Clear APs", "AP cache cleared", NULL);
}

void wifi_general_load_ssids(void)
{
	S_M1_file_info *f_info;
	beacon_load_diag_t load_diag;
	char ln[26];
	uint8_t count;
	uint8_t total;

	ensure_esp32_ready();

	f_info = storage_browse(NULL);
	if (!f_info || !f_info->file_is_selected)
	{
		return;
	}

	if (!wifi_ext_is_ssid_list(f_info->file_name))
	{
		wifi_show_message("Load SSIDs", "Use .txt/.lst", "1 SSID per line");
		return;
	}

	count = beacon_load_list_file(f_info);
	if (count == 0)
	{
		wifi_show_message("Load SSIDs", "No SSIDs loaded", NULL);
		return;
	}

	total = beacon_batch_load(beacon_file_ptrs, count, &load_diag);
	if (total == 0)
	{
		beacon_load_failed_screen("Load SSIDs", &load_diag);
		wifi_wait_dismiss();
		return;
	}

	snprintf(ln, sizeof(ln), "Loaded %d SSIDs", total);
	wifi_show_message("Load SSIDs", ln, "ESP32 pool ready");
}

void wifi_general_clear_ssids(void)
{
	m1_resp_t resp;
	int ret;

	ensure_esp32_ready();
	ret = m1_esp32_simple_cmd(CMD_SSID_CLEAR, &resp, 1000);
	if (ret != 0 || resp.status != RESP_OK)
	{
		wifi_show_message("Clear SSIDs", "Clear failed", NULL);
		return;
	}

	wifi_show_message("Clear SSIDs", "SSID pool cleared", NULL);
}

static bool wifi_join_choose_password(char *password, size_t password_len)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t sel = 0;
	bool redraw = true;

	while (1)
	{
		if (redraw)
		{
			redraw = false;
			{
				static const char *pw_items[] = {"Open / no pass", "Enter password"};
				const uint8_t item_h   = m1_menu_item_h();
				const uint8_t text_ofs = item_h - 1;

				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				m1_draw_text(&m1_u8g2, 2, 9, 120, "JOIN WIFI", TEXT_ALIGN_CENTER);
				u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);

				u8g2_SetFont(&m1_u8g2, m1_menu_font());
				for (uint8_t i = 0; i < 2; i++)
				{
					uint8_t y = M1_MENU_AREA_TOP + i * item_h;
					if (i == (uint8_t)sel)
					{
						u8g2_DrawRBox(&m1_u8g2, 1, y, M1_MENU_TEXT_W, item_h, 2);
						u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
					}
					u8g2_DrawStr(&m1_u8g2, 4, y + text_ofs, pw_items[i]);
					if (i == (uint8_t)sel)
						u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				}
				m1_u8g2_nextpage();
			}
		}

		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE || q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		xQueueReceive(button_events_q_hdl, &btn, 0);
		if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			return false;
		}
		else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK ||
			btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
		{
			sel = sel ? 0 : 1;
			redraw = true;
		}
		else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			if (sel == 0)
			{
				password[0] = '\0';
				xQueueReset(main_q_hdl);
				return true;
			}

			memset(password, 0, password_len);
			if (m1_vkb_get_text("WiFi password:", "", password, WIFI_JOIN_PASS_MAX) == 0)
			{
				redraw = true;
				continue;
			}
			xQueueReset(main_q_hdl);
			return true;
		}
	}
}

static bool wifi_join_select_ap(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	if (!ap_list || ap_count == 0)
	{
		ensure_esp32_ready();
		wifi_draw_message("Join WiFi", "Scanning APs...", NULL);
		if (wifi_do_scan() == 0)
		{
			wifi_show_message("Join WiFi", "No APs found", NULL);
			return false;
		}
	}

	if (ap_view_idx >= ap_count) ap_view_idx = 0;
	wifi_draw_ap_info();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE || q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		xQueueReceive(button_events_q_hdl, &btn, 0);
		if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			return false;
		}
		else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
		{
			ap_view_idx = (ap_view_idx == 0) ? ap_count - 1 : ap_view_idx - 1;
			wifi_draw_ap_info();
		}
		else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
		{
			ap_view_idx++;
			if (ap_view_idx >= ap_count) ap_view_idx = 0;
			wifi_draw_ap_info();
		}
		else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			return true;
		}
	}
}

void wifi_general_join_wifi(void)
{
	m1_cmd_t cmd;
	m1_resp_t resp;
	char password[WIFI_JOIN_PASS_MAX + 1];
	char line[26];
	uint8_t ssid_len;
	uint8_t pass_len;
	int ret;

	if (!wifi_join_select_ap())
	{
		return;
	}

	if (!wifi_join_choose_password(password, sizeof(password)))
	{
		return;
	}

	ssid_len = (uint8_t)strnlen(ap_list[ap_view_idx].ssid, 32);
	pass_len = (uint8_t)strnlen(password, WIFI_JOIN_PASS_MAX);
	if (ssid_len == 0)
	{
		wifi_show_message("Join WiFi", "Hidden SSID", "not supported yet");
		return;
	}

	ensure_esp32_ready();
	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_WIFI_JOIN;
	cmd.payload[0] = ssid_len;
	cmd.payload[1] = pass_len;
	memcpy(&cmd.payload[2], ap_list[ap_view_idx].ssid, ssid_len);
	memcpy(&cmd.payload[2 + ssid_len], password, pass_len);
	cmd.payload_len = 2 + ssid_len + pass_len;

	wifi_draw_message("Join WiFi", "Connecting...", ap_list[ap_view_idx].ssid);
	ret = m1_esp32_send_cmd(&cmd, &resp, 10000);
	if (ret != 0 || resp.status == RESP_ERR)
	{
		memset(password, 0, sizeof(password));
		wifi_show_message("Join WiFi", "Connect failed", "Check password");
		return;
	}
	if (resp.status == RESP_BUSY)
	{
		memset(password, 0, sizeof(password));
		wifi_show_message("Join WiFi", "Still connecting", "Try status later");
		return;
	}

	/* Successful connect — save credentials and update state */
#ifdef M1_APP_WIFI_CONNECT_ENABLE
	if (!wifi_cred_save(ap_list[ap_view_idx].ssid, password))
		wifi_show_message("Join WiFi", "Warning", "Credentials not saved");
	wifi_set_connected_state(ap_list[ap_view_idx].ssid);
#endif
	memset(password, 0, sizeof(password));

	if (resp.payload_len >= 2)
	{
		snprintf(line, sizeof(line), "CH:%d RSSI:%ddBm", resp.payload[0], (int8_t)resp.payload[1]);
		wifi_show_message("Join WiFi", "Connected", line);
	}
	else
	{
		wifi_show_message("Join WiFi", "Connected", NULL);
	}
}

static void wifi_make_local_mac(uint8_t mac[6], uint8_t salt)
{
	uint32_t x = HAL_GetTick() ^ ((uint32_t)salt << 24) ^ 0xA5C35A3C;

	for (uint8_t i = 0; i < 6; i++)
	{
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		mac[i] = (uint8_t)(x >> 8);
	}

	mac[0] &= 0xFE;
	mac[0] |= 0x02;
}

static bool wifi_send_set_mac(uint8_t iface, const uint8_t mac[6])
{
	m1_cmd_t cmd;
	m1_resp_t resp;
	uint8_t out_mac[6];
	char line[26];
	int ret;
	bool use_rpc = (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC);

	ensure_esp32_ready();

	if (use_rpc)
	{
		/* CD3 only exposes a station MAC override via WIFI_SET_MAC; ignore
		 * AP-MAC requests silently (the SoftAP path sets its own MAC). */
		if (iface != 0u)
		{
			wifi_show_message("Set MACs", "AP MAC not supported", "On brain CD3");
			return false;
		}
		if (m1_esp32_rpc_wifi_set_mac(mac) != M1_ESP32_RPC_OK)
		{
			wifi_show_message("Set MACs", "Set failed", "Flash ESP32 FW?");
			return false;
		}
		memcpy(out_mac, mac, 6u);
		snprintf(line, sizeof(line), "%02X:%02X:%02X:%02X:%02X:%02X",
			out_mac[0], out_mac[1], out_mac[2], out_mac[3], out_mac[4], out_mac[5]);
		wifi_show_message("Set MACs", "STA MAC set", line);
		return true;
	}

	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_WIFI_SET_MAC;
	cmd.payload_len = 7;
	cmd.payload[0] = iface;
	memcpy(&cmd.payload[1], mac, 6);

	ret = m1_esp32_send_cmd(&cmd, &resp, 2000);
	if (ret != 0 || resp.status != RESP_OK || resp.payload_len < 7)
	{
		wifi_show_message("Set MACs", "Set failed", "Flash ESP32 FW?");
		return false;
	}

	memcpy(out_mac, &resp.payload[1], 6);
	snprintf(line, sizeof(line), "%02X:%02X:%02X:%02X:%02X:%02X",
		out_mac[0], out_mac[1], out_mac[2], out_mac[3], out_mac[4], out_mac[5]);
	wifi_show_message("Set MACs", iface ? "AP MAC set" : "STA MAC set", line);
	return true;
}

static bool wifi_edit_mac(uint8_t mac[6])
{
	char data[18];

	m1_byte_to_hextext(mac, 6, data);
	if (m1_vkbs_get_data("Enter MAC:", data) == 0)
	{
		return false;
	}

	memset(mac, 0, 6);
	if (m1_strtob_with_base(data, mac, 6, 16) != 6)
	{
		wifi_show_message("Set MACs", "Need 6 bytes", "Example: 02 11...");
		return false;
	}

	mac[0] &= 0xFE;
	mac[0] |= 0x02;
	return true;
}

void wifi_general_set_macs(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t sel = 0;
	bool redraw = true;
	const char *items[] = {"STA Random", "AP Random", "STA Manual", "AP Manual"};

	while (1)
	{
		if (redraw)
		{
			redraw = false;
			{
				const uint8_t item_h   = m1_menu_item_h();
				const uint8_t text_ofs = item_h - 1;
				const uint8_t max_vis  = m1_menu_max_visible();

				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				m1_draw_text(&m1_u8g2, 2, 9, 120, "SET MACS", TEXT_ALIGN_CENTER);
				u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);

				u8g2_SetFont(&m1_u8g2, m1_menu_font());
				for (uint8_t i = 0; i < max_vis && i < 4; i++)
				{
					uint8_t y = M1_MENU_AREA_TOP + i * item_h;
					if (i == sel)
					{
						u8g2_DrawRBox(&m1_u8g2, 1, y, M1_MENU_TEXT_W, item_h, 2);
						u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
					}
					u8g2_DrawStr(&m1_u8g2, 4, y + text_ofs, items[i]);
					if (i == sel)
						u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				}
				m1_u8g2_nextpage();
			}
		}

		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE || q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		xQueueReceive(button_events_q_hdl, &btn, 0);
		if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			break;
		}
		else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
		{
			sel = (sel == 0) ? 3 : sel - 1;
			redraw = true;
		}
		else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
		{
			sel = (sel + 1) % 4;
			redraw = true;
		}
		else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			uint8_t mac[6];
			uint8_t iface = (sel == 1 || sel == 3) ? 1 : 0;

			wifi_make_local_mac(mac, sel);
			if (sel < 2 || wifi_edit_mac(mac))
			{
				wifi_send_set_mac(iface, mac);
			}
			redraw = true;
		}
	}
}

void wifi_general_set_channel(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t channel = 6;
	bool redraw = true;
	bool use_rpc = (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC);

	while (1)
	{
		if (redraw)
		{
			char line[26];
			redraw = false;

			m1_u8g2_firstpage();
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			u8g2_DrawStr(&m1_u8g2, 2, 10, "SET CHANNEL");
			u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

			u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
			snprintf(line, sizeof(line), "Channel: %d", channel);
			u8g2_DrawStr(&m1_u8g2, 2, 28, line);
			u8g2_DrawStr(&m1_u8g2, 2, 42, "UP/DOWN change");
			m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Set", NULL, NULL);
			m1_u8g2_nextpage();
		}

		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE || q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		xQueueReceive(button_events_q_hdl, &btn, 0);
		if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			break;
		}
		else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
		{
			channel = (channel >= 13) ? 1 : channel + 1;
			redraw = true;
		}
		else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
		{
			channel = (channel <= 1) ? 13 : channel - 1;
			redraw = true;
		}
		else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			m1_cmd_t cmd;
			m1_resp_t resp;
			int spi_ret;
			char line[26];
			bool ok = false;

			ensure_esp32_ready();
			if (use_rpc)
			{
				/* CD3 channel override: use monitor mode on the selected
				 * channel as the closest available primitive. */
				ok = (m1_esp32_rpc_monitor_start(channel) == M1_ESP32_RPC_OK);
				if (ok)
					(void)m1_esp32_rpc_monitor_stop();
			}
			else
			{
				memset(&cmd, 0, sizeof(cmd));
				cmd.magic = M1_CMD_MAGIC;
				cmd.cmd_id = CMD_WIFI_SET_CHANNEL;
				cmd.payload_len = 1;
				cmd.payload[0] = channel;

				spi_ret = m1_esp32_send_cmd(&cmd, &resp, 2000);
				ok = (spi_ret == 0 && resp.status == RESP_OK);
			}

			if (!ok)
			{
				wifi_show_message("Set Channel", "Set failed", "Flash ESP32 FW?");
			}
			else
			{
				snprintf(line, sizeof(line), "Channel %d set", channel);
				wifi_show_message("Set Channel", line, NULL);
			}
			redraw = true;
		}
	}
}

void wifi_general_shutdown_wifi(void)
{
	m1_resp_t resp;
	int ret;
	bool use_rpc = (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC);

	ensure_esp32_ready();
	if (use_rpc)
	{
		if (m1_esp32_rpc_wifi_disconnect() != M1_ESP32_RPC_OK)
		{
			wifi_show_message("Shutdown WiFi", "Command failed", "Flash ESP32 FW?");
			return;
		}
	}
	else
	{
		ret = m1_esp32_simple_cmd(CMD_WIFI_DISCONNECT, &resp, 2000);
		if (ret != 0 || resp.status != RESP_OK)
		{
			wifi_show_message("Shutdown WiFi", "Command failed", "Flash ESP32 FW?");
			return;
		}
	}

	wifi_show_message("Shutdown WiFi", "WiFi radio idle", "STA mode restored");
}

void wifi_general_set_ep_ssid(void)
{
	char new_ssid[33];

	memset(new_ssid, 0, sizeof(new_ssid));
	if (m1_vkb_get_text("Portal SSID:", wifi_portal_ssid, new_ssid, 32) == 0)
	{
		return;
	}

	strncpy(wifi_portal_ssid, new_ssid, sizeof(wifi_portal_ssid) - 1);
	wifi_portal_ssid[sizeof(wifi_portal_ssid) - 1] = '\0';
	wifi_show_message("Portal SSID", "Saved", wifi_portal_ssid);
}

void wifi_general_select_ep_html(void)
{
	S_M1_file_info *f_info;
	FIL fil;
	FRESULT fr;
	m1_cmd_t cmd;
	m1_resp_t resp;
	char path[128];
	char line[26];
	char file_line[26];
	uint8_t buf[EP_HTML_CHUNK_BYTES];
	uint32_t total = 0;
	UINT br = 0;
	int ret;

	f_info = storage_browse(NULL);
	if (!f_info || !f_info->file_is_selected)
	{
		return;
	}

	if (!wifi_ext_is_html(f_info->file_name))
	{
		wifi_show_message("EP HTML", "Use .html/.htm", NULL);
		return;
	}

	if (!beacon_make_fullpath(f_info, path, sizeof(path)))
	{
		wifi_show_message("EP HTML", "Bad file path", NULL);
		return;
	}

	fr = f_open(&fil, path, FA_READ);
	if (fr != FR_OK)
	{
		wifi_show_message("EP HTML", "Open failed", NULL);
		return;
	}

	if (f_size(&fil) > EP_HTML_MAX_BYTES)
	{
		f_close(&fil);
		wifi_show_message("EP HTML", "File too large", "Max 32KB");
		return;
	}

	ensure_esp32_ready();
	ret = m1_esp32_simple_cmd(CMD_PORTAL_HTML_CLEAR, &resp, 1000);
	if (ret != 0 || resp.status != RESP_OK)
	{
		f_close(&fil);
		wifi_show_message("EP HTML", "Clear failed", "Flash ESP32 FW?");
		return;
	}

	snprintf(file_line, sizeof(file_line), "%.24s", f_info->file_name);
	wifi_draw_message("EP HTML", "Uploading...", file_line);

	while (1)
	{
		fr = f_read(&fil, buf, sizeof(buf), &br);
		if (fr != FR_OK)
		{
			m1_esp32_simple_cmd(CMD_PORTAL_HTML_CLEAR, &resp, 1000);
			f_close(&fil);
			wifi_show_message("EP HTML", "Read failed", NULL);
			return;
		}

		if (br == 0)
		{
			break;
		}

		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_PORTAL_HTML_ADD;
		cmd.payload_len = (uint8_t)br;
		memcpy(cmd.payload, buf, br);

		ret = m1_esp32_send_cmd(&cmd, &resp, 2000);
		if (ret != 0 || resp.status != RESP_OK)
		{
			m1_esp32_simple_cmd(CMD_PORTAL_HTML_CLEAR, &resp, 1000);
			f_close(&fil);
			wifi_show_message("EP HTML", "Upload failed", "Flash ESP32 FW?");
			return;
		}

		total += br;
	}

	f_close(&fil);

	if (total == 0)
	{
		m1_esp32_simple_cmd(CMD_PORTAL_HTML_CLEAR, &resp, 1000);
		wifi_show_message("EP HTML", "Empty file", NULL);
		return;
	}

	snprintf(line, sizeof(line), "Loaded %lu bytes", (unsigned long)total);
	wifi_show_message("EP HTML", line, "Ready for portal");
}

#define WIFI_HOTSPOT_CONFIG_PATH "0:/System/hotspot.cfg"

static bool wifi_hotspot_config_load(char ssid[WIFI_HOTSPOT_SSID_MAX_LEN + 1u],
                                     char password[WIFI_HOTSPOT_PASSWORD_MAX_LEN + 1u])
{
	FIL file;
	UINT bytes_read = 0u;
	char text[WIFI_HOTSPOT_CONFIG_TEXT_MAX + 1u];
	if (f_open(&file, WIFI_HOTSPOT_CONFIG_PATH, FA_READ) != FR_OK)
		return false;

	FRESULT result = f_read(&file, text, sizeof(text), &bytes_read);
	f_close(&file);
	if (result != FR_OK || bytes_read > WIFI_HOTSPOT_CONFIG_TEXT_MAX)
		return false;

	return wifi_hotspot_config_parse(text, bytes_read, ssid,
	                                 WIFI_HOTSPOT_SSID_MAX_LEN + 1u,
	                                 password,
	                                 WIFI_HOTSPOT_PASSWORD_MAX_LEN + 1u);
}

static bool wifi_hotspot_config_save(const char *ssid, const char *password)
{
	char text[WIFI_HOTSPOT_CONFIG_TEXT_MAX + 1u];
	size_t text_len = wifi_hotspot_config_format(text, sizeof(text), ssid, password);
	if (text_len == 0u)
		return false;

	f_mkdir("0:/System");
	FIL file;
	if (f_open(&file, WIFI_HOTSPOT_CONFIG_PATH,
	           FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
		return false;

	UINT bytes_written = 0u;
	FRESULT result = f_write(&file, text, (UINT)text_len, &bytes_written);
	FRESULT close_result = f_close(&file);
	return result == FR_OK && close_result == FR_OK &&
	       bytes_written == (UINT)text_len;
}

/* General: editable, persisted WiFi Hotspot configuration.  Native M1_RPC
 * firmware handles AP+STA mode and NAT passthrough; the legacy AT transport
 * retains its existing SoftAP path without claiming NAT support. */
void wifi_general_hotspot(void)
{
	char ssid[WIFI_HOTSPOT_SSID_MAX_LEN + 1u] = "M1-Hotspot";
	char pwd[WIFI_HOTSPOT_PASSWORD_MAX_LEN + 1u] = "";
	char cmd_buf[160];
	char resp_buf[256];
	uint8_t choice;
	wifi_hotspot_path_t hotspot_path =
		wifi_hotspot_select_path(m1_esp32_active_transport());
	bool use_rpc = (hotspot_path == WIFI_HOTSPOT_PATH_RPC);
	uint8_t clients = 0u;
	bool internet_shared = false;
	char status_line[32];
	const char *internet_line = "NAT unavailable";

	if (hotspot_path == WIFI_HOTSPOT_PATH_UNSUPPORTED)
	{
		wifi_show_message("WiFi Hotspot", "Unsupported transport", NULL);
		return;
	}

	if (!wifi_hotspot_config_load(ssid, pwd))
	{
		snprintf(ssid, sizeof(ssid), "%s", "M1-Hotspot");
		pwd[0] = '\0';
	}
	if (m1_vkb_get_text("Hotspot SSID:", ssid, ssid, sizeof(ssid)) == 0)
		return;

	if (m1_vkb_get_text("Hotspot Password:", pwd, pwd, sizeof(pwd)) == 0)
		return;

	if (!wifi_hotspot_config_validate(ssid, pwd))
	{
		wifi_show_message("WiFi Hotspot", "Invalid settings",
		                  "SSID 1-32, pass 8-63");
		return;
	}

	if (!use_rpc)
	{
		/* Keep quoted ESP-AT parameters safe on legacy firmware. */
		for (size_t i = 0; ssid[i]; i++)
		{
			char ch = ssid[i];
			if (ch == '"' || ch == '\\' || ch == ',')
			{
				wifi_show_message("WiFi Hotspot", "Invalid SSID", "Unsafe AT character");
				return;
			}
		}
		for (size_t i = 0; pwd[i]; i++)
		{
			char ch = pwd[i];
			if (ch == '"' || ch == '\\' || ch == ',')
			{
				wifi_show_message("WiFi Hotspot", "Invalid password", "Unsafe AT character");
				return;
			}
		}
	}

	if (use_rpc)
	{
		if (m1_esp32_rpc_softap_start(ssid, pwd, 6u) != M1_ESP32_RPC_OK)
		{
			wifi_show_message("WiFi Hotspot", "Start failed", "Check ESP32 firmware");
			return;
		}
		m1_esp32_background_owner_set(M1_ESP32_BG_OWNER_HOTSPOT, true);
		if (m1_esp32_rpc_softap_status(&clients, &internet_shared) == M1_ESP32_RPC_OK)
		{
			snprintf(status_line, sizeof(status_line), "%u clients, %s", clients,
			         internet_shared ? "Internet shared" : "NAT inactive");
			internet_line = internet_shared ? "Internet shared" : "NAT inactive";
		}
		else
		{
			snprintf(status_line, sizeof(status_line), "%s", "Status unavailable");
			internet_line = "NAT status unavailable";
		}
	}
	else
	{
		ensure_esp32_ready();
		memset(resp_buf, 0, sizeof(resp_buf));
		(void)spi_AT_send_recv("AT+CWMODE=2\r\n", resp_buf, sizeof(resp_buf), 2);

		snprintf(cmd_buf, sizeof(cmd_buf), "AT+CWSAP=\"%s\",\"%s\",6,%d\r\n",
		         ssid, pwd, (pwd[0] != '\0') ? 3 : 0);
		memset(resp_buf, 0, sizeof(resp_buf));
		(void)spi_AT_send_recv(cmd_buf, resp_buf, sizeof(resp_buf), 3);
		if (strstr(resp_buf, "OK") == NULL)
		{
			(void)spi_AT_send_recv("AT+CWMODE=1\r\n", resp_buf, sizeof(resp_buf), 2);
			wifi_show_message("WiFi Hotspot", "Start failed", "Flash ESP32 FW?");
			return;
		}
		m1_esp32_background_owner_set(M1_ESP32_BG_OWNER_HOTSPOT, true);
		snprintf(status_line, sizeof(status_line), "%s", "NAT unavailable");
	}

	if (!wifi_hotspot_config_save(ssid, pwd))
		wifi_show_message("WiFi Hotspot", "Settings not saved", "SD card write failed");

	choice = m1_message_box_choice(&m1_u8g2, "Hotspot running", ssid, status_line,
	                                "Stop\nKeep");
	if (choice == 1)
	{
		if (use_rpc)
		{
			if (m1_esp32_rpc_softap_stop() == M1_ESP32_RPC_OK)
			{
				m1_esp32_background_owner_set(
					M1_ESP32_BG_OWNER_HOTSPOT, false);
				wifi_show_message("WiFi Hotspot", "Stopped", internet_line);
			}
			else
				wifi_show_message("WiFi Hotspot", "Stop failed", "Check ESP32 link");
		}
		else
		{
			memset(resp_buf, 0, sizeof(resp_buf));
			(void)spi_AT_send_recv("AT+CWMODE=1\r\n", resp_buf, sizeof(resp_buf), 2);
			if (strstr(resp_buf, "OK") != NULL)
			{
				m1_esp32_background_owner_set(
					M1_ESP32_BG_OWNER_HOTSPOT, false);
				wifi_show_message("WiFi Hotspot", "Stopped", "STA mode restored");
			}
			else
			{
				wifi_show_message("WiFi Hotspot", "Stop failed", "Check ESP32 link");
			}
		}
	}
	else if (use_rpc)
	{
		m1_esp32_background_owner_set(M1_ESP32_BG_OWNER_HOTSPOT, true);
	}
}


/*============================================================================*/
/*  Evil Portal UI                                                           */
/*============================================================================*/

#define EP_MAX_CREDS    16
#define EP_MAX_CRED_LEN 25
#define EP_POLL_MS      2000

typedef struct {
	char username[EP_MAX_CRED_LEN];
	char password[EP_MAX_CRED_LEN];
} ep_cred_t;

static ep_cred_t ep_creds[EP_MAX_CREDS];
static uint8_t ep_cred_count = 0;
static uint8_t ep_view_idx = 0;

static void ep_poll_creds(void)
{
	m1_resp_t resp;
	while (ep_cred_count < EP_MAX_CREDS)
	{
		int ret = m1_esp32_simple_cmd(CMD_PORTAL_CREDS, &resp, 1000);
		if (ret != 0 || resp.status != RESP_OK || resp.payload_len < 2)
			break;
		uint8_t ulen = resp.payload[0];
		if (ulen == 0 && resp.payload_len == 1)
			break;
		ep_cred_t *c = &ep_creds[ep_cred_count];
		memset(c, 0, sizeof(ep_cred_t));
		if (ulen > EP_MAX_CRED_LEN - 1) ulen = EP_MAX_CRED_LEN - 1;
		memcpy(c->username, &resp.payload[1], ulen);
		uint8_t poff = 1 + ulen;
		if (poff < resp.payload_len)
		{
			uint8_t plen = resp.payload[poff];
			if (plen > EP_MAX_CRED_LEN - 1) plen = EP_MAX_CRED_LEN - 1;
			if (poff + 1 + plen <= resp.payload_len)
				memcpy(c->password, &resp.payload[poff + 1], plen);
		}
		ep_cred_count++;
	}
}

static void ep_save_creds_to_sd(void)
{
	if (ep_cred_count == 0) return;
	f_mkdir("portal");
	FIL fil;
	if (f_open(&fil, "portal/creds.txt", FA_WRITE | FA_OPEN_APPEND) == FR_OK)
	{
		UINT bw;
		for (uint8_t i = 0; i < ep_cred_count; i++)
		{
			char line[80];
			int len = snprintf(line, sizeof(line), "%s : %s\n",
				ep_creds[i].username, ep_creds[i].password);
			if (f_write(&fil, line, len, &bw) != FR_OK || bw != (UINT)len)
				break;
		}
		f_close(&fil);
	}
}

void wifi_evil_portal(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_cmd_t cmd;
	m1_resp_t resp;
	int spi_ret;
	char ln[26];
	uint32_t start_tick, last_poll;
	const char *portal_ssid = wifi_portal_ssid;
	bool use_at = wifi_use_at_transport();

	ensure_esp32_ready();

	wifi_draw_message("Evil Portal", "Starting...", NULL);

	if (use_at)
	{
		/* AT path — dag T-800: AT+M1EVILTWIN=1,"<ssid>",<ch> */
		char at_cmd[64];
		char at_resp[64];
		snprintf(at_cmd, sizeof(at_cmd),
			"AT+M1EVILTWIN=1,\"%.32s\",6\r\n", portal_ssid);
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Evil Portal");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}
	else
	{
		/* Binary SPI path — SiN360 */
		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_PORTAL_START;
		uint8_t slen = (uint8_t)strlen(portal_ssid);
		memcpy(cmd.payload, portal_ssid, slen);
		cmd.payload_len = slen;

		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Evil Portal");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}

	ep_cred_count = 0;
	ep_view_idx = 0;
	start_tick = HAL_GetTick();
	last_poll = start_tick;

	while (1)
	{
		uint32_t now = HAL_GetTick();
		uint32_t elapsed = (now - start_tick) / 1000;

		if (!use_at && now - last_poll >= EP_POLL_MS)
		{
			ep_poll_creds();
			last_poll = now;
		}

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10,
			"EVIL PORTAL");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		uint8_t y = SF_Y_START;

		snprintf(ln, sizeof(ln), "SSID: %s", portal_ssid);
		u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

		if (use_at)
		{
			snprintf(ln, sizeof(ln), "Time:%lus (AT mode)", elapsed);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
			u8g2_DrawStr(&m1_u8g2, 2, y, "No cred polling on AT");
		}
		else
		{
			snprintf(ln, sizeof(ln), "Creds: %d  Time:%lus", ep_cred_count, elapsed);
			u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;

			if (ep_cred_count > 0)
			{
				uint8_t vi = ep_view_idx;
				if (vi >= ep_cred_count) vi = ep_cred_count - 1;
				snprintf(ln, sizeof(ln), "U:%.20s", ep_creds[vi].username);
				u8g2_DrawStr(&m1_u8g2, 2, y, ln); y += SF_Y_STEP;
				snprintf(ln, sizeof(ln), "P:%.20s", ep_creds[vi].password);
				u8g2_DrawStr(&m1_u8g2, 2, y, ln);
			}
			else
			{
				u8g2_DrawStr(&m1_u8g2, 2, y, "Waiting for clients...");
			}
		}

		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (use_at)
				{
					char at_stop_resp[32];
					(void)spi_AT_send_recv("AT+M1EVILTWIN=0,\"\",0\r\n",
						at_stop_resp, sizeof(at_stop_resp), 3);
				}
				else
				{
					ep_save_creds_to_sd();
					m1_esp32_simple_cmd(CMD_PORTAL_STOP, &resp, 2000);
				}
				xQueueReset(main_q_hdl);
				break;
			}
			else if (!use_at && btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (ep_view_idx > 0) ep_view_idx--;
				else if (ep_cred_count > 0) ep_view_idx = ep_cred_count - 1;
			}
			else if (!use_at && btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (ep_cred_count > 0)
				{
					ep_view_idx++;
					if (ep_view_idx >= ep_cred_count) ep_view_idx = 0;
				}
			}
		}
	}
}


/*============================================================================*/
/*  Probe Flood UI                                                           */
/*============================================================================*/

void wifi_probe_flood(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_resp_t resp;
	int spi_ret;
	char ln[26];
	uint32_t start_tick;
	bool use_at = wifi_use_at_transport();
	bool use_rpc = (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC);
	const uint8_t flood_channel = 6u;

	ensure_esp32_ready();

	if (use_rpc)
	{
		char ssids[1][33];
		memset(ssids, 0, sizeof(ssids));
		strncpy(ssids[0], "M1Probe", sizeof(ssids[0]) - 1u);
		if (m1_esp32_rpc_probe_start(flood_channel, (const char (*)[33])ssids, 1u)
		    != M1_ESP32_RPC_OK)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Probe Flood");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}
	else if (use_at)
	{
		/* AT path — dag T-800: AT+M1PROBE=<start>,<ch>
		 * Use channel 6 as the default 2.4 GHz channel for probe flooding. */
		char at_cmd[24];
		char at_resp[64];
		snprintf(at_cmd, sizeof(at_cmd), "AT+M1PROBE=1,6\r\n");
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Probe Flood");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}
	else
	{
		spi_ret = m1_esp32_simple_cmd(CMD_PROBE_FLOOD_START, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Probe Flood");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}

	start_tick = HAL_GetTick();

	while (1)
	{
		uint32_t elapsed = (HAL_GetTick() - start_tick) / 1000;

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10,
			"PROBE FLOOD");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		uint8_t y = SF_Y_START;

		u8g2_DrawStr(&m1_u8g2, 2, y, "Flooding probe requests");
		y += SF_Y_STEP;
		u8g2_DrawStr(&m1_u8g2, 2, y, "Random MACs, broadcast");
		y += SF_Y_STEP;

		snprintf(ln, sizeof(ln), "Time: %lus", elapsed);
		u8g2_DrawStr(&m1_u8g2, 2, y, ln);

		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (use_rpc)
					(void)m1_esp32_rpc_probe_stop();
				else if (use_at)
				{
					/* Stop probe flood: AT+M1PROBE=0,<ch> (matching start channel) */
					char at_stop_cmd[24];
					char at_stop_resp[32];
					snprintf(at_stop_cmd, sizeof(at_stop_cmd), "AT+M1PROBE=0,6\r\n");
					(void)spi_AT_send_recv(at_stop_cmd,
						at_stop_resp, sizeof(at_stop_resp), 3);
				}
				else
					m1_esp32_simple_cmd(CMD_PROBE_FLOOD_STOP, &resp, 1000);
				xQueueReset(main_q_hdl);
				break;
			}
		}
	}
}

void wifi_attack_karma(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_resp_t resp;
	char ln[26];
	char latest_ssid[33];
	uint32_t start_tick;
	uint32_t last_poll;
	uint32_t elapsed;
	uint32_t probes = 0;
	int spi_ret;
	bool use_at = wifi_use_at_transport();

	ensure_esp32_ready();

	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		/* brain CD3 M1_RPC path: channel 0 = auto-select */
		if (m1_esp32_rpc_karma_start(0u) != M1_ESP32_RPC_OK)
		{
			wifi_show_message("Karma", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}
	else if (use_at)
	{
		/* AT path — dag T-800: AT+M1KARMA=1,"" (empty SSID = respond to all probes) */
		char at_resp[64];
		(void)spi_AT_send_recv("AT+M1KARMA=1,\"\"\r\n",
			at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			wifi_show_message("Karma", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}
	else
	{
		spi_ret = m1_esp32_simple_cmd(CMD_KARMA_START, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			wifi_show_message("Karma", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}

	start_tick = HAL_GetTick();
	last_poll = start_tick;
	memset(latest_ssid, 0, sizeof(latest_ssid));

	while (1)
	{
		uint32_t now = HAL_GetTick();
		elapsed = (now - start_tick) / 1000;

		if (!use_at && now - last_poll >= 1000)
		{
			spi_ret = m1_esp32_simple_cmd(CMD_KARMA_STATUS, &resp, 1000);
			if (spi_ret == 0 && resp.status == RESP_OK && resp.payload_len >= 6)
			{
				uint8_t slen;
				probes = (uint32_t)resp.payload[1] |
					((uint32_t)resp.payload[2] << 8) |
					((uint32_t)resp.payload[3] << 16) |
					((uint32_t)resp.payload[4] << 24);
				slen = resp.payload[5];
				if (slen > 32) slen = 32;
				if (6 + slen <= resp.payload_len)
				{
					memcpy(latest_ssid, &resp.payload[6], slen);
					latest_ssid[slen] = '\0';
				}
			}
			last_poll = now;
		}

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10, "KARMA");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START, "Probe-driven AP");
		if (use_at)
		{
			snprintf(ln, sizeof(ln), "Time: %lus (AT)", elapsed);
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, "Active");
		}
		else
		{
			if (latest_ssid[0])
			{
				snprintf(ln, sizeof(ln), "%.24s", latest_ssid);
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);
			}
			else
			{
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, "Waiting for probes...");
			}
			snprintf(ln, sizeof(ln), "Probes:%lu", (unsigned long)probes);
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, ln);
			snprintf(ln, sizeof(ln), "Time: %lus", elapsed);
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 3 * SF_Y_STEP, ln);
		}
		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
					(void)m1_esp32_rpc_karma_stop();
				else if (use_at)
				{
					char at_stop_resp[32];
					(void)spi_AT_send_recv("AT+M1KARMA=0,\"\"\r\n",
						at_stop_resp, sizeof(at_stop_resp), 3);
				}
				else
				{
					m1_esp32_simple_cmd(CMD_KARMA_STOP, &resp, 2000);
					if (resp.status == RESP_OK && resp.payload_len >= 2)
					{
						probes = resp.payload[0] | ((uint32_t)resp.payload[1] << 8);
					}
				}
				xQueueReset(main_q_hdl);
				break;
			}
		}
	}
}

void wifi_attack_karma_portal(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	m1_resp_t resp;
	char ln[26];
	char latest_ssid[33];
	uint32_t start_tick;
	uint32_t last_poll;
	uint32_t elapsed;
	uint32_t probes = 0;
	int spi_ret;
	bool use_at = wifi_use_at_transport();

	ensure_esp32_ready();

	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		/* brain CD3 M1_RPC path: Karma + captive portal on channel 0 (auto). */
		if (m1_esp32_rpc_karma_start(0u) != M1_ESP32_RPC_OK)
		{
			wifi_show_message("Karma Portal", "Start failed", "Flash ESP32 FW?");
			return;
		}
		if (m1_esp32_rpc_captive_start(0u, wifi_portal_ssid, "M1 Login") != M1_ESP32_RPC_OK)
		{
			(void)m1_esp32_rpc_karma_stop();
			wifi_show_message("Karma Portal", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}
	else if (use_at)
	{
		/* AT path — dag T-800: no combined karma+portal, degrade to basic karma.
		 * AT+M1KARMA=1,"" starts karma; credential polling is unavailable. */
		char at_resp[64];
		(void)spi_AT_send_recv("AT+M1KARMA=1,\"\"\r\n",
			at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			wifi_show_message("Karma Portal", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}
	else
	{
		spi_ret = m1_esp32_simple_cmd(CMD_KARMA_PORTAL_START, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			wifi_show_message("Karma Portal", "Start failed", "Flash ESP32 FW?");
			return;
		}
	}

	ep_cred_count = 0;
	ep_view_idx = 0;
	start_tick = HAL_GetTick();
	last_poll = start_tick;
	memset(latest_ssid, 0, sizeof(latest_ssid));

	while (1)
	{
		uint32_t now = HAL_GetTick();
		elapsed = (now - start_tick) / 1000;

		if (!use_at && now - last_poll >= 1000)
		{
			spi_ret = m1_esp32_simple_cmd(CMD_KARMA_STATUS, &resp, 1000);
			if (spi_ret == 0 && resp.status == RESP_OK && resp.payload_len >= 6)
			{
				uint8_t slen;
				probes = (uint32_t)resp.payload[1] |
					((uint32_t)resp.payload[2] << 8) |
					((uint32_t)resp.payload[3] << 16) |
					((uint32_t)resp.payload[4] << 24);
				slen = resp.payload[5];
				if (slen > 32) slen = 32;
				if (6 + slen <= resp.payload_len)
				{
					memcpy(latest_ssid, &resp.payload[6], slen);
					latest_ssid[slen] = '\0';
				}
			}
			ep_poll_creds();
			last_poll = now;
		}

		m1_u8g2_firstpage();
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 10,
			use_at ? "KARMA (degraded)" : "KARMA PORTAL");
		u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		if (use_at)
		{
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START, "Probe-driven AP (AT)");
			snprintf(ln, sizeof(ln), "Time: %lus", elapsed);
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, "No portal on AT FW");
		}
		else
		{
			if (latest_ssid[0])
			{
				snprintf(ln, sizeof(ln), "%.24s", latest_ssid);
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START, ln);
			}
			else
			{
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START, "Waiting for probes...");
			}

			snprintf(ln, sizeof(ln), "Probes:%lu Creds:%d", (unsigned long)probes, ep_cred_count);
			u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + SF_Y_STEP, ln);

			if (ep_cred_count > 0)
			{
				uint8_t vi = ep_view_idx;
				if (vi >= ep_cred_count) vi = ep_cred_count - 1;
				snprintf(ln, sizeof(ln), "U:%.20s", ep_creds[vi].username);
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, ln);
			}
			else
			{
				u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 2 * SF_Y_STEP, "Portal active");
			}
		}

		snprintf(ln, sizeof(ln), "Time:%lus", elapsed);
		u8g2_DrawStr(&m1_u8g2, 2, SF_Y_START + 3 * SF_Y_STEP, ln);
		m1_u8g2_nextpage();

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(500));
		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
				{
					(void)m1_esp32_rpc_captive_stop();
					(void)m1_esp32_rpc_karma_stop();
				}
				else if (use_at)
				{
					char at_stop_resp[32];
					(void)spi_AT_send_recv("AT+M1KARMA=0,\"\"\r\n",
						at_stop_resp, sizeof(at_stop_resp), 3);
				}
				else
				{
					m1_esp32_simple_cmd(CMD_KARMA_STOP, &resp, 2000);
					ep_poll_creds();
					ep_save_creds_to_sd();
				}
				xQueueReset(main_q_hdl);
				break;
			}
			else if (!use_at && btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (ep_view_idx > 0) ep_view_idx--;
				else if (ep_cred_count > 0) ep_view_idx = ep_cred_count - 1;
			}
			else if (!use_at && btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (ep_cred_count > 0)
				{
					ep_view_idx++;
					if (ep_view_idx >= ep_cred_count) ep_view_idx = 0;
				}
			}
		}
	}
}


/*============================================================================*/
/*  Karma with portal toggle (§3.7)                                          */
/*============================================================================*/

/* Prompts the user to optionally serve a captive portal during the Karma
 * attack, then runs the appropriate variant.  Consolidates the former
 * "Karma" and "Karma+Portal" menu entries into a single item with an
 * inline yes/no toggle (plan §3.7).
 *
 * choice 1 = "Yes" → run with captive portal (wifi_attack_karma_portal)
 * choice 2 = "No"  → run without portal       (wifi_attack_karma)
 * Back/cancel       → do nothing
 */
void wifi_attack_karma_with_portal(void)
{
	uint8_t choice = m1_message_box_choice(&m1_u8g2,
	                     "Karma", "Serve portal?", NULL,
	                     "Yes\nNo");
	if (choice == 1)
		wifi_attack_karma_portal();
	else if (choice == 2)
		wifi_attack_karma();
}

/*============================================================================*/
/*  AP Clone Spam UI                                                         */
/*============================================================================*/

void wifi_attack_ap_clone(void)
{
	m1_cmd_t cmd;
	m1_resp_t resp;
	int spi_ret;
	beacon_load_diag_t load_diag;
	const char *clone_ssids[32];
	uint8_t cloned = 0;
	bool selected_only = false;
	bool use_at = wifi_use_at_transport();

	ensure_esp32_ready();

	/* Need cached AP results to clone */
	if (!ap_list || ap_count == 0)
	{
		wifi_draw_message("AP Clone", "Scanning APs...", NULL);

		if (wifi_do_scan() == 0)
		{
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "AP Clone");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "No APs found!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
	}

	selected_only = (wifi_selected_ap_count(ap_list, ap_count) > 0);
	for (uint16_t i = 0; i < ap_count && cloned < 32; i++)
	{
		if (selected_only && !ap_list[i].selected) continue;
		if (ap_list[i].ssid[0] == '\0') continue;
		clone_ssids[cloned] = ap_list[i].ssid;
		cloned++;
	}

	if (cloned == 0)
	{
		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		m1_u8g2_firstpage();
		u8g2_DrawStr(&m1_u8g2, 6, 15, "AP Clone");
		u8g2_DrawStr(&m1_u8g2, 6, 30, selected_only ? "No named selected APs" : "No named APs!");
		m1_u8g2_nextpage();
		wifi_wait_dismiss();
		return;
	}

	if (use_at)
	{
		/* AT path — dag T-800: single SSID only via AT+M1BEACON */
		char at_cmd[80];
		char at_resp[64];
		snprintf(at_cmd, sizeof(at_cmd),
			"AT+M1BEACON=1,6,\"%.32s\",\"FF:FF:FF:FF:FF:FF\"\r\n",
			clone_ssids[0]);
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "AP Clone");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
		beacon_run_loop("AP CLONE", clone_ssids, 1, 1, false, true);
	}
	else
	{
		uint8_t total = beacon_batch_load(clone_ssids, cloned, &load_diag);
		if (total == 0)
		{
			beacon_load_failed_screen("AP Clone", &load_diag);
			wifi_wait_dismiss();
			return;
		}

		beacon_set_flags(0x00);

		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_BEACON_START;
		cmd.payload_len = 0;
		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "AP Clone");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}

		beacon_run_loop("AP CLONE", clone_ssids, cloned, total, false, false);
	}
}


/*============================================================================*/
/*  Selected-network Target context (WiFi cleanup plan §3.2)                  */
/*                                                                            */
/*  These wrappers act on the AP currently highlighted in the Scan & Connect  */
/*  list (ap_list[ap_view_idx]).  They are the only reachable path to the     */
/*  per-AP Target actions — the Target scene delegates call them after the    */
/*  user selects a network, so every action's precondition (a specific SSID)  */
/*  is satisfied by construction.                                             */
/*============================================================================*/

/* Consume the pending-target flag set by wifi_scan_ap(): returns true once
 * (and clears it) when the user selected a network in the scan list. */
bool wifi_scan_ap_target_selected(void)
{
	bool sel = s_wifi_target_selected;
	s_wifi_target_selected = false;
	return sel;
}

/* True when a valid AP is currently highlighted (guards the Target scene). */
bool wifi_target_valid(void)
{
	return (ap_list != NULL && ap_count != 0 && ap_view_idx < ap_count);
}

/* SSID of the highlighted AP, or NULL for a hidden/invalid entry. */
const char *wifi_target_ssid(void)
{
	if (!wifi_target_valid() || ap_list[ap_view_idx].ssid[0] == '\0')
		return NULL;
	return ap_list[ap_view_idx].ssid;
}

/* Connect group: join the highlighted network (reuses the standard flow so
 * saved credentials / Connected-menu navigation are unchanged). */
void wifi_target_connect(void)
{
	if (!wifi_target_valid())
		return;
	wifi_connect_selected_ap();
}

/* Target group: per-AP deauth against the highlighted BSSID. */
void wifi_target_deauth(void)
{
	if (!wifi_target_valid())
		return;
	ensure_esp32_ready();
	wifi_deauth_run(ap_list[ap_view_idx].bssid,
		ap_list[ap_view_idx].channel,
		ap_list[ap_view_idx].ssid);
	/* Post-deauth chaining prompt (plan §3.8). */
	uint8_t choice = m1_message_box_choice(&m1_u8g2,
	                     "Deauth done", "Follow up?", NULL,
	                     "Handshake\nEvil Portal\nDone");
	if (choice == 1)
		wifi_sniff_eapol();
	else if (choice == 2)
		wifi_evil_portal();
}

/* Target group: EAPOL/handshake capture (PMKID auto-saved when present). */
void wifi_target_handshake(void)
{
	if (!wifi_target_valid())
		return;
	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		/* brain CD3 path: send HS_START with the selected AP's BSSID + channel. */
		m1_esp32_rpc_status_t st =
		    m1_esp32_rpc_hs_start(ap_list[ap_view_idx].bssid,
		                          ap_list[ap_view_idx].channel,
		                          5 /* initial deauth frames */);
		if (st != M1_ESP32_RPC_OK)
		{
			wifi_show_message("Handshake", "Start failed", NULL);
			return;
		}
		wifi_show_message("Handshake", "Capture started", "Use HS Status to check");
		return;
	}
	wifi_sniff_eapol();
}

/* Target group: clone (beacon) the highlighted SSID. */
void wifi_target_beacon(void)
{
	m1_cmd_t cmd;
	m1_resp_t resp;
	int spi_ret;
	beacon_load_diag_t load_diag;
	const char *clone_ssids[1];
	bool use_at = wifi_use_at_transport();

	if (!wifi_target_valid() || ap_list[ap_view_idx].ssid[0] == '\0')
	{
		wifi_show_message("Beacon", "Hidden SSID", "not supported");
		return;
	}

	ensure_esp32_ready();
	clone_ssids[0] = ap_list[ap_view_idx].ssid;

	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		/* brain CD3 M1_RPC path. */
		char rpc_ssid[1][33];
		strncpy(rpc_ssid[0], clone_ssids[0], 32u);
		rpc_ssid[0][32] = '\0';
		if (m1_esp32_rpc_beacon_start((const char (*)[33])rpc_ssid, 1u)
		    != M1_ESP32_RPC_OK)
		{
			wifi_show_message("Beacon", "Start failed!", NULL);
			return;
		}
		beacon_run_loop("BEACON", clone_ssids, 1, 1, false, true);
		(void)m1_esp32_rpc_beacon_stop();
	}
	else if (use_at)
	{
		/* AT path — dag T-800: single SSID via AT+M1BEACON */
		char at_cmd[80];
		char at_resp[64];
		snprintf(at_cmd, sizeof(at_cmd),
			"AT+M1BEACON=1,6,\"%.32s\",\"FF:FF:FF:FF:FF:FF\"\r\n",
			clone_ssids[0]);
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			wifi_show_message("Beacon", "Start failed!", NULL);
			return;
		}
		beacon_run_loop("BEACON", clone_ssids, 1, 1, false, true);
	}
	else
	{
		uint8_t total = beacon_batch_load(clone_ssids, 1, &load_diag);
		if (total == 0)
		{
			beacon_load_failed_screen("Beacon", &load_diag);
			wifi_wait_dismiss();
			return;
		}

		beacon_set_flags(0x00);

		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_BEACON_START;
		cmd.payload_len = 0;
		spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			wifi_show_message("Beacon", "Start failed!", NULL);
			return;
		}

		beacon_run_loop("BEACON", clone_ssids, 1, total, false, false);
	}
}

/* Target group: PMKID capture. */
void wifi_target_pmkid(void)
{
	if (!wifi_target_valid())
		return;
	if (m1_esp32_active_transport() != ESP32_TRANSPORT_RPC)
	{
		wifi_pmkid_at();
		return;
	}
	if (!m1_esp32_has_cap(M1_ESP32_CAP_PMKID))
	{
		wifi_show_message("PMKID Grab", "Update ESP32 FW", NULL);
		return;
	}

	uint8_t start_req[8 + 32];
	memcpy(start_req, ap_list[ap_view_idx].bssid, 6);
	start_req[6] = ap_list[ap_view_idx].channel;
	uint8_t ssid_len = (uint8_t)strnlen(ap_list[ap_view_idx].ssid, 32);
	start_req[7] = ssid_len;
	memcpy(&start_req[8], ap_list[ap_view_idx].ssid, ssid_len);
	uint8_t resp[502];
	uint16_t rlen = 0;
	if (m1_esp32_rpc_call(M1_ESP32_RPC_OFF_PMKID_CAPTURE,
	                      start_req, (uint16_t)(8 + ssid_len),
	                      resp, sizeof(resp), &rlen, 2u) != M1_ESP32_RPC_OK)
	{
		wifi_show_message("PMKID Grab", "Start failed", NULL);
		return;
	}

	uint32_t started = HAL_GetTick();
	uint32_t total = 0;
	bool complete = false;
	bool failed = false;
	while (HAL_GetTick() - started < 15000u)
	{
		m1_wdt_reset();
		wifi_draw_message("PMKID Grab", "Probing AP...", "BACK cancel");
		rlen = 0;
		if (m1_esp32_rpc_call(M1_ESP32_RPC_OFF_PMKID_STATUS, NULL, 0,
		                      resp, 5, &rlen, 2u) == M1_ESP32_RPC_OK && rlen == 5)
		{
			total = (uint32_t)resp[1] | ((uint32_t)resp[2] << 8) |
			        ((uint32_t)resp[3] << 16) | ((uint32_t)resp[4] << 24);
			if (resp[0] == 2u)
			{
				complete = true;
				break;
			}
			if (resp[0] == 3u)
			{
				failed = true;
				break;
			}
		}
		S_M1_Main_Q_t q_item;
		S_M1_Buttons_Status btn;
		if (xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(400)) == pdTRUE &&
		    q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &btn, 0);
			if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				break;
		}
	}

	uint8_t *pcap = NULL;
	uint8_t bssid[6] = {0};
	uint8_t station[6] = {0};
	uint8_t pmkid[16] = {0};
	if (complete && total > 24u && total <= 4096u)
		pcap = malloc(total);
	if (pcap)
	{
		uint32_t off = 0;
		while (off < total)
		{
			uint16_t want = (total - off > 502u) ? 502u : (uint16_t)(total - off);
			uint8_t req[6] = {
				(uint8_t)off, (uint8_t)(off >> 8), (uint8_t)(off >> 16),
				(uint8_t)(off >> 24), (uint8_t)want, (uint8_t)(want >> 8),
			};
			rlen = 0;
			if (m1_esp32_rpc_call(M1_ESP32_RPC_OFF_PMKID_GET, req, sizeof(req),
			                      pcap + off, want, &rlen, 2u) != M1_ESP32_RPC_OK || rlen == 0)
				break;
			off += rlen;
		}
		if (off == total && wifi_pmkid_pcap_extract(pcap, total, bssid, station, pmkid))
		{
			pmkid_save_to_sd(station, bssid, pmkid);
			f_mkdir("pmkid");
			FIL fil;
			if (f_open(&fil, "pmkid/last_capture.pcap", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK)
			{
				UINT bw = 0;
				f_write(&fil, pcap, total, &bw);
				f_close(&fil);
			}
			wifi_show_message("PMKID Grab", "PMKID + PCAP saved", "pmkid/captures.22000");
		}
		else
		{
			wifi_show_message("PMKID Grab", "Invalid capture", NULL);
		}
	}
	else if (complete)
	{
		wifi_show_message("PMKID Grab", "Capture too large", NULL);
	}
	else if (failed)
	{
		wifi_show_message("PMKID Grab", "Association failed", NULL);
	}
	else
	{
		wifi_show_message("PMKID Grab", "No PMKID received", "AP unsupported?");
	}
	free(pcap);
	rlen = 0;
	(void)m1_esp32_rpc_call(M1_ESP32_RPC_OFF_PMKID_STOP, NULL, 0,
	                        resp, sizeof(resp), &rlen, 2u);
	xQueueReset(main_q_hdl);
}

/* Target group: advance the highlighted AP to the next BSSID of the same
 * SSID (Cycle APs).  The Target scene redraws its title afterwards. */
void wifi_target_cycle(void)
{
	if (!wifi_target_valid())
		return;
	ap_view_idx = wifi_ap_cycle_next(ap_list, ap_count, ap_view_idx);
	wifi_ap_list_draw();
}


/*============================================================================*/
/*  Rickroll Beacon (themed preset SSIDs)                                    */
/*============================================================================*/

static const char *rickroll_ssids[] = {
	"We're no strangers",
	"to love",
	"You know the rules",
	"and so do I",
	"A full commitment's",
	"what I'm thinking of",
	"You wouldn't get this",
	"from any other guy",
	"I just wanna tell you",
	"how I'm feeling",
	"Gotta make you",
	"understand",
	"Never gonna give",
	"you up",
	"Never gonna let",
	"you down",
	"Never gonna run",
	"around and desert you",
	"Never gonna make",
	"you cry",
	"Never gonna say",
	"goodbye",
	"Never gonna tell",
	"a lie and hurt you",
};
#define RICKROLL_SSID_COUNT 24

void wifi_attack_rickroll(void)
{
	m1_resp_t resp;
	m1_cmd_t cmd;
	beacon_load_diag_t load_diag;
	bool use_at = wifi_use_at_transport();

	ensure_esp32_ready();

	if (use_at)
	{
		/* AT path — dag T-800: single SSID only via AT+M1BEACON */
		char at_cmd[80];
		char at_resp[64];
		snprintf(at_cmd, sizeof(at_cmd),
			"AT+M1BEACON=1,6,\"%.32s\",\"FF:FF:FF:FF:FF:FF\"\r\n",
			rickroll_ssids[0]);
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 5);
		if (strstr(at_resp, "OK") == NULL)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Rickroll");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}
		beacon_run_loop("RICKROLL", rickroll_ssids, 1, 1, true, true);
	}
	else
	{
		uint8_t total = beacon_batch_load(rickroll_ssids, RICKROLL_SSID_COUNT, &load_diag);
		if (total == 0)
		{
			beacon_load_failed_screen("Rickroll", &load_diag);
			wifi_wait_dismiss();
			return;
		}

		beacon_set_flags(0x00);

		memset(&cmd, 0, sizeof(cmd));
		cmd.magic = M1_CMD_MAGIC;
		cmd.cmd_id = CMD_BEACON_START;
		cmd.payload_len = 0;
		int spi_ret = m1_esp32_send_cmd(&cmd, &resp, SNIFF_CMD_TIMEOUT);
		if (spi_ret != 0 || resp.status != RESP_OK)
		{
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			m1_u8g2_firstpage();
			u8g2_DrawStr(&m1_u8g2, 6, 15, "Rickroll");
			u8g2_DrawStr(&m1_u8g2, 6, 30, "Start failed!");
			m1_u8g2_nextpage();
			wifi_wait_dismiss();
			return;
		}

		beacon_run_loop("RICKROLL", rickroll_ssids, RICKROLL_SSID_COUNT, total, true, false);
	}
}

/*==========================================================================*/
/* WiFi clock sync and connection-state compatibility API.                 */
/*==========================================================================*/

#ifdef M1_APP_WIFI_CONNECT_ENABLE

bool wifi_is_connected(void)
{
	return s_wifi_connection_state == WIFI_BOOT_CONNECTED;
}

bool wifi_refresh_connection_state(void)
{
	if (m1_esp32_active_transport() != ESP32_TRANSPORT_RPC)
		return wifi_is_connected();

	m1_esp32_rpc_foreground_acquire();
	if (!m1_esp32_get_init_status())
		m1_esp32_init();

	bool live_connected = false;
	m1_esp32_rpc_status_t status = m1_esp32_rpc_wifi_get_status(&live_connected, NULL);
	bool cached = wifi_is_connected();
	bool resolved = wifi_boot_resolve_connection(cached, status == M1_ESP32_RPC_OK,
	                                             live_connected);
	if (status == M1_ESP32_RPC_OK)
	{
		if (!resolved)
			memset(s_wifi_stub_ssid, 0, sizeof(s_wifi_stub_ssid));
		wifi_set_connection_active(resolved);
	}
	m1_esp32_rpc_foreground_release();
	return resolved;
}

const char *wifi_get_connected_ssid(void)
{
	return s_wifi_stub_ssid;
}

wifi_boot_connect_state_t wifi_boot_connect_state_get(void)
{
	return (wifi_boot_connect_state_t)s_wifi_connection_state;
}

uint8_t wifi_sync_rtc(void)
{
	static char ntp_buf[256];
	clock_time_t ct;
	m1_time_t    mt;
	uint32_t start_ms;
	bool first_poll;

	if (!wifi_is_connected())
		return 1;

	/* brain CD3 (binary M1_RPC): use SYS_SNTP_SYNC opcode.
	 * The brain can wait 5 s for each NTP response. Allow two attempts with
	 * transport margin instead of timing out the RPC before the first reply. */
	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		start_ms  = HAL_GetTick();
		first_poll = true;
		while ((HAL_GetTick() - start_ms) < WIFI_SNTP_SYNC_TIMEOUT_MS)
		{
			if (!first_poll)
				vTaskDelay(pdMS_TO_TICKS(500));
			first_poll = false;
			m1_wdt_reset();

			m1_esp32_rpc_utctime_t utc;
			if (m1_esp32_rpc_sntp_sync(&utc) == M1_ESP32_RPC_OK)
			{
				mt.year    = utc.year;
				mt.month   = utc.month;
				mt.day     = utc.day;
				mt.hour    = utc.hour;
				mt.minute  = utc.minute;
				mt.second  = utc.second;
				mt.weekday = utc.weekday;
				m1_set_datetime(&mt);
				return 0;
			}
		}
		return 3;  /* Timeout waiting for SNTP sync */
	}

	/* AT firmware: send SNTP config, then poll for time.
	 * Binary SPI (SiN360) does not yet support NTP — return silently. */
	if (!wifi_use_at_transport())
		return 1;

	/* Configure SNTP — enable, UTC timezone, two NTP servers */
	memset(ntp_buf, 0, sizeof(ntp_buf));
	(void)spi_AT_send_recv(
		"AT+CIPSNTPCFG=1,0,\"pool.ntp.org\",\"time.google.com\"\r\n",
		ntp_buf, sizeof(ntp_buf), 3);
	if (!strstr(ntp_buf, "OK"))
		return 2;

	/* Poll AT+CIPSNTPTIME? until a valid (non-1970) time is returned.
	 * Mirrors the ssl_ensure_configured() pattern in m1_http_client.c. */
	start_ms = HAL_GetTick();
	first_poll = true;
	while ((HAL_GetTick() - start_ms) < 5000u)
	{
		if (!first_poll)
			vTaskDelay(pdMS_TO_TICKS(500));
		first_poll = false;
		m1_wdt_reset();

		memset(ntp_buf, 0, sizeof(ntp_buf));
		(void)spi_AT_send_recv("AT+CIPSNTPTIME?\r\n",
		                        ntp_buf, sizeof(ntp_buf), 2);

		if (wifi_ntp_parse_time(ntp_buf, &ct))
		{
			/* clock_time_t and m1_time_t have identical layout */
			mt.year    = ct.year;
			mt.month   = ct.month;
			mt.day     = ct.day;
			mt.hour    = ct.hour;
			mt.minute  = ct.minute;
			mt.second  = ct.second;
			mt.weekday = ct.weekday;
			m1_set_datetime(&mt);
			return 0;
		}
	}

	return 3;  /* Timeout waiting for SNTP sync */
}

void wifi_ntp_background_sync(void)
{
	/* Attempt a single NTP sync if connected, throttled to once per 30 minutes.
	 * Called from periodic tasks; result is ignored. */
	static uint32_t s_last_ntp_tick = 0;
	uint32_t now = HAL_GetTick();

	if (!wifi_is_connected())
		return;

	/* 30 min = 1 800 000 ms.  On the very first call s_last_ntp_tick == 0 so
	 * the subtraction wraps correctly and the condition is always true. */
	if ((now - s_last_ntp_tick) < 1800000UL)
		return;

	s_last_ntp_tick = now;
	(void)wifi_sync_rtc();
}

/*============================================================================*/
/*
 * Connect to a network using stored credentials (no password prompt).
 * Called from wifi_saved_networks() when user selects a saved entry.
 *
 * Dispatches to the correct transport based on the detected ESP32 firmware:
 *   - AT firmware (dag/T-800, bedge117): uses AT+CWJAP text command via
 *     spi_AT_send_recv(), mirroring the wifi_connect_selected_ap() AT path.
 *   - Binary SPI firmware (SiN360): uses CMD_WIFI_JOIN binary command.
 *
 * Credentials are stored on the SD card and are therefore portable across
 * all ESP32 firmware variants.
 */
/*============================================================================*/
static bool wifi_connect_from_saved(const wifi_credential_t *cred,
                                    bool show_status,
                                    bool sync_clock)
{
	m1_cmd_t cmd;
	m1_resp_t resp;
	char line[26];
	uint8_t ssid_len;
	uint8_t pass_len;
	int ret;

	if (cred == NULL || !cred->valid || cred->ssid[0] == '\0')
		return false;

	ssid_len = (uint8_t)strnlen(cred->ssid, 32);
	pass_len = (uint8_t)strnlen(cred->password, WIFI_JOIN_PASS_MAX);

	if ((uint16_t)2 + ssid_len + pass_len > M1_MAX_CMD_PAYLOAD)
	{
		if (show_status)
			wifi_show_message("Connect", "Credentials too long", NULL);
		return false;
	}

	ensure_esp32_ready_with_status(show_status);

	if (m1_esp32_lifecycle_at_task_required(m1_esp32_active_transport()) &&
	    !get_esp32_main_init_status())
		esp32_main_init();

	/* ---- brain CD3 M1_RPC path ---- */
	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		if (show_status)
			wifi_draw_message("Connect", "Connecting...", cred->ssid);
		uint32_t assigned_ip = 0u;
		m1_esp32_rpc_status_t st =
		    m1_esp32_rpc_wifi_connect(cred->ssid, cred->password, &assigned_ip);
		if (st != M1_ESP32_RPC_OK)
		{
			if (show_status)
				wifi_show_message("Connect", "Connect failed", "Check password");
			return false;
		}
		if (!wifi_wait_rpc_connected(cred->ssid, &assigned_ip))
		{
			if (show_status)
				wifi_show_message("Connect", "Connect failed", "Association timeout");
			return false;
		}
		wifi_set_connected_state(cred->ssid);
		if (show_status)
			wifi_show_message("Connect", "Connected!", cred->ssid);
		if (sync_clock)
			wifi_sync_rtc();
		return true;
	}

	/* ---- AT firmware path (dag/T-800, bedge117) ---- */
	if (wifi_use_at_transport())
	{
		static char at_resp[512];
		char at_cmd[256];
		char ssid_esc[65];
		char pass_esc[127];
		bool got_ip;

		at_escape_str(cred->ssid, ssid_esc, sizeof(ssid_esc));
		at_escape_str(cred->password, pass_esc, sizeof(pass_esc));

		snprintf(at_cmd, sizeof(at_cmd),
		         "AT+CWJAP=\"%s\",\"%s\"\r\n",
		         ssid_esc, pass_esc);

		if (show_status)
			wifi_draw_message("Connect", "Connecting...", cred->ssid);
		memset(at_resp, 0, sizeof(at_resp));
		(void)spi_AT_send_recv(at_cmd, at_resp, sizeof(at_resp), 20);

		bool timeout_or_senderr = (strstr(at_resp, "TIMEOUT(") != NULL) ||
		                         (strstr(at_resp, "SEND_ERR=") != NULL);
		bool has_error = (strstr(at_resp, "ERROR") != NULL);
		bool has_fail  = (strstr(at_resp, "FAIL") != NULL) || has_error || timeout_or_senderr;
		const char *reason = "Check password";
		if (timeout_or_senderr) reason = "ESP32 no response";
		else if (has_error)    reason = "AT error";

		got_ip = strstr(at_resp, "WIFI GOT IP") != NULL;
		if (!got_ip || has_fail)
		{
			if (show_status)
				wifi_show_message("Connect", "Connect failed", reason);
			return false;
		}

		/* Success — update connected state */
		wifi_set_connected_state(cred->ssid);
		if (show_status)
			wifi_show_message("Connect", "Connected!", cred->ssid);
		if (sync_clock)
			wifi_sync_rtc();
		return true;
	}

	/* ---- Binary SPI path (SiN360) ---- */
	memset(&cmd, 0, sizeof(cmd));
	cmd.magic = M1_CMD_MAGIC;
	cmd.cmd_id = CMD_WIFI_JOIN;
	cmd.payload[0] = ssid_len;
	cmd.payload[1] = pass_len;
	memcpy(&cmd.payload[2], cred->ssid, ssid_len);
	memcpy(&cmd.payload[2 + ssid_len], cred->password, pass_len);
	cmd.payload_len = 2 + ssid_len + pass_len;

	if (show_status)
		wifi_draw_message("Connect", "Connecting...", cred->ssid);
	ret = m1_esp32_send_cmd(&cmd, &resp, 10000);
	if (ret != 0 || resp.status == RESP_ERR)
	{
		if (show_status)
			wifi_show_message("Connect", "Connect failed", "Check password");
		return false;
	}

	if (resp.status == RESP_BUSY)
	{
		if (show_status)
			wifi_show_progress_message("Connect", "Connecting...", "Check status");
		return false;
	}

	/* Success — update connected state */
	wifi_set_connected_state(cred->ssid);

	if (show_status && resp.payload_len >= 2)
	{
		snprintf(line, sizeof(line), "CH:%d RSSI:%ddBm",
			resp.payload[0], (int8_t)resp.payload[1]);
		wifi_show_message("Connect", "Connected!", line);
	}
	else if (show_status)
	{
		wifi_show_message("Connect", "Connected!", cred->ssid);
	}

	if (sync_clock)
		wifi_sync_rtc();
	return true;
}

/*============================================================================*/
/*
 * Saved Networks — browse, connect to, or delete encrypted WiFi credentials.
 */
/*============================================================================*/
wifi_boot_config_t wifi_boot_config_get(void)
{
	wifi_boot_config_t config;
	taskENTER_CRITICAL();
	config = s_wifi_boot_config;
	taskEXIT_CRITICAL();
	return config;
}

void wifi_boot_config_set(wifi_boot_config_t config)
{
	taskENTER_CRITICAL();
	s_wifi_boot_config = config;
	taskEXIT_CRITICAL();
}

static void wifi_auto_connect_notify_menu(S_M1_Q_Event_Type_t event_type)
{
	S_M1_Main_Q_t q_item = {0};
	q_item.q_evt_type = event_type;
	configASSERT(main_q_hdl != NULL);
	configASSERT(xQueueSend(main_q_hdl, &q_item, portMAX_DELAY) == pdTRUE);
}

static void wifi_auto_connect_mark_failed(void)
{
	taskENTER_CRITICAL();
	if (s_wifi_connection_state == WIFI_BOOT_CONNECTING)
		s_wifi_connection_state = WIFI_BOOT_CONNECT_FAILED;
	taskEXIT_CRITICAL();
}

static void wifi_auto_connect_task(void *param)
{
	wifi_credential_t creds[WIFI_CRED_MAX_STORED];
	wifi_boot_config_t config;
	uint8_t count;
	uint8_t index;

	(void)param;
	config = wifi_boot_config_get();
	count = wifi_cred_load_all(creds, WIFI_CRED_MAX_STORED);
	if (!wifi_boot_config_target(&config, count, &index))
	{
		wifi_auto_connect_mark_failed();
		memset(creds, 0, sizeof(creds));
		wifi_auto_connect_notify_menu(Q_EVENT_WIFI_BOOT_CONNECT_COMPLETE);
		vTaskDelete(NULL);
		return;
	}
	m1_esp32_rpc_boot_acquire();
	bool connected = wifi_connect_from_saved(&creds[index], false, true);
	if (!connected)
		wifi_auto_connect_mark_failed();
	memset(creds, 0, sizeof(creds));
	m1_esp32_rpc_boot_release(!connected);
	wifi_auto_connect_notify_menu(Q_EVENT_WIFI_BOOT_CONNECT_COMPLETE);
	vTaskDelete(NULL);
}

void wifi_auto_connect_primary(void)
{
	wifi_boot_config_t config = wifi_boot_config_get();

	if (!config.auto_connect)
		return;

	s_wifi_connection_state = WIFI_BOOT_CONNECTING;
	if (xTaskCreate(wifi_auto_connect_task,
	                "wifi_boot_connect",
	                M1_TASK_STACK_SIZE_1024,
	                NULL,
	                TASK_PRIORITY_RUNONCE_TASK_HANDLER,
	                NULL) != pdPASS)
	{
		s_wifi_connection_state = WIFI_BOOT_CONNECT_FAILED;
		wifi_auto_connect_notify_menu(Q_EVENT_WIFI_BOOT_CONNECT_COMPLETE);
		return;
	}
	wifi_auto_connect_notify_menu(Q_EVENT_WIFI_BOOT_CONNECT_STARTED);
}

void wifi_saved_networks(void)
{
	wifi_credential_t creds[WIFI_CRED_MAX_STORED];
	uint8_t count;
	uint8_t sel = 0;
	uint8_t scroll = 0;
	bool redraw = true;
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	count = wifi_cred_load_all(creds, WIFI_CRED_MAX_STORED);

	if (count == 0)
	{
		wifi_show_message("Saved Networks", "No saved networks", "Use Scan & Connect to add");
		memset(creds, 0, sizeof(creds));
		return;
	}

	while (1)
	{
		if (redraw)
		{
			redraw = false;
			wifi_boot_config_t boot_config = wifi_boot_config_get();
			const uint8_t item_h  = m1_menu_item_h();
			const uint8_t vis     = m1_menu_max_visible();
			const uint8_t text_ofs = item_h - 1;

			/* Keep scroll window in sync with selection */
			if (sel < scroll)
				scroll = sel;
			if (sel >= scroll + vis)
				scroll = sel - vis + 1;

			m1_u8g2_firstpage();
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
			const char *header_title = "Saved Networks";
			const char *header_hint = "RIGHT=BOOT";
			uint16_t title_width = u8g2_GetStrWidth(&m1_u8g2, header_title);
			uint16_t hint_width = u8g2_GetStrWidth(&m1_u8g2, header_hint);
			if (title_width + hint_width + 6u > M1_LCD_DISPLAY_WIDTH)
			{
				header_title = "Saved";
				header_hint = "R=BOOT";
				hint_width = u8g2_GetStrWidth(&m1_u8g2, header_hint);
			}
			u8g2_DrawStr(&m1_u8g2, 2, 9, header_title);
			u8g2_DrawStr(&m1_u8g2,
			             (uint8_t)(M1_LCD_DISPLAY_WIDTH - hint_width - 2u),
			             9, header_hint);
			u8g2_DrawHLine(&m1_u8g2, 0, 10, M1_LCD_DISPLAY_WIDTH);

			u8g2_SetFont(&m1_u8g2, m1_menu_font());
			for (uint8_t i = 0; i < vis; i++)
			{
				uint8_t idx = scroll + i;
				if (idx >= count)
					break;
				uint8_t y = (uint8_t)(M1_MENU_AREA_TOP + i * item_h);
				if (idx == sel)
				{
					u8g2_DrawRBox(&m1_u8g2, 1, y, M1_MENU_TEXT_W, item_h, 2);
					u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
				}
				u8g2_DrawStr(&m1_u8g2, 4, (uint8_t)(y + text_ofs), creds[idx].ssid);
				if (boot_config.auto_connect && boot_config.primary_index == idx)
					u8g2_DrawStr(&m1_u8g2, M1_MENU_TEXT_W - 8,
					             (uint8_t)(y + text_ofs), "P");
				if (idx == sel)
					u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			}

			/* Scrollbar — standard track + rounded handle (matches m1_scene_draw_menu) */
			if (count > vis)
			{
				uint8_t sb_area_h   = (uint8_t)(vis * item_h);
				uint8_t sb_handle_h = sb_area_h / count;
				if (sb_handle_h < 6) sb_handle_h = 6;
				uint8_t sb_travel_h = (sb_area_h > sb_handle_h) ? (sb_area_h - sb_handle_h) : 0;
				uint8_t sb_handle_y = M1_MENU_AREA_TOP;
				if (count > 1)
					sb_handle_y += (uint8_t)((uint16_t)sb_travel_h * scroll / (count - 1));
				u8g2_DrawVLine(&m1_u8g2, M1_MENU_SCROLLBAR_X + M1_MENU_SCROLLBAR_W / 2,
				               M1_MENU_AREA_TOP, sb_area_h);
				u8g2_DrawRBox(&m1_u8g2, M1_MENU_SCROLLBAR_X, sb_handle_y,
				              M1_MENU_SCROLLBAR_W, sb_handle_h, 1);
			}

			m1_u8g2_nextpage();
		}

		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE || q_item.q_evt_type != Q_EVENT_KEYPAD)
			continue;

		xQueueReceive(button_events_q_hdl, &btn, 0);

		if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			break;
		}
		else if (btn.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
		{
			if (sel > 0) { sel--; redraw = true; }
		}
		else if (btn.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
		{
			if (sel < count - 1) { sel++; redraw = true; }
		}
		else if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			/* Success returns to the scene delegate, which opens Connected Menu. */
			if (!wifi_connect_from_saved(&creds[sel], false, true))
				wifi_show_message("Connect", "Connect failed", "Check status");
			redraw = true;
		}
		else if (btn.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			wifi_boot_config_t config = wifi_boot_config_get();
			if (config.primary_index == sel && config.auto_connect)
			{
				wifi_boot_config_set_enabled(&config, false);
				wifi_show_message("WiFi on Boot", "Auto-connect off", creds[sel].ssid);
			}
			else
			{
				(void)wifi_boot_config_set_primary(&config, sel, count);
				wifi_show_message("WiFi on Boot", "Primary selected", creds[sel].ssid);
			}
			wifi_boot_config_set(config);
			settings_save_to_sd();
			redraw = true;
		}
		else if (btn.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			/* Delete with confirmation */
			uint8_t choice = m1_message_box_choice(&m1_u8g2,
			                     "Delete credential?",
			                     creds[sel].ssid, NULL,
			                     "OK\nCancel");
			if (choice == 1)
			{
				if (wifi_cred_delete(creds[sel].ssid))
				{
					wifi_boot_config_t config = wifi_boot_config_get();
					wifi_boot_config_on_delete(&config, sel);
					wifi_boot_config_set(config);
					settings_save_to_sd();
				}
				count = wifi_cred_load_all(creds, WIFI_CRED_MAX_STORED);
				if (count == 0)
				{
					xQueueReset(main_q_hdl);
					break;
				}
				if (sel >= count)
					sel = count - 1;
			}
			redraw = true;
		}
	}

	memset(creds, 0, sizeof(creds));
}

void wifi_show_status(void)
{
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	m1_u8g2_firstpage();
	u8g2_DrawStr(&m1_u8g2, 6, 12, "WiFi Status");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	if (wifi_is_connected() && s_wifi_stub_ssid[0] != '\0')
	{
		u8g2_DrawStr(&m1_u8g2, 6, 28, "Connected:");
		u8g2_DrawStr(&m1_u8g2, 6, 40, s_wifi_stub_ssid);
	}
	else
	{
		u8g2_DrawStr(&m1_u8g2, 6, 28, "Disconnected");
		u8g2_DrawStr(&m1_u8g2, 6, 40, "Use Scan & Connect to join");
	}
	m1_u8g2_nextpage();
	wifi_wait_dismiss();
}

void wifi_disconnect(void)
{
	m1_resp_t resp;

	if (m1_esp32_lifecycle_at_task_required(m1_esp32_active_transport()) &&
	    !get_esp32_main_init_status())
		esp32_main_init();

	if (m1_esp32_active_transport() == ESP32_TRANSPORT_RPC)
	{
		/* Native brain CD3 firmware */
		(void)m1_esp32_rpc_wifi_disconnect();
	}
	else if (wifi_use_at_transport())
	{
		/* AT firmware (dag/T-800, bedge117) — send AT+CWQAP */
		static char at_resp[64];
		(void)spi_AT_send_recv("AT+CWQAP\r\n", at_resp, sizeof(at_resp), 3);
	}
	else
	{
		/* Binary SPI firmware (SiN360) */
		m1_esp32_simple_cmd(CMD_WIFI_DISCONNECT, &resp, 3000);
	}

	wifi_set_connected_state(NULL);
}

bool wifi_prompt_disconnect(void)
{
	if (!wifi_is_connected())
		return true;

	const char *ssid = wifi_get_connected_ssid();
	uint8_t choice = m1_message_box_choice(&m1_u8g2,
	                     "WiFi Connected",
	                     "Disconnect to continue",
	                     (ssid && ssid[0] != '\0') ? ssid : NULL,
	                     "Discon.\nCancel");
	if (choice != 1)
		return false;

	m1_esp32_ensure_init();
	wifi_disconnect();
	return true;
}

bool wifi_require_connected(void)
{
	if (wifi_is_connected())
		return true;

	wifi_show_message("WiFi", "Join WiFi first", NULL);
	return false;
}

#endif /* M1_APP_WIFI_CONNECT_ENABLE */

bool wifi_recon_prepare(esp32_feature_id_t fid)
{
#ifdef M1_APP_WIFI_CONNECT_ENABLE
	if (fid != ESP32_FEATURE_CSI)
		return wifi_prompt_disconnect();
#else
	(void)fid;
#endif
	return true;
}
