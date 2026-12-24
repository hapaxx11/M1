/* See COPYING.txt for license details. */

/*
*
* m1_esp32_fw_update.c
*
* M1 source for ESP32 firmware update
*
* M1 Project
*
*/

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_esp32_hal.h"
#include "stm32_port.h"
#include "esp_loader.h"
#include "app_common.h"
#include "m1_storage.h"
#include "m1_md5_hash.h"
#include "m1_esp32_progress.h"
#include "m1_esp32_scratch.h"
#include "fw_update_flow.h"
#include "m1_fw_update_bl.h"
#include "m1_power_ctl.h"
#include "m1_display.h"
#include "m1_wdt_hw.h"
#include "m1_esp32_rpc.h"
#include "esp32_ota_route.h"
#include "esp_app_main.h"

/*************************** D E F I N E S ************************************/

#define M1_LOGDB_TAG				"ESP32-FW"

#define ESP32_IO9_GPIO_Port						BUTTON_RIGHT_GPIO_Port
#define ESP32_IO9_Pin							BUTTON_RIGHT_Pin
#define ESP32_RESET_GPIO_Port					ESP32_EN_GPIO_Port
#define ESP32_RESET_Pin							ESP32_EN_Pin

#define THIS_LCD_MENU_TEXT_FIRST_ROW_Y			11
#define THIS_LCD_MENU_TEXT_ROW_SPACE			10

#define	ESP32_BOOT_MESSAGE_LF					0x0A
#define	ESP32_BOOT_MESSAGE_CR					0x0D
#define	ESP32_BOOT_MESSAGE_SEPARATOR			':'

#define ESP32_IMAGE_SIZE_MAX					(uint32_t)0x400000 // 4Mbytes
#define ESP32_IMAGE_CHUNK_SIZE					1024 // bytes

#define ESP32_START_ADDRESS_MIN					0x0000 // default
#define ESP32_START_ADDRESS_DEF					0x10000 // default app address, 64K
#define ESP32_START_ADDRESS_MAX					0x100000 // 1024K
#define ESP32_START_ADDRESS_LO_INC				0x1000 // normal address increment, 4K each step
#define ESP32_START_ADDRESS_HI_INC				0x10000 // fast address increment, 64K each step

//************************** C O N S T A N T **********************************/

//************************** S T R U C T U R E S *******************************


/***************************** V A R I A B L E S ******************************/

static char *pfullpath = NULL;
static char *pfilename_md5 = NULL;
static uint8_t esp32_update_status = M1_FW_UPDATE_NOT_READY;
static bool esp32_image_app_only = false;
static uint32_t start_address = ESP32_START_ADDRESS_MIN;
static size_t image_size = 0;
static uint8_t progress_percent_count = 0;
static 	S_M1_file_info *f_info = NULL;
static FIL hfile_fw;

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

void setting_esp32_init(void);
void setting_esp32_exit(void);
bool setting_esp32_image_file(void);
void setting_esp32_start_address(void);
void setting_esp32_firmware_update(void);
void setting_esp32_backup_flash(void);
void setting_esp32_check_info(void);

static esp_loader_error_t m1_fw_app(FIL *hfile);
static esp_loader_error_t m1_fw_app_rpc(FIL *hfile);
static esp_loader_error_t m1_fw_flash_binary(uint8_t *payload, size_t size);
static uint16_t esp32_get_boot_info(uint8_t *boot_msg, uint16_t boot_msg_len, uint16_t *len);

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/


/******************************************************************************/
/**
  * @brief
  * @param None
  * @retval None
  */
/******************************************************************************/
void setting_esp32_init(void)
{
	if ( !pfullpath )
		pfullpath = malloc(FW_UPDATE_PATH_CAPACITY(ESP_FILE_PATH_LEN_MAX, ESP_FILE_NAME_LEN_MAX));
	assert(pfullpath!=NULL);
	if ( !pfilename_md5 )
		pfilename_md5 = malloc(ESP_FILE_NAME_LEN_MAX);
	assert(pfilename_md5!=NULL);

	start_address = ESP32_START_ADDRESS_MIN;
	/* Preserve the validated status and app-only route across scene re-entry;
	 * the path scratch buffers are allowed to be freed by scene exit. */
	if ( esp32_update_status != M1_FW_UPDATE_READY )
	{
		esp32_update_status = M1_FW_UPDATE_NOT_READY;
		esp32_image_app_only = false;
	}
} // void setting_esp32_init(void)



/******************************************************************************/
/**
  * @brief
  * @param None
  * @retval None
  */
/******************************************************************************/
void setting_esp32_exit(void)
{
	if ( pfullpath )
	{
		free(pfullpath);
		pfullpath = NULL;
	}
	if ( pfilename_md5 )
	{
		free(pfilename_md5);
		pfilename_md5 = NULL;
	}
	esp32_UART_deinit();
} // void setting_esp32_exit(void)



/******************************************************************************/
/**
  * @brief
  * @param None
  * @retval None
  */
/******************************************************************************/
static bool esp32_load_selected_image(void)
{
	uint8_t uret, ext;
    uint8_t payload[ESP32_IMAGE_CHUNK_SIZE];
    uint8_t raw_md5[16] = {0};
    /* Zero termination require 1 byte */
    uint8_t hex_md5[MAX(MD5_SIZE_ROM, MD5_SIZE_STUB) + 1] = {0};
    uint8_t hex_md5_infile[MAX(MD5_SIZE_ROM, MD5_SIZE_STUB) + 1] = {0};
    size_t count, sum;

	/* The file-browser path can free the update scratch on scene exit.
	 * Re-ensure both buffers before validating either a browsed or downloaded image. */
	if ( !esp32_fw_ensure_scratch(&pfullpath, &pfilename_md5,
	                              FW_UPDATE_PATH_CAPACITY(ESP_FILE_PATH_LEN_MAX, ESP_FILE_NAME_LEN_MAX),
	                              ESP_FILE_NAME_LEN_MAX, malloc) )
	{
		esp32_update_status = M1_FW_UPDATE_NOT_READY;
		xQueueReset(main_q_hdl);
		return false;
	}

	esp32_image_app_only = false;
	esp32_update_status = M1_FW_IMAGE_FILE_TYPE_ERROR; // reset
	if ( f_info->file_is_selected )
	{
		do
		{
			uret = strlen(f_info->file_name);
			if ( !uret )
				break;
			strcpy(pfilename_md5, f_info->file_name);
			ext = 0;
			while ( uret )
			{
				ext++;
				if ( pfilename_md5[--uret]=='.' ) // Find the dot
					break;
			} // while ( uret )
			if ( !uret || (ext!=4) ) // ext==length of '.bin'
				break;
			if ( strcmp(&pfilename_md5[uret], ".bin" ))
				break;
			esp32_image_app_only = esp32_ota_image_is_app(f_info->file_name);
			// Get the filename of the md5
			strcpy(&pfilename_md5[uret + 1], "md5");
			// Open MD5 file to check its existing
			m1_fb_dyn_strcat(pfullpath, 2, "",  f_info->dir_name, pfilename_md5);
			uret = m1_fb_open_file(&hfile_fw, pfullpath);
			if ( !uret )
			{
				esp32_update_status = M1_FW_UPDATE_READY;
				m1_fb_close_file(&hfile_fw);
			}
			else
			{
				esp32_update_status = M1_FW_CRC_FILE_ACCESS_ERROR;
				break;
			}
		} while (0);
	} // if ( f_info->file_is_selected )

	uret = M1_FW_UPDATE_NOT_READY;
    do
    {
        if ( esp32_update_status != M1_FW_UPDATE_READY )
        {
        	break;
        }

		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG); // set to background color
		// Draw box with background color to clear the area for the hourglass icon
		u8g2_DrawBox(&m1_u8g2, M1_LCD_DISPLAY_WIDTH - 28, THIS_LCD_MENU_TEXT_FIRST_ROW_Y + THIS_LCD_MENU_TEXT_ROW_SPACE + 2, 24, THIS_LCD_MENU_TEXT_ROW_SPACE);
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT); // return to text color
    	u8g2_DrawXBMP(&m1_u8g2, M1_LCD_DISPLAY_WIDTH - 24, 16, 18, 32, hourglass_18x32); // Draw icon
    	m1_u8g2_nextpage(); // Update display RAM

        m1_fb_dyn_strcat(pfullpath, 2, "",  f_info->dir_name, pfilename_md5);
        uret = m1_fb_open_file(&hfile_fw, pfullpath);
        if ( !uret )
        {
        	image_size = f_size(&hfile_fw);
		    // MD5 hash is a 32-character string (16 hex values)
		    if ( image_size != MD5_SIZE_ROM )
		    {
		    	m1_fb_close_file(&hfile_fw);
		    	uret = M1_FW_CRC_FILE_INVALID;
		    	break;
		    } // if ( image_size != MD5_SIZE_ROM )
		    count = m1_fb_read_from_file(&hfile_fw, hex_md5_infile, MD5_SIZE_ROM);
		    m1_fb_close_file(&hfile_fw);
		    if ( count != MD5_SIZE_ROM )
		    {
		    	uret = M1_FW_CRC_FILE_ACCESS_ERROR;
		    	break;
		    }
        } // if ( !uret )
        else
        {
        	uret = M1_FW_CRC_FILE_ACCESS_ERROR;
        	break;
        }

        uret = m1_fb_dyn_strcat(pfullpath, 2, "",  f_info->dir_name, f_info->file_name);
        uret = m1_fb_open_file(&hfile_fw, pfullpath);
		if ( !uret )
		{
			image_size = f_size(&hfile_fw);
		    // Both the address and image size must be aligned to 4 bytes
		    if ( (!image_size) || (image_size % 4 != 0) )
		    {
		    	m1_fb_close_file(&hfile_fw);
		    	uret = M1_FW_IMAGE_SIZE_INVALID;
		    	break;
		    } // if ( (!image_size) || (image_size % 4 != 0) )
		    // Check for image_size
		    // It should be smaller than 4Mb
#ifdef MD5_ENABLED
			mh_md5_init(start_address, image_size);
#endif
			sum = image_size;
			while ( sum )
			{
				m1_wdt_reset(); /* Kick IWDG each chunk — this loop can run for seconds on large images */
				count = m1_fb_read_from_file(&hfile_fw, payload, ESP32_IMAGE_CHUNK_SIZE);
				if ( !count ) // Read failed?
				{
					uret = M1_FW_IMAGE_FILE_ACCESS_ERROR;
					break;
				}
				sum -= count;
#ifdef MD5_ENABLED
				mh_md5_update(payload, (count + 3) & ~3);
#endif
			} // while ( sum )

			if ( !sum )
			{
			    mh_md5_final(raw_md5);
			    mh_hexify(raw_md5, hex_md5);
			    // Compare md5 here
			    uret = memcmp(hex_md5_infile, hex_md5, MD5_SIZE_ROM);
			    if ( uret )
			    {
			    	uret = M1_FW_CRC_CHECKSUM_UNMATCHED;
			    	m1_fb_close_file(&hfile_fw);
			    	break;
			    }
			} // if ( !sum )
			else
			{
				uret = M1_FW_IMAGE_FILE_ACCESS_ERROR;
				break;
			}
		} // if ( !uret )
		else
		{
			uret = M1_FW_IMAGE_FILE_ACCESS_ERROR;
			break;
		}
    } while (0);

    if ( esp32_update_status==M1_FW_UPDATE_READY )
    {
    	if ( uret ) // error?
    	{
    		esp32_update_status = uret;

    		/* Show the user what went wrong instead of silently returning */
    		switch (uret)
    		{
    		case M1_FW_CRC_CHECKSUM_UNMATCHED:
    			m1_message_box(&m1_u8g2, "MD5 mismatch!",
    			               "File may be corrupt.",
    			               "Re-download image.", " OK ");
    			break;
    		case M1_FW_CRC_FILE_INVALID:
    		case M1_FW_CRC_FILE_ACCESS_ERROR:
    			m1_message_box(&m1_u8g2, "MD5 file error!",
    			               "Cannot read .md5",
    			               "file from SD card.", " OK ");
    			break;
    		case M1_FW_IMAGE_SIZE_INVALID:
    			m1_message_box(&m1_u8g2, "Invalid image!",
    			               "File size is invalid",
    			               "or not aligned.", " OK ");
    			break;
    		case M1_FW_IMAGE_FILE_ACCESS_ERROR:
    			m1_message_box(&m1_u8g2, "File error!",
    			               "Cannot read image",
    			               "from SD card.", " OK ");
    			break;
    		default:
    			m1_message_box(&m1_u8g2, "Image error!",
    			               "Validation failed.",
    			               " ", " OK ");
    			break;
    		}
    	} // if ( uret )
	        } // if ( esp32_update_status==M1_FW_UPDATE_READY )

	xQueueReset(main_q_hdl); // Reset main q before return
	return esp32_update_status == M1_FW_UPDATE_READY;
}

bool setting_esp32_image_file(void)
{
	f_info = storage_browse(ESP32_FW_DOWNLOAD_DIR);
	bool ready = esp32_load_selected_image();
	if (!ready && f_info->file_is_selected &&
	    esp32_update_status == M1_FW_IMAGE_FILE_TYPE_ERROR)
	{
		m1_message_box(&m1_u8g2, "Invalid file type!",
		               "Select a .bin image.", NULL, " OK ");
	}
	return ready;
}

bool setting_esp32_select_image(const char *dir_name, const char *file_name)
{
	S_M1_file_info selected;

	if (!dir_name || !file_name)
		return false;
	selected.dir_name = (char *)dir_name;
	selected.file_name = (char *)file_name;
	selected.file_is_selected = true;
	selected.status = FB_OK;
	f_info = &selected;
	return esp32_load_selected_image();
}



/******************************************************************************/
/**
  * @brief
  * @param None
  * @retval None
  */
/******************************************************************************/
void setting_esp32_start_address(void)
{

} // void setting_esp32_start_address(void)



/******************************************************************************/
/**
  * @brief  Draw the ESP32 update progress percentage and bar below the header.
  *         Called after esp32_update_draw_progress_header(), this updates only
  *         the lower content area while preserving the existing header text.
  */
/******************************************************************************/
static void esp32_update_draw_progress_bar(size_t remainder)
{
	static size_t total = 0;
	static int last_percent = -1;
	uint8_t percent;
	char txt[16];
	const int bx = 8, by = 48, bw = 112, bh = 12; /* progress bar geometry */

	if (remainder == SIZE_MAX) { total = 0; last_percent = -1; return; } /* reset */
	if (total < remainder) { total = remainder; last_percent = -1; }      /* init */
	if (total == 0) return;

	percent = esp32_update_progress_percent(total, remainder);
	if ((int)percent == last_percent) return; /* redraw only when the %% changes */
	last_percent = (int)percent;

	/* clear the area below the header */
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
	u8g2_DrawBox(&m1_u8g2, 0, 34, M1_LCD_DISPLAY_WIDTH, M1_LCD_DISPLAY_HEIGHT - 34);
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

	/* percentage centered above the bar */
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
	sprintf(txt, "%u%%", (unsigned)percent);
	m1_draw_text(&m1_u8g2, 0, 42, M1_LCD_DISPLAY_WIDTH, txt, TEXT_ALIGN_CENTER);

	/* bar frame + fill */
	u8g2_DrawRFrame(&m1_u8g2, bx, by, bw, bh, 2);
	{
		int fillw = ((bw - 2) * (int)percent) / 100;
		if (fillw > 0)
			u8g2_DrawRBox(&m1_u8g2, bx + 1, by + 1, fillw, bh - 2,
			              fillw > 2 ? 1 : 0);
	}
	m1_u8g2_nextpage();
}

static void esp32_update_draw_progress_header(void)
{
	/* Clear the whole screen so nothing from the menu shows through. */
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
	u8g2_DrawBox(&m1_u8g2, 0, 0, M1_LCD_DISPLAY_WIDTH, M1_LCD_DISPLAY_HEIGHT);
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
	m1_draw_text(&m1_u8g2, 2, 9, 124, "ESP32 Update", TEXT_ALIGN_CENTER);
	u8g2_DrawHLine(&m1_u8g2, 0, 12, M1_LCD_DISPLAY_WIDTH);
	m1_draw_text(&m1_u8g2, 2, 28, 124, "Do not power off", TEXT_ALIGN_CENTER);
	m1_u8g2_nextpage();
}

void setting_esp32_firmware_update(void)
{
	uint8_t uret, old_op_mode;

	uret = M1_FW_UPDATE_NOT_READY;
	if (esp32_update_status == M1_FW_UPDATE_READY)
	{
		xQueueReset(main_q_hdl);
		xQueueReset(button_events_q_hdl);
		uint8_t choice = m1_message_box_choice(&m1_u8g2, "Flash ESP32?",
		                                       "Update coprocessor.",
		                                       "Do not power off.", "Cancel\nFlash");
		if (!fw_update_confirmation_is_flash(choice))
		{
			m1_fb_close_file(&hfile_fw);
			esp32_update_status = M1_FW_UPDATE_NOT_READY;
			return;
		}
	}
	if ( !m1_check_battery_level(FW_UPDATE_MIN_BATTERY_PCT) ) // Battery too low and not charging?
    {
    	esp32_update_status = M1_FW_UPDATE_NOT_READY; // Force quit
    	uret = M1_FW_UPDATE_LOW_BATTERY;
    } // if ( !m1_check_battery_level(FW_UPDATE_MIN_BATTERY_PCT) )

	bool use_rpc_ota = false;
	bool esp32_transport_acquired = false;
	bool esp32_foreground_acquired = false;
	bool rom_loader_used = false;
	old_op_mode = m1_device_stat.op_mode;
	m1_device_stat.op_mode = M1_OPERATION_MODE_FIRMWARE_UPDATE;
	if (uret != M1_FW_UPDATE_LOW_BATTERY &&
	    esp32_update_status == M1_FW_UPDATE_READY)
	{
		m1_esp32_rpc_foreground_acquire();
		esp32_foreground_acquired = true;
	}
	if (esp32_foreground_acquired && esp32_image_app_only)
	{
		m1_esp32_ensure_init();
		esp32_transport_acquired = true;
		m1_esp32_caps_init();
		use_rpc_ota = esp32_ota_use_rpc_app(esp32_image_app_only,
		                                    m1_esp32_caps_get_bitmap());
		if (!use_rpc_ota)
		{
			uret = M1_FW_UPDATE_FAILED;
			esp32_update_status = uret;
		}
	}

    do
    {
        if ( esp32_update_status!=M1_FW_UPDATE_READY )
        {
        	break;
        }
		//
		// - Check for battery status before proceeding
		// - Write status to RTC backup registers. If something goes wrong and causes reboot,
		// the device will read the status from those registers after reset.
		//

        m1_device_stat.op_mode = M1_OPERATION_MODE_FIRMWARE_UPDATE;

        m1_led_fw_update_on(NULL); // Turn on

        /* Dedicated full-screen progress view (no more menu overlay). */
        esp32_update_draw_progress_header();
        esp32_update_draw_progress_bar(SIZE_MAX); /* reset progress state for a clean redraw */

        m1_wdt_reset(); /* Kick IWDG before entering the flash operation */
		esp32_UART_deinit(); // Disable the ESP32 module first
			if (use_rpc_ota)
				uret = m1_fw_app_rpc(&hfile_fw);
			else
			{
				rom_loader_used = true;
				uret = m1_fw_app(&hfile_fw);
			}
		if ( uret != ESP_LOADER_SUCCESS )
		{
			uret = M1_FW_UPDATE_FAILED;
		}
		else
		{
			uret = M1_FW_UPDATE_SUCCESS;
		}
		m1_fb_close_file(&hfile_fw);
		m1_led_fw_update_off(); // Turn off
    } while (0);

    esp32_update_status = uret;

	if ( (uret==M1_FW_UPDATE_SUCCESS) || (uret==M1_FW_UPDATE_FAILED) )
	{
		m1_wdt_reset();
		if (rom_loader_used && esp32_ota_uart_reset_required(use_rpc_ota))
			esp32_UART_change_baudrate(ESP32_UART_BAUDRATE); // Change to ESP32 default baud rate
		m1_ringbuffer_reset(&esp32_rb_hdl);
		m1_wdt_reset();
		if (esp32_ota_reset_via_rpc(use_rpc_ota))
		{
			uint8_t reset = 1, response;
			uint16_t response_len = 0;
			(void)m1_esp32_rpc_call(M1_ESP32_RPC_SYS_RESET, &reset, sizeof(reset),
			                        &response, sizeof(response), &response_len, 2u);
		}
		else if (rom_loader_used)
		{
			esp_loader_reset_target(); // Reset ESP32 to get the boot message
		}

		// Delay for skipping the boot message of the targets
		HAL_Delay(100);
		esp32_UART_deinit(); // Disable UART GPIO after update process is done
	} // if ( (uret==M1_FW_UPDATE_FAILED) || (uret==M1_FW_UPDATE_SUCCESS) )

	if (esp32_transport_acquired)
		m1_esp32_deinit();
	if (esp32_foreground_acquired)
		m1_esp32_rpc_foreground_release();

	/* Restore op_mode and flush any stale queue entries before showing the
	 * message box.  While op_mode == M1_OPERATION_MODE_FIRMWARE_UPDATE the
	 * button task skips posting to button_events_q_hdl / main_q_hdl, so
	 * m1_message_box would block forever on xQueueReceive(main_q_hdl). */
	m1_device_stat.op_mode = old_op_mode;
	xQueueReset(main_q_hdl);

	if ( esp32_update_status==M1_FW_UPDATE_SUCCESS )
	{
		m1_message_box(&m1_u8g2, "Update complete!",
		               "ESP32 firmware has",
		               "been flashed.", " OK ");
	}
	else if ( esp32_update_status==M1_FW_UPDATE_FAILED )
	{
		m1_message_box(&m1_u8g2, "Update failed!",
		               "Flash or verify error.",
		               "Please retry.", " OK ");
	}
	else if ( esp32_update_status==M1_FW_UPDATE_LOW_BATTERY )
	{
		m1_message_box(&m1_u8g2, "Low battery!",
		               "Charge device before",
		               "updating firmware.", " OK ");
	}
	else if ( esp32_update_status==M1_FW_UPDATE_NOT_READY )
	{
		m1_message_box(&m1_u8g2, "No firmware loaded!",
		               "Select Image File",
		               "first.", " OK ");
	}
} // void setting_esp32_firmware_update(void)



static esp_loader_error_t m1_fw_app_rpc(FIL *hfile)
{
	uint8_t buffer[ESP32_IMAGE_CHUNK_SIZE];
	uint8_t response[8];
	uint16_t response_len = 0;
	uint8_t begin_req[4] = {
		(uint8_t)image_size, (uint8_t)(image_size >> 8),
		(uint8_t)(image_size >> 16), (uint8_t)(image_size >> 24),
	};

	f_lseek(hfile, 0);
	if (m1_esp32_rpc_call(M1_ESP32_RPC_SYS_OTA_BEGIN, begin_req, sizeof(begin_req),
	                      response, sizeof(response), &response_len, 5u) != M1_ESP32_RPC_OK)
		return ESP_LOADER_ERROR_FAIL;

	size_t remaining = image_size;
	esp32_update_draw_progress_bar(remaining);
	while (remaining)
	{
		m1_wdt_reset();
		size_t count = m1_fb_read_from_file(hfile, buffer,
			remaining > sizeof(buffer) ? sizeof(buffer) : remaining);
		if (!count)
			break;
		if (m1_esp32_rpc_call(M1_ESP32_RPC_SYS_OTA_DATA, buffer, (uint16_t)count,
		                      response, sizeof(response), &response_len, 10u) != M1_ESP32_RPC_OK)
			break;
		remaining -= count;
		esp32_update_draw_progress_bar(remaining);
	}

	esp_loader_error_t result = remaining ? ESP_LOADER_ERROR_FAIL : ESP_LOADER_SUCCESS;
	if (result == ESP_LOADER_SUCCESS)
	{
		uint8_t reboot = esp32_ota_end_requests_reboot() ? 1u : 0u;
		response_len = 0;
		if (m1_esp32_rpc_call(M1_ESP32_RPC_SYS_OTA_END, &reboot, sizeof(reboot),
		                      response, sizeof(response), &response_len, 10u) != M1_ESP32_RPC_OK)
			result = ESP_LOADER_ERROR_FAIL;
	}
	if (result != ESP_LOADER_SUCCESS)
	{
		response_len = 0;
		(void)m1_esp32_rpc_call(M1_ESP32_RPC_SYS_OTA_ABORT, NULL, 0,
		                        response, sizeof(response), &response_len, 2u);
	}
	return result;
}

/******************************************************************************/
/**
  * @brief
  * @param None
  * @retval None
  */
/******************************************************************************/
static esp_loader_error_t m1_fw_app(FIL *hfile)
{
	GPIO_InitTypeDef GPIO_InitStruct = {0};
	esp_loader_error_t flash_err;
	size_t write_size, count;
    uint8_t buffer[ESP32_IMAGE_CHUNK_SIZE];

	loader_stm32_config_t config = {
		.huart = &huart_esp,
	    .port_io0 = ESP32_IO9_GPIO_Port,
	    .pin_num_io0 = ESP32_IO9_Pin,
	    .port_rst = ESP32_RESET_GPIO_Port,
	    .pin_num_rst = ESP32_RESET_Pin,
	};

	write_size = image_size;
	esp32_update_draw_progress_bar(write_size);

	loader_port_stm32_init(&config);
	esp32_UART_init();

	// Configure the BUTTON_RIGHT to become an output pin
	// This GPIO is shared with the ESP32 boot-mode pin
	GPIO_InitStruct.Pin = ESP32_IO9_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(ESP32_IO9_GPIO_Port, &GPIO_InitStruct);

	HAL_GPIO_WritePin(ESP32_IO9_GPIO_Port, ESP32_IO9_Pin, GPIO_PIN_SET);

	// Flush stale AT response data before ROM bootloader sync
	m1_ringbuffer_reset(&esp32_rb_hdl);

	flash_err = ESP_LOADER_ERROR_FAIL;
	while (connect_to_target(ESP32_UART_HIGH_BAUDRATE)==ESP_LOADER_SUCCESS)
	{
		f_lseek(hfile, 0); // Move file pointer to the beginning of the file
		//write_size = image_size;
		progress_percent_count = 0;
		while ( write_size )
		{
			m1_wdt_reset(); /* Kick IWDG each chunk — flash write + UART can stall */
			flash_err = ESP_LOADER_ERROR_FAIL;
			count = m1_fb_read_from_file(hfile, buffer, ESP32_IMAGE_CHUNK_SIZE);
			if ( !count ) // Read failed?
				break;
			flash_err = m1_fw_flash_binary(buffer, count);
			if ( flash_err != ESP_LOADER_SUCCESS )
				break;
			write_size -= count;
			esp32_update_draw_progress_bar(write_size);
		} // while ( write_size )

		if ( write_size || (flash_err != ESP_LOADER_SUCCESS) )
		{
			break;
		}
		// Last step to verify MD5
		flash_err = m1_fw_flash_binary(NULL, 0);
	    break;
	} // while (connect_to_target(ESP32_UART_BAUDRATE) == ESP_LOADER_SUCCESS)

	// Configure the BUTTON_RIGHT to input again
	GPIO_InitStruct.Pin = ESP32_IO9_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(ESP32_IO9_GPIO_Port, &GPIO_InitStruct);

	return flash_err;
} // static esp_loader_error_t m1_fw_app(FIL *hfile)



/******************************************************************************/
/**
  * @brief
  * @param None
  * @retval None
  */
/******************************************************************************/
static esp_loader_error_t m1_fw_flash_binary(uint8_t *payload, size_t size)
{
    esp_loader_error_t err;
    static size_t written = 0;
    static bool init_done = false;

    if ( !init_done )
    {
        printf("Erasing flash (this may take a while)...\r\n");
        m1_wdt_reset(); /* Kick IWDG before erase — can take 5-20+ seconds */
        err = esp_loader_flash_start(start_address, image_size, ESP32_IMAGE_CHUNK_SIZE);
        if (err != ESP_LOADER_SUCCESS)
        {
            printf("Erasing flash failed with error: %s.\r\n", get_error_string(err));
            if (err == ESP_LOADER_ERROR_INVALID_PARAM)
            {
                printf("If using Secure Download Mode, double check that the specified "
                       "target flash size is correct.\r\n");
            }
            return err;
        } // if (err != ESP_LOADER_SUCCESS)
        printf("Start programming\r\n");
        written = 0;
        init_done = true;
    } // if ( !init_done )

    if ( size )
    {
        err = esp_loader_flash_write(payload, size);
        if (err != ESP_LOADER_SUCCESS)
        {
            printf("\nPacket could not be written! Error %s.\r\n", get_error_string(err));
            return err;
        }

        written += size;

        int progress = (int)(((float)written / image_size) * 100);
        printf("\rProgress: %d %%", progress);

        return ESP_LOADER_SUCCESS;
    };

    printf("\nFinished programming\r\n");
    init_done = false; // reset

#ifdef MD5_ENABLED
    err = esp_loader_flash_verify();
    if (err == ESP_LOADER_ERROR_UNSUPPORTED_FUNC)
    {
        printf("ESP8266 does not support flash verify command.\r\n");
        return err;
    }
    else if (err != ESP_LOADER_SUCCESS)
    {
        printf("MD5 does not match. Error: %s\r\n", get_error_string(err));
        return err;
    }
    printf("Flash verified\r\n");
#endif

    return ESP_LOADER_SUCCESS;
} // static esp_loader_error_t m1_fw_flash_binary(uint8_t *payload, size_t size)



/******************************************************************************/
/**
  * @brief
  * @param None
  * @retval None
  */
/******************************************************************************/
static uint16_t esp32_get_boot_info(uint8_t *boot_msg, uint16_t boot_msg_len, uint16_t *len)
{
	uint16_t scan, run, start, next_start;

	if ( boot_msg==NULL )
		return 0;

	run = 0;
	start = 0;
	next_start = 0;
	while ( run < boot_msg_len )
	{
		if ( boot_msg[run]==ESP32_BOOT_MESSAGE_LF ) // End of line found?
		{
			start = next_start;
			next_start = run + 1;
			for (scan=start; scan<run; scan++)
			{
				if ( boot_msg[scan]==ESP32_BOOT_MESSAGE_SEPARATOR )
					break;
			} // for (k=start; k<run; k++)
			break; // EOL found, let break
		} // if ( boot_msg[run]==ESP32_BOOT_MESSAGE_LF )
		run++;
	} // while ( run < boot_msg_len )

	*len = run + 1; // length of message ended by EOL
	if ( run < boot_msg_len ) // Possible search found?
	{
		if ( scan < run ) // Search found?
			return (scan + 1); // Skip the position of the ESP32_BOOT_MESSAGE_SEPARATOR
	} // if ( run < boot_msg_len )

	return 0;
} // static uint16_t esp32_get_boot_info(uint8_t *boot_msg, uint16_t boot_msg_len, uint16_t *len)








bool esp32_stub_connection_self_test(void)
{
	loader_stm32_config_t config = {
		.huart = &huart_esp,
		.port_io0 = ESP32_IO9_GPIO_Port,
		.pin_num_io0 = ESP32_IO9_Pin,
		.port_rst = ESP32_RESET_GPIO_Port,
		.pin_num_rst = ESP32_RESET_Pin,
	};
	GPIO_InitTypeDef GPIO_InitStruct = {0};
	uint32_t flash_size = 0;
	bool passed = false;

	m1_esp32_rpc_foreground_acquire();
	esp32_UART_deinit();
	loader_port_stm32_init(&config);
	esp32_UART_init();

	GPIO_InitStruct.Pin = ESP32_IO9_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(ESP32_IO9_GPIO_Port, &GPIO_InitStruct);
	HAL_GPIO_WritePin(ESP32_IO9_GPIO_Port, ESP32_IO9_Pin, GPIO_PIN_SET);
	m1_ringbuffer_reset(&esp32_rb_hdl);

	m1_wdt_reset();
	if (connect_to_target_with_stub(ESP32_UART_BAUDRATE, ESP32_UART_BAUDRATE) == ESP_LOADER_SUCCESS)
	{
		m1_wdt_reset();
		passed = esp_loader_flash_detect_size(&flash_size) == ESP_LOADER_SUCCESS && flash_size != 0;
	}

	GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
	HAL_GPIO_Init(ESP32_IO9_GPIO_Port, &GPIO_InitStruct);
	esp_loader_reset_target();
	HAL_Delay(100);
	esp32_UART_change_baudrate(ESP32_UART_BAUDRATE);
	m1_ringbuffer_reset(&esp32_rb_hdl);
	esp32_UART_deinit();
	m1_esp32_rpc_foreground_release();
	xQueueReset(main_q_hdl);

	return passed;
}

/******************************************************************************/
/**
  * @brief  Backup ESP32 flash to SD card.
  *         Connects to ESP32 in download mode, reads 4MB flash, writes to
  *         /esp32_backup.bin on SD card.
  * @param  None
  * @retval None
  */
/******************************************************************************/
void setting_esp32_backup_flash(void)
{
	GPIO_InitTypeDef GPIO_InitStruct = {0};
	esp_loader_error_t err;
	static FIL hfile;
	FRESULT fres;
	uint8_t old_op_mode;
	static uint8_t buffer[ESP32_IMAGE_CHUNK_SIZE];
	uint32_t flash_size = 0; /* Filled in by flash-size detection below */
	uint32_t offset = 0;
	UINT bw;

	m1_esp32_rpc_foreground_acquire();
	old_op_mode = m1_device_stat.op_mode;
	m1_device_stat.op_mode = M1_OPERATION_MODE_FIRMWARE_UPDATE;

	loader_stm32_config_t config = {
		.huart = &huart_esp,
		.port_io0 = ESP32_IO9_GPIO_Port,
		.pin_num_io0 = ESP32_IO9_Pin,
		.port_rst = ESP32_RESET_GPIO_Port,
		.pin_num_rst = ESP32_RESET_Pin,
	};

	/* Set info-box position so m1_info_box_display_draw() places text
	 * at the correct y coordinates (INFO_BOX_Y_POS_ROW_1 = 42). */
	m1_info_box_display_init(true);

	/* Clear info box area and show debug status */
	#define BACKUP_DBG_CLEAR() do { \
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG); \
		u8g2_DrawBox(&m1_u8g2, 0, INFO_BOX_Y_POS_ROW_1 - M1_SUB_MENU_FONT_HEIGHT, 128, 30); \
		u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT); \
	} while(0)

	BACKUP_DBG_CLEAR();
	m1_info_box_display_draw(INFO_BOX_ROW_1, "1:UART deinit");
	m1_u8g2_nextpage();
	HAL_Delay(1000);

	esp32_UART_deinit();

	BACKUP_DBG_CLEAR();
	m1_info_box_display_draw(INFO_BOX_ROW_1, "2:loader init");
	m1_u8g2_nextpage();
	HAL_Delay(1000);

	loader_port_stm32_init(&config);
	esp32_UART_init();

	BACKUP_DBG_CLEAR();
	m1_info_box_display_draw(INFO_BOX_ROW_1, "3:IO9 setup");
	m1_u8g2_nextpage();
	HAL_Delay(1000);

	/* Configure IO9 as output (shared with BUTTON_RIGHT) */
	GPIO_InitStruct.Pin = ESP32_IO9_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(ESP32_IO9_GPIO_Port, &GPIO_InitStruct);
	HAL_GPIO_WritePin(ESP32_IO9_GPIO_Port, ESP32_IO9_Pin, GPIO_PIN_SET);

	BACKUP_DBG_CLEAR();
	m1_info_box_display_draw(INFO_BOX_ROW_1, "4:Connecting+Stub");
	m1_u8g2_nextpage();
	HAL_Delay(1000);

	m1_wdt_reset(); /* Kick IWDG before connect — sync can take several seconds */
	err = connect_to_target_with_stub(ESP32_UART_BAUDRATE, ESP32_UART_BAUDRATE);
	if (err != ESP_LOADER_SUCCESS)
	{
		BACKUP_DBG_CLEAR();
		m1_info_box_display_draw(INFO_BOX_ROW_1, "5:Connect FAIL!");
		m1_u8g2_nextpage();
		HAL_Delay(5000);
		goto backup_cleanup;
	}

	BACKUP_DBG_CLEAR();
	m1_info_box_display_draw(INFO_BOX_ROW_1, "6:Connected OK");
	m1_u8g2_nextpage();
	HAL_Delay(1000);

	/* Open output file on SD card */
	fres = f_open(&hfile, "/esp32_backup.bin", FA_CREATE_ALWAYS | FA_WRITE);
	if (fres != FR_OK)
	{
		uint8_t sdmsg[30];
		sprintf(sdmsg, "SD open err:%d", (int)fres);
		BACKUP_DBG_CLEAR();
		m1_info_box_display_draw(INFO_BOX_ROW_1, sdmsg);
		m1_u8g2_nextpage();
		HAL_Delay(5000);
		goto backup_cleanup;
	}

	/* Clear ring buffer before flash operations */
	m1_ringbuffer_reset(&esp32_rb_hdl);

	/* Detect flash size to confirm connection */
	BACKUP_DBG_CLEAR();
	m1_info_box_display_draw(INFO_BOX_ROW_1, "7:Flash detect..");
	m1_u8g2_nextpage();

	{
		uint32_t detected_size = 0;
		err = esp_loader_flash_detect_size(&detected_size);
		uint8_t dbgmsg[30];
		if (err == ESP_LOADER_SUCCESS)
			sprintf(dbgmsg, "8:Flash=%luMB", detected_size / (1024 * 1024));
		else
			sprintf(dbgmsg, "8:Detect err:%d", (int)err);
		BACKUP_DBG_CLEAR();
		m1_info_box_display_draw(INFO_BOX_ROW_1, dbgmsg);
		m1_u8g2_nextpage();
		HAL_Delay(3000);

		if (err != ESP_LOADER_SUCCESS)
		{
			f_close(&hfile);
			goto backup_cleanup;
		}
		flash_size = detected_size; /* Use actual detected size for read loop */
	}

	image_size = flash_size;
	progress_percent_count = 0;

	while (offset < flash_size)
	{
		m1_wdt_reset(); /* Kick IWDG each chunk — 4MB backup takes minutes */
		uint32_t chunk = ESP32_IMAGE_CHUNK_SIZE;
		if (offset + chunk > flash_size)
			chunk = flash_size - offset;

		err = esp_loader_flash_read(buffer, offset, chunk);
		if (err != ESP_LOADER_SUCCESS)
		{
			uint8_t errmsg[30];
			sprintf(errmsg, "Read err:%d @%luK", (int)err, offset / 1024);
			BACKUP_DBG_CLEAR();
			m1_info_box_display_draw(INFO_BOX_ROW_1, errmsg);
			m1_u8g2_nextpage();
			HAL_Delay(5000);
			f_close(&hfile);
			goto backup_cleanup;
		}

		fres = f_write(&hfile, buffer, chunk, &bw);
		if (fres != FR_OK || bw != chunk)
		{
			uint8_t sdmsg[30];
			sprintf(sdmsg, "SD wr err:%d bw:%lu", (int)fres, (unsigned long)bw);
			BACKUP_DBG_CLEAR();
			m1_info_box_display_draw(INFO_BOX_ROW_1, sdmsg);
			m1_u8g2_nextpage();
			HAL_Delay(5000);
			f_close(&hfile);
			goto backup_cleanup;
		}

		offset += chunk;
		fw_gui_progress_update(flash_size - offset);
	}

	f_close(&hfile);
	{
		uint8_t donemsg[30];
		sprintf(donemsg, "Done! %luKB", offset / 1024);
		BACKUP_DBG_CLEAR();
		m1_info_box_display_draw(INFO_BOX_ROW_1, donemsg);
		m1_u8g2_nextpage();
	}
	HAL_Delay(5000);

	#undef BACKUP_DBG_CLEAR

backup_cleanup:
	/* Restore IO9 to input */
	GPIO_InitStruct.Pin = ESP32_IO9_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(ESP32_IO9_GPIO_Port, &GPIO_InitStruct);

	/* Reset ESP32 back to normal boot */
	esp_loader_reset_target();
	HAL_Delay(100);
	esp32_UART_change_baudrate(ESP32_UART_BAUDRATE);
	m1_ringbuffer_reset(&esp32_rb_hdl);
	esp32_UART_deinit();
	m1_esp32_rpc_foreground_release();

	m1_device_stat.op_mode = old_op_mode;
	xQueueReset(main_q_hdl);
} // void setting_esp32_backup_flash(void)



/******************************************************************************/
/**
  * @brief  Display ESP32 boot info by resetting the ESP32 and reading UART output.
  * @param  None
  * @retval None
  */
/******************************************************************************/
void setting_esp32_check_info(void)
{
	uint8_t line[GUI_DISP_LINE_LEN_MAX + 1];
	uint16_t n, total = 0;
	/* 4KB is more than enough for a few seconds of ESP32 boot output */
	uint16_t buf_size = 4096;
	uint8_t *buf = (uint8_t *)malloc(buf_size);

	/* Set info-box position so m1_info_box_display_draw() places text
	 * at the correct y coordinates (INFO_BOX_Y_POS_ROW_1 = 42). */
	m1_info_box_display_init(true);

	if (!buf)
	{
		m1_info_box_display_draw(INFO_BOX_ROW_1, "malloc failed");
		m1_u8g2_nextpage();
		HAL_Delay(3000);
		return;
	}

	m1_esp32_rpc_foreground_acquire();

	/* Show "Resetting..." */
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
	u8g2_DrawBox(&m1_u8g2, 0, INFO_BOX_Y_POS_ROW_1 - M1_SUB_MENU_FONT_HEIGHT, 128, 40);
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	m1_info_box_display_draw(INFO_BOX_ROW_1, "Resetting ESP32..");
	m1_u8g2_nextpage();

	/* Init UART, reset ESP32, capture boot messages */
	esp32_UART_deinit();
	esp32_UART_init();
	m1_ringbuffer_reset(&esp32_rb_hdl);

	/* Toggle EN pin to reset ESP32 */
	HAL_GPIO_WritePin(ESP32_RESET_GPIO_Port, ESP32_RESET_Pin, GPIO_PIN_RESET);
	HAL_Delay(100);
	HAL_GPIO_WritePin(ESP32_RESET_GPIO_Port, ESP32_RESET_Pin, GPIO_PIN_SET);

	/* Capture all boot output for 6 seconds */
	total = 0;
	for (int wait = 0; wait < 60; wait++)
	{
		HAL_Delay(100);
		n = m1_ringbuffer_read(&esp32_rb_hdl, buf + total, buf_size - 1 - total);
		total += n;
		if (total >= buf_size - 1) break;
	}
	buf[total] = '\0';
	n = total;

	/* Clear display area */
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
	u8g2_DrawBox(&m1_u8g2, 0, INFO_BOX_Y_POS_ROW_1 - M1_SUB_MENU_FONT_HEIGHT, 128, 40);
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);

	if (n == 0)
	{
		m1_info_box_display_draw(INFO_BOX_ROW_1, "No response");
		m1_u8g2_nextpage();
		HAL_Delay(3000);
		goto info_cleanup;
	}

	/* Parse printable lines from boot output.
	 * Skip leading control characters (< 0x20 covers \r and \n). */
	uint16_t line_starts[128];
	uint16_t line_lens[128];
	uint8_t line_count = 0;
	uint16_t i = 0;
	while (i < n && line_count < 128)
	{
		while (i < n && buf[i] < 0x20)
			i++;
		if (i >= n) break;

		uint16_t start = i;
		while (i < n && buf[i] >= 0x20)
			i++;
		line_starts[line_count] = start;
		line_lens[line_count] = i - start;
		line_count++;
	}

	if (line_count == 0)
	{
		m1_info_box_display_draw(INFO_BOX_ROW_1, "No printable data");
		m1_u8g2_nextpage();
		HAL_Delay(3000);
		goto info_cleanup;
	}

	/* Row 1: byte count + line count + first line preview */
	{
		char hdr[GUI_DISP_LINE_LEN_MAX + 1];
		uint16_t flen = line_lens[0];
		if (flen > 12) flen = 12;
		memcpy(line, &buf[line_starts[0]], flen);
		line[flen] = '\0';
		snprintf(hdr, sizeof(hdr), "%d/%dL %s", n, line_count, (char *)line);
		m1_info_box_display_draw(INFO_BOX_ROW_1, hdr);
	}
	/* Row 2: second-to-last line */
	if (line_count >= 2)
	{
		uint8_t li = line_count - 2;
		uint16_t len = line_lens[li];
		if (len > GUI_DISP_LINE_LEN_MAX) len = GUI_DISP_LINE_LEN_MAX;
		memcpy(line, &buf[line_starts[li]], len);
		line[len] = '\0';
		m1_info_box_display_draw(INFO_BOX_ROW_2, (char *)line);
	}
	/* Row 3: last line */
	{
		uint8_t li = line_count - 1;
		uint16_t len = line_lens[li];
		if (len > GUI_DISP_LINE_LEN_MAX) len = GUI_DISP_LINE_LEN_MAX;
		memcpy(line, &buf[line_starts[li]], len);
		line[len] = '\0';
		m1_info_box_display_draw(INFO_BOX_ROW_3, (char *)line);
	}

	m1_u8g2_nextpage();
	HAL_Delay(8000);
info_cleanup:
	free(buf);
	esp32_UART_deinit();
	m1_esp32_rpc_foreground_release();
	xQueueReset(main_q_hdl);
} // void setting_esp32_check_info(void)

