#ifndef BALANCE_FREERTOS_CONFIG_H
#define BALANCE_FREERTOS_CONFIG_H
#include <stdint.h>
extern uint32_t SystemCoreClock;
uint32_t board_micros(void);
uint32_t rtos_runtime_now(void);
void rtos_runtime_reset(void);
void rtos_assert(const char *, unsigned);
void rtos_switch(void *);
#define configENABLE_MPU 0
#define configUSE_PREEMPTION 1
#define configUSE_TIME_SLICING 1
#define configCPU_CLOCK_HZ (SystemCoreClock)
#ifndef BG_TICK_HZ
#define BG_TICK_HZ 1000
#endif
#define configTICK_RATE_HZ BG_TICK_HZ
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#define configMAX_PRIORITIES 5
#define configMINIMAL_STACK_SIZE 96
#define configMAX_TASK_NAME_LEN 12
#define configSUPPORT_DYNAMIC_ALLOCATION 1
#define configSUPPORT_STATIC_ALLOCATION 1
#ifndef BG_HEAP_SIZE
#define BG_HEAP_SIZE 3584
#endif
#define configTOTAL_HEAP_SIZE BG_HEAP_SIZE
#define configUSE_MUTEXES 1
#define configUSE_COUNTING_SEMAPHORES 0
#define configUSE_RECURSIVE_MUTEXES 0
#define configUSE_TASK_NOTIFICATIONS 1
#define configUSE_TIMERS 0
#define configQUEUE_REGISTRY_SIZE 0
#define configUSE_IDLE_HOOK 0
#define configUSE_TICK_HOOK 1
#define configUSE_MALLOC_FAILED_HOOK 1
#ifndef BG_STACK_CHECK
#define BG_STACK_CHECK 2
#endif
#define configCHECK_FOR_STACK_OVERFLOW BG_STACK_CHECK
#define configGENERATE_RUN_TIME_STATS 1
#define configUSE_TRACE_FACILITY 1
#define configUSE_STATS_FORMATTING_FUNCTIONS 0
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() rtos_runtime_reset()
#define portGET_RUN_TIME_COUNTER_VALUE() rtos_runtime_now()
#define configRUN_TIME_COUNTER_TYPE uint32_t
#define traceTASK_SWITCHED_IN() rtos_switch((void *)pxCurrentTCB)
#define configASSERT(x) do { if (!(x)) rtos_assert(__FILE__, __LINE__); } while (0)
#define INCLUDE_vTaskDelay 1
#define INCLUDE_xTaskDelayUntil 1
#define INCLUDE_vTaskSuspend 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_xTaskGetSchedulerState 1
#define INCLUDE_vTaskDelete 0
#define configCHECK_HANDLER_INSTALLATION 1
#endif
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
#define configTIMER_TASK_STACK_DEPTH configMINIMAL_STACK_SIZE
