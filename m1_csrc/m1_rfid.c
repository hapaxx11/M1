/* See COPYING.txt for license details. */

/*
*
*  m1_rfid.c
*
*  M1 RFID functions
*
* M1 Project
*
*/

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_sdcard.h"
#include "m1_rfid.h"
#include "uiView.h"
#include "m1_virtual_kb.h"
#include "m1_storage.h"
#include "m1_ring_buffer.h"
#include "m1_sdcard_man.h"
#include "res_string.h"
#include "lfrfid.h"
#include "lfrfid_file.h"
#include "lfrfid_raw_file.h"
#include "lfrfid_raw_emulate.h"
#include "cli_abort.h"
#include "lfrfid_protocol.h"
#include "t5577.h"
#include "lfrfid_protocol_fdx_b.h"
#include "rfid_t5577_password.h"
#include "m1_pet_tag.h"
#include "privateprofilestring.h"
#include "m1_file_util.h"
#include "m1_system.h"   /* m1_lcd_wake_restart_timer() for the successful-read info screen */
#include "m1_diag.h"
#include "m1_button_bar.h"
#include "m1_espnow_capture_share.h"
#include "m1_wdt_hw.h"
#include "m1_rfid_watchdog.h"
#include "bit_util.h"

#define M1_LOGDB_TAG	"RFID"

// m1_sdcard_man.h
//#define RFID_FILEPATH						"/RFID"
#define RFID_FILE_EXTENSION_TMP				"rfid" // rfh for NFC
//#define RFID_FILE_PREFIX					"rfid_" // nfc_ for NFC
//#define RFID_FILE_INFIX						"" // Not used

#define RFID_READ_MORE_OPTIONS					3
#define RFID_READ_SAVED_MORE_OPTIONS				8
#define RFID_READ_ADD_MANUALLY_MORE_OPTIONS (LFRFIDProtocolMax)

//************************** C O N S T A N T **********************************/
const char *m1_rfid_save_mode_options[] = {
	"Emulate",
	"Send to Peer",
	"Write",
	"Edit",
	"Rename",
	"Delete",
	"Info",
	"Write + Password"
};

static const char *m1_rfid_raw_save_mode_options[] = {
	"Emulate",
	"Send to Peer",
	"Rename",
	"Delete",
	"Info"
};

const char *m1_rfid_more_options[] = {
	"Save",
	"Emulate",
	"Write"
};

enum {
	VIEW_MODE_LFRFID_NONE,
	VIEW_MODE_LFRFID_READ,
	VIEW_MODE_LFRFID_READ_SUBMENU,
	VIEW_MODE_LFRFID_READ_SAVE,
	VIEW_MODE_LFRFID_READ_EMULATE,
	VIEW_MODE_LFRFID_READ_WRITE,
	VIEW_MODE_LFRFID_READ_END
};

enum {
	VIEW_MODE_LFRFID_ADDM_SUBMENU = 1,
	VIEW_MODE_LFRFID_ADDM_EDIT,
	VIEW_MODE_LFRFID_ADDM_SAVE,
	VIEW_MODE_LFRFID_ADDM_END
};

enum {
	VIEW_MODE_LFRFID_SAVED_BROWSE = 1,
	VIEW_MODE_LFRFID_SAVED_SUBMENU,
	VIEW_MODE_LFRFID_SAVED_EMULATE,
	VIEW_MODE_LFRFID_SAVED_WRITE,
	VIEW_MODE_LFRFID_SAVED_EDIT,
	VIEW_MODE_LFRFID_SAVED_RENAME,
	VIEW_MODE_LFRFID_SAVED_DELETE,
	VIEW_MODE_LFRFID_SAVED_INFO,
	VIEW_MODE_LFRFID_SAVED_END
};

//************************** S T R U C T U R E S *******************************

typedef enum
{
	RFID_READ_DISPLAY_PARAM_READING_READY = 0,
	RFID_READ_DISPLAY_PARAM_READING_COMPLETE,
	RFID_READ_DISPLAY_PARAM_READING_EOL
} S_M1_rfid_read_display_mode_t;

/***************************** V A R I A B L E S ******************************/

static S_M1_file_info *f_info = NULL;

static char lfrfid_protocol_menu_list[LFRFIDProtocolMax][24];
static char *lfrfid_protocol_menu_items[LFRFIDProtocolMax];
static uint8_t lfrfid_uiview_gui_latest_param;
S_M1_RFID_Record_t record_stat;

/* Pet Tag Scanner mode: when true, the read-complete view renders the
 * FDX-B pet-chip layout (ISO FDX-B / ID / Country / Animal) instead of the
 * generic protocol data view. */
static bool s_lfrfid_pet_scan = false;
static bool s_lfrfid_raw_selected = false;
static bool s_lfrfid_rpc_loaded = false;
static bool s_lfrfid_rpc_active = false;
static bool s_lfrfid_password_write = false;
static lfrfid_raw_header_t s_lfrfid_raw_header;
static uint32_t s_lfrfid_raw_pulse_count;

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

void rfid_125khz_read(void);
void rfid_125khz_pet_scan(void);
void rfid_125khz_saved(void);
void rfid_125khz_add_manually(void);
void rfid_125khz_utilities(void);

// ***********************************************
// rfid_125khz_read
// read
static void lfrfid_read_init(void);
static void lfrfid_read_create(uint8_t param);
static void lfrfid_read_destroy(uint8_t param);
static void lfrfid_read_update(uint8_t param);
static int lfrfid_read_message(void);
static int lfrfid_read_kp_handler(void);
// read - submenu(save,emulate,write)
static void lfrfid_read_submenu_init(void);
static void lfrfid_read_submenu_create(uint8_t param);
static void lfrfid_read_submenu_destroy(uint8_t param);
static void lfrfid_read_submenu_update(uint8_t param);
static int lfrfid_read_submenu_message(void);
static int lfrfid_read_submenu_kp_handler(void);
// read - save
static void lfrfid_read_save_init(void);
static void lfrfid_read_save_create(uint8_t param);
static void lfrfid_read_save_destroy(uint8_t param);
static void lfrfid_read_save_update(uint8_t param);
static int lfrfid_read_save_message(void);
static int lfrfid_read_save_kp_handler(void);
// read - emulate
static void lfrfid_read_emulate_init(void);
static void lfrfid_read_emulate_create(uint8_t param);
static void lfrfid_read_emulate_destroy(uint8_t param);
static void lfrfid_read_emulate_update(uint8_t param);
static int lfrfid_read_emulate_message(void);
static int lfrfid_read_emulate_kp_handler(void);
// read - write
static void lfrfid_read_write_init(void);
static void lfrfid_read_write_create(uint8_t param);
static void lfrfid_read_write_destroy(uint8_t param);
static void lfrfid_read_write_update(uint8_t param);
static int lfrfid_read_write_message(void);
static int lfrfid_read_write_kp_handler(void);

// ***********************************************
// rfid_125khz_saved
// save - browser
static void lfrfid_saved_browse_init(void);
static void lfrfid_saved_browse_create(uint8_t param);
static void lfrfid_saved_browse_destroy(uint8_t param);
static void lfrfid_saved_browse_update(uint8_t param);
static int lfrfid_saved_browse_message(void);
static int lfrfid_saved_browse_kp_handler(void);
// save - submenu
static void lfrfid_saved_submenu_init(void);
static void lfrfid_saved_submenu_create(uint8_t param);
static void lfrfid_saved_submenu_destroy(uint8_t param);
static void lfrfid_saved_submenu_update(uint8_t param);
static int lfrfid_saved_submenu_message(void);
static int lfrfid_saved_submenu_kp_handler(void);
// save - submenu - emulate
static void lfrfid_saved_emulate_init(void);
static void lfrfid_saved_emulate_create(uint8_t param);
static void lfrfid_saved_emulate_destroy(uint8_t param);
static void lfrfid_saved_emulate_update(uint8_t param);
static int lfrfid_saved_emulate_message(void);
static int lfrfid_saved_emulate_kp_handler(void);
// save - submenu - write
static void lfrfid_saved_write_init(void);
static void lfrfid_saved_write_create(uint8_t param);
static void lfrfid_saved_write_destroy(uint8_t param);
static void lfrfid_saved_write_update(uint8_t param);
static int lfrfid_saved_write_message(void);
static int lfrfid_saved_write_kp_handler(void);
// save - submenu - edit
static void lfrfid_saved_edit_init(void);
static void lfrfid_saved_edit_create(uint8_t param);
static void lfrfid_saved_edit_destroy(uint8_t param);
static void lfrfid_saved_edit_update(uint8_t param);
static int lfrfid_saved_edit_message(void);
static int lfrfid_saved_edit_kp_handler(void);
// save - submenu - rename
static void lfrfid_saved_rename_init(void);
static void lfrfid_saved_rename_create(uint8_t param);
static void lfrfid_saved_rename_destroy(uint8_t param);
static void lfrfid_saved_rename_update(uint8_t param);
static int lfrfid_saved_rename_message(void);
static int lfrfid_saved_rename_kp_handler(void);
// save - submenu - delete
static void lfrfid_saved_delete_init(void);
static void lfrfid_saved_delete_create(uint8_t param);
static void lfrfid_saved_delete_destroy(uint8_t param);
static void lfrfid_saved_delete_update(uint8_t param);
static int lfrfid_saved_delete_message(void);
static int lfrfid_saved_delete_kp_handler(void);
// save - submenu - info
static void lfrfid_saved_info_init(void);
static void lfrfid_saved_info_create(uint8_t param);
static void lfrfid_saved_info_destroy(uint8_t param);
static void lfrfid_saved_info_update(uint8_t param);
static int lfrfid_saved_info_message(void);
static int lfrfid_saved_info_kp_handler(void);

// ***********************************************
// rfid_125khz_add_manually
// dd manually - em4100,em4100/32, em4100/16, h10301...
static void lfrfid_addm_submenu_init(void);
static void lfrfid_addm_submenu_create(uint8_t param);
static void lfrfid_addm_submenu_destroy(uint8_t param);
static void lfrfid_addm_submenu_update(uint8_t param);
static int lfrfid_addm_submenu_message(void);
static int lfrfid_addm_submenu_kp_handler(void);
// add manually - edit
static void lfrfid_addm_edit_init(void);
static void lfrfid_addm_edit_create(uint8_t param);
static void lfrfid_addm_edit_destroy(uint8_t param);
static void lfrfid_addm_edit_update(uint8_t param);
static int lfrfid_addm_edit_message(void);
static int lfrfid_addm_edit_kp_handler(void);
// add manually - save
static void lfrfid_addm_save_init(void);
static void lfrfid_addm_save_create(uint8_t param);
static void lfrfid_addm_save_destroy(uint8_t param);
static void lfrfid_addm_save_update(uint8_t param);
static int lfrfid_addm_save_message(void);
static int lfrfid_addm_save_kp_handler(void);

// ***********************************************
// sub-functions
static void lfrfid_write_screen_draw(int param, char* filename);


//************************** C O N S T A N T **********************************/

static const view_func_t view_lfrfid_read_table[] = {
	NULL,
	lfrfid_read_init,
	lfrfid_read_submenu_init,
	lfrfid_read_save_init,
	lfrfid_read_emulate_init,
	lfrfid_read_write_init,
};

static const view_func_t view_lfrfid_saved_table[] = {
	NULL,
	lfrfid_saved_browse_init,
	lfrfid_saved_submenu_init,
	lfrfid_saved_emulate_init,
	lfrfid_saved_write_init,
	lfrfid_saved_edit_init,
	lfrfid_saved_rename_init,
	lfrfid_saved_delete_init,
	lfrfid_saved_info_init,
};

static const view_func_t view_lfrfid_add_manually_table[] = {
	NULL,
	lfrfid_addm_submenu_init,
	lfrfid_addm_edit_init,
	lfrfid_addm_save_init,
};

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/


/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_protocol_make_menu_list(int protocol_idx, char *szString)
{
	const char* protocol = protocol_get_name(protocol_idx);
	const char* manufacturer = protocol_get_manufacturer(protocol_idx);

	if(manufacturer && protocol)
		sprintf(szString, "%s %s",manufacturer, protocol);
	else
		sprintf(szString, "%s", protocol);
}


/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void menu_125khz_rfid_init(void)
{
	lfrfid_Init();
	// Enable EXT_5V
	HAL_GPIO_WritePin(EN_EXT_5V_GPIO_Port, EN_EXT_5V_Pin, GPIO_PIN_SET);

} // void menu_125khz_rfid_init(void)


/*============================================================================*/
/*
 * This function will exit this sub-menu and return to the upper level menu.
 */
/*============================================================================*/
void menu_125khz_rfid_deinit(void)
{
	lfrfid_DeInit();
	// RFID_PULL output LOW (MUTE OFF - DET)
	HAL_GPIO_WritePin(RFID_PULL_GPIO_Port, RFID_PULL_Pin, GPIO_PIN_RESET);

	// Disable EXT_5V
	HAL_GPIO_WritePin(EN_EXT_5V_GPIO_Port, EN_EXT_5V_Pin, GPIO_PIN_RESET);
} // void menu_125khz_rfid_deinit(void)

bool rfid_rpc_load(const char *path)
{
	bool parsed;
	if (s_lfrfid_rpc_loaded || lfrfid_state != LFRFID_STATE_IDLE)
		return false;
	menu_125khz_rfid_init();
	parsed = lfrfid_profile_load_path(path);
	s_lfrfid_raw_selected = false;
	if (!parsed)
		s_lfrfid_raw_selected = lfrfid_raw_emulate_load(
			path, &s_lfrfid_raw_header, &s_lfrfid_raw_pulse_count);
	if (!parsed && !s_lfrfid_raw_selected)
	{
		menu_125khz_rfid_deinit();
		return false;
	}
	s_lfrfid_rpc_loaded = true;
	return true;
}

bool rfid_rpc_set_key(uint8_t protocol, const uint8_t *data, size_t data_len)
{
	if (protocol >= LFRFIDProtocolMax || !data ||
	    data_len != protocol_get_data_size(protocol) ||
	    s_lfrfid_rpc_loaded || lfrfid_state != LFRFID_STATE_IDLE)
		return false;
	menu_125khz_rfid_init();
	lfrfid_tag_info_init();
	lfrfid_tag_info.protocol = protocol;
	lfrfid_tag_info.bitrate = protocol <= LFRFIDProtocolEM4100_16 ? 64U >> protocol : 0U;
	memcpy(lfrfid_tag_info.uid, data, data_len);
	s_lfrfid_raw_selected = false;
	s_lfrfid_rpc_loaded = true;
	return true;
}

bool rfid_rpc_loaded(void)
{
	return s_lfrfid_rpc_loaded;
}

bool rfid_rpc_emulate_start(void)
{
	if (!s_lfrfid_rpc_loaded || s_lfrfid_rpc_active)
		return false;
	m1_app_send_q_message(lfrfid_q_hdl, s_lfrfid_raw_selected ?
	                      Q_EVENT_UI_LFRFID_RAW_EMULATE : Q_EVENT_UI_LFRFID_EMULATE);
	for (uint8_t i = 0; i < 100U && lfrfid_state != LFRFID_STATE_EMULATE; i++)
		vTaskDelay(1);
	if (lfrfid_state != LFRFID_STATE_EMULATE)
		return false;
	s_lfrfid_rpc_active = true;
	return true;
}

static bool rfid_write_session(bool cancelable)
{
	if (!s_lfrfid_rpc_loaded || s_lfrfid_rpc_active || s_lfrfid_raw_selected ||
	    lfrfid_state != LFRFID_STATE_IDLE)
		return false;
	m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
	for (uint8_t i = 0; i < 100U && lfrfid_state != LFRFID_STATE_WRITE; i++)
		vTaskDelay(1);
	if (lfrfid_state != LFRFID_STATE_WRITE)
		return false;

	uint32_t started = HAL_GetTick();
	if (cancelable) cli_abort_clear();
	while (lfrfid_state == LFRFID_STATE_WRITE)
	{
		m1_wdt_reset();
		if (cancelable)
		{
			S_M1_Main_Q_t q_item;
			if (cli_abort_take())
				break;
			if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE &&
			    q_item.q_evt_type == Q_EVENT_KEYPAD)
			{
				S_M1_Buttons_Status buttons;
				if (xQueueReceive(button_events_q_hdl, &buttons, 0) == pdTRUE &&
				    buttons.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
					break;
			}
		}
		else if ((uint32_t)(HAL_GetTick() - started) >= 2000U)
			break;
		vTaskDelay(pdMS_TO_TICKS(10));
	}
	if (lfrfid_state != LFRFID_STATE_IDLE)
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);
	for (uint8_t i = 0; i < 100U && lfrfid_state != LFRFID_STATE_IDLE; i++)
	{
		m1_wdt_reset();
		vTaskDelay(pdMS_TO_TICKS(10));
	}
	if (cancelable) cli_abort_clear();
	return lfrfid_state == LFRFID_STATE_IDLE;
}

bool rfid_rpc_write(void)
{
	return rfid_write_session(false);
}

bool rfid_cli_write(void)
{
	return rfid_write_session(true);
}

static int rfid_read_session(uint8_t mode, uint8_t *result, size_t capacity,
                             bool cancelable)
{
	uint32_t deadline;
	bool found;
	int length = -1;

	if (mode > LFRFID_READ_MODE_ASK_125_ONLY || result == NULL || capacity < 2U ||
	    s_lfrfid_rpc_loaded || lfrfid_state != LFRFID_STATE_IDLE)
		return -1;
	menu_125khz_rfid_init();
	lfrfid_set_read_mode((lfrfid_read_mode_t)mode);
	m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
	for (uint8_t i = 0; i < 100U &&
	     (lfrfid_state != LFRFID_STATE_READ || !lfrfid_read_active()); i++)
		vTaskDelay(1);
	if (lfrfid_state == LFRFID_STATE_READ && lfrfid_read_active())
	{
		deadline = HAL_GetTick() + 10500U;
		if (cancelable) cli_abort_clear();
		while (lfrfid_read_active())
		{
			m1_wdt_reset();
			if (cancelable)
			{
				S_M1_Main_Q_t q_item;
				if (cli_abort_take())
					break;
				if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE &&
				    q_item.q_evt_type == Q_EVENT_KEYPAD)
				{
					S_M1_Buttons_Status buttons;
					if (xQueueReceive(button_events_q_hdl, &buttons, 0) == pdTRUE &&
					    buttons.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
						break;
				}
			}
			else if ((int32_t)(HAL_GetTick() - deadline) >= 0)
				break;
			vTaskDelay(pdMS_TO_TICKS(10));
		}
		found = !lfrfid_read_active() && lfrfid_tag_info.protocol < LFRFIDProtocolMax;
		if (found)
		{
			size_t data_size = protocol_get_data_size(lfrfid_tag_info.protocol);
			if (data_size > sizeof(lfrfid_tag_info.uid) || data_size > capacity - 2U)
				data_size = sizeof(lfrfid_tag_info.uid) < capacity - 2U ?
				            sizeof(lfrfid_tag_info.uid) : capacity - 2U;
			result[0] = lfrfid_tag_info.protocol;
			result[1] = (uint8_t)data_size;
			memcpy(result + 2, lfrfid_tag_info.uid, data_size);
			length = (int)data_size + 2;
		}
		else
			length = 0;
	}
	m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);
	for (uint8_t i = 0; i < 100U && lfrfid_state != LFRFID_STATE_IDLE; i++)
	{
		m1_wdt_reset();
		vTaskDelay(pdMS_TO_TICKS(10));
	}
	menu_125khz_rfid_deinit();
	lfrfid_set_read_mode(LFRFID_READ_MODE_AUTO);
	if (cancelable) cli_abort_clear();
	return length;
}

int rfid_rpc_read(uint8_t mode, uint8_t *result, size_t capacity)
{
	return rfid_read_session(mode, result, capacity, false);
}

int rfid_cli_read(uint8_t mode, uint8_t *result, size_t capacity)
{
	return rfid_read_session(mode, result, capacity, true);
}

bool rfid_rpc_stop(void)
{
	if (!s_lfrfid_rpc_loaded || lfrfid_state == LFRFID_STATE_WRITE)
		return false;
	if (s_lfrfid_rpc_active || lfrfid_state == LFRFID_STATE_EMULATE)
		lfrfid_emulate_stop_sync();
	s_lfrfid_rpc_active = false;
	s_lfrfid_rpc_loaded = false;
	s_lfrfid_raw_selected = false;
	menu_125khz_rfid_deinit();
	return true;
}


/*============================================================================*/
/*
  * @brief  rfid_125khz_read
  * @param  None
  * @retval None
 */
/*============================================================================*/
static void rfid_125khz_read_with_mode(lfrfid_read_mode_t mode)
{
	lfrfid_set_read_mode(mode);
	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	lfrfid_uiview_gui_latest_param = 0xFF; // Initialize with an invalid parameter
	// init
	m1_uiView_functions_init(VIEW_MODE_LFRFID_READ_END, view_lfrfid_read_table);
	m1_uiView_display_switch(VIEW_MODE_LFRFID_READ, 0);

	// loop
	while( m1_uiView_q_message_process() )
	{
		;
	}
	lfrfid_set_read_mode(LFRFID_READ_MODE_AUTO);
}

void rfid_125khz_read(void)
{
	rfid_125khz_read_with_mode(LFRFID_READ_MODE_AUTO);
}

void rfid_125khz_read_ask(void)
{
	rfid_125khz_read_with_mode(LFRFID_READ_MODE_ASK_ONLY);
}

void rfid_125khz_read_psk(void)
{
	rfid_125khz_read_with_mode(LFRFID_READ_MODE_PSK_ONLY);
}



/*============================================================================*/
/*
  * @brief  rfid_125khz_pet_scan
  *
  * Pet Tag Scanner: sweeps the LF carriers and presents ISO 11784/11785 FDX-B
  * animal microchips in a pet-chip view (ID / Country / Animal).  Reuses the
  * standard read view pipeline with pet-scan rendering enabled.
  * @param  None
  * @retval None
 */
/*============================================================================*/
void rfid_125khz_pet_scan(void)
{
	s_lfrfid_pet_scan = true;

	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	lfrfid_uiview_gui_latest_param = 0xFF; // Initialize with an invalid parameter
	// init
	m1_uiView_functions_init(VIEW_MODE_LFRFID_READ_END, view_lfrfid_read_table);
	m1_uiView_display_switch(VIEW_MODE_LFRFID_READ, 0);

	// loop
	while( m1_uiView_q_message_process() )
	{
		/* The RFID read delegate blocks subfunc_handler_task for as long as
		 * the user stays in the read/pet-scan view. That task runs at
		 * TASK_PRIORITY_SUBFUNC_HANDLER (NORMAL), which is higher than the
		 * WDT task (IDLE+1), so the WDT task can be starved during continuous
		 * carrier switching. Kick the IWDG on every message processed so a
		 * 5-10 s scan does not trigger a watchdog reset. */
		m1_rfid_scan_watchdog_kick(true, m1_wdt_reset);
	}

	s_lfrfid_pet_scan = false;

} // void rfid_125khz_pet_scan(void)



/*============================================================================*/
/*
  * @brief  rfid read
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_read_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		; // Do extra tasks here if needed
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);

		m1_uiView_display_switch(VIEW_MODE_IDLE, 0);
		xQueueReset(main_q_hdl); // Reset main q before return
		return 0;
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )	// retry
	{
		// Do other things for this task, if needed
		if(record_stat==RFID_READ_DONE)
		{
			lfrfid_read_create(RFID_READ_DISPLAY_PARAM_READING_READY);
		}
	}
	else if(this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK )	// more
	{
		// Do other things for this task, if needed
		if(record_stat==RFID_READ_DONE)
			m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SUBMENU, X_MENU_UPDATE_RESET);
	}

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_create(uint8_t param)
{
	if( param==RFID_READ_DISPLAY_PARAM_READING_READY )
	{
		record_stat = RFID_READ_READING;
		m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
	}
	else if( param==RFID_READ_DISPLAY_PARAM_READING_COMPLETE )
	{
		record_stat = RFID_READ_DONE;
	}

	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

/*============================================================================*/
/*
  * @brief  Draw the Pet Tag Scanner read-complete view for an FDX-B tag.
  *
  * Renders the ISO FDX-B pet-chip layout: title, 15-digit ID
  * (country + national code), country code and animal-application flag,
  * with the standard Retry / More bottom bar.  Non-FDX-B tags fall back to a
  * short "not a pet tag" notice while still allowing Retry.
 */
/*============================================================================*/
static void lfrfid_pet_read_complete_draw(void)
{
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	m1_u8g2_firstpage(); // This call required for page drawing in mode 1

	if( lfrfid_tag_info.protocol==LFRFIDProtocolFDX_B )
	{
		uint8_t data[FDX_B_DECODED_SIZE];
		m1_pet_tag_info_t pet;
		char line[32];

		protocol_get_data(lfrfid_tag_info.protocol, data, sizeof(data));
		m1_pet_tag_decode_fdxb(data, &pet);

		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		m1_draw_text(&m1_u8g2, 2, 12,124,"ISO FDX-B", TEXT_ALIGN_LEFT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

		snprintf(line, sizeof(line), "ID: %s", pet.id_string);
		m1_draw_text(&m1_u8g2, 2, 24,124,line, TEXT_ALIGN_LEFT);

		snprintf(line, sizeof(line), "Country: %u", (unsigned)pet.country_code);
		m1_draw_text(&m1_u8g2, 2, 34,124,line, TEXT_ALIGN_LEFT);

		snprintf(line, sizeof(line), "Animal: %s", pet.animal ? "Yes" : "No");
		m1_draw_text(&m1_u8g2, 2, 44,124,line, TEXT_ALIGN_LEFT);
	}
	else
	{
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		m1_draw_text(&m1_u8g2, 2, 12,124,"Pet Scanner", TEXT_ALIGN_LEFT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		m1_draw_text(&m1_u8g2, 2, 30,124,"Not an FDX-B", TEXT_ALIGN_LEFT);
		m1_draw_text(&m1_u8g2, 2, 40,124,"pet tag", TEXT_ALIGN_LEFT);
	}

	m1_draw_bottom_bar(&m1_u8g2, arrowleft_8x8, res_string(IDS_RETRY),res_string(IDS_MORE),arrowright_8x8 );

	m1_u8g2_nextpage(); // Update display RAM
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_update(uint8_t param)
{
    if ( lfrfid_uiview_gui_latest_param==X_MENU_UPDATE_RESET )
    {
    	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_RESTORE);
    }
    lfrfid_uiview_gui_latest_param = param; // Update new param

    /* Graphic work starts here */
    m1_u8g2_firstpage(); // This call required for page drawing in mode 1

    if( param==RFID_READ_DISPLAY_PARAM_READING_READY )	// reading
    {
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_DrawXBMP(&m1_u8g2, 1, 4, 125, 24, rfid_read_125x24);

		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		m1_draw_text(&m1_u8g2, 0,40,128,res_string(IDS_READING), TEXT_ALIGN_CENTER);
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

		m1_draw_text_box(&m1_u8g2, 0,50,128,10,res_string(IDS_HOLD_CARD_), TEXT_ALIGN_CENTER);

		m1_u8g2_nextpage(); // Update display RAM
    }
    else if( param==RFID_READ_DISPLAY_PARAM_READING_COMPLETE )	// read done
    {
    	char *hex;
    	char *fc;
    	char *card_num;

    	char szString[64];

    	if( s_lfrfid_pet_scan )
    	{
    		lfrfid_pet_read_complete_draw();
    		return;
    	}

    	lfrfid_protocol_make_menu_list(lfrfid_tag_info.protocol, szString);

		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		m1_u8g2_firstpage(); // This call required for page drawing in mode 1
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		m1_draw_text(&m1_u8g2, 2, 12,124,szString, TEXT_ALIGN_LEFT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

		protocol_render_data(lfrfid_tag_info.protocol,szString);
        hex = strtok(szString,"\n");
        fc = strtok(NULL,"\n");
        card_num = strtok(NULL,"\n");

		m1_draw_text(&m1_u8g2, 2, 22,124,hex, TEXT_ALIGN_LEFT);
		m1_draw_text(&m1_u8g2, 2, 32,124,fc, TEXT_ALIGN_LEFT);
		m1_draw_text(&m1_u8g2, 2, 42,124,card_num, TEXT_ALIGN_LEFT);

		m1_draw_bottom_bar(&m1_u8g2, arrowleft_8x8, res_string(IDS_RETRY),res_string(IDS_MORE),arrowright_8x8 );

		m1_u8g2_nextpage(); // Update display RAM
    }
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_read_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_read_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
		{
			// Do other things for this task
			osDelay(100);
			m1_uiView_display_update(RFID_READ_DISPLAY_PARAM_READING_COMPLETE);

			record_stat = RFID_READ_DONE;

			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			/* Read-complete info screen is now shown: wake the backlight and
			 * restart the inactivity timer so a long scan that dimmed the
			 * display doesn't leave the result screen dark. */
			m1_lcd_wake_restart_timer();

			//m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);

		} // else if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_read_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_READ, lfrfid_read_create, lfrfid_read_update, lfrfid_read_destroy, lfrfid_read_message);
}

/*============================================================================*/
/*
  * @brief  rfid submenu
  *
  *
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_read_submenu_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	uint8_t menu_index;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_READ, RFID_READ_DISPLAY_PARAM_READING_COMPLETE);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )
	{
		// Do other things for this task, if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_READ, RFID_READ_DISPLAY_PARAM_READING_COMPLETE);
	}
	else if(this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
	{
		menu_index = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE); // Get menu index
		// Do other things for this task, if needed
		if ( menu_index==0 )
			m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SAVE, 0);
		else if ( menu_index==1 )
			m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_EMULATE, 0);
		else if ( menu_index==2 )
			m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_WRITE, 0);
	}
	else if(this_button_status.event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK )
	{
		m1_uiView_display_update(X_MENU_UPDATE_MOVE_UP);
	}
	else if(this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )
	{
		m1_uiView_display_update(X_MENU_UPDATE_MOVE_DOWN);
	}

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_submenu_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_submenu_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_submenu_update(uint8_t param)
{
	m1_gui_submenu_update(m1_rfid_more_options, RFID_READ_MORE_OPTIONS, 0, param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_read_submenu_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_read_submenu_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else
		{
			; // Do other things for this task
		} // else if ( q_item.q_evt_type==Q_EVENT_RFID_COMPLETE )
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_read_submenu_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_READ_SUBMENU, lfrfid_read_submenu_create, lfrfid_read_submenu_update, lfrfid_read_submenu_destroy, lfrfid_read_submenu_message);
}

/*============================================================================*/
/*
  * @brief  rfid save
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_read_save_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_save_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_save_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_save_update(uint8_t param)
{
	char data_buffer[64];
	BaseType_t ret;
	const uint8_t *pBitmap;

	ret = lfrfid_save_file_keyboard(data_buffer);
	if ( ret==3 ) // user escaped?
	{
		m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SUBMENU, X_MENU_UPDATE_REFRESH);
	}
	else
	{
		pBitmap = micro_sd_card_error;

		if (ret==0)
		{
			if(lfrfid_profile_save(data_buffer, &lfrfid_tag_info))
				pBitmap = nfc_saved_63_63;
		}

		m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
	}
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_read_save_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_read_save_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if(q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SUBMENU, X_MENU_UPDATE_REFRESH);
		}
	} // if (ret==pdTRUE)

	return ret_val;
}


/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_read_save_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_READ_SAVE, lfrfid_read_save_create, lfrfid_read_save_update, lfrfid_read_save_destroy, lfrfid_read_save_message);
}


/*============================================================================*/
/*
  * @brief  rfid emulate
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_read_emulate_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE_STOP);
		m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_emulate_create(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);

	m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE);

    m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_emulate_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_emulate_update(uint8_t param)
{
	char szString[24];
	const char* protocol = protocol_get_name(lfrfid_tag_info.protocol);
	strcpy(szString, protocol);

	m1_u8g2_firstpage(); // This call required for page drawing in mode 1
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 2, 8, 48, 48, nfc_emit_48x48);

	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 60, 20, 60, res_string(IDS_EMULATING), TEXT_ALIGN_LEFT);

	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	m1_draw_text(&m1_u8g2, 60, 30, 60, res_string(IDS_UNSAVED), TEXT_ALIGN_LEFT);
	m1_draw_text(&m1_u8g2, 60, 40, 60, szString, TEXT_ALIGN_LEFT);

	m1_u8g2_nextpage(); // Update display RAM
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_read_emulate_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_read_emulate_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
		{
			// Do other things for this task
			//osDelay(100);
			//m1_uiView_display_update(1);

			record_stat = RFID_READ_DONE;

			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			//m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);
		}
		else
		{
			; // Do other things for this task
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_read_emulate_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_READ_EMULATE, lfrfid_read_emulate_create, lfrfid_read_emulate_update, lfrfid_read_emulate_destroy, lfrfid_read_emulate_message);
}


/*============================================================================*/
/*
  * @brief  rfid write
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_read_write_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE_STOP);

		memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));

		m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_write_create(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	memcpy(lfrfid_tag_info_back, &lfrfid_tag_info, sizeof(LFRFID_TAG_INFO));

	lfrfid_write_count = 0;
	m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_write_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_read_write_update(uint8_t param)
{
	lfrfid_write_screen_draw(param , NULL);

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_read_write_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_read_write_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if( q_item.q_evt_type==Q_EVENT_UI_LFRFID_WRITE_DONE)
		{
			record_stat = RFID_READ_READING;
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
		}
		else if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
		{
			// Do other things for this task
			if(lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
			{
				m1_uiView_display_update(2);

				record_stat = RFID_READ_DONE;
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				return 1;
			}

			if(lfrfid_write_verify(lfrfid_tag_info_back, &lfrfid_tag_info))
			{
				m1_uiView_display_update(1);

				record_stat = RFID_READ_DONE;
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

			}
			else
			{
				// retry
				memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);	// retry
			}

		} //
		else if ( q_item.q_evt_type==Q_EVENT_UI_LFRFID_READ_TIMEOUT )
		{
			if(lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
			{
				m1_uiView_display_update(2);

				record_stat = RFID_READ_DONE;
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				return 1;
			}

			// retry
			memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
			m1_uiView_display_update(0);
		}
		else if(q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			//rfid_125khz_saved();
			m1_uiView_display_switch(VIEW_MODE_LFRFID_READ_SUBMENU, X_MENU_UPDATE_REFRESH);
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_read_write_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_READ_WRITE, lfrfid_read_write_create, lfrfid_read_write_update, lfrfid_read_write_destroy, lfrfid_read_write_message);
}


/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void rfid_125khz_saved(void)
{
	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	lfrfid_uiview_gui_latest_param = 0xFF; // Initialize with an invalid parameter
	// init
	m1_uiView_functions_init(VIEW_MODE_LFRFID_SAVED_END, view_lfrfid_saved_table);
	m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);

	// loop
	while( m1_uiView_q_message_process() )
	{
		;
	}

} // void rfid_125khz_saved(void)


/*============================================================================*/
/*
  * @brief  rfid save browser
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_browse_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		; // Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_IDLE, 0);
		xQueueReset(main_q_hdl); // Reset main q before return
		return 0;
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )	//
	{
		// Do other things for this task, if needed
		//lfrfid_read_create(0);
		//m1_uiView_display_update(0);
	}
	else if(this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK )	//
	{
		// Do other things for this task, if needed

	}

	return 1;
}


/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_browse_create(uint8_t param)
{
	m1_uiView_display_update(0);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_browse_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_browse_update(uint8_t param)
{
    if ( lfrfid_uiview_gui_latest_param==X_MENU_UPDATE_RESET )
    {
    	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_RESTORE);
    }
	lfrfid_uiview_gui_latest_param = param; // Update new param

	do
	{
		f_info = storage_browse("0:/RFID");
		if ( f_info->file_is_selected )
		{
			strncpy(lfrfid_tag_info.filepath, f_info->dir_name, sizeof(lfrfid_tag_info.filepath) - 1);
			lfrfid_tag_info.filepath[sizeof(lfrfid_tag_info.filepath) - 1] = '\0';
			strncpy(lfrfid_tag_info.filename, f_info->file_name, sizeof(lfrfid_tag_info.filename) - 1);
			lfrfid_tag_info.filename[sizeof(lfrfid_tag_info.filename) - 1] = '\0';

			s_lfrfid_raw_selected = false;
			if(lfrfid_profile_load(f_info, RFID_FILE_EXTENSION_TMP))
			{
				m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_RESET);
				lfrfid_uiview_gui_latest_param = X_MENU_UPDATE_RESET; // Update new param
			}
			else
			{
				char path[192];
				fu_path_combine(path, sizeof(path), f_info->dir_name, f_info->file_name);
				if (lfrfid_raw_emulate_load(path, &s_lfrfid_raw_header,
				                            &s_lfrfid_raw_pulse_count))
				{
					s_lfrfid_raw_selected = true;
					m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_RESET);
					lfrfid_uiview_gui_latest_param = X_MENU_UPDATE_RESET;
				}
				else
				{
					m1_message_box(&m1_u8g2, res_string(IDS_UNSUPPORTED_FILE_),
					               "Invalid", NULL, res_string(IDS_BACK));
					continue;
				}
			}
		} // if ( f_info->file_is_selected )
		else	// user escaped?
		{
		    m1_app_send_q_message(main_q_hdl, Q_EVENT_MENU_EXIT);
		}
	} while (0);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_browse_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_browse_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if(q_item.q_evt_type==Q_EVENT_MENU_EXIT)
		{
			m1_uiView_display_switch(VIEW_MODE_IDLE, 0);
			xQueueReset(main_q_hdl); // Reset main q before return
			return 0;
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_browse_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_BROWSE, lfrfid_saved_browse_create, lfrfid_saved_browse_update, lfrfid_saved_browse_destroy, lfrfid_saved_browse_message);
}


static bool lfrfid_saved_password_write_confirm(void)
{
	char first[M1_VIRTUAL_KB_INPUT_MAX + 1] = "";
	char second[M1_VIRTUAL_KB_INPUT_MAX + 1] = "";
	uint32_t password, confirmation;
	if (!m1_vkb_get_filename("New 8 hex password:", "", first)) return false;
	if (!rfid_t5577_password_parse(first, &password))
	{
		m1_message_box(&m1_u8g2, "T5577 Password", "Use exactly 8 hex digits",
		               "No tag was changed", "BACK to return");
		return false;
	}
	if (!m1_vkb_get_filename("Confirm password:", "", second)) return false;
	if (!rfid_t5577_password_parse(second, &confirmation) || confirmation != password)
	{
		m1_message_box(&m1_u8g2, "T5577 Password", "Passwords do not match",
		               "No tag was changed", "BACK to return");
		return false;
	}

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, "Write + set password?");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 28, "Tag must be unprotected");
	char password_line[32];
	snprintf(password_line, sizeof(password_line), "Password: %08lX",
	         (unsigned long)password);
	u8g2_DrawStr(&m1_u8g2, 4, 42, password_line);
	m1_button_bar_draw(arrowleft_8x8, "Cancel", ok_circle_8x8, "Write", NULL, NULL);
	m1_u8g2_nextpage();

	for (;;) {
		S_M1_Main_Q_t q_item;
		S_M1_Buttons_Status bs;
		if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
		    q_item.q_evt_type != Q_EVENT_KEYPAD ||
		    xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
			continue;
		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
			xQueueReset(main_q_hdl);
			return false;
		}
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK ||
		    bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK) {
			lfrfid_write_password = password;
			xQueueReset(main_q_hdl);
			return true;
		}
	}
}

/*============================================================================*/
/*
  * @brief  rfid save submenu
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_submenu_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	uint8_t menu_index, view_id;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
	{
		menu_index = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE); // Get menu index
		if (s_lfrfid_raw_selected)
		{
			static const uint8_t raw_actions[] = {0, 1, 4, 5, 6};
			if (menu_index >= sizeof(raw_actions)) return 1;
			menu_index = raw_actions[menu_index];
		}
		// Do other things for this task, if needed
		view_id = 0xFF;
		switch (menu_index)
		{
			case 0:
				view_id = VIEW_MODE_LFRFID_SAVED_EMULATE;
				break;

			case 1:
			{
				char path[160];
				fu_path_combine(path, sizeof(path),
					lfrfid_tag_info.filepath, lfrfid_tag_info.filename);
				m1_espnow_capture_share_send_path(path);
				m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
				break;
			}

			case 2:
				s_lfrfid_password_write = false;
				view_id = VIEW_MODE_LFRFID_SAVED_WRITE;
				break;

			case 3:
				view_id = VIEW_MODE_LFRFID_SAVED_EDIT;
				break;

			case 4:
				view_id = VIEW_MODE_LFRFID_SAVED_RENAME;
				break;

			case 5:
				view_id = VIEW_MODE_LFRFID_SAVED_DELETE;
				break;

			case 6:
				view_id = VIEW_MODE_LFRFID_SAVED_INFO;
				break;

			case 7:
				if (lfrfid_saved_password_write_confirm()) {
					s_lfrfid_password_write = true;
					view_id = VIEW_MODE_LFRFID_SAVED_WRITE;
				} else {
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
				}
				break;

			default:
				break;
		} // switch (menu_index)
		if (view_id != 0xFF)
		{
			m1_uiView_display_switch(view_id, 0);
		}
	} // else if(this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK )
	{
		m1_uiView_display_update(X_MENU_UPDATE_MOVE_UP);
	}
	else if(this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )
	{
		m1_uiView_display_update(X_MENU_UPDATE_MOVE_DOWN);
	}

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_submenu_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_submenu_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_submenu_update(uint8_t param)
{
	if (s_lfrfid_raw_selected)
		m1_gui_submenu_update(m1_rfid_raw_save_mode_options,
		                      sizeof(m1_rfid_raw_save_mode_options) / sizeof(m1_rfid_raw_save_mode_options[0]),
		                      0, param);
	else
		m1_gui_submenu_update(m1_rfid_save_mode_options, RFID_READ_SAVED_MORE_OPTIONS, 0, param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_submenu_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_submenu_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else
		{
			; // Do other things for this task
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_submenu_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_SUBMENU, lfrfid_saved_submenu_create, lfrfid_saved_submenu_update, lfrfid_saved_submenu_destroy, lfrfid_saved_submenu_message);
}

/*============================================================================*/
/*
  * @brief  rfid emulate
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_emulate_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE_STOP);
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_emulate_create(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(lfrfid_q_hdl,
	                      s_lfrfid_raw_selected ? Q_EVENT_UI_LFRFID_RAW_EMULATE : Q_EVENT_UI_LFRFID_EMULATE);

    m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_emulate_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_emulate_update(uint8_t param)
{
	char szString[32];
	const char* protocol = s_lfrfid_raw_selected ? "RAW RFID" : protocol_get_name(lfrfid_tag_info.protocol);
	if (protocol) strcpy(szString, protocol);

	m1_u8g2_firstpage(); // This call required for page drawing in mode 1
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 2, 8, 48, 48, nfc_emit_48x48);

	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 60, 20, 50, res_string(IDS_EMULATING), TEXT_ALIGN_CENTER);

	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	fu_get_filename_without_ext(lfrfid_tag_info.filename, szString, sizeof(szString));
	m1_draw_text_box(&m1_u8g2, 60,30, 60, 10, szString, TEXT_ALIGN_LEFT);

	m1_u8g2_nextpage(); // Update display RAM
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_emulate_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_emulate_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else
		{
			; // Do other things for this task
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_emulate_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_EMULATE, lfrfid_saved_emulate_create, lfrfid_saved_emulate_update, lfrfid_saved_emulate_destroy, lfrfid_saved_emulate_message);
}

/*============================================================================*/
/*
  * @brief  rfid write
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_write_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE_STOP);
		memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));

		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_write_request(void)
{
	m1_app_send_q_message(lfrfid_q_hdl,
	                      s_lfrfid_password_write ? Q_EVENT_UI_LFRFID_WRITE_PASSWORD : Q_EVENT_UI_LFRFID_WRITE);
}

static void lfrfid_saved_write_create(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);

	memcpy(lfrfid_tag_info_back, &lfrfid_tag_info, sizeof(LFRFID_TAG_INFO));
	lfrfid_write_count = 0;
	lfrfid_saved_write_request();

	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_write_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_write_update(uint8_t param)
{
	lfrfid_write_screen_draw(param, lfrfid_tag_info.filename);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_write_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_write_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if( q_item.q_evt_type==Q_EVENT_UI_LFRFID_WRITE_DONE)
		{
			record_stat = RFID_READ_READING;
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
		}
		else if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
		{
			// Do other things for this task
			if(lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
			{
				m1_uiView_display_update(2);

				record_stat = RFID_READ_DONE;
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				return 1;
			}

			if(lfrfid_write_verify(lfrfid_tag_info_back, &lfrfid_tag_info))
			{
				m1_uiView_display_update(1);

				record_stat = RFID_READ_DONE;
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

			}
			else
			{
				memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
				lfrfid_saved_write_request();
			}

		} // else if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
		else if ( q_item.q_evt_type==Q_EVENT_UI_LFRFID_READ_TIMEOUT )
		{
			if(lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
			{
				m1_uiView_display_update(2);

				record_stat = RFID_READ_DONE;
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				return 1;
			}

			memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
			lfrfid_saved_write_request();
			m1_uiView_display_update(0);
		} // else if ( q_item.q_evt_type==Q_EVENT_UI_LFRFID_READ_TIMEOUT )
		else if(q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			//rfid_125khz_saved();
			m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		}
		
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_write_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_WRITE, lfrfid_saved_write_create, lfrfid_saved_write_update, lfrfid_saved_write_destroy, lfrfid_saved_write_message);
}

/*============================================================================*/
/*
  * @brief  rfid save-edit
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_edit_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_edit_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_edit_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_edit_update(uint8_t param)
{
	char data_buffer[192];
	uint8_t data_size;
	uint8_t val;
	const uint8_t *pBitmap;

	data_size = protocol_get_data_size(lfrfid_tag_info.protocol);

	memset(data_buffer,0,sizeof(data_buffer));

	m1_byte_to_hextext(lfrfid_tag_info.uid, data_size, data_buffer);

	// escape : val=0,
    val = m1_vkbs_get_data((char*)res_string(IDS_ENTER_HEX_DATA), data_buffer);

    if(val)
    {
		memset(lfrfid_tag_info.uid,0, sizeof(lfrfid_tag_info.uid));
		m1_strtob_with_base(data_buffer, lfrfid_tag_info.uid, sizeof(lfrfid_tag_info.uid), 16);

		fu_path_combine(data_buffer, sizeof(data_buffer),lfrfid_tag_info.filepath , lfrfid_tag_info.filename);

		pBitmap = micro_sd_card_error;
		if(lfrfid_profile_save(data_buffer, &lfrfid_tag_info))
			pBitmap = nfc_saved_63_63;

		m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
		//vTaskDelay(2000);
		//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
    }
    else // escape
    	m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_edit_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_edit_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if ( q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
			m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_edit_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_EDIT, lfrfid_saved_edit_create, lfrfid_saved_edit_update, lfrfid_saved_edit_destroy, lfrfid_saved_edit_message);
}

/*============================================================================*/
/*
  * @brief  rfid save
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_rename_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_rename_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_rename_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_rename_update(uint8_t param)
{
	char new_file[192];
	char old_file[192];
	BaseType_t ret;
	const uint8_t *pBitmap;

	ret = lfrfid_save_file_keyboard(new_file);
	if ( ret==3 ) // user escaped?
	{
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
	}
	else
	{
		pBitmap = micro_sd_card_error;

		if (ret==0)
		{
			fu_path_combine(old_file, sizeof(old_file), lfrfid_tag_info.filepath, lfrfid_tag_info.filename);
			if(f_rename(old_file,new_file)==FR_OK)
			{
				pBitmap = nfc_saved_63_63;
				fu_get_directory_path(new_file, lfrfid_tag_info.filepath, sizeof(lfrfid_tag_info.filepath));
				const char *pbuff = fu_get_filename(new_file);
				strncpy(lfrfid_tag_info.filename, pbuff, sizeof(lfrfid_tag_info.filename));
			}
		}

		m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
		//vTaskDelay(2000);
		//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
	}
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_rename_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_rename_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if ( q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
			m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_rename_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_RENAME, lfrfid_saved_rename_create, lfrfid_saved_rename_update, lfrfid_saved_rename_destroy, lfrfid_saved_rename_message);
}

/*============================================================================*/
/*
  * @brief  rfid save-delete
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_delete_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )
	{
		// Do other things for this task, if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
	}
	else if(this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK )
	{
		// Do other things for this task, if needed
		char file_path[192];
		fu_path_combine(file_path, sizeof(file_path), lfrfid_tag_info.filepath, lfrfid_tag_info.filename);
		m1_fb_delete_file(file_path);

		m1_uiView_display_update(1);
		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
		//vTaskDelay(2000);
		//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
	}

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_delete_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_delete_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_delete_update(uint8_t param)
{
	char *hex;
	char szString[64];

	m1_u8g2_firstpage(); // This call required for page drawing in mode 1

	if(param==0)
	{
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);

		//uint16_t w = u8g2_GetStrWidth(&m1_u8g2,"Delete");
		//u8g2_DrawStr(&m1_u8g2, (128-w)/2, 10, "Delete");
		m1_draw_text(&m1_u8g2, 0,10,128,res_string(IDS_DELETE), TEXT_ALIGN_CENTER);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

		strcpy(szString,res_string(IDS_NAME_));
		fu_get_filename_without_ext(lfrfid_tag_info.filename,&szString[strlen(szString)], sizeof(szString)-strlen(szString));
		m1_draw_text(&m1_u8g2, 2, 22, 120, szString, TEXT_ALIGN_LEFT);

		if (s_lfrfid_raw_selected)
		{
			m1_draw_text(&m1_u8g2, 2, 32, 120, "RAW RFID", TEXT_ALIGN_LEFT);
			snprintf(szString, sizeof(szString), "%lu pulses",
				         (unsigned long)s_lfrfid_raw_pulse_count);
			m1_draw_text(&m1_u8g2, 2, 42, 120, szString, TEXT_ALIGN_LEFT);
		}
		else
		{
			lfrfid_protocol_make_menu_list(lfrfid_tag_info.protocol, szString);
			m1_draw_text(&m1_u8g2, 2, 32, 120, szString, TEXT_ALIGN_LEFT);

			u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
			protocol_render_data(lfrfid_tag_info.protocol,szString);
			hex = strtok(szString,"\n");
			m1_draw_text(&m1_u8g2, 2, 42, 120, hex, TEXT_ALIGN_LEFT);
		}

		m1_draw_bottom_bar(&m1_u8g2, arrowleft_8x8,res_string(IDS_CANCEL), res_string(IDS_DELETE), arrowright_8x8);

		m1_u8g2_nextpage(); // Update display RAM
	}
	else if(param==1)
	{
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		m1_draw_text(&m1_u8g2, 0,10,128,res_string(IDS_DELETE), TEXT_ALIGN_CENTER);

		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		m1_draw_text_box(&m1_u8g2, 10,22,108,10,res_string(IDS_DELETE_SUCCESS), TEXT_ALIGN_CENTER);

		m1_u8g2_nextpage(); // Update display RAM
	}
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_delete_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_delete_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if ( q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
			m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_delete_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_DELETE, lfrfid_saved_delete_create, lfrfid_saved_delete_update, lfrfid_saved_delete_destroy, lfrfid_saved_delete_message);
}

/*============================================================================*/
/*
  * @brief  rfid save-info
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_saved_info_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_info_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_info_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_saved_info_update(uint8_t param)
{
	char *hex;
	char *fc;
	char *card_num;

	char szString[64];

	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	m1_u8g2_firstpage(); // This call required for page drawing in mode 1

	strcpy(szString,res_string(IDS_NAME_));
	fu_get_filename_without_ext(lfrfid_tag_info.filename,&szString[strlen(szString)], sizeof(szString)-strlen(szString));
	m1_draw_text(&m1_u8g2, 2, 10, 124, szString, TEXT_ALIGN_LEFT);

	if (s_lfrfid_raw_selected)
	{
		unsigned long frequency = (unsigned long)(s_lfrfid_raw_header.frequency + 0.5f);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		m1_draw_text(&m1_u8g2, 2, 22, 124, "RAW RFID", TEXT_ALIGN_LEFT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		snprintf(szString, sizeof(szString), "Freq: %lu.%03lu kHz",
		         frequency / 1000UL, frequency % 1000UL);
		m1_draw_text(&m1_u8g2, 2, 32, 124, szString, TEXT_ALIGN_LEFT);
		snprintf(szString, sizeof(szString), "Duty: %lu%%",
		         (unsigned long)(s_lfrfid_raw_header.duty_cycle * 100.0f + 0.5f));
		m1_draw_text(&m1_u8g2, 2, 42, 124, szString, TEXT_ALIGN_LEFT);
		snprintf(szString, sizeof(szString), "Pulses: %lu",
		         (unsigned long)s_lfrfid_raw_pulse_count);
		m1_draw_text(&m1_u8g2, 2, 52, 124, szString, TEXT_ALIGN_LEFT);
		m1_u8g2_nextpage();
		return;
	}

	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	lfrfid_protocol_make_menu_list(lfrfid_tag_info.protocol, szString);
	m1_draw_text(&m1_u8g2, 2, 22,124,szString, TEXT_ALIGN_LEFT);

	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	protocol_render_data(lfrfid_tag_info.protocol,szString);
    hex = strtok(szString,"\n");
    fc = strtok(NULL,"\n");
    card_num = strtok(NULL,"\n");

	m1_draw_text(&m1_u8g2, 2, 32,124,hex, TEXT_ALIGN_LEFT);
	m1_draw_text(&m1_u8g2, 2, 42,124,fc, TEXT_ALIGN_LEFT);
	m1_draw_text(&m1_u8g2, 2, 52,124,card_num, TEXT_ALIGN_LEFT);

	m1_u8g2_nextpage(); // Update display RAM
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_saved_info_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_saved_info_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else
		{
			; // Do other things for this task
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_saved_info_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_SAVED_INFO, lfrfid_saved_info_create, lfrfid_saved_info_update, lfrfid_saved_info_destroy, lfrfid_saved_info_message);
}



/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void rfid_125khz_add_manually(void)
{
	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	lfrfid_uiview_gui_latest_param = 0xFF; // Initialize with an invalid parameter
	// init
	m1_uiView_functions_init(VIEW_MODE_LFRFID_ADDM_END, view_lfrfid_add_manually_table);
	m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_SUBMENU, X_MENU_UPDATE_RESET);

	// loop
	while( m1_uiView_q_message_process() )
	{
		;
	}

} // void rfid_125khz_add_manually(void)

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_addm_submenu_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		m1_uiView_display_switch(VIEW_MODE_IDLE, 0);
		xQueueReset(main_q_hdl); // Reset main q before return
		return 0;
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
	{
		// Do other things for this task, if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_EDIT, 0);
	}
	else if(this_button_status.event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK )
	{
		m1_uiView_display_update(X_MENU_UPDATE_MOVE_UP);
	}
	else if(this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )
	{
		m1_uiView_display_update(X_MENU_UPDATE_MOVE_DOWN);
	}

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_submenu_create(uint8_t param)
{
	for(int i=LFRFIDProtocolEM4100; i<LFRFIDProtocolMax; i++)
	{
		lfrfid_protocol_make_menu_list(i, lfrfid_protocol_menu_list[i]);
		lfrfid_protocol_menu_items[i] = lfrfid_protocol_menu_list[i];
	}
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_submenu_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_submenu_update(uint8_t param)
{
	m1_gui_submenu_update((const char **)lfrfid_protocol_menu_items, RFID_READ_ADD_MANUALLY_MORE_OPTIONS, 0, param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_addm_submenu_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_addm_submenu_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else
		{
			; // Do other things for this task
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_addm_submenu_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_ADDM_SUBMENU, lfrfid_addm_submenu_create, lfrfid_addm_submenu_update, lfrfid_addm_submenu_destroy, lfrfid_addm_submenu_message);
}

/*============================================================================*/
/*
  * @brief  rfid lfrfid_addm_edit
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_addm_edit_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
	else if(this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
	{
		// Do other things for this task, if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_SAVE, 0);
	}

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_edit_create(uint8_t param)
{
	lfrfid_tag_info.protocol = param;
    m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_edit_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_edit_update(uint8_t param)
{
	char data_buffer[192];
	uint8_t data_size;
	uint8_t val, menu_index;

	menu_index = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE); // Get menu index
	data_size = protocol_get_data_size(menu_index);

	memset(data_buffer,0,sizeof(data_buffer));

	if(param==0xFF) // addm_save -> edit
	{
		(void)hex_spaced_format(lfrfid_tag_info.uid, data_size,
		                        data_buffer, sizeof(data_buffer));
	}
	else // submenu list -> edit
	{
		(void)hex_spaced_format(NULL, data_size, data_buffer, sizeof(data_buffer));
		lfrfid_tag_info.protocol = menu_index;
	}
	// escape : val=0,
    val = m1_vkbs_get_data((char*)res_string(IDS_ENTER_HEX_DATA), data_buffer);

    if(val)
    {
		memset(lfrfid_tag_info.uid,0, sizeof(lfrfid_tag_info.uid));
		m1_strtob_with_base(data_buffer, lfrfid_tag_info.uid, sizeof(lfrfid_tag_info.uid), 16);

		m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_SAVE, 0);
    }
    else // escape
    	m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_SUBMENU, X_MENU_UPDATE_REFRESH);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_addm_edit_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_addm_edit_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else
		{
			; // Do other things for this task
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_addm_edit_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_ADDM_EDIT, lfrfid_addm_edit_create, lfrfid_addm_edit_update, lfrfid_addm_edit_destroy, lfrfid_addm_edit_message);
}

/*============================================================================*/
/*
  * @brief  rfid save
  * @param  None
  * @retval None
 */
/*============================================================================*/
static int lfrfid_addm_save_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;

	if(xQueueReceive(button_events_q_hdl, &this_button_status, 0) != pdTRUE)
		return 1;

	if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
	{
		// Do extra tasks here if needed
		m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_SUBMENU, X_MENU_UPDATE_REFRESH);
		//break; // Exit and return to the calling task (subfunc_handler_task)
	} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )

	return 1;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_save_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_save_destroy(uint8_t param)
{

}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static void lfrfid_addm_save_update(uint8_t param)
{
	char data_buffer[64];
	BaseType_t ret;
	const uint8_t *pBitmap;

	ret = lfrfid_save_file_keyboard(data_buffer);
	if ( ret==3 ) // user escaped?
	{
		m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_EDIT, 0xFF);
	}
	else
	{
		pBitmap = micro_sd_card_error;

		if (ret==0)
		{
			if(lfrfid_profile_save(data_buffer, &lfrfid_tag_info))
				pBitmap = nfc_saved_63_63;
		}

		m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);

		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
		//vTaskDelay(2000);
		//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
	}
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
static int lfrfid_addm_save_message(void)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ret_val = 1;

	ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
	if (ret==pdTRUE)
	{
		if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		{
			// Notification is only sent to this task when there's any button activity,
			// so it doesn't need to wait when reading the event from the queue
			ret_val = lfrfid_addm_save_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if(q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT)
		{
			//m1_uiView_display_switch(VIEW_MODE_LFRFID_SAVED_BROWSE, 0);
			m1_uiView_display_switch(VIEW_MODE_LFRFID_ADDM_SUBMENU, X_MENU_UPDATE_REFRESH);
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/*
  * @brief
  * @param
  * @retval
 */
/*============================================================================*/
void lfrfid_addm_save_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_LFRFID_ADDM_SAVE, lfrfid_addm_save_create, lfrfid_addm_save_update, lfrfid_addm_save_destroy, lfrfid_addm_save_message);
}

/*============================================================================*/
/* RAW ASK/PSK capture                                                        */
/*============================================================================*/
#define RFID_RAW_CAPTURE_MS       5000U
#define RFID_RAW_STREAM_BYTES     (LFR_TRIGGER_BYTES * 16U)
#define RFID_RAW_CHUNK_CAP        (LFR_BATCH_ITEMS * LFRFID_RAW_PAIR_MAX_SIZE)

static bool lfrfid_raw_write_chunk(FIL *file, const uint8_t *batch, size_t batch_size)
{
	if (!file || !batch || batch_size == 0 || batch_size % LFR_ITEM_SIZE != 0)
		return false;
	uint8_t encoded[RFID_RAW_CHUNK_CAP];
	size_t used = 0;
	const lfrfid_evt_t *events = (const lfrfid_evt_t *)batch;
	size_t count = batch_size / LFR_ITEM_SIZE;
	for (size_t i = 0; i < count; i++) {
		uint8_t pair[LFRFID_RAW_PAIR_MAX_SIZE];
		size_t pair_size;
		if (!lfrfid_raw_pair_encode(events[i].edge == LFRFID_EDGE_RISE,
		                            events[i].t_us, pair, &pair_size) ||
		    used + pair_size > sizeof(encoded))
			return false;
		memcpy(encoded + used, pair, pair_size);
		used += pair_size;
	}

	uint8_t chunk_size[4] = {
		(uint8_t)used, (uint8_t)(used >> 8),
		(uint8_t)(used >> 16), (uint8_t)(used >> 24),
	};
	return m1_fb_write_to_file(file, (const char *)chunk_size, sizeof(chunk_size)) == sizeof(chunk_size) &&
	       m1_fb_write_to_file(file, (const char *)encoded, (uint16_t)used) == used;
}

static void lfrfid_raw_capture_draw(bool psk)
{
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, psk ? "Reading RAW PSK" : "Reading RAW ASK");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 30, psk ? "62.5 kHz for 5 sec" : "125 kHz for 5 sec");
	u8g2_DrawStr(&m1_u8g2, 4, 44, "Keep tag steady");
	u8g2_DrawStr(&m1_u8g2, 4, 58, "BACK to cancel");
	m1_u8g2_nextpage();
}

static bool lfrfid_raw_capture_session(bool psk, const char *requested_path,
                                       bool continuous)
{
	bool interactive = requested_path == NULL;
	char default_name[32];
	char name[32];
	char path[96];
	if (!interactive) {
		if (strlen(requested_path) >= sizeof(path)) return false;
		strcpy(path, requested_path);
	} else {
		snprintf(default_name, sizeof(default_name), "raw_%05lu",
		         (unsigned long)(HAL_GetTick() % 100000U));
		if (!m1_vkb_get_filename("RAW capture name", default_name, name)) return false;
	}
	if (!m1_fb_check_existence("0:/RFID") && m1_fb_make_dir("0:/RFID") != 0) {
		if (interactive)
			m1_message_box(&m1_u8g2, "RAW RFID", "Cannot create folder", NULL, "BACK to return");
		return false;
	}
	if (interactive) {
		int written = snprintf(path, sizeof(path), "0:/RFID/%s.%s.rfid", name,
		                       psk ? "psk" : "ask");
		if (written < 0 || (size_t)written >= sizeof(path)) return false;
	}
	if (m1_fb_check_existence(path)) {
		if (interactive)
			m1_message_box(&m1_u8g2, "RAW RFID", "File already exists", "Choose another name", "BACK to return");
		return false;
	}

	FIL file;
	if (m1_fb_open_new_file(&file, path) != 0) {
		if (interactive)
			m1_message_box(&m1_u8g2, "RAW RFID", "Cannot open file", NULL, "BACK to return");
		return false;
	}
	const lfrfid_raw_header_t header = {
		.frequency = psk ? 62500.0f : 125000.0f,
		.duty_cycle = psk ? 0.25f : 0.5f,
		.max_buffer_size = RFID_RAW_CHUNK_CAP,
	};
	uint8_t encoded_header[LFRFID_RAW_FILE_HEADER_SIZE];
	size_t header_size = lfrfid_raw_header_encode(&header, encoded_header);
	bool error = header_size != sizeof(encoded_header) ||
		m1_fb_write_to_file(&file, (const char *)encoded_header, header_size) != header_size;

	/* 7,680 bytes of bounded heap buffering absorb PSK bursts during SD writes. */
	StreamBufferHandle_t raw_stream = xStreamBufferCreate(RFID_RAW_STREAM_BYTES, 1);
	if (!raw_stream) error = true;
	S_M1_Main_Q_t q_item;
	S_M1_Buttons_Status bs;
	while (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE) {
		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			xQueueReceive(button_events_q_hdl, &bs, 0);
	}
	bool cancelled = false;
	if (!error) {
		lfrfid_raw_capture_draw(psk);
		m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
		lfrfid_set_read_mode(psk ? LFRFID_READ_MODE_PSK_ONLY : LFRFID_READ_MODE_ASK_125_ONLY);
		lfrfid_raw_capture_attach(raw_stream);
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);

		uint32_t started = HAL_GetTick();
		if (continuous) cli_abort_clear();
		while (!error && !cancelled &&
		       (continuous || HAL_GetTick() - started < RFID_RAW_CAPTURE_MS)) {
			m1_wdt_reset();
			if (continuous && cli_abort_take()) cancelled = true;
			uint8_t batch[LFR_TRIGGER_BYTES];
			size_t count = xStreamBufferReceive(raw_stream, batch, sizeof(batch), pdMS_TO_TICKS(100));
			if (count && !lfrfid_raw_write_chunk(&file, batch, count)) error = true;
			if (lfrfid_raw_capture_overruns()) error = true;
			if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE &&
			    q_item.q_evt_type == Q_EVENT_KEYPAD &&
			    xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE &&
			    bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				cancelled = true;
		}
		m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);
		vTaskDelay(50);

		if (!cancelled) {
			uint8_t batch[LFR_TRIGGER_BYTES];
			size_t count;
			while ((count = xStreamBufferReceive(raw_stream, batch, sizeof(batch), 0)) > 0) {
				if (!lfrfid_raw_write_chunk(&file, batch, count)) error = true;
			}
		}
		if (lfrfid_raw_capture_overruns()) error = true;
	}
	if (raw_stream) {
		lfrfid_raw_capture_detach();
		if (lfrfid_sb_hdl) xStreamBufferReset(lfrfid_sb_hdl);
		vStreamBufferDelete(raw_stream);
	}
	lfrfid_set_read_mode(LFRFID_READ_MODE_AUTO);
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	if (m1_fb_close_file(&file) != 0) error = true;
	if (continuous) cli_abort_clear();
	if ((cancelled && !continuous) || error) {
		m1_fb_delete_file(path);
		if (error && interactive)
			m1_message_box(&m1_u8g2, "RAW RFID", "Capture failed",
			               lfrfid_raw_capture_overruns() ? "Capture overrun" : "SD write failed",
			               "BACK to return");
		return false;
	}
	if (interactive) {
		m1_buzzer_notification();
		m1_message_box(&m1_u8g2, "RAW RFID", psk ? "PSK capture saved" : "ASK capture saved",
		               "5 seconds recorded", "BACK to return");
	}
	return true;
}

bool rfid_raw_capture_path(const char *path, bool psk)
{
	if (!path || lfrfid_state != LFRFID_STATE_IDLE) return false;
	menu_125khz_rfid_init();
	bool ok = lfrfid_raw_capture_session(psk, path, true);
	menu_125khz_rfid_deinit();
	return ok;
}

typedef struct {
	uint32_t pulses;
	uint32_t duration_sum;
	uint32_t warnings;
	int protocol;
} rfid_raw_analysis_t;

static bool rfid_raw_analyze_pulse(bool level, uint32_t duration, void *context)
{
	rfid_raw_analysis_t *analysis = context;
	printf("%c%lu\r\n", level ? '+' : '-', (unsigned long)duration);
	analysis->pulses++;
	analysis->duration_sum += duration;
	if (duration == 0U || duration > UINT16_MAX) {
		analysis->warnings++;
		return true;
	}
	if (analysis->protocol != PROTOCOL_NO) return true;
	lfrfid_evt_t event = {.t_us = (uint16_t)duration,
	                      .edge = level ? LFRFID_EDGE_RISE : LFRFID_EDGE_FALL};
	for (uint8_t protocol = 0U; protocol < LFRFIDProtocolMax; protocol++) {
		if (lfrfid_decoder_execute(protocol, &event, 1U)) {
			analysis->protocol = protocol;
			break;
		}
	}
	return true;
}

bool rfid_raw_analyze_path(const char *path)
{
	if (!path) return false;
	FIL file;
	if (m1_fb_open_file(&file, path) != 0) return false;
	uint8_t encoded_header[LFRFID_RAW_FILE_HEADER_SIZE];
	lfrfid_raw_header_t header;
	bool ok = m1_fb_read_from_file(&file, (char *)encoded_header, sizeof(encoded_header)) ==
	          sizeof(encoded_header) &&
	          lfrfid_raw_header_decode(&header, encoded_header, sizeof(encoded_header));
	if (ok) {
		lfrfid_decoder_begin();
		lfrfid_raw_stream_t stream;
		lfrfid_raw_stream_init(&stream);
		rfid_raw_analysis_t analysis = {.protocol = PROTOCOL_NO};
		while (ok) {
			uint8_t encoded_size[4];
			uint16_t count = m1_fb_read_from_file(&file, (char *)encoded_size,
			                                      sizeof(encoded_size));
			if (count == 0U) break;
			uint32_t size = (uint32_t)encoded_size[0] | ((uint32_t)encoded_size[1] << 8U) |
			                ((uint32_t)encoded_size[2] << 16U) |
			                ((uint32_t)encoded_size[3] << 24U);
			uint8_t payload[512];
			if (count != sizeof(encoded_size) || size == 0U || size > sizeof(payload) ||
			    size > header.max_buffer_size) {
				ok = false;
				break;
			}
			if (m1_fb_read_from_file(&file, (char *)payload, (uint16_t)size) != size ||
			    !lfrfid_raw_stream_push(&stream, payload, size, rfid_raw_analyze_pulse, &analysis)) {
				ok = false;
				break;
			}
		}
		ok = ok && lfrfid_raw_stream_finish(&stream);
		printf("Pulses: %lu\r\nDuration sum: %lu\r\nWarnings: %lu\r\n",
		       (unsigned long)analysis.pulses, (unsigned long)analysis.duration_sum,
		       (unsigned long)analysis.warnings);
		printf("Frequency: %lu\r\nDuty: %lu%%\r\n",
		       (unsigned long)header.frequency, (unsigned long)(header.duty_cycle * 100.0f));
		printf("Protocol: ");
		if (analysis.protocol == PROTOCOL_NO) {
			printf("not found\r\n");
		} else {
			const char *name = protocol_get_name(analysis.protocol);
			printf("%s\r\nData: ", name ? name : "Unknown");
			uint8_t data[LFRFID_TAG_DATA_MAX_SIZE];
			uint16_t size = protocol_get_data_size(analysis.protocol);
			if (size > sizeof(data)) size = sizeof(data);
			protocol_get_data(analysis.protocol, data, size);
			for (uint16_t i = 0U; i < size; i++) printf("%02X", data[i]);
			printf("\r\n");
		}
	}
	if (m1_fb_close_file(&file) != 0) ok = false;
	return ok;
}

static void lfrfid_util_raw_ask(void)
{
	lfrfid_raw_capture_session(false, NULL, false);
}

static void lfrfid_util_raw_psk(void)
{
	lfrfid_raw_capture_session(true, NULL, false);
}

/*============================================================================*/
/* Utilities submenu options                                                  */
/*============================================================================*/
#define RFID_UTIL_OPTIONS_COUNT		11

static const char *m1_rfid_util_options[] = {
	"Clone Card",
	"Erase Tag",
	"T5577 Info",
	"RFID Fuzzer",
	"Brute Force FC",
	"Clear T5577 Password",
	"RFID Diagnostics",
	"Read ASK Only",
	"Read PSK Only",
	"Read RAW ASK",
	"Read RAW PSK"
};

static void lfrfid_util_clear_t5577_password(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	uint32_t password = 0;
	char password_text[M1_VIRTUAL_KB_INPUT_MAX + 1] = "";
	char default_password[] = "";

	if (!m1_vkb_get_filename("Enter 8 hex password:", default_password, password_text))
		return;
	if (!rfid_t5577_password_parse(password_text, &password))
	{
		m1_message_box(&m1_u8g2, "T5577 Password", "Use exactly 8 hex digits", "No tag was changed", "BACK to return");
		return;
	}

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 14, "Clear T5577 Password?");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 30, "Writes tag config and");
	u8g2_DrawStr(&m1_u8g2, 4, 40, "password block.");
	m1_button_bar_draw(arrowleft_8x8, "Cancel", ok_circle_8x8, "Clear", NULL, NULL);
	m1_u8g2_nextpage();

	for (;;)
	{
		if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
		    q_item.q_evt_type != Q_EVENT_KEYPAD)
			continue;
		if (xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
			continue;

		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			return;
		}
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK ||
		    bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			t5577_clear_password(password);
			m1_wdt_reset();
			m1_message_box(&m1_u8g2, "T5577 Password", "Clear command sent", "Re-read tag to verify", "BACK to return");
			xQueueReset(main_q_hdl);
			return;
		}
	}
}

/* Clone state machine */
typedef enum {
	CLONE_ST_READ_SOURCE = 0,
	CLONE_ST_SOURCE_FOUND,
	CLONE_ST_WRITING,
	CLONE_ST_VERIFYING
} lfrfid_clone_state_t;

/*============================================================================*/
/*  Clone Card – read source tag then write to T5577                          */
/*============================================================================*/
static void lfrfid_util_clone(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	lfrfid_clone_state_t state = CLONE_ST_READ_SOURCE;
	LFRFID_TAG_INFO source_tag;
	char szString[64];

	/* Draw initial read screen */
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 1, 4, 125, 24, rfid_read_125x24);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 0, 40, 128, "Clone Card", TEXT_ALIGN_CENTER);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	m1_draw_text_box(&m1_u8g2, 0, 50, 128, 10, res_string(IDS_HOLD_CARD_), TEXT_ALIGN_CENTER);
	m1_u8g2_nextpage();

	record_stat = RFID_READ_READING;
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &bs, 0);

			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (state == CLONE_ST_WRITING || state == CLONE_ST_VERIFYING)
				{
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE_STOP);
					memcpy(&lfrfid_tag_info, &source_tag, sizeof(LFRFID_TAG_INFO));
				}
				else if (state == CLONE_ST_READ_SOURCE)
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);

				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				xQueueReset(main_q_hdl);
				break;
			}
			else if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
					 && state == CLONE_ST_SOURCE_FOUND)
			{
				/* Start clone write */
				state = CLONE_ST_WRITING;
				memcpy(&lfrfid_tag_info, &source_tag, sizeof(LFRFID_TAG_INFO));
				memcpy(lfrfid_tag_info_back, &lfrfid_tag_info, sizeof(LFRFID_TAG_INFO));
				lfrfid_write_count = 0;
				lfrfid_write_screen_draw(0, NULL);
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
			}
			else if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK
					 && state == CLONE_ST_SOURCE_FOUND)
			{
				/* Retry read source */
				state = CLONE_ST_READ_SOURCE;
				record_stat = RFID_READ_READING;

				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_DrawXBMP(&m1_u8g2, 1, 4, 125, 24, rfid_read_125x24);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				m1_draw_text(&m1_u8g2, 0, 40, 128, "Clone Card", TEXT_ALIGN_CENTER);
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				m1_draw_text_box(&m1_u8g2, 0, 50, 128, 10, res_string(IDS_HOLD_CARD_), TEXT_ALIGN_CENTER);
				m1_u8g2_nextpage();

				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_LFRFID_TAG_DETECTED)
		{
			if (state == CLONE_ST_READ_SOURCE)
			{
				/* Source card found */
				state = CLONE_ST_SOURCE_FOUND;
				record_stat = RFID_READ_DONE;
				memcpy(&source_tag, &lfrfid_tag_info, sizeof(LFRFID_TAG_INFO));

				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

				/* Show card info */
				char hex_str[64];
				lfrfid_protocol_make_menu_list(lfrfid_tag_info.protocol, szString);
				protocol_render_data(lfrfid_tag_info.protocol, hex_str);
				char *hex = strtok(hex_str, "\n");
				char *fc  = strtok(NULL, "\n");

				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				m1_draw_text(&m1_u8g2, 2, 12, 124, szString, TEXT_ALIGN_LEFT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				if (hex) m1_draw_text(&m1_u8g2, 2, 22, 124, hex, TEXT_ALIGN_LEFT);
				if (fc)  m1_draw_text(&m1_u8g2, 2, 32, 124, fc, TEXT_ALIGN_LEFT);
				m1_draw_text_box(&m1_u8g2, 0, 42, 128, 10, "Place T5577, press OK", TEXT_ALIGN_CENTER);
				m1_button_bar_draw(arrowleft_8x8, res_string(IDS_RETRY),
				                   ok_circle_8x8, "Clone", NULL, NULL);
				m1_u8g2_nextpage();
			}
			else if (state == CLONE_ST_VERIFYING)
			{
				if (lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
				{
					lfrfid_write_screen_draw(2, NULL);
				}
				else if (lfrfid_write_verify(lfrfid_tag_info_back, &lfrfid_tag_info))
				{
					lfrfid_write_screen_draw(1, NULL);
				}
				else
				{
					/* Verify mismatch – retry write */
					memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
					lfrfid_write_screen_draw(0, NULL);
					continue;
				}
				memcpy(&lfrfid_tag_info, &source_tag, sizeof(LFRFID_TAG_INFO));
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				osDelay(2000);
				xQueueReset(main_q_hdl);
				break;
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_UI_LFRFID_WRITE_DONE)
		{
			if (state == CLONE_ST_WRITING)
			{
				/* Write finished, verify read-back */
				state = CLONE_ST_VERIFYING;
				record_stat = RFID_READ_READING;
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_UI_LFRFID_READ_TIMEOUT)
		{
			if (state == CLONE_ST_VERIFYING)
			{
				if (lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
				{
					lfrfid_write_screen_draw(2, NULL);
					memcpy(&lfrfid_tag_info, &source_tag, sizeof(LFRFID_TAG_INFO));
					m1_buzzer_notification();
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
					osDelay(2000);
					xQueueReset(main_q_hdl);
					break;
				}
				/* Retry write */
				memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
				lfrfid_write_screen_draw(0, NULL);
			}
			else if (state == CLONE_ST_READ_SOURCE)
			{
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
			}
		}
	}
}


/*============================================================================*/
/*  Erase Tag – write zeroed EM4100 to T5577                                  */
/*============================================================================*/
static void lfrfid_util_erase(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	bool writing = false;
	bool verifying = false;
	LFRFID_TAG_INFO saved_tag;

	/* Save current tag info */
	memcpy(&saved_tag, &lfrfid_tag_info, sizeof(LFRFID_TAG_INFO));

	/* Draw ready screen */
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 2, 8, 48, 48, nfc_emit_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 60, 20, 60, "Erase Tag", TEXT_ALIGN_LEFT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	m1_draw_text(&m1_u8g2, 60, 32, 60, "Place T5577", TEXT_ALIGN_LEFT);
	m1_draw_text(&m1_u8g2, 60, 42, 60, "Press OK to erase", TEXT_ALIGN_LEFT);
	m1_u8g2_nextpage();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &bs, 0);

			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (writing || verifying)
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE_STOP);

				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				memcpy(&lfrfid_tag_info, &saved_tag, sizeof(LFRFID_TAG_INFO));
				xQueueReset(main_q_hdl);
				break;
			}
			else if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK && !writing)
			{
				/* Set up blank EM4100 tag with zero UID */
				memset(&lfrfid_tag_info, 0, sizeof(LFRFID_TAG_INFO));
				lfrfid_tag_info.protocol = LFRFIDProtocolEM4100;
				/* uid is already zeroed by memset */

				memcpy(lfrfid_tag_info_back, &lfrfid_tag_info, sizeof(LFRFID_TAG_INFO));
				lfrfid_write_count = 0;
				writing = true;

				/* Draw erasing screen */
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_DrawXBMP(&m1_u8g2, 2, 8, 48, 48, nfc_emit_48x48);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				m1_draw_text(&m1_u8g2, 60, 20, 60, "Erasing...", TEXT_ALIGN_LEFT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				m1_draw_text(&m1_u8g2, 60, 32, 60, "EM4100", TEXT_ALIGN_LEFT);
				m1_draw_text(&m1_u8g2, 60, 42, 60, "00:00:00:00:00", TEXT_ALIGN_LEFT);
				m1_u8g2_nextpage();

				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_UI_LFRFID_WRITE_DONE)
		{
			if (writing && !verifying)
			{
				/* Write done, verify */
				verifying = true;
				record_stat = RFID_READ_READING;
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_LFRFID_TAG_DETECTED && verifying)
		{
			if (lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
			{
				lfrfid_write_screen_draw(2, NULL);
			}
			else if (lfrfid_write_verify(lfrfid_tag_info_back, &lfrfid_tag_info))
			{
				/* Show success */
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_DrawXBMP(&m1_u8g2, 2, 8, 48, 48, nfc_emit_48x48);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				m1_draw_text(&m1_u8g2, 60, 20, 60, "Erase Tag", TEXT_ALIGN_LEFT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				m1_draw_text(&m1_u8g2, 60, 32, 60, res_string(IDS_SUCCESS), TEXT_ALIGN_LEFT);
				m1_u8g2_nextpage();
			}
			else
			{
				/* Retry */
				memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
				verifying = false;
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
				continue;
			}
			memcpy(&lfrfid_tag_info, &saved_tag, sizeof(LFRFID_TAG_INFO));
			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			osDelay(2000);
			xQueueReset(main_q_hdl);
			break;
		}
		else if (q_item.q_evt_type == Q_EVENT_UI_LFRFID_READ_TIMEOUT && verifying)
		{
			if (lfrfid_write_count > LFRFID_WRITE_ERROR_COUNT)
			{
				lfrfid_write_screen_draw(2, NULL);
				memcpy(&lfrfid_tag_info, &saved_tag, sizeof(LFRFID_TAG_INFO));
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				osDelay(2000);
				xQueueReset(main_q_hdl);
				break;
			}
			/* Retry */
			memcpy(&lfrfid_tag_info, lfrfid_tag_info_back, sizeof(LFRFID_TAG_INFO));
			verifying = false;
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);
		}
	}
}


/*============================================================================*/
/*  T5577 Info – read tag and display protocol details                        */
/*============================================================================*/
static void lfrfid_util_t5577_info(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	bool tag_read = false;

	/* Draw reading screen */
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 1, 4, 125, 24, rfid_read_125x24);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 0, 40, 128, "T5577 Info", TEXT_ALIGN_CENTER);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	m1_draw_text_box(&m1_u8g2, 0, 50, 128, 10, res_string(IDS_HOLD_CARD_), TEXT_ALIGN_CENTER);
	m1_u8g2_nextpage();

	record_stat = RFID_READ_READING;
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &bs, 0);

			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (!tag_read)
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_STOP);
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				xQueueReset(main_q_hdl);
				break;
			}
			else if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK && tag_read)
			{
				/* Retry read */
				tag_read = false;
				record_stat = RFID_READ_READING;

				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_DrawXBMP(&m1_u8g2, 1, 4, 125, 24, rfid_read_125x24);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				m1_draw_text(&m1_u8g2, 0, 40, 128, "T5577 Info", TEXT_ALIGN_CENTER);
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				m1_draw_text_box(&m1_u8g2, 0, 50, 128, 10, res_string(IDS_HOLD_CARD_), TEXT_ALIGN_CENTER);
				m1_u8g2_nextpage();

				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_LFRFID_TAG_DETECTED && !tag_read)
		{
			tag_read = true;
			record_stat = RFID_READ_DONE;
			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

			/* Display detailed tag info */
			char szString[64];
			char hex_str[64];
			const char *mod_str;
			const char *proto_name = protocol_get_name(lfrfid_tag_info.protocol);
			const char *mfg = protocol_get_manufacturer(lfrfid_tag_info.protocol);

			/* Derive modulation from protocol */
			if (lfrfid_tag_info.protocol == LFRFIDProtocolH10301 ||
				lfrfid_tag_info.protocol == LFRFIDProtocolHIDGeneric ||
				lfrfid_tag_info.protocol == LFRFIDProtocolAWID ||
				lfrfid_tag_info.protocol == LFRFIDProtocolPyramid ||
				lfrfid_tag_info.protocol == LFRFIDProtocolParadox ||
				lfrfid_tag_info.protocol == LFRFIDProtocolIoProxXSF ||
				lfrfid_tag_info.protocol == LFRFIDProtocolFDX_A ||
				lfrfid_tag_info.protocol == LFRFIDProtocolHIDExGeneric ||
				lfrfid_tag_info.protocol == LFRFIDProtocolGallagher ||
				lfrfid_tag_info.protocol == LFRFIDProtocolGProxII)
				mod_str = "FSK2a";
			else if (lfrfid_tag_info.protocol == LFRFIDProtocolIndala26 ||
				lfrfid_tag_info.protocol == LFRFIDProtocolKeri ||
				lfrfid_tag_info.protocol == LFRFIDProtocolNexwatch)
				mod_str = "PSK1";
			else
				mod_str = "Manchester";

			m1_u8g2_firstpage();
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);

			if (mfg && proto_name)
				sprintf(szString, "%s %s", mfg, proto_name);
			else if (proto_name)
				sprintf(szString, "%s", proto_name);
			else
				strcpy(szString, "Unknown");
			m1_draw_text(&m1_u8g2, 2, 10, 124, szString, TEXT_ALIGN_LEFT);

			u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

			/* UID hex */
			sprintf(hex_str, "UID: %02X:%02X:%02X:%02X:%02X",
				lfrfid_tag_info.uid[0], lfrfid_tag_info.uid[1],
				lfrfid_tag_info.uid[2], lfrfid_tag_info.uid[3],
				lfrfid_tag_info.uid[4]);
			m1_draw_text(&m1_u8g2, 2, 22, 124, hex_str, TEXT_ALIGN_LEFT);

			/* Modulation */
			sprintf(szString, "Mod: %s", mod_str);
			m1_draw_text(&m1_u8g2, 2, 32, 124, szString, TEXT_ALIGN_LEFT);

			/* Bitrate */
			sprintf(szString, "Bitrate: RF/%d", lfrfid_tag_info.bitrate);
			m1_draw_text(&m1_u8g2, 2, 42, 124, szString, TEXT_ALIGN_LEFT);

			/* Data rendered by protocol */
			protocol_render_data(lfrfid_tag_info.protocol, hex_str);
			char *data_line = strtok(hex_str, "\n");
			strtok(NULL, "\n"); /* skip second line (FC) */
			char *card_line = strtok(NULL, "\n");
			if (data_line) m1_draw_text(&m1_u8g2, 2, 52, 124, data_line, TEXT_ALIGN_LEFT);
			if (card_line) m1_draw_text(&m1_u8g2, 2, 62, 124, card_line, TEXT_ALIGN_LEFT);

			m1_u8g2_nextpage();
		}
		else if (q_item.q_evt_type == Q_EVENT_UI_LFRFID_READ_TIMEOUT && !tag_read)
		{
			/* Timeout – restart read */
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_START_READ);
		}
	}
}


/*============================================================================*/
/*  RFID Fuzzer helpers                                                       */
/*============================================================================*/
static const char *fuzz_proto_names[] = {"EM4100", "H10301"};
static const LFRFIDProtocol fuzz_proto_ids[] = {LFRFIDProtocolEM4100, LFRFIDProtocolH10301};

static void lfrfid_fuzz_draw_setup(uint8_t proto_sel, const uint8_t uid[5],
									int8_t dir, uint16_t delay_ms)
{
	char sz[64];
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 0, 10, 128, "RFID Fuzzer", TEXT_ALIGN_CENTER);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

	sprintf(sz, "Protocol: %s", fuzz_proto_names[proto_sel]);
	m1_draw_text(&m1_u8g2, 2, 24, 124, sz, TEXT_ALIGN_LEFT);

	sprintf(sz, "Start: %02X:%02X:%02X:%02X:%02X",
		uid[0], uid[1], uid[2], uid[3], uid[4]);
	m1_draw_text(&m1_u8g2, 2, 36, 124, sz, TEXT_ALIGN_LEFT);

	sprintf(sz, "Dir: %s  Delay: %dms", dir > 0 ? "Up" : "Down", delay_ms);
	m1_draw_text(&m1_u8g2, 2, 48, 124, sz, TEXT_ALIGN_LEFT);

	m1_button_bar_draw(arrowdown_8x8, "Proto", ok_circle_8x8, "Start", arrowright_8x8, "Dir");
	m1_u8g2_nextpage();
}

static void lfrfid_fuzz_draw_running(uint8_t proto_sel, const uint8_t uid[5],
									  uint32_t count)
{
	char sz[64];
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 0, 10, 128, "RFID Fuzzer", TEXT_ALIGN_CENTER);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

	sprintf(sz, "Proto: %s", fuzz_proto_names[proto_sel]);
	m1_draw_text(&m1_u8g2, 2, 24, 124, sz, TEXT_ALIGN_LEFT);

	sprintf(sz, "UID: %02X:%02X:%02X:%02X:%02X",
		uid[0], uid[1], uid[2], uid[3], uid[4]);
	m1_draw_text(&m1_u8g2, 2, 36, 124, sz, TEXT_ALIGN_LEFT);

	sprintf(sz, "Count: %lu", (unsigned long)count);
	m1_draw_text(&m1_u8g2, 2, 48, 124, sz, TEXT_ALIGN_LEFT);


	m1_u8g2_nextpage();
}

static void lfrfid_fuzz_uid_step(uint8_t uid[5], int8_t dir)
{
	int32_t carry = dir;
	for (int i = 4; i >= 0; i--)
	{
		int32_t val = (int32_t)uid[i] + carry;
		uid[i] = (uint8_t)(val & 0xFF);
		carry = (val < 0) ? -1 : (val > 255) ? 1 : 0;
		if (carry == 0) break;
	}
}

/*============================================================================*/
/*  RFID Fuzzer – cycle through UIDs while emulating                          */
/*============================================================================*/
static void lfrfid_util_fuzzer(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	bool running = false;
	uint8_t proto_sel = 0; /* 0=EM4100, 1=H10301 */
	uint8_t fuzz_uid[5] = {0, 0, 0, 0, 1};
	uint32_t fuzz_count = 0;
	int8_t fuzz_dir = 1; /* 1=increment, -1=decrement */
	uint16_t fuzz_delay_ms = 500;

	lfrfid_fuzz_draw_setup(proto_sel, fuzz_uid, fuzz_dir, fuzz_delay_ms);

	while (1)
	{
		TickType_t wait = running ? pdMS_TO_TICKS(fuzz_delay_ms) : portMAX_DELAY;
		ret = xQueueReceive(main_q_hdl, &q_item, wait);

		if (ret == pdTRUE && q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &bs, 0);

			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (running)
				{
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE_STOP);
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				}
				xQueueReset(main_q_hdl);
				break;
			}
			else if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (!running)
				{
					/* Start fuzzing */
					running = true;
					fuzz_count = 0;

					memset(&lfrfid_tag_info, 0, sizeof(LFRFID_TAG_INFO));
					lfrfid_tag_info.protocol = fuzz_proto_ids[proto_sel];
					memcpy(lfrfid_tag_info.uid, fuzz_uid, 5);

					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE);
					lfrfid_fuzz_draw_running(proto_sel, fuzz_uid, fuzz_count);
				}
				else
				{
					/* Pause fuzzing */
					running = false;
					m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE_STOP);
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
					lfrfid_fuzz_draw_setup(proto_sel, fuzz_uid, fuzz_dir, fuzz_delay_ms);
				}
			}
			else if (!running)
			{
				if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
				{
					proto_sel = (proto_sel + 1) % 2;
					lfrfid_fuzz_draw_setup(proto_sel, fuzz_uid, fuzz_dir, fuzz_delay_ms);
				}
				else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
				{
					proto_sel = (proto_sel + 1) % 2;
					lfrfid_fuzz_draw_setup(proto_sel, fuzz_uid, fuzz_dir, fuzz_delay_ms);
				}
				else if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
				{
					fuzz_dir = -1;
					lfrfid_fuzz_draw_setup(proto_sel, fuzz_uid, fuzz_dir, fuzz_delay_ms);
				}
				else if (bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
				{
					fuzz_dir = 1;
					lfrfid_fuzz_draw_setup(proto_sel, fuzz_uid, fuzz_dir, fuzz_delay_ms);
				}
			}
		}
		else if (ret != pdTRUE && running)
		{
			/* Timeout – cycle to next UID */
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE_STOP);
			osDelay(50);

			lfrfid_fuzz_uid_step(fuzz_uid, fuzz_dir);
			fuzz_count++;

			memcpy(lfrfid_tag_info.uid, fuzz_uid, 5);
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_EMULATE);

			lfrfid_fuzz_draw_running(proto_sel, fuzz_uid, fuzz_count);
		}
	}
}


/*============================================================================*/
/*  Brute Force FC – cycle facility codes 0-255 for H10301, write to T5577   */
/*============================================================================*/
typedef enum {
	BF_ST_IDLE = 0,
	BF_ST_RUNNING,
	BF_ST_PAUSED,
	BF_ST_DONE
} bf_state_t;

static void lfrfid_bf_draw(bf_state_t state, uint16_t fc, uint16_t card_num)
{
	char sz[32];

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	m1_draw_text(&m1_u8g2, 0, 10, 128, "Brute Force FC", TEXT_ALIGN_CENTER);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);

	snprintf(sz, sizeof(sz), "Card#: %05u", card_num);
	m1_draw_text(&m1_u8g2, 2, 24, 124, sz, TEXT_ALIGN_LEFT);

	switch (state)
	{
	case BF_ST_IDLE:
		m1_draw_text(&m1_u8g2, 2, 36, 124, "U/D:Card# L/R:+/-10", TEXT_ALIGN_LEFT);
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Start", NULL, NULL);
		break;
	case BF_ST_RUNNING:
		snprintf(sz, sizeof(sz), "FC: %03u / 255", fc);
		m1_draw_text(&m1_u8g2, 2, 36, 124, sz, TEXT_ALIGN_LEFT);
		/* Progress bar */
		u8g2_DrawFrame(&m1_u8g2, 4, 42, 120, 8);
		u8g2_DrawBox(&m1_u8g2, 5, 43, (uint8_t)((fc * 118) / 255), 6);
		break;
	case BF_ST_PAUSED:
		snprintf(sz, sizeof(sz), "Paused at FC: %03u", fc);
		m1_draw_text(&m1_u8g2, 2, 36, 124, sz, TEXT_ALIGN_LEFT);
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Resume", NULL, NULL);
		break;
	case BF_ST_DONE:
		m1_draw_text(&m1_u8g2, 2, 36, 124, "All 256 FCs written!", TEXT_ALIGN_LEFT);
		break;
	}
	m1_u8g2_nextpage();
}

static void lfrfid_util_brute_force_fc(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	bf_state_t state = BF_ST_IDLE;
	uint16_t card_num = 1;
	uint16_t current_fc = 0;

	lfrfid_bf_draw(state, current_fc, card_num);

	while (1)
	{
		if (state == BF_ST_RUNNING)
		{
			/* Build H10301 tag: uid[0]=FC, uid[1:2]=card_num big-endian */
			lfrfid_tag_info.protocol = LFRFIDProtocolH10301;
			lfrfid_tag_info.uid[0] = (uint8_t)(current_fc & 0xFF);
			lfrfid_tag_info.uid[1] = (uint8_t)((card_num >> 8) & 0xFF);
			lfrfid_tag_info.uid[2] = (uint8_t)(card_num & 0xFF);

			lfrfid_bf_draw(state, current_fc, card_num);

			/* Write to T5577 */
			memcpy(lfrfid_tag_info_back, &lfrfid_tag_info, sizeof(LFRFID_TAG_INFO));
			lfrfid_write_count = 0;
			m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE);

			/* Wait for write complete or user abort (5s timeout) */
			while (1)
			{
				ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(5000));
				if (ret != pdTRUE)
					break; /* Timeout — move to next FC */

				if (q_item.q_evt_type == Q_EVENT_KEYPAD)
				{
					xQueueReceive(button_events_q_hdl, &bs, 0);
					if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
					{
						m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE_STOP);
						state = BF_ST_PAUSED;
						m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
						lfrfid_bf_draw(state, current_fc, card_num);
						goto bf_wait_buttons;
					}
				}
				else if (q_item.q_evt_type == Q_EVENT_UI_LFRFID_WRITE_DONE ||
						 q_item.q_evt_type == Q_EVENT_LFRFID_TAG_DETECTED)
				{
					break;
				}
				else if (q_item.q_evt_type == Q_EVENT_UI_LFRFID_READ_TIMEOUT)
				{
					break;
				}
			}

			/* Advance to next FC */
			current_fc++;
			if (current_fc > 255)
			{
				state = BF_ST_DONE;
				m1_buzzer_notification();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				lfrfid_bf_draw(state, 255, card_num);
			}
			continue;
		}

bf_wait_buttons:
		/* Idle / Paused / Done — wait for user input */
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &bs, 0);

			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				xQueueReset(main_q_hdl);
				break;
			}
			if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (state == BF_ST_IDLE)
				{
					current_fc = 0;
					state = BF_ST_RUNNING;
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
				}
				else if (state == BF_ST_PAUSED)
				{
					state = BF_ST_RUNNING;
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
				}
				else if (state == BF_ST_DONE)
				{
					current_fc = 0;
					state = BF_ST_IDLE;
					lfrfid_bf_draw(state, current_fc, card_num);
				}
			}
			if (state == BF_ST_IDLE)
			{
				uint8_t redraw = 0;
				if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
				{
					card_num = (card_num < 65535) ? card_num + 1 : 0;
					redraw = 1;
				}
				if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
				{
					card_num = (card_num > 0) ? card_num - 1 : 65535;
					redraw = 1;
				}
				if (bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
				{
					card_num = (card_num <= 65525) ? card_num + 10 : card_num;
					redraw = 1;
				}
				if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
				{
					card_num = (card_num >= 10) ? card_num - 10 : 0;
					redraw = 1;
				}
				if (redraw)
					lfrfid_bf_draw(state, current_fc, card_num);
			}
		}
	}
}


/*============================================================================*/
/*
  * @brief  RFID Utilities – submenu
  * @param  None
  * @retval None
 */
/*============================================================================*/
void rfid_125khz_utilities(void)
{
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t menu_index;

	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	m1_gui_submenu_update(m1_rfid_util_options, RFID_UTIL_OPTIONS_COUNT, 0, X_MENU_UPDATE_RESET);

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
					xQueueReset(main_q_hdl);
					break;
				}
				else if (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					menu_index = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
					switch (menu_index)
					{
						case 0: lfrfid_util_clone(); break;
						case 1: lfrfid_util_erase(); break;
						case 2: lfrfid_util_t5577_info(); break;
						case 3: lfrfid_util_fuzzer(); break;
						case 4: lfrfid_util_brute_force_fc(); break;
						case 5: lfrfid_util_clear_t5577_password(); break;
						case 6: m1_diag_screen(); break;
						case 7: rfid_125khz_read_ask(); break;
						case 8: rfid_125khz_read_psk(); break;
						case 9: lfrfid_util_raw_ask(); break;
						case 10: lfrfid_util_raw_psk(); break;
					}
					m1_gui_submenu_update(m1_rfid_util_options, RFID_UTIL_OPTIONS_COUNT, 0, X_MENU_UPDATE_REFRESH);
				}
				else if (this_button_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
				{
					m1_gui_submenu_update(m1_rfid_util_options, RFID_UTIL_OPTIONS_COUNT, 0, X_MENU_UPDATE_MOVE_UP);
				}
				else if (this_button_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
				{
					m1_gui_submenu_update(m1_rfid_util_options, RFID_UTIL_OPTIONS_COUNT, 0, X_MENU_UPDATE_MOVE_DOWN);
				}
			}
		}
	}
}



/*============================================================================*/
/**
  * @brief
  * @param  None
  * @retval None
  */
/*============================================================================*/
static void lfrfid_write_screen_draw(int param, char* filename)
{
    m1_u8g2_firstpage(); // This call required for page drawing in mode 1
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 2, 8, 48, 48, nfc_emit_48x48);

    if(param==0)	// writing
    {
    	char szString[24];
    	const char* protocol = protocol_get_name(lfrfid_tag_info.protocol);
    	strcpy(szString, protocol);

    	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    	m1_draw_text(&m1_u8g2, 60, 20, 60, res_string(IDS_WRITING), TEXT_ALIGN_LEFT);

    	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
       	m1_draw_text(&m1_u8g2, 60, 30, 60, szString, TEXT_ALIGN_LEFT);

    	if(filename)
    	{
    		fu_get_filename_without_ext(filename, szString, sizeof(szString));
    		m1_draw_text_box(&m1_u8g2, 60,40, 60, 10, szString, TEXT_ALIGN_LEFT);
    	}
    	else
    		m1_draw_text(&m1_u8g2, 60, 40, 60, res_string(IDS_UNSAVED), TEXT_ALIGN_LEFT);


    	m1_u8g2_nextpage(); // Update display RAM
    }
    else if(param==1)	// Writing Complete
    {
    	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    	m1_draw_text(&m1_u8g2, 60, 20, 60, res_string(IDS_WRITING), TEXT_ALIGN_LEFT);

		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		m1_draw_text(&m1_u8g2, 60, 30, 60, res_string(IDS_SUCCESS), TEXT_ALIGN_LEFT);

       	m1_u8g2_nextpage(); // Update display RAM

       	uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
    }
    else if(param==2)	// Writing error
    {
    	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    	m1_draw_text(&m1_u8g2, 60, 20, 60, res_string(IDS_WRITING), TEXT_ALIGN_LEFT);

		u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
		m1_draw_text(&m1_u8g2, 60, 30, 60, res_string(IDS_ERROR), TEXT_ALIGN_LEFT);

       	m1_u8g2_nextpage(); // Update display RAM
    }

} // static void rfid_read_more_options_write(void)
