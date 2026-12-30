/* See COPYING.txt for license details. */

/*
*
*  m1_infrared.c
*
*  M1 Infrared functions
*
* M1 Project
*
*/

/*************************** I N C L U D E S **********************************/

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "stm32h5xx_hal.h"
#include "main.h"
#include "m1_infrared.h"
#include "m1_compile_cfg.h"
#include "m1_display.h"
#include "m1_lcd.h"
#include "m1_button_bar.h"
#include "m1_buzzer.h"
#include "irmp.h"
#include "irsnd.h"
#include "m1_system.h"
#include "m1_gpio.h"
#include "m1_rpc.h"
#include "m1_wdt_hw.h"
#include "ff.h"

#ifdef M1_APP_FILE_IMPORT_ENABLE
#include "m1_ir_universal.h"
#include "flipper_ir.h"
#include "flipper_file.h"
#endif


/*************************** D E F I N E S ************************************/

#ifdef M1_APP_FILE_IMPORT_ENABLE
#define IR_LEARNED_FOLDER     "0:/IR/Learned"
#define IR_LEARNED_PREFIX     "remote_"
#define IR_LEARNED_MAX_NUM    999
#endif

//************************** S T R U C T U R E S *******************************

/***************************** V A R I A B L E S ******************************/

TIM_HandleTypeDef   Timerhdl_IrCarrier;
TIM_HandleTypeDef   Timerhdl_IrTx;
TIM_HandleTypeDef   Timerhdl_IrRx;
IRMP_DATA 			irmp_data;

volatile S_M1_IR_Det IrRx_Edge_Det; // Flag for first falling edge detected

/* External-IR TX path latched at encode init from m1_ir_ext_on, used by deinit. */
static uint8_t   s_ir_encode_ext = 0;

volatile uint8_t ir_ota_data_tx_active;
uint16_t ir_ota_data_tx_len;
volatile uint16_t ir_ota_data_tx_counter;
uint16_t *pir_ota_data_tx_buffer;
static TimerHandle_t ir_tx_timer_hdl = NULL;

/* Shared OTA buffer for raw IR transmission (used by universal + custom). */
static uint16_t s_ir_raw_ota_buffer[FLIPPER_IR_RAW_MAX_SAMPLES];

static IRMP_DATA 			irmp_loopback_data;
static uint8_t				new_remote_learned;
static char *s_ir_rpc_path;
static flipper_ir_signal_t *s_ir_rpc_signal;
static bool s_ir_rpc_sending;
static bool s_ir_rpc_once;

/********************* F U N C T I O N   P R O T O T Y P E S ******************/

void menu_infrared_init(void);

void infrared_universal_remotes(void);
void infrared_learn_new_remote(void);
void infrared_saved_remotes(void);
S_M1_IR_Tx_States infrared_transmit(uint8_t init);

void infrared_decode_sys_init(void);
void infrared_decode_sys_deinit(void);
void infrared_encode_sys_init(void);
void infrared_encode_sys_deinit(void);
static void infrared_encode_timer_cb(TimerHandle_t xTimer);

#ifdef M1_APP_FILE_IMPORT_ENABLE
static bool ir_find_next_filename(char *path, size_t path_size);
static bool ir_save_learned_signal(const IRMP_DATA *data, const flipper_ir_signal_t *raw);
#endif

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/*
 * "This function initializes display for this sub-menu item.
 */
/*============================================================================*/
void menu_infrared_init(void)
{
	;
	new_remote_learned = 0;
} // void menu_infrared_init(void)



/*============================================================================*/
/*
 * This function will transmit infrared frame(s) based on pre-configured data
 * Return: state machine's status of the transmitter
 */
/*============================================================================*/
S_M1_IR_Tx_States infrared_transmit(uint8_t init)
{
	static uint32_t ir_delay_time;
	static S_M1_IR_Tx_States ir_tx_state = IR_TX_INIT;
	uint16_t wtemp;
	BaseType_t ret;

	if (init)
	{
		ir_tx_state = IR_TX_INIT;
		return 0;
	} // if (init)

	while (1) // Conditional loop
	{
		switch ( ir_tx_state )
		{
			case IR_TX_INIT:
				wtemp = m1_make_ir_ota_multiframes();
				if ( wtemp )
				{
					if ( wtemp==TRUE ) // Return value is not a delay time?
					{
						if ( m1_check_ir_ota_frame_status() )
						{
							ir_ota_data_tx_active = TRUE;
							ir_ota_data_tx_counter = 0;
							ir_ota_data_tx_len = m1_get_ir_ota_frame_len();
							pir_ota_data_tx_buffer = m1_get_ir_ota_buffer_ptr();
							__HAL_TIM_URS_ENABLE(&Timerhdl_IrTx); // Enable URS to temporarily disable the UIF when the UG bit is set
							Timerhdl_IrTx.Instance->ARR = pir_ota_data_tx_buffer[0]; // Update Auto Reload Register ARR value
							HAL_TIM_GenerateEvent(&Timerhdl_IrTx, TIM_EVENTSOURCE_UPDATE); // Generate Update Event (set UG bit) to reload the valid ARR and reset the counter
							__HAL_TIM_URS_DISABLE(&Timerhdl_IrTx); // Disable URS to enable the UIF again
							  /* Check if the update flag is set after the Update Generation, if so clear the UIF flag */
							if (HAL_IS_BIT_SET(Timerhdl_IrTx.Instance->SR, TIM_FLAG_UPDATE))
							{
								/* Clear the update flag */
								CLEAR_BIT(Timerhdl_IrTx.Instance->SR, TIM_FLAG_UPDATE);
							}
							if ( pir_ota_data_tx_buffer[0] & 0x0001 ) // First OTA bit is a Mark?
								irsnd_on(); // Start the PWM of the carrier at the output
							__HAL_TIM_ENABLE(&Timerhdl_IrTx); // Start the timer of the baseband to control the carrier
							// Update reload value for the next bit (next period)
							Timerhdl_IrTx.Instance->ARR = pir_ota_data_tx_buffer[++ir_ota_data_tx_counter]; // Save the ARR for the next bit
							//__HAL_TIM_SET_COUNTER(&Timerhdl_IrTx, 0);
							ir_tx_state = IR_TX_ACTIVE; // update state machine
						} // if ( m1_check_ir_ota_frame_status() )
						else // OTA frame buffer is not ready for some reason. Let finish.
						{
							; // Send warning message to display
							; // exit
							ir_tx_state = IR_TX_COMPLETED;
						}
					}// if ( wtemp==TRUE )
					else // Let do a delay with the delay time given in the return value
					{
						ir_delay_time = wtemp;
						ir_delay_time /= 1000; // Convert delay time from us to ms
						ret = pdFAIL;
						if ( ir_delay_time ) // Valid delay time?
						{
							// Create the one shot timer for the delay
							ir_tx_timer_hdl = xTimerCreate( "Ir_Tx_Delay_Once", pdMS_TO_TICKS(ir_delay_time), pdFALSE, 0, infrared_encode_timer_cb);
							if( ir_tx_timer_hdl != NULL )
							{
								ret = xTimerStart( ir_tx_timer_hdl, 0 );
							} // if( ( ir_tx_timer_hdl != NULL )
						} // if ( ir_delay_time )
						if (ret!=pdPASS) // Not a valid delay time or timer fails, just finish
						{
							ir_tx_state = IR_TX_COMPLETED;
						} // if (ret!=pdPASS)
					} // else
				} // if ( wtemp )
				else // Task is complete. Let finish.
				{
					ir_tx_state = IR_TX_COMPLETED;
				}
				break;

			case IR_TX_ACTIVE:
				if ( !ir_ota_data_tx_active ) // Tx completed?
				{
					__HAL_TIM_DISABLE(&Timerhdl_IrTx); // Stop the timer of the baseband
					m1_ir_ota_frame_post_process(irmp_data.protocol);
					ir_tx_state = IR_TX_INIT; // reset to repeat the process
					continue; // Repeat the process
				} // if ( !ir_ota_data_tx_active )
				break;

			case IR_TX_COMPLETED:
				// Wait for user to exit
				break;

			default:
				break;
		} // switch ( ir_tx_state )
		break;
	} //while (1)

	return ir_tx_state;
} // S_M1_IR_Tx_States infrared_transmit(uint8_t init)



/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void infrared_universal_remotes(void)
{
#ifdef M1_APP_FILE_IMPORT_ENABLE
	/* Use the full IRDB browser and Flipper .ir file support */
	ir_universal_init();
	ir_universal_run();
	ir_universal_deinit();
#else
	/* Fallback: basic stub that waits for BACK button */
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	m1_gui_let_update_fw();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret == pdTRUE)
		{
			if (q_item.q_evt_type == Q_EVENT_KEYPAD)
			{
				ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
				if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
				 || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
				{
					xQueueReset(main_q_hdl);
					break;
				}
			}
		}
	}
#endif
} // void infrared_universal_remotes(void)



static void infrared_show_reading(void)
{
	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_MAIN_MENU_FONT_N);
	u8g2_DrawXBMP(&m1_u8g2, 2, 2, 48, 25, remote_48x25);
	u8g2_DrawStr(&m1_u8g2, 60, 20, "Reading...");
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	m1_u8g2_nextpage();
}

static void infrared_show_captured(uint16_t raw_count, bool debug)
{
	char ir_data[24];

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 4, 10, "Signal Captured");
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_B);
	if (new_remote_learned == 2)
	{
		u8g2_DrawStr(&m1_u8g2, 4, 22, "RAW");
		u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
		snprintf(ir_data, sizeof(ir_data), "Samples: %u",
		         (unsigned)raw_count);
		u8g2_DrawStr(&m1_u8g2, 4, 32, ir_data);
	}
	else
	{
		u8g2_DrawStr(&m1_u8g2, 4, 22, irmp_protocol_names[irmp_data.protocol]);
		u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
		snprintf(ir_data, sizeof(ir_data), "Addr: 0x%04X", irmp_data.address);
		u8g2_DrawStr(&m1_u8g2, 4, 32, ir_data);
		snprintf(ir_data, sizeof(ir_data), "Cmd:  0x%04X", irmp_data.command);
		u8g2_DrawStr(&m1_u8g2, 4, 42, ir_data);
		if (debug && (irmp_data.flags & IRMP_FLAG_REPETITION))
			u8g2_DrawStr(&m1_u8g2, 4, 52, "R");
	}
	u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
#ifdef M1_APP_FILE_IMPORT_ENABLE
	if (debug)
		m1_button_bar_draw(arrowleft_8x8, "Back", NULL, NULL, NULL, NULL);
	else
		m1_button_bar_draw(NULL, NULL, ok_circle_8x8, "Save", arrowright_8x8, "Send");
#endif
	m1_u8g2_nextpage();
}

static void infrared_receive(bool debug)
{
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	flipper_ir_raw_feed_t raw_feed;

	flipper_ir_raw_feed_init(&raw_feed, "Raw", 38000, 0.33f);
	infrared_decode_sys_init();
	irmp_init();

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);

	infrared_show_reading();

	while (1)
	{
		m1_wdt_reset();
		ret = xQueueReceive(main_q_hdl, &q_item, pdMS_TO_TICKS(50));
		if (ret != pdTRUE)
			continue;

		if (q_item.q_evt_type == Q_EVENT_IRRED_RX)
		{
			irmp_data_sampler(q_item.q_data.ir_rx_data.ir_edge_te, q_item.q_data.ir_rx_data.ir_edge_dir);

			if (irmp_get_data(&irmp_data))
			{
				m1_buzzer_notification();

				memcpy(&irmp_loopback_data, &irmp_data, sizeof(IRMP_DATA));
				new_remote_learned = 1;

				infrared_show_captured(raw_feed.sig.raw.sample_count, debug);
			}
			else if (new_remote_learned == 0)
			{
				uint32_t te = q_item.q_data.ir_rx_data.ir_edge_te;
				uint8_t dir = q_item.q_data.ir_rx_data.ir_edge_dir;
				if (te > IRMP_TIMEOUT_TIME)
				{
					if (raw_feed.sig.raw.sample_count >= 8U &&
					    flipper_ir_raw_feed_finish(&raw_feed))
					{
						new_remote_learned = 2;
						infrared_show_captured(raw_feed.sig.raw.sample_count, debug);
					}
				}
				else if (te != 0U)
				{
					flipper_ir_raw_feed_push(&raw_feed,
						dir == EDGE_DET_RISING ? (int32_t)te : -(int32_t)te);
				}
			}
			if (debug && new_remote_learned)
			{
				new_remote_learned = 0;
				raw_feed.sig.raw.sample_count = 0;
				raw_feed.overflow = false;
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);

			if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK
			 || this_button_status.event[BUTTON_LEFT_KP_ID] == BUTTON_EVENT_CLICK)
			{
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
				infrared_decode_sys_deinit();
				xQueueReset(main_q_hdl);
				break;
			}
			else if (!debug &&
			         (this_button_status.event[BUTTON_OK_KP_ID] == BUTTON_EVENT_CLICK ||
			          this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK))
			{
#ifdef M1_APP_FILE_IMPORT_ENABLE
				if (new_remote_learned)
				{
					if (this_button_status.event[BUTTON_RIGHT_KP_ID] == BUTTON_EVENT_CLICK)
					{
						infrared_decode_sys_deinit();
						xQueueReset(main_q_hdl);
						if (new_remote_learned == 2)
							infrared_send_raw_signal(&raw_feed.sig);
						else
							infrared_send_parsed_signal(&irmp_loopback_data);
						infrared_decode_sys_init();
						irmp_init();
						m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
						infrared_show_captured(raw_feed.sig.raw.sample_count, debug);
						continue;
					}
					/* Save the learned signal as a .ir file */
					bool saved = ir_save_learned_signal(&irmp_loopback_data,
						new_remote_learned == 2 ? &raw_feed.sig : NULL);

					/* Show save result */
					m1_u8g2_firstpage();
					u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
					u8g2_SetFont(&m1_u8g2, M1_DISP_FUNC_MENU_FONT_N);
					if (saved)
					{
						u8g2_DrawStr(&m1_u8g2, 20, 30, "Saved!");
						u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
						u8g2_DrawStr(&m1_u8g2, 10, 42, "File in IR/Learned/");
					}
					else
					{
						u8g2_DrawStr(&m1_u8g2, 14, 30, "Save failed");
						u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
						u8g2_DrawStr(&m1_u8g2, 14, 42, "Check SD card");
					}
					m1_u8g2_nextpage();
					m1_buzzer_notification();
					vTaskDelay(pdMS_TO_TICKS(1500));

					infrared_show_reading();
				}
				else
#endif /* M1_APP_FILE_IMPORT_ENABLE */
				{
					/* No signal captured — OK exits like Back */
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
					infrared_decode_sys_deinit();
					xQueueReset(main_q_hdl);
					break;
				}
			}
		}
	}
} // void infrared_receive(bool debug)


void infrared_learn_new_remote(void)
{
	infrared_receive(false);
}


void infrared_debug_rx(void)
{
	infrared_receive(true);
}


/*============================================================================*/
/*
 * Capture a single IR signal for use by the custom remote builder.
 * Shows a "Learning..." screen and waits for the user to press a button
 * on a physical remote.  Returns true and fills out_data on success, or
 * false if the user cancels (BACK button).
 */
/*============================================================================*/
bool infrared_capture_one_signal(IRMP_DATA *out_data)
{
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	char info[32];
	bool captured = false;

	if (out_data == NULL)
		return false;

	infrared_decode_sys_init();
	irmp_init();

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);

	infrared_show_reading();

	while (1)
	{
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret != pdTRUE)
			continue;

		if (q_item.q_evt_type == Q_EVENT_IRRED_RX)
		{
			irmp_data_sampler(q_item.q_data.ir_rx_data.ir_edge_te,
			                  q_item.q_data.ir_rx_data.ir_edge_dir);

			if (irmp_get_data(out_data))
			{
				m1_buzzer_notification();
				captured = true;

				/* Show "Captured" confirmation */
				m1_u8g2_firstpage();
				u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
				u8g2_SetFont(&m1_u8g2, M1_DISP_RUN_MENU_FONT_B);
				u8g2_DrawStr(&m1_u8g2, 4, 11, "Signal Captured");
				u8g2_DrawHLine(&m1_u8g2, 0, 12, 128);
				u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
				snprintf(info, sizeof(info), "Proto: %s",
				         irmp_protocol_names[out_data->protocol]);
				u8g2_DrawStr(&m1_u8g2, 4, 26, info);
				snprintf(info, sizeof(info), "Addr:  0x%04X", out_data->address);
				u8g2_DrawStr(&m1_u8g2, 4, 36, info);
				snprintf(info, sizeof(info), "Cmd:   0x%04X", out_data->command);
				u8g2_DrawStr(&m1_u8g2, 4, 46, info);
				m1_u8g2_nextpage();

				vTaskDelay(pdMS_TO_TICKS(1200));
				break;
			}
		}
		else if (q_item.q_evt_type == Q_EVENT_KEYPAD)
		{
			xQueueReceive(button_events_q_hdl, &this_button_status, 0);
			if (this_button_status.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
				break; /* User cancelled */
		}
	}

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	infrared_decode_sys_deinit();
	xQueueReset(main_q_hdl);
	return captured;
} // bool infrared_capture_one_signal(...)



/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void infrared_saved_remotes(void)
{
#ifdef M1_APP_FILE_IMPORT_ENABLE
	/* Browse directly to the Learned files directory, not the full dashboard. */
	ir_universal_init();
	ir_universal_run_learned();
	ir_universal_deinit();
	return;
#else
	S_M1_Buttons_Status this_button_status;
	S_M1_Main_Q_t q_item;
	BaseType_t ret;
	uint8_t ir_tx_complete, ir_data[20];

	if (new_remote_learned)
	{
    	memcpy(&irmp_data, &irmp_loopback_data, sizeof(IRMP_DATA));
    	irmp_data.flags    = 1;
    }
	else
	{
		return;  /* No learned remote and no file import — nothing to replay */
    }

	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_BG);
	u8g2_DrawBox(&m1_u8g2, 0, 30, 128, 34); // Clear old content
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_DrawStr(&m1_u8g2, 15, 40, irmp_protocol_names[irmp_data.protocol]);
	sprintf(ir_data, "Address: 0x%04X", irmp_data.address);
	u8g2_DrawStr(&m1_u8g2, 15, 50, ir_data);
	sprintf(ir_data, "Command: 0x%04X", irmp_data.command);
	u8g2_DrawStr(&m1_u8g2, 15, 60, ir_data);
	m1_u8g2_nextpage(); // Update display RAM

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
    infrared_encode_sys_init();
	irsnd_generate_tx_data(irmp_data); // make ota data
	infrared_transmit(1); // initialize the tx
	ir_tx_complete = 0;

	while (1 ) // Main loop of this task
	{
		;
		; // Do other parts of this task here
		;
		infrared_transmit(0);

		// Wait for the notification from button_event_handler_task to subfunc_handler_task.
		// This task is the sub-task of subfunc_handler_task.
		// The notification is given in the form of an item in the main queue.
		// So let read the main queue.
		ret = xQueueReceive(main_q_hdl, &q_item, portMAX_DELAY);
		if (ret==pdTRUE)
		{
			if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
			{
				// Notification is only sent to this task when there's any button activity,
				// so it doesn't need to wait when reading the event from the queue
				ret = xQueueReceive(button_events_q_hdl, &this_button_status, 0);
				if ( this_button_status.event[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK
				  || this_button_status.event[BUTTON_LEFT_KP_ID]==BUTTON_EVENT_CLICK ) // user wants to exit?
				{
					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF); // Turn off

					; // Do extra tasks here if needed
					if ( ir_ota_data_tx_active ) // Tx not completed?
					{
						m1_ir_ota_frame_post_process(0xFF); // Reset
					} // if ( !ir_ota_data_tx_active )

					infrared_encode_sys_deinit();

					xQueueReset(main_q_hdl); // Reset main q before return
					break; // Exit and return to the calling task (subfunc_handler_task)
				} // if ( m1_buttons_status[BUTTON_BACK_KP_ID]==BUTTON_EVENT_CLICK )
				else if (this_button_status.event[BUTTON_OK_KP_ID]==BUTTON_EVENT_CLICK
				      || this_button_status.event[BUTTON_RIGHT_KP_ID]==BUTTON_EVENT_CLICK)
				{
					; // Re-Send
					if ( !ir_tx_complete )
						continue;

					m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
					irsnd_init(&Timerhdl_IrCarrier, IR_ENCODE_TIMER_TX_CHANNEL);
					vTaskDelay(20); // A delay here is necessary for the function to work properly!
					irsnd_generate_tx_data(irmp_data); // make ota data
					infrared_transmit(1); // initialize the tx
					ir_tx_complete = 0;
				}
				else
				{
					; // Do other things for this task, if needed
				}
			} // if ( q_item.q_evt_type==Q_EVENT_KEYPAD )
			else if ( q_item.q_evt_type==Q_EVENT_IRRED_TX ) // Transmit completed?
			{
				m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF); // Turn off
				ir_tx_complete = 1;
			}
		} // if (ret==pdTRUE)
	} // while (1 ) // Main loop of this task
#endif /* !M1_APP_FILE_IMPORT_ENABLE */
} // void infrared_saved_remotes(void)



#ifdef M1_APP_FILE_IMPORT_ENABLE
/*============================================================================*/
/*
 * Find the next available filename in 0:/IR/Learned/remote_NNN.ir
 * Returns true and fills path, or false if all 999 slots are used.
 */
/*============================================================================*/
static bool ir_find_next_filename(char *path, size_t path_size)
{
	DIR dir;
	FILINFO fno;
	FRESULT res;
	uint16_t max_num = 0;
	uint16_t num;

	/* Ensure the directory exists */
	f_mkdir("0:/IR");
	f_mkdir(IR_LEARNED_FOLDER);

	res = f_opendir(&dir, IR_LEARNED_FOLDER);
	if (res != FR_OK)
		return false;

	/* Scan existing files to find the highest number */
	while (1)
	{
		res = f_readdir(&dir, &fno);
		if (res != FR_OK || fno.fname[0] == '\0')
			break;

		/* Match pattern: remote_NNN.ir */
		if (strncmp(fno.fname, IR_LEARNED_PREFIX, 7) == 0)
		{
			num = (uint16_t)strtoul(&fno.fname[7], NULL, 10);
			if (num > max_num)
				max_num = num;
		}
	}
	f_closedir(&dir);

	max_num++;
	if (max_num > IR_LEARNED_MAX_NUM)
		return false;

	snprintf(path, path_size, "%s/%s%03u.ir", IR_LEARNED_FOLDER, IR_LEARNED_PREFIX, (unsigned)max_num);
	return true;
}



/*============================================================================*/
/*
 * Save a learned IRMP_DATA signal to an .ir file in Flipper format.
 * Returns true on success.
 */
/*============================================================================*/
static bool ir_save_learned_signal(const IRMP_DATA *data, const flipper_ir_signal_t *raw)
{
	flipper_file_t ff;
	flipper_ir_signal_t sig;
	char path[64];
	const char *proto_name;

	if (data == NULL && raw == NULL)
		return false;

	if (!ir_find_next_filename(path, sizeof(path)))
		return false;

	if (!ff_open_write(&ff, path))
		return false;

	if (!flipper_ir_write_header(&ff))
	{
		ff_close(&ff);
		return false;
	}

	if (raw != NULL)
	{
		sig = *raw;
		if (sig.name[0] == '\0')
			snprintf(sig.name, FLIPPER_IR_NAME_MAX_LEN, "Raw");
	}
	else
	{
	memset(&sig, 0, sizeof(sig));
	sig.type = FLIPPER_IR_SIGNAL_PARSED;

	/* Build a descriptive name from protocol */
	proto_name = flipper_ir_irmp_to_proto(data->protocol);
	snprintf(sig.name, FLIPPER_IR_NAME_MAX_LEN, "%s_%04X", proto_name, data->command);

	sig.parsed.protocol = data->protocol;
	sig.parsed.address = data->address;
	sig.parsed.command = data->command;
	sig.parsed.flags = data->flags;
	}
	sig.valid = true;

	if (!flipper_ir_write_signal(&ff, &sig))
	{
		ff_close(&ff);
		return false;
	}

	ff_close(&ff);
	return true;
}
#endif /* M1_APP_FILE_IMPORT_ENABLE */



/*============================================================================*/
/*
  * @brief  Initialize the decoder module
  * Input capture mode for both rising and falling edges, given in TIMx_CCR1 for each edge capture
  * @param  None
  * @retval None
 */
/*============================================================================*/
void infrared_decode_sys_init(void)
{
	GPIO_InitTypeDef gpio_init_struct;
	TIM_IC_InitTypeDef tim_ic_init = {0};
	TIM_MasterConfigTypeDef tim_master_conf = {0};
	uint32_t tim_prescaler_val;

	/* Pin configuration: input floating */
	gpio_init_struct.Pin = IR_RX_GPIO_PIN;
	gpio_init_struct.Mode = GPIO_MODE_AF_OD;
	gpio_init_struct.Pull = GPIO_NOPULL;
	gpio_init_struct.Speed = GPIO_SPEED_FREQ_HIGH;
	gpio_init_struct.Alternate = IR_GPIO_AF_RX;
	HAL_GPIO_Init(IR_GPIO_PORT, &gpio_init_struct);

	/*  Clock Configuration for TIMER */
	IR_DECODE_TIMER_CLK();

	/* Timer Clock */
	tim_prescaler_val = (uint32_t) (HAL_RCC_GetPCLK2Freq() / 1000000) - 1; // 1MHz

	Timerhdl_IrRx.Instance = IR_DECODE_TIMER;

	Timerhdl_IrRx.Init.ClockDivision = 0;
	Timerhdl_IrRx.Init.CounterMode = TIM_COUNTERMODE_UP;
	Timerhdl_IrRx.Init.Period = IRMP_TIMEOUT_TIME;
	Timerhdl_IrRx.Init.Prescaler = tim_prescaler_val;
	Timerhdl_IrRx.Init.RepetitionCounter = 0;
	Timerhdl_IrRx.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
	if (HAL_TIM_IC_Init(&Timerhdl_IrRx) != HAL_OK)
	{
		//Error_Handler(__FILE__, __LINE__);
		Error_Handler();
	}
/*
  Input capture mode
  In input capture mode, the capture/compare registers (TIMx_CCRx) are used to latch the value of the counter after a transition detected by the corresponding ICx signal. When a
  capture occurs, the corresponding CCXIF flag (TIMx_SR register) is set and an interrupt or a DMA request can be sent if they are enabled. If a capture occurs while the CCxIF flag was
  already high, then the overcapture flag CCxOF (TIMx_SR register) is set. CCxIF can be
  cleared by software by writing it to 0 or by reading the captured data stored in the
  TIMx_CCRx register. CCxOF is cleared when it is written with 0.
  The following example shows how to capture the counter value in TIMx_CCR1 when tim_ti1
  input rises. To do this, use the following procedure:
  1. Select the proper tim_tix_in[15:0] source (internal or external) with the TI1SEL[3:0] bits in the TIMx_TISEL register.
  2. Select the active input: TIMx_CCR1 must be linked to the tim_ti1 input, so write the
  CC1S bits to 01 in the TIMx_CCMR1 register. As soon as CC1S becomes different
  from 00, the channel is configured in input and the TIMx_CCR1 register becomes read-
  only.
  3. Program the needed input filter duration in relation with the signal connected to the
  timer (when the input is one of the tim_tix (ICxF bits in the TIMx_CCMRx register). Let’s
  imagine that, when toggling, the input signal is not stable during at most five internal clock cycles. We must program a filter duration longer than these five clock cycles. We can validate a transition on tim_ti1 when eight consecutive samples with the new level
  have been detected (sampled at fDTS frequency). Then write IC1F bits to 0011 in the
  TIMx_CCMR1 register.
  4. Select the edge of the active transition on the tim_ti1 channel by writing the CC1P and CC1NP bits to 000 in the TIMx_CCER register (rising edge in this case).
  5. Program the input prescaler. In this example, the capture is to be performed at each
  valid transition, so the prescaler is disabled (write IC1PS bits to 00 in the TIMx_CCMR1 register).
  6. Enable capture from the counter into the capture register by setting the CC1E bit in the TIMx_CCER register.
  7. If needed, enable the related interrupt request by setting the CC1IE bit in the
  TIMx_DIER register, and/or the DMA request by setting the CC1DE bit in the TIMx_DIER register.
  When an input capture occurs:
  • The TIMx_CCR1 register gets the value of the counter on the active transition.
  • CC1IF flag is set (interrupt flag). CC1OF is also set if at least two consecutive captures occurred whereas the flag was not cleared.
  • An interrupt is generated depending on the CC1IE bit.
  • A DMA request is generated depending on the CC1DE bit.
  In order to handle the overcapture, it is recommended to read the data before the overcapture flag. This is to avoid missing an overcapture which may happen after reading
  the flag and before reading the data.
  Note: IC interrupt and/or DMA requests can be generated by software by setting the
  corresponding CCxG bit in the TIMx_EGR register.
*/
  /* Enable the Master/Slave Mode */
  /* SMS = 1000:Combined reset + trigger mode - Rising edge of the selected trigger input (tim_trgi)
   * reinitializes the counter, generates an update of the registers and starts the counter.
   * SMS = 0100: Reset mode - Rising edge of the selected trigger input (tim_trgi)
   * reinitializes the counter and generates an update of the registers. -Recommended by Reference Manual
   */
	tim_master_conf.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;//TIM_SMCR_MSM;
	tim_master_conf.MasterOutputTrigger = TIM_TRGO_RESET;
	if (HAL_TIMEx_MasterConfigSynchronization( &Timerhdl_IrRx, &tim_master_conf) != HAL_OK)
	{
		//_Error_Handler(__FILE__, __LINE__);
		Error_Handler();
	}

	tim_ic_init.ICPolarity = TIM_INPUTCHANNELPOLARITY_BOTHEDGE;
	tim_ic_init.ICSelection = TIM_ICSELECTION_DIRECTTI;
	tim_ic_init.ICPrescaler = TIM_ICPSC_DIV1;
	tim_ic_init.ICFilter = 0;
	if (HAL_TIM_IC_ConfigChannel(&Timerhdl_IrRx, &tim_ic_init, IR_DECODE_TIMER_RX_CHANNEL) != HAL_OK)
	{
		//_Error_Handler(__FILE__, __LINE__);
		Error_Handler();
	}

	/* Enable the TIMx global Interrupt */
	HAL_NVIC_SetPriority(IR_DECODE_TIMER_IRQn, configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY, 0);
	HAL_NVIC_EnableIRQ(IR_DECODE_TIMER_IRQn);

	/* Configures the TIM Update Request Interrupt source: counter overflow */
	__HAL_TIM_URS_ENABLE(&Timerhdl_IrRx);

	/* Clear update flag */
	__HAL_TIM_CLEAR_FLAG( &Timerhdl_IrRx, TIM_FLAG_UPDATE);

	/* Enable TIM Update Event Interrupt Request */
	/* Enable the CCx/CCy Interrupt Request */
	__HAL_TIM_ENABLE_IT( &Timerhdl_IrRx, TIM_FLAG_UPDATE);

	/* Enable the timer */
	//__HAL_TIM_ENABLE(&Timerhdl_IrRx);

	if (HAL_TIM_IC_Start_IT(&Timerhdl_IrRx, IR_DECODE_TIMER_RX_CHANNEL) != HAL_OK)
	{
		//_Error_Handler(__FILE__, __LINE__);
		Error_Handler();
	}

	IrRx_Edge_Det = EDGE_DET_IDLE;
} // static void infrared_decode_sys_init(void)


/*============================================================================*/
/**
  * @brief  De-initializes the peripherals (RCC,GPIO, TIM)
  * @param  None
  * @retval None
  */
/*============================================================================*/
void infrared_decode_sys_deinit(void)
{
	HAL_TIM_IC_DeInit(&Timerhdl_IrRx);

	IR_DECODE_TIMER_CLK_DIS();
	HAL_NVIC_DisableIRQ(IR_DECODE_TIMER_IRQn);

	HAL_GPIO_DeInit(IR_GPIO_PORT, IR_RX_GPIO_PIN);

	if ( main_q_hdl != NULL)
		xQueueReset(main_q_hdl);
} // static void infrared_decode_sys_deinit(void)



/*============================================================================*/
/*
  * @brief  Initialize the encoder module
  * Output modulated (PWM carrier + base band) data on Ir Tx GPIO pin
  * @param  None
  * @retval None
 */
/*============================================================================*/
void infrared_encode_sys_init(void)
{
	//TIM_OC_InitTypeDef ch_config;
	TIM_MasterConfigTypeDef sMasterConfig;
	GPIO_InitTypeDef gpio_init_struct;
	uint32_t tim_prescaler_val;

	IR_ENCODE_CARRIER_TIMER_CLK();
	IR_ENCODE_BASEBAND_TIMER_CLK();

	Timerhdl_IrTx.Instance = IR_ENCODE_BASEBAND_TIMER;
	Timerhdl_IrCarrier.Instance = IR_ENCODE_CARRIER_TIMER;

	s_ir_encode_ext = (ir_active_path(m1_ir_ext_on) == IR_PATH_EXTERNAL) ? 1 : 0;

	if (s_ir_encode_ext)
	{
		/* External HX-53 transmitter: PA9 = TIM1_CH2 (regular channel), AF1.
		   The HX-53 is a 5 V module — power VCC from the +5_EXT rail (J5/X8),
		   NOT 3.3 V, or the emitter is too weak. PA9 still drives DAT at 3.3 V
		   logic, which is fine (DAT is a logic input on the module). */
		ext_power_5V_set(1);
		__HAL_RCC_GPIOA_CLK_ENABLE();
		gpio_init_struct.Pin = IR_EXT_TX_GPIO_PIN;
		gpio_init_struct.Mode = GPIO_MODE_AF_PP;
		gpio_init_struct.Pull = GPIO_NOPULL;
		gpio_init_struct.Speed = GPIO_SPEED_FREQ_MEDIUM;
		gpio_init_struct.Alternate = IR_EXT_TX_GPIO_AF;
		HAL_GPIO_Init(IR_EXT_TX_GPIO_PORT, &gpio_init_struct);

		irsnd_init(&Timerhdl_IrCarrier, IR_EXT_TX_TIM_CHANNEL);
		irsnd_set_output_mode(0); /* regular CCxE channel (PA9 has no free CHxN) */
	}
	else
	{
		/*Configure GPIO pin */
		gpio_init_struct.Pin = IR_TX_GPIO_PIN;
		gpio_init_struct.Mode = GPIO_MODE_AF_PP;
		gpio_init_struct.Pull = GPIO_NOPULL;
		gpio_init_struct.Speed = GPIO_SPEED_FREQ_MEDIUM;
		gpio_init_struct.Alternate = IR_GPIO_AF_TR;
		HAL_GPIO_Init(IR_GPIO_PORT, &gpio_init_struct);

		irsnd_init(&Timerhdl_IrCarrier, IR_ENCODE_TIMER_TX_CHANNEL);
		irsnd_set_output_mode(1); /* onboard PC5 = TIM1_CH4N complementary (CCxNE) */
	}
/*
	// HAL_TIM_PWM_DeInit(&Timerhdl_IrCarrier);

	tim_prescaler_val = (uint32_t) (HAL_RCC_GetPCLK2Freq() / (IR_ENCODE_CARRIER_FREQ_36_KHZ*IR_ENCODE_CARRIER_PRESCALE_FACTOR)) - 1;

	// Time base configuration for timer x
	Timerhdl_IrCarrier.Init.Prescaler = tim_prescaler_val;
	Timerhdl_IrCarrier.Init.CounterMode = TIM_COUNTERMODE_UP;
	Timerhdl_IrCarrier.Init.Period = IR_ENCODE_CARRIER_PRESCALE_FACTOR - 1;
	Timerhdl_IrCarrier.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
	Timerhdl_IrCarrier.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
	if (HAL_TIM_PWM_Init(&Timerhdl_IrCarrier) != HAL_OK)
	{
		//_Error_Handler(__FILE__, __LINE__);
		Error_Handler();
	}

	// Output Compare Timing Mode configuration: Channel 4N
	ch_config.OCMode = TIM_OCMODE_PWM1;
	ch_config.Pulse = Timerhdl_IrCarrier.Init.Period / 4; // Duty cycle = 25%
	ch_config.OCPolarity = TIM_OCPOLARITY_HIGH;
	ch_config.OCNPolarity = TIM_OCNPOLARITY_HIGH;
	ch_config.OCFastMode = TIM_OCFAST_DISABLE;
	ch_config.OCIdleState = TIM_OCIDLESTATE_RESET;
	ch_config.OCNIdleState = TIM_OCNIDLESTATE_RESET;
	if (HAL_TIM_PWM_ConfigChannel(&Timerhdl_IrCarrier, &ch_config, IR_ENCODE_TIMER_TX_CHANNEL) != HAL_OK)
	{
		//_Error_Handler(__FILE__, __LINE__);
		Error_Handler();
	}

	//TIM_SET_CAPTUREPOLARITY(&Timerhdl_IrCarrier, IR_ENCODE_TIMER_TX_CHANNEL, TIM_CCxN_ENABLE | TIM_CCx_ENABLE );

	//HAL_TIM_PWM_Start(&Timerhdl_IrCarrier, IR_ENCODE_TIMER_TX_CHANNEL);
*/

	// DeInit TIMx
	//HAL_TIM_Base_DeInit(&Timerhdl_IrTx);

	tim_prescaler_val = (uint32_t) (HAL_RCC_GetPCLK2Freq() / 1000000) - 1; // 1MHz

	// Time Base configuration for timer x
	Timerhdl_IrTx.Init.Prescaler = tim_prescaler_val;
	Timerhdl_IrTx.Init.CounterMode = TIM_COUNTERMODE_UP;
	Timerhdl_IrTx.Init.Period = 0xFFFF; // Temporary value, it will be updated with valid value later
	Timerhdl_IrTx.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
	Timerhdl_IrTx.Init.RepetitionCounter = 0;
	Timerhdl_IrTx.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
	if (HAL_TIM_Base_Init(&Timerhdl_IrTx) != HAL_OK)
	{
		//_Error_Handler(__FILE__, __LINE__);
		Error_Handler();
	}

	sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
	sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
	if (HAL_TIMEx_MasterConfigSynchronization(&Timerhdl_IrTx, &sMasterConfig) != HAL_OK)
	{
		Error_Handler();
	}

	/* Configures the TIM Update Request Interrupt source: counter overflow */
	//__HAL_TIM_URS_ENABLE(&Timerhdl_IrTx);

	/* Clear update flag */
	__HAL_TIM_CLEAR_FLAG( &Timerhdl_IrTx, TIM_FLAG_UPDATE);

	/* Enable TIM Update Event Interrupt Request */
	__HAL_TIM_ENABLE_IT( &Timerhdl_IrTx, TIM_FLAG_UPDATE);

	/* Enable the timer */
	//__HAL_TIM_ENABLE(&Timerhdl_IrTx);
	//HAL_TIM_Base_Stop_IT(&Timerhdl_IrTx);

	//if (HAL_TIM_Base_Start_IT(&Timerhdl_IrTx) != HAL_OK)
	//{
		//_Error_Handler(__FILE__, __LINE__);
	//	Error_Handler();
	//}

	/* Peripheral interrupt init */
	HAL_NVIC_SetPriority(IR_ENCODE_TIMER_IRQn, configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY, 0);
	HAL_NVIC_EnableIRQ(IR_ENCODE_TIMER_IRQn);

	/* TIM Disable */
	//__HAL_TIM_DISABLE(&Timerhdl_IrTx);
} // void infrared_encode_sys_init(void)



/*============================================================================*/
/**
  * @brief  De-initializes the peripherals (RCC,GPIO, TIM)
  * @param  None
  * @retval None
  */
/*============================================================================*/
void infrared_encode_sys_deinit(void)
{
	BaseType_t ret;
	GPIO_InitTypeDef gpio_init_struct;

	if (s_ir_encode_ext)
	{
		/* Park PA9 low so the external transmitter LED is off. */
		gpio_init_struct.Pin = IR_EXT_TX_GPIO_PIN;
		gpio_init_struct.Mode = GPIO_MODE_OUTPUT_PP;
		gpio_init_struct.Pull = GPIO_NOPULL;
		gpio_init_struct.Speed = GPIO_SPEED_FREQ_LOW;
		HAL_GPIO_Init(IR_EXT_TX_GPIO_PORT, &gpio_init_struct);
		HAL_GPIO_WritePin(IR_EXT_TX_GPIO_PORT, IR_EXT_TX_GPIO_PIN, GPIO_PIN_RESET);
	}
	else
	{
		gpio_init_struct.Pin = IR_DRV_Pin;
		gpio_init_struct.Mode = GPIO_MODE_OUTPUT_PP;
		gpio_init_struct.Pull = GPIO_NOPULL;
		gpio_init_struct.Speed = GPIO_SPEED_FREQ_LOW;
		HAL_GPIO_Init(IR_GPIO_PORT, &gpio_init_struct);
		HAL_GPIO_WritePin(IR_GPIO_PORT, IR_DRV_Pin, GPIO_PIN_RESET);
	}

	HAL_TIM_PWM_DeInit(&Timerhdl_IrCarrier);
	HAL_TIM_Base_DeInit(&Timerhdl_IrTx);

	IR_ENCODE_CARRIER_TIMER_CLK_DIS();
	IR_ENCODE_BASEBAND_TIMER_CLK_DIS();

	HAL_NVIC_DisableIRQ(IR_ENCODE_TIMER_IRQn);

	if( ir_tx_timer_hdl != NULL )
	{
		ret = xTimerDelete(ir_tx_timer_hdl, 0);
		assert_param(ret==pdPASS);
		ir_tx_timer_hdl = NULL;
	}

	if ( main_q_hdl != NULL)
		xQueueReset(main_q_hdl);

	if (s_ir_encode_ext && !m1_ir_ext_on)
		ext_power_5V_set(0); /* keep +5_EXT on while External IR stays enabled */

	//HAL_GPIO_DeInit(IR_GPIO_PORT, IR_TX_GPIO_PIN);
} // void infrared_encode_sys_deinit(void)



bool infrared_parsed_start(const IRMP_DATA *data)
{
	if (data == NULL || data->protocol == IRMP_UNKNOWN_PROTOCOL)
		return false;

	irmp_data = *data;
	infrared_encode_sys_init();
	if (!irsnd_generate_tx_data(irmp_data))
	{
		infrared_encode_sys_deinit();
		return false;
	}
	infrared_transmit(1);
	infrared_transmit(0);
	return true;
}

bool infrared_wait_tx_completion(bool parsed)
{
	S_M1_Main_Q_t q;
	bool tx_event_seen = false;
	bool completed = false;
	uint32_t deadline = HAL_GetTick() + 3000;

	while ((int32_t)(HAL_GetTick() - deadline) < 0)
	{
		if (parsed && infrared_transmit(0) == IR_TX_COMPLETED)
		{
			completed = tx_event_seen;
			break;
		}
		if (xQueueReceive(main_q_hdl, &q, pdMS_TO_TICKS(50)) == pdTRUE)
		{
			if (q.q_evt_type == Q_EVENT_IRRED_TX)
			{
				tx_event_seen = true;
				if (!parsed)
				{
					completed = true;
					break;
				}
			}
			else if (q.q_evt_type == Q_EVENT_KEYPAD)
			{
				S_M1_Buttons_Status bs;
				if (xQueueReceive(button_events_q_hdl, &bs, 0) == pdTRUE &&
				    bs.event[BUTTON_BACK_KP_ID] == BUTTON_EVENT_CLICK)
					break;
			}
		}
	}

	if (!completed)
	{
		ir_ota_data_tx_active = FALSE;
		__HAL_TIM_DISABLE(&Timerhdl_IrTx);
		irsnd_off();
		if (parsed)
			m1_ir_ota_frame_post_process(0xFF);
	}
	infrared_encode_sys_deinit();
	xQueueReset(main_q_hdl);
	return completed;
}

bool infrared_send_parsed_signal(const IRMP_DATA *data)
{
	return infrared_parsed_start(data) && infrared_wait_tx_completion(true);
}

/*============================================================================*/
/*
 * Start a raw Flipper .ir signal without waiting for completion.
 *
 * Converts the signed mark/space timing array into the shared OTA uint16_t
 * buffer (LSB=1 mark, LSB=0 space) and starts TIM16 directly.
 */
/*============================================================================*/
bool infrared_raw_start(const flipper_ir_signal_t *sig)
{
	uint16_t i;
	uint16_t ota_len;
	uint32_t duration;

	if (sig == NULL || !sig->valid || sig->type != FLIPPER_IR_SIGNAL_RAW ||
	    sig->raw.sample_count == 0)
	{
		return false;
	}

	ota_len = sig->raw.sample_count;
	if (ota_len > FLIPPER_IR_RAW_MAX_SAMPLES)
		ota_len = FLIPPER_IR_RAW_MAX_SAMPLES;

	for (i = 0; i < ota_len; i++)
	{
		duration = (uint32_t)((sig->raw.samples[i] < 0) ? -sig->raw.samples[i] : sig->raw.samples[i]);
		if (duration > 65534)
			duration = 65534;
		if (duration < 2)
			duration = 2;

		if (i % 2 == 0) /* Even index = mark (carrier ON) */
			s_ir_raw_ota_buffer[i] = (uint16_t)duration | IR_OTA_PULSE_BIT_MASK;
		else /* Odd index = space (carrier OFF) */
			s_ir_raw_ota_buffer[i] = (uint16_t)duration & IR_OTA_SPACE_BIT_MASK;
	}

	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_M, LED_FASTBLINK_ONTIME_M);
	infrared_encode_sys_init();
	irsnd_set_carrier_freq(sig->raw.frequency);

	ir_ota_data_tx_active = TRUE;
	ir_ota_data_tx_counter = 0;
	ir_ota_data_tx_len = ota_len;
	pir_ota_data_tx_buffer = s_ir_raw_ota_buffer;

	__HAL_TIM_URS_ENABLE(&Timerhdl_IrTx);
	Timerhdl_IrTx.Instance->ARR = s_ir_raw_ota_buffer[0];
	HAL_TIM_GenerateEvent(&Timerhdl_IrTx, TIM_EVENTSOURCE_UPDATE);
	__HAL_TIM_URS_DISABLE(&Timerhdl_IrTx);

	if (HAL_IS_BIT_SET(Timerhdl_IrTx.Instance->SR, TIM_FLAG_UPDATE))
		CLEAR_BIT(Timerhdl_IrTx.Instance->SR, TIM_FLAG_UPDATE);

	if (s_ir_raw_ota_buffer[0] & 0x0001)
		irsnd_on();

	__HAL_TIM_ENABLE(&Timerhdl_IrTx);

	if (ota_len > 1)
		Timerhdl_IrTx.Instance->ARR = s_ir_raw_ota_buffer[++ir_ota_data_tx_counter];

	return true;
}

bool infrared_send_raw_signal(const flipper_ir_signal_t *sig)
{
	bool completed;

	if (!infrared_raw_start(sig))
		return false;
	completed = infrared_wait_tx_completion(false);
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
	return completed;
}

bool infrared_signal_start(const flipper_ir_signal_t *signal)
{
	if (!signal || !signal->valid) return false;
	if (signal->type == FLIPPER_IR_SIGNAL_RAW) return infrared_raw_start(signal);
	if (signal->type != FLIPPER_IR_SIGNAL_PARSED) return false;

	IRMP_DATA data = {0};
	data.protocol = signal->parsed.protocol;
	data.address = signal->parsed.address;
	data.command = signal->parsed.command;
	data.flags = signal->parsed.flags;
	return infrared_parsed_start(&data);
}

bool infrared_tx_ok_held(void)
{
	return HAL_GPIO_ReadPin(BUTTON_OK_GPIO_Port, BUTTON_OK_Pin) == BUTTON_PRESS_STATE ||
	       m1_rpc_ok_held;
}

static void ir_rpc_stop_signal(void)
{
	if (!s_ir_rpc_signal) return;
	ir_ota_data_tx_active = FALSE;
	__HAL_TIM_DISABLE(&Timerhdl_IrTx);
	irsnd_off();
	if (s_ir_rpc_signal->type == FLIPPER_IR_SIGNAL_PARSED)
		m1_ir_ota_frame_post_process(0xFF);
	infrared_encode_sys_deinit();
	free(s_ir_rpc_signal);
	s_ir_rpc_signal = NULL;
	s_ir_rpc_sending = false;
	s_ir_rpc_once = false;
	m1_led_fast_blink(LED_BLINK_ON_RGB, LED_FASTBLINK_PWM_OFF, LED_FASTBLINK_ONTIME_OFF);
}

bool ir_rpc_load(const char *path)
{
	if (!path || s_ir_rpc_path || flipper_ir_count_signals(path) == 0) return false;
	char *copy = malloc(strlen(path) + 1U);
	if (!copy) return false;
	strcpy(copy, path);
	s_ir_rpc_path = copy;
	return true;
}

bool ir_rpc_button(const uint8_t *selector, uint16_t length, bool once)
{
	if (!s_ir_rpc_path || s_ir_rpc_signal || !selector || length < 2U) return false;
	uint16_t index = 0;
	char name[FLIPPER_IR_NAME_MAX_LEN];
	const char *name_ptr = NULL;
	if (selector[0] == IR_RPC_SELECTOR_INDEX) {
		if (length != 3U) return false;
		index = (uint16_t)selector[1] | ((uint16_t)selector[2] << 8U);
	} else if (selector[0] == IR_RPC_SELECTOR_NAME) {
		if (length > sizeof(name)) return false;
		memcpy(name, selector + 1, length - 1U);
		name[length - 1U] = '\0';
		name_ptr = name;
	} else {
		return false;
	}

	flipper_ir_signal_t *signal = malloc(sizeof(*signal));
	if (!signal) return false;
	if (!flipper_ir_find_signal(s_ir_rpc_path, index, name_ptr, signal)) {
		free(signal);
		return false;
	}
	s_ir_rpc_signal = signal;
	if (!infrared_signal_start(s_ir_rpc_signal)) {
		ir_rpc_stop_signal();
		return false;
	}
	s_ir_rpc_sending = true;
	s_ir_rpc_once = once;
	return true;
}

bool ir_rpc_release(void)
{
	if (!s_ir_rpc_sending) return false;
	ir_rpc_stop_signal();
	return true;
}

void ir_rpc_poll(void)
{
	if (!s_ir_rpc_sending || !s_ir_rpc_signal) return;
	bool parsed = s_ir_rpc_signal->type == FLIPPER_IR_SIGNAL_PARSED;
	bool complete = parsed ? infrared_transmit(0) == IR_TX_COMPLETED : !ir_ota_data_tx_active;
	if (complete) {
		if (s_ir_rpc_once) {
			ir_rpc_stop_signal();
			return;
		}
		infrared_encode_sys_deinit();
		if (!infrared_signal_start(s_ir_rpc_signal)) ir_rpc_stop_signal();
	}
}

void ir_rpc_cleanup(void)
{
	ir_rpc_stop_signal();
	free(s_ir_rpc_path);
	s_ir_rpc_path = NULL;
}

bool ir_rpc_loaded(void)
{
	return s_ir_rpc_path != NULL;
}



/*============================================================================*/
/*
 * Power the external IR transmitter rail (+5_EXT feeds the HX-53, a 5 V module).
 * Called when the External IR setting is toggled and at settings load, so the
 * HX-53 stays powered while the feature is enabled.
 */
/*============================================================================*/
void infrared_ext_power(uint8_t on)
{
	ext_power_5V_set(on ? 1 : 0);   /* HX-53 transmitter (5 V) */
} // void infrared_ext_power(uint8_t on)


/*============================================================================*/
/*
 * External IR TX self-test. Forces the external carrier path and drives a SOLID
 * 38 kHz carrier on PA9 (TIM1_CH2) for 4 s so the HX-53 emitter can be checked
 * with a phone camera, while showing the real TIM1/GPIOA register state. If the
 * registers read PA9 MODE=2 AF=1 / CC2E=1 MOE=1 CEN=1 and CNT spans 0..ARR but
 * the camera shows nothing, the carrier IS being driven onto PA9 and the fault
 * is physical (wiring/pin/module), not firmware.
 */
/*============================================================================*/
void infrared_ext_tx_selftest(void)
{
	uint8_t saved = m1_ir_ext_on;
	char l0[24], l1[24], l2[24];
	uint32_t ccer, bdtr, cr1, afrh, moder, arr, c, t0;
	uint32_t cnt_min = 0xFFFFFFFFu, cnt_max = 0u;

	m1_ir_ext_on = 1;                                  /* force external path */
	infrared_encode_sys_init();                        /* PA9 AF1/TIM1_CH2, +5V on */
	irsnd_set_carrier_freq(IR_ENCODE_CARRIER_FREQ_38_KHZ);
	irsnd_on();                                        /* continuous carrier */

	cr1   = Timerhdl_IrCarrier.Instance->CR1;
	ccer  = Timerhdl_IrCarrier.Instance->CCER;
	bdtr  = Timerhdl_IrCarrier.Instance->BDTR;
	arr   = Timerhdl_IrCarrier.Instance->ARR;
	moder = GPIOA->MODER;
	afrh  = GPIOA->AFR[1];                             /* AFRH: pins 8..15 */

	/* Sample the counter for 5 ms: if it spans 0..ARR the timer is really
	   oscillating (so PA9 carries a 38 kHz square wave, not a DC level). */
	t0 = HAL_GetTick();
	while ((HAL_GetTick() - t0) < 5u)
	{
		c = Timerhdl_IrCarrier.Instance->CNT;
		if (c < cnt_min) cnt_min = c;
		if (c > cnt_max) cnt_max = c;
	}

	snprintf(l0, sizeof(l0), "PA9 MODE=%lu AF=%lu",
	         (unsigned long)((moder >> 18) & 0x3u), (unsigned long)((afrh >> 4) & 0xFu));
	snprintf(l1, sizeof(l1), "CC2E=%lu MOE=%lu CEN=%lu",
	         (unsigned long)((ccer >> 4) & 1u), (unsigned long)((bdtr >> 15) & 1u),
	         (unsigned long)(cr1 & 1u));
	snprintf(l2, sizeof(l2), "CNT %lu-%lu ARR=%lu",
	         (unsigned long)cnt_min, (unsigned long)cnt_max, (unsigned long)arr);

	m1_u8g2_firstpage();
	u8g2_SetDrawColor(&m1_u8g2, M1_DISP_DRAW_COLOR_TXT);
	u8g2_SetFont(&m1_u8g2, M1_DISP_SUB_MENU_FONT_N);
	u8g2_DrawStr(&m1_u8g2, 2, 8,  "Ext TX self-test PA9");
	u8g2_DrawStr(&m1_u8g2, 2, 20, l0);
	u8g2_DrawStr(&m1_u8g2, 2, 31, l1);
	u8g2_DrawStr(&m1_u8g2, 2, 42, l2);
	u8g2_DrawStr(&m1_u8g2, 2, 56, "ON 4s: cam + meter PA9");
	m1_u8g2_nextpage();

	vTaskDelay(pdMS_TO_TICKS(4000));                   /* hold carrier for camera check */

	irsnd_off();
	infrared_encode_sys_deinit();      /* leaves rail on (m1_ir_ext_on still 1) */
	m1_ir_ext_on = saved;
	infrared_ext_power(saved);         /* restore rail to the real toggle state */
} // void infrared_ext_tx_selftest(void)



/*============================================================================*/
/**
  * This is a callback function for the software timer
  * It's used as a delay function for the Tx task
  *
  */
/*============================================================================*/
static void infrared_encode_timer_cb(TimerHandle_t xTimer)
{
	S_M1_Main_Q_t q_item;

	q_item.q_data.ir_tx_data = 1; // any value, not used
	q_item.q_evt_type = Q_EVENT_IRRED_TX;
	/* Non-blocking (0): runs in the timer-service task — a blocking send wedges
	 * every software timer if main_q_hdl is full. See battery_info_timer. */
	(void)xQueueSend(main_q_hdl, &q_item, 0);
} // static void infrared_encode_timer_cb(TimerHandle_t xTimer)
