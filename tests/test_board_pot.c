#include "board.h"
#include "main.h"
#include <assert.h>
#include <stdio.h>

enum { OK, INIT_FAIL, CONFIG_FAIL, CAL_FAIL, START_FAIL, POLL_FAIL, STOP_FAIL };
static int failure, initializations, deinits, stops, marker;
static uint32_t reading;
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *a) {
    ++initializations;
    assert(a->Instance == ADC1 && a->Init.Resolution == ADC_RESOLUTION_12B);
    return failure == INIT_FAIL ? HAL_ERROR : HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *a, ADC_ChannelConfTypeDef *c) {
    (void)a; assert(c->Channel == ADC_CHANNEL_0); return failure == CONFIG_FAIL ? HAL_ERROR : HAL_OK;
}
HAL_StatusTypeDef HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef *a) {
    (void)a; return failure == CAL_FAIL ? HAL_ERROR : HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *a) { (void)a; return failure == START_FAIL ? HAL_ERROR : HAL_OK; }
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *a, uint32_t timeout) {
    (void)a; assert(timeout == 2); return failure == POLL_FAIL ? HAL_ERROR : HAL_OK;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *a) { (void)a; return reading; }
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *a) { (void)a; ++stops; return failure == STOP_FAIL ? HAL_ERROR : HAL_OK; }
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *a) { (void)a; ++deinits; return HAL_OK; }
void HAL_GPIO_WritePin(void *port, unsigned pin, unsigned level) {
    assert(port == GPIOA && pin == GPIO_PIN_4); marker = (int)level;
}
int main(void) {
    uint16_t sample = 777;
    assert(!board_read_pot(NULL) && initializations == 0);
    for (failure = INIT_FAIL; failure <= CAL_FAIL; ++failure) {
        assert(!board_read_pot(&sample) && sample == 777 && marker == 0);
    }
    assert(deinits == 3);
    failure = OK; reading = 4095;
    assert(board_read_pot(&sample) && sample == 4095 && marker == 0);
    int initial = initializations;
    reading = 0; assert(board_read_pot(&sample) && sample == 0 && initializations == initial);
    failure = START_FAIL; sample = 777; int old_stops = stops;
    assert(!board_read_pot(&sample) && sample == 777 && marker == 0 && stops == old_stops);
    failure = OK; reading = 2048; assert(board_read_pot(&sample) && sample == 2048);
    failure = POLL_FAIL; sample = 777; assert(!board_read_pot(&sample) && sample == 777 && marker == 0);
    failure = OK; assert(board_read_pot(&sample));
    failure = STOP_FAIL; sample = 777; assert(!board_read_pot(&sample) && sample == 777 && marker == 0);
    failure = OK; reading = 4096; assert(!board_read_pot(&sample) && sample == 777);
    reading = 123; assert(board_read_pot(&sample) && sample == 123);
    puts("board pot: configuration, conversion failures, retry and publication PASS");
}
