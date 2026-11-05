#include "main.h"
#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "log_format.h"
#include <stdarg.h>
#include <string.h>
#ifndef BG_DIAG_MODE
#define BG_DIAG_MODE 1
#endif
#ifndef BG_DIAG_STACK
#define BG_DIAG_STACK 192
#endif
static TaskHandle_t high_h,medium_h,low_h,supervisor_h;
static SemaphoreHandle_t mutex_h,binary_h;
static unsigned trial,completed,malloc_hooks;
static volatile unsigned lower_progress,phase;
static uint32_t stamp,period_min=0xffffffffu,period_max,tick_n,tick_sum,tick_max;
static uint64_t period_sum;
static unsigned periodic_catchups,periodic_missed;
static uint32_t samples[60];
static bool running;
static uint32_t runtime_epoch;
void rtos_runtime_reset(void){runtime_epoch=board_micros();}
uint32_t rtos_runtime_now(void){return board_micros()-runtime_epoch;}
bool runtime_line(const char *fmt,...) {
    char text[240];va_list a;va_start(a,fmt);int n=log_format(text,sizeof(text),fmt,a);va_end(a);
    if(n<0 || (unsigned)n+2>=sizeof(text))return false;
    text[n++]='\r';text[n++]='\n';return board_tx_write((const uint8_t*)text,(unsigned)n);
}
void rtos_assert(const char *file,unsigned at) {
    (void)runtime_line("DIAG fatal=assert file=%s line=%u malloc_hooks=%u",file,at,malloc_hooks);for(;;){}
}
void vApplicationMallocFailedHook(void){++malloc_hooks;}
void vApplicationStackOverflowHook(TaskHandle_t t,char *name){
    (void)t;(void)name;static const uint8_t msg[]="DIAG fatal=stack_hook\r\n";
    (void)board_tx_write(msg,sizeof(msg)-1);for(;;){}
}
void rtos_button_isr(void){}
static TickType_t ticks(unsigned ms){TickType_t n=pdMS_TO_TICKS(ms);return n?n:1;}
static void busy(unsigned ms){TickType_t at=xTaskGetTickCount();while(xTaskGetTickCount()-at<ticks(ms)){__NOP();}}
static void high(void *arg){
    (void)arg;
    for(;;){
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        if(BG_DIAG_MODE==1){
            SemaphoreHandle_t gate=trial<30?mutex_h:binary_h;
            uint32_t at=board_micros();xTaskNotifyGive(medium_h);
            configASSERT(xSemaphoreTake(gate,ticks(200))==pdTRUE);
            samples[trial]=board_micros()-at;xSemaphoreGive(gate);++completed;
        }else if(BG_DIAG_MODE==3)busy(20);
        else if(BG_DIAG_MODE==7){
            board_probe(1,true);samples[completed++]=(uint16_t)((uint16_t)TIM3->CNT-(uint16_t)stamp);board_probe(1,false);
        }
    }
}
static void medium(void *arg){(void)arg;for(;;){ulTaskNotifyTake(pdTRUE,portMAX_DELAY);busy(30);}}
static void low(void *arg){
    (void)arg;
    if(BG_DIAG_MODE==1){
        for(trial=0;trial<60;++trial){
            SemaphoreHandle_t gate=trial<30?mutex_h:binary_h;
            configASSERT(xSemaphoreTake(gate,portMAX_DELAY)==pdTRUE);
            xTaskNotifyGive(high_h);busy(5);xSemaphoreGive(gate);vTaskDelay(ticks(50));
        }
    }else if(BG_DIAG_MODE==7){
        for(unsigned i=0;i<30;++i){board_probe(0,true);stamp=(uint16_t)TIM3->CNT;xTaskNotifyGive(high_h);board_probe(0,false);vTaskDelay(ticks(10));}
        phase=1;
    }else for(;;){++lower_progress;if(BG_DIAG_MODE==6)busy(3);vTaskDelay(ticks(10));}
    vTaskSuspend(NULL);for(;;){}
}
static void periodic(void *arg){
    (void)arg;TickType_t last=xTaskGetTickCount();uint32_t previous=board_micros();
    for(unsigned i=0;i<3000;++i){
        if(xTaskDelayUntil(&last,ticks(20))==pdFALSE)++periodic_catchups;
        uint32_t now=board_micros(),dt=now-previous;previous=now;period_sum+=dt;
        if(dt>40000u)periodic_missed+=dt/20000u-1u;
        if(dt<period_min)period_min=dt;if(dt>period_max)period_max=dt;++completed;
    }
    vTaskSuspend(NULL);for(;;){}
}
__attribute__((noinline)) static void stack_worker(void *arg){
    (void)arg;volatile uint8_t use[512];for(unsigned i=0;i<sizeof(use);++i)use[i]=(uint8_t)i;
    (void)runtime_line("DIAG stack_probe hwm_words=%u checksum=%u",(unsigned)uxTaskGetStackHighWaterMark(NULL),use[511]);
    vTaskDelay(1);++completed;vTaskSuspend(NULL);for(;;){}
}
static void report_tasks(void){
    TaskStatus_t st[6];uint32_t total=0;UBaseType_t n=uxTaskGetSystemState(st,6,&total);
    for(UBaseType_t i=0;i<n;++i){
        (void)runtime_line("DIAG TASK name=%s runtime_us=%lu hwm_words=%u total_us=%lu",st[i].pcTaskName,
            (unsigned long)st[i].ulRunTimeCounter,(unsigned)st[i].usStackHighWaterMark,(unsigned long)total);
        vTaskDelay(ticks(25));
    }
}
typedef struct {uint32_t high,idle,low;} RuntimeWindow;
static RuntimeWindow runtime_window(void){
    TaskStatus_t st[6];RuntimeWindow out={0};UBaseType_t n=uxTaskGetSystemState(st,6,NULL);
    for(UBaseType_t i=0;i<n;++i){
        if(!strcmp(st[i].pcTaskName,"high"))out.high=st[i].ulRunTimeCounter;
        else if(!strcmp(st[i].pcTaskName,"IDLE"))out.idle=st[i].ulRunTimeCounter;
        else if(!strcmp(st[i].pcTaskName,"low"))out.low=st[i].ulRunTimeCounter;
    }
    return out;
}
static void supervisor(void *arg){
    (void)arg;
    if(BG_DIAG_MODE==1){
        while(completed<60)vTaskDelay(ticks(100));
        for(unsigned i=0;i<60;++i){(void)runtime_line("DIAG PI kind=%s i=%u wait_us=%lu",i<30?"mutex":"binary",i%30,(unsigned long)samples[i]);vTaskDelay(ticks(5));}
    }else if(BG_DIAG_MODE==2){while(!completed)vTaskDelay(ticks(100));}
    else if(BG_DIAG_MODE==3){
        unsigned starved=0,idle_starved=0;vTaskDelay(ticks(50));
        for(unsigned i=0;i<30;++i){
            unsigned progress=lower_progress;RuntimeWindow before=runtime_window();uint32_t at=rtos_runtime_now();
            xTaskNotifyGive(high_h);vTaskDelay(ticks(10));RuntimeWindow after=runtime_window();uint32_t span=rtos_runtime_now()-at;
            if(lower_progress==progress)++starved;
            if(after.idle==before.idle)++idle_starved;
            vTaskDelay(ticks(30));
            (void)runtime_line("DIAG STARVE i=%u high_delta_us=%lu idle_delta_us=%lu low_delta_us=%lu window_us=%lu",i,
                (unsigned long)(after.high-before.high),(unsigned long)(after.idle-before.idle),(unsigned long)(after.low-before.low),(unsigned long)span);
        }
        (void)runtime_line("DIAG starvation windows=30 starved=%u idle_starved=%u lower_progress=%u",starved,idle_starved,lower_progress);
    }else if(BG_DIAG_MODE==4){
        QueueHandle_t q=xQueueCreate(4,sizeof(unsigned));configASSERT(q);unsigned x=42,lost=0,kept=0;
        for(unsigned i=0;i<100;++i)if(xQueueSend(q,&x,0)!=pdTRUE)++lost;
        unsigned timeout=xQueueSend(q,&x,ticks(5))!=pdTRUE;
        while(xQueueReceive(q,&x,0)==pdTRUE)++kept;
        (void)runtime_line("DIAG queue produced=100 kept=%u lost=%u timeout=%u",kept,lost,timeout);
    }else if(BG_DIAG_MODE==5){
        void *blocks[64];unsigned n=0,before=xPortGetFreeHeapSize();
        while(n<64 && (blocks[n]=pvPortMalloc(1024)))++n;
        TaskHandle_t dummy=NULL;unsigned fail=xTaskCreate(low,"no_space",4096,NULL,1,&dummy)!=pdPASS;
        configASSERT(!dummy);for(unsigned i=0;i<n;++i)vPortFree(blocks[i]);
        (void)runtime_line("DIAG heap allocations=%u creation_failed=%u hooks=%u before=%u after=%u",n,fail,malloc_hooks,before,(unsigned)xPortGetFreeHeapSize());
    }else if(BG_DIAG_MODE==6){
        while(completed<3000)vTaskDelay(ticks(100));
        (void)runtime_line("DIAG tick releases=%u min_us=%lu avg_us=%lu max_us=%lu catchups=%u missed=%u",completed,
            (unsigned long)period_min,(unsigned long)(period_sum/completed),(unsigned long)period_max,periodic_catchups,periodic_missed);
    }else if(BG_DIAG_MODE==7){
        while(completed<60)vTaskDelay(ticks(100));
        for(unsigned i=0;i<60;++i){(void)runtime_line("DIAG wake kind=%s i=%u elapsed_us=%lu",i<30?"task":"isr",i%30,(unsigned long)samples[i]);vTaskDelay(ticks(5));}
    }
    report_tasks();
    (void)runtime_line("DIAG done=1 mode=%u tick_hz=%u tick_n=%lu tick_sum_us=%lu tick_max_us=%lu heap_free=%u heap_min=%u msp_used=%u",
        BG_DIAG_MODE,BG_TICK_HZ,(unsigned long)tick_n,(unsigned long)tick_sum,(unsigned long)tick_max,
        (unsigned)xPortGetFreeHeapSize(),(unsigned)xPortGetMinimumEverFreeHeapSize(),board_stack_used());
    vTaskSuspend(NULL);for(;;){}
}
void runtime_init(void){
    board_init();
    /* Acquisition lead-in only, outside every measurement. The RFC2217 client
     * must finish its handshake before an automatic fault can stop the CPU. */
    HAL_Delay(3000);
    (void)runtime_line("BalanceGame DIAGNOSTIC ONLY mode=%u build=kernel-V11.1.0",BG_DIAG_MODE);
    (void)runtime_line("DIAG clock_short=TIM3_1MHz_mod16 clock_runtime=SysTick_epoch");
}
void runtime_poll(void){}
void rtos_start(void){
    configASSERT(xTaskCreate(supervisor,"supervisor",384,NULL,4,&supervisor_h)==pdPASS);
    if(BG_DIAG_MODE==1){mutex_h=xSemaphoreCreateMutex();binary_h=xSemaphoreCreateBinary();configASSERT(mutex_h&&binary_h);xSemaphoreGive(binary_h);
        configASSERT(xTaskCreate(high,"high",192,NULL,3,&high_h)==pdPASS);
        configASSERT(xTaskCreate(medium,"medium",192,NULL,2,&medium_h)==pdPASS);
        configASSERT(xTaskCreate(low,"low",192,NULL,1,&low_h)==pdPASS);
    }else if(BG_DIAG_MODE==2)configASSERT(xTaskCreate(stack_worker,"stack_probe",BG_DIAG_STACK,NULL,2,&high_h)==pdPASS);
    else if(BG_DIAG_MODE==3 || BG_DIAG_MODE==7){configASSERT(xTaskCreate(high,"high",192,NULL,3,&high_h)==pdPASS);configASSERT(xTaskCreate(low,"low",192,NULL,1,&low_h)==pdPASS);}
    else if(BG_DIAG_MODE==6){configASSERT(xTaskCreate(periodic,"periodic",192,NULL,3,&high_h)==pdPASS);configASSERT(xTaskCreate(low,"load",192,NULL,1,&low_h)==pdPASS);}
    running=true;vTaskStartScheduler();rtos_assert("scheduler_return",0);
}
void xPortSysTickHandler(void);
void SysTick_Handler(void){
    uint16_t at=(uint16_t)TIM3->CNT;static unsigned sub;
    GPIOA->BSRR=GPIO_PIN_4;HAL_IncTick();
    if(running && ++sub>=1000u/BG_TICK_HZ){sub=0;xPortSysTickHandler();++tick_n;
        if(BG_DIAG_MODE==7 && phase && completed<60 && tick_n%(BG_TICK_HZ/50u)==0){
            BaseType_t wake=pdFALSE;stamp=at;vTaskNotifyGiveFromISR(high_h,&wake);portYIELD_FROM_ISR(wake);
        }
        uint32_t dt=(uint16_t)((uint16_t)TIM3->CNT-at);tick_sum+=dt;if(dt>tick_max)tick_max=dt;
    }
    GPIOA->BSRR=(uint32_t)GPIO_PIN_4<<16;
}
void vPortSetupTimerInterrupt(void){SysTick->LOAD=SystemCoreClock/1000u-1;SysTick->VAL=0;SysTick->CTRL=7;}
