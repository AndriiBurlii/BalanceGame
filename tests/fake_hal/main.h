#ifndef FAKE_MAIN_H
#define FAKE_MAIN_H
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { unsigned ClockPrescaler, Resolution, DataAlign, ScanConvMode, EOCSelection, NbrOfConversion, ExternalTrigConv, ExternalTrigConvEdge, Overrun, SamplingTimeCommon1, SamplingTimeCommon2, TriggerFrequencyMode; } ADC_InitTypeDef;
typedef struct { void *Instance; ADC_InitTypeDef Init; } ADC_HandleTypeDef;
typedef struct { unsigned Channel, Rank, SamplingTime; } ADC_ChannelConfTypeDef;
#define ADC1 ((void *)1)
#define GPIOA ((void *)2)
#define GPIO_PIN_4 4u
#define GPIO_PIN_SET 1u
#define GPIO_PIN_RESET 0u
#define ADC_CLOCK_SYNC_PCLK_DIV2 1u
#define ADC_RESOLUTION_12B 2u
#define ADC_DATAALIGN_RIGHT 3u
#define ADC_SCAN_SEQ_FIXED 4u
#define ADC_EOC_SINGLE_CONV 5u
#define ADC_SOFTWARE_START 6u
#define ADC_EXTERNALTRIGCONVEDGE_NONE 7u
#define ADC_OVR_DATA_OVERWRITTEN 8u
#define ADC_SAMPLETIME_160CYCLES_5 9u
#define ADC_TRIGGER_FREQ_LOW 10u
#define ADC_CHANNEL_0 0u
#define ADC_RANK_CHANNEL_NUMBER 11u
#define ADC_SAMPLINGTIME_COMMON_1 12u
#define __HAL_RCC_ADC_CLK_ENABLE() ((void)0)
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *);
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *, ADC_ChannelConfTypeDef *);
HAL_StatusTypeDef HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *);
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *);
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *, uint32_t);
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *);
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *);
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *);
void HAL_GPIO_WritePin(void *, unsigned, unsigned);
#endif
