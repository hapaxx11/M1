/* See COPYING.txt for license details. */

/*
*
* m1_cli.c
*
* CLI commands for device testing
*
* M1 Project
*
*/
/*************************** I N C L U D E S **********************************/

#include "main.h"
#include "FreeRTOS.h"
#include "FreeRTOS_CLI.h"
#include "stdbool.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"
#include "m1_cli.h"
#include "m1_virtual_kb.h"
#include "m1_file_browser.h"
#include "m1_sdcard.h"
#include "m1_lp5814.h"
#include "m1_lcd.h"
#include "m1_buzzer.h"
#include "m1_infrared.h"
#include "m1_ir_decode.h"
#include "m1_ir_quick_remote.h"
#include "ir_signal_record.h"
#include "irsnd.h"
#include "m1_sub_ghz_api.h"
#include "m1_sub_ghz.h"
#include "flipper_subghz.h"
#include "subghz_cli_parse.h"
#include "subghz_chat.h"
#include "subghz_keeloq_mfkeys.h"
#include "subghz_raw_decoder.h"
#include "subghz_protocol_registry.h"
#include "m1_sub_ghz_decenc.h"
#include "m1_power_ctl.h"
#include "m1_esp32_hal.h"
#include "m1_esp32_fw_update.h"
#include "m1_esp_hosted_config.h"
#include "m1_gpio.h"
//#include "control.h"
//#include "app_main.h"
#include "spi_master.h"
#include "ctrl_api.h"
#include "esp_app_main.h"
#include "m1_lcd.h"
#include "m1_bq25896.h"
#include "m1_bq27421.h"
#include "m1_fusb302.h"
#include "m1_nfc.h"
#include "app_x-cube-nfcx.h"
#include "nfc_poller.h"
#include "rfal_t2t.h"
#include "nfc_driver.h"
#include "nfc_file.h"
#include "nfc_apdu_cli.h"
#include "nfc_mfu_info.h"
#include "nfc_nfcv_raw.h"
#include "nfc_dump_cli.h"
#include "nfc_scanner.h"
#include "uiView.h"
#include "m1_field_detect.h"
#include "battery.h"
#include "pager_flex4_selftest.h"
#include "lz4_block.h"
#include "m1_rfid.h"
#include "lfrfid.h"
#include "lfrfid_file.h"
#include "rfid_cli_parse.h"
#include "cli_abort.h"

/*************************** D E F I N E S ************************************/

#define M1_LOGDB_TAG	"CLI"

#undef M1_LOG_N
#define M1_LOG_N(tag, format, ...) printf(format, ##__VA_ARGS__)

#define FILE_READWRITE_LEN_MAX		100

#define SDCARD_CLI_DRIVE_PATH		"0:/"

#define INPUT_PARAMS_MAX			5

//************************** C O N S T A N T **********************************/

const osThreadAttr_t cmdLineTask_attributes = {
  .name = "cmdLineTask", // defined in cli_app.c
  .priority = (osPriority_t)TASK_PRIORITY_CLI_HANDLER,
  .stack_size = M1_TASK_STACK_SIZE_4096
};

//************************** S T R U C T U R E S *******************************

/***************************** V A R I A B L E S ******************************/

osThreadId_t cmdLineTaskHandle; // new command line task
FIL m1_cli_file;


/********************* F U N C T I O N   P R O T O T Y P E S ******************/

BaseType_t cmd_m1_mtest(char *pconsole, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params);
void cmd_m1_mtest_basic_system(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_sdcard(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_led(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_lcd(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_infrared(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_power(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_subghz(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_esp32(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_gpio(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
void cmd_m1_mtest_nfc(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type);
static void cli_wait_until_stopped(void);

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

static __attribute__((noinline)) void cmd_m1_unknown_command(void)
{
	printf("unknown\r\n");
}

static __attribute__((noinline)) void cmd_m1_missing_params(char *pconsole)
{
	strcpy(pconsole, "Error: args\r\n");
}

/*============================================================================*/
/*
 * This command runs a specific test based on the command type given in the parameters
 */
/*============================================================================*/
BaseType_t cmd_m1_mtest(char *pconsole, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params)
{
	/* Remove compile time warnings about unused parameters, and check the
	write buffer is not NULL.  NOTE - for simplicity, this example assumes the
	write buffer length is adequate, so does not check for buffer overflows. */
	//(void)pcCommandString; // contains the command string
    //(void)xWriteBufferLen; // contains the length of the write buffer
	int32_t cmd_type, temp32;
	uint8_t i, n_params;
	char *input_params[INPUT_PARAMS_MAX];
	BaseType_t input_params_len[INPUT_PARAMS_MAX];

	if ( num_of_params==0 ) // Help command?
	{
		cmd_m1_mtest_help();
		return pdFALSE;
	} // if ( num_of_params==0 )

    // CLI tests should not run when there's an active running sub-function
	if ( m1_device_stat.op_mode==M1_OPERATION_MODE_SUB_FUNC_RUNNING )
	{
		strcpy(pconsole, "Error: task active\r\n");
		return pdFALSE;
	} // if ( m1_device_stat.op_mode==M1_OPERATION_MODE_SUB_FUNC_RUNNING )

	n_params = (num_of_params <= INPUT_PARAMS_MAX)?num_of_params:INPUT_PARAMS_MAX;

	for (i=0; i<n_params; i++)
	{
	    /* Obtain the name of the source file, and the length of its name, from
	    the command string. The name of the source file is the first parameter. */
		input_params[i] = FreeRTOS_CLIGetParameter
	                        (
	                          /* The command string itself. */
	                          pcCommandString,
	                          /* Return the i parameter, starting from 1. */
	                          i + 1,
	                          /* Store the parameter string length. */
	                          &input_params_len[i]
	                        );
	} // for (i=0; i<n_params; i++)

	for (i=0; i<n_params; i++)
		input_params[i][input_params_len[i]] = 0x00; // Add NULL to the end of string

    // convert the string to a number
    cmd_type = strtol(input_params[0], NULL, 10);
    temp32 = cmd_type/10;
    temp32 *= 10;

    //uint32_t stack_mem = uxTaskGetStackHighWaterMark(xTaskGetCurrentTaskHandle());

	if (n_params < 2 && temp32 >= 0 && temp32 <= 90)
	{
		cmd_m1_mtest_help_group(temp32 / 10);
		return pdFALSE;
	}

	switch (temp32)
	{
		case 0: cmd_m1_mtest_basic_system(pconsole, input_params, n_params, cmd_type); break;
		case 10: cmd_m1_mtest_sdcard(pconsole, input_params, n_params, cmd_type); break;
		case 20: cmd_m1_mtest_led(pconsole, input_params, n_params, cmd_type); break;
		case 30: cmd_m1_mtest_lcd(pconsole, input_params, n_params, cmd_type); break;
		case 40: cmd_m1_mtest_infrared(pconsole, input_params, n_params, cmd_type); break;
		case 50: cmd_m1_mtest_power(pconsole, input_params, n_params, cmd_type); break;
		case 60: cmd_m1_mtest_subghz(pconsole, input_params, n_params, cmd_type); break;
		case 70: cmd_m1_mtest_esp32(pconsole, input_params, n_params, cmd_type); break;
		case 80: cmd_m1_mtest_gpio(pconsole, input_params, n_params, cmd_type); break;
		case 90: cmd_m1_mtest_nfc(pconsole, input_params, n_params, cmd_type); break;
		default: cmd_m1_unknown_command(); break;
	}

    // If return is pdFALSE, then no further strings will be returned.
    // Otherwise, the command was not found.
    // Handled by FreeRTOS_CLIProcessCommand()
    return pdFALSE;

} // BaseType_t cmd_m1_mtest(char *pconsole, size_t xWriteBufferLen, const char *pcCommandString, uint8_t num_of_params)


/*============================================================================*/
/*
 * This command runs tests for basic system
 */
/*============================================================================*/
void cmd_m1_mtest_basic_system(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val;
	uint32_t input2_val;

	switch (cmd_type)
	{
    	case 0:
		M1_LOG_N(M1_LOGDB_TAG, "Not enabled\r\n");
    		break;

    	case 1:
    		if ( n_params < 3 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		input2_val = strtol(input_params[2], NULL, 10);
    		m1_buzzer_set(input1_val, input2_val);

    		break;

    	case 2:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		 // Impossible to change font dynamically!
    		//u8g2_SetFont(&m1_u8g2, U8G2_FONT_SECTION(input_params[1]));
    		break;

    	case 3:
    		if ( n_params < 3 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[2], NULL, 10);
    		u8g2_DrawStr(&m1_u8g2, 0, input1_val, input_params[2]);
    		break;

    	case 4:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		m1_u8g2_firstpage();
    		m1_u8g2_nextpage();
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_basic_system(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)



/*============================================================================*/
/*
 * This command runs tests for sdcard
 */
/*============================================================================*/
void cmd_m1_mtest_sdcard(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	char buffer[FILE_READWRITE_LEN_MAX + 1];
	uint8_t ret;
	uint16_t size;

    buffer[FILE_READWRITE_LEN_MAX] = 0x00; // Add NULL to the end of the string

	switch (cmd_type)
	{
    	case 10:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_sdcard_init_retry() != SD_RET_OK )
    		{
    			break;
    		}
    		ret = m1_fb_dyn_strcat(buffer, 2, "", SDCARD_CLI_DRIVE_PATH, input_params[1]);
    		if ( !ret )
    			break;

    		ret = m1_fb_open_new_file(&m1_cli_file, input_params[1]);
    		if ( ret )
    			strcpy(pconsole, "Error!\r\n");
    		else
    			strcpy(pconsole, "File created successfully!\r\n");
    		break;

    	case 11:
    		if ( m1_sdcard_init_retry() != SD_RET_OK )
    		{
    			break;
    		}
    		ret = m1_fb_close_file(&m1_cli_file);
    		if ( ret )
    			strcpy(pconsole, "Error!\r\n");
    		else
    			strcpy(pconsole, "File closed successfully!\r\n");
    		break;

    	case 12:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_sdcard_init_retry() != SD_RET_OK )
    		{
    			break;
    		}
    		ret = m1_fb_open_file(&m1_cli_file, input_params[1]);
    		if ( ret )
    			strcpy(pconsole, "Error!\r\n");
    		else
    			strcpy(pconsole, "File opened successfully!\r\n");
    		break;

    	case 13:
    		if ( n_params < 3 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_sdcard_init_retry() != SD_RET_OK )
    		{
    			break;
    		}
    		// convert the string to a number
    		size = strtol(input_params[2], NULL, 10);
    		if ( size > FILE_READWRITE_LEN_MAX )
    			size = FILE_READWRITE_LEN_MAX;
    		ret = m1_fb_write_to_file(&m1_cli_file, input_params[1], size);
    		if ( !ret )
    			strcpy(pconsole, "Error!\r\n");
    		else
    			strcpy(pconsole, "Write to file successfully!\r\n");
    		break;

    	case 14:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_sdcard_init_retry() != SD_RET_OK )
    		{
    			break;
    		}
    		// convert the string to a number
    		size = strtol(input_params[1], NULL, 10);
    		if ( size > FILE_READWRITE_LEN_MAX )
    			size = FILE_READWRITE_LEN_MAX;
    		ret = m1_fb_read_from_file(&m1_cli_file, buffer, size);
    		if ( !ret )
    			strcpy(pconsole, "Error!\r\n");
    		else
    			strcpy(pconsole, buffer);
    		break;

    	case 17:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_sdcard_init_retry() != SD_RET_OK )
    		{
    			break;
    		}
    		ret = m1_fb_delete_file(input_params[1]);
    		if ( ret )
    			strcpy(pconsole, "Error!\r\n");
    		else
    			strcpy(pconsole, "File deleted successfully!\r\n");
    		break;

    	case 18:
    		if ( !m1_sd_detected() )
    		{
    			strcpy(pconsole, "Card not detected!\r\n");
    			break;
    		}
    		m1_sdcard_format();
    		if ( m1_sdcard_get_status()==SD_access_OK )
    			strcpy(pconsole, "Format successfully!\r\n");
    		break;

    	case 19:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_sdcard_init_retry() != SD_RET_OK )
    		{
    			break;
    		}
    		FRESULT fres = m1_fb_listing(input_params[1]);
    		if ( fres!=FR_OK )
    			strcpy(pconsole, "Error!\r\n");
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_sdcard(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)


/*============================================================================*/
/*
 * This command runs tests for led
 */
/*============================================================================*/
void cmd_m1_mtest_led(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val, input2_val, input3_val;

	switch (cmd_type)
	{
    	case 20:
    		if ( n_params < 4 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		input2_val = strtol(input_params[2], NULL, 10);
    		input3_val = strtol(input_params[3], NULL, 10);
    		lp5814_fastblink_on_R_G_B(input1_val, input2_val, input3_val);
    		break;

    	case 21:
    		lp5814_all_off_RGB();
    		break;

    	case 22:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		lp5814_led_on_Red(input1_val);
    		break;

    	case 23:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		lp5814_led_on_Green(input1_val);
    		break;

    	case 24:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		lp5814_led_on_Blue(input1_val);
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_led(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)



/*============================================================================*/
/*
 * This command runs tests for lcd
 */
/*============================================================================*/
void cmd_m1_mtest_lcd(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val;

	switch (cmd_type)
	{
    	case 30:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		lp5814_backlight_on(input1_val); // Turn on backlight
    		break;

    	case 31:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		u8g2_SetPowerSave(&m1_u8g2, input1_val);
    		break;

    	case 32:
    		m1_lcd_cleardisplay();
    		break;

    	case 33:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		u8g2_SetContrast(&m1_u8g2, input1_val);
    		break;

    	case 34:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		input1_val &= 0x07; // Regulation Ratio is a 3-bit value
    		input1_val |= 0x20; // 0x2X
    		u8x8_cad_StartTransfer(&m1_u8g2.u8x8);
    		u8x8_cad_SendCmd(&m1_u8g2.u8x8, input1_val);
    		u8x8_cad_EndTransfer(&m1_u8g2.u8x8);
    		break;

    	case 35:
    		u8g2_InitDisplay(&m1_u8g2);
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_lcd(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)


/*============================================================================*/
/*
 * This command runs tests for infrared
 */
/*============================================================================*/
static void cli_subghz_decode_raw(char *pconsole, size_t capacity,
                                  const char *command)
{
	char path[64];
	flipper_subghz_signal_t *signal;
	SubGhzRawDecodeResult results[4];
	uint16_t raw_count;
	uint8_t count;
	size_t used = 0;

	if (!subghz_cli_parse_decode_raw(command, path, sizeof(path)))
	{
		strcpy(pconsole, "Usage: subghz decode_raw [path]\r\n");
		return;
	}
	signal = malloc(sizeof(*signal));
	if (signal == NULL)
	{
		strcpy(pconsole, "Memory error\r\n");
		return;
	}
	if (!flipper_subghz_load(path, signal) || signal->type != FLIPPER_SUBGHZ_TYPE_RAW)
	{
		strcpy(pconsole, "Invalid RAW capture\r\n");
		free(signal);
		return;
	}

	raw_count = signal->raw_count;
	subghz_decenc_init();
	subghz_pulse_handler_reset();
	count = subghz_decode_raw_offline(signal->raw_data, signal->raw_count,
	        signal->frequency, results, 4, subghz_registry_decode_try_fn, NULL);
	free(signal);
	if (count == 0)
	{
		snprintf(pconsole, capacity, "No protocol decoded (%u samples)\r\n",
		         raw_count);
		return;
	}

	for (uint8_t i = 0; i < count && used < capacity; i++)
	{
		int written = snprintf(pconsole + used, capacity - used,
		    "%s: 0x%lX%08lX, %u bits, repeat %u\r\n",
		    subghz_protocol_get_name(results[i].protocol),
		    (unsigned long)(results[i].key >> 32),
		    (unsigned long)results[i].key, results[i].bit_len,
		    results[i].repeat_count);
		if (written < 0 || (size_t)written >= capacity - used)
			break;
		used += (size_t)written;
	}
}

static void cli_subghz_tx_result(char *pconsole, size_t capacity, uint8_t result)
{
	if (result == 0)
		strcpy(pconsole, "TX complete\r\n");
	else
		snprintf(pconsole, capacity, "TX failed: %u\r\n",
		         (unsigned int)result);
}

BaseType_t cmd_subghz(char *pconsole, size_t xWriteBufferLen,
                      const char *pcCommandString, uint8_t num_of_params)
{
	static const char path[] = "0:/SUBGHZ/_cli_tx.sub";
	SubGhzCliTxArgs args;
	uint8_t result;
	(void)num_of_params;

	if (m1_device_stat.op_mode == M1_OPERATION_MODE_SUB_FUNC_RUNNING)
	{
		strcpy(pconsole, "Error: task active\r\n");
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "subghz encrypt_", 15U) == 0)
	{
		char source[64];
		char destination[64];
		uint8_t iv[16];
		if (!subghz_cli_parse_encrypt(pcCommandString, source, sizeof(source),
		                              destination, sizeof(destination), iv))
			strcpy(pconsole, "Usage: subghz encrypt_keeloq|encrypt_raw <in> <out> <16-byte IV>\r\n");
		else
			strcpy(pconsole, keeloq_mfkeys_encrypt_file(source, destination, iv) ?
			                 "Encryption complete\r\n" : "Encryption failed\r\n");
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "subghz chat", 11U) == 0)
	{
		uint32_t frequency;
		const char *message;
		if (!subghz_cli_parse_chat(pcCommandString, &frequency, &message))
			strcpy(pconsole, "Usage: subghz chat [Hz [0 [message]]]\r\n");
		else
			subghz_cli_chat(frequency, message, pconsole, xWriteBufferLen);
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "subghz tx_carrier", 17) == 0 ||
	    strncmp(pcCommandString, "subghz rx_carrier", 17) == 0)
	{
		bool transmit = pcCommandString[7] == 't';
		if (!subghz_cli_parse_carrier(pcCommandString, transmit, &args.frequency))
			strcpy(pconsole, "Usage: subghz tx_carrier|rx_carrier [Hz]\r\n");
		else
			sub_ghz_cli_carrier(args.frequency, transmit, pconsole, xWriteBufferLen);
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "subghz rx_raw", 13) == 0)
	{
		uint32_t frequency;
		if (!subghz_cli_parse_rx_raw(pcCommandString, &frequency))
			strcpy(pconsole, "Usage: subghz rx_raw [Hz]\r\n");
		else
			sub_ghz_cli_rx_raw(frequency, pconsole, xWriteBufferLen);
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "subghz rx", 9) == 0)
	{
		uint32_t frequency;
		if (!subghz_cli_parse_rx(pcCommandString, &frequency))
			strcpy(pconsole, "Usage: subghz rx [Hz [0]]\r\n");
		else
			sub_ghz_cli_rx(frequency, pconsole, xWriteBufferLen);
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "subghz decode_raw", 17) == 0)
	{
		cli_subghz_decode_raw(pconsole, xWriteBufferLen, pcCommandString);
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "subghz tx_from_file", 19) == 0)
	{
		char file_path[64];
		uint32_t repeat;
		if (!subghz_cli_parse_tx_from_file(pcCommandString, file_path,
		        sizeof(file_path), &repeat))
		{
			strcpy(pconsole, "Usage: subghz tx_from_file [path [repeat [0]]]\r\n");
			return pdFALSE;
		}
		result = sub_ghz_replay_file_once(file_path, (uint8_t)repeat);
		cli_subghz_tx_result(pconsole, xWriteBufferLen, result);
		return pdFALSE;
	}
	if (!subghz_cli_parse_tx(pcCommandString, &args))
	{
		strcpy(pconsole, "Usage: subghz tx [key_hex Hz te_us repeat [0]]\r\n");
		return pdFALSE;
	}
	f_mkdir("0:/SUBGHZ");
	if (!flipper_subghz_save_key_repeat(path, args.frequency,
	        "FuriHalSubGhzPresetOok650Async", "Princeton", 24,
	        args.key, args.te, args.repeat))
	{
		strcpy(pconsole, "Unable to create temporary key file!\r\n");
		f_unlink(path);
		return pdFALSE;
	}

	result = sub_ghz_replay_file_once(path, 0);
	f_unlink(path);
	cli_subghz_tx_result(pconsole, xWriteBufferLen, result);
	return pdFALSE;
}

static bool cli_nfc_raw_active;
static nfc_apdu_protocol_t cli_nfc_raw_protocol;

static void cli_nfc_polling_stop(void)
{
	nfc_apdu_session_stop();
	cli_nfc_raw_active = false;
}

static void cli_nfc_apdu_print(const char *label, const uint8_t *data, uint16_t length)
{
	printf("%s", label);
	for (uint16_t i = 0U; i < length; i++)
		printf("%02X", data[i]);
	printf("\r\n");
}

static void cli_nfc_result(char *out, size_t capacity, ReturnCode err, const char *success)
{
	if (err == RFAL_ERR_NONE)
		strcpy(out, success);
	else
	{
		const char *error = err == RFAL_ERR_NOTFOUND ? "No card" :
		                    (err == RFAL_ERR_TIMEOUT ? "Timeout" :
		                    (err == RFAL_ERR_CRC ? "Wrong CRC" : "Internal protocol"));
		snprintf(out, capacity, "Error: \"%s\"\r\n", error);
	}
}

static ReturnCode cli_nfc_apdu_run(const nfc_apdu_cli_request_t *request)
{
	rfalNfcDevice *dev = NULL;
	ReturnCode err;
	bool reuse = request->raw_mode && cli_nfc_raw_active &&
	             cli_nfc_raw_protocol == request->protocol;

	if (cli_nfc_raw_active && !reuse)
		cli_nfc_polling_stop();
	if (!reuse)
	{
		err = nfc_apdu_session_start(request->protocol, request->raw_mode, &dev);
		if (err != RFAL_ERR_NONE)
			goto cleanup;
	}
	else if (!rfalNfcIsDevActivated(rfalNfcGetState()) ||
	         rfalNfcGetActiveDevice(&dev) != RFAL_ERR_NONE || !dev)
	{
		err = RFAL_ERR_NOTFOUND;
		goto cleanup;
	}
	if (request->raw_mode && request->select)
	{
		if (dev->type == RFAL_NFC_LISTEN_TYPE_NFCA || dev->type == RFAL_NFC_LISTEN_TYPE_NFCB ||
		    dev->type == RFAL_NFC_LISTEN_TYPE_NFCF)
		{
			char activation[NFC_NFCB_RAW_ACTIVATION_MAX];
			bool valid;
			if (dev->type == RFAL_NFC_LISTEN_TYPE_NFCA)
				valid = nfc_nfca_raw_format_activation(activation, sizeof(activation),
				                                      dev->nfcid, dev->nfcidLen,
				                                      dev->dev.nfca.sensRes.anticollisionInfo,
				                                      dev->dev.nfca.sensRes.platformInfo,
				                                      dev->dev.nfca.selRes.sak);
			else if (dev->type == RFAL_NFC_LISTEN_TYPE_NFCB)
				valid = nfc_nfcb_raw_format_activation(activation, sizeof(activation), dev->nfcid,
				                                      dev->dev.nfcb.sensbRes.protInfo.BRC,
				                                      dev->dev.nfcb.sensbRes.protInfo.FsciProType,
				                                      dev->dev.nfcb.sensbRes.protInfo.FwiAdcFo);
			else
			{
				uint8_t pmm[8];
				if (dev->dev.nfcf.sensfResLen < RFAL_NFCF_SENSF_RES_LEN_MIN)
				{
					err = RFAL_ERR_PARAM;
					goto cleanup;
				}
				pmm[0] = dev->dev.nfcf.sensfRes.PAD0[0];
				pmm[1] = dev->dev.nfcf.sensfRes.PAD0[1];
				pmm[2] = dev->dev.nfcf.sensfRes.PAD1[0];
				pmm[3] = dev->dev.nfcf.sensfRes.PAD1[1];
				pmm[4] = dev->dev.nfcf.sensfRes.PAD1[2];
				pmm[5] = dev->dev.nfcf.sensfRes.MRTIcheck;
				pmm[6] = dev->dev.nfcf.sensfRes.MRTIupdate;
				pmm[7] = dev->dev.nfcf.sensfRes.PAD2;
				valid = nfc_felica_raw_format_activation(activation, sizeof(activation),
				                                        dev->nfcid, pmm);
			}
			if (!valid)
			{
				err = RFAL_ERR_PARAM;
				goto cleanup;
			}
			printf("%s\r\n", activation);
		}
		else
			cli_nfc_apdu_print("UID: ", dev->nfcid, dev->nfcidLen);
	}

	if (request->mfu_mode == 3U)
	{
		if (dev->type != RFAL_NFC_LISTEN_TYPE_NFCA)
		{
			err = RFAL_ERR_PARAM;
			goto cleanup;
		}
		uint8_t pages[16];
		uint16_t pages_len = 0U;
		err = rfalT2TPollerRead(0U, pages, sizeof(pages), &pages_len);
		if (err != RFAL_ERR_NONE || pages_len < sizeof(pages))
		{
			if (err == RFAL_ERR_NONE) err = RFAL_ERR_PROTO;
			goto cleanup;
		}
		uint8_t version[8];
		uint16_t version_len = 0U;
		if (nfc_poller_get_version(version, sizeof(version), &version_len) != RFAL_ERR_NONE)
			version_len = 0U;
		nfc_mfu_caps_t caps = {.type = "MIFARE Ultralight / NTAG"};
		nfc_mfu_version_capabilities(version, version_len, &caps);
		nfc_poller_mfu_capture_metadata(version, version_len, false);
		nfc_run_ctx_t *ctx = nfc_ctx_get();
		uint8_t counters[3][3] = {{0}};
		uint8_t counter_count = 0U;
		for (uint8_t i = 0U; i < caps.counter_count; i++) {
			uint8_t index = caps.counter_first + i;
			if ((ctx->t2t.metadata_valid & (1U << index)) == 0U) break;
			uint32_t value = ctx->t2t.counters[index];
			counters[i][0] = (uint8_t)value;
			counters[i][1] = (uint8_t)(value >> 8U);
			counters[i][2] = (uint8_t)(value >> 16U);
			counter_count++;
		}
		bool tearing_valid = (ctx->t2t.metadata_valid & 0x38U) != 0U;
		uint16_t signature_len =
			(ctx->t2t.metadata_valid & NFC_MFU_SIGNATURE_VALID) ? 32U : 0U;
		nfc_mfu_info_t info = {
			.type = caps.type, .uid = dev->nfcid, .uid_len = dev->nfcidLen,
			.pages = pages, .pages_len = sizeof(pages),
			.version = version, .version_len = version_len,
			.counters = &counters[0][0],
			.tearing = tearing_valid ? &ctx->t2t.tearing[caps.counter_first] : NULL,
			.signature = ctx->t2t.signature, .signature_len = signature_len,
			.counter_first = caps.counter_first, .counter_count = counter_count,
		};
		char output[1280];
		if (!nfc_mfu_info_format(&info, output, sizeof(output)))
		{
			err = RFAL_ERR_PROTO;
			goto cleanup;
		}
		printf("%s\r\n", output);
		goto cleanup;
	}
	if (request->mfu_mode != 0U)
	{
		if (request->mfu_mode == 2U)
		{
			err = rfalT2TPollerWrite((uint8_t)request->timeout, request->payload[0]);
			if (err == RFAL_ERR_NONE)
			{
				printf("\r\nSuccess\r\nBlock: %lu ", (unsigned long)request->timeout);
				cli_nfc_apdu_print("Data: ", request->payload[0], 4U);
			}
		}
		else
		{
			uint8_t response[16];
			uint16_t response_len = 0U;
			err = rfalT2TPollerRead((uint8_t)request->timeout, response,
			                        sizeof(response), &response_len);
			if (err == RFAL_ERR_NONE && response_len < 4U)
				err = RFAL_ERR_PROTO;
			if (err == RFAL_ERR_NONE)
			{
				printf("\r\nBlock: %lu ", (unsigned long)request->timeout);
				cli_nfc_apdu_print("Data: ", response, 4U);
			}
		}
		goto cleanup;
	}

	uint32_t raw_timeout = request->timeout;
	if (request->raw_mode && request->select && raw_timeout == 0U &&
	    dev->type == RFAL_NFC_LISTEN_TYPE_NFCB)
		raw_timeout = nfc_nfcb_raw_fwt(dev->dev.nfcb.sensbRes.protInfo.FwiAdcFo);
	for (uint8_t i = 0U; i < request->count; i++)
	{
		uint8_t response[NFC_APDU_CLI_PAYLOAD_MAX];
		uint16_t response_len = 0U;
		cli_nfc_apdu_print("\r\nTx: ", request->payload[i], request->length[i]);
		if (request->raw_mode)
			err = nfc_poller_raw_exchange(dev, request->payload[i], request->length[i],
			                              request->append_crc, raw_timeout,
			                              response, sizeof(response), &response_len);
		else
			err = dev->type == RFAL_NFC_LISTEN_TYPE_NFCV ?
			      nfc_poller_nfcv_apdu_exchange(dev, request->payload[i], request->length[i],
			                                   response, sizeof(response), &response_len) :
			      nfc_poller_t4t_apdu_exchange(dev, request->payload[i], request->length[i],
			                                  response, sizeof(response), &response_len);
		if (err != RFAL_ERR_NONE)
		{
			if (request->raw_mode && response_len > 0U)
				cli_nfc_apdu_print("\r\nRx: ", response, response_len);
			goto cleanup;
		}
		if (response_len > 0U)
			cli_nfc_apdu_print("\r\nRx: ", response, response_len);
		m1_wdt_reset();
	}

cleanup:
	if (request->raw_mode && request->keep_field && err == RFAL_ERR_NONE && dev &&
	    rfalNfcGetActiveDevice(&dev) == RFAL_ERR_NONE && dev)
	{
		cli_nfc_raw_active = true;
		cli_nfc_raw_protocol = request->protocol;
		return err;
	}
	cli_nfc_polling_stop();
	return err;
}

static uint16_t cli_nfc_scanner_apdu_probe(const rfalNfcDevice *dev)
{
	static const uint8_t select_ndef[] = {
		0x00, 0xA4, 0x04, 0x00, 0x07, 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01,
	};
	static const uint8_t select_ppse[] = {
		0x00, 0xA4, 0x04, 0x00, 0x0E,
		0x32, 0x50, 0x41, 0x59, 0x2E, 0x53, 0x59,
		0x53, 0x2E, 0x44, 0x44, 0x46, 0x30, 0x31, 0x00,
	};
	static const struct {
		const uint8_t *command;
		uint16_t protocol;
		uint8_t length;
	} probes[] = {
		{select_ndef, NFC_SCANNER_TYPE4_TAG, sizeof(select_ndef)},
		{select_ppse, NFC_SCANNER_EMV, sizeof(select_ppse)},
	};
	uint16_t found = 0U;
	uint8_t response[260];
	for (uint8_t i = 0U; i < 2U; i++) {
		uint16_t rx_len = 0U;
		if (nfc_poller_t4t_apdu_exchange(dev, probes[i].command, probes[i].length,
		                                 response, sizeof(response), &rx_len) == RFAL_ERR_NONE &&
		    nfc_scanner_apdu_success(response, rx_len))
			found |= probes[i].protocol;
		m1_wdt_reset();
	}
	return found;
}

static BaseType_t cli_nfc_parse_run(char *out, size_t capacity, const char *command,
                                    bool (*parse)(const char *, nfc_apdu_cli_request_t *),
                                    const char *usage, const char *success)
{
	nfc_apdu_cli_request_t request;
	if (!parse(command, &request))
	{
		if (cli_nfc_raw_active) cli_nfc_polling_stop();
		strcpy(out, usage);
		return pdFALSE;
	}
	ReturnCode err = cli_nfc_apdu_run(&request);
	cli_nfc_result(out, capacity, err, success);
	return pdFALSE;
}

static void cli_nfc_scanner_print(bool tree, uint16_t protocols)
{
	if (!tree)
	{
		printf("Protocols detected:");
		for (uint8_t i = 0U; i < 15U; i++)
		{
			uint16_t protocol = (uint16_t)(1U << i);
			if ((protocols & protocol) != 0U)
				printf(" %s%s", nfc_scanner_protocol_name(protocol),
				       (protocols & ~((protocol << 1U) - 1U)) != 0U ? "," : "");
		}
		printf("\r\n");
		return;
	}
	printf("Protocols detected: \r\n");
	uint8_t index = 0U;
	for (uint8_t i = 0U; i < 15U; i++)
	{
		uint16_t protocol = (uint16_t)(1U << i);
		if ((protocols & protocol) == 0U)
			continue;
		uint16_t parent = nfc_scanner_protocol_parent(protocol);
		printf("Protocol [%u]: ", (unsigned)++index);
		if (parent != 0U)
			printf("%s -> ", nfc_scanner_protocol_name(parent));
		printf("%s\r\n", nfc_scanner_protocol_name(protocol));
	}
}

static ReturnCode cli_nfc_scanner_run(bool tree)
{
	rfalNfcDevice *dev = NULL;
	ReturnCode err;

	nfc_poller_set_profile(NFC_POLL_PROFILE_NORMAL);
	NFC_Polling_Init();
	if (!isNFCDeviceOk)
	{
		err = RFAL_ERR_NOT_IMPLEMENTED;
		goto cleanup;
	}
	err = nfc_poller_apdu_discovery_start();
	if (err != RFAL_ERR_NONE)
		goto cleanup;

	uint32_t deadline = HAL_GetTick() + 1500U;
	while (!rfalNfcIsDevActivated(rfalNfcGetState()) &&
	       (int32_t)(HAL_GetTick() - deadline) < 0)
	{
		rfalNfcWorker();
		m1_wdt_reset();
		vTaskDelay(1);
	}
	if (rfalNfcIsDevActivated(rfalNfcGetState()) &&
	    rfalNfcGetActiveDevice(&dev) == RFAL_ERR_NONE && dev != NULL)
	{
		uint8_t version[29];
		uint8_t version_len = 0U;
		uint16_t protocols;
		if (dev->type == RFAL_NFC_LISTEN_TYPE_NFCA &&
		    dev->rfInterface == RFAL_NFC_INTERFACE_ISODEP)
			version_len = nfc_poller_nxp_read_version(dev, version, true);
		protocols = nfc_scanner_protocols_ex(dev, version, version_len);
		if ((protocols & (NFC_SCANNER_MF_DESFIRE | NFC_SCANNER_NTAG4XX)) == 0U &&
		    dev->type == RFAL_NFC_LISTEN_TYPE_NFCA &&
		    dev->rfInterface == RFAL_NFC_INTERFACE_ISODEP)
			protocols |= cli_nfc_scanner_apdu_probe(dev);
		cli_nfc_scanner_print(tree, protocols);
	}
	else
		cli_nfc_scanner_print(tree, 0U);

cleanup:
	NFC_Polling_DeInit();
	HAL_GPIO_WritePin(EN_EXT_5V_GPIO_Port, EN_EXT_5V_Pin, GPIO_PIN_RESET);
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	return err;
}

typedef enum {
	CLI_NFC_DUMP_SAVED = 0,
	CLI_NFC_DUMP_NO_CARD,
	CLI_NFC_DUMP_WRONG_PROTOCOL,
	CLI_NFC_DUMP_FILE_ERROR,
} cli_nfc_dump_result_t;

static bool cli_nfc_dump_path(const nfc_dump_cli_request_t *request, char path[NFC_DUMP_CLI_PATH_MAX])
{
	FILINFO info;
	if (request->path[0] != '\0')
	{
		strcpy(path, request->path);
		return f_stat(path, &info) == FR_NO_FILE;
	}
	if (f_mkdir("0:/NFC") != FR_OK && f_stat("0:/NFC", &info) != FR_OK)
		return false;
	for (uint16_t i = 0U; i < 1000U; i++)
	{
		snprintf(path, NFC_DUMP_CLI_PATH_MAX, "0:/NFC/dump-%03u.nfc", (unsigned)i);
		FRESULT result = f_stat(path, &info);
		if (result == FR_NO_FILE)
			return true;
		if (result != FR_OK)
			return false;
	}
	return false;
}

static cli_nfc_dump_result_t cli_nfc_dump_run(const nfc_dump_cli_request_t *request,
                                              char path[NFC_DUMP_CLI_PATH_MAX])
{
	if (!cli_nfc_dump_path(request, path))
		return CLI_NFC_DUMP_FILE_ERROR;
	nfc_poller_set_profile(nfc_dump_protocol_is_nfca(request->protocol) ?
	                       NFC_POLL_PROFILE_FAST_A : NFC_POLL_PROFILE_NORMAL);
	if (request->key_len == 4U)
		nfc_ctx_set_manual_pwd(request->key);
	else if (request->key_len == 16U)
		nfc_ctx_set_auth_key(request->key, NFC_AUTH_KEY_ULC);
	bool read_complete = nfc_read_sync(request->timeout_ms);
	if (request->key_len == 4U)
		nfc_ctx_clear_manual_pwd();
	else if (request->key_len == 16U)
		nfc_ctx_clear_auth_key();
	nfc_poller_set_profile(NFC_POLL_PROFILE_NORMAL);
	if (!read_complete)
		return CLI_NFC_DUMP_NO_CARD;
	const nfc_run_ctx_t *ctx = nfc_ctx_get();
	if (!nfc_dump_protocol_matches(request->protocol, ctx->head.tech, ctx->head.family,
	                               ctx->head.a.atqa[0], ctx->head.a.sak,
	                               ctx->head.tech == M1NFC_TECH_A ? ctx->head.a.ats_len > 0U :
	                                                                ctx->head.b.is_iso_dep,
	                               ctx->head.a.ats, ctx->head.a.ats_len,
	                               ctx->head.uid, ctx->head.uid_len))
		return CLI_NFC_DUMP_WRONG_PROTOCOL;
	return nfc_profile_save_new(path, ctx) ?
	       CLI_NFC_DUMP_SAVED : CLI_NFC_DUMP_FILE_ERROR;
}

BaseType_t cmd_nfc(char *pconsole, size_t xWriteBufferLen,
                   const char *pcCommandString, uint8_t num_of_params)
{
	(void)num_of_params;
	if (m1_device_stat.op_mode == M1_OPERATION_MODE_SUB_FUNC_RUNNING)
	{
		strcpy(pconsole, "Error: task active\r\n");
		return pdFALSE;
	}
	if (cli_nfc_raw_active && strncmp(pcCommandString, "nfc raw", 7) != 0)
		cli_nfc_polling_stop();
	if (strncmp(pcCommandString, "nfc scanner", 11) == 0)
	{
		bool tree = strcmp(pcCommandString, "nfc scanner -t") == 0 ||
		            strcmp(pcCommandString, "nfc scanner --tree") == 0;
		if (!tree && strcmp(pcCommandString, "nfc scanner") != 0)
		{
			strcpy(pconsole, "Usage: nfc scanner [-t|--tree]\r\n");
			return pdFALSE;
		}
		if (cli_nfc_scanner_run(tree) == RFAL_ERR_NONE)
			pconsole[0] = '\0';
		else
			strcpy(pconsole, "NFC scanner unavailable\r\n");
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "nfc raw", 7) == 0)
		return cli_nfc_parse_run(pconsole, xWriteBufferLen, pcCommandString,
		                         nfc_raw_cli_parse,
		                         "Usage: nfc raw -p 14a|iso14a|14b|iso14b|15|felica [-c] [-s] [-k] [-t <fc>] -d <hex>\r\n",
		                         "NFC raw complete\r\n");
	if (strncmp(pcCommandString, "nfc dump", 8) == 0)
	{
		nfc_dump_cli_request_t request;
		char path[NFC_DUMP_CLI_PATH_MAX];
		if (!nfc_dump_cli_parse(pcCommandString, &request))
		{
			strcpy(pconsole, "Usage: nfc dump [-p <protocol>] [-f <path>] [-t <timeout_ms>] [-k <hex>]\r\n");
			return pdFALSE;
		}
		switch (cli_nfc_dump_run(&request, path))
		{
		case CLI_NFC_DUMP_SAVED:
			snprintf(pconsole, xWriteBufferLen, "Dump saved to '%s'\r\n", path);
			break;
		case CLI_NFC_DUMP_NO_CARD:
			strcpy(pconsole, "Error: card not present\r\n");
			break;
		case CLI_NFC_DUMP_WRONG_PROTOCOL:
			strcpy(pconsole, "Error: protocol\r\n");
			break;
		default:
			strcpy(pconsole, "Error: save/path\r\n");
			break;
		}
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "nfc mfu ", 8) == 0)
		return cli_nfc_parse_run(pconsole, xWriteBufferLen, pcCommandString,
		                         nfc_mfu_cli_parse,
		                         "Usage: nfc mfu info | nfc mfu rdbl -b <block> | nfc mfu wrbl -b <block> -d <8 hex>\r\n",
		                         "NFC MFU complete\r\n");
	if (strncmp(pcCommandString, "nfc apdu", 8) == 0)
		return cli_nfc_parse_run(pconsole, xWriteBufferLen, pcCommandString,
		                         nfc_apdu_cli_parse,
		                         "Usage: nfc apdu [-p 4a|4b|15] -d <hex> [hex ...]\r\n",
		                         "NFC APDU complete\r\n");
	if (strncmp(pcCommandString, "nfc emulate ", 12) == 0)
	{
		char path[128];
		if (!nfc_emulate_cli_parse(pcCommandString, path, sizeof(path)))
		{
			strcpy(pconsole, "Usage: nfc emulate [-f] <path>\r\n");
			return pdFALSE;
		}
		if (!nfc_rpc_load(path) || !nfc_rpc_emulate_start())
		{
			nfc_rpc_stop();
			strcpy(pconsole, "NFC emulation failed\r\n");
			return pdFALSE;
		}
		cli_wait_until_stopped();
		nfc_rpc_stop();
		strcpy(pconsole, "Emulation complete\r\n");
		return pdFALSE;
	}
	if (strcmp(pcCommandString, "nfc field") != 0)
	{
		strcpy(pconsole, "Usage: nfc field | scanner | emulate [-f] <path> | dump | mfu | raw | apdu\r\n");
		return pdFALSE;
	}
	if (m1_field_detect_start() != 0)
	{
		m1_field_detect_stop();
		strcpy(pconsole, "NFC field detector unavailable\r\n");
		return pdFALSE;
	}
	snprintf(pconsole, xWriteBufferLen, "NFC field: %s\r\n",
	         m1_field_detect_nfc() ? "present" : "absent");
	m1_field_detect_stop();
	return pdFALSE;
}

static bool cli_rfid_load_key(const char *args)
{
	char protocol[RFID_CLI_PROTOCOL_MAX];
	uint8_t data[RFID_CLI_DATA_MAX];
	uint8_t data_len;
	if (!rfid_cli_parse_key_args(args, protocol, sizeof(protocol),
	        data, sizeof(data), &data_len))
		return false;
	LFRFIDProtocol protocol_id = lfrfid_get_protocol_by_name(protocol);
	return protocol_id != PROTOCOL_NO && rfid_rpc_set_key(protocol_id, data, data_len);
}

static void cli_wait_until_stopped(void)
{
	S_M1_Main_Q_t q_item;
	cli_abort_clear();
	while (!cli_abort_take())
	{
		m1_wdt_reset();
		if (xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(50)) == pdTRUE &&
		    q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			S_M1_Buttons_Status buttons;
			if (xQueueReceive(button_events_q_hdl, &buttons, 0) == pdTRUE &&
			    buttons.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				break;
		}
	}
	cli_abort_clear();
}

static __attribute__((noinline)) bool cli_rfid_emulate_wait(void)
{
	bool ok = rfid_rpc_emulate_start();
	if (ok) cli_wait_until_stopped();
	rfid_rpc_stop();
	return ok;
}

BaseType_t cmd_rfid(char *pconsole, size_t xWriteBufferLen,
                    const char *pcCommandString, uint8_t num_of_params)
{
	static const char usage[] = "Usage: rfid read|write|emulate|raw_read|raw_emulate|raw_analyze <args>\r\n";
	(void)num_of_params;
	if (m1_device_stat.op_mode == M1_OPERATION_MODE_SUB_FUNC_RUNNING)
	{
		strcpy(pconsole, "Error: task active\r\n");
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "rfid read", 9U) == 0)
	{
		lfrfid_read_mode_t mode;
		if (!rfid_cli_parse_read(pcCommandString, &mode))
		{
			strcpy(pconsole, usage);
			return pdFALSE;
		}
		uint8_t result[RFID_CLI_DATA_MAX + 2U];
		int length = rfid_cli_read((uint8_t)mode, result, sizeof(result));
		if (length <= 0)
		{
			strcpy(pconsole, length == 0 ? "No card\r\n" : "Read busy\r\n");
			return pdFALSE;
		}
		const char *name = protocol_get_name(result[0]);
		printf("%s ", name ? name : "Unknown");
		for (uint8_t i = 0U; i < result[1]; i++) printf("%02X", result[i + 2U]);
		printf("\r\n");
		pconsole[0] = '\0';
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "rfid raw_analyze ", 17U) == 0)
	{
		char path[RFID_CLI_PATH_MAX];
		if (!rfid_cli_parse_path_args(pcCommandString + 17U, path, sizeof(path)))
		{
			strcpy(pconsole, usage);
			return pdFALSE;
		}
		if (!rfid_raw_analyze_path(path)) strcpy(pconsole, "RAW analysis failed\r\n");
		else pconsole[0] = '\0';
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "rfid raw_read ", 14U) == 0)
	{
		bool psk;
		char path[RFID_CLI_PATH_MAX];
		bool ok = rfid_cli_parse_raw_read_args(pcCommandString + 14U, &psk,
		                                      path, sizeof(path)) &&
		          rfid_raw_capture_path(path, psk);
		strcpy(pconsole, ok ? "RAW capture saved\r\n" : "RAW capture failed\r\n");
		return pdFALSE;
	}
	bool raw = strncmp(pcCommandString, "rfid raw_emulate ", 17U) == 0;
	bool write = strncmp(pcCommandString, "rfid write ", 11U) == 0;
	if (raw || write || strncmp(pcCommandString, "rfid emulate ", 13U) == 0)
	{
		bool ok;
		if (raw)
		{
			char path[RFID_CLI_PATH_MAX];
			ok = rfid_cli_parse_path_args(pcCommandString + 17U, path, sizeof(path)) &&
			     rfid_rpc_load(path);
		}
		else
			ok = cli_rfid_load_key(pcCommandString + (write ? 11U : 13U));
		if (ok)
		{
			if (write)
			{
				ok = rfid_cli_write();
				rfid_rpc_stop();
			}
			else
				ok = cli_rfid_emulate_wait();
		}
		snprintf(pconsole, xWriteBufferLen, "%s %s\r\n", write ? "Write" : "Emulation",
		         ok ? "complete" : "failed");
		return pdFALSE;
	}
	strcpy(pconsole, usage);
	return pdFALSE;
}

static void cli_ir_rx(bool raw)
{
	S_M1_Main_Q_t q;
	cli_abort_clear();

	infrared_decode_sys_init();
	if (!raw) irmp_init();
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	printf("Receiving INFRARED... Ctrl+C or BACK to stop\r\n");
	while (!cli_abort_take())
	{
		m1_wdt_reset();
		if (xQueueReceive(main_q_hdl, &q, pdMS_TO_TICKS(50)) != pdTRUE)
			continue;
		if (q.q_evt_type == Q_EVENT_KEYPAD)
		{
			S_M1_Buttons_Status buttons;
			if (xQueueReceive(button_events_q_hdl, &buttons, 0) == pdTRUE &&
			    buttons.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				break;
			continue;
		}
		if (q.q_evt_type != Q_EVENT_IRRED_RX)
			continue;
		if (raw)
		{
			printf("%lu ", (unsigned long)q.q_data.ir_rx_data.ir_edge_te);
			continue;
		}
		IRMP_DATA data;
		irmp_data_sampler(q.q_data.ir_rx_data.ir_edge_te, q.q_data.ir_rx_data.ir_edge_dir);
		if (irmp_get_data(&data))
			printf("%s, A:0x%04X, C:0x%04X\r\n", irmp_protocol_names[data.protocol],
			       data.address, data.command);
	}
	infrared_decode_sys_deinit();
	xQueueReset(main_q_hdl);
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

BaseType_t cmd_ir(char *pconsole, size_t xWriteBufferLen,
                  const char *pcCommandString, uint8_t num_of_params)
{
	bool transmitted;
	(void)xWriteBufferLen;
	(void)num_of_params;

	if (m1_device_stat.op_mode == M1_OPERATION_MODE_SUB_FUNC_RUNNING)
	{
		strcpy(pconsole, "Error: task active\r\n");
		return pdFALSE;
	}
	if (strncmp(pcCommandString, "ir decode", 9) == 0)
	{
		ir_cli_decode_request_t request;
		if (!ir_cli_parse_decode(pcCommandString, &request))
		{
			strcpy(pconsole, "Usage: ir decode <input> [output]\r\n");
			return pdFALSE;
		}
		strcpy(pconsole, m1_ir_decode_file(request.input, request.output) ?
		       "File successfully decoded.\r\n" : "Decode failed.\r\n");
		return pdFALSE;
	}
	bool raw_rx;
	if (ir_cli_parse_rx(pcCommandString, &raw_rx))
	{
		cli_ir_rx(raw_rx);
		return pdFALSE;
	}
	bool universal_list;
	char universal_remote[16];
	char universal_signal[32];
	if (ir_cli_parse_universal(pcCommandString, &universal_list,
	        universal_remote, sizeof(universal_remote),
	        universal_signal, sizeof(universal_signal)))
	{
		char path[80];
		if (universal_list)
		{
			snprintf(path, sizeof(path), "0:/IR/Universal/%s.ir", universal_remote);
			if (!ir_quick_remote_cli_list(path)) strcpy(pconsole, "Invalid universal name\r\n");
			return pdFALSE;
		}
		snprintf(path, sizeof(path), "0:/IR/Universal/%s/%s.ir",
		         universal_remote, universal_signal);
		transmitted = m1_ir_universal_send_file_all(path);
	}
	else if (strncmp(pcCommandString, "ir universal", 12) == 0)
	{
		strcpy(pconsole, "Usage: ir universal [list] <remote> [signal]\r\n");
		return pdFALSE;
	}
	else if (strncmp(pcCommandString, "ir tx RAW ", 10) == 0)
	{
		flipper_ir_signal_t signal = {
			.type = FLIPPER_IR_SIGNAL_RAW,
			.valid = true,
		};
		uint8_t duty_percent;

		if (!ir_cli_parse_raw_tx(pcCommandString, &signal.raw.frequency,
		        &duty_percent, signal.raw.samples, FLIPPER_IR_RAW_MAX_SAMPLES,
		        &signal.raw.sample_count))
		{
			strcpy(pconsole, "Usage: ir tx <protocol> <address> <command> | "
			       "ir tx RAW F:<Hz> DC:<%> <samples...>\r\n");
			return pdFALSE;
		}
		signal.raw.duty_cycle = (float)duty_percent / 100.0f;
		transmitted = infrared_send_raw_signal(&signal);
	}
	else
	{
		IRMP_DATA signal;

		if (!ir_cli_parse_tx(pcCommandString, &signal))
		{
			strcpy(pconsole, "Usage: ir tx <protocol> <address> <command> | "
			       "ir tx RAW F:<Hz> DC:<%> <samples...>\r\n");
			return pdFALSE;
		}
		transmitted = infrared_send_parsed_signal(&signal);
	}

	strcpy(pconsole, transmitted ?
	       "Transmit completed!\r\n" : "Transmit failed or cancelled!\r\n");
	return pdFALSE;
}

void cmd_m1_mtest_infrared(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val, input2_val, input3_val, input4_val;
	IRMP_DATA irmp_data;

	switch (cmd_type)
	{
    	case 40:
    		if ( n_params < 5 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10); // protocol
    		input2_val = strtol(input_params[2], NULL, 10); // address
    		input3_val = strtol(input_params[3], NULL, 10); // command
    		input4_val = strtol(input_params[4], NULL, 10); // repeat

    		irmp_data.protocol = input1_val;
    		irmp_data.address  = input2_val;
    		irmp_data.command  = input3_val;
    		irmp_data.flags    = input4_val;

			strcpy(pconsole, infrared_send_parsed_signal(&irmp_data) ?
			       "Transmit completed!\r\n" : "Transmit failed or cancelled!\r\n");
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_infrared(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)

/*============================================================================*/
/*
 * This command runs tests for power
 */
/*============================================================================*/
void cmd_m1_mtest_power(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint8_t 		reg = 0xff;
	int				res = -1;
	if (n_params >=3)
		reg = (uint8_t)atoi(input_params[2]);
	switch (cmd_type)
	{
    	case 50:
    		m1_power_down();
    		break;

    	case 51:
    		power_reboot();
    		break;

    	case 52: // Read Register
    		if (reg != 0xff) { // Read Register
			M1_LOG_N(M1_LOGDB_TAG, "Read");
				if (strcmp(input_params[1], "bc") == 0) {			// Battery Charger
					M1_LOG_N(M1_LOGDB_TAG, "(Charger)\r\n");
					res = bq_readRegister(reg);
				} else if (strcmp(input_params[1], "pd") == 0) {	// USB-PD
					M1_LOG_N(M1_LOGDB_TAG, "(USB-PD)\r\n");
					res = pd_readRegister(reg);
				}
    		} else {	// Show Status
			M1_LOG_N(M1_LOGDB_TAG, "Status ");
    			if (strcmp(input_params[1], "bc") == 0) {			// Battery Charger
					M1_LOG_N(M1_LOGDB_TAG, "(Charger)\r\n");
					bq_cli_status();
				} else if (strcmp(input_params[1], "pd") == 0) {	// USB-PD
					M1_LOG_N(M1_LOGDB_TAG, "(USB-PD)\r\n");
					pd_cli_status();
				}
    		}
    		break;

    	case 59:
    		S_M1_Power_Status_t SystemPowerStatus;
    		battery_power_status_get(&SystemPowerStatus);

    		//get_power_status();
		M1_LOG_N(M1_LOGDB_TAG, "level: %u%%\r\n", SystemPowerStatus.battery_level);
		M1_LOG_N(M1_LOGDB_TAG, "temp: %uC\r\n", SystemPowerStatus.battery_temp);
		M1_LOG_N(M1_LOGDB_TAG, "heath: %u%%\r\n", SystemPowerStatus.battery_health);
            if (SystemPowerStatus.stat==0)
            {
			M1_LOG_N(M1_LOGDB_TAG, "consumption: %dmA\r\n", SystemPowerStatus.consumption_current);
            }
            else
            {
			M1_LOG_N(M1_LOGDB_TAG, "charge current: %umA\r\n", SystemPowerStatus.charge_current);
    		}
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_power(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)


/*============================================================================*/
/*
 * This command runs tests for Sub-GHz
 */
/*============================================================================*/
void cmd_m1_mtest_subghz(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val;
	int16_t rssi;
	S_M1_SubGHz_Band freq;
	uint8_t mod_type;
	struct si446x_reply_REQUEST_DEVICE_STATE_map *pdevstate;
	struct si446x_reply_GET_MODEM_STATUS_map *pmodemstat;

	switch (cmd_type)
	{
    	case 60:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);

    		switch(input1_val)
    		{
    			case 310:
    			case 315:
    			case 345:
    			case 390:
    			case 433:
    			//case 433.92:
    				freq = input1_val;
    				mod_type = MODEM_MOD_TYPE_OOK;
    				break;

    			case 915:
    				freq = input1_val;
    				mod_type = MODEM_MOD_TYPE_FSK;
    				break;

    			case 0:
    			    freq = SUB_GHZ_BAND_EOL;
    			    mod_type = MODEM_MOD_TYPE_FSK;
    			    break;

    			default:
    				freq = SUB_GHZ_BAND_EOL;
    				mod_type = MODEM_MOD_TYPE_FSK;
    				break;
    		} // switch(input1_val)

    		if ( freq==SUB_GHZ_BAND_EOL )
    		{
			M1_LOG_N(M1_LOGDB_TAG, "Unknown frequency; default config\r\n");
    		} // if ( freq==RADIO_FRONTEND_NW_UNKNOWN )

    		radio_init_rx_tx(freq, mod_type, true);

    		// Put the radio in sleep mode
    		SI446x_Change_State(SI446X_CMD_CHANGE_STATE_ARG_NEXT_STATE1_NEW_STATE_ENUM_SLEEP);
    		radio_set_antenna_mode(RADIO_ANTENNA_MODE_ISOLATED);
    		struct si446x_reply_PART_INFO_map *pinfo = SI446x_PartInfo();
    		sprintf(pconsole, "Init OK.\r\nPart %d Rev. %d Rom ID %d\r\n", pinfo->PART, pinfo->CHIPREV, pinfo->ROMID);
    		break;

    	case 61:
// Check for init status ready before executing...
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		radio_set_antenna_mode(RADIO_ANTENNA_MODE_TX);
    		SI446x_Start_Tx_CW(input1_val, MODEM_MOD_TYPE_CW);
    		break;

    	case 62:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		input1_val &= 0xFF;
    		SI446x_Set_Tx_Power(input1_val);
    		break;

    	case 63:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		// Put the radio in Rx mode
    		SI446x_Start_Rx(input1_val);
    		radio_set_antenna_mode(RADIO_ANTENNA_MODE_RX);
    		break;

    	case 64:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		SI446x_Select_Frontend(input1_val);
    		break;

        case 65:
            if (n_params < 2)
            {
                strcpy(pconsole, "Error: baud 3200/6400\r\n");
                break;
            }
            input1_val = strtol(input_params[1], NULL, 10);
            if (pager_flex4_loopback_selftest((uint16_t)input1_val))
                sprintf(pconsole, "FLEX4 LOOPBACK OK %lu\r\n", (unsigned long)input1_val);
            else
                strcpy(pconsole, "FLEX4 LOOPBACK FAILED\r\n");
            break;

    	case 68:
			pmodemstat = SI446x_Get_ModemStatus(0x00);
			// RF_Input_Level_dBm = (RSSI_value / 2) â€“ MODEM_RSSI_COMP â€“ 70
			// MODEM_RSSI_COMP = 0x40 = 64d is appropriate for most applications.
			rssi = pmodemstat->CURR_RSSI/2;
			rssi -= (0x40 + 70);
		M1_LOG_N(M1_LOGDB_TAG, "RSSI: %ddBm\r\n", rssi);
    		break;

    	case 69:
    		pdevstate = SI446x_Request_DeviceState();
		M1_LOG_N(M1_LOGDB_TAG, "State: %d Channel: %d\r\n", pdevstate->CURR_STATE, pdevstate->CURRENT_CHANNEL);
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_subghz(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)



/*============================================================================*/
/*
 * This command runs tests for ESP32
 */
/*============================================================================*/
void cmd_m1_mtest_esp32(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val;
	ctrl_cmd_t app_req = CTRL_CMD_DEFAULT_REQ();

	switch (cmd_type)
	{
    	case 70:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		//size_t free_heap = xPortGetFreeHeapSize();
    		if ( !m1_esp32_get_init_status() )
    		{
    			m1_esp32_init();
    		}
    		break;

    	case 71:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_esp32_get_init_status() )
    		{
    			if ( !get_esp32_main_init_status() )
    				esp32_main_init();
    			if ( get_esp32_ready_status() )
    				test_get_available_wifi();
    			else
    				strcpy(pconsole, "ESP32 not ready!\r\n");
    		} // if ( m1_esp32_get_init_status() )
    		else
    		{
    			strcpy(pconsole, "ESP32 not init!\r\n");
    		}
    		break;

    	case 72:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		if ( m1_esp32_get_init_status() )
    		{
    			if ( !get_esp32_main_init_status() )
    				esp32_main_init();
    			strcat(input_params[1], "\r\n");
    			{
    				static char at_resp[512];
    				uint8_t at_ret = spi_AT_send_recv(input_params[1], at_resp, sizeof(at_resp), 10);
    				if (at_ret == SUCCESS)
    				{
    					/* Truncate to fit CLI buffer */
    					snprintf(pconsole, 190, "SPI_AT> %s", at_resp);
    				}
    				else
    				{
    					snprintf(pconsole, 190, "SPI_AT err=%d: %s", at_ret, at_resp);
    				}
    			}
    		} // if ( m1_esp32_get_init_status() )
    		else
    		{
    			strcpy(pconsole, "ESP32 not init!\r\n");
    		}
    		break;

        case 73:
            strcpy(pconsole, lz4_block_self_test() ?
                   "ESP32 stub LZ4: PASS\r\n" : "ESP32 stub LZ4: FAIL\r\n");
            break;

        case 74:
            strcpy(pconsole, esp32_stub_connection_self_test() ?
                   "ESP32 stub upload: PASS\r\n" : "ESP32 stub upload: FAIL\r\n");
            break;

    	case 78:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		esp32_disable();
    		HAL_Delay(100);
    		esp32_enable();
    		break;

    	case 79:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		m1_esp32_deinit();
    		esp32_enable();
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_esp32(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)



/*============================================================================*/
/*
 * This command runs tests for GPIO
 */
/*============================================================================*/
void cmd_m1_mtest_gpio(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val;
	int16_t rssi;
	uint8_t mode_type;

	switch (cmd_type)
	{
    	case 80:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		ext_power_3V_set(input1_val);
    		break;

    	case 81:
    		if ( n_params < 2 )
    		{
			cmd_m1_missing_params(pconsole);
    			break;
    		}
    		// convert the string to a number
    		input1_val = strtol(input_params[1], NULL, 10);
    		ext_power_5V_set(input1_val);
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_gpio(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)


/*============================================================================*/
/*
 * This command runs tests for NFC
 */
/*============================================================================*/
void cmd_m1_mtest_nfc(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
{
	uint32_t input1_val;
	int16_t rssi;
	uint8_t mode_type;


	switch (cmd_type)
	{
		case 90:
    		break;

    	default:
		cmd_m1_unknown_command();
    		break;
	} // switch (cmd_type)
} // void cmd_m1_mtest_nfc(char *pconsole, char *input_params[], uint8_t n_params, uint8_t cmd_type)
