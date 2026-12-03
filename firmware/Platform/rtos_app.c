#include "main.h"
#include "board.h"
#include "runtime.h"
#include "FreeRTOS.h"
#include "task.h"
#include "qpc.h"
#include "journal_events.h"
#include "rtos_app.h"

static TaskHandle_t control_task, background_task;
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
        trace_task[trace_count++] = task == control_task ? 3 : task == background_task ? 4 : 0;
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
enum { POLL_SIG = Q_USER_SIG, EDGE_SIG, JOURNAL_SIG, JOURNAL_REQUEST_SIG, JOURNAL_RESULT_SIG };
enum { GAME_QUEUE_LENGTH = 12, JOURNAL_QUEUE_LENGTH = 6, JOURNAL_REPLY_RESERVE = 6 };
static QActive game_ao, journal_ao;
static QEvtPtr game_queue[GAME_QUEUE_LENGTH], journal_queue[JOURNAL_QUEUE_LENGTH];
static StackType_t game_stack[384], journal_stack[256];
static QEvt const poll_event = QEVT_INITIALIZER(POLL_SIG);
static QEvt const edge_event = QEVT_INITIALIZER(EDGE_SIG);
static QTimeEvt journal_timer;
static volatile bool poll_queued;
static volatile unsigned edge_dropped;
typedef struct {
    QEvt super;
    union {
        JournalRequest request;
        JournalResult result;
    } data;
} JournalEvent;
/* Allow one event for each queue entry plus one active dispatch per AO. */
static QF_MPOOL_EL(JournalEvent) journal_pool[GAME_QUEUE_LENGTH + JOURNAL_QUEUE_LENGTH + 2];

bool journal_post_request(const JournalRequest *request) {
    JournalEvent *event = Q_NEW_X(JournalEvent, 0U, JOURNAL_REQUEST_SIG);
    if (event == NULL) return false;
    event->data.request = *request;
    /* Reserve a slot for the time event and one for submitting a game result. */
    unsigned margin = request->operation == JOURNAL_SUBMIT ? 1U : 2U;
    return QACTIVE_POST_X(&journal_ao, &event->super, margin, &game_ao);
}

void journal_post_result(const JournalResult *result) {
    JournalEvent *event = Q_NEW(JournalEvent, JOURNAL_RESULT_SIG);
    event->data.result = *result;
    /* Four admission credits bound outstanding commits. A fault and a
     * recovery completion also fit in the slots reserved on the Game queue. */
    QACTIVE_POST(&game_ao, &event->super, &journal_ao);
}
static QState game_state(QActive * const me, QEvt const * const e) {
    if (e->sig == JOURNAL_RESULT_SIG) {
        runtime_journal_result(&((JournalEvent const *)e)->data.result);
        return Q_HANDLED();
    }
    if (e->sig == EDGE_SIG || e->sig == POLL_SIG) {
        if (e->sig == POLL_SIG) {
            taskENTER_CRITICAL(); poll_queued = false; taskEXIT_CRITICAL();
        } else {
            uint32_t dt = board_micros() - edge_us;
            ++wake_n;
            if (dt > wake_max) wake_max = dt;
        }
        runtime_poll();
        if (runtime_imu_pending()) {
            taskENTER_CRITICAL();
            if (!poll_queued)
                poll_queued = QACTIVE_POST_X(me, &poll_event, JOURNAL_REPLY_RESERVE, me);
            taskEXIT_CRITICAL();
        }
        return Q_HANDLED();
    }
    return Q_SUPER(&QHsm_top);
}
static QState game_initial(QActive * const me, QEvt const * const e) {
    (void)e; return Q_TRAN(&game_state);
}
static QState journal_state(QActive * const me, QEvt const * const e) {
    if (e->sig == JOURNAL_SIG) {
        runtime_journal_tick();
        return Q_HANDLED();
    }
    if (e->sig == JOURNAL_REQUEST_SIG) {
        runtime_journal_request(&((JournalEvent const *)e)->data.request);
        return Q_HANDLED();
    }
    return Q_SUPER(&QHsm_top);
}
static QState journal_initial(QActive * const me, QEvt const * const e) {
    (void)e; QTimeEvt_armX(&journal_timer, 1U, 1U);
    return Q_TRAN(&journal_state);
}
void rtos_button_isr(void) {
    if (!running) return;
    BaseType_t wake = pdFALSE;
    edge_us = board_micros();
    if (!QACTIVE_POST_X_FROM_ISR(&game_ao, &edge_event, JOURNAL_REPLY_RESERVE + 1U, &wake, 0))
        ++edge_dropped;
    portYIELD_FROM_ISR(wake);
}
void vApplicationTickHook(void) {
    BaseType_t wake = pdFALSE;
    QTIMEEVT_TICK_FROM_ISR(0U, &wake, 0);
    if (!poll_queued)
        poll_queued = QACTIVE_POST_X_FROM_ISR(&game_ao, &poll_event, JOURNAL_REPLY_RESERVE, &wake, 0);
    portYIELD_FROM_ISR(wake);
}
void QF_onStartup(void) {}
void QF_onCleanup(void) {}
Q_NORETURN Q_onError(char const * const module, int_t const id) {
    rtos_assert(module, (unsigned)id); for (;;) {}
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
    QF_init();
    QF_poolInit(journal_pool, sizeof journal_pool, sizeof(JournalEvent));
    QActive_ctor(&game_ao, Q_STATE_CAST(&game_initial));
    QActive_ctor(&journal_ao, Q_STATE_CAST(&journal_initial));
    QTimeEvt_ctorX(&journal_timer, &journal_ao, JOURNAL_SIG, 0U);
    QActive_start(&game_ao, 3U, game_queue, GAME_QUEUE_LENGTH, game_stack, sizeof game_stack, NULL);
    QActive_start(&journal_ao, 4U, journal_queue, JOURNAL_QUEUE_LENGTH, journal_stack, sizeof journal_stack, NULL);
    control_task = game_ao.thread;
    background_task = journal_ao.thread;
    QF_run();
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
    running = true;
    SysTick->LOAD = SystemCoreClock / 1000u - 1u;
    SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}
