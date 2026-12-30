/* See COPYING.txt for license details. */

/*
 * lfrfid.c
 *
 *      Author: thomas
 */

/*************************** I N C L U D E S **********************************/
#include <stdbool.h>

#include "app_freertos.h"
#include "cmsis_os.h"
#include "main.h"
#include "m1_lcd.h"
#include "m1_lp5814.h"
#include "m1_bq27421.h"
#include "m1_power_ctl.h"
#include "m1_bq25896.h"
#include "m1_log_debug.h"
#include "m1_i2c.h"
#include "m1_rf_spi.h"
#include "m1_sdcard.h"
#include "m1_esp32_hal.h"
#include "uiView.h"
#include "privateprofilestring.h"
#include "m1_wdt_hw.h"
#include "lfrfid.h"
#include "lfrfid_raw_emulate.h"
#include "lfrfid_tpms_power.h"

#define M1_LOGDB_TAG	"RFID"

/*************************** D E F I N E S ************************************/
#define LFRFID_QUEUE_ITEMS_MAX_N		10

/* Must cover one full carrier cycle (all dwells) plus margin so PSK, the last
 * carrier, still receives a full dwell before the timeout fires. */
#define LFRFID_READ_TIMEOUT_MS   (LFRFID_CARRIER_CYCLE_MS + 2000)
#define LFRFID_CARRIER_STABILIZE_MS  50
//************************** C O N S T A N T **********************************/

//************************** S T R U C T U R E S *******************************

/***************************** V A R I A B L E S ******************************/
TaskHandle_t	lfrfid_task_hdl;
TaskHandle_t	lfrfid_rx_task_hdl;
QueueHandle_t	lfrfid_q_hdl;
TimerHandle_t 	lfrfid_read_timeout_handle;
TimerHandle_t	lfrfid_carrier_switch_handle;
volatile lfrfid_carrier_t lfrfid_current_carrier;
static volatile lfrfid_read_mode_t s_read_mode = LFRFID_READ_MODE_AUTO;
static StreamBufferHandle_t s_raw_capture_stream = NULL;
static volatile bool s_raw_capture_active = false;
static volatile uint32_t s_raw_capture_overruns = 0;

void lfrfid_raw_capture_attach(StreamBufferHandle_t stream)
{
    s_raw_capture_overruns = 0;
    s_raw_capture_stream = stream;
    s_raw_capture_active = stream != NULL;
}

void lfrfid_raw_capture_detach(void)
{
    s_raw_capture_active = false;
    s_raw_capture_stream = NULL;
}

uint32_t lfrfid_raw_capture_overruns(void)
{
    return s_raw_capture_overruns;
}

void lfrfid_set_read_mode(lfrfid_read_mode_t mode)
{
    if (mode > LFRFID_READ_MODE_ASK_125_ONLY) mode = LFRFID_READ_MODE_AUTO;
    s_read_mode = mode;
}

LFRFID_TAG_INFO lfrfid_tag_info;
LFRFID_TAG_INFO *lfrfid_tag_info_back;
LFRFIDProgram *lfrfid_program;
lfrfid_state_t lfrfid_state;
uint32_t 	   lfrfid_write_count;
uint32_t       lfrfid_write_password;

StaticStreamBuffer_t sb_ctrl;
uint8_t sb_storage[LFR_SBUF_BYTES];
StreamBufferHandle_t lfrfid_sb_hdl;
static int lfrfid_lock = 0;
static lfrfid_tpms_power_state_t lfrfid_tpms_activation_state = 0U;
static uint32_t lfrfid_tpms_activation_started_ms = 0U;
/********************* F U N C T I O N   P R O T O T Y P E S ******************/

static void lfrfidThread(void *param);
static void lfrfid_rxThread(void *param);
static void lfrfid_tpms_activation_cleanup(void);

/*************** F U N C T I O N   I M P L E M E N T A T I O N ****************/

/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
static void lfrfid_stream_init(void)
{
	lfrfid_sb_hdl = xStreamBufferCreateStatic(
        LFR_SBUF_BYTES,
        LFR_TRIGGER_BYTES,
        sb_storage,
        &sb_ctrl
    );
    configASSERT(lfrfid_sb_hdl);
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
static void lfrfid_stream_deinit(void)
{

	if(lfrfid_sb_hdl)
	{
		vStreamBufferDelete(lfrfid_sb_hdl);
		lfrfid_sb_hdl = NULL;
	}
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
static void lfrfid_read_timeout_cb(TimerHandle_t xTimer)
{
    (void)xTimer;

    // TODO:
    m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_READ_TIMEOUT);
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void lfrfid_read_timeout_timer_create(void)
{
    if (lfrfid_read_timeout_handle != NULL)
        return;

    lfrfid_read_timeout_handle = xTimerCreate(
        "LFRFID_RD_TO",                    // pcTimerName
        pdMS_TO_TICKS(LFRFID_READ_TIMEOUT_MS), // xTimerPeriodInTicks
        pdFALSE,                           // uxAutoReload: pdFALSE=oneshot
        (void *)0,                         // pvTimerID
        lfrfid_read_timeout_cb             // pxCallbackFunction
    );

    configASSERT(lfrfid_read_timeout_handle != NULL);
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void lfrfid_read_timeout_timer_delete(void)
{
    if (lfrfid_read_timeout_handle == NULL)
        return;

    (void)xTimerStop(lfrfid_read_timeout_handle, 0);

    (void)xTimerDelete(lfrfid_read_timeout_handle, portMAX_DELAY);

    lfrfid_read_timeout_handle = NULL;
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void lfrfid_read_timeout_start(void)
{
    //(void)xTimerStop(lfrfid_read_timeout_handle, 0);
    (void)xTimerChangePeriod(lfrfid_read_timeout_handle,
                             pdMS_TO_TICKS(LFRFID_READ_TIMEOUT_MS), 0);
    //(void)xTimerStart(lfrfid_read_timeout_handle, 0);
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void lfrfid_read_timeout_stop(void)
{
    (void)xTimerStop(lfrfid_read_timeout_handle, 0);
}


/*============================================================================*/
/* Carrier auto-switch timer (ASK <-> PSK)                                    */
/*============================================================================*/
static void lfrfid_carrier_switch_cb(TimerHandle_t xTimer)
{
    (void)xTimer;
    m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_CARRIER_SWITCH);
}

void lfrfid_carrier_switch_timer_create(void)
{
    if (lfrfid_carrier_switch_handle != NULL)
        return;

    lfrfid_carrier_switch_handle = xTimerCreate(
        "LFRFID_CS",
        pdMS_TO_TICKS(LFRFID_CARRIER_SWITCH_MS),
        pdTRUE,                                     /* auto-reload */
        (void *)0,
        lfrfid_carrier_switch_cb
    );
    configASSERT(lfrfid_carrier_switch_handle != NULL);
}

void lfrfid_carrier_switch_timer_delete(void)
{
    if (lfrfid_carrier_switch_handle == NULL)
        return;
    (void)xTimerStop(lfrfid_carrier_switch_handle, 0);
    (void)xTimerDelete(lfrfid_carrier_switch_handle, portMAX_DELAY);
    lfrfid_carrier_switch_handle = NULL;
}

void lfrfid_carrier_switch_timer_start(void)
{
    (void)xTimerChangePeriod(lfrfid_carrier_switch_handle,
                             pdMS_TO_TICKS(LFRFID_CARRIER_SWITCH_MS), 0);
}

void lfrfid_carrier_switch_timer_stop(void)
{
    (void)xTimerStop(lfrfid_carrier_switch_handle, 0);
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void lfrfid_Init(void)
{
	BaseType_t ret;
	size_t free_heap;

	lfrfid_q_hdl = xQueueCreate(LFRFID_QUEUE_ITEMS_MAX_N, sizeof(S_M1_Main_Q_t));
	assert(lfrfid_q_hdl != NULL);

	ret = xTaskCreate(lfrfidThread, "lfrfid_task_n", M1_TASK_STACK_SIZE_1024, NULL, TASK_PRIORITY_SYS_INIT, &lfrfid_task_hdl);
	assert(ret==pdPASS);
	assert(lfrfid_task_hdl!=NULL);
	free_heap = xPortGetFreeHeapSize();
	assert(free_heap >= M1_LOW_FREE_HEAP_WARNING_SIZE);

	lfrfid_stream_init();

	ret = xTaskCreate(lfrfid_rxThread, "lfrfid_rx_task_n", M1_TASK_STACK_SIZE_4096, NULL, TASK_PRIORITY_SYS_INIT, &lfrfid_rx_task_hdl);
	assert(ret==pdPASS);
	assert(lfrfid_rx_task_hdl!=NULL);
	free_heap = xPortGetFreeHeapSize();
	assert(free_heap >= M1_LOW_FREE_HEAP_WARNING_SIZE);

	lfrfid_read_timeout_timer_create();
	lfrfid_carrier_switch_timer_create();
	lfrfid_current_carrier = LFRFID_CARRIER_ASK;
	s_read_mode = LFRFID_READ_MODE_AUTO;

	set_line_buffer_size(512);

	lfrfid_encoded_data.data = malloc(sizeof(Encoded_Data_t)*ENCODED_DATA_MAX);
	assert(lfrfid_encoded_data.data!=NULL);
	free_heap = xPortGetFreeHeapSize();
	assert(free_heap >= M1_LOW_FREE_HEAP_WARNING_SIZE);

	lfrfid_program = malloc(sizeof(LFRFIDProgram));
	assert(lfrfid_program!=NULL);
	free_heap = xPortGetFreeHeapSize();
	assert(free_heap >= M1_LOW_FREE_HEAP_WARNING_SIZE);

	lfrfid_tag_info_back = malloc(sizeof(LFRFID_TAG_INFO));
	assert(lfrfid_tag_info_back!=NULL);
	free_heap = xPortGetFreeHeapSize();
	assert(free_heap >= M1_LOW_FREE_HEAP_WARNING_SIZE);
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void lfrfid_DeInit(void)
{
	lfrfid_raw_emulate_stop();
	if(lfrfid_task_hdl)
	{
		vTaskDelete(lfrfid_task_hdl);
		lfrfid_task_hdl = NULL;
	}

	lfrfid_tpms_activation_cleanup();

	if(lfrfid_q_hdl)
	{
		vQueueDelete(lfrfid_q_hdl);
		lfrfid_q_hdl = NULL;
	}

	if(lfrfid_rx_task_hdl)
	{
		vTaskDelete(lfrfid_rx_task_hdl);
		lfrfid_rx_task_hdl = NULL;
	}

	lfrfid_read_timeout_timer_delete();
	lfrfid_carrier_switch_timer_delete();

	lfrfid_stream_deinit();

	safe_free((void**)&lfrfid_encoded_data.data);
	safe_free((void**)&lfrfid_program);
	safe_free((void**)&lfrfid_tag_info_back);
	lfrfid_state = LFRFID_STATE_IDLE;
	lfrfid_lock = 0;
}

bool lfrfid_read_active(void)
{
	return lfrfid_lock != 0;
}

void lfrfid_emulate_stop_sync(void)
{
	lfrfid_state = LFRFID_STATE_IDLE;
	lfrfid_lock = 0;
	lfrfid_emul_hw_deinit();
	lfrfid_raw_emulate_stop();
}

bool lfrfid_tpms_activation_request(bool active)
{
	if(lfrfid_q_hdl == NULL)
		return false;

	S_M1_Main_Q_t q_item = {
		.q_evt_type = active ? Q_EVENT_UI_LFRFID_TPMS_ACTIVATE_START :
			Q_EVENT_UI_LFRFID_TPMS_ACTIVATE_STOP,
	};
	return xQueueSend(lfrfid_q_hdl, &q_item, 0U) == pdTRUE;
}

static void lfrfid_tpms_activation_cleanup(void)
{
	if(!lfrfid_tpms_power_is_active(lfrfid_tpms_activation_state))
		return;

	lfrfid_tpms_activation_stop(
		lfrfid_tpms_power_was_enabled(lfrfid_tpms_activation_state));
	lfrfid_tpms_activation_state = 0U;
	lfrfid_tpms_activation_started_ms = 0U;
	lfrfid_lock = 0;
	if(lfrfid_state == LFRFID_STATE_EMULATE)
		lfrfid_state = LFRFID_STATE_IDLE;
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void task_suspend_safe(TaskHandle_t xHandle)
{
#if 1
	TaskStatus_t xTaskDetails;

	vTaskGetInfo(xHandle, &xTaskDetails, pdTRUE, eInvalid);
	if (xTaskDetails.eCurrentState != eSuspended) {
		vTaskSuspend(xHandle);
	}
#endif
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void task_resume_safe(TaskHandle_t xHandle)
{
#if 1
	TaskStatus_t xTaskDetails;

	vTaskGetInfo(xHandle, &xTaskDetails, pdTRUE, eInvalid);
	if (xTaskDetails.eCurrentState == eSuspended) {
		vTaskResume(xHandle);
	}
#endif
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
inline void safe_free(void **pp)
{
    if (pp && *pp) {
        free(*pp);
        *pp = NULL;
    }
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
static void bytes_to_u32_be(const uint8_t in_data[], uint32_t out_data[], int size)
{
    for (int i = 0; i < size; i++) {
    	out_data[i] =
            ((uint32_t)in_data[i * 4 + 0] << 24) |
            ((uint32_t)in_data[i * 4 + 1] << 16) |
            ((uint32_t)in_data[i * 4 + 2] <<  8) |
            ((uint32_t)in_data[i * 4 + 3] <<  0);
    }
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
static void bytes_to_u32_le(const uint8_t in_data[], uint32_t out_data[], int size)
{
    for (int i = 0; i < size; i++) {
    	out_data[i] =
            ((uint32_t)in_data[i * 4 + 0] <<  0) |
            ((uint32_t)in_data[i * 4 + 1] <<  8) |
            ((uint32_t)in_data[i * 4 + 2] << 16) |
            ((uint32_t)in_data[i * 4 + 3] << 24);
    }
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void bytes_to_u32_array(BitOrder order, const uint8_t in_data[], uint32_t out_data[], int size)
{
	if(order == BIT_ORDER_LSB_FIRST)
		bytes_to_u32_le(in_data,out_data,size);
	else
		bytes_to_u32_be(in_data,out_data,size);
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
//lfrfid_evt_t sample_data[120];
void lfrfid_rxThread(void *param)
{
	uint8_t  batch_buf[LFR_TRIGGER_BYTES];
	memset(batch_buf,0,sizeof(batch_buf));

	lfrfid_decoder_begin();
	while(1)
	{
        size_t n = xStreamBufferReceive(lfrfid_sb_hdl, batch_buf, sizeof(batch_buf), LFR_RX_TIMEOUT);

        if(n == 0 || lfrfid_lock == 0){
            continue;
        }

        /* The RX task runs at TASK_PRIORITY_SYS_INIT (highest), so it can
         * starve the WDT task under sustained decode load during a long scan.
         * Kick the IWDG on every non-empty batch so the 16 s watchdog window
         * does not expire while continuously decoding RFID edges. */
        m1_wdt_reset();

        if (s_raw_capture_active && s_raw_capture_stream != NULL) {
            size_t forwarded = xStreamBufferSend(s_raw_capture_stream, batch_buf, n, 0);
            if (forwarded != n) s_raw_capture_overruns++;
            vTaskDelay(1);
            continue;
        }

        /* Determine which feature set to try based on current carrier.
         * The 125/128/134.2 kHz carriers all select the ASK feature set (this
         * routes to the ASK decoders, e.g. FDX-B with its own timing windows
         * and FDX-A via the separate fsk_symbol_feed() path); PSK selects the
         * PSK feature set.  Carrier choice does not by itself imply a tag is
         * decodable — that depends on the registered decoders. */
        uint32_t active_feature = lfrfid_carrier_is_psk(lfrfid_current_carrier)
                                  ? LFRFIDFeaturePSK : LFRFIDFeatureASK;

        uint16_t total_events = n / LFR_ITEM_SIZE;
        uint8_t CHUNK_SIZE = FRAME_CHUNK_SIZE>>1;
        lfrfid_evt_t* p = (lfrfid_evt_t*)batch_buf;

        for (int i = 0; i < total_events; i += CHUNK_SIZE)
        {
            uint16_t events_to_process = (total_events - i < CHUNK_SIZE) ? (total_events - i) : CHUNK_SIZE;

            for(int protoIdx=LFRFIDProtocolEM4100; protoIdx<LFRFIDProtocolMax; protoIdx++)
            {
                /* Only run decoders that match the current carrier mode */
                if(lfrfid_protocols[protoIdx] &&
                   (lfrfid_protocols[protoIdx]->features & active_feature))
                {
                    if(lfrfid_decoder_execute(protoIdx, &p[i], events_to_process))
                    {
                        lfrfid_tag_info.protocol = protoIdx;
                        m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_LFRFID_TAG_DETECTED);
                        break;  /* first match wins — stop checking other protocols */
                    }
                }
            }
        }

	}
}


/*============================================================================*/
/**
  * @brief
  * @param
  * @retval
  */
/*============================================================================*/
void lfrfidThread(void *param)
{
	S_M1_Main_Q_t q_item;
	BaseType_t ret;

	while(1)
	{
		TickType_t wait_ticks = portMAX_DELAY;
		if(lfrfid_tpms_power_is_active(lfrfid_tpms_activation_state))
		{
			uint32_t elapsed_ms = HAL_GetTick() - lfrfid_tpms_activation_started_ms;
			if(elapsed_ms >= LFRFID_TPMS_ACTIVATION_MAX_MS)
			{
				lfrfid_tpms_activation_cleanup();
				continue;
			}

			wait_ticks = pdMS_TO_TICKS(LFRFID_TPMS_ACTIVATION_MAX_MS - elapsed_ms);
			if(wait_ticks == 0U)
				wait_ticks = 1U;
		}

		ret = xQueueReceive(lfrfid_q_hdl, &q_item, wait_ticks);
		if (ret==pdTRUE)
		{
			if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
			{
				lfrfid_lock = 0;

				lfrfid_read_timeout_stop();
				lfrfid_carrier_switch_timer_stop();

				lfrfid_read_hw_deinit();
				osDelay(10);

				task_suspend_safe(lfrfid_rx_task_hdl);

				m1_app_send_q_message(main_q_hdl, Q_EVENT_LFRFID_TAG_DETECTED);
			} // else if ( q_item.q_evt_type==Q_EVENT_LFRFID_TAG_DETECTED )
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_START_READ)
			{
				if(lfrfid_lock)
					continue;

				task_resume_safe(lfrfid_rx_task_hdl);

				lfrfid_isr_init();
				lfrfid_current_carrier = lfrfid_carrier_first_for_mode(s_read_mode);
				uint32_t initial_freq;
				float initial_duty;
				lfrfid_carrier_params(lfrfid_current_carrier, &initial_freq, &initial_duty);
				lfrfid_read_hw_init_ex(initial_freq, initial_duty);
				lfrfid_decoder_begin();
				lfrfid_tag_info_init();

				lfrfid_read_timeout_start();
				lfrfid_carrier_switch_timer_start();

				lfrfid_state = LFRFID_STATE_READ;
				lfrfid_lock = 1;
				// RFID_PULL output LOW (MUTE OFF - DET)
				HAL_GPIO_WritePin(RFID_PULL_GPIO_Port, RFID_PULL_Pin, GPIO_PIN_RESET);
				//READ_STEP = RFIN_PREAMBLE;
				osDelay(50);
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_CARRIER_SWITCH)
			{
				if(lfrfid_lock && lfrfid_state == LFRFID_STATE_READ)
				{
					/* Cycle carrier: ASK 125k -> ASK 128k -> ASK 134.2k -> PSK -> ...
					 * Excitation only; decoding depends on the registered decoders. */
					uint32_t carrier_freq;
					float    carrier_duty;

					lfrfid_current_carrier =
						lfrfid_carrier_next_for_mode(lfrfid_current_carrier, s_read_mode);
					lfrfid_carrier_params(lfrfid_current_carrier,
					                      &carrier_freq, &carrier_duty);
					lfrfid_carrier_switch(carrier_freq, carrier_duty);
					/* Reset decoders after carrier switch */
					lfrfid_isr_init();
					lfrfid_decoder_begin();
					/* Brief stabilization delay */
					osDelay(LFRFID_CARRIER_STABILIZE_MS);
				}
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_TPMS_ACTIVATE_START)
			{
				bool supply_was_enabled;
				if(!lfrfid_tpms_power_is_active(lfrfid_tpms_activation_state) &&
				   !lfrfid_lock &&
				   lfrfid_state == LFRFID_STATE_IDLE &&
				   lfrfid_tpms_activation_start(&supply_was_enabled))
				{
					lfrfid_tpms_activation_state =
						lfrfid_tpms_power_started(supply_was_enabled);
					lfrfid_tpms_activation_started_ms = HAL_GetTick();
					lfrfid_lock = 1;
					lfrfid_state = LFRFID_STATE_EMULATE;
				}
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_TPMS_ACTIVATE_STOP)
			{
				lfrfid_tpms_activation_cleanup();
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_STOP)
			{
				if(rfid_rxtx_is_taking_this_irq)
				{

					lfrfid_lock = 0;

					lfrfid_read_timeout_stop();
					lfrfid_carrier_switch_timer_stop();
					lfrfid_read_hw_deinit();
					osDelay(10);

					task_suspend_safe(lfrfid_rx_task_hdl);
					lfrfid_state = LFRFID_STATE_IDLE;
				}

			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_EMULATE)
			{
				lfrfid_encoder_begin(lfrfid_tag_info.protocol,&lfrfid_tag_info);
				lfrfid_encoder_send(lfrfid_tag_info.protocol,NULL);

			    rfid_rxtx_is_taking_this_irq = 1;
				lfrfid_state = LFRFID_STATE_EMULATE;

			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_RAW_EMULATE)
			{
				if(lfrfid_encoded_data.length > 0 && lfrfid_encoded_data.data != NULL)
				{
					lfrfid_state = LFRFID_STATE_EMULATE;
					lfrfid_encoded_data.index = 0;
					lfrfid_emul_hw_init();
					rfid_rxtx_is_taking_this_irq = 1;
					lfrfid_lock = 1;
				}
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_RAW_REFILL)
			{
				lfrfid_raw_emulate_refill();
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_EMULATE_STOP)
			{
				lfrfid_emulate_stop_sync();
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_WRITE ||
			        q_item.q_evt_type==Q_EVENT_UI_LFRFID_WRITE_PASSWORD)
			{
				bool set_password = q_item.q_evt_type == Q_EVENT_UI_LFRFID_WRITE_PASSWORD;
				if(lfrfid_write_count)
				{
					lfrfid_lock = 0;
					lfrfid_state = LFRFID_STATE_IDLE;

					rfid_rxtx_is_taking_this_irq = 1; // dummy
					lfrfid_read_timeout_stop();
					lfrfid_read_hw_deinit();
					osDelay(10);

					task_suspend_safe(lfrfid_rx_task_hdl);
					HAL_GPIO_WritePin(RFID_PULL_GPIO_Port, RFID_PULL_Pin, GPIO_PIN_SET);
					osDelay(52);
				}

				lfrfid_write_count++;

				lfrfid_state = LFRFID_STATE_WRITE;
				lfrfid_program->type = LFRFIDProgramTypeT5577;
				lfrfid_write_begin(lfrfid_tag_info.protocol,&lfrfid_tag_info, lfrfid_program);
				if (set_password)
					t5577_execute_write_with_password(lfrfid_program, lfrfid_write_password);
				else
					lfrfid_write_send(lfrfid_tag_info.protocol, NULL);

				osDelay(1000);
				lfrfid_state = LFRFID_STATE_IDLE;
#if 0
				m1_app_send_q_message(lfrfid_q_hdl, Q_EVENT_UI_LFRFID_WRITE_DONE);
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_WRITE_DONE)
			{
#endif
				lfrfid_lock = 0;
				m1_app_send_q_message(main_q_hdl, Q_EVENT_UI_LFRFID_WRITE_DONE);
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_READ_TIMEOUT)
			{
				//lfrfid_lock = 0;
				m1_app_send_q_message(main_q_hdl, Q_EVENT_UI_LFRFID_READ_TIMEOUT);
			}
			else if(q_item.q_evt_type==Q_EVENT_UI_LFRFID_WRITE_STOP)
			{
				lfrfid_lock = 0;
				lfrfid_state = LFRFID_STATE_IDLE;

				rfid_rxtx_is_taking_this_irq = 1; // dummy
				lfrfid_read_timeout_stop();
				lfrfid_read_hw_deinit();
				osDelay(10);
				task_suspend_safe(lfrfid_rx_task_hdl);
			}
		} // if (ret==pdTRUE)
		else if(lfrfid_tpms_power_is_active(lfrfid_tpms_activation_state))
		{
			lfrfid_tpms_activation_cleanup();
		}
	}
}
