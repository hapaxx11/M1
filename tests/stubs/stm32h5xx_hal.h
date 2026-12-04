/* Minimal stm32h5xx_hal.h stub for host-side unit tests.
 * Provides only the types and macros referenced by m1_io_defs.h,
 * m1_sub_ghz.h, and m1_sub_ghz_decenc.h. */
#ifndef STM32H5XX_HAL_H_STUB
#define STM32H5XX_HAL_H_STUB

#include <stdint.h>

/* GPIO type */
typedef struct { uint32_t dummy; } GPIO_TypeDef;

/* Timer, DMA, EXTI handle types */
typedef struct { uint32_t CCER; } TIM_TypeDef;
typedef struct {
    TIM_TypeDef *Instance;
    struct {
        uint32_t Prescaler;
        uint32_t CounterMode;
        uint32_t Period;
        uint32_t ClockDivision;
        uint32_t AutoReloadPreload;
    } Init;
} TIM_HandleTypeDef;
typedef struct { uint32_t MasterOutputTrigger; uint32_t MasterSlaveMode; } TIM_MasterConfigTypeDef;
typedef struct {
    uint32_t OCMode;
    uint32_t Pulse;
    uint32_t OCPolarity;
    uint32_t OCIdleState;
    uint32_t OCNPolarity;
    uint32_t OCFastMode;
    uint32_t OCNIdleState;
} TIM_OC_InitTypeDef;
typedef struct { uint32_t dummy; } DMA_HandleTypeDef;
typedef struct { uint32_t dummy; } EXTI_HandleTypeDef;
typedef struct { uint32_t dummy; } SD_HandleTypeDef;

/* GPIO pin macros */
#define GPIO_PIN_0   ((uint16_t)0x0001)
#define GPIO_PIN_1   ((uint16_t)0x0002)
#define GPIO_PIN_2   ((uint16_t)0x0004)
#define GPIO_PIN_3   ((uint16_t)0x0008)
#define GPIO_PIN_4   ((uint16_t)0x0010)
#define GPIO_PIN_5   ((uint16_t)0x0020)
#define GPIO_PIN_6   ((uint16_t)0x0040)
#define GPIO_PIN_7   ((uint16_t)0x0080)
#define GPIO_PIN_8   ((uint16_t)0x0100)
#define GPIO_PIN_9   ((uint16_t)0x0200)
#define GPIO_PIN_10  ((uint16_t)0x0400)
#define GPIO_PIN_11  ((uint16_t)0x0800)
#define GPIO_PIN_12  ((uint16_t)0x1000)
#define GPIO_PIN_13  ((uint16_t)0x2000)
#define GPIO_PIN_14  ((uint16_t)0x4000)
#define GPIO_PIN_15  ((uint16_t)0x8000)

/* GPIO port instances */
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#endif
static GPIO_TypeDef _stub_gpioa, _stub_gpiob, _stub_gpioc, _stub_gpiod, _stub_gpioe;
static TIM_TypeDef  _stub_tim1;
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#define GPIOA (&_stub_gpioa)
#define GPIOB (&_stub_gpiob)
#define GPIOC (&_stub_gpioc)
#define GPIOD (&_stub_gpiod)
#define GPIOE (&_stub_gpioe)

/* Clock enable macros (no-ops) */
#define __HAL_RCC_TIM1_CLK_ENABLE()   ((void)0)
#define __HAL_RCC_TIM1_CLK_DISABLE()  ((void)0)
#define __HAL_RCC_GPIOA_CLK_ENABLE()  ((void)0)
#define __HAL_RCC_GPIOB_CLK_ENABLE()  ((void)0)
#define __HAL_RCC_GPIOC_CLK_ENABLE()  ((void)0)
#define __HAL_RCC_GPIOD_CLK_ENABLE()  ((void)0)
#define __HAL_RCC_GPIOE_CLK_ENABLE()  ((void)0)

/* Timer/IRQ defines */
#define TIM1        (&_stub_tim1)
#define TIM1_CC_IRQn    0
#define TIM1_UP_IRQn    0
#define TIM_CHANNEL_1   0x0000
#define TIM_CHANNEL_4   0x000C
#define HAL_TIM_ACTIVE_CHANNEL_1 0x01
#define HAL_TIM_ACTIVE_CHANNEL_4 0x08
#define GPIO_AF1_TIM1   0x01

/* SPI handle type (referenced by some headers) */
typedef struct { uint32_t dummy; } SPI_HandleTypeDef;
typedef struct { uint32_t dummy; } UART_HandleTypeDef;

/* HAL tick counter — returns 0 in host-side tests (no real timer) */
static inline uint32_t HAL_GetTick(void) { return 0; }

/* Windows-style typedefs used by lfrfid.h macros */
#ifndef BYTE
typedef uint8_t  BYTE;
#endif
#ifndef WORD
typedef uint16_t WORD;
#endif
#ifndef DWORD
typedef uint32_t DWORD;
#endif

#define HAL_OK 0
#define TIM_COUNTERMODE_UP 0
#define TIM_CLOCKDIVISION_DIV1 0
#define TIM_AUTORELOAD_PRELOAD_DISABLE 0
#define TIM_TRGO_RESET 0
#define TIM_MASTERSLAVEMODE_DISABLE 0
#define TIM_OCMODE_PWM1 0
#define TIM_OCPOLARITY_HIGH 0
#define TIM_OCIDLESTATE_RESET 0
#define TIM_OCNPOLARITY_HIGH 0
#define TIM_OCFAST_DISABLE 0
#define TIM_OCNIDLESTATE_RESET 0
#define TIM_CCER_CC1NE 0x04U
#define TIM_CCER_CC1E 0x01U
#define TIM_CCxN_ENABLE 0x04U
#define TIM_CCx_ENABLE 0x01U
#define IR_ENCODE_CARRIER_PRESCALE_FACTOR 2U
#define IR_OTA_PULSE_BIT_MASK 0x8000U
#define IR_OTA_SPACE_BIT_MASK 0x7FFFU

static inline uint32_t HAL_RCC_GetPCLK2Freq(void) { return 250000000U; }
static inline int HAL_TIM_PWM_Init(TIM_HandleTypeDef *htim) { (void)htim; return HAL_OK; }
static inline int HAL_TIMEx_MasterConfigSynchronization(TIM_HandleTypeDef *htim, TIM_MasterConfigTypeDef *cfg) { (void)htim; (void)cfg; return HAL_OK; }
static inline int HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *htim, TIM_OC_InitTypeDef *cfg, uint32_t channel) { (void)htim; (void)cfg; (void)channel; return HAL_OK; }
static inline int HAL_TIM_PWM_Start(TIM_HandleTypeDef *htim, uint32_t channel) { (void)htim; (void)channel; return HAL_OK; }
static inline int HAL_TIM_PWM_Stop(TIM_HandleTypeDef *htim, uint32_t channel) { (void)htim; (void)channel; return HAL_OK; }
static inline int HAL_TIMEx_PWMN_Start(TIM_HandleTypeDef *htim, uint32_t channel) { (void)htim; (void)channel; return HAL_OK; }
static inline int HAL_TIMEx_PWMN_Stop(TIM_HandleTypeDef *htim, uint32_t channel) { (void)htim; (void)channel; return HAL_OK; }
static inline void Error_Handler(void) {}

#endif /* STM32H5XX_HAL_H_STUB */
