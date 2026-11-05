#ifndef BALANCE_RTOS_APP_H
#define BALANCE_RTOS_APP_H
#include <stdbool.h>
void rtos_start(void);
void rtos_lock_store(void);
void rtos_unlock_store(void);
void rtos_button_isr(void);
void rtos_report(void);
bool runtime_line(const char *, ...);
void runtime_background(void);
bool runtime_imu_pending(void);
#endif
