#include "board.h"
#include "main.h"

/* PA0: one 12-bit conversion. Publish a sample only after a clean stop. */
static ADC_HandleTypeDef pot_adc;
static bool configured;

static bool configure_pot(void) {
    ADC_ChannelConfTypeDef channel = {0};
    pot_adc = (ADC_HandleTypeDef){0};
    pot_adc.Instance = ADC1;
    pot_adc.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV2;
    pot_adc.Init.Resolution = ADC_RESOLUTION_12B;
    pot_adc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    pot_adc.Init.ScanConvMode = ADC_SCAN_SEQ_FIXED;
    pot_adc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    pot_adc.Init.NbrOfConversion = 1;
    pot_adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    pot_adc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    pot_adc.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
    pot_adc.Init.SamplingTimeCommon1 = ADC_SAMPLETIME_160CYCLES_5;
    pot_adc.Init.SamplingTimeCommon2 = ADC_SAMPLETIME_160CYCLES_5;
    pot_adc.Init.TriggerFrequencyMode = ADC_TRIGGER_FREQ_LOW;
    channel.Channel = ADC_CHANNEL_0;
    channel.Rank = ADC_RANK_CHANNEL_NUMBER;
    channel.SamplingTime = ADC_SAMPLINGTIME_COMMON_1;
    if (HAL_ADC_Init(&pot_adc) != HAL_OK ||
        HAL_ADC_ConfigChannel(&pot_adc, &channel) != HAL_OK ||
        HAL_ADCEx_Calibration_Start(&pot_adc) != HAL_OK) {
        (void)HAL_ADC_DeInit(&pot_adc);
        return false;
    }
    return true;
}

bool board_read_pot(uint16_t *value) {
    if (!value) return false;
    if (!configured) configured = configure_pot();
    if (!configured) return false;
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_SET);
    HAL_StatusTypeDef started = HAL_ADC_Start(&pot_adc);
    bool ok = started == HAL_OK && HAL_ADC_PollForConversion(&pot_adc, 2) == HAL_OK;
    uint32_t raw = ok ? HAL_ADC_GetValue(&pot_adc) : 0;
    if (started == HAL_OK && HAL_ADC_Stop(&pot_adc) != HAL_OK) ok = false;
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_4, GPIO_PIN_RESET);
    if (!ok || raw > 4095u) {
        (void)HAL_ADC_DeInit(&pot_adc);
        configured = false;
        return false;
    }
    *value = (uint16_t)raw;
    return true;
}

void HAL_ADC_MspInit(ADC_HandleTypeDef *handle) {
    if (handle->Instance == ADC1) __HAL_RCC_ADC_CLK_ENABLE();
}
