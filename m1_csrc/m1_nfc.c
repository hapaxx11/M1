/* See COPYING.txt for license details. */

/*************************** I N C L U D E S **********************************/
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_nfc.h"
#include "m1_rpc_actions.h"
#include "m1_rng.h"
#include "m1_display.h"
#include "m1_button_bar.h"
#include "m1_storage.h"
#include "m1_sdcard.h"
#include "m1_virtual_kb.h"
#include "app_x-cube-nfcx.h"
#include "uiView.h"
#include "m1_tasks.h"
#include "logger.h"
#include "legacy/nfc_driver.h"
#include "legacy/nfc_listener.h"
#include "legacy/nfc_poller.h"
#include "legacy/nfc_ulc_auth.h"
#include "common/nfc_storage.h"
#include "common/nfc_ctx.h"
#include "m1_file_browser.h"
#include "m1_file_util.h"
#include "flipper_file.h"
#include "privateprofilestring.h"
#include "common/nfc_file.h"
#include "res_string.h"
#include "rfal_t2t.h"
#include "rfal_nfcv.h"
#include "rfal_rf.h"
#include "legacy/mfc_crypto1.h"
#include "mfc_layout.h"
#include "legacy/mfkey32.h"
#include "legacy/picopass/picopass_listener.h"
#include "legacy/picopass/picopass_poller.h"
#include "legacy/picopass/picopass_loclass.h"
#include "nfc_card_info.h"
#include "nfc_classify.h"
#include "nfc_desfire.h"
#include "nfc_detect_reader.h"
#include "nfc_iclass_status.h"
#include "nfc_ndef_parse.h"
#include "nfc_ndef_encode.h"
#include "nfc_ndef_authoring.h"
#include "nfc_file_parse.h"
#include "nfc_apdu_cli.h"
#include "nfc_mfc_key_manager.h"
#include "nfc_ntag.h"
#include "nfc_t2t_restore.h"
#include "nfc_supported.h"
#include "nfc_felica.h"
#include "nfc_aic.h"
#include "m1_espnow_capture_share.h"
#include "m1_system.h"   /* m1_lcd_wake_restart_timer() for the successful-read info screen */
#include "m1_settings.h"
#include <stdarg.h>

/*************************** D E F I N E S ************************************/
#define M1_LOGDB_TAG					"NFC"

/* Card identifiers, data, and credentials must not be emitted through scene logs. */
#undef platformLog
#define platformLog(...) do { if (0) M1_LOG_I(M1_LOGDB_TAG, __VA_ARGS__); } while (0)

#define NFC_READ_MORE_OPTIONS			4
#define NFC_READ_MORE_OPTIONS_FILE    	8 // Emulate, Send to Peer, Unlock, Edit UID, Card Actions, Info, Rename, Delete

#define NFC_FILEPATH					"/NFC"
#define NFC_FILE_EXTENSION				".nfc"
#define NFC_FILE_EXTENSION_TMP			"nfc"  // For IsValidFileSpec (without dot)

#define CONCAT_FILEPATH_FILENAME(fpath, fname) fpath fname

#define NFC_WORKER_TASK_PRIORITY   		(tskIDLE_PRIORITY + 1)

#define NFC_INFO_LINES_PER_SCREEN   	5

/************************** C O N S T A N T **********************************/
/* Menu for LIVE_CARD (including Save) */
const char *m1_nfc_more_options[] = {
		"Save",
		"Emulate UID",
		"Card Actions",
		"Info"
};

/* Menu for LOAD_FILE (Excluding Save - does not require Save as it was retrieved from a file) */
const char *m1_nfc_more_options_file[] = {
		"Emulate UID",
		"Send to Peer",
		"Unlock",
		"Edit UID",
		"Card Actions",
		"Info",
		"Rename",
		"Delete"
};

/* Menu for NFC Card Actions view (accessed after reading a card → More Options → Card Actions) */
#define NFC_TOOL_OPTIONS_COUNT  9
static const char *m1_nfc_tool_options[] = {
	"Tag Info",
	"Clone Emulate",
	"NFC Fuzzer",
	"Write UID",
	"Wipe Tag",
	"Cyborg Detector",
	"Read NDEF",
	"NDEF Maker",
	"Restore Dump"
};

//************************** S T R U C T U R E S *******************************

typedef enum
{
	NFC_READ_DISPLAY_PARAM_READING_READY = 0,
	NFC_READ_DISPLAY_PARAM_READING_COMPLETE,
	NFC_READ_DISPLAY_PARAM_READING_EOL
} S_M1_nfc_read_display_mode_t;

enum {
    VIEW_MODE_NFC_NONE = 0,
    VIEW_MODE_NFC_READ,
    VIEW_MODE_NFC_READ_MORE,
    VIEW_MODE_NFC_SAVE,     //sub menu option
    VIEW_MODE_NFC_EMULATE,
    VIEW_MODE_NFC_UTILS,
	VIEW_MODE_NFC_INFO,
	VIEW_MODE_NFC_EDIT_UID, // Edit UID for loaded file
	VIEW_MODE_NFC_RENAME,   // Rename file for loaded file
	VIEW_MODE_NFC_SAVED_BROWSE, // Browse and load saved NFC file
    VIEW_MODE_NFC_END
};

typedef enum {
    NFC_MODE_NONE=0,
    NFC_MODE_READ,
    NFC_MODE_EMULATE,
    NFC_MODE_WRITE //utils mode
} nfc_mode_t;

typedef enum {
	NFC_RECORD_IDLE = 0,
	NFC_RECORD_ACTIVE,
	NFC_RECORD_STANDBY,
	NFC_RECORD_REPLAY,
	NFC_RECORD_UNKNOWN
} S_M1_NFC_Record_t;

/***************************** V A R I A B L E S ******************************/

static uint16_t s_page_scroll = 0;
static uint16_t s_info_mode   = 0;
static bool s_edit_uid_started = false;  // Edit UID 시작 플래그
static uint8_t s_nfc_rpc_state;
static uint8_t s_info_detail_page = 0;
static uint8_t s_info_desfire_app = 0;
static uint8_t s_info_emv_transaction = 0;
static uint8_t s_info_mykey_transaction = 0;
static uint8_t s_info_history_index = 0;
static uint8_t nfc_uiview_gui_latest_param;
static S_M1_NFC_Record_t record_stat;
//static FIL nfc_file;
//static DIR nfc_dir;
static S_M1_file_info *f_info = NULL;

/********************* F U N C T I O N   P R O T O T Y P E S ******************/
static bool nfc_info_opal_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result);
static bool nfc_info_clipper_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result);
static bool nfc_info_ventra_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result);
static bool nfc_info_aic_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result);
void nfc_read(void);
void nfc_detect_reader(void);
void nfc_saved(void);
void nfc_extra_actions(void);
void nfc_add_manually(void);
static void nfc_tool_unlock_read(void);
static void nfc_unlock_with_reader(void);
static uint8_t nfc_read_more_options_save(void);
static uint8_t nfc_read_more_options_delete(void);
void m1_nfc_info_more_draw(void);
static void nfc_extra_read_mfc(void);
static void nfc_extra_read_ul(void);
static void nfc_extra_unlock_slix(void);

/* For each mode init/create/update/destroy/message prototype */
static void nfc_read_gui_init(void);
static void nfc_read_gui_create(uint8_t param);
static void nfc_read_gui_destroy(uint8_t param);
static void nfc_read_gui_update(uint8_t param);
static int  nfc_read_gui_message(void);
static int nfc_read_kp_handler(void);

static void nfc_read_more_gui_init(void);
static void nfc_read_more_gui_create(uint8_t param);
static void nfc_read_more_gui_destroy(uint8_t param);
static void nfc_read_more_gui_update(uint8_t param);
static int  nfc_read_more_gui_message(void);
static int nfc_read_more_kp_handler(void);

static void nfc_save_gui_init(void);
static void nfc_save_gui_create(uint8_t param);
static void nfc_save_gui_destroy(uint8_t param);
static void nfc_save_gui_update(uint8_t param);
static int  nfc_save_gui_message(void);
static int nfc_save_kp_handler(void);

static void nfc_emulate_gui_init(void);
static void nfc_emulate_gui_create(uint8_t param);
static void nfc_emulate_gui_destroy(uint8_t param);
static void nfc_emulate_gui_update(uint8_t param);
static int  nfc_emulate_gui_message(void);
static int nfc_emulate_kp_handler(void);

static void nfc_utils_gui_init(void);
static void nfc_utils_gui_create(uint8_t param);
static void nfc_utils_gui_destroy(uint8_t param);
static void nfc_utils_gui_update(uint8_t param);
static int  nfc_utils_gui_message(void);
static int nfc_utils_kp_handler(void);

/* Forward declarations for NFC tools (used by nfc_utils view and Extra Actions) */
static void nfc_tool_fuzzer(void);
static void nfc_tool_cyborg_detector(void);
static void nfc_tool_read_ndef(void);
static void nfc_tool_write_ndef(void);

static void nfc_info_gui_init(void);
static void nfc_info_gui_create(uint8_t param);
static void nfc_info_gui_destroy(uint8_t param);
static void nfc_info_gui_update(uint8_t param);
static int  nfc_info_gui_message(void);
static int nfc_info_kp_handler(void);
static void nfc_info_drawing(void);

static void nfc_edit_uid_gui_init(void);
static void nfc_edit_uid_gui_create(uint8_t param);
static void nfc_edit_uid_gui_destroy(uint8_t param);
static void nfc_edit_uid_gui_update(uint8_t param);
static int  nfc_edit_uid_gui_message(void);
static int nfc_edit_uid_kp_handler(void);

static void nfc_rename_gui_init(void);
static void nfc_rename_gui_create(uint8_t param);
static void nfc_rename_gui_destroy(uint8_t param);
static void nfc_rename_gui_update(uint8_t param);
static int  nfc_rename_gui_message(void);
static int nfc_rename_kp_handler(void);

static void nfc_saved_browse_gui_init(void);
static void nfc_saved_browse_gui_create(uint8_t param);
static void nfc_saved_browse_gui_destroy(uint8_t param);
static void nfc_saved_browse_gui_update(uint8_t param);
static int  nfc_saved_browse_gui_message(void);
static int nfc_saved_browse_kp_handler(void);

/*============================================================================*/
/*                            table of ui view                                */
/*============================================================================*/
static const view_func_t view_nfc_read_table[] = {
    NULL,               // Empty
    nfc_read_gui_init,      // VIEW_MODE_NFC_READ
    nfc_read_more_gui_init,   // VIEW_MODE_NFC_READ_MORE
    nfc_save_gui_init,      // VIEW_MODE_NFC_SAVE
    nfc_emulate_gui_init,   // VIEW_MODE_NFC_EMULATE
    nfc_utils_gui_init,     // VIEW_MODE_NFC_UTILS
    nfc_info_gui_init,      // VIEW_MODE_NFC_INFO
    nfc_edit_uid_gui_init,  // VIEW_MODE_NFC_EDIT_UID
    nfc_rename_gui_init,    // VIEW_MODE_NFC_RENAME
    nfc_saved_browse_gui_init, // VIEW_MODE_NFC_SAVED_BROWSE
};

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/**
 * @brief menu_nfc_init - Initialize NFC menu and create worker task
 * 
 * This function initializes the NFC sub-menu by creating the NFC worker task
 * and message queue. It prevents duplicate initialization by checking if
 * the task and queue handles are already created.
 * 
 * @note This function checks free heap before and after task creation
 *       and logs a warning if heap is low.
 * 
 * @retval None
 */
/*============================================================================*/
void menu_nfc_init(void)
{
    platformLog("menu_nfc_init and Task Create\r\n");

    /* Do not recreate if already created (prevent duplication) */
    if (nfc_worker_task_hdl != NULL || nfc_worker_q_hdl != NULL)
    {
        platformLog("[NFC] menu_nfc_init: already initialized. task=%p, q=%p\r\n",
                    nfc_worker_task_hdl, nfc_worker_q_hdl);
        return;
    }

    BaseType_t ret;
    size_t free_heap_before = xPortGetFreeHeapSize();
    platformLog("[NFC] free heap before create: %u bytes\r\n", (unsigned)free_heap_before);
	osDelay(100);

    ret = xTaskCreate(nfc_worker_task,
                      "nfc_worker",
                      M1_TASK_STACK_SIZE_4096,
                      NULL,
                      NFC_WORKER_TASK_PRIORITY, //TASK_PRIORITY_SUBFUNC_HANDLER + 1,
                      &nfc_worker_task_hdl);

    if (ret != pdPASS || nfc_worker_task_hdl==NULL)
    {
        platformLog("[NFC] nfc_worker_task create failed! ret=%d, hdl=%p\r\n",
                    (int)ret, nfc_worker_task_hdl);
        nfc_worker_task_hdl = NULL;
        return;    
    }
	platformLog("[NFC] xTaskCreate ret=%ld, handle=%p\r\n",
            (long)ret, nfc_worker_task_hdl);

    
    nfc_worker_q_hdl = xQueueCreate(10, sizeof(S_M1_Main_Q_t));
    if (nfc_worker_q_hdl==NULL)
    {
        platformLog("[NFC] nfc_worker_q create failed! delete task and return\r\n");
        vTaskDelete(nfc_worker_task_hdl);
        nfc_worker_task_hdl = NULL;
        return;
    }

    size_t free_heap_after = xPortGetFreeHeapSize();
    platformLog("[NFC] free heap after create: %u bytes\r\n", (unsigned)free_heap_after);

    if (free_heap_after < M1_LOW_FREE_HEAP_WARNING_SIZE)
    {
        platformLog("[NFC][WARN] free heap is low! %u < %u\r\n",
                    (unsigned)free_heap_after,
                    (unsigned)M1_LOW_FREE_HEAP_WARNING_SIZE);
    }
	for (uint8_t i = 0; i < 100U && !nfc_worker_ready(); i++)
		osDelay(1);
}

/*============================================================================*/
/**
 * @brief menu_nfc_deinit - Deinitialize NFC menu and destroy worker task
 * 
 * This function stops active NFC work and waits for normal worker cleanup
 * before destroying the task and queue. A bounded fallback cleans up hardware
 * after deleting a worker that did not reach the idle state in time.
 * 
 * @retval None
 */
 /*============================================================================*/
void menu_nfc_deinit(void)
{
    platformLog("menu_nfc_deinit and Task Destroy\r\n");
    nfc_worker_shutdown();
}

extern bool isNFCDeviceOk;

ReturnCode nfc_apdu_session_start(uint8_t protocol, bool raw_mode, rfalNfcDevice **device)
{
	if (!device) return RFAL_ERR_PARAM;
	*device = NULL;
	nfc_poller_set_profile(protocol == NFC_APDU_PROTOCOL_4A ?
	                       NFC_POLL_PROFILE_FAST_A : NFC_POLL_PROFILE_NORMAL);
	NFC_Polling_Init();
	if (!isNFCDeviceOk) return RFAL_ERR_NOT_IMPLEMENTED;
	ReturnCode err = nfc_poller_apdu_discovery_start();
	if (err != RFAL_ERR_NONE) return err;
	uint32_t deadline = HAL_GetTick() + 1500U;
	rfalNfcDevice *dev = NULL;
	while (!rfalNfcIsDevActivated(rfalNfcGetState()) &&
	       (int32_t)(HAL_GetTick() - deadline) < 0) {
		rfalNfcWorker();
		m1_wdt_reset();
		vTaskDelay(1);
	}
	if (!rfalNfcIsDevActivated(rfalNfcGetState()) ||
	    rfalNfcGetActiveDevice(&dev) != RFAL_ERR_NONE || !dev)
		return RFAL_ERR_NOTFOUND;
	if ((protocol == NFC_APDU_PROTOCOL_4A && dev->type != RFAL_NFC_LISTEN_TYPE_NFCA) ||
	    (protocol == NFC_APDU_PROTOCOL_4B && dev->type != RFAL_NFC_LISTEN_TYPE_NFCB) ||
	    (protocol == NFC_APDU_PROTOCOL_15 && dev->type != RFAL_NFC_LISTEN_TYPE_NFCV) ||
	    (protocol == NFC_APDU_PROTOCOL_FELICA && dev->type != RFAL_NFC_LISTEN_TYPE_NFCF) ||
	    (dev->type != RFAL_NFC_LISTEN_TYPE_NFCA && dev->type != RFAL_NFC_LISTEN_TYPE_NFCB &&
	     dev->type != RFAL_NFC_LISTEN_TYPE_NFCV && dev->type != RFAL_NFC_LISTEN_TYPE_NFCF) ||
	    (!raw_mode && dev->type == RFAL_NFC_LISTEN_TYPE_NFCF))
		return RFAL_ERR_NOTFOUND;
	*device = dev;
	return RFAL_ERR_NONE;
}

void nfc_apdu_session_stop(void)
{
	NFC_Polling_DeInit();
	HAL_GPIO_WritePin(EN_EXT_5V_GPIO_Port, EN_EXT_5V_Pin, GPIO_PIN_RESET);
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	nfc_poller_set_profile(NFC_POLL_PROFILE_NORMAL);
}

int nfc_rpc_apdu(uint8_t protocol, const uint8_t *tx, uint16_t tx_len,
                 uint8_t *rx, size_t rx_capacity)
{
	if (s_nfc_rpc_state != 0U || !tx || tx_len == 0U || !rx || rx_capacity == 0U ||
	    protocol > NFC_APDU_PROTOCOL_15 ||
	    m1_device_stat.op_mode == M1_OPERATION_MODE_SUB_FUNC_RUNNING) return -1;
	rfalNfcDevice *dev = NULL;
	ReturnCode err = nfc_apdu_session_start(protocol, false, &dev);
	uint16_t rx_len = 0U;
	if (err == RFAL_ERR_NONE)
		err = dev->type == RFAL_NFC_LISTEN_TYPE_NFCV ?
		      nfc_poller_nfcv_apdu_exchange(dev, tx, tx_len, rx, rx_capacity, &rx_len) :
		      nfc_poller_t4t_apdu_exchange(dev, tx, tx_len, rx, rx_capacity, &rx_len);
	nfc_apdu_session_stop();
	if (err != RFAL_ERR_NONE) return -1;
	return rx_len;
}

bool nfc_read_sync(uint32_t timeout_ms)
{
	S_M1_Main_Q_t q_item;
	menu_nfc_init();
	if (!nfc_worker_ready()) {
		menu_nfc_deinit();
		return false;
	}
	while (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE) ;
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
	uint32_t deadline = HAL_GetTick() + timeout_ms;
	bool complete = false;
	while ((int32_t)(HAL_GetTick() - deadline) < 0) {
		uint32_t remaining = deadline - HAL_GetTick();
		m1_wdt_reset();
		if (xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(remaining)) == pdTRUE &&
		    q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE) {
			complete = true;
			break;
		}
	}
	menu_nfc_deinit();
	return complete;
}

int nfc_rpc_read(uint8_t *result, size_t capacity, uint32_t timeout_ms)
{
	if (s_nfc_rpc_state != 0U || timeout_ms == 0U || timeout_ms > 10000U ||
	    m1_device_stat.op_mode == M1_OPERATION_MODE_SUB_FUNC_RUNNING) return -1;
	if (!nfc_read_sync(timeout_ms)) {
		return m1_rpc_nfc_read_format(result, capacity, 0U, 0U, NULL, 0U);
	}
	const nfc_run_ctx_t *ctx = nfc_ctx_get();
	return m1_rpc_nfc_read_format(result, capacity, ctx->head.tech, ctx->head.family,
	                              ctx->head.uid, ctx->head.uid_len);
}

bool nfc_rpc_load(const char *path)
{
	if (s_nfc_rpc_state != 0U)
		return false;
	menu_nfc_init();
	if (!nfc_worker_ready() || !nfc_profile_load_path(path))
	{
		menu_nfc_deinit();
		return false;
	}
	s_nfc_rpc_state = 1U;
	return true;
}

bool nfc_rpc_loaded(void)
{
	return s_nfc_rpc_state != 0U;
}

static void nfc_emulate_start_worker(void)
{
	nfc_run_ctx_t *ctx = nfc_ctx_get();
	(void)NFC_SetRole(nfc_emulation_role_for_card(ctx->head.family == M1NFC_FAM_ICLASS));
	nfc_ctx_sync_emu();
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
}

bool nfc_rpc_emulate_start(void)
{
	if (s_nfc_rpc_state != 1U)
		return false;
	nfc_emulate_start_worker();
	s_nfc_rpc_state = 2U;
	return true;
}

bool nfc_rpc_stop(void)
{
	if (s_nfc_rpc_state == 0U)
		return false;
	menu_nfc_deinit();
	s_nfc_rpc_state = 0U;
	return true;
}



/*============================================================================*/
/**
 * @brief nfc_read - Main NFC read function
 * 
 * This function handles the NFC card reading workflow. It registers
 * the NFC read view table, switches to the read view mode, and enters
 * a message loop until the view exits.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_read(void)
{
	platformLog("nfc_read()\r\n");
	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	nfc_uiview_gui_latest_param = 0xFF; // Initialize with an invalid parameter
	// init
	m1_uiView_functions_init(VIEW_MODE_NFC_END, view_nfc_read_table);
	m1_uiView_display_switch(VIEW_MODE_NFC_READ, NFC_READ_DISPLAY_PARAM_READING_READY);

	// loop
	while( m1_uiView_q_message_process() )
	{
		;
	}
	platformLog("nfc_read()-exit\r\n");
}

/*============================================================================*/
/**
 * @brief nfc_read_kp_handler - Handle keypad input for NFC read view
 * 
 * Processes button events in the NFC read view:
 * - BACK: Exit to idle view
 * - LEFT: Retry reading (restart read process)
 * - RIGHT: Switch to submenu view
 * 
 * @retval 0 Exit requested (BACK button)
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_read_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0); 
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) 		// exit, return
		{
			platformLog("nfc_read_kp_handler[BUTTON_BACK_KP_ID]\r\n");
			m1_uiView_display_switch(VIEW_MODE_IDLE, 0);
			xQueueReset(main_q_hdl); // Reset main q before return
			return 0;
			//break; // Exit and return to the calling task (subfunc_handler_task)
		} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
		else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )	// retry
		{
			if ( nfc_uiview_gui_latest_param==NFC_READ_DISPLAY_PARAM_READING_COMPLETE )
			{
				platformLog("nfc_read_kp_handler[BUTTON_LEFT_KP_ID]\r\n");
				m1_uiView_display_switch(VIEW_MODE_NFC_READ, NFC_READ_DISPLAY_PARAM_READING_READY);
			} // if ( nfc_uiview_gui_latest_param==NFC_READ_DISPLAY_PARAM_READING_COMPLETE )
		}
		else if(this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK )	// more
		{
			if ( nfc_uiview_gui_latest_param==NFC_READ_DISPLAY_PARAM_READING_COMPLETE )
			{
				platformLog("nfc_read_kp_handler[BUTTON_RIGHT_KP_ID]\r\n");
				m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_RESET);
				nfc_uiview_gui_latest_param = X_MENU_UPDATE_RESET; // Update latest param
			} // if ( nfc_uiview_gui_latest_param==NFC_READ_DISPLAY_PARAM_READING_COMPLETE )
		} // else if(this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK )
	}

	return 1;
}


/*============================================================================*/
/**
 * @brief nfc_read_gui_create - Create and initialize NFC read view
 * 
 * Initializes the NFC read view. If param is 0, starts the NFC reading
 * process by sending a start read event to the worker queue and enabling
 * LED blink indication.
 * 
 * @param[in] param View parameter (0 = start reading, other = update only)
 * @retval None
 */
/*============================================================================*/
static void nfc_read_gui_create(uint8_t param)
{
	platformLog("nfc_read_gui_create param[%d]\r\n", param);
	if( param==NFC_READ_DISPLAY_PARAM_READING_READY )
	{
		record_stat = NFC_RECORD_IDLE;
		m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
		m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
		vTaskDelay(50);
	}

	m1_uiView_display_update(param);
}

/*============================================================================*/
/**
 * @brief nfc_read_gui_destroy - Destroy NFC read view and cleanup resources
 * 
 * Cleans up the NFC read view by turning off LED blink indication
 * and sending a read completion event to the worker queue.
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_read_gui_destroy(uint8_t param)
{
	platformLog("nfc_read_gui_destroy param[%d]\r\n", param);
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF); // Turn off
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
}


/*============================================================================*/
 /* @brief nfc_read_gui_update - Update NFC read view display
 * 
 * Updates the display based on the read state:
 * - param 0: Shows "Reading" screen with instructions
 * - param 1: Shows read complete screen with card information (Type, Family, UID)
 * 
 * @param[in] param View update parameter (0 = reading, 1 = read done)
 * @retval None
 */
/*============================================================================*/
static void nfc_read_gui_update(uint8_t param)
{
    if ( nfc_uiview_gui_latest_param==X_MENU_UPDATE_RESET )
    {
    	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_RESTORE);
    }
    nfc_uiview_gui_latest_param = param; // Update new param

    /* Graphic work starts here */
    m1_u8g2_firstpage(); // This call required for page drawing in mode 1

    if( param==NFC_READ_DISPLAY_PARAM_READING_READY )	// reading
    {
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		u8g2_DrawStr(&m1_u8g2, 70, 20, "Reading");
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 50, 30, "Hold card next");
		u8g2_DrawStr(&m1_u8g2, 50, 40, "to M1's back");
    }
    else if( param==NFC_READ_DISPLAY_PARAM_READING_COMPLETE )	// read done
    {
		platformLog("NFC Read Done UI Display\r\n");
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		bool iclass_summary_drawn = false;
		nfc_run_ctx_t *c = nfc_ctx_get();
		if (c && c->head.family == M1NFC_FAM_ICLASS && c->dump.has_dump &&
		    c->dump.unit_size == 8) {
			nfc_iclass_status_t status;
			if (nfc_iclass_status_from_dump(c->dump.data, c->dump.valid_bits,
			                               c->dump.valid_bits_bytes,
			                               c->dump.unit_count, &status)) {
				char read_line[32];
				snprintf(read_line, sizeof(read_line), "Read:%u Unread:%u",
				         (unsigned)status.read_blocks, (unsigned)status.unread_blocks);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				u8g2_DrawStr(&m1_u8g2, 2, 12,
				             nfc_iclass_capacity_text(c->dump.unit_count));
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				u8g2_DrawStr(&m1_u8g2, 2, 22, "CSN:");
				u8g2_DrawStr(&m1_u8g2, 28, 22, NFC_UID);
				u8g2_DrawStr(&m1_u8g2, 2, 32, read_line);
				u8g2_DrawStr(&m1_u8g2, 2, 42, nfc_iclass_auth_status_text(&status));
				iclass_summary_drawn = true;
			}
		}
		if (!iclass_summary_drawn) {
			u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
			u8g2_DrawStr(&m1_u8g2, 2, 12, NFC_Type);
			u8g2_DrawStr(&m1_u8g2, 2, 22, NFC_Family);
			u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
			u8g2_DrawStr(&m1_u8g2, 2, 32, "UID:");
			u8g2_DrawStr(&m1_u8g2, 25, 32, NFC_UID);
		}

		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		m1_draw_bottom_bar(&m1_u8g2, arrowleft_8x8, "Retry", "More", arrowright_8x8);
    }
	m1_u8g2_nextpage(); // Update display RAM
}


/*============================================================================*/
 /* @brief nfc_read_gui_message - Process messages for NFC read view
 * 
 * Handles messages from the main queue:
 * - Q_EVENT_KEYPAD: Processes button events
 * - Q_EVENT_NFC_READ_COMPLETE: Updates view to show read complete state
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_read_gui_message(void)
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
			ret_val = nfc_read_kp_handler();
		} 
		else if ( q_item.q_evt_type==Q_EVENT_NFC_READ_COMPLETE )
		{
			// Do other things for this task
			record_stat = NFC_RECORD_ACTIVE;
			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			m1_uiView_display_update(NFC_READ_DISPLAY_PARAM_READING_COMPLETE);
			/* Read-complete info screen is now shown: wake the backlight and
			 * restart the inactivity timer so a long scan that dimmed the
			 * display doesn't leave the result screen dark. */
			m1_lcd_wake_restart_timer();
		} 
	} // if (ret==pdTRUE)

	return ret_val;
} // static int nfc_read_gui_message(void)



/*============================================================================*/
 /* @brief nfc_read_gui_init - Initialize and register NFC read view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC read view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_read_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_READ, nfc_read_gui_create, nfc_read_gui_update, nfc_read_gui_destroy, nfc_read_gui_message);
}

/*============================================================================*/
/**
 * @brief nfc_read_more_kp_handler - Handle keypad input for NFC submenu view
 * 
 * Processes button events in the NFC submenu view. The menu options
 * differ based on whether the card was read live (LIVE_CARD) or loaded
 * from file (LOAD_FILE). For LOAD_FILE, the "Save" option is excluded.
 * 
 * Button actions:
 * - BACK: Exit (returns to read view for LIVE_CARD, full exit for LOAD_FILE)
 * - LEFT: Return to read view (LIVE_CARD only)
 * - OK: Select menu item and switch to corresponding view
 * - UP/DOWN: Navigate menu items
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_read_more_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;
	nfc_run_ctx_t* c = nfc_ctx_get();
	bool is_load_file = (c && c->file.source_kind==LOAD_FILE);
	uint8_t menu_index, view_id;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
		{
			if (is_load_file)
			{
				// Card from SD → SUBMENU requested full termination
				platformLog("LOAD_FILE exit (submenu)\r\n");
				return 0; // Return to previous menu
			}
			else
			{
				// Card read live → Return to the Read Complete Screen
				platformLog("LIVE_CARD exit (submenu)\r\n");
				m1_uiView_display_switch(VIEW_MODE_NFC_READ, NFC_READ_DISPLAY_PARAM_READING_COMPLETE);
			}
		} // if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
		else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )
		{
			if (!is_load_file)
			{
				m1_uiView_display_switch(VIEW_MODE_NFC_READ, NFC_READ_DISPLAY_PARAM_READING_COMPLETE);
			}
		} // else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )
		else if(this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
		{
			menu_index = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE); // Get current index
			if (is_load_file)
			{
				/* LOAD_FILE: Emulate, Send to Peer, Unlock, Edit UID, Card Actions, Info, Rename, Delete */
				view_id = 0xFF;
				switch ( menu_index )
				{
					case 0:
						view_id = VIEW_MODE_NFC_EMULATE;
						break;

					case 1:
						if (c && c->file.path[0] != '\0')
							m1_espnow_capture_share_send_path(c->file.path);
						m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
						break;

					case 2: /* Unlock — capture password from reader */
						nfc_unlock_with_reader();
						m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
						break;

					case 3:
						view_id = VIEW_MODE_NFC_EDIT_UID;
						break;

					case 4:
						view_id = VIEW_MODE_NFC_UTILS;
						break;

					case 5:
						view_id = VIEW_MODE_NFC_INFO;
						break;

					case 6:
						view_id = VIEW_MODE_NFC_RENAME;
						break;

					case 7: // Delete
						if (nfc_read_more_options_delete()==0)
						{
							return 0; // exit
						}
						m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
						break;

					default:
						break;
				} // switch ( menu_index )
				if (view_id != 0xFF)
				{
					m1_uiView_display_switch(view_id, 0);
				}
			} // if (is_load_file)
			else
			{
				/* LIVE_CARD: Including Save, existing index */
				view_id = 0xFF;
				switch ( menu_index )
				{
					case 0:
						view_id = VIEW_MODE_NFC_SAVE;
						break;

					case 1:
						view_id = VIEW_MODE_NFC_EMULATE;
						break;

					case 2:
						view_id = VIEW_MODE_NFC_UTILS;
						break;

					case 3:
						view_id = VIEW_MODE_NFC_INFO;
						break;

					default:
						break;
				} // switch ( menu_index )
				if (view_id != 0xFF)
				{
					m1_uiView_display_switch(view_id, 0);
				}
			} // else
		} // else if(this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK )
		else if(this_button_status.event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK )
		{
			m1_uiView_display_update(X_MENU_UPDATE_MOVE_UP);

		}
		else if(this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )
		{
			m1_uiView_display_update(X_MENU_UPDATE_MOVE_DOWN);
		}
	} // if (ret==pdTRUE)

	return 1;
} // static int nfc_read_more_kp_handler(void)



/*============================================================================*/
 /* @brief nfc_read_more_gui_create - Create and initialize NFC submenu view
 * 
 * Initializes the submenu view and sets the cursor index based on param.
 * If param is out of range, resets cursor to 0.
 * 
 * @param[in] param Initial cursor index (or 0xFF for refresh)
 * @retval None
 */
/*============================================================================*/
static void nfc_read_more_gui_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
 /* @brief nfc_read_more_gui_destroy - Destroy NFC submenu view
 * 
 * Cleanup function for submenu view (currently empty).
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_read_more_gui_destroy(uint8_t param)
{
	;
}

/*============================================================================*/
 /* @brief nfc_read_more_gui_update - Update NFC submenu view display
 * 
 * Updates the submenu display based on the card source (LIVE_CARD or LOAD_FILE).
 * Uses different menu arrays depending on the source kind and updates
 * the display accordingly.
 * 
 * @param[in] param Update type (0 = reset, 1 = move up, 2 = move down, 0xFF = refresh)
 * @retval None
 */
/*============================================================================*/
static void nfc_read_more_gui_update(uint8_t param)
{
	nfc_run_ctx_t* c = nfc_ctx_get();
	bool is_load_file = (c && c->file.source_kind==LOAD_FILE);

	// Use different menu arrangements depending on source_kind 
	const char **menu_options = is_load_file ? m1_nfc_more_options_file : m1_nfc_more_options;
	uint8_t menu_count = is_load_file ? NFC_READ_MORE_OPTIONS_FILE : NFC_READ_MORE_OPTIONS;

	m1_gui_submenu_update(menu_options, menu_count, 0, param);
}


/*============================================================================*/
 /* @brief nfc_read_more_gui_message - Process messages for NFC submenu view
 * 
 * Handles messages from the main queue, primarily keypad events.
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */	
/*============================================================================*/
static int nfc_read_more_gui_message(void)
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
			ret_val = nfc_read_more_kp_handler();
		} 
		else 
		{

		}
	} 

	return ret_val;
}

/*============================================================================*/
 /* @brief nfc_read_more_gui_init - Initialize and register NFC submenu view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC submenu view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_read_more_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_READ_MORE, nfc_read_more_gui_create, nfc_read_more_gui_update, nfc_read_more_gui_destroy, nfc_read_more_gui_message);
}

/*============================================================================*/
/**
 * @brief nfc_save_kp_handler - Handle keypad input for NFC save view
 * 
 * Processes button events in the NFC save view:
 * - BACK: Return to submenu
 * - LEFT: Return to read view
 * 
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_save_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
		{
			// Do extra tasks here if needed
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		} 
		else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )
		{
			//m1_uiView_display_switch(VIEW_MODE_NFC_READ, NFC_READ_DISPLAY_PARAM_READING_COMPLETE);
		}
	}

	return 1;
}

/*============================================================================*/
/**
 * @brief nfc_save_gui_create - Create and initialize NFC save view
 * 
 * Initializes the save view and triggers an update.
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_save_gui_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/**
 * @brief nfc_save_gui_destroy - Destroy NFC save view
 * 
 * Cleanup function for save view (currently empty).
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_save_gui_destroy(uint8_t param)
{
	;
}


/*============================================================================*/
/**
 * @brief nfc_save_gui_update - Update NFC save view display
 * 
 * Calls the save function and switches back to submenu if save
 * was cancelled by user (return value 3).
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_save_gui_update(uint8_t param)
{
	BaseType_t ret;

	ret = nfc_read_more_options_save();
	if ( ret==3 )
	{
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
	}
}

/*============================================================================*/
/**
 * @brief nfc_save_gui_message - Process messages for NFC save view
 * 
 * Handles messages from the main queue, primarily keypad events.
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_save_gui_message(void)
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
			ret_val = nfc_save_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else
		{
			; // Do other things for this task
		}
	} 

	return ret_val;
}

/*============================================================================*/
/**
 * @brief nfc_save_gui_init - Initialize and register NFC save view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC save view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_save_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_SAVE, nfc_save_gui_create, nfc_save_gui_update, nfc_save_gui_destroy, nfc_save_gui_message);
}

/*============================================================================*/
/**
 * @brief nfc_emulate_kp_handler - Handle keypad input for NFC emulate view
 * 
 * Processes button events in the NFC emulate view:
 * - BACK: Stop emulation and return to submenu with saved cursor index
 * 
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_emulate_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
		{
			// Do extra tasks here if needed
			ListenerRequestStop();
			/* Return submenu to stored index */
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		}
	}

	return 1;
}

/*============================================================================*/
 /* @brief nfc_emulate_gui_create - Create and initialize NFC emulate view
 * 
 * Initializes the emulate view. If param is 0, synchronizes the NFC context
 * to the emulator, enables LED blink, and starts the emulation process.
 * 
 * @param[in] param View parameter (0 = start emulation, other = update only)
 * @retval None
 */
/*============================================================================*/
static void nfc_emulate_gui_create(uint8_t param)
{
	if(param==0)
	{
        nfc_emulate_start_worker();
        m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
        osDelay(50);
	}

    m1_uiView_display_update(param);
}

/*============================================================================*/
 /* @brief nfc_emulate_gui_destroy - Destroy NFC emulate view and cleanup resources
 * 
 * Cleans up the emulate view by turning off LED blink and sending
 * a stop emulation event to the worker queue.
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_emulate_gui_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
}


/*============================================================================*/
 /* @brief nfc_emulate_gui_update - Update NFC emulate view display
 * 
 * Updates the display to show the emulation status screen with
 * instructions for the user.
 * 
 * Displays "Emulate UID" if only UID is available for emulation,
 * or "Emulate" if Page/Block dump data is available for full emulation.
 * 
 * @param[in] param View update parameter (0 = emulating)
 * @retval None
 */
/*============================================================================*/
static void nfc_emulate_gui_update(uint8_t param)
{
    if ( param==0 )	// emulating
    {
		nfc_run_ctx_t* c = nfc_ctx_get();
		const char* emu_text = "Emulate UID";  // 기본값: UID만 에뮬레이션
		
		// T2T (Ultralight/NTAG) + Page dump 데이터가 있는 경우
		if (c && 
			c->head.family==M1NFC_FAM_ULTRALIGHT &&
			c->dump.has_dump && 
			c->dump.data != NULL && 
			c->dump.unit_size==4 &&
			c->dump.unit_count > 0) {
			emu_text = "Emulate";
		}
		// MFC (Classic) + Block dump 데이터가 있는 경우 (나중을 위해)
		else if (c && 
				 c->head.family==M1NFC_FAM_CLASSIC &&
				 c->dump.has_dump && 
				 c->dump.data != NULL && 
				 c->dump.unit_size==16 &&
				 c->dump.unit_count > 0) {
			emu_text = "Emulate";
		}
		
	    /* Graphic work starts here */
	    m1_u8g2_firstpage(); // This call required for page drawing in mode 1
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_emit_48x48);

		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		u8g2_DrawStr(&m1_u8g2, 50, 20, emu_text);  // 약간 왼쪽으로 이동 (70 -> 65)
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 50, 30, "Tag M1's Back");
		u8g2_DrawStr(&m1_u8g2, 50, 40, "on the reader");

		m1_u8g2_nextpage(); // Update display RAM
    } // if ( param==0 )
}

/*============================================================================*/
 /* @brief nfc_emulate_gui_message - Process messages for NFC emulate view
 * 
 * Handles messages from the main queue, primarily keypad events.
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_emulate_gui_message(void)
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
			ret_val = nfc_emulate_kp_handler();
		}
		else
		{
			; // Do other things for this task
		}
	}

	return ret_val;
}

/*============================================================================*/
 /* @brief nfc_emulate_gui_init - Initialize and register NFC emulate view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC emulate view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_emulate_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_EMULATE, nfc_emulate_gui_create, nfc_emulate_gui_update, nfc_emulate_gui_destroy, nfc_emulate_gui_message);
}


/*============================================================================*/
/**
 * @brief Write UID to a magic/Gen1a T2T card
 */
/*============================================================================*/
static void nfc_utils_write_uid_run(void)
{
	nfc_run_ctx_t *c = nfc_ctx_get();
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	if (!c || c->head.uid_len == 0)
	{
		m1_u8g2_firstpage();
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		u8g2_DrawStr(&m1_u8g2, 4, 25, "No UID data");
		u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 4, 40, "Read a card first");
		m1_u8g2_nextpage();
		vTaskDelay(pdMS_TO_TICKS(2000));
		return;
	}

	char uid_str[32];
	snprintf(uid_str, sizeof(uid_str), "%s", hex2Str(c->head.uid, c->head.uid_len));

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, "Write UID");
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 26, uid_str);
	u8g2_DrawStr(&m1_u8g2, 4, 40, "Hold target to back");
	m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Write", NULL, NULL);
	m1_u8g2_nextpage();

	uint8_t confirmed = 0;
	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		ret = xQueueReceive(button_events_q_hdl, &btn, 0);
		if (ret != pdTRUE) continue;

		if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			return;

		if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
		    || btn.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			if (!confirmed)
			{
				confirmed = 1;
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				u8g2_DrawStr(&m1_u8g2, 4, 25, "Writing UID...");
				u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
				u8g2_DrawStr(&m1_u8g2, 4, 40, "Hold card steady");
				m1_u8g2_nextpage();

				ReturnCode err = rfalT2TPollerWrite(0, c->head.uid);
				if (err == RFAL_ERR_NONE && c->head.uid_len > 4)
				{
					err = rfalT2TPollerWrite(1, &c->head.uid[4]);
				}

				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				if (err == RFAL_ERR_NONE) {
					u8g2_DrawStr(&m1_u8g2, 4, 25, "Write Success!");
					m1_buzzer_notification();
				} else {
					u8g2_DrawStr(&m1_u8g2, 4, 25, "Write Failed!");
					u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
					u8g2_DrawStr(&m1_u8g2, 4, 40, "Use Magic/Gen1a card");
				}
				m1_u8g2_nextpage();
				vTaskDelay(pdMS_TO_TICKS(2000));
				return;
			}
		}
	}
}

/*============================================================================*/
/**
 * @brief Wipe all user pages on a T2T tag (zeros pages 4 through end)
 */
/*============================================================================*/
static void nfc_utils_wipe_tag_run(void)
{
	S_M1_Buttons_Status btn;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t confirmed = 0;

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, "Wipe Tag");
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 26, "Zeros all user pages");
	u8g2_DrawStr(&m1_u8g2, 4, 38, "Hold tag to back");
	m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Wipe", NULL, NULL);
	m1_u8g2_nextpage();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		ret = xQueueReceive(button_events_q_hdl, &btn, 0);
		if (ret != pdTRUE) continue;

		if (btn.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			return;

		if (btn.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
		    || btn.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			if (!confirmed)
			{
				confirmed = 1;
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				u8g2_DrawStr(&m1_u8g2, 4, 12, "Are you sure?");
				u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
				u8g2_DrawStr(&m1_u8g2, 4, 28, "This will erase all");
				u8g2_DrawStr(&m1_u8g2, 4, 40, "user data on the tag");
				m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Confirm", NULL, NULL);
				m1_u8g2_nextpage();
			}
			else
			{
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				u8g2_DrawStr(&m1_u8g2, 4, 25, "Wiping...");
				m1_u8g2_nextpage();

				uint8_t zeros[4] = {0, 0, 0, 0};
				uint16_t pages = nfc_ctx_get_t2t_page_count();
				if (pages == 0) pages = 45;
				uint16_t end_page = pages - 5;
				if (end_page > 200) end_page = 40;

				ReturnCode err = RFAL_ERR_NONE;
				uint16_t wiped = 0;
				for (uint16_t p = 4; p <= end_page; p++)
				{
					err = rfalT2TPollerWrite((uint8_t)p, zeros);
					if (err != RFAL_ERR_NONE) break;
					wiped++;
					m1_wdt_reset();
				}

				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				if (err == RFAL_ERR_NONE) {
					char line[32];
					snprintf(line, sizeof(line), "Wiped %u pages!", wiped);
					u8g2_DrawStr(&m1_u8g2, 4, 25, line);
					m1_buzzer_notification();
				} else {
					char line[32];
					snprintf(line, sizeof(line), "Failed at page %u", wiped + 4);
					u8g2_DrawStr(&m1_u8g2, 4, 25, "Wipe Failed!");
					u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
					u8g2_DrawStr(&m1_u8g2, 4, 40, line);
				}
				m1_u8g2_nextpage();
				vTaskDelay(pdMS_TO_TICKS(2000));
				return;
			}
		}
	}
}

/*============================================================================*/
/**
 * @brief nfc_utils_kp_handler - Handle keypad input for NFC utils view
 *
 * Processes button events in the NFC utils view:
 * - BACK: Return to submenu with saved cursor index
 *
 * @retval 1 Continue processing
 */
/*============================================================================*/
static void nfc_tag_summary_draw(nfc_run_ctx_t *c)
{
    char line[40];
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    u8g2_DrawStr(&m1_u8g2, 2, 10, c->ui.title_text);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    snprintf(line, sizeof(line), "Mfr: %s (0x%02X)",
             nfc_manufacturer_name(c->head.uid[0]), c->head.uid[0]);
    u8g2_DrawStr(&m1_u8g2, 2, 20, line);
    snprintf(line, sizeof(line), "UID: %s", hex2Str(c->head.uid, c->head.uid_len));
    u8g2_DrawStr(&m1_u8g2, 2, 30, line);
    if (c->head.a.has_atqa && c->head.a.has_sak) {
        snprintf(line, sizeof(line), "ATQA:%02X %02X SAK:%02X",
                 c->head.a.atqa[0], c->head.a.atqa[1], c->head.a.sak);
        u8g2_DrawStr(&m1_u8g2, 2, 40, line);
        snprintf(line, sizeof(line), "Type: %s",
                 nfc_sak_type_str(c->head.a.sak, c->head.a.atqa));
        u8g2_DrawStr(&m1_u8g2, 2, 46, line);
    }
    m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, "More", arrowright_8x8);
    m1_u8g2_nextpage();
}

static int nfc_utils_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
		{
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		}
		else if (this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK)
		{
			uint8_t sel = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
			switch (sel)
			{
				case 0: /* Tag Info — show enhanced info from current context */
				{
					nfc_run_ctx_t *c = nfc_ctx_get();
					if (c && c->head.uid_len > 0)
					{
						uint16_t info_pg = 0;
						uint16_t pg_scroll = 0;
						bool show_info = true;

						while (1)
						{
							if (show_info)
							{
								show_info = false;
								if (info_pg == 0)
								{
									nfc_tag_summary_draw(c);
								}
								else
								{
									uint16_t total = nfc_ctx_get_t2t_page_count();
									char line[32], header[32];
									u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
									m1_u8g2_firstpage();
									u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
									if (total == 0) {
										u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
										u8g2_DrawStr(&m1_u8g2, 2, 20, "No page data");
										u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
										u8g2_DrawStr(&m1_u8g2, 2, 32, "Only UID-level info");
									} else {
										uint16_t max_s = (total > NFC_INFO_LINES_PER_SCREEN)
										    ? (total - NFC_INFO_LINES_PER_SCREEN) : 0;
										if (pg_scroll > max_s) pg_scroll = max_s;
										snprintf(header, sizeof(header), "Max %03u  [hex]  | [Asc]",
										         (unsigned)(total - 1));
										u8g2_DrawStr(&m1_u8g2, 2, 8, header);
										u8g2_DrawStr(&m1_u8g2, 2, 16, "------------------------");
										for (uint8_t row = 0; row < NFC_INFO_LINES_PER_SCREEN; row++) {
											uint16_t pg = pg_scroll + row;
											if (pg >= total) break;
											if (!nfc_ctx_format_t2t_page_line(pg, line, sizeof(line), settings_show_key_blocks()))
												continue;
											u8g2_DrawStr(&m1_u8g2, 2, 24 + row * 8, line);
										}
									}
									m1_u8g2_nextpage();
								}
							}

							S_M1_Main_Q_t qi;
							S_M1_Buttons_Status bs2;
							BaseType_t r2 = xQueueReceive(main_q_hdl, &qi, portMAX_DELAY);
							if (r2 != pdTRUE) continue;
							if (qi.q_evt_type != Q_EVENT_KEYPAD) continue;
							r2 = xQueueReceive(button_events_q_hdl, &bs2, 0);
							if (r2 != pdTRUE) continue;
							if (bs2.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) break;
							if (bs2.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK && info_pg == 0) {
								info_pg = 1; pg_scroll = 0; show_info = true;
							}
							if (bs2.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK && info_pg == 1) {
								info_pg = 0; show_info = true;
							}
							if (bs2.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK && info_pg == 1 && pg_scroll > 0) {
								pg_scroll--; show_info = true;
							}
							if (bs2.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK && info_pg == 1) {
								uint16_t total = nfc_ctx_get_t2t_page_count();
								uint16_t max_s = (total > NFC_INFO_LINES_PER_SCREEN)
								    ? (total - NFC_INFO_LINES_PER_SCREEN) : 0;
								if (pg_scroll < max_s) { pg_scroll++; show_info = true; }
							}
						}
					}
					/* Refresh utils submenu */
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;
				}

				case 1: /* Clone Emulate — emulate the already-read card */
				{
					nfc_run_ctx_t *c = nfc_ctx_get();
					if (c && c->head.uid_len > 0)
					{
						nfc_ctx_sync_emu();
						m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
						m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
						vTaskDelay(50);

						const char *et = "Emulate UID";
						if (c->head.family == M1NFC_FAM_ULTRALIGHT &&
						    c->dump.has_dump && c->dump.data && c->dump.unit_size == 4 && c->dump.unit_count > 0)
							et = "Emulate";
						else if (c->head.family == M1NFC_FAM_CLASSIC &&
						         c->dump.has_dump && c->dump.data && c->dump.unit_size == 16 && c->dump.unit_count > 0)
							et = "Emulate";

						m1_u8g2_firstpage();
						u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
						u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_emit_48x48);
						u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
						u8g2_DrawStr(&m1_u8g2, 50, 15, et);
						u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
						u8g2_DrawStr(&m1_u8g2, 50, 26, "UID:");
						u8g2_DrawStr(&m1_u8g2, 50, 36, hex2Str(c->head.uid, c->head.uid_len));
						u8g2_DrawStr(&m1_u8g2, 50, 46, "Tag M1 on reader");
						m1_u8g2_nextpage();

						while (1) {
							S_M1_Main_Q_t qi;
							S_M1_Buttons_Status bs2;
							BaseType_t r2 = xQueueReceive(main_q_hdl, &qi, portMAX_DELAY);
							if (r2 != pdTRUE) continue;
							if (qi.q_evt_type != Q_EVENT_KEYPAD) continue;
							r2 = xQueueReceive(button_events_q_hdl, &bs2, 0);
							if (r2 == pdTRUE && bs2.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
								break;
						}

						ListenerRequestStop();
						m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
						m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
						vTaskDelay(50);
					}
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;
				}

				case 2: /* NFC Fuzzer */
					nfc_tool_fuzzer();
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;

				case 3: /* Write UID */
					nfc_utils_write_uid_run();
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;

				case 4: /* Wipe Tag */
					nfc_utils_wipe_tag_run();
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;

				case 5: /* Cyborg Detector */
					nfc_tool_cyborg_detector();
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;

				case 6: /* Read NDEF */
					nfc_tool_read_ndef();
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;

				case 7: /* NDEF Maker */
					nfc_tool_write_ndef();
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;

				case 8: /* Restore Dump */
					nfc_tool_restore_dump();
					m1_uiView_display_update(X_MENU_UPDATE_REFRESH);
					break;

				default:
					break;
			}
		}
		else if (this_button_status.event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK)
		{
			m1_uiView_display_update(X_MENU_UPDATE_MOVE_UP);
		}
		else if (this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK)
		{
			m1_uiView_display_update(X_MENU_UPDATE_MOVE_DOWN);
		}
	}

	return 1;
}


/*============================================================================*/
 /* @brief nfc_utils_gui_create - Create and initialize NFC utils view
 * 
 * Initializes the utils view and triggers an update.
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_utils_gui_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
 /* @brief nfc_utils_gui_destroy - Destroy NFC utils view and cleanup resources
 * 
 * Cleans up the utils view by turning off LED blink indication.
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_utils_gui_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

/*============================================================================*/
 /* @brief nfc_utils_gui_update - Update NFC utils view display
 * 
 * Updates the utils menu display.
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_utils_gui_update(uint8_t param)
{
	m1_gui_submenu_update(m1_nfc_tool_options, NFC_TOOL_OPTIONS_COUNT, 0, param);
}

/*============================================================================*/
 /* @brief nfc_utils_gui_message - Process messages for NFC utils view
 * 
 * Handles messages from the main queue, primarily keypad events.
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_utils_gui_message(void)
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
			ret_val = nfc_utils_kp_handler();
		}
		else
		{
			; // Do other things for this task
		}
	} 

	return ret_val;
}

/*============================================================================*/
/**
 * @brief nfc_utils_gui_init - Initialize and register NFC utils view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC utils view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_utils_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_UTILS, nfc_utils_gui_create, nfc_utils_gui_update, nfc_utils_gui_destroy, nfc_utils_gui_message);
}

static bool nfc_info_mykey_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result)
{
    if (!ctx || ctx->head.family != M1NFC_FAM_ST25TB || !ctx->dump.has_dump ||
        !ctx->dump.data || ctx->dump.unit_size != NFC_ST25TB_BLOCK_SIZE)
        return false;
    return nfc_supported_parse_st25tb(
        ctx->st25tb.type, ctx->dump.data, ctx->dump.unit_count * ctx->dump.unit_size,
        ctx->dump.valid_bits, ctx->dump.valid_bits_bytes,
        ctx->st25tb.system_otp_valid ? ctx->st25tb.system_otp : NULL, result);
}

/*============================================================================*/
/**
 * @brief nfc_info_kp_handler - Handle keypad input for NFC info view
 * 
 * Processes button events in the NFC info view:
 * - BACK: Return to submenu with saved cursor index
 * - RIGHT: Switch to page dump view (param = 1)
 * - UP/DOWN: Scroll Type 2 pages or select DESFire, EMV, and MyKey details
 * 
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_info_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
		{
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);// Return submenu to stored index
		}
		else if (this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK)
		{
			if (s_info_mode == 1)
			{
				nfc_run_ctx_t *ctx = nfc_ctx_get();
				if (ctx && ctx->head.tech == M1NFC_TECH_F)
				{
					uint8_t pages = 3U;
					nfc_supported_result_t result;
					if (nfc_info_aic_parse(ctx, &result)) pages = 5U;
					s_info_detail_page = (s_info_detail_page + 1U) % pages;
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_DESFIRE)
				{
					nfc_supported_result_t result;
					uint8_t pages = (nfc_info_clipper_parse(ctx, &result) ||
						                 nfc_info_opal_parse(ctx, &result)) ? 2U : 5U;
					s_info_detail_page = (s_info_detail_page + 1U) % pages;
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_EMV)
					s_info_detail_page = (s_info_detail_page + 1U) % 2U;
				else if (ctx && ctx->head.family == M1NFC_FAM_ST25TB)
				{
					nfc_supported_result_t result;
					if (nfc_info_mykey_parse(ctx, &result))
						s_info_detail_page = (s_info_detail_page + 1U) % 2U;
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_CLASSIC &&
				         ctx->dump.has_dump && ctx->dump.unit_size == 16U)
				{
					nfc_supported_result_t result;
					if (nfc_supported_parse_classic(ctx->dump.data,
					        ctx->dump.unit_count * ctx->dump.unit_size,
					        ctx->dump.valid_bits, ctx->dump.valid_bits_bytes,
					        ctx->head.uid, ctx->head.uid_len, &result) &&
					    (result.type == NFC_SUPPORTED_BANAPASS || result.type == NFC_SUPPORTED_UMARSH ||
					     result.type == NFC_SUPPORTED_SMARTRIDER || result.type == NFC_SUPPORTED_BIP ||
						     result.type == NFC_SUPPORTED_CHARLIECARD || result.type == NFC_SUPPORTED_KAZAN ||
						     result.type == NFC_SUPPORTED_ZOLOTAYA_KORONA || result.type == NFC_SUPPORTED_SAFLOK ||
							     result.type == NFC_SUPPORTED_PLANTAIN || result.type == NFC_SUPPORTED_TROIKA ||
							     result.type == NFC_SUPPORTED_SOCIAL_MOSCOW ||
							     (result.type >= NFC_SUPPORTED_SZPPK && result.type <= NFC_SUPPORTED_SEVPPK)))
					{
						uint8_t pages = (result.type >= NFC_SUPPORTED_SZPPK && result.type <= NFC_SUPPORTED_SEVPPK) ?
                                1U + (result.plantain_tickets[1].marker != 0U) :
                                result.type == NFC_SUPPORTED_SOCIAL_MOSCOW ?
                                1U + (uint8_t)result.mosgortrans[0].valid +
                                    (uint8_t)result.mosgortrans[1].valid : result.type == NFC_SUPPORTED_TROIKA ?
                                (0U + (uint8_t)result.mosgortrans[0].valid + (uint8_t)result.mosgortrans[1].valid +
                                 (uint8_t)result.mosgortrans[2].valid) : result.type == NFC_SUPPORTED_PLANTAIN ?
                                2U + (result.plantain_tickets[0].marker != 0U) +
                                     (result.plantain_tickets[1].marker != 0U) :
                                (result.type == NFC_SUPPORTED_ZOLOTAYA_KORONA ||
						                 result.type == NFC_SUPPORTED_SAFLOK) ? 4U :
						                (result.type == NFC_SUPPORTED_BIP ||
						                 result.type == NFC_SUPPORTED_CHARLIECARD) ? 3U : 2U;
						s_info_detail_page = (s_info_detail_page + 1U) % pages;
					}
				}
			}
			if (s_info_mode == 1)
				{
					nfc_run_ctx_t *ctx = nfc_ctx_get();
					if (ctx && ctx->head.family == M1NFC_FAM_ULTRALIGHT && ctx->dump.has_dump)
					{
						nfc_supported_result_t result;
						if (nfc_supported_parse_ultralight_c(ctx->t2t.ultralight_c, ctx->dump.data,
						        ctx->dump.unit_count * ctx->dump.unit_size,
						        ctx->dump.valid_bits, ctx->dump.valid_bits_bytes, &result))
							s_info_detail_page = (s_info_detail_page + 1U) % 4U;
							else if (nfc_info_ventra_parse(ctx, &result))
								s_info_detail_page = (s_info_detail_page + 1U) % 2U;
					}
				}
				m1_uiView_display_update(1); // Configure the next page with param up count each time you press right button
		}
		else if(this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK )
		{
			// Do other things for this task, if needed
		}
		else if(this_button_status.event[BUTTON_UP_KP_ID]==BUTTON_EVENT_CLICK )
		{
			if (s_info_mode==1)
			{
				nfc_run_ctx_t *ctx = nfc_ctx_get();
				if (ctx && ctx->head.family == M1NFC_FAM_EMV && s_info_detail_page == 1U)
				{
					if (s_info_emv_transaction > 0)
					{
						s_info_emv_transaction--;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_ST25TB &&
				         s_info_detail_page == 1U)
				{
					nfc_supported_result_t result;
					if (nfc_info_mykey_parse(ctx, &result) && s_info_mykey_transaction > 0)
					{
						s_info_mykey_transaction--;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_DESFIRE && s_info_detail_page == 1U)
				{
					nfc_supported_result_t result;
					if (nfc_info_clipper_parse(ctx, &result) && s_info_history_index > 0)
					{
						s_info_history_index--;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_DESFIRE &&
				    s_info_detail_page >= 2U)
				{
					if (s_info_desfire_app > 0)
					{
						s_info_desfire_app--;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_CLASSIC && s_info_detail_page >= 1U)
                    {
                        nfc_supported_result_t result;
                        if (nfc_supported_parse_classic(ctx->dump.data,
                                ctx->dump.unit_count * ctx->dump.unit_size,
                                ctx->dump.valid_bits, ctx->dump.valid_bits_bytes,
                                ctx->head.uid, ctx->head.uid_len, &result) &&
                            (result.type == NFC_SUPPORTED_SMARTRIDER ||
                             result.type == NFC_SUPPORTED_CHARLIECARD) && s_info_history_index > 0)
                        {
                            s_info_history_index--;
                            m1_uiView_display_update(1);
                        }
                    }
                    else if (s_page_scroll > 0)
				{
					s_page_scroll--;
					m1_uiView_display_update(1);
				}
			}
		}
		else if(this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )
		{
			if (s_info_mode==1)   // Navigate only in Page View
			{
				nfc_run_ctx_t *ctx = nfc_ctx_get();
				if (ctx && ctx->head.family == M1NFC_FAM_EMV && s_info_detail_page == 1U)
				{
					if (s_info_emv_transaction + 1U < ctx->emv.transaction_count)
					{
						s_info_emv_transaction++;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_ST25TB &&
				         s_info_detail_page == 1U)
				{
					nfc_supported_result_t result;
					if (nfc_info_mykey_parse(ctx, &result) &&
					    s_info_mykey_transaction + 1U < result.history_count)
					{
						s_info_mykey_transaction++;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_DESFIRE && s_info_detail_page == 1U)
				{
					nfc_supported_result_t result;
					if (nfc_info_clipper_parse(ctx, &result) &&
					    s_info_history_index + 1U < result.clipper_history_count)
					{
						s_info_history_index++;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_DESFIRE &&
				    s_info_detail_page >= 2U)
				{
					if (s_info_desfire_app + 1U < ctx->desfire.app_count)
					{
						s_info_desfire_app++;
						m1_uiView_display_update(1);
					}
				}
				else if (ctx && ctx->head.family == M1NFC_FAM_CLASSIC && s_info_detail_page >= 1U)
                {
                    nfc_supported_result_t result;
                    if (nfc_supported_parse_classic(ctx->dump.data,
                            ctx->dump.unit_count * ctx->dump.unit_size,
                            ctx->dump.valid_bits, ctx->dump.valid_bits_bytes,
                            ctx->head.uid, ctx->head.uid_len, &result) &&
                        (result.type == NFC_SUPPORTED_SMARTRIDER ||
                         result.type == NFC_SUPPORTED_CHARLIECARD) &&
                        s_info_history_index + 1U < (result.type == NFC_SUPPORTED_CHARLIECARD ?
                                                    10U : result.smartrider_trip_count))
                    {
                        s_info_history_index++;
                        m1_uiView_display_update(1);
                    }
                }
                else
                {
                    uint16_t total = nfc_ctx_get_t2t_page_count();
					if (total > 0)
					{
						                            uint16_t max_scroll = // Maximum value of the starting index = total_pages - number of lines in Hanwha face
							(total > NFC_INFO_LINES_PER_SCREEN)
							? (total - NFC_INFO_LINES_PER_SCREEN)
							: 0;

						if (s_page_scroll < max_scroll)
						{
							s_page_scroll++;
							m1_uiView_display_update(1);
						}
					}
				}
			}
		} // else if(this_button_status.event[BUTTON_DOWN_KP_ID]==BUTTON_EVENT_CLICK )
	} // if (ret==pdTRUE)

	return 1;
}


/*============================================================================*/
/**
 * @brief nfc_info_gui_create - Create and initialize NFC info view
 * 
 * Initializes the info view by resetting info mode to 0 (summary screen)
 * and page scroll index to 0.
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_info_gui_create(uint8_t param)
{
	s_info_mode   = 0;  // Initially, the Summary Information Screen
    s_page_scroll = 0;  // Page Viewer Start Index 0
    s_info_detail_page = 0;
    s_info_desfire_app = 0;
    s_info_emv_transaction = 0;
    s_info_mykey_transaction = 0;
    s_info_history_index = 0;

	m1_uiView_display_update(param);
}

/*============================================================================*/
/**
 * @brief nfc_info_gui_destroy - Destroy NFC info view and cleanup resources
 * 
 * Cleans up the info view by turning off LED blink indication.
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_info_gui_destroy(uint8_t param)
{
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

/*============================================================================*/
/**
 * @brief nfc_info_gui_update - Update NFC info view display
 * 
 * Updates the display based on the info mode:
 * - param 0: Shows default card information screen (summary)
 * - param 1: Shows card sector/page dump view
 * 
 * @param[in] param View update parameter (0 = summary, 1 = page dump)
 * @retval None
 */
/*============================================================================*/
static void nfc_info_gui_update(uint8_t param)
{
    if (param==0)
    {
		//Default Card Information Screen
        s_info_mode = 0;
        s_info_detail_page = 0;
    s_info_desfire_app = 0;
    s_info_emv_transaction = 0;
    s_info_mykey_transaction = 0;
    s_info_history_index = 0;
		nfc_info_drawing();
    }
    else
    {	//Card Sector, Page Dump View
        s_info_mode = 1;
        m1_nfc_info_more_draw();
    }
}

/*============================================================================*/
/**
 * @brief nfc_info_gui_message - Process messages for NFC info view
 * 
 * Handles messages from the main queue, primarily keypad events.
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_info_gui_message(void)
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
			ret_val = nfc_info_kp_handler();
		}
		else
		{
			; // Do other things for this task
		}
	}

	return ret_val;
}

/*============================================================================*/
/**
 * @brief nfc_info_gui_init - Initialize and register NFC info view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC info view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_info_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_INFO, nfc_info_gui_create, nfc_info_gui_update, nfc_info_gui_destroy, nfc_info_gui_message);
}

/**
 * @brief nfc_info_drawing - Draw NFC card information summary screen
 * 
 * Displays the default card information screen showing:
 * - Technology type (ISO14443A/B/F/V)
 * - Card family/type name
 * - UID (Unique Identifier)
 * - ATQA and SAK values (for ISO14443A cards)
 * 
 * @retval None
 */
static void nfc_info_drawing(void)
{
    nfc_run_ctx_t* c = nfc_ctx_get();

    char type_str[32];
    char family_str[32];
    char uid_str[3 * 10 + 1];   // UID Up to 10 bytes "AA BB ...\0"
    char atqa_str[8];           // "44 00\0"
    char sak_str[4];            // "08\0"

    strcpy(type_str,   "No NFC context");
    family_str[0] = '\0';
    uid_str[0]    = '\0';
    strcpy(atqa_str, "-- --");
    strcpy(sak_str,  "--");

    if (c && c->head.uid_len > 0)
    {
        /* 1) Tech → Type string */
        switch (c->head.tech)
        {
        	case M1NFC_TECH_A: // enum value is based on nfc_ctx.h
        		strcpy(type_str, "ISO14443A / NFC-A");
        		break;
        	case M1NFC_TECH_B:
        		strcpy(type_str, "ISO14443B / NFC-B");
        		break;
        	case M1NFC_TECH_F:
        		strcpy(type_str, "Felica / NFC-F");
        		break;
        	case M1NFC_TECH_V:
        		strcpy(type_str, "ISO15693 / NFC-V");
        		break;
        	default:
        		strcpy(type_str, "Unknown TECH");
        		break;
        }

		/* 2) Family → title string
         * Reuse the title_text created by nfc_ctx_refresh_ui()
         */
        if (c->ui.title_text[0] != '\0')
        {
            strncpy(family_str, c->ui.title_text, sizeof(family_str) - 1);
            family_str[sizeof(family_str) - 1] = '\0';
        }
        else
        {
            strcpy(family_str, "Unknown family");
        }

        /* 3) UID: "AA BB CC ..." */
        snprintf(uid_str, sizeof(uid_str),
                 "%s", hex2Str(c->head.uid, c->head.uid_len));

        /* 4) ATQA / SAK */
        if (c->head.a.has_atqa)
        {
            snprintf(atqa_str, sizeof(atqa_str),
                     "%02X %02X", c->head.a.atqa[0], c->head.a.atqa[1]);
        }
        if (c->head.a.has_sak)
        {
            snprintf(sak_str, sizeof(sak_str),
                     "%02X", c->head.a.sak);
        }
    }

    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    m1_u8g2_firstpage(); 

    u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    u8g2_DrawStr(&m1_u8g2, 2, 12, type_str);

    u8g2_DrawStr(&m1_u8g2, 2, 22, family_str);

    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    u8g2_DrawStr(&m1_u8g2, 2, 32, "UID:");
    u8g2_DrawStr(&m1_u8g2, 25, 32, uid_str);

    u8g2_DrawStr(&m1_u8g2, 2, 42,  "ATQA:");
    u8g2_DrawStr(&m1_u8g2, 40, 42, atqa_str);
    u8g2_DrawStr(&m1_u8g2, 80, 42, "SAK:");
    u8g2_DrawStr(&m1_u8g2, 105, 42, sak_str);

    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, "More", arrowright_8x8);

    m1_u8g2_nextpage(); 
}

/*============================================================================*/
static bool nfc_resource_lookup(const char *path, const char *key, char *name, size_t capacity)
{
    flipper_file_t file;
    if (!ff_open(&file, path)) return false;
    bool found = false;
    while (ff_read_line(&file)) {
        if (ff_parse_kv(&file) && strcmp(ff_get_key(&file), key) == 0) {
            strncpy(name, ff_get_value(&file), capacity - 1U);
            name[capacity - 1U] = '\0';
            found = true;
            break;
        }
    }
    ff_close(&file);
    return found;
}

static bool nfc_resource_name(const char *path, uint16_t id, char *name, size_t capacity)
{
    char key[6];
    snprintf(key, sizeof(key), "%04X", id);
    return nfc_resource_lookup(path, key, name, capacity);
}

static bool nfc_skylanders_name(uint16_t id, char *name, size_t capacity)
{
    return nfc_resource_name("0:/NFC/assets/skylanders.nfc", id, name, capacity);
}

static void nfc_charlie_gate(uint16_t id, char *name, size_t capacity)
{
    char key[6];
    snprintf(key, sizeof(key), "%u", id);
    if (!nfc_resource_lookup("0:/NFC/assets/charlie_gates.nfc", key, name, capacity))
        snprintf(name, capacity, "Gate #%u", id);
}

static void nfc_plantain_station(uint16_t id, char *name, size_t capacity)
{
    if (!nfc_resource_name("0:/NFC/assets/sz_id.nfc", id, name, capacity))
        snprintf(name, capacity, "1E%04X", id);
}

static void nfc_charlie_type(uint16_t id, char *name, size_t capacity)
{
    char key[6];
    snprintf(key, sizeof(key), "%u", id);
    if (!nfc_resource_lookup("0:/NFC/assets/charlie_types.nfc", key, name, capacity))
        snprintf(name, capacity, "Unknown-%u", id);
}

static void nfc_clipper_agency(uint16_t id, char *name, size_t capacity)
{
    char key[6];
    snprintf(key, sizeof(key), "%04X", id);
    if (!nfc_resource_lookup("0:/NFC/assets/clipper_agencies.nfc", key, name, capacity))
        snprintf(name, capacity, "Unknown");
}

static void nfc_clipper_zone(uint16_t agency, uint16_t zone, char *name, size_t capacity)
{
    char key[12];
    snprintf(key, sizeof(key), "%04X:%04X", agency, zone);
    if (!nfc_resource_lookup("0:/NFC/assets/clipper_zones.nfc", key, name, capacity))
        snprintf(name, capacity, "Unknown");
}

static void nfc_ppk_variant_station(nfc_supported_type_t type, uint16_t id,
                                    char *name, size_t capacity)
{
    if (type == NFC_SUPPORTED_SZPPK) {
        nfc_plantain_station(id, name, capacity);
        return;
    }
    char key[6];
    snprintf(key, sizeof(key), "%04X", id);
    const char *path = type == NFC_SUPPORTED_SKPPK ?
                       "0:/NFC/assets/sk_id.nfc" : "0:/NFC/assets/sev_id.nfc";
    if (!nfc_resource_lookup(path, key, name, capacity))
        snprintf(name, capacity, "1F%04X", id);
}

static bool nfc_aic_table_read(void *context, uint32_t offset, uint8_t *value)
{
    FIL *file = context;
    if (offset >= NFC_AIC_TABLES_SIZE || f_lseek(file, offset) != FR_OK) return false;
    return m1_fb_read_from_file(file, (char *)value, 1) == 1U;
}

static bool nfc_info_aic_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result)
{
    if (!ctx || ctx->head.tech != M1NFC_TECH_F || !ctx->dump.has_dump ||
        ctx->dump.unit_size != FELICA_BLOCK_SIZE ||
        !nfc_supported_parse_felica(ctx->felica.pmm, ctx->dump.data,
            ctx->dump.unit_count * ctx->dump.unit_size,
            ctx->dump.valid_bits, ctx->dump.valid_bits_bytes, result))
        return false;

    FIL file;
    if (m1_fb_open_file(&file, "0:/NFC/assets/aic_tables.bin") != 0) return true;
    uint8_t decrypted[16];
    result->aic_data_valid = nfc_aic_decrypt_spad(ctx->dump.data, decrypted,
                                                  nfc_aic_table_read, &file);
    if (result->aic_data_valid) {
        result->access_bcd_valid = true;
        for (uint8_t i = 0; i < 10U; i++) {
            result->aic_access_code[i * 2U] = decrypted[i + 6U] >> 4U;
            result->aic_access_code[i * 2U + 1U] = decrypted[i + 6U] & 0x0FU;
            if (result->aic_access_code[i * 2U] > 9U ||
                result->aic_access_code[i * 2U + 1U] > 9U)
                result->access_bcd_valid = false;
        }
        result->access_preamble_valid = result->aic_access_code[0] == 5U;
        if (result->access_bcd_valid && result->access_preamble_valid)
            result->aic_serial_valid = nfc_aic_decode_access(
                result->aic_access_code, result->aic_serial, &result->aic_crc_valid,
                nfc_aic_table_read, &file);
    }
    m1_fb_close_file(&file);
    return true;
}

static void nfc_info_page_start(const char *title)
{
    m1_u8g2_firstpage();
    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
    u8g2_DrawStr(&m1_u8g2, 2, 12, title);
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
}

static void nfc_info_drawf(char *text, size_t capacity, uint8_t x, uint8_t y,
                           const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(text, capacity, format, args);
    va_end(args);
    u8g2_DrawStr(&m1_u8g2, x, y, text);
}

static void nfc_info_money(char *text, size_t capacity, const char *label,
                           uint32_t amount, const char *currency, uint8_t y)
{
    snprintf(text, capacity, "%s: %lu.%02lu %s", label,
             (unsigned long)(amount / 100U), (unsigned long)(amount % 100U), currency);
    u8g2_DrawStr(&m1_u8g2, 2, y, text);
}

static void nfc_info_date(char *text, size_t capacity, const char *label,
                          const nfc_supported_datetime_t *date, uint8_t y)
{
    if (date->year == 0) return;
    snprintf(text, capacity, "%s: %04u-%02u-%02u", label,
             date->year, date->month, date->day);
    u8g2_DrawStr(&m1_u8g2, 2, y, text);
}

static void nfc_info_bip_transactions(const char *title,
                                      const nfc_supported_bip_transaction_t *entries,
                                      uint8_t count, bool top_up)
{
    char text[48];
    nfc_info_page_start(title);
    for (uint8_t i = 0U; i < count && i < 3U; i++) {
        const nfc_supported_bip_transaction_t *entry = &entries[i];
        nfc_info_drawf(text, sizeof(text), 2, 22U + i * 14U,
                       "%c$%u %02u/%02u %02u:%02u", top_up ? '+' : '-',
                       entry->amount, entry->datetime.day, entry->datetime.month,
                       entry->datetime.hour, entry->datetime.minute);
    }
}

static bool nfc_info_format_words(char *text, size_t capacity,
                                  const uint16_t *words, uint8_t count)
{
    if (count > 4U) return false;
    uint8_t data[8];
    for (uint8_t i = 0; i < count; i++) {
        data[i * 2U] = words[i] >> 8;
        data[i * 2U + 1U] = words[i];
    }
    return nfc_desfire_format_hex(text, capacity, data, count * 2U, 1);
}

static bool nfc_desfire_detail_header(nfc_run_ctx_t *ctx, const char *title, uint8_t *app)
{
    char text[32];
    uint8_t count = ctx->desfire.app_count;
    *app = s_info_desfire_app < count ? s_info_desfire_app : 0;
    if (count > 0)
        snprintf(text, sizeof(text), "%s %u/%u", title, *app + 1U, count);
    else
        snprintf(text, sizeof(text), "%s", title);
    nfc_info_page_start(text);
    if (count == 0) {
        u8g2_DrawStr(&m1_u8g2, 2, 32, "No applications");
        return false;
    }
    snprintf(text, sizeof(text), "App %02X%02X%02X",
             ctx->desfire.app_ids[*app][0], ctx->desfire.app_ids[*app][1],
             ctx->desfire.app_ids[*app][2]);
    u8g2_DrawStr(&m1_u8g2, 2, 22, text);
    return true;
}

static void nfc_desfire_key_lines(uint8_t flags, uint8_t max_keys, uint8_t key_type,
                                  const uint8_t *versions, uint8_t version_count, uint8_t y)
{
    char text[64];
    snprintf(text, sizeof(text), "Key flags: %02X", flags);
    u8g2_DrawStr(&m1_u8g2, 2, y, text);
    snprintf(text, sizeof(text), "Max keys: %u  Type: %X", max_keys, key_type);
    u8g2_DrawStr(&m1_u8g2, 2, y + 10U, text);
    snprintf(text, sizeof(text), "Versions read: %u", version_count);
    u8g2_DrawStr(&m1_u8g2, 2, y + 20U, text);
    if (versions) {
        if (version_count > 4U) version_count = 4U;
        strcpy(text, "V:");
        if (version_count > 0 &&
            nfc_desfire_format_hex(text + 2, sizeof(text) - 2U, versions, version_count, 1))
            u8g2_DrawStr(&m1_u8g2, 2, y + 30U, text);
    }
}

static bool nfc_info_desfire_file(nfc_run_ctx_t *ctx, const uint8_t app_id[3],
                                  uint8_t file_id, size_t minimum_length,
                                  nfc_supported_desfire_file_t *input)
{
    if (!ctx || ctx->head.family != M1NFC_FAM_DESFIRE || !ctx->dump.data) return false;
    for (uint8_t app = 0; app < ctx->desfire.app_count && app < NFC_DESFIRE_APP_LIMIT; app++) {
        if (memcmp(ctx->desfire.app_ids[app], app_id, 3) != 0) continue;
        for (uint8_t file = 0; file < ctx->desfire.file_counts[app] &&
             file < NFC_DESFIRE_FILE_MAX; file++) {
            if (ctx->desfire.file_ids[app][file] != file_id) continue;
            uint16_t offset = ctx->desfire.file_data_offsets[app][file];
            uint16_t length = ctx->desfire.file_data_lengths[app][file];
            if (length < minimum_length || offset > NFC_DUMP_BUF_SIZE ||
                length > NFC_DUMP_BUF_SIZE - offset)
                continue;
            nfc_desfire_file_settings_info_t settings;
            if (!nfc_desfire_file_settings_parse(ctx->desfire.file_settings[app][file],
                    ctx->desfire.file_settings_len[app][file], &settings))
                continue;
            *input = (nfc_supported_desfire_file_t) {
                .data = ctx->dump.data + offset, .data_length = length,
                .declared_size = settings.size, .file_type = settings.type,
            };
            return true;
        }
    }
    return false;
}

static bool nfc_info_myki_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result)
{
    nfc_supported_desfire_file_t input;
    return nfc_info_desfire_file(ctx, (const uint8_t *)"\x00\x11\xF2", 0x0F, 8, &input) &&
           nfc_supported_parse_myki(&input, result);
}

static bool nfc_info_itso_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result)
{
    nfc_supported_desfire_file_t input;
    return nfc_info_desfire_file(ctx, (const uint8_t *)"\x16\x02\xA0", 0x0F, 32, &input) &&
           nfc_supported_parse_itso(&input, result);
}

static bool nfc_info_opal_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result)
{
    nfc_supported_desfire_file_t input;
    return nfc_info_desfire_file(ctx, (const uint8_t *)"\x31\x45\x53", 0x07, 16, &input) &&
           nfc_supported_parse_opal(&input, result);
}

static bool nfc_info_ventra_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result)
{
    if (!ctx || ctx->head.family != M1NFC_FAM_ULTRALIGHT || !ctx->dump.has_dump) return false;
    m1_time_t rtc;
    m1_get_datetime(&rtc);
    nfc_supported_datetime_t now = {
        .year = rtc.year, .month = rtc.month, .day = rtc.day,
        .hour = rtc.hour, .minute = rtc.minute, .second = rtc.second,
    };
    return nfc_supported_parse_ventra(ctx->dump.data,
        ctx->dump.unit_count * ctx->dump.unit_size,
        ctx->dump.valid_bits, ctx->dump.valid_bits_bytes, &now, result);
}

static bool nfc_info_clipper_parse(nfc_run_ctx_t *ctx, nfc_supported_result_t *result)
{
    static const uint8_t apps[][3] = {{0x90, 0x11, 0xF2}, {0x91, 0x11, 0xF2}};
    for (uint8_t i = 0; i < 2U; i++) {
        nfc_supported_desfire_file_t identity, cash, index, history;
        if (nfc_info_desfire_file(ctx, apps[i], 8, 5, &identity) &&
            nfc_info_desfire_file(ctx, apps[i], 2, 32, &cash) &&
            nfc_info_desfire_file(ctx, apps[i], 6, 16, &index) &&
            nfc_info_desfire_file(ctx, apps[i], 14, 512, &history) &&
            nfc_supported_parse_clipper(&identity, &cash, &index, &history, i == 1U, result))
            return true;
    }
    return false;
}

static void nfc_info_troika(const nfc_supported_result_t *result);

static void nfc_info_social(const nfc_supported_result_t *result)
{
    char text[56];
    if (s_info_detail_page == 0U) {
        nfc_info_page_start("Social Moscow");
        nfc_info_drawf(text, sizeof(text), 2, 20, "Number: %llu",
                       (unsigned long long)result->social_number);
        nfc_info_drawf(text, sizeof(text), 2, 32, "Code:%06lX Region:%02X Check:%X",
                       (unsigned long)result->social_code, result->social_region,
                       result->social_control);
        nfc_info_drawf(text, sizeof(text), 2, 44, "OMC: %llX",
                       (unsigned long long)result->social_omc);
        nfc_info_drawf(text, sizeof(text), 2, 58, "Valid: %02X/%02X %02X%02X",
                       result->valid_to.month, result->valid_to.year % 100U,
                       result->valid_to.day, result->valid_to.hour);
        return;
    }
    uint8_t page = s_info_detail_page - 1U;
    s_info_detail_page = page;
    nfc_info_troika(result);
    s_info_detail_page = page + 1U;
}

static void nfc_info_troika(const nfc_supported_result_t *result)
{
    static const char *const names[] = {"Troika Metro", "Troika Ediny", "Troika TAT"};
    uint8_t selected = 0;
    for (uint8_t i = 0; i < 3U; i++) {
        if (!result->mosgortrans[i].valid) continue;
        if (selected++ != s_info_detail_page) continue;
        const nfc_mosgortrans_record_t *record = &result->mosgortrans[i];
        char text[56];
        nfc_info_page_start(result->type == NFC_SUPPORTED_SOCIAL_MOSCOW ?
                            (i == 0U ? "Social Metro" : "Social Ground") : names[i]);
        nfc_info_drawf(text, sizeof(text), 2, 20, "Number: %010lu",
                       (unsigned long)record->number);
        nfc_info_drawf(text, sizeof(text), 2, 30, "Use before: %02u/%02u/%04u",
                       record->use_before.day, record->use_before.month, record->use_before.year);
        nfc_info_drawf(text, sizeof(text), 2, 40, "Valid: %02u/%02u/%04u-%02u/%02u/%04u",
                       record->valid_from.day, record->valid_from.month, record->valid_from.year,
                       record->valid_to.day, record->valid_to.month, record->valid_to.year);
        if (record->layout == 0xE1U || record->layout == 0xE3U || record->layout == 0xE5U)
            nfc_info_drawf(text, sizeof(text), 2, 50, "Balance:%lu RUB Validator:%u",
                           (unsigned long)record->remaining_funds, record->validator);
        else
            nfc_info_drawf(text, sizeof(text), 2, 50, "Trips:%u Left:%u Validator:%u",
                           record->total_trips, record->remaining_trips, record->validator);
        if (record->fare != 0U)
            nfc_info_drawf(text, sizeof(text), 2, 60, "Fare: %s",
                           record->fare == 1U ? "Single" :
                           record->fare == 2U ? "90 minutes" : "Unknown");
        else if (record->transfer.year != 0U)
            nfc_info_drawf(text, sizeof(text), 2, 60, "Switch: %02u/%02u/%04u %02u:%02u",
                           record->transfer.day, record->transfer.month, record->transfer.year,
                           record->transfer.hour, record->transfer.minute);
        else if (record->metro_trip.year != 0U)
            nfc_info_drawf(text, sizeof(text), 2, 60, "(M): %02u/%02u/%04u %02u:%02u",
                           record->metro_trip.day, record->metro_trip.month, record->metro_trip.year,
                           record->metro_trip.hour, record->metro_trip.minute);
        else if (record->trip.year != 0U)
            nfc_info_drawf(text, sizeof(text), 2, 60, "Trip: %02u/%02u/%04u %02u:%02u:%02u",
                           record->trip.day, record->trip.month, record->trip.year,
                           record->trip.hour, record->trip.minute, record->trip.second);
        else if (record->transport != 0U)
            nfc_info_drawf(text, sizeof(text), 2, 60, "Transport: %s",
                           record->transport == 1U ? "Metro" :
                           record->transport == 2U ? "Ground" :
                           record->transport == 3U ? "Monorail" : "MCC");
        return;
    }
}

static const char *nfc_plantain_ticket_type(uint8_t marker)
{
    switch (marker) {
    case 0x02: return "5 days unlimited";
    case 0x06: return "10 rides";
    case 0x18: return "30 days unlimited";
    case 0x1B: return "20 rides";
    case 0x33: return "1 ride";
    case 0x34: return "2 rides Mon-Fri";
    case 0x35: return "2 rides Fri-Mon";
    case 0x36: return "2 rides Sat-Mon";
    default: return "Unknown ticket";
    }
}

static void nfc_info_plantain(const nfc_supported_result_t *result)
{
    char text[64];
    bool variant = result->type >= NFC_SUPPORTED_SZPPK && result->type <= NFC_SUPPORTED_SEVPPK;
    if (!variant && s_info_detail_page == 0U) {
        nfc_info_page_start("Plantain");
        nfc_info_drawf(text, sizeof(text), 2, 20, "Number: %llu",
                       (unsigned long long)result->card_number);
        nfc_info_drawf(text, sizeof(text), 2, 32, "Balance: %lu RUB",
                       (unsigned long)result->balance);
        nfc_info_drawf(text, sizeof(text), 2, 42, "Metro:%u Ground:%u",
                       result->plantain_metro, result->plantain_ground);
        nfc_info_drawf(text, sizeof(text), 2, 52, "Trip: %02u/%02u/%04u %02u:%02u",
                       result->plantain_last_trip.day, result->plantain_last_trip.month,
                       result->plantain_last_trip.year, result->plantain_last_trip.hour,
                       result->plantain_last_trip.minute);
        nfc_info_drawf(text, sizeof(text), 2, 62, "Validator:%u Fare:%u RUB",
                       result->plantain_validator, result->plantain_fare);
        return;
    }
    if (!variant && s_info_detail_page == 1U) {
        nfc_info_page_start("Plantain refill");
        nfc_info_drawf(text, sizeof(text), 2, 24, "%02u/%02u/%04u %02u:%02u",
                       result->plantain_last_payment.day, result->plantain_last_payment.month,
                       result->plantain_last_payment.year, result->plantain_last_payment.hour,
                       result->plantain_last_payment.minute);
        nfc_info_drawf(text, sizeof(text), 2, 42, "Amount: %lu RUB",
                       (unsigned long)result->plantain_payment_amount);
        nfc_info_drawf(text, sizeof(text), 2, 58, "PPK keys: %s",
                       result->plantain_ppk_keys ? "Yes" : "No");
        return;
    }
    uint8_t ticket_index = variant ? s_info_detail_page : s_info_detail_page - 2U;
    const nfc_supported_plantain_ticket_t *ticket = &result->plantain_tickets[ticket_index];
    if (variant) {
        const char *title = result->type == NFC_SUPPORTED_SZPPK ? "SZPPK ticket" :
                            result->type == NFC_SUPPORTED_SKPPK ? "SKPPK ticket" : "SevPPK ticket";
        snprintf(text, sizeof(text), "%s %u", title, ticket_index + 1U);
    } else {
        snprintf(text, sizeof(text), "PPK ticket %u", s_info_detail_page - 1U);
    }
    nfc_info_page_start(text);
    nfc_info_drawf(text, sizeof(text), 2, 20, "%s  Left:%u",
                   nfc_plantain_ticket_type(ticket->marker), ticket->rides);
    u8g2_DrawStr(&m1_u8g2, 2, 30, "From:");
    if (variant) nfc_ppk_variant_station(result->type, ticket->departure, text, sizeof(text));
    else nfc_plantain_station(ticket->departure, text, sizeof(text));
    u8g2_DrawStr(&m1_u8g2, 34, 30, text);
    char station[32];
    if (variant) nfc_ppk_variant_station(result->type, ticket->destination, station, sizeof(station));
    else nfc_plantain_station(ticket->destination, station, sizeof(station));
    nfc_info_drawf(text, sizeof(text), 2, 40, "To: %s", station);
    nfc_info_drawf(text, sizeof(text), 2, 50, "%02u/%02u/%04u - %02u/%02u/%04u",
                   ticket->valid_from.day, ticket->valid_from.month, ticket->valid_from.year,
                   ticket->valid_until.day, ticket->valid_until.month, ticket->valid_until.year);
    const char *status = ticket->status == 0U ? "Ready" :
                         ticket->status == 0x80U ? "Entered" :
                         (ticket->status == 0x1EU || (variant && ticket->status == 0x1FU)) ?
                             "Exited" : "Unknown";
    nfc_info_drawf(text, sizeof(text), 2, 60, "%s Dir:%u Count:%u",
                   status, ticket->direction, ticket->count);
}

static const char *nfc_ventra_product(uint8_t product)
{
    switch (product) {
    case 2:
    case 0x1F: return "Single";
    case 3:
    case 0x3F: return "1-Day";
    case 4: return "3-Day";
    default: return "Unknown";
    }
}

static void nfc_info_ventra(const nfc_supported_result_t *result)
{
    static const char *const states[] = {"???", "NEW", "ACT", "USED", "EXP"};
    char text[48];
    if (s_info_detail_page == 0U) {
        snprintf(text, sizeof(text), "Ventra %s (%s)",
                 nfc_ventra_product(result->ventra_product), states[result->ventra_state]);
        nfc_info_page_start(text);
        nfc_info_drawf(text, sizeof(text), 2, 20, "Exp: %04u-%02u-%02u %02u:%02u",
                       result->ventra_soft_expiry.year, result->ventra_soft_expiry.month,
                       result->ventra_soft_expiry.day, result->ventra_soft_expiry.hour,
                       result->ventra_soft_expiry.minute);
        if (result->ventra_rides > 0U)
            nfc_info_drawf(text, sizeof(text), 2, 32, "Rides left: %u", result->ventra_rides);
        nfc_info_drawf(text, sizeof(text), 2, 44, "TVM:%04X Tx:%lu",
                       result->ventra_tvm, (unsigned long)result->operation_count);
        nfc_info_drawf(text, sizeof(text), 2, 58, "Hard: %04u-%02u-%02u",
                       result->expires.year, result->expires.month, result->expires.day);
        return;
    }
    nfc_info_page_start("Ventra transactions");
    for (uint8_t row = 0; row < 2U; row++) {
        uint8_t index = row == 0U ? result->ventra_current : 1U - result->ventra_current;
        const nfc_supported_ventra_transaction_t *transaction = &result->ventra_transactions[index];
        uint8_t y = 24U + row * 24U;
        if (transaction->sequence == 0U) {
            u8g2_DrawStr(&m1_u8g2, 2, y, "-- EMPTY --");
            continue;
        }
        char line = transaction->line < 3U ? "PTB"[transaction->line] : '?';
        if (transaction->line == 2U)
            nfc_info_drawf(text, sizeof(text), 2, y, "%c %5u %04u-%02u-%02u", line,
                           transaction->location, transaction->datetime.year,
                           transaction->datetime.month, transaction->datetime.day);
        else
            nfc_info_drawf(text, sizeof(text), 2, y, "%c %04X %04u-%02u-%02u", line,
                           transaction->location, transaction->datetime.year,
                           transaction->datetime.month, transaction->datetime.day);
        nfc_info_drawf(text, sizeof(text), 2, y + 10U, "Time: %02u:%02u  Seq:%u",
                       transaction->datetime.hour, transaction->datetime.minute,
                       transaction->sequence);
    }
}

static void nfc_info_saflok(const nfc_supported_result_t *result, bool ultralight)
{
    char text[40];
    if (s_info_detail_page == 0U) {
        nfc_info_page_start(ultralight ? "Saflok UL-C" : "Saflok MFC");
        nfc_info_drawf(text, sizeof(text), 2, 20, "Property: %u", result->saflok_property);
        m1_draw_text_box(&m1_u8g2, 2, 32, M1_LCD_DISPLAY_WIDTH - 4, 10,
                         nfc_supported_saflok_level(result->saflok_level), TEXT_ALIGN_LEFT);
        nfc_info_drawf(text, sizeof(text), 2, 56, "ID:%02X Record:%04X",
                       result->saflok_key_id, result->saflok_key_record);
    } else if (s_info_detail_page == 1U) {
        nfc_info_page_start("Saflok access");
        nfc_info_drawf(text, sizeof(text), 2, 20, "Seq:%04X Pass:%04X",
                       result->saflok_sequence, result->saflok_pass_level);
        nfc_info_drawf(text, sizeof(text), 2, 38, "Opening:%s Override:%s",
                       (result->saflok_flags & 1U) ? "Y" : "N",
                       (result->saflok_flags & 2U) ? "Y" : "N");
        nfc_info_drawf(text, sizeof(text), 2, 54, "LED warning:%s Days:%02X",
                       (result->saflok_flags & 4U) ? "Y" : "N", result->saflok_days);
    } else if (s_info_detail_page == 2U) {
        nfc_info_page_start("Saflok start");
        nfc_info_drawf(text, sizeof(text), 2, 22, "Days: %s",
                       nfc_supported_saflok_days(result->saflok_days));
        nfc_info_drawf(text, sizeof(text), 2, 42, "%04u-%02u-%02u",
                       result->check_in.year, result->check_in.month, result->check_in.day);
        nfc_info_drawf(text, sizeof(text), 2, 56, "%02u:%02u:00",
                       result->check_in.hour, result->check_in.minute);
    } else {
        nfc_info_page_start("Saflok expiry");
        nfc_info_drawf(text, sizeof(text), 2, 22, "%04u-%02u-%02u %02u:%02u",
                       result->expires.year, result->expires.month, result->expires.day,
                       result->expires.hour, result->expires.minute);
        nfc_info_drawf(text, sizeof(text), 2, 50, "Checksum: %s",
                       result->saflok_checksum_valid ? "Valid" : "Invalid");
    }
}

/**
 * @brief m1_nfc_info_more_draw - Draw NFC info more view
 *
 * Draws the NFC info more view with the page information.
 *
 * @retval None
 */
static uint16_t nfc_t2t_pages_draw(uint16_t total, uint16_t start)
{
    char line[32];
    char header[32];
    if (total > 0U) {
        uint16_t max_scroll = total > NFC_INFO_LINES_PER_SCREEN ?
                              total - NFC_INFO_LINES_PER_SCREEN : 0U;
        if (start > max_scroll) start = max_scroll;
    } else {
        start = 0U;
    }

    u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
    m1_u8g2_firstpage();
    u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
    if (total == 0U) {
        u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
        u8g2_DrawStr(&m1_u8g2, 2, 20, "No page data");
        u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
        u8g2_DrawStr(&m1_u8g2, 2, 32, "Only UID-level info");
        u8g2_DrawStr(&m1_u8g2, 2, 42, "available for this tag");
        return start;
    }

    snprintf(header, sizeof(header), "Max %03u  [hex]  | [Asc]", (unsigned)(total - 1U));
    u8g2_DrawStr(&m1_u8g2, 2, 8, header);
    u8g2_DrawStr(&m1_u8g2, 2, 16, "------------------------");
    for (uint8_t row = 0; row < NFC_INFO_LINES_PER_SCREEN; row++) {
        uint16_t page = start + row;
        if (page >= total) break;
        if (!nfc_ctx_format_t2t_page_line(page, line, sizeof(line), settings_show_key_blocks()))
            continue;
        u8g2_DrawStr(&m1_u8g2, 2, 24 + row * 8U, line);
    }
    return start;
}

/*============================================================================*/
void m1_nfc_info_more_draw(void)
{
    nfc_run_ctx_t *felica_ctx = nfc_ctx_get();
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_DESFIRE) {
        nfc_supported_result_t result;
        if (nfc_info_clipper_parse(felica_ctx, &result)) {
            char text[48];
            if (s_info_detail_page == 0U) {
                bool negative = result.balance_cents < 0;
                uint32_t balance = negative ? (uint32_t)-result.balance_cents :
                                            (uint32_t)result.balance_cents;
                nfc_info_page_start(result.transport_mode ? "Clipper Mobile" : "Clipper Card");
                nfc_info_drawf(text, sizeof(text), 2, 18, "Serial: %lu",
                               (unsigned long)result.card_number);
                nfc_info_money(text, sizeof(text), negative ? "Balance: -" : "Balance",
                               balance, "USD", 30);
                nfc_info_drawf(text, sizeof(text), 2, 42, "Updated: %04u-%02u-%02u %02u:%02u",
                               result.last_refill.year, result.last_refill.month,
                               result.last_refill.day, result.last_refill.hour,
                               result.last_refill.minute);
                nfc_info_drawf(text, sizeof(text), 2, 54, "Term:%04lX Tx:%lu Count:%u",
                               (unsigned long)result.terminal_number,
                               (unsigned long)result.operation_count, result.refill_times);
            } else if (result.clipper_history_count == 0U) {
                nfc_info_page_start("Clipper history");
                u8g2_DrawStr(&m1_u8g2, 2, 32, "No ride records");
            } else {
                if (s_info_history_index >= result.clipper_history_count)
                    s_info_history_index = result.clipper_history_count - 1U;
                nfc_supported_result_t event;
                if (nfc_supported_clipper_event(result.clipper_history,
                        result.clipper_history_records[s_info_history_index], &event)) {
                    snprintf(text, sizeof(text), "Clipper ride %u/%u",
                             s_info_history_index + 1U, result.clipper_history_count);
                    nfc_info_page_start(text);
                    char label[40];
                    nfc_clipper_agency(event.clipper_agency, label, sizeof(label));
                    u8g2_DrawStr(&m1_u8g2, 2, 22, label);
                    nfc_info_drawf(text, sizeof(text), 2, 32, "%04u-%02u-%02u %02u:%02u UTC",
                                   event.check_in.year, event.check_in.month, event.check_in.day,
                                   event.check_in.hour, event.check_in.minute);
                    bool negative = event.balance_cents < 0;
                    uint32_t fare = negative ? (uint32_t)-event.balance_cents :
                                               (uint32_t)event.balance_cents;
                    nfc_info_money(text, sizeof(text), negative ? "Fare: -" : "Fare", fare,
                                   "USD", 42);
                    nfc_clipper_zone(event.clipper_agency, event.clipper_zone_on, label, sizeof(label));
                    snprintf(text, sizeof(text), "On: %s", label);
                    m1_draw_text_box(&m1_u8g2, 2, 48, M1_LCD_DISPLAY_WIDTH - 4, 10,
                                     text, TEXT_ALIGN_LEFT);
                    if (event.expires.year != 0U) {
                        nfc_clipper_zone(event.clipper_agency, event.clipper_zone_off,
                                         label, sizeof(label));
                        nfc_info_drawf(text, sizeof(text), 2, 60, "Off: %s", label);
                    }
                    else if (event.clipper_vehicle != 0U)
                        nfc_info_drawf(text, sizeof(text), 2, 60, "Vehicle: %u", event.clipper_vehicle);
                }
            }
            goto info_done;
        }
        if (nfc_info_opal_parse(felica_ctx, &result)) {
            char text[40];
            bool negative = result.balance_cents < 0;
            uint32_t balance = negative ? (uint32_t)-result.balance_cents :
                                        (uint32_t)result.balance_cents;
            if (s_info_detail_page == 0U) {
                nfc_info_page_start("Opal");
                nfc_info_money(text, sizeof(text), negative ? "Balance: -" : "Balance",
                               balance, "AUD", 18);
                nfc_info_drawf(text, sizeof(text), 2, 28, "No.: %lu-%u",
                               (unsigned long)result.card_number, result.check_digit);
                nfc_info_drawf(text, sizeof(text), 2, 38, "%04u-%02u-%02u %02u:%02u",
                               result.expires.year, result.expires.month, result.expires.day,
                               result.expires.hour, result.expires.minute);
                nfc_info_drawf(text, sizeof(text), 2, 48, "M:%u U:%u W:%u",
                               result.transport_mode, result.transport_usage,
                               result.weekly_journeys);
                nfc_info_drawf(text, sizeof(text), 2, 58, "Tx:%lu B:%u A:%u",
                               (unsigned long)result.operation_count,
                               result.blocked ? 1 : 0, result.auto_topup ? 1 : 0);
            } else {
                nfc_info_page_start("Opal journey");
                u8g2_DrawStr(&m1_u8g2, 2, 24,
                             nfc_supported_opal_mode(result.transport_mode,
                                                     result.transport_usage));
                m1_draw_text_box(&m1_u8g2, 2, 38, M1_LCD_DISPLAY_WIDTH - 4, 10,
                                 nfc_supported_opal_usage(result.transport_usage),
                                 TEXT_ALIGN_LEFT);
            }
            goto info_done;
        }
        bool myki = nfc_info_myki_parse(felica_ctx, &result);
        bool itso = !myki && nfc_info_itso_parse(felica_ctx, &result);
        if (myki || itso) {
            char digits[20];
            char text[24];
            static const uint8_t myki_groups[] = {1, 5, 4, 4, 1};
            static const uint8_t itso_groups[] = {6, 4, 4, 4};
            const uint8_t *groups = myki ? myki_groups : itso_groups;
            uint8_t group_count = myki ? sizeof(myki_groups) : sizeof(itso_groups);
            if (myki) snprintf(digits, sizeof(digits), "%llu", result.card_number);
            else strcpy(digits, result.card_text);
            uint8_t source = 0;
            uint8_t output = 0;
            for (uint8_t group = 0; group < group_count; group++) {
                if (group) text[output++] = ' ';
                for (uint8_t i = 0; i < groups[group]; i++) text[output++] = digits[source++];
            }
            text[output] = '\0';
            nfc_info_page_start(myki ? "myki" : "ITSO card");
            u8g2_DrawStr(&m1_u8g2, 2, 24, "No.:");
            u8g2_DrawStr(&m1_u8g2, 2, myki ? 42 : 36, text);
            if (itso)
                nfc_info_date(text, sizeof(text), "Expiry", &result.expires, 56);
            goto info_done;
        }
    }
    if (felica_ctx && felica_ctx->head.tech == M1NFC_TECH_F &&
        s_info_detail_page == 4U) {
        nfc_supported_result_t result;
        if (nfc_info_aic_parse(felica_ctx, &result)) {
            char text[32];
            nfc_info_page_start("AIC access");
            if (!result.aic_data_valid) {
                u8g2_DrawStr(&m1_u8g2, 2, 32, "AIC tables unavailable");
            } else {
                static const char hex[] = "0123456789ABCDEF";
                for (uint8_t line = 0; line < 2U; line++) {
                    for (uint8_t i = 0; i < 10U; i++)
                        text[i] = hex[result.aic_access_code[line * 10U + i]];
                    text[10] = '\0';
                    u8g2_DrawStr(&m1_u8g2, 2, 20 + line * 12U, text);
                }
                if (result.aic_serial_valid) {
                    nfc_info_drawf(text, sizeof(text), 2, 46, "CRC: %s",
                                   result.aic_crc_valid ? "OK" : "Invalid");
                    nfc_info_drawf(text, sizeof(text), 2, 58, "S:%02u%02u%02u%02u%02u%02u",
                        result.aic_serial[0], result.aic_serial[1], result.aic_serial[2],
                        result.aic_serial[3], result.aic_serial[4], result.aic_serial[5]);
                } else {
                    nfc_info_drawf(text, sizeof(text), 2, 52, "BCD:%s Pre:%s",
                                   result.access_bcd_valid ? "Y" : "N",
                                   result.access_preamble_valid ? "OK" : "Bad");
                }
            }
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.tech == M1NFC_TECH_F &&
        s_info_detail_page == 3U) {
        nfc_supported_result_t result;
        if (nfc_info_aic_parse(felica_ctx, &result) && result.type == NFC_SUPPORTED_AIC) {
            char text[32];
            nfc_info_page_start("Amusement IC");
            m1_draw_text_box(&m1_u8g2, 2, 24, M1_LCD_DISPLAY_WIDTH - 4, 10,
                             nfc_supported_aic_vendor(result.aic_vendor), TEXT_ALIGN_LEFT);
            nfc_info_drawf(text, sizeof(text), 2, 56, "FeliCa %s",
                           felica_ctx->felica.pmm[1] == 0xF1U ? "Lite-S" : "Lite");
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.tech == M1NFC_TECH_F &&
        s_info_detail_page == 0U) {
        char text[32];
        nfc_info_page_start("FeliCa system info");
        nfc_info_drawf(text, sizeof(text), 2, 24, "PMM: %s",
                       hex2Str(felica_ctx->felica.pmm, 4));
        nfc_info_drawf(text, sizeof(text), 2, 34, "     %s",
                       hex2Str(felica_ctx->felica.pmm + 4, 4));
        nfc_info_drawf(text, sizeof(text), 2, 44, "Systems: %u",
                       felica_ctx->felica.system_count);
        for (uint8_t group = 0; group < 2U; group++) {
            uint8_t first = group * 4U;
            if (first >= felica_ctx->felica.system_count) break;
            uint8_t count = felica_ctx->felica.system_count - first;
            if (count > 4U) count = 4U;
            if (nfc_info_format_words(text, sizeof(text),
                                      &felica_ctx->felica.system_codes[first], count))
                u8g2_DrawStr(&m1_u8g2, 2, 54 + group * 10U, text);
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.tech == M1NFC_TECH_F &&
        s_info_detail_page == 1U) {
        char text[32];
        nfc_info_page_start("FeliCa services");
        nfc_info_drawf(text, sizeof(text), 2, 24, "Services: %u  Areas: %u",
                       felica_ctx->felica.service_count, felica_ctx->felica.area_count);
        for (uint8_t group = 0; group < 4U; group++) {
            uint8_t first = group * 4U;
            if (first >= felica_ctx->felica.service_count) break;
            uint8_t count = felica_ctx->felica.service_count - first;
            if (count > 4U) count = 4U;
            if (nfc_info_format_words(text, sizeof(text),
                                      &felica_ctx->felica.service_codes[first], count))
                u8g2_DrawStr(&m1_u8g2, 2, 34 + group * 10U, text);
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.tech == M1NFC_TECH_F &&
        s_info_detail_page == 2U) {
        nfc_info_page_start("FeliCa areas");
        for (uint8_t i = 0; i < felica_ctx->felica.area_count; i++) {
            char text[12];
            nfc_info_drawf(text, sizeof(text), (i & 1U) ? 66 : 2,
                           26 + (i >> 1) * 12U, "%04X-%04X",
                           felica_ctx->felica.areas[i].code,
                           felica_ctx->felica.areas[i].end);
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_DESFIRE &&
        s_info_detail_page == 4U) {
        char text[32];
        uint8_t app;
        if (nfc_desfire_detail_header(felica_ctx, "DESFire data", &app)) {
            uint8_t data_file = NFC_DESFIRE_FILE_MAX;
            for (uint8_t file = 0; file < felica_ctx->desfire.file_counts[app] &&
                 file < NFC_DESFIRE_FILE_MAX; file++) {
                uint16_t offset = felica_ctx->desfire.file_data_offsets[app][file];
                uint16_t length = felica_ctx->desfire.file_data_lengths[app][file];
                if (length > 0 && (uint32_t)offset + length <= NFC_DUMP_BUF_SIZE) {
                    data_file = file;
                    break;
                }
            }
            if (data_file < NFC_DESFIRE_FILE_MAX) {
                uint16_t offset = felica_ctx->desfire.file_data_offsets[app][data_file];
                uint16_t length = felica_ctx->desfire.file_data_lengths[app][data_file];
                nfc_info_drawf(text, sizeof(text), 2, 32, "File %02X: %u bytes",
                               felica_ctx->desfire.file_ids[app][data_file], length);
                for (uint8_t row = 0; row < 2U && row * 8U < length; row++) {
                    uint8_t count = length - row * 8U > 8U ? 8U : length - row * 8U;
                    u8g2_DrawStr(&m1_u8g2, 2, 44 + row * 12U,
                                 hex2Str(&g_nfc_dump_buf[offset + row * 8U], count));
                }
            } else {
                u8g2_DrawStr(&m1_u8g2, 2, 32, "No plaintext data");
            }
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_DESFIRE &&
        s_info_detail_page == 3U) {
        uint8_t app;
        if (nfc_desfire_detail_header(felica_ctx, "DESFire app keys", &app)) {
            if (felica_ctx->desfire.app_key_valid & (1U << app)) {
                nfc_desfire_key_lines(felica_ctx->desfire.app_key_flags[app],
                    felica_ctx->desfire.app_max_keys[app], felica_ctx->desfire.app_key_types[app],
                    felica_ctx->desfire.app_key_versions[app],
                    felica_ctx->desfire.app_key_version_counts[app], 32U);
            } else {
                u8g2_DrawStr(&m1_u8g2, 2, 32, "Key settings unavailable");
            }
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_DESFIRE &&
        s_info_detail_page == 2U) {
        char text[32];
        uint8_t app;
        if (nfc_desfire_detail_header(felica_ctx, "DESFire files", &app)) {
            snprintf(text, sizeof(text), "Files:%u", felica_ctx->desfire.file_counts[app]);
            u8g2_DrawStr(&m1_u8g2, 78, 22, text);
            for (uint8_t file = 0; file < felica_ctx->desfire.file_counts[app] &&
                 file < NFC_DESFIRE_FILE_MAX; file++) {
                nfc_desfire_file_settings_info_t settings;
                uint8_t settings_len = felica_ctx->desfire.file_settings_len[app][file];
                bool valid = nfc_desfire_file_settings_parse(
                    felica_ctx->desfire.file_settings[app][file], settings_len, &settings);
                if (valid) {
                    static const char types[] = {'S', 'B', 'V', 'L', 'C', 'T'};
                    snprintf(text, sizeof(text), "%02X %c %04X",
                             felica_ctx->desfire.file_ids[app][file], types[settings.type],
                             settings.access_rights);
                } else {
                    snprintf(text, sizeof(text), "%02X ? ----",
                             felica_ctx->desfire.file_ids[app][file]);
                }
                u8g2_DrawStr(&m1_u8g2, (file < 4U) ? 2 : 66,
                             32 + (file & 3U) * 10U, text);
            }
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_DESFIRE &&
        s_info_detail_page == 1U) {
        char text[32];
        nfc_info_page_start("DESFire security");
        if (felica_ctx->desfire.free_valid) {
            nfc_info_drawf(text, sizeof(text), 2, 24, "Free: %lu bytes",
                           (unsigned long)felica_ctx->desfire.free_bytes);
        } else {
            u8g2_DrawStr(&m1_u8g2, 2, 24, "Free bytes unavailable");
        }
        if (felica_ctx->desfire.key_valid) {
            nfc_desfire_key_lines(felica_ctx->desfire.key_flags, felica_ctx->desfire.max_keys,
                felica_ctx->desfire.key_type, NULL, felica_ctx->desfire.key_version_count, 34U);
        } else {
            u8g2_DrawStr(&m1_u8g2, 2, 34, "Key settings unavailable");
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_CLASSIC &&
        felica_ctx->dump.has_dump && felica_ctx->dump.unit_size == 16U) {
        nfc_supported_result_t result;
        if (nfc_supported_parse_classic(
                felica_ctx->dump.data,
                felica_ctx->dump.unit_count * felica_ctx->dump.unit_size,
                felica_ctx->dump.valid_bits, felica_ctx->dump.valid_bits_bytes,
                felica_ctx->head.uid, felica_ctx->head.uid_len, &result)) {
            char text[40];
            if (result.type == NFC_SUPPORTED_CSC) {
                nfc_info_page_start("CSC Service Works");
                nfc_info_drawf(text, sizeof(text), 2, 20, "UID: %lu",
                               (unsigned long)result.card_uid);
                if (result.new_card) {
                    u8g2_DrawStr(&m1_u8g2, 2, 32, "New card");
                    nfc_info_money(text, sizeof(text), "Value", result.refill_balance, "USD", 46);
                    snprintf(text, sizeof(text), "Usages left: %u", result.card_lives);
                    u8g2_DrawStr(&m1_u8g2, 2, 58, text);
                } else {
                    nfc_info_money(text, sizeof(text), "Balance", result.balance, "USD", 30);
                    nfc_info_money(text, sizeof(text), "Top-up", result.refill_balance, "USD", 40);
                    snprintf(text, sizeof(text), "Top-ups: %u", result.refill_times);
                    u8g2_DrawStr(&m1_u8g2, 2, 50, text);
                    snprintf(text, sizeof(text), "Usages left: %u", result.card_lives);
                    u8g2_DrawStr(&m1_u8g2, 2, 60, text);
                }
            } else if (result.type == NFC_SUPPORTED_HWORLD) {
                nfc_info_page_start("H World hotel key");
                nfc_info_drawf(text, sizeof(text), 2, 24, "Room: %u%02u  %s",
                               result.room_floor, result.room_number,
                               result.vip ? "VIP" : "Standard");
                nfc_info_drawf(text, sizeof(text), 2, 40,
                               "In:  %04u-%02u-%02u %02u:%02u",
                               result.check_in.year, result.check_in.month,
                               result.check_in.day, result.check_in.hour,
                               result.check_in.minute);
                nfc_info_drawf(text, sizeof(text), 2, 56,
                               "Out: %04u-%02u-%02u %02u:%02u",
                               result.expires.year, result.expires.month,
                               result.expires.day, result.expires.hour,
                               result.expires.minute);
            } else if (result.type == NFC_SUPPORTED_METROMONEY) {
                nfc_info_page_start("Metromoney");
                nfc_info_drawf(text, sizeof(text), 2, 28, "Card: %lu",
                               (unsigned long)result.card_uid);
                nfc_info_money(text, sizeof(text), "Balance", result.balance, "GEL", 46);
            } else if (result.type == NFC_SUPPORTED_WASHCITY) {
                nfc_info_page_start("WashCity");
                nfc_info_drawf(text, sizeof(text), 2, 28, "Card: %s",
                               hex2Str(felica_ctx->head.uid, felica_ctx->head.uid_len));
                nfc_info_money(text, sizeof(text), "Balance", result.balance, "EUR", 46);
            } else if (result.type == NFC_SUPPORTED_MICROEL || result.type == NFC_SUPPORTED_MIZIP) {
                nfc_info_page_start(result.type == NFC_SUPPORTED_MICROEL ? "Microel" : "MiZIP");
                nfc_info_drawf(text, sizeof(text), 2, 22, "UID: %s",
                               hex2Str(felica_ctx->head.uid, felica_ctx->head.uid_len));
                nfc_info_money(text, sizeof(text), "Current", result.balance, "EUR", 38);
                nfc_info_money(text, sizeof(text), "Previous", result.previous_balance, "EUR", 54);
            } else if (result.type == NFC_SUPPORTED_HI) {
                nfc_info_page_start("HI! card");
                nfc_info_drawf(text, sizeof(text), 2, 30, "UID: %s",
                               hex2Str(felica_ctx->head.uid, felica_ctx->head.uid_len));
            } else if (result.type == NFC_SUPPORTED_HID) {
                nfc_info_page_start("HID card");
                nfc_info_drawf(text, sizeof(text), 2, 24, "%u-bit credential",
                               result.credential_bits);
                nfc_info_drawf(text, sizeof(text), 2, 46, "%08lX%08lX",
                               (unsigned long)(result.card_number >> 32),
                               (unsigned long)result.card_number);
            } else if (result.type == NFC_SUPPORTED_AIME) {
                nfc_info_page_start("Aime card");
                u8g2_DrawStr(&m1_u8g2, 2, 20, "Access code:");
                if (nfc_desfire_format_hex(text, sizeof(text), result.access_code, 5, 2))
                    u8g2_DrawStr(&m1_u8g2, 2, 32, text);
                if (nfc_desfire_format_hex(text, sizeof(text), result.access_code + 5, 5, 2))
                    u8g2_DrawStr(&m1_u8g2, 2, 44, text);
                snprintf(text, sizeof(text), "Checksum: %s", hex2Str(result.checksum, 3));
                u8g2_DrawStr(&m1_u8g2, 2, 58, text);
            } else if (result.type >= NFC_SUPPORTED_SZPPK && result.type <= NFC_SUPPORTED_SEVPPK) {
                nfc_info_plantain(&result);
            } else if (result.type == NFC_SUPPORTED_SOCIAL_MOSCOW) {
                nfc_info_social(&result);
            } else if (result.type == NFC_SUPPORTED_TROIKA) {
                nfc_info_troika(&result);
            } else if (result.type == NFC_SUPPORTED_PLANTAIN) {
                nfc_info_plantain(&result);
            } else if (result.type == NFC_SUPPORTED_TWO_CITIES) {
                nfc_info_page_start("Troika + Plantain");
                nfc_info_drawf(text, sizeof(text), 2, 20, "PN: %llu",
                               result.card_number);
                nfc_info_drawf(text, sizeof(text), 2, 30, "PB: %lu RUB",
                               (unsigned long)result.balance);
                nfc_info_drawf(text, sizeof(text), 2, 42, "TN: %lu",
                               (unsigned long)result.troika_number);
                nfc_info_drawf(text, sizeof(text), 2, 54, "TB: %lu RUB",
                               (unsigned long)result.troika_balance);
            } else if (result.type == NFC_SUPPORTED_SAFLOK) {
                nfc_info_saflok(&result, false);
            } else if (result.type == NFC_SUPPORTED_DISNEY_INFINITY) {
                nfc_info_page_start("Disney Infinity");
                u8g2_DrawStr(&m1_u8g2, 2, 30, "UID-derived key");
                u8g2_DrawStr(&m1_u8g2, 2, 48, "Authenticated card");
            } else if (result.type == NFC_SUPPORTED_SKYLANDERS) {
                nfc_info_page_start("Skylanders");
                if (nfc_skylanders_name((uint16_t)result.card_number, text, sizeof(text)))
                    m1_draw_text_box(&m1_u8g2, 2, 26, M1_LCD_DISPLAY_WIDTH - 4, 10,
                                     text, TEXT_ALIGN_LEFT);
                else
                    u8g2_DrawStr(&m1_u8g2, 2, 26, "Unknown figure");
                nfc_info_drawf(text, sizeof(text), 2, 56, "ID: %04X",
                               (unsigned int)result.card_number);
            } else if (result.type == NFC_SUPPORTED_ZOLOTAYA_ONLINE) {
                nfc_info_page_start("ZK Online");
                u8g2_DrawStr(&m1_u8g2, 2, 20, result.zk_card_text);
                nfc_info_drawf(text, sizeof(text), 2, 32, "Tariff: %02X.%02X",
                               result.zk_tariff >> 8U, result.zk_tariff & 0xFFU);
                u8g2_DrawStr(&m1_u8g2, 2, 44,
                             nfc_supported_zolotaya_online_tariff(result.zk_tariff));
                nfc_info_drawf(text, sizeof(text), 2, 56, "Region: %u", result.region_number);
            } else if (result.type == NFC_SUPPORTED_ZOLOTAYA_KORONA) {
                if (s_info_detail_page == 0U) {
                    nfc_info_page_start("Zolotaya Korona");
                    u8g2_DrawStr(&m1_u8g2, 2, 20, result.zk_card_text);
                    nfc_info_drawf(text, sizeof(text), 2, 30, "Region: %u", result.region_number);
                    nfc_info_money(text, sizeof(text), "Balance", result.balance, "RUR", 42);
                    nfc_info_money(text, sizeof(text), "Previous", result.zk_previous_balance,
                                   "RUR", 54);
                } else if (s_info_detail_page == 1U) {
                    nfc_info_page_start("ZK refill");
                    nfc_info_money(text, sizeof(text), "Amount", result.zk_refill_amount,
                                   "RUR", 20);
                    nfc_info_drawf(text, sizeof(text), 2, 30, "Counter: %u  Machine: %u",
                                   result.zk_refill_counter, result.zk_refill_machine);
                    nfc_info_drawf(text, sizeof(text), 2, 48, "%02u/%02u/%02u %02u:%02u:%02u",
                                   result.last_refill.day, result.last_refill.month,
                                   result.last_refill.year % 100U, result.last_refill.hour,
                                   result.last_refill.minute, result.last_refill.second);
                } else if (s_info_detail_page == 2U) {
                    nfc_info_page_start("ZK last trip");
                    nfc_info_drawf(text, sizeof(text), 2, 22, "%02u/%02u/%02u %02u:%02u:%02u",
                                   result.zk_last_trip.day, result.zk_last_trip.month,
                                   result.zk_last_trip.year % 100U, result.zk_last_trip.hour,
                                   result.zk_last_trip.minute, result.zk_last_trip.second);
                    nfc_info_drawf(text, sizeof(text), 2, 38, "Track: %u", result.zk_track);
                    nfc_info_drawf(text, sizeof(text), 2, 52, "Validator: %c%06lu",
                                   result.zk_validator_letter, (unsigned long)result.zk_validator);
                } else {
                    nfc_info_page_start("ZK details");
                    nfc_info_drawf(text, sizeof(text), 2, 24, "Status: %u", result.zk_status);
                    nfc_info_drawf(text, sizeof(text), 2, 38, "Sequence: %u", result.zk_sequence);
                    nfc_info_drawf(text, sizeof(text), 2, 52, "Discount: %u", result.zk_discount);
                }
            } else if (result.type == NFC_SUPPORTED_GALLAGHER) {
                nfc_info_page_start("Gallagher NZ");
                nfc_info_drawf(text, sizeof(text), 2, 30, "Facility %c%u",
                               result.region_number < 16U ? 'A' + result.region_number : '?',
                               result.facility);
                nfc_info_drawf(text, sizeof(text), 2, 50, "Card %lu (IL %u)",
                               (unsigned long)result.card_number, result.check_digit);
            } else if (result.type == NFC_SUPPORTED_KAZAN) {
                if (s_info_detail_page == 0U) {
                    nfc_info_page_start("Kazan transport");
                    nfc_info_drawf(text, sizeof(text), 2, 22, "Card: %lu",
                                   (unsigned long)result.card_number);
                    nfc_info_drawf(text, sizeof(text), 2, 34, "Tariff: %s",
                                   nfc_supported_kazan_tariff(result.tariff));
                    if (result.tariff == 0x53U)
                        nfc_info_drawf(text, sizeof(text), 2, 50, "Balance: %lu RUR",
                                       (unsigned long)result.operation_count);
                    else if (result.tariff == 0x51U || result.tariff == 0x67U)
                        nfc_info_drawf(text, sizeof(text), 2, 50, "Valid: %lu days",
                                       (unsigned long)result.operation_count);
                    else if (result.tariff == 0x0FU || result.tariff == 0x6DU ||
                             result.tariff == 0x01U)
                        nfc_info_drawf(text, sizeof(text), 2, 50, "Trips left: %lu",
                                       (unsigned long)result.operation_count);
                    else
                        nfc_info_drawf(text, sizeof(text), 2, 50, "Counter: %lu",
                                       (unsigned long)result.operation_count);
                } else {
                    nfc_info_page_start("Kazan validity");
                    nfc_info_date(text, sizeof(text), "From", &result.check_in, 22);
                    nfc_info_date(text, sizeof(text), "To", &result.expires, 34);
                    if (result.value_valid)
                        nfc_info_drawf(text, sizeof(text), 2, 52, "Last:%02u/%02u/%02u %02u:%02u",
                                       result.last_refill.day, result.last_refill.month,
                                       result.last_refill.year % 100U, result.last_refill.hour,
                                       result.last_refill.minute);
                    else
                        u8g2_DrawStr(&m1_u8g2, 2, 52, "No valid last trip");
                }
            } else if (result.type == NFC_SUPPORTED_CHARLIECARD) {
                if (s_info_detail_page == 0U) {
                    nfc_info_page_start("CharlieCard");
                    nfc_info_drawf(text, sizeof(text), 2, 20, "Serial: 5-%lu",
                                   (unsigned long)result.card_number);
                    nfc_info_money(text, sizeof(text), "Balance", result.balance, "USD", 30);
                    nfc_charlie_type(result.charlie_type, text, sizeof(text));
                    u8g2_DrawStr(&m1_u8g2, 2, 40, text);
                    nfc_info_drawf(text, sizeof(text), 2, 52, "Trips: %lu",
                                   (unsigned long)result.operation_count);
                } else if (s_info_detail_page == 1U) {
                    nfc_info_page_start("Charlie dates");
                    nfc_info_drawf(text, sizeof(text), 2, 28, "I:%02u/%02u/%02u %02u:%02u",
                                   result.check_in.day, result.check_in.month,
                                   result.check_in.year % 100U, result.check_in.hour,
                                   result.check_in.minute);
                    if (result.expires.year != 0U)
                        nfc_info_drawf(text, sizeof(text), 2, 50, "E:%02u/%02u/%02u %02u:%02u",
                                       result.expires.day, result.expires.month,
                                       result.expires.year % 100U, result.expires.hour,
                                       result.expires.minute);
                } else {
                    nfc_info_page_start("Charlie history");
                    if (s_info_history_index >= 10U) s_info_history_index = 9U;
                    const nfc_supported_charlie_transaction_t *transaction =
                        &result.charlie_transactions[s_info_history_index];
                    nfc_info_drawf(text, sizeof(text), 2, 20, "Trip %u/10",
                                   s_info_history_index + 1U);
                    nfc_info_drawf(text, sizeof(text), 2, 32, "%02u/%02u/%02u %02u:%02u",
                                   transaction->datetime.day, transaction->datetime.month,
                                   transaction->datetime.year % 100U, transaction->datetime.hour,
                                   transaction->datetime.minute);
                    nfc_info_drawf(text, sizeof(text), 2, 44, "%c $%u.%02u",
                                   transaction->fare ? '-' : '+', transaction->amount / 100U,
                                   transaction->amount % 100U);
                    nfc_charlie_gate(transaction->gate, text, sizeof(text));
                    u8g2_DrawStr(&m1_u8g2, 2, 56, text);
                }
            } else if (result.type == NFC_SUPPORTED_BIP) {
                if (s_info_detail_page == 1U) {
                    nfc_info_bip_transactions("Bip top-ups", result.bip_top_ups,
                                              result.bip_top_up_count, true);
                } else if (s_info_detail_page == 2U) {
                    nfc_info_bip_transactions("Bip charges", result.bip_charges,
                                              result.bip_charge_count, false);
                } else {
                    nfc_info_page_start("Bip");
                    nfc_info_drawf(text, sizeof(text), 2, 22, "Card: %lu",
                                   (unsigned long)result.card_number);
                    nfc_info_drawf(text, sizeof(text), 2, 34, "Balance: $%lu  Flags:%u",
                                   (unsigned long)result.balance, result.bip_flags);
                    u8g2_DrawStr(&m1_u8g2, 2, 46, "Trip window ends:");
                    nfc_info_drawf(text, sizeof(text), 2, 58, "%02u/%02u/%02u %02u:%02u",
                                   result.bip_trip_window.day, result.bip_trip_window.month,
                                   result.bip_trip_window.year % 100U, result.bip_trip_window.hour,
                                   result.bip_trip_window.minute);
                }
            } else if (result.type == NFC_SUPPORTED_SMARTRIDER) {
                if (s_info_detail_page == 0U) {
                    nfc_info_page_start("SmartRider");
                    nfc_info_money(text, sizeof(text), "Balance", result.balance, "AUD", 20);
                    nfc_info_drawf(text, sizeof(text), 2, 30, "Concession: %s",
                                   nfc_supported_smartrider_concession(result.concession));
                    nfc_info_drawf(text, sizeof(text), 2, 40, "Serial: %s%s",
                                   strncmp(result.card_text, "00", 2) == 0 ? "SR0" : "",
                                   strncmp(result.card_text, "00", 2) == 0 ? result.card_text + 2 :
                                                                              result.card_text);
                    nfc_info_money(text, sizeof(text), "Total cost", result.purchase_cost, "AUD", 50);
                    nfc_info_drawf(text, sizeof(text), 2, 60, "Auto: $%u.%02u/$%u.%02u",
                                   result.auto_load_threshold / 100U,
                                   result.auto_load_threshold % 100U,
                                   result.auto_load_value / 100U,
                                   result.auto_load_value % 100U);
                } else {
                    nfc_info_page_start("Smartrider trips");
                    if (result.smartrider_trip_count == 0U) {
                        u8g2_DrawStr(&m1_u8g2, 2, 32, "No trip history");
                    } else {
                        if (s_info_history_index >= result.smartrider_trip_count)
                            s_info_history_index = result.smartrider_trip_count - 1U;
                        const nfc_supported_smartrider_trip_t *trip =
                            &result.smartrider_trips[s_info_history_index];
                        nfc_info_drawf(text, sizeof(text), 2, 22, "Trip %u/%u",
                                       s_info_history_index + 1U, result.smartrider_trip_count);
                        nfc_info_drawf(text, sizeof(text), 2, 32, "Date: %02u/%02u/%02u",
                                       trip->day, trip->month, trip->year % 100U);
                        nfc_info_drawf(text, sizeof(text), 2, 42, "%s Cost: $%u.%02u",
                                       trip->tap_on ? "On" : "Off", trip->cost / 100U,
                                       trip->cost % 100U);
                        nfc_info_drawf(text, sizeof(text), 2, 52, "Route: %s", trip->route);
                    }
                }
            } else if (result.type == NFC_SUPPORTED_BANAPASS) {
                if (s_info_detail_page == 0U) {
                    nfc_info_page_start("Banapass");
                    if (result.blank) {
                        u8g2_DrawStr(&m1_u8g2, 2, 28, "Blank access block");
                        u8g2_DrawStr(&m1_u8g2, 2, 44, "Scan at game cabinet");
                    } else if (result.value_mode == 1U) {
                        if (result.value_valid) {
                            snprintf(text, sizeof(text), "Value: %08lX",
                                     (unsigned long)result.balance);
                            u8g2_DrawStr(&m1_u8g2, 2, 28, text);
                            u8g2_DrawStr(&m1_u8g2, 2, 44, "Value block valid");
                        } else {
                            u8g2_DrawStr(&m1_u8g2, 2, 28, "Invalid value block");
                            u8g2_DrawStr(&m1_u8g2, 2, 44, "Potential clone");
                        }
                    } else if (result.value_mode == 2U) {
                        u8g2_DrawStr(&m1_u8g2, 2, 20, "Access code:");
                        nfc_desfire_format_hex(text, sizeof(text), result.access_code, 5, 2);
                        u8g2_DrawStr(&m1_u8g2, 2, 32, text);
                        nfc_desfire_format_hex(text, sizeof(text), result.access_code + 5, 5, 2);
                        u8g2_DrawStr(&m1_u8g2, 2, 44, text);
                        snprintf(text, sizeof(text), "BCD:%s Pre:%s",
                                 result.access_bcd_valid ? "Y" : "N",
                                 result.access_preamble_valid ? "OK" : "Bad");
                        u8g2_DrawStr(&m1_u8g2, 2, 58, text);
                    } else {
                        u8g2_DrawStr(&m1_u8g2, 2, 30, "Unrecognized key B");
                    }
                } else {
                    nfc_info_page_start("Banapass data");
                    snprintf(text, sizeof(text), "Magic: %.6s", (const char *)result.magic);
                    u8g2_DrawStr(&m1_u8g2, 2, 26, text);
                    snprintf(text, sizeof(text), "Checksum: %s", hex2Str(result.checksum, 8));
                    u8g2_DrawStr(&m1_u8g2, 2, 44, text);
                }
            } else if (result.type == NFC_SUPPORTED_UMARSH) {
                if (s_info_detail_page == 0U) {
                    nfc_info_page_start("Umarsh");
                    nfc_info_drawf(text, sizeof(text), 2, 20, "Card: %lu",
                                   (unsigned long)result.card_uid);
                    nfc_info_drawf(text, sizeof(text), 2, 32,
                                   "Region: %02u  Refills: %u",
                                   result.region_number, result.refill_counter);
                    nfc_info_drawf(text, sizeof(text), 2, 44, "Terminal: %lu",
                                   (unsigned long)result.terminal_number);
                    nfc_info_money(text, sizeof(text), "Balance", result.balance, "RUR", 58);
                } else {
                    nfc_info_page_start("Umarsh dates");
                    nfc_info_date(text, sizeof(text), "Expires", &result.expires, 22);
                    nfc_info_date(text, sizeof(text), "Valid to", &result.valid_to, 38);
                    nfc_info_date(text, sizeof(text), "Last refill", &result.last_refill, 54);
                }
            }
            goto info_done;
        }
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_ST25TB) {
        nfc_supported_result_t result;
        if (nfc_info_mykey_parse(felica_ctx, &result)) {
            char text[40];
            if (s_info_detail_page == 0U) {
                nfc_info_page_start(result.bricked ? "MyKey - bricked" : "MyKey");
                if (result.bricked) {
                    u8g2_DrawStr(&m1_u8g2, 2, 28, "Block 6 is zero");
                    u8g2_DrawStr(&m1_u8g2, 2, 42, "Card marked bricked");
                } else {
                    snprintf(text, sizeof(text), "Serial: %08lX",
                             (unsigned long)result.serial);
                    u8g2_DrawStr(&m1_u8g2, 2, 22, text);
                    snprintf(text, sizeof(text), "Prod: %02u/%02u/%04u",
                             result.production_day, result.production_month,
                             result.production_year);
                    u8g2_DrawStr(&m1_u8g2, 2, 34, text);
                    snprintf(text, sizeof(text), "Blank: %s", result.blank ? "yes" : "no");
                    u8g2_DrawStr(&m1_u8g2, 2, 46, text);
                    snprintf(text, sizeof(text), "LockID: %s", result.lock_id ? "maybe" : "no");
                    u8g2_DrawStr(&m1_u8g2, 2, 58, text);
                }
            } else {
                nfc_info_page_start("MyKey activity");
                if (result.bricked) {
                    u8g2_DrawStr(&m1_u8g2, 2, 30, "No activity available");
                } else if (result.blank) {
                    u8g2_DrawStr(&m1_u8g2, 2, 30, "Blank card");
                } else {
                    snprintf(text, sizeof(text), "Operations: %lu",
                             (unsigned long)result.operation_count);
                    u8g2_DrawStr(&m1_u8g2, 2, 22, text);
                    if (result.history_count == 0) {
                        u8g2_DrawStr(&m1_u8g2, 2, 38, "No history available");
                    } else {
                        if (s_info_mykey_transaction >= result.history_count)
                            s_info_mykey_transaction = result.history_count - 1U;
                        const nfc_supported_mykey_transaction_t *transaction =
                            &result.history[s_info_mykey_transaction];
                        nfc_info_money(text, sizeof(text), "Credit",
                                       result.history[0].credit, "EUR", 32);
                        snprintf(text, sizeof(text), "Record %u/%u",
                                 s_info_mykey_transaction + 1U, result.history_count);
                        u8g2_DrawStr(&m1_u8g2, 2, 44, text);
                        snprintf(text, sizeof(text), "%02u/%02u/%04u %u.%02u",
                                 transaction->day, transaction->month, transaction->year,
                                 transaction->credit / 100U, transaction->credit % 100U);
                        u8g2_DrawStr(&m1_u8g2, 2, 56, text);
                    }
                }
            }
            goto info_done;
        }
    }
    if (felica_ctx && felica_ctx->head.tech == M1NFC_TECH_B &&
        felica_ctx->head.family != M1NFC_FAM_ST25TB) {
        nfc_info_page_start(felica_ctx->head.b.is_iso_dep ? "ISO14443-4B" : "ISO14443-3B");
        char text[40];
        if (felica_ctx->head.b.has_metadata) {
            snprintf(text, sizeof(text), "Application: %s",
                     hex2Str(felica_ctx->head.b.application_data, 4));
            u8g2_DrawStr(&m1_u8g2, 2, 26, text);
            snprintf(text, sizeof(text), "Protocol: %s",
                     hex2Str(felica_ctx->head.b.protocol_info, 3));
            u8g2_DrawStr(&m1_u8g2, 2, 40, text);
        } else {
            u8g2_DrawStr(&m1_u8g2, 2, 26, "No activation metadata");
        }
        if (felica_ctx->head.family == M1NFC_FAM_T4T) {
            if (felica_ctx->t2t.valid) {
                snprintf(text, sizeof(text), "NDEF message: %u bytes",
                         felica_ctx->t2t.ndef_len);
                u8g2_DrawStr(&m1_u8g2, 2, 56, text);
            } else {
                u8g2_DrawStr(&m1_u8g2, 2, 56, "No NDEF data");
            }
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_EMV &&
        s_info_detail_page == 1U) {
        nfc_info_page_start("EMV transactions");
        char text[40];
        uint8_t count = felica_ctx->emv.transaction_count;
        if (count > 0) {
            if (s_info_emv_transaction >= count) s_info_emv_transaction = count - 1U;
            const nfc_emv_transaction_t *transaction =
                &felica_ctx->emv.transactions[s_info_emv_transaction];
            snprintf(text, sizeof(text), "Record %u/%u ATC:%u",
                     s_info_emv_transaction + 1U, count, transaction->atc);
            u8g2_DrawStr(&m1_u8g2, 2, 22, text);
            snprintf(text, sizeof(text), "Amount:%llu", transaction->amount);
            u8g2_DrawStr(&m1_u8g2, 2, 32, text);
            snprintf(text, sizeof(text), "C:%04X Cur:%04X",
                     transaction->country, transaction->currency);
            u8g2_DrawStr(&m1_u8g2, 2, 42, text);
            snprintf(text, sizeof(text), "Date:%06lX", transaction->date);
            u8g2_DrawStr(&m1_u8g2, 2, 51, text);
            snprintf(text, sizeof(text), "Time:%06lX", transaction->time);
            u8g2_DrawStr(&m1_u8g2, 2, 60, text);
        } else {
            u8g2_DrawStr(&m1_u8g2, 2, 30, "No transaction logs");
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_EMV) {
        nfc_info_page_start("EMV application");
        const char *label = felica_ctx->emv.application_label;
        if (!label[0]) label = felica_ctx->emv.application_name;
        if (!label[0]) label = felica_ctx->emv.cardholder_name;
        u8g2_DrawStr(&m1_u8g2, 2, 24, label[0] ? label : "Payment card");
        char text[32];
        if (nfc_emv_format_pan(felica_ctx->emv.pan, felica_ctx->emv.pan_len,
                               text, sizeof(text)))
            u8g2_DrawStr(&m1_u8g2, 2, 36, text);
        snprintf(text, sizeof(text), "Exp:%02X/%02X PIN:%u",
                 felica_ctx->emv.expiration_year, felica_ctx->emv.expiration_month,
                 felica_ctx->emv.pin_try_counter);
        u8g2_DrawStr(&m1_u8g2, 2, 48, text);
        snprintf(text, sizeof(text), "Log records: %u", felica_ctx->emv.transaction_count);
        u8g2_DrawStr(&m1_u8g2, 2, 60, text);
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_T4T) {
        nfc_info_page_start("Type 4A NDEF");
        char text[32];
        if (felica_ctx->t2t.valid) {
            snprintf(text, sizeof(text), "NDEF message: %u bytes", felica_ctx->t2t.ndef_len);
            u8g2_DrawStr(&m1_u8g2, 2, 26, text);
            u8g2_DrawStr(&m1_u8g2, 2, 40, "Saved data available");
        } else {
            u8g2_DrawStr(&m1_u8g2, 2, 26, "No NDEF data");
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_NTAG4XX) {
        const char *model = ntag4xx_type_name(felica_ctx->desfire.version,
                                              sizeof(felica_ctx->desfire.version));
        nfc_info_page_start(model ? model : "NTAG4xx");
        char text[32];
        if (felica_ctx->desfire.version_valid) {
            snprintf(text, sizeof(text), "HW: %02X.%02X  SW: %02X.%02X",
                     felica_ctx->desfire.version[3], felica_ctx->desfire.version[4],
                     felica_ctx->desfire.version[10], felica_ctx->desfire.version[11]);
            u8g2_DrawStr(&m1_u8g2, 2, 26, text);
            snprintf(text, sizeof(text), "Storage: %02X  Proto: %02X",
                     felica_ctx->desfire.version[5], felica_ctx->desfire.version[6]);
            u8g2_DrawStr(&m1_u8g2, 2, 40, text);
        } else {
            u8g2_DrawStr(&m1_u8g2, 2, 26, "No version data");
        }
        goto info_done;
    }
    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_DESFIRE &&
        s_info_detail_page == 0U) {
        nfc_desfire_version_info_t version;
        bool have_version = nfc_desfire_version_parse(felica_ctx->desfire.version,
            NFC_DESFIRE_VERSION_SIZE, &version) && felica_ctx->desfire.version_valid;
        char text[32];
        if (have_version) {
            snprintf(text, sizeof(text), "DESFire %s", nfc_desfire_type_name(&version));
            nfc_info_page_start(text);
        } else {
            nfc_info_page_start("DESFire metadata");
        }
        if (have_version) {
            snprintf(text, sizeof(text), "HW: %02X.%02X  SW: %02X.%02X",
                     version.hw_major, version.hw_minor, version.sw_major, version.sw_minor);
            u8g2_DrawStr(&m1_u8g2, 2, 26, text);
        } else {
            u8g2_DrawStr(&m1_u8g2, 2, 26, "No version data");
        }
        snprintf(text, sizeof(text), "Applications: %u", felica_ctx->desfire.app_count);
        u8g2_DrawStr(&m1_u8g2, 2, 40, text);
        for (uint8_t group = 0; group < 2U; group++) {
            uint8_t first = group * 4U;
            if (first >= felica_ctx->desfire.app_count) break;
            uint8_t count = felica_ctx->desfire.app_count - first;
            if (count > 4U) count = 4U;
            if (nfc_desfire_format_hex(text, sizeof(text),
                    (const uint8_t *)&felica_ctx->desfire.app_ids[first],
                    count * NFC_DESFIRE_APP_ID_SIZE, NFC_DESFIRE_APP_ID_SIZE))
                u8g2_DrawStr(&m1_u8g2, 2, 52 + group * 12U, text);
        }
        goto info_done;
    }

    if (felica_ctx && felica_ctx->head.family == M1NFC_FAM_ULTRALIGHT &&
        felica_ctx->dump.has_dump) {
        nfc_supported_result_t result;
        if (nfc_info_ventra_parse(felica_ctx, &result)) {
            nfc_info_ventra(&result);
            goto info_done;
        }
        if (nfc_supported_parse_ultralight_c(
                felica_ctx->t2t.ultralight_c, felica_ctx->dump.data,
                felica_ctx->dump.unit_count * felica_ctx->dump.unit_size,
                felica_ctx->dump.valid_bits, felica_ctx->dump.valid_bits_bytes, &result)) {
            nfc_info_saflok(&result, true);
            goto info_done;
        }
        if (nfc_supported_parse(felica_ctx->dump.data,
                                felica_ctx->dump.unit_count * felica_ctx->dump.unit_size,
                                felica_ctx->dump.valid_bits, felica_ctx->dump.valid_bits_bytes,
                                &result)) {
            char text[40];
            if (result.type == NFC_SUPPORTED_TRT) {
                nfc_info_page_start("TRT Metro");
                nfc_info_money(text, sizeof(text), "Balance", result.balance, "RMB", 26);
                snprintf(text, sizeof(text), "Sale: %04u-%02u-%02u",
                         result.sale_year, result.sale_month, result.sale_day);
                u8g2_DrawStr(&m1_u8g2, 2, 40, text);
                snprintf(text, sizeof(text), "Time: %02u:%02u",
                         result.sale_hour, result.sale_minute);
                u8g2_DrawStr(&m1_u8g2, 2, 52, text);
            } else if (result.type == NFC_SUPPORTED_SONICARE) {
                nfc_info_page_start("Philips Sonicare");
                u8g2_DrawStr(&m1_u8g2, 2, 26,
                    result.head_type == NFC_SONICARE_HEAD_WHITE ? "Head: White" : "Head: Unknown");
                snprintf(text, sizeof(text), "Time: %02lu:%02lu:%02lu",
                         (unsigned long)(result.seconds_brushed / 3600U),
                         (unsigned long)((result.seconds_brushed / 60U) % 60U),
                         (unsigned long)(result.seconds_brushed % 60U));
                u8g2_DrawStr(&m1_u8g2, 2, 42, text);
            } else if (result.type == NFC_SUPPORTED_ALL_IN_ONE) {
                nfc_info_page_start("All-In-One");
                snprintf(text, sizeof(text), "Number: %lu", (unsigned long)result.card_uid);
                u8g2_DrawStr(&m1_u8g2, 2, 26, text);
                snprintf(text, sizeof(text), "Rides left: %u", result.card_lives);
                u8g2_DrawStr(&m1_u8g2, 2, 44, text);
            }
            goto info_done;
        }
    }

    /******************************/
    // Max 134   [hex]   | [Asc]
    // P000: 04 B7 28 13 | ..(.
    // P001: 27 3F 61 81 | '?a.
    // P002: F8 48 00 00 | .H..
    // P003: E1 10 3E 00 | ..>.
    // P004: 03 00 FE 00 | ....
    /******************************/

    s_page_scroll = nfc_t2t_pages_draw(nfc_ctx_get_t2t_page_count(), s_page_scroll);

info_done:
    m1_u8g2_nextpage();
}

/*============================================================================*/
/*                   NFC TOOLS — Helpers                                      */
/*============================================================================*/

/* Fuzzer card profiles for NFC-A emulation */
#define NFC_FUZZ_PROFILE_COUNT  4
static const char *nfc_fuzz_profile_names[] = {
	"Classic 1K", "Classic 4K", "Ultralight", "DESFire"
};
static const uint8_t nfc_fuzz_profile_atqa[][2] = {
	{0x04, 0x00}, {0x02, 0x00}, {0x44, 0x00}, {0x04, 0x03}
};
static const uint8_t nfc_fuzz_profile_sak[] = {
	0x08, 0x18, 0x00, 0x20
};
static const uint8_t nfc_fuzz_profile_uid_len[] = {
	4, 4, 7, 7
};

static void nfc_fuzz_draw_common(const char *title, uint8_t prof_sel,
                                 const uint8_t *uid, uint8_t uid_len, char line[32])
{
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 2, 10, title);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	nfc_info_drawf(line, 32, 2, 22, "Type: %s", nfc_fuzz_profile_names[prof_sel]);
	nfc_info_drawf(line, 32, 2, 32, "UID: %s", hex2Str((unsigned char*)uid, uid_len));
}

static void nfc_fuzz_draw_setup(uint8_t prof_sel, const uint8_t *uid, uint8_t uid_len,
                                int8_t dir, uint16_t delay_ms)
{
	char line[32];
	nfc_fuzz_draw_common("Fuzzer setup", prof_sel, uid, uid_len, line);

	nfc_info_drawf(line, sizeof(line), 2, 42, "Dir: %s  Dly: %ums",
	               (dir > 0) ? "UP" : "DN", delay_ms);

	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	m1_button_bar_draw(arrowdown_8x8, "Adj", ok_circle_8x8, "Start", NULL, NULL);

	m1_u8g2_nextpage();
}

static void nfc_fuzz_draw_running(uint8_t prof_sel, const uint8_t *uid, uint8_t uid_len,
                                  uint32_t count)
{
	char line[32];
	nfc_fuzz_draw_common("Fuzzer", prof_sel, uid, uid_len, line);

	nfc_info_drawf(line, sizeof(line), 2, 42, "Count: %lu", (unsigned long)count);

	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, NULL, NULL);

	m1_u8g2_nextpage();
}

/*============================================================================*/
/**
 * @brief nfc_tool_tag_info - Read NFC tag and display enhanced info
 *
 * Initiates an NFC read, then displays detailed card metadata including
 * manufacturer, card type, ATQA/SAK analysis, and memory info.
 *
 * @retval None
 */
/*============================================================================*/
static void nfc_tool_tag_info(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	/* Show "Place card" screen */
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 55, 20, "Tag Info");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 50, 30, "Hold card next");
	u8g2_DrawStr(&m1_u8g2, 50, 40, "to M1's back");
	m1_u8g2_nextpage();

	/* Start NFC read */
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
	vTaskDelay(50);

	/* Wait for read complete or BACK */
	bool read_done = false;
	while (!read_done)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE)
		{
			read_done = true;
			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
		}
		else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
				return;
			}
		}
	}

	/* Display enhanced tag info */
	nfc_run_ctx_t *c = nfc_ctx_get();
	if (!c || c->head.uid_len == 0)
	{
		m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
		return;
	}

	uint16_t info_page = 0;   /* 0 = summary, 1 = more detail */
	uint16_t page_scroll = 0;
	bool show = true;

	while (1)
	{
		if (show)
		{
			show = false;

			if (info_page == 0)
			{
				nfc_tag_summary_draw(c);
			}
			else
			{
				/* Page 1: T2T page dump (if available) */
				page_scroll = nfc_t2t_pages_draw(nfc_ctx_get_t2t_page_count(), page_scroll);
				m1_u8g2_nextpage();
			}
		}

		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret != pdTRUE) continue;

			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				break;
			}
			else if (bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (info_page == 0)
				{
					info_page = 1;
					page_scroll = 0;
					show = true;
				}
			}
			else if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (info_page == 1)
				{
					info_page = 0;
					show = true;
				}
			}
			else if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (info_page == 1 && page_scroll > 0)
				{
					page_scroll--;
					show = true;
				}
			}
			else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (info_page == 1)
				{
					uint16_t total = nfc_ctx_get_t2t_page_count();
					uint16_t max_scroll = (total > NFC_INFO_LINES_PER_SCREEN)
					    ? (total - NFC_INFO_LINES_PER_SCREEN) : 0;
					if (page_scroll < max_scroll)
					{
						page_scroll++;
						show = true;
					}
				}
			}
		}
	}

	/* Cleanup: stop any active read operation */
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
}


/*============================================================================*/
/**
 * @brief nfc_tool_clone_emu - Read NFC card then immediately emulate it
 *
 * One-step clone workflow: reads a source card, then starts emulating its
 * UID so another NFC reader/writer can capture it.
 *
 * @retval None
 */
/*============================================================================*/
static void nfc_tool_clone_emu(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	/* Show "Place source card" screen */
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 50, 15, "Clone Emulate");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 50, 26, "Place source");
	u8g2_DrawStr(&m1_u8g2, 50, 36, "card on M1's");
	u8g2_DrawStr(&m1_u8g2, 50, 46, "back to read");
	m1_u8g2_nextpage();

	/* Start NFC read */
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
	vTaskDelay(50);

	/* Wait for read complete or BACK */
	bool read_done = false;
	while (!read_done)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE)
		{
			read_done = true;
			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
		}
		else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
				return;
			}
		}
	}

	nfc_run_ctx_t *c = nfc_ctx_get();
	if (!c || c->head.uid_len == 0)
	{
		m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
		return;
	}

	/* Sync emulator context and start emulation */
	nfc_ctx_sync_emu();
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
	vTaskDelay(50);

	/* Show emulating screen */
	const char *emu_text = "Emulate UID";
	if (c->head.family == M1NFC_FAM_ULTRALIGHT &&
	    c->dump.has_dump && c->dump.data != NULL &&
	    c->dump.unit_size == 4 && c->dump.unit_count > 0)
	{
		emu_text = "Emulate";
	}
	else if (c->head.family == M1NFC_FAM_CLASSIC &&
	         c->dump.has_dump && c->dump.data != NULL &&
	         c->dump.unit_size == 16 && c->dump.unit_count > 0)
	{
		emu_text = "Emulate";
	}

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_emit_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 50, 15, emu_text);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 50, 26, "UID:");
	u8g2_DrawStr(&m1_u8g2, 50, 36, hex2Str(c->head.uid, c->head.uid_len));
	u8g2_DrawStr(&m1_u8g2, 50, 46, "Tag M1 on reader");
	m1_u8g2_nextpage();

	/* Wait for BACK to stop emulation */
	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				break;
			}
		}
	}

	/* Stop emulation */
	ListenerRequestStop();
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
	vTaskDelay(50);
}


/*============================================================================*/
/**
 * @brief nfc_tool_fuzzer - NFC UID fuzzer via emulation
 *
 * Cycles through NFC UIDs while emulating, allowing card type selection,
 * direction (increment/decrement), and delay configuration.
 *
 * @retval None
 */
/*============================================================================*/
static void nfc_tool_fuzzer(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	uint8_t prof_sel = 0;
	int8_t dir = 1;
	uint16_t delay_ms = 500;
	uint8_t setup_field = 0; /* 0=type, 1=dir, 2=delay */
	uint8_t uid[10];
	memset(uid, 0, sizeof(uid));
	uid[0] = 0x04; /* NXP manufacturer byte */

	/* --- Setup screen --- */
	nfc_fuzz_draw_setup(prof_sel, uid, nfc_fuzz_profile_uid_len[prof_sel], dir, delay_ms);

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		ret = xQueueReceive(button_events_q_hdl, &bs, 0);
		if (ret != pdTRUE) continue;

		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			return; /* Exit to tools menu */
		}
		else if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			break; /* Start fuzzing */
		}
		else if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
		{
			if (setup_field == 0) {
				prof_sel = (prof_sel + 1) % NFC_FUZZ_PROFILE_COUNT;
				memset(uid, 0, sizeof(uid));
				uid[0] = 0x04;
			} else if (setup_field == 1) {
				dir = (dir > 0) ? -1 : 1;
			} else {
				if (delay_ms < 2000) delay_ms += 100;
			}
			nfc_fuzz_draw_setup(prof_sel, uid, nfc_fuzz_profile_uid_len[prof_sel], dir, delay_ms);
		}
		else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
		{
			if (setup_field == 0) {
				prof_sel = (prof_sel == 0) ? (NFC_FUZZ_PROFILE_COUNT - 1) : (prof_sel - 1);
				memset(uid, 0, sizeof(uid));
				uid[0] = 0x04;
			} else if (setup_field == 1) {
				dir = (dir > 0) ? -1 : 1;
			} else {
				if (delay_ms > 100) delay_ms -= 100;
			}
			nfc_fuzz_draw_setup(prof_sel, uid, nfc_fuzz_profile_uid_len[prof_sel], dir, delay_ms);
		}
		else if (bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			setup_field = (setup_field + 1) % 3;
			nfc_fuzz_draw_setup(prof_sel, uid, nfc_fuzz_profile_uid_len[prof_sel], dir, delay_ms);
		}
		else if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			setup_field = (setup_field == 0) ? 2 : (setup_field - 1);
			nfc_fuzz_draw_setup(prof_sel, uid, nfc_fuzz_profile_uid_len[prof_sel], dir, delay_ms);
		}
	}

	/* --- Start emulation fuzzing --- */
	uint8_t uid_len = nfc_fuzz_profile_uid_len[prof_sel];
	uint32_t count = 0;

	/* Set initial emulator parameters */
	Emu_SetNfcA(uid, uid_len,
	            nfc_fuzz_profile_atqa[prof_sel][0],
	            nfc_fuzz_profile_atqa[prof_sel][1],
	            nfc_fuzz_profile_sak[prof_sel]);

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
	vTaskDelay(50);

	nfc_fuzz_draw_running(prof_sel, uid, uid_len, count);

	/* Fuzzing loop: use timed queue receive for delay between UID steps */
	bool running = true;
	while (running)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(delay_ms));
		if (ret == pdTRUE)
		{
			if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			{
				ret = xQueueReceive(button_events_q_hdl, &bs, 0);
				if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					running = false;
					break;
				}
			}
		}

		/* Timeout = step to next UID */
		nfc_uid_step(uid, uid_len, dir);
		count++;

		/* Update emulator with new UID (live update, no stop/start needed) */
		Emu_SetNfcA(uid, uid_len,
		            nfc_fuzz_profile_atqa[prof_sel][0],
		            nfc_fuzz_profile_atqa[prof_sel][1],
		            nfc_fuzz_profile_sak[prof_sel]);

		nfc_fuzz_draw_running(prof_sel, uid, uid_len, count);
	}

	/* Stop emulation */
	ListenerRequestStop();
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
	vTaskDelay(50);
}


/*============================================================================*/
/**
 * @brief nfc_tool_unlock_read - Read NFC tag with user-entered password
 *
 * Prompts the user for a 4-byte hex password via the short keyboard,
 * stores it as the manual password, then initiates a tag read.
 * The poller will use this password for PWD_AUTH before reading pages.
 *
 * @retval None
 */
/*============================================================================*/
static void nfc_tool_unlock_read(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	char pwd_buf[12]; /* "00 00 00 00" + null */
	uint8_t pwd_bytes[4];

	/* Check if a captured password is available and pre-fill */
	uint8_t cap_pwd[4];
	if (nfc_ctx_get_captured_pwd(cap_pwd)) {
		snprintf(pwd_buf, sizeof(pwd_buf), "%02X %02X %02X %02X",
				 cap_pwd[0], cap_pwd[1], cap_pwd[2], cap_pwd[3]);
	} else {
		strcpy(pwd_buf, "00 00 00 00");
	}

	/* Show hex keyboard for 4-byte password entry */
	uint8_t len = m1_vkbs_get_data("NFC Password", pwd_buf);
	if (len == 0) {
		return; /* User cancelled */
	}

	nfc_ndef_key_t parsed;
	if (!nfc_ndef_key_parse(pwd_buf, &parsed) || parsed.type != NFC_NDEF_KEY_NTAG_PWD) {
		m1_message_box(&m1_u8g2, "Invalid password", NULL, " ", res_string(IDS_BACK));
		return;
	}
	memcpy(pwd_bytes, parsed.data.pwd, sizeof(pwd_bytes));

	/* Store as manual password — poller will use it on next read */
	nfc_ctx_set_manual_pwd(pwd_bytes);

	/* Show "Place card" screen */
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 50, 15, "Unlock Read");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 50, 26, "PWD:");
	{
		char pwd_disp[16];
		snprintf(pwd_disp, sizeof(pwd_disp), "%02X %02X %02X %02X",
				 pwd_bytes[0], pwd_bytes[1], pwd_bytes[2], pwd_bytes[3]);
		u8g2_DrawStr(&m1_u8g2, 50, 36, pwd_disp);
	}
	u8g2_DrawStr(&m1_u8g2, 50, 46, "Hold card on M1");
	m1_u8g2_nextpage();

	/* Start NFC read */
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
	vTaskDelay(50);

	/* Wait for read complete or BACK */
	bool read_done = false;
	while (!read_done)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE)
		{
			read_done = true;
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

			nfc_run_ctx_t *c = nfc_ctx_get();
			if (c && c->head.uid_len > 0) {
				/* Show result */
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				u8g2_DrawStr(&m1_u8g2, 2, 12, "Unlock Read Done");
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				u8g2_DrawStr(&m1_u8g2, 2, 24, c->ui.title_text);
				u8g2_DrawStr(&m1_u8g2, 2, 34, "UID:");
				u8g2_DrawStr(&m1_u8g2, 30, 34, c->ui.uid_text);
				if (c->dump.has_dump) {
					char pg_str[24];
					snprintf(pg_str, sizeof(pg_str), "Pages: %u",
							 (unsigned)nfc_ctx_get_t2t_page_count());
					u8g2_DrawStr(&m1_u8g2, 2, 44, pg_str);
				}
				m1_u8g2_nextpage();

				/* Wait for BACK */
				while (1) {
					ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
					if (ret != pdTRUE) continue;
					if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
					ret = xQueueReceive(button_events_q_hdl, &bs, 0);
					if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
						break;
				}
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				/* User cancelled — stop reader and clear manual password */
				m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_STOP);
				nfc_ctx_clear_manual_pwd();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				read_done = true;
			}
		}
	}
}

static void nfc_unlock_with_reader(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	nfc_run_ctx_t *c = nfc_ctx_get();

	if (!c || c->head.uid_len == 0) {
		m1_message_box(&m1_u8g2, "No card loaded", "Load a card first", "", res_string(IDS_BACK));
		return;
	}

	nfc_ctx_clear_captured_pwd();

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 2, 12, "Unlock with Reader");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 26, "Emulating card UID...");
	u8g2_DrawStr(&m1_u8g2, 2, 38, "Tap M1 on the reader");
	u8g2_DrawStr(&m1_u8g2, 2, 50, "to capture password");
	m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, NULL, NULL);
	m1_u8g2_nextpage();

	nfc_ctx_sync_emu();
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
	vTaskDelay(50);

	bool captured = false;
	uint8_t cap_pwd[4] = {0};
	while (!captured)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(200));
		if (ret == pdTRUE)
		{
			if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			{
				ret = xQueueReceive(button_events_q_hdl, &bs, 0);
				if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				{
					ListenerRequestStop();
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
					m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
					vTaskDelay(50);
					return;
				}
			}
		}
		if (nfc_ctx_get_captured_pwd(cap_pwd))
			captured = true;
	}

	ListenerRequestStop();
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
	vTaskDelay(100);

	{
		char pwd_str[16];
		snprintf(pwd_str, sizeof(pwd_str), "%02X %02X %02X %02X",
				 cap_pwd[0], cap_pwd[1], cap_pwd[2], cap_pwd[3]);
		m1_u8g2_firstpage();
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		u8g2_DrawStr(&m1_u8g2, 2, 12, "Password Captured!");
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 2, 26, "PWD:");
		u8g2_DrawStr(&m1_u8g2, 32, 26, pwd_str);
		u8g2_DrawStr(&m1_u8g2, 2, 40, "Hold card on M1");
		u8g2_DrawStr(&m1_u8g2, 2, 50, "to read all pages");
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Read", NULL, NULL);
		m1_u8g2_nextpage();
	}

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
		ret = xQueueReceive(button_events_q_hdl, &bs, 0);
		if (ret != pdTRUE) continue;
		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			return;
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
		    || bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
			break;
	}

	nfc_ctx_set_manual_pwd(cap_pwd);

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 50, 15, "Reading...");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 50, 28, "with password");
	u8g2_DrawStr(&m1_u8g2, 50, 40, "Hold card on M1");
	m1_u8g2_nextpage();

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
	vTaskDelay(50);

	bool read_done = false;
	while (!read_done)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE)
		{
			read_done = true;
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			c = nfc_ctx_get();
			if (c && c->head.uid_len > 0)
			{
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				u8g2_DrawStr(&m1_u8g2, 2, 12, "Card Unlocked!");
				u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
				u8g2_DrawStr(&m1_u8g2, 2, 24, c->ui.title_text);
				u8g2_DrawStr(&m1_u8g2, 2, 34, c->ui.uid_text);
				if (c->dump.has_dump) {
					char pg_str[24];
					snprintf(pg_str, sizeof(pg_str), "Pages: %u",
							 (unsigned)nfc_ctx_get_t2t_page_count());
					u8g2_DrawStr(&m1_u8g2, 2, 44, pg_str);
				}
				m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Save", NULL, NULL);
				m1_u8g2_nextpage();

				while (1)
				{
					ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
					if (ret != pdTRUE) continue;
					if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
					ret = xQueueReceive(button_events_q_hdl, &bs, 0);
					if (ret != pdTRUE) continue;
					if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
					    || bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK) {
						nfc_read_more_options_save();
						break;
					}
					if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
						break;
				}
			}
			else
				m1_message_box(&m1_u8g2, "Read failed", "No card detected", "", res_string(IDS_BACK));
		}
		else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_STOP);
				nfc_ctx_clear_manual_pwd();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				read_done = true;
			}
		}
	}
	nfc_ctx_clear_manual_pwd();
}


/*============================================================================*/
/**
 * @brief nfc_tool_cyborg_detector - Continuous NFC field for implant LED testing
 *
 * Turns on the NFC field continuously so body implant LEDs light up when
 * held near the device's back. Press BACK to stop and return.
 *
 * @retval None
 */
/*============================================================================*/
static void nfc_tool_cyborg_detector(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	/* Turn on NFC field */
	rfalFieldOnAndStartGT();

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, "Cyborg Detector");
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 26, "NFC field is ON");
	u8g2_DrawStr(&m1_u8g2, 4, 38, "Hold implant near back");
	m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, NULL, NULL);
	m1_u8g2_nextpage();

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_L);

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				rfalFieldOff();
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				xQueueReset(main_q_hdl);
				return;
			}
		}
	}
}


/*============================================================================*/
/**
 * @brief nfc_tool_parse_ndef_text - Parse NDEF TLV from T2T context
 *
 * Extracts URI and Text records from the NDEF data stored in the NFC
 * context's T2T info structure.
 *
 * @param[out] out      Output buffer for parsed text
 * @param[in]  out_size Size of output buffer
 * @retval Number of characters written
 */
/*============================================================================*/
static uint16_t nfc_tool_parse_ndef_text(char *out, uint16_t out_size)
{
	nfc_run_ctx_t *c = nfc_ctx_get();
	out[0] = '\0';

	if (!c || !c->t2t.valid || c->t2t.ndef_len == 0)
		return 0;

	return ndef_parse_records(c->t2t.ndef, c->t2t.ndef_len, out, out_size);
}


/*============================================================================*/
/**
 * @brief nfc_tool_read_ndef - Read and display NDEF content from NFC tag
 *
 * Initiates an NFC read, then parses NDEF data (URI/Text records) from
 * T2T tags and displays them on screen.
 *
 * @retval None
 */
/*============================================================================*/
static void nfc_tool_read_ndef(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t scanning = 1;
	char ndef_text[256];

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 55, 20, "Read NDEF");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 50, 35, "Hold tag to back");
	m1_u8g2_nextpage();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret != pdTRUE) continue;
			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				if (scanning)
					m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				xQueueReset(main_q_hdl);
				return;
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE)
		{
			scanning = 0;
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			m1_buzzer_notification();
			nfc_tool_parse_ndef_text(ndef_text, sizeof(ndef_text));

			/* Draw NDEF content */
			m1_u8g2_firstpage();
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
			u8g2_DrawStr(&m1_u8g2, 1, 10, "NDEF Content");

			u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
			if (ndef_text[0] == '\0')
			{
				u8g2_DrawStr(&m1_u8g2, 4, 28, "No NDEF data found");
				u8g2_DrawStr(&m1_u8g2, 4, 40, "Try scanning a tag");
			}
			else
			{
				/* Render up to 4 lines of NDEF text */
				char buf[128];
				strncpy(buf, ndef_text, sizeof(buf) - 1);
				buf[sizeof(buf) - 1] = '\0';

				char *line = buf;
				uint8_t y = 24;
				uint8_t line_count = 0;
				while (line && *line && line_count < 4)
				{
					char *nl = strchr(line, '\n');
					if (nl) *nl = '\0';
					if (strlen(line) > 21) line[21] = '\0';
					u8g2_DrawStr(&m1_u8g2, 2, y, line);
					y += 10;
					line_count++;
					if (nl) line = nl + 1;
					else break;
				}
			}

			m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, NULL, NULL);
			m1_u8g2_nextpage();
		}
	}
}


/*============================================================================*/
/**
 * @brief Create and write an NDEF record to a Type 2 or Type 4 tag
 *
 * Prompts for a URI, text, phone number, or Wi-Fi credential and writes the
 * encoded record to Type 2 Tag pages or a Type 4 NDEF file. The confirmation
 * screen accepts either a 4-byte NTAG password or a 16-byte ULC key.
 * @retval None
 */
/*============================================================================*/
static void nfc_tool_write_ndef(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	const char *record_types[] = {"URL", "Text", "Phone", "Wi-Fi"};
	nfc_ndef_key_t ndef_key = {0};
	char field[128] = "";
	char secondary_field[64] = "";
	char default_url[] = "https://github.com/hapaxx11/M1";
	char default_field[] = "";

	while (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
	{
		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			xQueueReceive(button_events_q_hdl, &bs, 0);
	}

	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	m1_gui_submenu_update(record_types, 4, 0, X_MENU_UPDATE_RESET);
	uint8_t authoring_type = 0xFF;
	while (authoring_type == 0xFF)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE || q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
		ret = xQueueReceive(button_events_q_hdl, &bs, 0);
		if (ret != pdTRUE) continue;

		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			return;
		}
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			authoring_type = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
		else if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			m1_gui_submenu_update(record_types, 4, 0, X_MENU_UPDATE_MOVE_UP);
		else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			m1_gui_submenu_update(record_types, 4, 0, X_MENU_UPDATE_MOVE_DOWN);
	}
	if (authoring_type >= 4) return;

	uint8_t vkb_ret = 0;
	if (authoring_type == NFC_NDEF_AUTHOR_WIFI)
	{
		char default_ssid[] = "";
		vkb_ret = m1_vkb_get_filename("Enter Wi-Fi SSID:", default_ssid, field);
		if (!vkb_ret || field[0] == '\0') return;

		const char *wifi_security_options[] = {"Open network", "Secured network"};
		m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
		m1_gui_submenu_update(wifi_security_options, 2, 0, X_MENU_UPDATE_RESET);
		uint8_t wifi_security = 0xFFu;
		while (wifi_security == 0xFFu)
		{
			ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
			if (ret != pdTRUE || q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret != pdTRUE) continue;

			if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				xQueueReset(main_q_hdl);
				return;
			}
			if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
				wifi_security = m1_gui_submenu_update(
					NULL, 0, 0, MENU_UPDATE_NONE);
			else if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
				m1_gui_submenu_update(wifi_security_options, 2, 0,
				                      X_MENU_UPDATE_MOVE_UP);
			else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
				m1_gui_submenu_update(wifi_security_options, 2, 0,
				                      X_MENU_UPDATE_MOVE_DOWN);
		}
		if (wifi_security >= 2u) return;
		if (wifi_security == 1u)
		{
			char default_password[] = "";
			vkb_ret = m1_vkb_get_filename(
				"Enter Wi-Fi password:", default_password, secondary_field);
			if (!vkb_ret || secondary_field[0] == '\0') return;
		}
	}
	else
	{
		char *prompt = "Enter URL:";
		char *default_value = default_url;
		if (authoring_type == NFC_NDEF_AUTHOR_TEXT)
		{
			prompt = "Enter text:";
			default_value = default_field;
		}
		else if (authoring_type == NFC_NDEF_AUTHOR_PHONE)
		{
			prompt = "Enter phone number:";
			default_value = default_field;
		}
		vkb_ret = m1_vkb_get_filename(prompt, default_value, field);
		if (!vkb_ret || field[0] == '\0') return;
	}

	uint8_t ndef_record[128];
	size_t ndef_total = nfc_ndef_authoring_encode(
		(nfc_ndef_authoring_type_t)authoring_type,
		field,
		secondary_field,
		ndef_record,
		sizeof(ndef_record));
	if (ndef_total == 0)
	{
		m1_message_box(&m1_u8g2, "NDEF Maker", "Content is too large", "Use shorter text", "BACK to return");
		return;
	}

	size_t ndef_message_size = ndef_total;
	/* Pad to 4-byte alignment for T2T pages */
	while (ndef_total % 4 != 0)
		ndef_record[ndef_total++] = 0x00;

	/* Show write confirmation screen */
redraw_confirmation:
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, "Write NDEF Record");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 26, record_types[authoring_type]);
	if (ndef_key.type != NFC_NDEF_KEY_NONE && settings_show_key_blocks()) {
		uint8_t key_len = ndef_key.type == NFC_NDEF_KEY_NTAG_PWD ? 4 : 16;
		char key_text[33];
		static const char hex[] = "0123456789ABCDEF";
		for (uint8_t i = 0; i < key_len; i++) {
			key_text[i * 2] = hex[ndef_key.data.ulc[i] >> 4];
			key_text[i * 2 + 1] = hex[ndef_key.data.ulc[i] & 0x0F];
		}
		key_text[key_len * 2] = '\0';
		if (key_len == 4) {
			u8g2_DrawStr(&m1_u8g2, 4, 38, "NTAG password:");
			u8g2_DrawStr(&m1_u8g2, 4, 48, key_text);
		} else {
			char first_half[17];
			memcpy(first_half, key_text, 16);
			first_half[16] = '\0';
			u8g2_DrawStr(&m1_u8g2, 4, 38, first_half);
			u8g2_DrawStr(&m1_u8g2, 4, 48, &key_text[16]);
		}
	} else {
		if (authoring_type != NFC_NDEF_AUTHOR_WIFI) {
			char preview[22];
			strncpy(preview, field, sizeof(preview) - 1);
			preview[sizeof(preview) - 1] = '\0';
			u8g2_DrawStr(&m1_u8g2, 4, 38, preview);
		}
		if (ndef_key.type != NFC_NDEF_KEY_NONE)
			u8g2_DrawStr(&m1_u8g2, 4, 48, "Custom key set");
	}
	m1_button_bar_draw(NULL, "Key", ok_circle_8x8, "Write", NULL, NULL);
	m1_u8g2_nextpage();

	/* Wait for OK or BACK */
	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;

		ret = xQueueReceive(button_events_q_hdl, &bs, 0);
		if (ret != pdTRUE) continue;

		if (bs.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			char key_buf[40] = "";
			if (ndef_key.type != NFC_NDEF_KEY_NONE) {
				uint8_t key_len = ndef_key.type == NFC_NDEF_KEY_NTAG_PWD ? 4 : 16;
				static const char hex[] = "0123456789ABCDEF";
				for (uint8_t i = 0; i < key_len; i++) {
					key_buf[i * 2] = hex[ndef_key.data.ulc[i] >> 4];
					key_buf[i * 2 + 1] = hex[ndef_key.data.ulc[i] & 0x0F];
				}
				key_buf[key_len * 2] = '\0';
			}
			uint8_t len = m1_vkbs_get_data("NDEF key (4/16B)", key_buf);
			if (len > 0) {
				nfc_ndef_key_t parsed;
				if (nfc_ndef_key_parse(key_buf, &parsed)) {
					ndef_key = parsed;
				} else {
					m1_message_box(&m1_u8g2, "Invalid NDEF key", "Use 4 or 16 bytes", NULL, "BACK to return");
				}
			}
			memset(key_buf, 0, sizeof(key_buf));
			goto redraw_confirmation;
		}
		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
		{
			xQueueReset(main_q_hdl);
			return;
		}
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK
		    || bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
		{
			/* Show writing screen */
			m1_u8g2_firstpage();
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
			u8g2_DrawStr(&m1_u8g2, 4, 25, "Writing NDEF...");
			u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
			u8g2_DrawStr(&m1_u8g2, 4, 40, "Hold tag to back");
			m1_u8g2_nextpage();

			/* Authenticate ULC before any page access and bound writes to user pages. */
			uint16_t pages_needed = ndef_pages_needed(ndef_total);
			if (ndef_key.type == NFC_NDEF_KEY_ULC_3DES)
				nfc_ctx_set_auth_key(ndef_key.data.ulc, NFC_AUTH_KEY_ULC);
			nfc_ulc_auth_result_t ulc_result = nfc_poller_ulc_authenticate_session();
			bool ulc_detected = ulc_result != NFC_ULC_AUTH_NOT_ULC;
			bool ulc_write_valid = !ulc_detected ||
				(ulc_result == NFC_ULC_AUTH_SUCCESS &&
				 nfc_ulc_ndef_write_range_valid(4U, pages_needed));
			bool ntag_auth_valid = true;
			if (!ulc_detected && ndef_key.type == NFC_NDEF_KEY_NTAG_PWD) {
				uint8_t pack[2];
				ntag_auth_valid = nfc_poller_pwd_auth(ndef_key.data.pwd, pack) == RFAL_ERR_NONE;
			}

			/* Read page 0 to validate the capability container before writing. */
			uint8_t version[8];
			uint16_t version_len = 0U;
			uint16_t page_count = 0U;
			if (!ulc_detected &&
				nfc_poller_get_version(version, sizeof(version), &version_len) == RFAL_ERR_NONE &&
				version_len == sizeof(version))
				page_count = ntag_i2c_version_page_count(version, version_len);
			bool i2c = page_count != 0U;

			uint8_t tag_header[16] = {0};
			uint16_t tag_header_len = 0;
			ReturnCode err = rfalT2TPollerRead(
				0, tag_header, sizeof(tag_header), &tag_header_len);
			bool capacity_valid =
				err == RFAL_ERR_NONE && tag_header_len >= sizeof(tag_header) &&
				nfc_ndef_authoring_fits_capacity(ndef_total, &tag_header[12]) &&
				(!i2c || 4U + pages_needed <= (page_count == 485U ? 481U : 227U)) &&
				ulc_write_valid && ntag_auth_valid;
			if (!capacity_valid)
				err = RFAL_ERR_PARAM;

			/* Write NDEF to pages starting at page 4 (user data area). */
			uint8_t sector = 0U;
			for (uint16_t p = 0; capacity_valid && p < pages_needed; p++)
			{
				err = nfc_poller_t2t_write_linear(page_count, i2c, 4U + p,
					                                  &ndef_record[p * 4], &sector);
				if (err != RFAL_ERR_NONE) break;
				m1_wdt_reset();
			}
			if (err != RFAL_ERR_NONE && !i2c && ndef_key.type == NFC_NDEF_KEY_NONE)
				err = nfc_poller_t4t_write_ndef(ndef_record, ndef_message_size);

			/* Show result */
			m1_u8g2_firstpage();
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
			if (err == RFAL_ERR_NONE) {
				u8g2_DrawStr(&m1_u8g2, 4, 25, "NDEF Written!");
				m1_buzzer_notification();
			} else {
				u8g2_DrawStr(&m1_u8g2, 4, 25, "Write Failed!");
				u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
				u8g2_DrawStr(&m1_u8g2, 4, 40,
				             capacity_valid ? "Use writable tag" :
				             !ntag_auth_valid ? "NTAG auth failed" :
				             (ulc_detected && ulc_result != NFC_ULC_AUTH_SUCCESS) ?
				                              "ULC auth failed" : "Tag too small or invalid");
			}
			m1_u8g2_nextpage();
			vTaskDelay(pdMS_TO_TICKS(2000));
			return;
		}
	}
}

static bool nfc_ulc_prompt_key(uint8_t key[16])
{
	char key_buf[40] = "425245414B4D454946594F5543414E21";
	uint8_t len = m1_vkbs_get_data("DES/3DES Key", key_buf);
	if (len == 0) return false;
	if (!nfc_ulc_parse_key_line(key_buf, key)) {
		m1_message_box(&m1_u8g2, "Invalid key", "Enter 16 hex bytes", NULL, "BACK to return");
		return false;
	}
	return true;
}



/*============================================================================*/
/**
 * @brief nfc_saved - Load and display NFC card data from saved file
 * 
 * This function allows the user to browse and load a previously saved
 * NFC card file from SD card. It validates the file extension (.nfc),
 * loads the file data into NFC context, and enters the submenu view
 * with the loaded card data.
 * 
 * The function handles various error conditions:
 * - File not selected
 * - Invalid file name
 * - Invalid extension
 * - File load failure
 * 
 * @retval None
 */
/*============================================================================*/
/*============================================================================*/
/**
 * @brief nfc_saved - Browse and load NFC card data from saved file
 * 
 * This function uses the uiView system to browse and load a previously saved
 * NFC card file from SD card. It follows the same pattern as RFID's saved
 * functionality for consistency.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_saved(void)
{
	nfc_run_ctx_t ctx;
    nfc_run_ctx_init(&ctx);
	
	platformLog("nfc_saved()\r\n");
	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	nfc_uiview_gui_latest_param = 0xFF; // Initialize with an invalid parameter
	// initial
	m1_uiView_functions_init(VIEW_MODE_NFC_END, view_nfc_read_table);
	m1_uiView_display_switch(VIEW_MODE_NFC_SAVED_BROWSE, 0);

	// loop
	while( m1_uiView_q_message_process() )
	{
		;
	}
} 


/*============================================================================*/
/**
 * @brief nfc_read_more_options_save - Save NFC card data to SD card file
 * 
 * Saves the current NFC card context to a file on the SD card in
 * the NFC directory. The function:
 * 1. Checks SD card free space (minimum 4KB required)
 * 2. Creates /NFC directory if it doesn't exist
 * 3. Prompts user for filename using virtual keyboard
 * 4. Validates filename doesn't already exist
 * 5. Writes card data in M1 NFC device format (Version 4)
 * 6. Includes device type, UID, ATQA, SAK, and page dumps (for Ultralight/NTAG)
 * 
 * @retval 0 Success
 * @retval 1 Insufficient SD card space
 * @retval 2 Directory creation failed
 * @retval 3 User cancelled (escaped)
 * @retval 4 File creation failed
 */
/*============================================================================*/
static uint8_t nfc_read_more_options_save(void)
{
	char filepath[128];
	uint8_t error;
	nfc_run_ctx_t* c;

	// Get filename from user and create full path
	error = nfc_save_file_keyboard(filepath);
	if (error != 0) {
		// Error or user escaped
		if (error != 3) { // Not user escape - show error
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			m1_u8g2_firstpage();
			u8g2_DrawXBMP(&m1_u8g2, 32, 0, 63, 63, micro_sd_card_error);
			m1_u8g2_nextpage();
		}
		return error;
	}

	// Save NFC profile to file
	c = nfc_ctx_get();
	if (!c) {
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		m1_u8g2_firstpage();
		u8g2_DrawXBMP(&m1_u8g2, 32, 0, 63, 63, micro_sd_card_error);
		m1_u8g2_nextpage();
		return 4; // Error
	}

	if (nfc_profile_save(filepath, c)) {
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		m1_u8g2_firstpage();
		u8g2_DrawXBMP(&m1_u8g2, 32, 0, 63, 63, nfc_saved_63_63);
		m1_u8g2_nextpage();
		return 0; // Success
	} else {
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		m1_u8g2_firstpage();
		u8g2_DrawXBMP(&m1_u8g2, 32, 0, 63, 63, micro_sd_card_error);
		m1_u8g2_nextpage();
		return 4; // Error
	}
} 

/*============================================================================*/
/**
 * @brief nfc_edit_uid_kp_handler - Handle keypad input for NFC edit UID view
 * 
 * Processes button events in the NFC edit UID view:
 * - BACK: Return to submenu
 * 
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_edit_uid_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
		{
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		}
	}
	return 1;
}

/*============================================================================*/
/**
 * @brief nfc_edit_uid_gui_create - Create and initialize NFC edit UID view
 * 
 * Initializes the edit UID view and triggers an update.
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_edit_uid_gui_create(uint8_t param)
{
	s_edit_uid_started = false;  // 초기화
	m1_uiView_display_update(param);
}

/*============================================================================*/
/**
 * @brief nfc_edit_uid_gui_destroy - Destroy NFC edit UID view
 * 
 * Cleanup function for edit UID view (currently empty).
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_edit_uid_gui_destroy(uint8_t param)
{
	s_edit_uid_started = false;  // 플래그 초기화
}

/*============================================================================*/
/**
 * @brief nfc_edit_uid_gui_update - Update NFC edit UID view display
 * 
 * Handles UID editing using virtual keyboard. This function is called
 * from the view system's update cycle, allowing m1_vkbs_get_data() to
 * work properly within the message loop.
 * 
 * @param[in] param View parameter (0 = start edit)
 * @retval None
 */
/*============================================================================*/
static void nfc_edit_uid_gui_update(uint8_t param)
{
	char data_buffer[64];
	uint8_t data_size;
	uint8_t val;
	const uint8_t *pBitmap;

	// param==0일 때만 실행 (한 번만 실행되도록)
	if (param != 0 || s_edit_uid_started) {
		return;
	}
	
	s_edit_uid_started = true;  // 시작 플래그 설정
	
	nfc_run_ctx_t* c = nfc_ctx_get();
	if (!c || c->file.source_kind != LOAD_FILE) {
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		return;
	}

	// Get current UID length
	data_size = c->head.uid_len;
	if (data_size==0 || data_size > 10) {
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		return;
	}

	memset(data_buffer, 0, sizeof(data_buffer));

	// Set initial text from current UID
	m1_byte_to_hextext(c->head.uid, data_size, data_buffer);

	// Debug: Print data_buffer contents before m1_vkbs_get_data
	platformLog("[NFC Edit UID] data_size=%d, uid_len=%d\r\n", data_size, c->head.uid_len);
	platformLog("[NFC Edit UID] data_buffer='%s' (len=%d)\r\n", data_buffer, (int)strlen(data_buffer));
	platformLog("[NFC Edit UID] UID bytes: %s\r\n", hex2Str(c->head.uid, data_size));

	// Get new UID from user (hex input) - this works within view message loop
	val = m1_vkbs_get_data("Enter hex UID:", data_buffer);
	

	if (val) {
		// Validate and convert hex string to bytes
		uint8_t new_uid[10];
		memset(new_uid, 0, sizeof(new_uid));
		
		int converted = m1_strtob_with_base(data_buffer, new_uid, sizeof(new_uid), 16);
		
		// Validate length matches original
		if (converted != data_size) {
			// Show error
			pBitmap = micro_sd_card_error;
			m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
			uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
			return;
		}

		// Update context
		memcpy(c->head.uid, new_uid, data_size);
		c->head.uid_len = data_size;
		nfc_ctx_refresh_ui();

		// Save to existing file
		if (c->file.path[0] != '\0') {
			// Use nfc_profile_save to save updated data
			if (nfc_profile_save(c->file.path, c)) {
				pBitmap = nfc_saved_63_63;
			} else {
				pBitmap = micro_sd_card_error;
			}
		} else {
			pBitmap = micro_sd_card_error;
		}

		m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
	} else {
		// User cancelled
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
	}
}

/*============================================================================*/
/**
 * @brief nfc_edit_uid_gui_message - Process messages for NFC edit UID view
 * 
 * Handles messages from the main queue, primarily keypad events.
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_edit_uid_gui_message(void)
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
			ret_val = nfc_edit_uid_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if ( q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		}
	} 

	return ret_val;
}

/*============================================================================*/
/**
 * @brief nfc_edit_uid_gui_init - Initialize and register NFC edit UID view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC edit UID view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_edit_uid_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_EDIT_UID, nfc_edit_uid_gui_create, nfc_edit_uid_gui_update, nfc_edit_uid_gui_destroy, nfc_edit_uid_gui_message);
}

/*============================================================================*/
/**
 * @brief nfc_read_more_options_delete - Delete loaded NFC card file
 * 
 * Shows confirmation dialog and deletes the loaded NFC card file.
 * 
 * @retval 0 File deleted successfully (exit signal)
 * @retval 1 User cancelled or error
 */
/*============================================================================*/
static uint8_t nfc_read_more_options_delete(void)
{
	// Wait for user input
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	// Show confirmation dialog
	char szString[128];
	char filename[64];

	nfc_run_ctx_t* c = nfc_ctx_get();
	if (!c || c->file.source_kind != LOAD_FILE) {
		return 1; // Only available for loaded files
	}

	if (c->file.path[0]=='\0') {
		return 1; // No file path
	}
	
	// Extract filename from path
	const char *pbuff = fu_get_filename(c->file.path);
	if (pbuff) {
		strncpy(filename, pbuff, sizeof(filename) - 1);
		filename[sizeof(filename) - 1] = '\0';
		fu_get_filename_without_ext(filename, filename, sizeof(filename));
	} else {
		strcpy(filename, "file");
	}

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 2, 12, "Delete file?");

	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	snprintf(szString, sizeof(szString), "Name: %s", filename);
	u8g2_DrawStr(&m1_u8g2, 2, 22, szString);

	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	// Use title_text from NFC context
	if (c->ui.title_text[0] != '\0') {
		strncpy(szString, c->ui.title_text, sizeof(szString) - 1);
		szString[sizeof(szString) - 1] = '\0';
	} else {
		strcpy(szString, "NFC");
	}
	u8g2_DrawStr(&m1_u8g2, 2, 32, szString);

	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	snprintf(szString, sizeof(szString), "UID: %s", hex2Str(c->head.uid, c->head.uid_len));
	u8g2_DrawStr(&m1_u8g2, 2, 42, szString);

	// Bottom bar: LEFT=Cancel, RIGHT=Delete
	m1_draw_bottom_bar(&m1_u8g2, arrowleft_8x8, "Cancel", "Delete", arrowright_8x8);
	m1_u8g2_nextpage();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret==pdTRUE)
		{
			if (q_item.q_evt_type==Q_EVENT_KEYPAD)
			{
				ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
				if (ret==pdTRUE)
				{
					if (this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK)
					{
						// Confirm delete
						uint8_t delete_ret = m1_fb_delete_file(c->file.path);
						if (delete_ret==0) {
							// Show success message
							m1_u8g2_firstpage();
							u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
							u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
							u8g2_DrawStr(&m1_u8g2, 2, 12, "Delete");
							u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
							u8g2_DrawStr(&m1_u8g2, 10, 22, "Delete success");
							m1_u8g2_nextpage();
							uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);

							return 0; // Exit signal
						} else {
							// Show error
							m1_u8g2_firstpage();
							u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
							u8g2_DrawXBMP(&m1_u8g2, 32, 0, 63, 63, micro_sd_card_error);
							m1_u8g2_nextpage();
							uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);

							return 1;
						}
					} // else if (this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK)
					else if ( this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK ||
							this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
					{
						// Cancel
						return 1;
					}
				} // if (ret==pdTRUE)
			} // if (q_item.q_evt_type==Q_EVENT_KEYPAD)
		} // if (ret==pdTRUE)
	} // while (1)

	return 1;
} 


/*============================================================================*/
/**
 * @brief nfc_rename_kp_handler - Handle keypad input for NFC rename view
 * 
 * Processes button events in the NFC rename view:
 * - BACK: Return to submenu
 * 
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_rename_kp_handler(void)
{
	S_M1_Buttons_Status this_button_status;
	BaseType_t ret;

	ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	if (ret==pdTRUE)
	{
		if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
		{
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		}
	}
	return 1;
}

/*============================================================================*/
/**
 * @brief nfc_rename_gui_create - Create and initialize NFC rename view
 * 
 * Initializes the rename view and triggers an update.
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_rename_gui_create(uint8_t param)
{
	m1_uiView_display_update(param);
}

/*============================================================================*/
/**
 * @brief nfc_rename_gui_destroy - Destroy NFC rename view
 * 
 * Cleanup function for rename view (currently empty).
 * 
 * @param[in] param View parameter (unused)
 * @retval None
 */
/*============================================================================*/
static void nfc_rename_gui_destroy(uint8_t param)
{
	;
}

/*============================================================================*/
/**
 * @brief nfc_rename_gui_update - Update NFC rename view display
 * 
 * Handles file renaming using virtual keyboard. This function is called
 * from the view system's update cycle, allowing m1_vkb_get_filename() to
 * work properly within the message loop.
 * 
 * @param[in] param View parameter (0 = start rename)
 * @retval None
 */
/*============================================================================*/
static void nfc_rename_gui_update(uint8_t param)
{
	nfc_run_ctx_t* c = nfc_ctx_get();
	if (!c || c->file.source_kind != LOAD_FILE) {
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		return;
	}

	if (c->file.path[0]=='\0') {
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		return;
	}

	char new_file[256];  // Increased buffer size to avoid truncation warning
	char old_file[128];
	char fname[50];
	char dname[50];
	uint8_t ret;
	const uint8_t *pBitmap;

	// Extract current filename without extension
	// fu_get_filename_without_ext takes full path and extracts filename without extension
	if (c->file.path[0] != '\0') {
		fu_get_filename_without_ext(c->file.path, dname, sizeof(dname));
	} else {
	    	sprintf((char*)dname, "nfc_%05u", (unsigned)(m1_rng_get() % 0xFFFFF));
	}

	// Get new filename from user
			ret = m1_vkb_get_filename("Enter filename:", (char*)dname, (char*)fname);
	if (!ret) {
		// User escaped
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		return;
	}

	// Build new file path
	strcpy(old_file, c->file.path);
	
	// Get directory path from old file
	char dir_path[128];
	fu_get_directory_path(old_file, dir_path, sizeof(dir_path));
	
	// Combine directory + new filename + extension
	// Check return value to ensure no truncation
	int snprintf_ret = snprintf(new_file, sizeof(new_file), "%s/%s%s", dir_path, fname, NFC_FILE_EXTENSION);
	if (snprintf_ret < 0 || snprintf_ret >= (int)sizeof(new_file)) {
		// Path truncated or error occurred
		pBitmap = micro_sd_card_error;
		m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		return;
	}

	// Check if new file already exists
	if (m1_fb_check_existence(new_file)) {
		// Show error - file exists
		pBitmap = micro_sd_card_error;
		m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
		uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
		m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		return;
	}

	// Rename file
	pBitmap = micro_sd_card_error;
	FRESULT res = f_rename(old_file, new_file);
	if (res==FR_OK) {
		pBitmap = nfc_saved_63_63;
		// Update context with new path
		strncpy(c->file.path, new_file, sizeof(c->file.path) - 1);
		c->file.path[sizeof(c->file.path) - 1] = '\0';
	}

	m1_draw_icon(M1_DISP_DRAW_COLOR_TXT, 32, 0, 63, 63, pBitmap);
	uiScreen_timeout_start(UI_SCREEN_TIMEOUT, NULL);
	m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
}

/*============================================================================*/
/**
 * @brief nfc_rename_gui_message - Process messages for NFC rename view
 * 
 * Handles messages from the main queue, primarily keypad events.
 * 
 * @retval 0 Exit requested
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_rename_gui_message(void)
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
			ret_val = nfc_rename_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if ( q_item.q_evt_type==Q_EVENT_MENU_TIMEOUT )
		{
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_REFRESH);
		}
	} 

	return ret_val;
}

/*============================================================================*/
/**
 * @brief nfc_rename_gui_init - Initialize and register NFC rename view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC rename view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_rename_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_RENAME, nfc_rename_gui_create, nfc_rename_gui_update, nfc_rename_gui_destroy, nfc_rename_gui_message);
}

/*============================================================================*/
/**
 * @brief nfc_saved_browse_kp_handler - Handle keypad input for NFC saved browse view
 * 
 * Processes button events in the NFC saved browse view:
 * - BACK: Exit to IDLE
 * 
 * @retval 0 Exit
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_saved_browse_kp_handler(void)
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

	return 1;
}

/*============================================================================*/
/**
 * @brief nfc_saved_browse_gui_create - Create and initialize NFC saved browse view
 * 
 * Initializes the saved browse view and triggers an update.
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_saved_browse_gui_create(uint8_t param)
{
	m1_uiView_display_update(0);
}

/*============================================================================*/
/**
 * @brief nfc_saved_browse_gui_destroy - Destroy NFC saved browse view
 * 
 * Cleanup function for the saved browse view.
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_saved_browse_gui_destroy(uint8_t param)
{

}

/*============================================================================*/
/**
 * @brief nfc_saved_browse_gui_update - Update NFC saved browse view
 * 
 * Handles file browsing and loading. When a file is selected:
 * - Validates file extension (.nfc)
 * - Loads file using nfc_storage_load_file()
 * - On success: switches to submenu view
 * - On failure: shows error message and returns to browse
 * 
 * @param[in] param View parameter
 * @retval None
 */
/*============================================================================*/
static void nfc_saved_browse_gui_update(uint8_t param)
{
	f_info = storage_browse("0:/NFC");
	if ( f_info->file_is_selected )
	{
		if(nfc_profile_load(f_info, NFC_FILE_EXTENSION_TMP))
		{
			m1_uiView_display_switch(VIEW_MODE_NFC_READ_MORE, X_MENU_UPDATE_RESET);
		}
		else
		{
			m1_message_box(&m1_u8g2, res_string(IDS_UNSUPPORTED_FILE_), " ", NULL, res_string(IDS_BACK));
			m1_uiView_display_switch(VIEW_MODE_NFC_SAVED_BROWSE, 0);
		}
	} // if ( f_info->file_is_selected )
	else	// user escaped?
	{
	    m1_app_send_q_message(main_q_hdl, Q_EVENT_MENU_EXIT);
	}
}

/*============================================================================*/
/**
 * @brief nfc_saved_browse_gui_message - Handle messages for NFC saved browse view
 * 
 * Processes messages from the main queue:
 * - Q_EVENT_KEYPAD: Handles button events
 * - Q_EVENT_MENU_EXIT: Exits to IDLE
 * 
 * @retval 0 Exit
 * @retval 1 Continue processing
 */
/*============================================================================*/
static int nfc_saved_browse_gui_message(void)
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
			ret_val = nfc_saved_browse_kp_handler();
		} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
		else if(q_item.q_evt_type==Q_EVENT_MENU_EXIT)
		{
			m1_uiView_display_switch(VIEW_MODE_IDLE, 0);
			xQueueReset(main_q_hdl); // Reset main q before return
			ret_val = 0;
		}
	} // if (ret==pdTRUE)

	return ret_val;
}

/*============================================================================*/
/**
 * @brief nfc_saved_browse_gui_init - Initialize and register NFC saved browse view functions
 * 
 * Registers the view functions (create, update, destroy, message) for
 * the NFC saved browse view mode.
 * 
 * @retval None
 */
/*============================================================================*/
void nfc_saved_browse_gui_init(void)
{
   m1_uiView_functions_register(VIEW_MODE_NFC_SAVED_BROWSE, nfc_saved_browse_gui_create, nfc_saved_browse_gui_update, nfc_saved_browse_gui_destroy, nfc_saved_browse_gui_message);
}


/*============================================================================*/
/*          N E W   M E N U   F U N C T I O N S                              */
/*============================================================================*/

static void nfc_iclass_keys_draw(const char *title, const char *line1,
                                 const char *line2, const char *line3)
{
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, title);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 28, line1);
	u8g2_DrawStr(&m1_u8g2, 4, 40, line2);
	u8g2_DrawStr(&m1_u8g2, 4, 52, line3);
	m1_u8g2_nextpage();
}

static bool nfc_iclass_save_data(const void *data, uint16_t data_len,
                                 const char *stem, const char *extension,
                                 char *path, size_t path_size)
{
	if (!m1_fb_check_existence("0:/NFC") && m1_fb_make_dir("0:/NFC") != 0)
		return false;

	for (uint8_t attempt = 0; attempt < 4; attempt++) {
		int written = snprintf(path, path_size, "0:/NFC/%s_%08lX.%s", stem,
		                       (unsigned long)m1_rng_get(), extension);
		if (written < 0 || (size_t)written >= path_size) return false;
		if (m1_fb_check_existence(path)) continue;

		FIL file;
		if (m1_fb_open_new_file(&file, path) != 0) return false;
		bool ok = m1_fb_write_to_file(&file, (const char *)data, data_len) == data_len;
		if (m1_fb_close_file(&file) != 0) ok = false;
		if (!ok) {
			m1_fb_delete_file(path);
			return false;
		}
		return true;
	}
	return false;
}

static void nfc_iclass_recover_capture(const PicopassLoclassCapture *capture);

void nfc_iclass_extract_keys(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	bool cancelled = false;
	bool standard_key = false;

	const PicopassLoclassCapture *existing = picopass_loclass_listener_capture();
	if (picopass_loclass_capture_complete(existing)) {
		uint8_t choice = m1_message_box_choice(&m1_u8g2, "iClass Keys",
		                                      "Previous capture found",
		                                      "18 MACs available", "New capture\nRecover");
		if (choice == 2) {
			nfc_iclass_recover_capture(existing);
			return;
		}
		if (choice == 0) return;
	}

	if (!m1_fb_check_existence("0:/NFC") && m1_fb_make_dir("0:/NFC") != 0) {
		m1_message_box(&m1_u8g2, "iClass Keys", "Cannot open /NFC",
		               "Check SD card", "BACK to return");
		return;
	}

	(void)NFC_SetRole(NFC_ROLE_PICOPASS_LOCLASS);
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
	vTaskDelay(50);

	uint8_t last_count = 0xFF;
	while (1) {
		uint8_t count = picopass_loclass_listener_count();
		if (count != last_count) {
			last_count = count;
			char line[32];
			snprintf(line, sizeof(line), "MACs: %u/%u", (unsigned)count,
			         (unsigned)PICOPASS_LOCLASS_MAX_RECORDS);
			nfc_iclass_keys_draw("Extract iClass", "Hold to reader", line,
			                     "BACK to cancel");
		}
		if (picopass_loclass_listener_standard_key()) {
			standard_key = true;
			break;
		}
		if (count >= PICOPASS_LOCLASS_MAX_RECORDS) break;

		if (xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(200)) != pdTRUE) continue;
		if (q_item.q_evt_type == Q_EVENT_KEYPAD &&
		    xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE &&
		    bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
			cancelled = true;
			break;
		}
	}

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
	vTaskDelay(50);

	if (standard_key) {
		m1_message_box(&m1_u8g2, "iClass Keys", "Standard key found",
		               "Use normal NFC Read", "BACK to return");
		return;
	}
	if (cancelled) return;

	nfc_iclass_recover_capture(picopass_loclass_listener_capture());
}

static void nfc_iclass_recover_capture(const PicopassLoclassCapture *capture)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	bool cancelled = false;
	if (!picopass_loclass_capture_complete(capture)) {
		m1_message_box(&m1_u8g2, "iClass Keys", "Incomplete capture",
		               "Capture again", "BACK to return");
		return;
	}
	char capture_path[64];
	bool capture_saved = false;
	while (!capture_saved) {
		capture_saved = nfc_iclass_save_data(capture->records,
		                                    capture->count * sizeof(PicopassLoclassRecord),
		                                    "iclass_capture", "bin", capture_path,
		                                    sizeof(capture_path));
		if (!capture_saved) {
			uint8_t choice = m1_message_box_choice(&m1_u8g2, "Capture save failed",
			                                      "Records kept in RAM",
			                                      "Check SD then retry", "Cancel\nRetry");
			if (choice != 2) return;
		}
	}

	uint8_t recovered_key[8];
	bool recovered = false;
	PicopassLoclassRecord series[PICOPASS_LOCLASS_CSN_COUNT];
	for (uint8_t phase = 0; phase < PICOPASS_LOCLASS_PER_CSN && !cancelled && !recovered;
	     phase++) {
		if (!picopass_loclass_capture_series(capture, phase, series)) break;
		PicopassLoclassSolver solver;
		if (!picopass_loclass_solver_init(&solver, series,
		                                 PICOPASS_LOCLASS_CSN_COUNT)) break;

		uint8_t last_record = 0xFF;
		uint8_t last_percent = 0xFF;
		while (!cancelled && solver.result == PICOPASS_LOCLASS_RUNNING) {
			uint8_t percent = solver.candidate_end ?
				(uint8_t)((solver.candidate * 100U) / solver.candidate_end) : 0;
			if (solver.record_index != last_record || percent != last_percent) {
				last_record = solver.record_index;
				last_percent = percent;
				char progress[32];
				char bytes[32];
				snprintf(progress, sizeof(progress), "K%u R%u/9 %u%%",
				         (unsigned)(phase + 1), (unsigned)(solver.record_index + 1),
				         (unsigned)percent);
				snprintf(bytes, sizeof(bytes), "Prefix %u/16",
				         (unsigned)picopass_loclass_recovered_first16(&solver));
				nfc_iclass_keys_draw("Recovering key", progress, bytes, "BACK to cancel");
			}

			if (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE &&
			    q_item.q_evt_type == Q_EVENT_KEYPAD &&
			    xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE &&
			    bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
				cancelled = true;
				break;
			}
			picopass_loclass_solver_step(&solver, 32);
			m1_wdt_reset();
			vTaskDelay(1);
		}
		if (!cancelled && solver.result == PICOPASS_LOCLASS_COMPLETE) {
			recovered = picopass_loclass_solver_finish(&solver, recovered_key);
		}
	}

	if (cancelled) {
		m1_message_box(&m1_u8g2, "iClass Keys", "Recovery cancelled",
		               "Capture saved", "Reopen to Recover");
		return;
	}
	if (!recovered) {
		m1_message_box(&m1_u8g2, "iClass Keys", "Recovery failed",
		               "Capture saved", "Reopen to Recover");
		return;
	}
	picopass_poller_set_recovered_elite_key(recovered_key);

	char key_text[32];
	snprintf(key_text, sizeof(key_text),
	         "%02X%02X%02X%02X%02X%02X%02X%02X\n",
	         recovered_key[0], recovered_key[1], recovered_key[2], recovered_key[3],
	         recovered_key[4], recovered_key[5], recovered_key[6], recovered_key[7]);
	char key_path[64];
	bool key_saved = nfc_iclass_save_data(key_text, strlen(key_text),
	                                      "iclass_key", "txt", key_path,
	                                      sizeof(key_path));
	memset(recovered_key, 0, sizeof(recovered_key));
	m1_message_box(&m1_u8g2, "iClass Keys", "Key recovered",
	               key_saved ? "Capture + key saved" : "Key active this session",
	               "Use Read to tap card");
}

/*============================================================================*/
/**
 * @brief  Detect Reader (Extract MF Keys) — mfkey32 nonce extraction
 *         Emulates a Mifare Classic card and captures authentication nonces
 *         from a reader, enabling offline key recovery.
 */
/*============================================================================*/
/* Progress/cancel tick for the mfkey32v2 solver. Called ~every 32768 inner
 * iterations. Yields so the watchdog task keeps feeding the IWDG and the rest
 * of the system stays alive, redraws the progress screen when the MSB chunk
 * advances, and returns false (abort) if BACK is pressed. */
static uint8_t s_mfkey_last_round = 0xFF;

static bool nfc_mfkey_progress_tick(int msb_round, void *ctx)
{
	(void)ctx;
	vTaskDelay(1); /* let watchdog task + other tasks run during the long solve */
	m1_wdt_reset(); /* feed IWDG directly in case WDT task hasn't run yet */

	S_M1_Buttons_Status bs;
	if (xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE) {
		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			return false;
	}

	if ((uint8_t)msb_round != s_mfkey_last_round) {
		s_mfkey_last_round = (uint8_t)msb_round;
		char line[24];
		snprintf(line, sizeof(line), "Cracking %d/16", msb_round + 1);
		m1_u8g2_firstpage();
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
		u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
		u8g2_DrawStr(&m1_u8g2, 4, 14, "Detect Reader");
		u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
		u8g2_DrawStr(&m1_u8g2, 4, 30, "Recovering key...");
		u8g2_DrawStr(&m1_u8g2, 4, 42, line);
		u8g2_DrawStr(&m1_u8g2, 4, 54, "BACK to cancel");
		m1_u8g2_nextpage();
	}
	return true;
}

void nfc_detect_reader(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	nfc_run_ctx_t *c = nfc_ctx_get();
	if (c && c->head.uid_len == 0) {
		nfc_ctx_begin_live();
		c->head.tech = M1NFC_TECH_A;
		c->head.family = M1NFC_FAM_CLASSIC;
		c->head.uid_len = 7;
		c->head.uid[0] = 0x04;
		for (uint8_t i = 1; i < c->head.uid_len; i++)
			c->head.uid[i] = (uint8_t)m1_rng_get();
		c->head.a.atqa[0] = 0x44;
		c->head.a.atqa[1] = 0x00;
		c->head.a.has_atqa = true;
		c->head.a.sak = 0x08;
		c->head.a.has_sak = true;
		c->head.a.ats_len = 0;
		nfc_ctx_refresh_ui();
	}
	if (!nfc_detect_reader_card_usable(c && c->head.uid_len > 0,
	                                   c && c->head.family == M1NFC_FAM_CLASSIC))
	{
		m1_message_box(&m1_u8g2,
			"Detect Reader",
			"Load MFC card first",
			"(Read or Saved)",
			"BACK to return");
		return;
	}

	/* Reset mfkey capture state */
	mfkey_capture_enabled = false;
	mfkey_sample_count = 0;
	memset(mfkey_samples, 0, sizeof(mfkey_samples));

	/* Sync emulator context and start MFC emulation */
	nfc_ctx_sync_emu();
	mfkey_capture_enabled = true;

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	(void)NFC_SetRole(NFC_ROLE_LISTENER);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
	vTaskDelay(50);

	/* Show emulating screen with nonce count */
	bool show = true;
	uint8_t last_count = 0;

	while (1)
	{
		if (show)
		{
			show = false;
			char line1[32], line2[32];
			snprintf(line1, sizeof(line1), "Nonces: %u/%u",
			         (unsigned)mfkey_sample_count, MFKEY_MAX_SAMPLES);
			snprintf(line2, sizeof(line2), "UID: %s",
			         hex2Str(c->head.uid, c->head.uid_len));

			m1_u8g2_firstpage();
			u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
			u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_emit_48x48);
			u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
			u8g2_DrawStr(&m1_u8g2, 50, 12, "Detect Reader");
			u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
			u8g2_DrawStr(&m1_u8g2, 50, 24, line2);
			u8g2_DrawStr(&m1_u8g2, 50, 36, line1);
			u8g2_DrawStr(&m1_u8g2, 50, 48, "Tag M1 on reader");
			m1_u8g2_nextpage();
		}

		/* Check for new nonces */
		if (mfkey_sample_count != last_count) {
			last_count = mfkey_sample_count;
			m1_buzzer_notification();
			show = true;
		}

		/* Auto-stop when full */
		if (mfkey_sample_count >= MFKEY_MAX_SAMPLES) {
			break;
		}

		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(200));
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				break;
		}
	}

	/* Stop emulation */
	mfkey_capture_enabled = false;
	ListenerRequestStop();
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
	vTaskDelay(50);

	/* Save nonces to SD card if any captured */
	uint8_t captured = mfkey_sample_count;
	char result_line[32];
	snprintf(result_line, sizeof(result_line), "%u nonces saved", (unsigned)captured);
	if (captured > 0)
	{
		FIL f;
		if (m1_fb_open_new_file(&f, "0:/NFC/mfkey_nonces.txt") == 0) {
			char line[128];
			snprintf(line, sizeof(line),
				"# MFKey32 nonces — use mfkey32 tool for key recovery\r\n"
				"# UID:NT:NR_ENC:AR_ENC:SECTOR:KEY_TYPE\r\n");
			m1_fb_write_to_file(&f, line, strlen(line));

			for (uint8_t i = 0; i < captured; i++) {
				snprintf(line, sizeof(line),
					"%08lX:%08lX:%08lX:%08lX:%u:%s\r\n",
					(unsigned long)mfkey_samples[i].uid,
					(unsigned long)mfkey_samples[i].nt,
					(unsigned long)mfkey_samples[i].nr,
					(unsigned long)mfkey_samples[i].ar,
					(unsigned)mfkey_samples[i].sector,
					(mfkey_samples[i].keyType == MFC_CMD_AUTH_A) ? "A" : "B");
				m1_fb_write_to_file(&f, line, strlen(line));
			}
			m1_fb_close_file(&f);
		}
	}

	/* On-device key recovery: needs two auth samples sharing (sector, keyType).
	 * mfkey32v2 tolerates differing tag nonces. The recovered key is verified
	 * against the second sample inside the solver, so a returned key is correct
	 * by construction. Falls back to the saved nonce file on no pair / cancel. */
	uint64_t rkey = 0;
	bool rfound = false;
	uint8_t rsec = 0, rkt = 0;
	int a, b, i0 = -1, i1 = -1;
	for (a = 0; a < (int)captured && i0 < 0; a++) {
		for (b = a + 1; b < (int)captured; b++) {
			if (mfkey_samples[a].sector == mfkey_samples[b].sector &&
			    mfkey_samples[a].keyType == mfkey_samples[b].keyType) {
				i0 = a; i1 = b;
				rsec = mfkey_samples[a].sector;
				rkt  = mfkey_samples[a].keyType;
				break;
			}
		}
	}

	if (i0 >= 0) {
		s_mfkey_last_round = 0xFF;
		rfound = mfkey32v2_recover(
			mfkey_samples[i0].uid,
			mfkey_samples[i0].nt, mfkey_samples[i0].nr, mfkey_samples[i0].ar,
			mfkey_samples[i1].nt, mfkey_samples[i1].nr, mfkey_samples[i1].ar,
			&rkey, nfc_mfkey_progress_tick, NULL);
	}

	if (rfound) {
		uint8_t kb[6];
		for (int k = 0; k < 6; k++) kb[k] = (uint8_t)(rkey >> ((5 - k) * 8));
		char keystr[16];
		snprintf(keystr, sizeof(keystr), "%02X%02X%02X%02X%02X%02X",
			kb[0], kb[1], kb[2], kb[3], kb[4], kb[5]);

		/* Write keys_<UID>.txt (human-readable sector/key label) */
		char path[40];
		snprintf(path, sizeof(path), "0:/NFC/keys_%08lX.txt",
			(unsigned long)mfkey_samples[i0].uid);
		FIL kf;
		if (m1_fb_open_new_file(&kf, path) == 0) {
			char kline[64];
			snprintf(kline, sizeof(kline), "Sector %u Key%c: %s\r\n",
				(unsigned)rsec, (rkt == MFC_CMD_AUTH_A) ? 'A' : 'B', keystr);
			m1_fb_write_to_file(&kf, kline, strlen(kline));
			m1_fb_close_file(&kf);
		}

		/* Write keys_<UID>.dic (bare 12-hex key, one per line) for Proxmark/fchk */
		char dicpath[40];
		snprintf(dicpath, sizeof(dicpath), "0:/NFC/keys_%08lX.dic",
			(unsigned long)mfkey_samples[i0].uid);
		FIL df;
		if (m1_fb_open_new_file(&df, dicpath) == 0) {
			char dline[16];
			snprintf(dline, sizeof(dline), "%s\n", keystr);
			m1_fb_write_to_file(&df, dline, strlen(dline));
			m1_fb_close_file(&df);
		}

		char l2[32];
		snprintf(l2, sizeof(l2), "S%u %c %s", (unsigned)rsec,
			(rkt == MFC_CMD_AUTH_A) ? 'A' : 'B', keystr);
		m1_message_box(&m1_u8g2, "Key Recovered!", l2, "saved to SD", "BACK to return");
	}
	else if (captured > 0) {
		m1_message_box(&m1_u8g2,
			"Detect Reader",
			(i0 >= 0) ? "Recovery not completed" : result_line,
			"/NFC/mfkey_nonces.txt",
			"BACK to return");
	}
	else
	{
		m1_message_box(&m1_u8g2,
			"Detect Reader",
			"No nonces captured",
			" ",
			"BACK to return");
	}
}


/*============================================================================*/
/**
 * @brief  Extra Actions submenu — Flipper-style advanced NFC operations
 *
 *         - Read Mifare Classic (with known keys)
 *         - Read MF Ultralight/C (with keys)
 *         - Unlock NTAG/Ultralight (password)
 *         - Unlock SLIX-L (privacy mode)
 *         - Read DESFire with the default key or a custom session key
 *         - Authenticate Xiaomi tags with UID-derived SHA-1 passwords
 */
/*============================================================================*/

/*============================================================================*/
/* Feature 1: Read MF Classic (with known keys)                               */
/*============================================================================*/
static bool nfc_extra_wait_read(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
	vTaskDelay(50);
	for (;;) {
		if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE) continue;
		if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE) {
			m1_buzzer_notification();
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			return true;
		}
		if (q_item.q_evt_type == Q_EVENT_KEYPAD &&
		    xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE &&
		    bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
			m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
			return false;
		}
	}
}

static void nfc_extra_draw_prompt(const char *title)
{
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 50, 15, title);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
}

static void nfc_extra_draw_result(const char *title, const char *line1,
                                  const char *line2, const char *action)
{
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 2, 12, title);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 24, line1);
	u8g2_DrawStr(&m1_u8g2, 2, 34, line2);
	m1_button_bar_draw(NULL, NULL, ok_circle_8x8, action, NULL, NULL);
	m1_u8g2_nextpage();
}

static void nfc_extra_read_mfc(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	/* Show "Place card" screen */
	nfc_extra_draw_prompt("Read Classic");
	u8g2_DrawStr(&m1_u8g2, 50, 26, "Using key dict");
	u8g2_DrawStr(&m1_u8g2, 50, 36, "Hold MF Classic");
	u8g2_DrawStr(&m1_u8g2, 50, 46, "card on M1");
	m1_u8g2_nextpage();

	if (!nfc_extra_wait_read()) return;

	/* Show result */
	nfc_run_ctx_t *c = nfc_ctx_get();
	if (!c || c->head.uid_len == 0)
	{
		m1_message_box(&m1_u8g2, "Read MF Classic", "No card detected", " ", "BACK to return");
		return;
	}

	/* Check if it was actually MFC */
	if (c->head.family != M1NFC_FAM_CLASSIC)
	{
		m1_message_box(&m1_u8g2, "Read MF Classic", "Card is not MFC", c->ui.title_text, "BACK to return");
		return;
	}

	/* Show read result with Save/Emulate options */
	#define MFC_READ_RESULT_OPTIONS 3
	static const char *mfc_result_opts[] = { "Save", "Emulate", "Info" };

	{
		char line1[32], line2[32];
		snprintf(line1, sizeof(line1), "UID: %s", hex2Str(c->head.uid, c->head.uid_len));
		uint16_t read_blocks = 0;
		if (c->dump.has_dump && c->dump.valid_bits) {
			for (uint32_t i = 0; i < c->dump.unit_count; i++) {
				if (c->dump.valid_bits[i >> 3] & (1u << (i & 7)))
					read_blocks++;
			}
		}
		snprintf(line2, sizeof(line2), "Blocks: %u/%u",
		         (unsigned)read_blocks, (unsigned)c->dump.unit_count);

		nfc_extra_draw_result("MF Classic Read", line1, line2, "Options");
	}

	/* Wait for OK (submenu) or BACK */
	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
		ret = xQueueReceive(button_events_q_hdl, &bs, 0);
		if (ret != pdTRUE) continue;

		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
			return;
		}
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK) {
			/* Show Save/Emulate/Info submenu */
			m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
			m1_gui_submenu_update(mfc_result_opts, MFC_READ_RESULT_OPTIONS, 0, X_MENU_UPDATE_RESET);

			bool in_sub = true;
			while (in_sub)
			{
				ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
				if (ret != pdTRUE) continue;
				if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
				ret = xQueueReceive(button_events_q_hdl, &bs, 0);
				if (ret != pdTRUE) continue;

				if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
					in_sub = false;
				}
				else if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK) {
					uint8_t sel = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
					switch (sel) {
					case 0: /* Save */
						nfc_read_more_options_save();
						in_sub = false;
						break;
					case 1: /* Emulate */
						nfc_ctx_sync_emu();
						m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
						m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_EMULATE);
						vTaskDelay(50);
						{
							m1_u8g2_firstpage();
							u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
							u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_emit_48x48);
							u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
							u8g2_DrawStr(&m1_u8g2, 50, 15, "Emulate MFC");
							u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
							u8g2_DrawStr(&m1_u8g2, 50, 26, "UID:");
							u8g2_DrawStr(&m1_u8g2, 50, 36, hex2Str(c->head.uid, c->head.uid_len));
							u8g2_DrawStr(&m1_u8g2, 50, 46, "BACK to stop");
							m1_u8g2_nextpage();
						}
						while (1) {
							ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
							if (ret != pdTRUE) continue;
							if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
							ret = xQueueReceive(button_events_q_hdl, &bs, 0);
							if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
								break;
						}
						ListenerRequestStop();
						m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
						m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_EMULATE_STOP);
						vTaskDelay(50);
						in_sub = false;
						break;
					case 2: /* Info */
						m1_nfc_info_more_draw();
						in_sub = false;
						break;
					}
				}
				else if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
					m1_gui_submenu_update(mfc_result_opts, MFC_READ_RESULT_OPTIONS, 0, X_MENU_UPDATE_MOVE_UP);
				else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
					m1_gui_submenu_update(mfc_result_opts, MFC_READ_RESULT_OPTIONS, 0, X_MENU_UPDATE_MOVE_DOWN);
			}
			return;
		}
	}
}


/*============================================================================*/
/* Read a selected NFC family with optional credentials                      */
/*============================================================================*/
#define NFC_EXTRA_READ_3A   0xFAU
#define NFC_EXTRA_READ_3B   0xFBU
#define NFC_EXTRA_READ_4A   0xFCU
#define NFC_EXTRA_READ_4B   0xFDU
#define NFC_EXTRA_READ_NFCV 0xFEU
#define NFC_EXTRA_READ_PLUS 0xFFU

static void nfc_extra_read_ul_common(const uint8_t *ulc_key, uint8_t key_size,
                                     uint8_t expected_family)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	char pwd_buf[12];
	uint8_t pwd_bytes[4] = {0};
	bool desfire = expected_family == M1NFC_FAM_DESFIRE;
	bool plus_read = expected_family == NFC_EXTRA_READ_PLUS;
	bool base_read = expected_family >= NFC_EXTRA_READ_3A &&
	                 expected_family <= NFC_EXTRA_READ_4B;
	bool nfcv_read = expected_family == NFC_EXTRA_READ_NFCV;
	bool slix_read = expected_family == M1NFC_FAM_15693;
	bool xiaomi = nfc_ctx_auth_pending(NFC_AUTH_KEY_XIAOMI);

	if (ulc_key) {
		if (desfire) nfc_ctx_set_auth_key_sized(ulc_key, key_size, NFC_AUTH_KEY_DESFIRE);
		else nfc_ctx_set_auth_key(ulc_key, NFC_AUTH_KEY_ULC);
	} else if (expected_family == M1NFC_FAM_ULTRALIGHT && !xiaomi) {
		/* Prompt for optional password */
		strcpy(pwd_buf, "00 00 00 00");
		uint8_t len = m1_vkbs_get_data("Password (4 bytes)", pwd_buf);
		if (len == 0) return; /* User cancelled */

		nfc_ndef_key_t parsed;
		if (nfc_ndef_key_parse(pwd_buf, &parsed) && parsed.type == NFC_NDEF_KEY_NTAG_PWD) {
			memcpy(pwd_bytes, parsed.data.pwd, sizeof(pwd_bytes));
			if (pwd_bytes[0] | pwd_bytes[1] | pwd_bytes[2] | pwd_bytes[3])
				nfc_ctx_set_manual_pwd(pwd_bytes);
		}
	}

	/* Show "Place card" screen */
	const char *read_title = plus_read ? "Read Plus" :
	                         expected_family == NFC_EXTRA_READ_3A ? "Read ISO14-3A" :
	                         expected_family == NFC_EXTRA_READ_3B ? "Read ISO14-3B" :
	                         expected_family == NFC_EXTRA_READ_4A ? "Read ISO14-4A" :
	                         expected_family == NFC_EXTRA_READ_4B ? "Read ISO14-4B" :
	                         nfcv_read ? "Read NFC-V" :
	                         slix_read ? "Read SLIX" :
	                         expected_family == M1NFC_FAM_ST25TB ? "Read ST25TB" :
	                         expected_family == M1NFC_FAM_FELICA ? "Read FeliCa" :
	                         expected_family == M1NFC_FAM_NTAG4XX ? "Read NTAG4xx" :
	                         expected_family == M1NFC_FAM_EMV ? "Read EMV" :
	                         expected_family == M1NFC_FAM_T4T ? "Read Type 4" :
	                         desfire ? "Read DESFire" : (ulc_key ? "Read UL-C" : "Read UL/NTAG");
	nfc_extra_draw_prompt(read_title);
	if (ulc_key && settings_show_key_blocks()) {
		u8g2_DrawStr(&m1_u8g2, 50, 26, "DES/3DES:");
		for (uint8_t row = 0; row < key_size / 8U; row++) {
			char key_row[17];
			nfc_desfire_format_hex(key_row, sizeof(key_row), ulc_key + row * 8U, 8U, 16U);
			u8g2_DrawStr(&m1_u8g2, 2, key_size == 24U ? 38 + row * 10U : 48 + row * 10U,
			             key_row);
		}
	} else if (ulc_key) {
		u8g2_DrawStr(&m1_u8g2, 50, 26, "Key set");
	} else if (desfire) {
		u8g2_DrawStr(&m1_u8g2, 50, 26, "Default key 0");
	} else if (xiaomi) {
		u8g2_DrawStr(&m1_u8g2, 50, 26, "Xiaomi auth");
	} else if (expected_family == M1NFC_FAM_ULTRALIGHT) {
		char pwd_disp[20];
		snprintf(pwd_disp, sizeof(pwd_disp), "PWD: %02X %02X %02X %02X",
		         pwd_bytes[0], pwd_bytes[1], pwd_bytes[2], pwd_bytes[3]);
		u8g2_DrawStr(&m1_u8g2, 50, 26, pwd_disp);
	}
	u8g2_DrawStr(&m1_u8g2, 50, 36, "Hold card on M1");
	m1_u8g2_nextpage();

	if (!nfc_extra_wait_read()) {
		nfc_ctx_clear_manual_pwd();
		nfc_ctx_clear_auth_key();
		return;
	}

	/* Show result */
	if (desfire || xiaomi) nfc_ctx_clear_auth_key();
	nfc_run_ctx_t *c = nfc_ctx_get();
	if (!c || c->head.uid_len == 0)
	{
		m1_message_box(&m1_u8g2, read_title, "No card detected", " ", "BACK to return");
		return;
	}
	nfc_mfc_plus_info_t plus;
	bool valid_family;
	if (plus_read) {
		valid_family = nfc_mfc_plus_identify_card(c->head.a.sak, c->head.a.atqa[0],
		    c->head.a.ats, c->head.a.ats_len, c->desfire.version,
		    c->desfire.version_valid ? NFC_DESFIRE_VERSION_SIZE : 0U, &plus);
	} else if (base_read) {
		switch (expected_family) {
		case NFC_EXTRA_READ_3A:
			valid_family = c->head.tech == M1NFC_TECH_A;
			break;
		case NFC_EXTRA_READ_3B:
			valid_family = c->head.tech == M1NFC_TECH_B &&
			               c->head.family != M1NFC_FAM_ST25TB;
			break;
		case NFC_EXTRA_READ_4A:
			valid_family = c->head.tech == M1NFC_TECH_A && c->head.a.ats_len > 0U;
			break;
		case NFC_EXTRA_READ_4B:
			valid_family = c->head.tech == M1NFC_TECH_B && c->head.b.is_iso_dep;
			break;
		default:
			valid_family = false;
			break;
		}
	} else {
		valid_family = nfcv_read ? c->head.tech == M1NFC_TECH_V :
		               c->head.family == expected_family;
	}
	if (!valid_family ||
	    (slix_read &&
	     !nfc_slix_type_name(c->head.uid, c->head.uid_len)))
	{
		m1_message_box(&m1_u8g2, read_title,
		               "Wrong card type", c->ui.title_text, "BACK to return");
		return;
	}

	{
		char line1[32], line2[32];
		snprintf(line1, sizeof(line1), "UID: %s", hex2Str(c->head.uid, c->head.uid_len));
		uint16_t count = base_read ? 0U :
		                 (plus_read || nfcv_read || expected_family == M1NFC_FAM_FELICA ||
		                  expected_family == M1NFC_FAM_ST25TB ||
		                  slix_read) ? (uint16_t)c->dump.unit_count :
		                 expected_family == M1NFC_FAM_NTAG4XX ? 0U :
		                 desfire ? c->desfire.app_count :
		                 expected_family == M1NFC_FAM_EMV ? c->emv.transaction_count :
		                 expected_family == M1NFC_FAM_T4T ? c->t2t.ndef_len :
		                 nfc_ctx_get_t2t_page_count();
		snprintf(line2, sizeof(line2), base_read ? "Base read OK" :
		         (plus_read || nfcv_read || expected_family == M1NFC_FAM_FELICA ||
		                                expected_family == M1NFC_FAM_ST25TB ||
		                                slix_read) ? "Blocks: %u" :
		         expected_family == M1NFC_FAM_NTAG4XX ? "Version: OK" :
		         desfire ? "Apps: %u" :
		         expected_family == M1NFC_FAM_EMV ? "Logs: %u" :
		         expected_family == M1NFC_FAM_T4T ? "NDEF: %u B" : "Pages: %u", (unsigned)count);

		nfc_extra_draw_result(c->ui.title_text, line1, line2, "Save");
	}

	/* Wait for BACK */
	while (1) {
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
		ret = xQueueReceive(button_events_q_hdl, &bs, 0);
		if (ret != pdTRUE) continue;
		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) break;
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK) {
			nfc_read_more_options_save();
			break;
		}
	}
}

static void nfc_extra_read_ul(void)
{
	nfc_extra_read_ul_common(NULL, 16U, M1NFC_FAM_ULTRALIGHT);
}

static void nfc_tool_auth_xiaomi(void)
{
	nfc_ctx_set_auth_owner(NFC_AUTH_KEY_XIAOMI);
	nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_ULTRALIGHT);
}

static void nfc_tool_unlock_ulc(void)
{
	uint8_t key[16];
	if (nfc_ulc_prompt_key(key))
		nfc_extra_read_ul_common(key, 16U, M1NFC_FAM_ULTRALIGHT);
	memset(key, 0, sizeof(key));
}

static void nfc_tool_unlock_desfire(void)
{
	uint8_t key[24];
	uint8_t key_size = 0;
	char key_buf[72] = "425245414B4D454946594F5543414E21";
	if (m1_vkbs_get_data("DES/3DES Key", key_buf) != 0U) {
		if (nfc_ulc_parse_key_sized(key_buf, key, sizeof(key), &key_size)) {
			nfc_extra_read_ul_common(key, key_size, M1NFC_FAM_DESFIRE);
		} else {
			m1_message_box(&m1_u8g2, "Invalid key", "Enter 16 or 24 hex bytes", NULL,
			               "BACK to return");
		}
	}
	memset(key_buf, 0, sizeof(key_buf));
	memset(key, 0, sizeof(key));
}

#define NFC_ULC_USER_DICT_PATH   "NFC/system/mf_ultralight_c_dict_user.nfc"
#define NFC_ULC_USER_DICT_TEMP   "NFC/system/mf_ultralight_c_dict_user.tmp"
#define NFC_ULC_USER_DICT_BACKUP "NFC/system/mf_ultralight_c_dict_user.bak"
#define NFC_ULC_USER_KEY_LIMIT   512U
#define NFC_MFC_USER_DICT_PATH   "NFC/system/mf_classic_dict_user.nfc"
#define NFC_MFC_USER_DICT_TEMP   "NFC/system/mf_classic_dict_user.tmp"
#define NFC_MFC_USER_DICT_BACKUP "NFC/system/mf_classic_dict_user.bak"
#define NFC_MFC_USER_KEY_LIMIT   512U

typedef struct {
	nfcfio_t io;
	char line[64];
	bool is_open;
} nfc_ulc_dict_iter_t;

static bool nfc_ulc_dict_open(nfc_ulc_dict_iter_t *iter, const char *path)
{
	memset(iter, 0, sizeof(*iter));
	iter->is_open = nfcfio_open_read(&iter->io, path) != 0;
	return iter->is_open;
}

static bool nfc_ulc_dict_next(nfc_ulc_dict_iter_t *iter, uint8_t key[16])
{
	if (!iter->is_open) return false;
	while (nfcfio_getline(&iter->io, iter->line, sizeof(iter->line)) >= 0) {
		if (nfc_ulc_parse_key_line(iter->line, key)) return true;
	}
	return false;
}

static void nfc_ulc_dict_close(nfc_ulc_dict_iter_t *iter)
{
	if (iter->is_open) nfcfio_close(&iter->io);
	iter->is_open = false;
}

static bool nfc_ulc_user_dict_ensure_dirs(void)
{
	if (!m1_fb_check_existence("0:/NFC") && m1_fb_make_dir("0:/NFC") != 0) return false;
	if (!m1_fb_check_existence("0:/NFC/system") && m1_fb_make_dir("0:/NFC/system") != 0)
		return false;
	return true;
}

static void nfc_ulc_user_key_add(void)
{
	uint8_t key[16];
	if (!nfc_ulc_prompt_key(key)) return;
	if (!nfc_ulc_user_dict_ensure_dirs()) {
		m1_message_box(&m1_u8g2, "ULC Keys", "Cannot create NFC/system", NULL, "BACK to return");
		return;
	}

	nfc_ulc_dict_iter_t iter;
	uint8_t existing[16];
	if (nfc_ulc_dict_open(&iter, NFC_ULC_USER_DICT_PATH)) {
		while (nfc_ulc_dict_next(&iter, existing)) {
			if (memcmp(existing, key, sizeof(key)) == 0) {
				nfc_ulc_dict_close(&iter);
				nfc_ctx_set_auth_key(key, NFC_AUTH_KEY_ULC);
				m1_message_box(&m1_u8g2, "ULC Keys", "Key already saved", "Selected for this session", "BACK to return");
				return;
			}
		}
		nfc_ulc_dict_close(&iter);
	}

	FIL file;
	char text[33];
	nfc_ulc_format_key_line(key, text);
	char line[35];
	memcpy(line, text, 32);
	line[32] = '\r';
	line[33] = '\n';
	line[34] = '\0';
	UINT written = 0;
	bool opened = f_open(&file, NFC_ULC_USER_DICT_PATH, FA_OPEN_APPEND | FA_WRITE) == FR_OK;
	bool ok = opened && f_write(&file, line, 34, &written) == FR_OK && written == 34;
	if (opened && f_close(&file) != FR_OK) ok = false;
	if (ok) {
		nfc_ctx_set_auth_key(key, NFC_AUTH_KEY_ULC);
		m1_message_box(&m1_u8g2, "ULC Keys", "Key saved", "Selected for this session", "BACK to return");
	} else {
		m1_message_box(&m1_u8g2, "ULC Keys", "Could not save key", "Check SD card", "BACK to return");
	}
	memset(key, 0, sizeof(key));
}

static uint8_t *nfc_ulc_user_keys_load(uint16_t *count)
{
	*count = 0;
	nfc_ulc_dict_iter_t iter;
	if (!nfc_ulc_dict_open(&iter, NFC_ULC_USER_DICT_PATH)) return NULL;
	uint8_t key[16];
	uint16_t total = 0;
	while (nfc_ulc_dict_next(&iter, key)) {
		if (total >= NFC_ULC_USER_KEY_LIMIT) {
			nfc_ulc_dict_close(&iter);
			return NULL;
		}
		total++;
	}
	nfc_ulc_dict_close(&iter);
	if (total == 0) return NULL;

	/* At most 8,192 heap bytes for the bounded 512-key picker. */
	uint8_t *keys = malloc((size_t)total * NFC_ULC_AUTH_KEY_SIZE);
	if (!keys) return NULL;
	if (!nfc_ulc_dict_open(&iter, NFC_ULC_USER_DICT_PATH)) {
		free(keys);
		return NULL;
	}
	uint16_t loaded = 0;
	while (loaded < total && nfc_ulc_dict_next(&iter, key)) {
		memcpy(keys + (size_t)loaded * NFC_ULC_AUTH_KEY_SIZE, key, NFC_ULC_AUTH_KEY_SIZE);
		loaded++;
	}
	nfc_ulc_dict_close(&iter);
	if (loaded != total) {
		memset(keys, 0, (size_t)total * NFC_ULC_AUTH_KEY_SIZE);
		free(keys);
		return NULL;
	}
	*count = total;
	return keys;
}

static void nfc_ulc_user_key_draw(bool deleting, uint16_t index, uint16_t count,
                                  const uint8_t key[16])
{
	char line[32];
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, deleting ? "Delete ULC Key" : "Select ULC Key");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	snprintf(line, sizeof(line), "Key %u of %u", (unsigned)(index + 1U), (unsigned)count);
	u8g2_DrawStr(&m1_u8g2, 4, 26, line);
	if (settings_show_key_blocks()) {
		char text[33];
		char first[17];
		nfc_ulc_format_key_line(key, text);
		memcpy(first, text, 16);
		first[16] = '\0';
		u8g2_DrawStr(&m1_u8g2, 4, 38, first);
		u8g2_DrawStr(&m1_u8g2, 4, 49, &text[16]);
	} else {
		u8g2_DrawStr(&m1_u8g2, 4, 40, "Key text hidden");
	}
	m1_draw_bottom_bar(&m1_u8g2, NULL, NULL, deleting ? "Delete" : "Select", arrowright_8x8);
	m1_u8g2_nextpage();
}

static bool nfc_ulc_user_key_pick(bool deleting, uint8_t selected[16])
{
	uint16_t count;
	uint8_t *keys = nfc_ulc_user_keys_load(&count);
	if (!keys) {
		m1_message_box(&m1_u8g2, "ULC Keys", "No user keys found", "Add a key first", "BACK to return");
		return false;
	}
	uint16_t index = 0;
	bool picked = false;
	nfc_ulc_user_key_draw(deleting, index, count, keys);
	for (;;) {
		S_M1_Main_Q_t q_item;
		S_M1_Buttons_Status bs;
		if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
		    q_item.q_evt_type != Q_EVENT_KEYPAD ||
		    xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
			continue;
		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) break;
		if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK) {
			index = (index + count - 1U) % count;
			nfc_ulc_user_key_draw(deleting, index, count, keys + (size_t)index * 16U);
		} else if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK) {
			index = (index + 1U) % count;
			nfc_ulc_user_key_draw(deleting, index, count, keys + (size_t)index * 16U);
		} else if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK ||
		           bs.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK) {
			if (deleting) {
				char line[24];
				snprintf(line, sizeof(line), "Key %u of %u", (unsigned)(index + 1U), (unsigned)count);
				if (m1_message_box_choice(&m1_u8g2, "Delete ULC key?", line, NULL,
				                          "Cancel\nDelete") != 2) {
					nfc_ulc_user_key_draw(deleting, index, count, keys + (size_t)index * 16U);
					continue;
				}
			}
			memcpy(selected, keys + (size_t)index * 16U, 16);
			picked = true;
			break;
		}
	}
	memset(keys, 0, (size_t)count * 16U);
	free(keys);
	return picked;
}

static bool nfc_ulc_user_key_delete(const uint8_t target[16])
{
	FIL input, output;
	bool input_open = f_open(&input, NFC_ULC_USER_DICT_PATH, FA_READ) == FR_OK;
	if (!input_open) return false;
	bool output_open = f_open(&output, NFC_ULC_USER_DICT_TEMP, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
	bool ok = output_open;
	char line[64];
	while (ok && f_gets(line, sizeof(line), &input)) {
		uint8_t key[16];
		if (nfc_ulc_parse_key_line(line, key) && memcmp(key, target, 16) == 0) continue;
		ok = f_puts(line, &output) >= 0;
	}
	if (f_close(&input) != FR_OK) ok = false;
	if (output_open && f_close(&output) != FR_OK) ok = false;
	if (!ok) {
		f_unlink(NFC_ULC_USER_DICT_TEMP);
		return false;
	}

	f_unlink(NFC_ULC_USER_DICT_BACKUP);
	ok = f_rename(NFC_ULC_USER_DICT_PATH, NFC_ULC_USER_DICT_BACKUP) == FR_OK;
	if (ok) ok = f_rename(NFC_ULC_USER_DICT_TEMP, NFC_ULC_USER_DICT_PATH) == FR_OK;
	if (!ok) {
		f_rename(NFC_ULC_USER_DICT_BACKUP, NFC_ULC_USER_DICT_PATH);
		f_unlink(NFC_ULC_USER_DICT_TEMP);
		return false;
	}
	f_unlink(NFC_ULC_USER_DICT_BACKUP);
	uint8_t active[16];
	if (nfc_ctx_get_auth_key(active, NFC_AUTH_KEY_ULC) && memcmp(active, target, 16) == 0)
		nfc_ctx_clear_auth_key();
	return true;
}

static void nfc_tool_ulc_keys(void)
{
	static const char *options[] = {"Add Key", "Select Key", "Delete Key"};
	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_RESET);
	for (;;) {
		S_M1_Main_Q_t q_item;
		S_M1_Buttons_Status bs;
		if (xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY) != pdTRUE ||
		    q_item.q_evt_type != Q_EVENT_KEYPAD ||
		    xQueueReceive(button_events_q_hdl, &bs, 0) != pdTRUE)
			continue;
		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) break;
		if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK) {
			m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_MOVE_UP);
			continue;
		}
		if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK) {
			m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_MOVE_DOWN);
			continue;
		}
		if (bs.event[BUTTON_OK_KP_ID] != BUTTON_EVENT_CLICK) continue;
		uint8_t selected = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
		if (selected == 0) {
			nfc_ulc_user_key_add();
		} else {
			uint8_t key[16];
			if (nfc_ulc_user_key_pick(selected == 2, key)) {
				if (selected == 1) {
					nfc_ctx_set_auth_key(key, NFC_AUTH_KEY_ULC);
					m1_message_box(&m1_u8g2, "ULC Keys", "Key selected", "Use Unlock ULC or Read", "BACK to return");
				} else if (nfc_ulc_user_key_delete(key)) {
					m1_message_box(&m1_u8g2, "ULC Keys", "Key deleted", NULL, "BACK to return");
				} else {
					m1_message_box(&m1_u8g2, "ULC Keys", "Delete failed", "Check SD card", "BACK to return");
				}
			}
			memset(key, 0, sizeof(key));
		}
		m1_gui_submenu_update(options, 3, 0, X_MENU_UPDATE_REFRESH);
	}
}

typedef enum {
	ULC_DICT_ATTEMPT_FAILED = 0,
	ULC_DICT_ATTEMPT_SUCCESS,
	ULC_DICT_ATTEMPT_CANCELLED,
	ULC_DICT_ATTEMPT_NOT_ULC,
	ULC_DICT_ATTEMPT_TIMEOUT,
} nfc_ulc_dict_attempt_t;

static nfc_ulc_dict_attempt_t nfc_ulc_dict_try_key(const uint8_t key[16])
{
	S_M1_Main_Q_t q_item;
	S_M1_Buttons_Status bs;
	nfc_ctx_set_auth_key(key, NFC_AUTH_KEY_ULC);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);

	for (;;) {
		BaseType_t ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(5000));
		if (ret != pdTRUE) {
			m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_STOP);
			nfc_ctx_clear_auth_key();
			vTaskDelay(50);
			return ULC_DICT_ATTEMPT_TIMEOUT;
		}
		if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE) {
			vTaskDelay(50);
			uint8_t status = nfc_ctx_get_ulc_auth_status();
			if (status == NFC_CTX_ULC_AUTH_SUCCESS) return ULC_DICT_ATTEMPT_SUCCESS;
			if (status == NFC_CTX_ULC_AUTH_FAILED) return ULC_DICT_ATTEMPT_FAILED;
			return ULC_DICT_ATTEMPT_NOT_ULC;
		}
		if (q_item.q_evt_type == Q_EVENT_KEYPAD &&
		    xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE &&
		    bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
			m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_STOP);
			nfc_ctx_clear_auth_key();
			vTaskDelay(50);
			return ULC_DICT_ATTEMPT_CANCELLED;
		}
	}
}

static void nfc_ulc_dict_draw(uint16_t attempt)
{
	char line[24];
	snprintf(line, sizeof(line), "Trying key %u", (unsigned)attempt);
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 4, 12, "ULC Dict Attack");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 30, line);
	u8g2_DrawStr(&m1_u8g2, 4, 44, "Hold card on M1");
	u8g2_DrawStr(&m1_u8g2, 4, 58, "BACK to cancel");
	m1_u8g2_nextpage();
}

static void nfc_tool_ulc_dict_attack(void)
{
	static const char *const paths[] = {
		"NFC/system/mf_ultralight_c_dict_user.nfc",
		"NFC/system/mf_ultralight_c_dict.nfc",
	};
	bool dictionary_found = false;
	bool key_found = false;
	bool cancelled = false;
	uint16_t attempts = 0;
	uint8_t key[16] = {0};
	S_M1_Main_Q_t drain;
	S_M1_Buttons_Status drain_bs;

	while (xQueueReceive(main_q_hdl, &drain, 0) == pdTRUE) {
		if (drain.q_evt_type == Q_EVENT_KEYPAD)
			xQueueReceive(button_events_q_hdl, &drain_bs, 0);
	}
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);

	for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]) && !key_found && !cancelled; i++) {
		nfc_ulc_dict_iter_t iter;
		if (!nfc_ulc_dict_open(&iter, paths[i])) continue;
		dictionary_found = true;
		while (nfc_ulc_dict_next(&iter, key) && !key_found && !cancelled) {
			attempts++;
			nfc_ulc_dict_draw(attempts);
			nfc_ulc_dict_attempt_t result = nfc_ulc_dict_try_key(key);
			if (result == ULC_DICT_ATTEMPT_SUCCESS) {
				key_found = true;
			} else if (result == ULC_DICT_ATTEMPT_CANCELLED) {
				cancelled = true;
			} else if (result == ULC_DICT_ATTEMPT_NOT_ULC || result == ULC_DICT_ATTEMPT_TIMEOUT) {
				cancelled = true;
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				m1_message_box(&m1_u8g2, "ULC Dict Attack",
				               result == ULC_DICT_ATTEMPT_TIMEOUT ? "Card read timeout" : "Not Ultralight C",
				               "Hold card and retry", "BACK to return");
			}
		}
		nfc_ulc_dict_close(&iter);
	}
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);

	if (key_found) {
		m1_buzzer_notification();
		if (settings_show_key_blocks()) {
			char key_text[33];
			static const char hex[] = "0123456789ABCDEF";
			for (uint8_t i = 0; i < 16; i++) {
				key_text[i * 2] = hex[key[i] >> 4];
				key_text[i * 2 + 1] = hex[key[i] & 0x0F];
			}
			key_text[32] = '\0';
			char first_half[17];
			memcpy(first_half, key_text, 16);
			first_half[16] = '\0';
			m1_message_box(&m1_u8g2, "ULC key found", first_half, &key_text[16], "BACK to return");
		} else {
			m1_message_box(&m1_u8g2, "ULC Dict Attack", "Key found", "Authenticated", "BACK to return");
		}
	} else if (!cancelled) {
		m1_message_box(&m1_u8g2, "ULC Dict Attack",
		               dictionary_found ? "No key found" : "No ULC dictionary",
		               dictionary_found ? "Try another file" : "Check NFC/system", "BACK to return");
	}
	memset(key, 0, sizeof(key));
}


/*============================================================================*/
/* Feature 3: Unlock SLIX-L (privacy mode)                                    */
/*============================================================================*/
static void nfc_extra_unlock_slix(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	char pwd_buf[12];
	uint8_t pwd_bytes[4];

	/* Prompt for 4-byte SLIX password */
	strcpy(pwd_buf, "00 00 00 00");
	uint8_t len = m1_vkbs_get_data("SLIX Password", pwd_buf);
	if (len == 0) return; /* User cancelled */

	nfc_ndef_key_t parsed;
	if (!nfc_ndef_key_parse(pwd_buf, &parsed) || parsed.type != NFC_NDEF_KEY_NTAG_PWD) {
		m1_message_box(&m1_u8g2, "Invalid password", NULL, " ", "BACK to return");
		return;
	}
	memcpy(pwd_bytes, parsed.data.pwd, sizeof(pwd_bytes));

	/* Show "Place tag" screen */
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawXBMP(&m1_u8g2, 0, 0, 48, 48, nfc_read_48x48);
	u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
	u8g2_DrawStr(&m1_u8g2, 50, 15, "Unlock SLIX-L");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 50, 26, "Hold ISO15693");
	u8g2_DrawStr(&m1_u8g2, 50, 36, "tag on M1");
	m1_u8g2_nextpage();

	/* Start NFC read (poller discovers NFC-V tags) */
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_START_READ);
	vTaskDelay(50);

	/* Wait for read complete or BACK */
	bool read_done = false;
	while (!read_done)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_NFC_READ_COMPLETE)
		{
			read_done = true;
			m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
		}
		else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &bs, 0);
			if (ret == pdTRUE && bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				m1_app_send_q_message(nfc_worker_q_hdl, Q_EVENT_NFC_READ_COMPLETE);
				return;
			}
		}
	}

	/* Check if NFC-V tag was found */
	nfc_run_ctx_t *c = nfc_ctx_get();
	if (!c || c->head.uid_len == 0 || c->head.tech != M1NFC_TECH_V) {
		m1_message_box(&m1_u8g2, "Unlock SLIX-L", "No ISO15693 tag found", " ", "BACK to return");
		return;
	}

	uint8_t pwd_data[5];
	uint8_t rxBuf[32];
	uint16_t rcvLen = 0;
	uint16_t random_number = 0;
	ReturnCode err = rfalNfcvPollerTransceiveReq(
		0xB2, RFAL_NFCV_REQ_FLAG_DEFAULT, 0x04, NULL, NULL, 0,
		rxBuf, sizeof(rxBuf), &rcvLen);
	if (err == RFAL_ERR_NONE &&
	    (!nfc_slix_random_number_parse(rxBuf, rcvLen, &random_number) ||
	     !nfc_slix_set_password_payload(pwd_bytes, random_number,
	                                  1U << NFC_SLIX_PASSWORD_PRIVACY, pwd_data)))
		err = RFAL_ERR_PROTO;
	if (err == RFAL_ERR_NONE) {
		rcvLen = 0;
		err = rfalNfcvPollerTransceiveReq(
			0xB3, RFAL_NFCV_REQ_FLAG_DEFAULT, 0x04, NULL, pwd_data, sizeof(pwd_data),
			rxBuf, sizeof(rxBuf), &rcvLen);
		if (err == RFAL_ERR_NONE && (rcvLen != 1U || (rxBuf[0] & 0x01U) != 0))
			err = RFAL_ERR_PROTO;
	}

	if (err == RFAL_ERR_NONE) {
		if (nfc_slix_privacy_supported(c->head.uid, c->head.uid_len)) {
			memcpy(c->slix_passwords[NFC_SLIX_PASSWORD_PRIVACY], pwd_bytes,
			       sizeof(c->slix_passwords[NFC_SLIX_PASSWORD_PRIVACY]));
			c->slix_password_valid |= 1U << NFC_SLIX_PASSWORD_PRIVACY;
			c->slix_privacy = false;
		}
		m1_buzzer_notification();
		m1_message_box(&m1_u8g2, "Unlock SLIX-L", "Tag unlocked!", "Privacy mode off", "BACK to return");
	} else {
		char err_str[32];
		snprintf(err_str, sizeof(err_str), "Error: %d", (int)err);
		m1_message_box(&m1_u8g2, "Unlock SLIX-L", "Unlock failed", err_str, "BACK to return");
	}
	memset(pwd_data, 0, sizeof(pwd_data));
	memset(pwd_bytes, 0, sizeof(pwd_bytes));
}


#define NFC_EXTRA_ACTIONS_COUNT  31
static const char *m1_nfc_extra_options[] = {
	"Read MF Classic",
	"Read MF Ultralight",
	"Unlock NTAG/UL",
	"Unlock SLIX-L",
	"Tag Info",
	"Clone Emulate",
	"NFC Fuzzer",
	"Write UID",
	"Wipe Tag",
	"Cyborg Detector",
	"Read NDEF",
	"NDEF Maker",
	"Unlock Ultralight C",
	"ULC Dict Attack",
	"ULC Keys",
	"MFC Keys",
	"Unlock DESFire",
	"Read DESFire",
	"Auth as Xiaomi",
	"Read Type 4 Tag",
	"Read EMV",
	"Read NTAG4xx",
	"Read FeliCa",
	"Read ST25TB",
	"Read SLIX",
	"Read MIFARE Plus",
	"Read ISO15693-3",
	"Read ISO14443-3A",
	"Read ISO14443-3B",
	"Read ISO14443-4A",
	"Read ISO14443-4B"
};

void nfc_extra_actions(void)
{
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	/* Drain stale events */
	while (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE)
	{
		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			xQueueReceive(button_events_q_hdl, &this_button_status, 0);
	}

	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	m1_gui_submenu_update(m1_nfc_extra_options, NFC_EXTRA_ACTIONS_COUNT, 0, X_MENU_UPDATE_RESET);

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;

		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
			if (ret != pdTRUE) continue;

			if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				xQueueReset(main_q_hdl);
				break;
			}
			else if (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK)
			{
				uint8_t sel = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
				switch (sel)
				{
					case 0: /* Read MF Classic */
						nfc_extra_read_mfc();
						break;
					case 1: /* Read MF Ultralight */
						nfc_extra_read_ul();
						break;
					case 2: /* Unlock NTAG/Ultralight */
						nfc_tool_unlock_read();
						break;
					case 3: /* Unlock SLIX-L */
						nfc_extra_unlock_slix();
						break;
					case 4:  nfc_tool_tag_info();       break;
					case 5:  nfc_tool_clone_emu();      break;
					case 6:  nfc_tool_fuzzer();         break;
					case 7:  nfc_utils_write_uid_run(); break;
					case 8:  nfc_utils_wipe_tag_run();  break;
					case 9:  nfc_tool_cyborg_detector(); break;
					case 10: nfc_tool_read_ndef();      break;
					case 11: nfc_tool_write_ndef();     break;
					case 12: nfc_tool_unlock_ulc();     break;
					case 13: nfc_tool_ulc_dict_attack(); break;
					case 14: nfc_tool_ulc_keys();        break;
					case 15: nfc_tool_mfc_keys();        break;
					case 16: nfc_tool_unlock_desfire();   break;
					case 17: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_DESFIRE); break;
					case 18: nfc_tool_auth_xiaomi(); break;
					case 19: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_T4T); break;
					case 20: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_EMV); break;
					case 21: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_NTAG4XX); break;
					case 22: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_FELICA); break;
					case 23: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_ST25TB); break;
					case 24: nfc_extra_read_ul_common(NULL, 0U, M1NFC_FAM_15693); break;
					case 25: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_PLUS); break;
					case 26: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_NFCV); break;
					case 27: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_3A); break;
					case 28: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_3B); break;
					case 29: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_4A); break;
					case 30: nfc_extra_read_ul_common(NULL, 0U, NFC_EXTRA_READ_4B); break;
					default: break;
				}
				m1_gui_submenu_update(m1_nfc_extra_options, NFC_EXTRA_ACTIONS_COUNT, 0, X_MENU_UPDATE_REFRESH);
			}
			else if (this_button_status.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_gui_submenu_update(m1_nfc_extra_options, NFC_EXTRA_ACTIONS_COUNT, 0, X_MENU_UPDATE_MOVE_UP);
			}
			else if (this_button_status.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_gui_submenu_update(m1_nfc_extra_options, NFC_EXTRA_ACTIONS_COUNT, 0, X_MENU_UPDATE_MOVE_DOWN);
			}
		}
	}
}


/*============================================================================*/
/**
 * @brief  Add Manually — Create NFC card data by entering UID, type, etc.
 */
/*============================================================================*/
void nfc_add_manually(void)
{
	S_M1_Buttons_Status bs;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	/* Card type picker */
	#define NFC_ADD_TYPE_COUNT 17
	#define NFC_ADD_NTAG203 7U
	#define NFC_ADD_ULTRALIGHT 8U
	#define NFC_ADD_UL_EV1_11 9U
	#define NFC_ADD_UL_EV1_H21 12U
	#define NFC_ADD_NTAG_I2C_1K 13U
	#define NFC_ADD_NTAG_I2C_PLUS_1K 15U
	#define NFC_ADD_NTAG_I2C_PLUS_2K 16U
	static const char *add_type_options[] = {
		"UID (ISO14443-3A)",
		"Mifare Classic 1K",
		"Mifare Classic 4K",
		"NTAG213",
		"NTAG215",
		"NTAG216",
		"Mifare Classic Mini",
		"NTAG203",
		"Mifare Ultralight",
		"Mifare Ultralight EV1 11",
		"Mifare Ultralight EV1 H11",
		"Mifare Ultralight EV1 21",
		"Mifare Ultralight EV1 H21",
		"NTAG I2C 1k",
		"NTAG I2C 2k",
		"NTAG I2C Plus 1k",
		"NTAG I2C Plus 2k"
	};

	/* ATQA / SAK for each type */
	static const uint8_t add_type_atqa[][2] = {
		{0x44, 0x00}, /* UID only */
		{0x04, 0x00}, /* MFC 1K */
		{0x02, 0x00}, /* MFC 4K */
		{0x44, 0x00}, /* NTAG213 */
		{0x44, 0x00}, /* NTAG215 */
		{0x44, 0x00}, /* NTAG216 */
		{0x08, 0x00}, /* MFC Mini */
		{0x44, 0x00}, /* NTAG203 */
		{0x44, 0x00}, /* Ultralight */
		{0x44, 0x00}, /* UL EV1 11 */
		{0x44, 0x00}, /* UL EV1 H11 */
		{0x44, 0x00}, /* UL EV1 21 */
		{0x44, 0x00}, /* UL EV1 H21 */
		{0x44, 0x00}, /* NTAG I2C 1k */
		{0x44, 0x00}, /* NTAG I2C 2k */
		{0x44, 0x00}, /* NTAG I2C Plus 1k */
		{0x44, 0x00}, /* NTAG I2C Plus 2k */
	};
	static const uint8_t add_type_sak[] = {
		0x00, /* UID only */
		0x08, /* MFC 1K */
		0x18, /* MFC 4K */
		0x00, /* NTAG213 */
		0x00, /* NTAG215 */
		0x00, /* NTAG216 */
		0x09, /* MFC Mini */
		0x00, /* NTAG203 */
		0x00, /* Ultralight */
		0x00, /* UL EV1 11 */
		0x00, /* UL EV1 H11 */
		0x00, /* UL EV1 21 */
		0x00, /* UL EV1 H21 */
		0x00, /* NTAG I2C 1k */
		0x00, /* NTAG I2C 2k */
		0x00, /* NTAG I2C Plus 1k */
		0x00, /* NTAG I2C Plus 2k */
	};
	/* Page/block counts for dump initialization */
	static const uint16_t add_type_units[] = {
		0,   /* UID only — no dump */
		64,  /* MFC 1K: 64 blocks */
		256, /* MFC 4K: 256 blocks */
		45,  /* NTAG213: 45 pages */
		135, /* NTAG215: 135 pages */
		231, /* NTAG216: 231 pages */
		20,  /* MFC Mini: 20 blocks */
		42,  /* NTAG203: 42 pages */
		16,  /* Ultralight: 16 pages */
		20,  /* UL EV1 11: 20 pages */
		20,  /* UL EV1 H11: 20 pages */
		41,  /* UL EV1 21: 41 pages */
		41,  /* UL EV1 H21: 41 pages */
		231, /* NTAG I2C 1k */
		485, /* NTAG I2C 2k */
		236, /* NTAG I2C Plus 1k */
		492, /* NTAG I2C Plus 2k */
	};

	/* Drain stale events */
	while (xQueueReceive(main_q_hdl, &q_item, 0) == pdTRUE) {
		if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			xQueueReceive(button_events_q_hdl, &bs, 0);
	}

	/* Show card type picker */
	m1_gui_submenu_update(NULL, 0, 0, X_MENU_UPDATE_INIT);
	m1_gui_submenu_update(add_type_options, NFC_ADD_TYPE_COUNT, 0, X_MENU_UPDATE_RESET);

	uint8_t type_sel = 0xFF;
	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE) continue;
		if (q_item.q_evt_type != Q_EVENT_KEYPAD) continue;
		ret = xQueueReceive(button_events_q_hdl, &bs, 0);
		if (ret != pdTRUE) continue;

		if (bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK) {
			xQueueReset(main_q_hdl);
			return;
		}
		if (bs.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK) {
			type_sel = m1_gui_submenu_update(NULL, 0, 0, MENU_UPDATE_NONE);
			break;
		}
		if (bs.event[BUTTON_UP_KP_ID] == BUTTON_EVENT_CLICK)
			m1_gui_submenu_update(add_type_options, NFC_ADD_TYPE_COUNT, 0, X_MENU_UPDATE_MOVE_UP);
		if (bs.event[BUTTON_DOWN_KP_ID] == BUTTON_EVENT_CLICK)
			m1_gui_submenu_update(add_type_options, NFC_ADD_TYPE_COUNT, 0, X_MENU_UPDATE_MOVE_DOWN);
	}

	if (type_sel >= NFC_ADD_TYPE_COUNT) return;

	/* Prompt for UID */
	char uid_buf[24];
	strcpy(uid_buf, "04 00 00 00 00 00 00"); /* default 7-byte UID */
	uint8_t uid_len = m1_vkbs_get_data("UID (hex bytes)", uid_buf);
	if (uid_len == 0) return; /* User cancelled */

	uint8_t uid[10];
	size_t parsed_uid_len = 0;
	if (nfc_parse_hex_bytes(uid_buf, uid, sizeof(uid), &parsed_uid_len) != 0)
		parsed_uid_len = 0;
	uint8_t uid_byte_count = (uint8_t)parsed_uid_len;

	if (uid_byte_count < 4) {
		m1_message_box(&m1_u8g2, "Add Manually", "UID too short", "Need 4+ bytes", "BACK to return");
		return;
	}

	/* Populate NFC context */
	nfc_run_ctx_t *c = nfc_ctx_get();
	nfc_run_ctx_init(c);
	nfc_ctx_begin_live();

	bool classic_type = type_sel == 1U || type_sel == 2U || type_sel == 6U;
	uint8_t atqa0 = add_type_atqa[type_sel][0];
	if (classic_type && uid_byte_count == 7U)
		atqa0 |= 0x40U;
	c->head.tech = M1NFC_TECH_A;
	c->head.family = classic_type ? M1NFC_FAM_CLASSIC : M1NFC_FAM_ULTRALIGHT;
	c->head.uid_len = uid_byte_count;
	memcpy(c->head.uid, uid, uid_byte_count);
	c->head.a.atqa[0] = atqa0;
	c->head.a.atqa[1] = add_type_atqa[type_sel][1];
	c->head.a.has_atqa = true;
	c->head.a.sak = add_type_sak[type_sel];
	c->head.a.has_sak = true;
	c->head.a.ats_len = 0;

	/* Initialize dump if the type has data */
	uint16_t units = add_type_units[type_sel];
	uint16_t usize = units == 0U ? 0U : (classic_type ? 16U : 4U);
	if (units > 0 && usize > 0) {
		memset(g_nfc_valid_bits, 0xFF, NFC_VALID_BITS_SIZE); /* Mark all valid */

		/* Write UID into block/page 0 for correct header */
		if (usize == 4 && uid_byte_count >= 7) {
			/* NTAG: pages 0-1 contain UID */
			memset(g_nfc_dump_buf, 0x00, NFC_DUMP_BUF_SIZE);
			g_nfc_dump_buf[0] = uid[0];
			g_nfc_dump_buf[1] = uid[1];
			g_nfc_dump_buf[2] = uid[2];
			g_nfc_dump_buf[3] = uid[0] ^ uid[1] ^ uid[2] ^ 0x88; /* BCC0 */
			g_nfc_dump_buf[4] = uid[3];
			g_nfc_dump_buf[5] = uid[4];
			g_nfc_dump_buf[6] = uid[5];
			g_nfc_dump_buf[7] = uid[6];
		} else if (usize == 4) {
			memset(g_nfc_dump_buf, 0x00, NFC_DUMP_BUF_SIZE);
		} else if (usize == 16 && uid_byte_count >= 4) {
			mfc_generate_dump(g_nfc_dump_buf, units, uid, uid_byte_count,
			                  add_type_sak[type_sel], atqa0, add_type_atqa[type_sel][1]);
		}

		if (type_sel == NFC_ADD_NTAG203)
			ntag203_apply_defaults(g_nfc_dump_buf, (size_t)units * usize);
		if (type_sel == NFC_ADD_ULTRALIGHT)
			mf_ultralight_apply_defaults(g_nfc_dump_buf, (size_t)units * usize);
		if (type_sel >= NFC_ADD_UL_EV1_11 && type_sel <= NFC_ADD_UL_EV1_H21) {
			uint8_t version[8];
			mf_ultralight_ev1_apply_defaults(g_nfc_dump_buf, (size_t)units * usize,
			                                 units, !(type_sel & 1U), version);
			nfc_ctx_set_t2t_version(version, sizeof(version));
		}
		if (type_sel >= NFC_ADD_NTAG_I2C_1K && type_sel <= NFC_ADD_NTAG_I2C_PLUS_2K) {
			uint8_t version[8];
			ntag_i2c_apply_defaults(g_nfc_dump_buf, (size_t)units * usize, units,
			                        type_sel >= NFC_ADD_NTAG_I2C_PLUS_1K, version);
			nfc_ctx_set_t2t_version(version, sizeof(version));
		}
		nfc_ctx_set_dump(usize, units, 0,
		                 g_nfc_dump_buf, g_nfc_valid_bits,
		                 units - 1, true);
		g_nfc_ntag_page_count = (usize == 4) ? units : 0;
	}

	nfc_ctx_refresh_ui();

	/* Set emulation context */
	Emu_SetNfcA(uid, uid_byte_count, atqa0, add_type_atqa[type_sel][1],
	            add_type_sak[type_sel]);

	/* Prompt for filename and save */
	char filepath[128];
	uint8_t error = nfc_save_file_keyboard(filepath);
	if (error == 0) {
		if (nfc_profile_save(filepath, c)) {
			m1_message_box(&m1_u8g2, "Add Manually", "Card saved!", add_type_options[type_sel], "BACK to return");
		} else {
			m1_message_box(&m1_u8g2, "Add Manually", "Save failed", " ", "BACK to return");
		}
	} else if (error != 3) {
		m1_message_box(&m1_u8g2, "Add Manually", "SD card error", " ", "BACK to return");
	}
}
