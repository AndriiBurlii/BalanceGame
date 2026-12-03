#ifndef PROJECT_BOARD_H
#define PROJECT_BOARD_H
#include "mpu6050.h"
#include "score_store.h"
#include <stdbool.h>
#include <stdint.h>
void board_init(void);
void board_uart_start(void);
SensorBus board_sensor_bus(void);
bool board_imu_begin(uint8_t address);
/* 0: pending, 1: completed; the result is valid when completed. */
int board_imu_poll(uint8_t data[14], BusResult *result);
void board_imu_cancel(void);
bool board_read_pot(uint16_t *value);
bool board_button(void);
uint32_t board_millis(void);
unsigned board_tx_space(void);
void board_imu_marker(bool on);
void board_led(bool on);
int board_get_char(void);
bool board_rx_overflow(void);
int board_put_char(int value);
bool board_tx_write(const uint8_t *bytes, size_t length);
void board_tx_service(void);
uint32_t board_tx_errors(void);
void board_lab3_init(void);
uint32_t board_micros(void);
uint32_t board_rx_time(void);
uint32_t board_button_time(void);
uint32_t board_rx_losses(void);
void board_probe(unsigned channel, bool on);
ScoreMedia board_score_media(void);
uint32_t board_nor_trace(void);
void board_flash_power(bool on);
void board_fixture(bool on);
void board_reboot(void);
void board_stack_paint(void);
unsigned board_stack_used(void);
unsigned board_heap_peak(void);
#endif
