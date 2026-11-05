#include "main.h"
#include "board.h"
#include "runtime.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "rtos_app.h"

static TaskHandle_t control_task, background_task;
static SemaphoreHandle_t store_mutex;
static bool running;
static uint32_t runtime_epoch;
void rtos_runtime_reset(void) { runtime_epoch = board_micros(); }
uint32_t rtos_runtime_now(void) { return board_micros() - runtime_epoch; }
static volatile uint32_t edge_us, wake_max, wake_n;
static uint32_t switches, tick_n, tick_total, tick_max;
static uint32_t trace_time[64];
static uint8_t trace_task[64];
static unsigned trace_count;

void rtos_switch(void *task) {
    ++switches;
    if (trace_count < 64) {
        trace_time[trace_count] = board_micros();
        trace_task[trace_count++] = task == control_task ? 3 : task == background_task ? 1 : 0;
    }
}
void rtos_assert(const char *file, unsigned at) {
    (void)runtime_line("FATAL assert file=%s line=%u", file, at);
    __disable_irq(); for (;;) {}
}
void vApplicationMallocFailedHook(void) {
    (void)runtime_line("FATAL malloc_failed heap=%u", (unsigned)configTOTAL_HEAP_SIZE);
    __disable_irq(); for (;;) {}
}
void vApplicationStackOverflowHook(TaskHandle_t t, char *name) {
    (void)t; (void)runtime_line("FATAL stack_overflow task=%s", name);
    __disable_irq(); for (;;) {}
}
void rtos_lock_store(void) { if (running) configASSERT(xSemaphoreTake(store_mutex, portMAX_DELAY) == pdTRUE); }
void rtos_unlock_store(void) { if (running) configASSERT(xSemaphoreGive(store_mutex) == pdTRUE); }
void rtos_button_isr(void) {
    if (!running || !control_task) return;
    BaseType_t woken = pdFALSE;
    edge_us = board_micros();
    vTaskNotifyGiveFromISR(control_task, &woken);
    portYIELD_FROM_ISR(woken);
}
static void control(void *arg) {
    (void)arg;
    for (;;) {
        if (edge_us) {
            uint32_t dt = board_micros() - edge_us; edge_us = 0; ++wake_n;
            if (dt > wake_max) wake_max = dt;
        }
        runtime_poll();
        /* Keep the existing paced I2C state machine progressing between ticks.
         * Otherwise six 10-ms sleeps at 100 Hz would fabricate a bus timeout. */
        if (!runtime_imu_pending()) (void)ulTaskNotifyTake(pdTRUE, 1);
    }
}
static void background(void *arg) {
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    for (;;) { runtime_background(); (void)xTaskDelayUntil(&last, 1); }
}
void rtos_report(void) {
    TaskStatus_t st[3]; uint32_t total = 0;
    UBaseType_t n = uxTaskGetSystemState(st, 3, &total);
    for (UBaseType_t i = 0; i < n; ++i)
        (void)runtime_line("TASK name=%s runtime_us=%lu hwm_words=%u priority=%u state=%u total_us=%lu",
            st[i].pcTaskName, (unsigned long)st[i].ulRunTimeCounter,
            (unsigned)st[i].usStackHighWaterMark, (unsigned)st[i].uxCurrentPriority,
            (unsigned)st[i].eCurrentState, (unsigned long)total);
    (void)runtime_line("OS tick_hz=%u tick_n=%lu tick_total_us=%lu tick_max_us=%lu switches=%lu isr_task_n=%lu isr_task_max_us=%lu",
        BG_TICK_HZ, (unsigned long)tick_n, (unsigned long)tick_total, (unsigned long)tick_max,
        (unsigned long)switches, (unsigned long)wake_n, (unsigned long)wake_max);
    (void)runtime_line("OS_HEAP total=%u free=%u min_free=%u msp_used=%u",
        configTOTAL_HEAP_SIZE, (unsigned)xPortGetFreeHeapSize(),
        (unsigned)xPortGetMinimumEverFreeHeapSize(), board_stack_used());
    for (unsigned i = 0; i < trace_count; ++i)
        (void)runtime_line("TRACE t_us=%lu task=%u", (unsigned long)trace_time[i], trace_task[i]);
}
void rtos_start(void) {
    store_mutex = xSemaphoreCreateMutex(); configASSERT(store_mutex);
    configASSERT(xTaskCreate(control, "control", 384, NULL, 3, &control_task) == pdPASS);
    configASSERT(xTaskCreate(background, "journal_tx", 256, NULL, 1, &background_task) == pdPASS);
    running = true;
    vTaskStartScheduler();
    rtos_assert("scheduler_return", 0);
}
void xPortSysTickHandler(void);
void SysTick_Handler(void) {
    uint16_t t = (uint16_t)TIM3->CNT;
    static unsigned sub;
    /* HAL keeps the original 1-ms SysTick clock at both kernel tick rates. */
    HAL_IncTick();
    if (running && ++sub >= 1000u / BG_TICK_HZ) {
        sub = 0; xPortSysTickHandler(); ++tick_n;
        uint32_t dt = (uint16_t)((uint16_t)TIM3->CNT - t); tick_total += dt;
        if (dt > tick_max) tick_max = dt;
    }
}
/* Override the port's weak timer setup: HAL and the timestamp interpolator
 * retain their existing 1-ms timebase; only every Nth interrupt ticks the OS. */
void vPortSetupTimerInterrupt(void) {
    SysTick->LOAD = SystemCoreClock / 1000u - 1u;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}
