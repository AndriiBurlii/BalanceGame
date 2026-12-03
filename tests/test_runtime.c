#include "runtime.h"
#include "board.h"
#include "perf.h"
#include "journal_events.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t clock_ms;
static uint16_t pot=2048;
static unsigned read_cost_ms;
static unsigned stats_line_cost_ms;
static bool media_missing;
#ifdef BALANCE_HOST_JOURNAL
static bool fail_post;
static JournalRequest journal_requests[6];
static JournalResult journal_results[6];
static unsigned request_count, result_count;
bool journal_post_request(const JournalRequest *request) {
    if (fail_post || request_count == 6) return false;
    journal_requests[request_count++] = *request;
    return true;
}
void journal_post_result(const JournalResult *result) {
    assert(result_count < 6);
    journal_results[result_count++] = *result;
}
static void dispatch_journal(void) {
    for (unsigned i = 0; i < request_count; ++i)
        runtime_journal_request(&journal_requests[i]);
    request_count = 0;
    runtime_journal_tick();
    for (unsigned i = 0; i < result_count; ++i)
        runtime_journal_result(&journal_results[i]);
    result_count = 0;
}
#endif
static bool pressed,led,adc_works=true,rx_overflow;
static unsigned tx_space=2047,reads;
static BusResult bus_failure;
static uint8_t imu_registers[256];
static char rx[8192],output[400000];
static size_t rx_head,rx_tail,output_len;
static uint8_t persistent[12288];
static uint32_t media_ready;
static bool read_media(void *c,uint32_t a,uint8_t *p,size_t n){
    (void)c;assert(a+n<=sizeof(persistent));memcpy(p,persistent+a,n);return true;
}
static bool program_media(void *c,uint32_t a,const uint8_t *p,size_t n){
    (void)c;assert(a+n<=sizeof(persistent));
    for(size_t i=0;i<n;++i)persistent[a+i]&=p[i];
    media_ready=clock_ms+3;return true;
}
static bool erase_media(void *c,uint32_t a){(void)c;assert(a+4096<=sizeof(persistent));memset(persistent+a,255,4096);media_ready=clock_ms+45;return true;}
static bool status_media(void *c,uint8_t *p){(void)c;*p=(int32_t)(clock_ms-media_ready)<0?1:0;return true;}
static BusResult transfer_bus(void *ctx,uint8_t address,uint8_t reg,uint8_t *data,size_t n,int read) {
    (void)ctx;
    if (read) { ++reads; clock_ms+=read_cost_ms; }
    if (bus_failure) return bus_failure;
    if (address!=0x68) return BUS_NACK;
    if (!read) { assert(n==1); imu_registers[reg]=*data; }
    else if(reg==0x75){assert(n==1);data[0]=0x68;}
    else if(reg==0x3b) {assert(n==14);memset(data,0,n);data[4]=0x40;}
    else {assert(n==1);data[0]=imu_registers[reg];}
    return BUS_OK;
}

void board_init(void) {}
uint32_t board_micros(void){return clock_ms*1000u;}
uint32_t board_rx_time(void){return board_micros();}
uint32_t board_button_time(void){return board_micros()-30000u;}
uint32_t board_rx_losses(void){return 0;}
void board_probe(unsigned n,bool on){(void)n;(void)on;}
ScoreMedia board_score_media(void){return media_missing?(ScoreMedia){0}:(ScoreMedia){0,read_media,program_media,erase_media,status_media};}
uint32_t board_nor_trace(void){return 0;}
void board_flash_power(bool on){(void)on;}
void board_fixture(bool on){(void)on;}
void board_reboot(void){}
unsigned board_stack_used(void){return 0;}
unsigned board_heap_peak(void){return 0;}
SensorBus board_sensor_bus(void){return (SensorBus){0,transfer_bus};}
static uint8_t async_address;
static bool delayed_reads;
static uint32_t async_ready;
bool board_imu_begin(uint8_t address){async_address=address;async_ready=clock_ms+3;return true;}
int board_imu_poll(uint8_t data[14],BusResult *result){
    if(delayed_reads && (int32_t)(clock_ms-async_ready)<0)return 0;
    *result=transfer_bus(0,async_address,0x3b,data,14,1);return 1;
}
void board_imu_cancel(void){}
bool board_read_pot(uint16_t *value){*value=pot;return adc_works;}
bool board_button(void){return pressed;}
uint32_t board_millis(void){return clock_ms;}
unsigned board_tx_space(void){return tx_space;}
void board_imu_marker(bool on){(void)on;}
void board_led(bool on){led=on;}
int board_get_char(void){return rx_tail==rx_head?-1:(unsigned char)rx[rx_tail++];}
bool board_rx_overflow(void){bool v=rx_overflow;rx_overflow=false;return v;}
void board_tx_service(void) {}
uint32_t board_tx_errors(void) { return 0; }
bool board_tx_write(const uint8_t *bytes, size_t count) {
    if (count>tx_space) return false;
    if (count >= 10 && !memcmp(bytes, "STAT name=", 10)) clock_ms += stats_line_cost_ms;
    assert(output_len+count<sizeof(output));
    memcpy(output+output_len,bytes,count);output_len+=count;output[output_len]=0;return true;
}

static void queue_bytes(const char *s,size_t n){if(rx_head==rx_tail)rx_head=rx_tail=0;assert(rx_head+n<sizeof(rx));memcpy(rx+rx_head,s,n);rx_head+=n;}
static void send(const char *s){queue_bytes(s,strlen(s));runtime_poll();}
static void advance(unsigned duration) {
    for (unsigned i = 0; i < duration; ++i) {
        ++clock_ms;
        runtime_poll();
#ifdef BALANCE_HOST_JOURNAL
        dispatch_journal();
#endif
    }
}
static void calibrate(void){
    send("calibrate\n");advance(1000);
    assert(runtime_game()->state==GAME_READY);
}
static void reset(void){
    clock_ms=0;rx_head=rx_tail=output_len=0;output[0]=0;
    pressed=led=rx_overflow=false;adc_works=true;bus_failure=BUS_OK;
    pot=2048;tx_space=2047;read_cost_ms=stats_line_cost_ms=0;delayed_reads=false;media_missing=false;memset(persistent,255,sizeof(persistent));media_ready=0;runtime_init();
}
#ifdef BALANCE_HOST_JOURNAL
int main(void) {
    reset();
    calibrate();
    send("quiet on\n");
    send("start\nabort\n");
    assert(request_count == 1 && journal_requests[0].result.number == 1);
    assert(strstr(output, "result game=1 outcome=aborted"));
    assert(!strstr(output, "persist game=1") && persistent[0] == 0xff);
    /* Make the event post fail once. Game keeps its result and blocks a new
     * start until it can hand off the record. */
    fail_post = true;
    send("start\nabort\nstart\n");
    assert(request_count == 1 && runtime_game()->number == 2);
    fail_post = false;
    advance(1);
    assert(strstr(output, "persist game=1 queued=1 pending=1"));
    assert(strstr(output, "persist game=2 queued=1 pending=2"));
    send("start\nabort\nstart\nabort\nstart\n");
    assert(runtime_game()->number == 4);
    advance(200);
    assert(strstr(output, "persist game=4 committed=1"));
    for (unsigned i = 0; i < 4; ++i) {
        GameResult result;
        const uint8_t *record = persistent + 32 * i;
        assert(!memcmp(record, "BGS3", 4) && record[4] == 1);
        assert(score_decode(record, &result));
        assert(result.number == i + 1 && result.outcome == GAME_ABORTED);
    }
    /* Simulate one torn slot and one committed record with an invalid CRC. */
    GameResult invalid = {.number = 5, .tolerance_mdeg = 6000, .outcome = GAME_ABORTED};
    score_encode(persistent + 128, &invalid);
    memcpy(persistent + 160, persistent + 96, 32);
    persistent[160 + 12] ^= 1;
    assert(!score_decode(persistent + 128, &invalid));
    assert(!score_decode(persistent + 160, &invalid));
    media_missing = true;
    runtime_init();
    calibrate();
    send("start\n");
    assert(runtime_game()->number == 0 && runtime_game()->state == GAME_READY);
    media_missing = false;
    send("recover\n");
    assert(request_count == 1 && journal_requests[0].operation == JOURNAL_RECOVER);
    advance(10);
    send("start\nstatus\n");
    assert(runtime_game()->number == 0 && runtime_game()->state == GAME_READY);
    assert(!strstr(output, "storage=recovered"));
    advance(120);
    assert(runtime_game()->number == 4);
    assert(strstr(output, "storage=recovered ok=1 history=4 rejected=2"));
    send("export\n"); advance(5);
    assert(strstr(output, "score game=4 outcome=aborted"));
    assert(strstr(output, "export=end count=4"));
    send("start\nabort\n"); advance(30);
    assert(strstr(output, "persist game=5 committed=1"));
    GameResult resumed;
    assert(score_decode(persistent + 192, &resumed) && resumed.number == 5);
    puts("journal events: deferred request, retry, 4 credits, BGS3 CRC/commit, incremental recovery and append after torn slots PASS");
    return 0;
}
#else
int main(void){
    reset();assert(strstr(output,"BalanceGame build="));
    assert(strstr(output,"selftest imu=1") && !led);
    send("start\n");assert(runtime_game()->state==GAME_UNCALIBRATED);
    calibrate();
    send("start\r\n");assert(runtime_game()->state==GAME_COUNTDOWN);
    pot=4095;advance(2050);
    assert(runtime_game()->state==GAME_ROUND && runtime_game()->tolerance_mdeg==6000);
    send("calibrate\n");assert(runtime_game()->state==GAME_ROUND);
    assert(strstr(output,"command=calibrate accepted=0"));
    advance(3000);assert(runtime_game()->completed==1);
    send("abort\nstart\nabort\nexport\nexport\n");
    assert(strstr(output,"export=busy"));
    advance(10);assert(strstr(output,"export=end count=2"));
    assert(strstr(output,"result game=2 outcome=aborted"));
    send("probe\nimuaddr 0x69\n");
    assert(runtime_game()->state==GAME_FAULT && strstr(output,"imuaddr=0x69 bus=1"));
    advance(1100);assert(runtime_game()->state==GAME_FAULT);
    send("imuaddr 0x68\nstart\n");assert(runtime_game()->state==GAME_FAULT);
    calibrate();send("start\n");
    bus_failure=BUS_TIMEOUT;advance(25);
    assert(runtime_game()->result.outcome==GAME_INVALID && !led);
    unsigned failed_reads=reads;advance(500);assert(reads==failed_reads);
    bus_failure=BUS_OK;advance(600);assert(strstr(output,"imu=recovered"));
    calibrate();adc_works=false;advance(60);send("start\n");
    assert(runtime_game()->state==GAME_READY);
    adc_works=true;advance(50);
    pressed=true;advance(29);assert(runtime_game()->state==GAME_READY);
    advance(2);assert(runtime_game()->state==GAME_READY);
    advance(1);assert(runtime_game()->state==GAME_COUNTDOWN);
    advance(100);assert(runtime_game()->state==GAME_COUNTDOWN);
    pressed=false;advance(32);pressed=true;advance(32);
    assert(runtime_game()->result.outcome==GAME_ABORTED);
    send("bringup\n");advance(4001);assert(!led && strstr(output,"tick=4"));
    send("unknown\n");assert(strstr(output,"command=unknown accepted=0"));
    char longline[100];memset(longline,'x',sizeof(longline));queue_bytes(longline,sizeof(longline));
    queue_bytes("\nstart\n",7);advance(3);
    assert(strstr(output,"command=rejected reason=line"));
    /* The valid suffix after the rejected line may start a new game. */
    send("abort\n");
    queue_bytes("sta\0rt\n",7);runtime_poll();
    assert(runtime_game()->state!=GAME_COUNTDOWN);
    rx_overflow=true;send("start\n");assert(runtime_game()->state!=GAME_COUNTDOWN);
    tx_space=0;send("status\n");tx_space=2047;runtime_poll();
    send("status\n");assert(strstr(output,"tx_dropped="));
    reset();
    tx_space=0;send("export\n");tx_space=2047;advance(2);
    assert(!strstr(output,"export=end")); /* rejected start cannot emit a dangling end */
    send("export\n");advance(1);
    assert(strstr(output,"export=begin count=0") && strstr(output,"export=end count=0"));
    bus_failure=BUS_NACK;runtime_init();assert(runtime_game()->state==GAME_FAULT);
    send("calibrate\n");assert(runtime_game()->state==GAME_FAULT);
    bus_failure=BUS_OK;reset();
    assert(runtime_game()->state==GAME_UNCALIBRATED && runtime_game()->number==0);
    calibrate();send("quiet on\nstart\n");advance(70);send("abort\n");advance(70);
    runtime_init();assert(runtime_game()->number==1 && runtime_game()->state==GAME_UNCALIBRATED);
    send("export\n");advance(5);assert(strstr(output,"score game=1 outcome=aborted"));
    reset();calibrate();send("quiet on\n");
    uint32_t hour_started=clock_ms;
    uint32_t imu_before=perf_stats[PERF_IMU].count;
    for(unsigned second=0;second<3600;++second){
        if(second%30==0)send("start\n");
        advance(1000);
    }
    assert(clock_ms-hour_started==3600000 && runtime_game()->number==120);
    assert(perf_stats[PERF_IMU].count-imu_before==180000);
    assert(runtime_game()->state==GAME_RESULT && runtime_game()->result.outcome==GAME_LOST);
    runtime_init();assert(runtime_game()->number==120);
    assert(strstr(output,"restored=32"));
    puts("runtime host: accelerated 3600-second logical schedule, 180000 IMU releases, 120 persisted lost games, reboot restored last 32; not MCU time PASS");
    reset();calibrate();send("quiet on\nload 1\nstats reset\n");read_cost_ms=3;advance(100);
    assert(perf_stats[PERF_IMU].missed>0 && perf_stats[PERF_IMU].max>=3000);
    printf("runtime host injected 3ms bus / 1ms release: imu n=%u max_us=%u missed=%u jitter_max_us=%d; not hardware timings PASS\n",
        perf_stats[PERF_IMU].count,perf_stats[PERF_IMU].max,perf_stats[PERF_IMU].missed,perf_stats[PERF_IMU].jitter_max);
    reset();calibrate();send("quiet on\nstats reset\n");delayed_reads=true;advance(200);
    assert(perf_stats[PERF_IMU].count>=9 && perf_stats[PERF_GAME].count>=195);
    assert(perf_stats[PERF_GAME].missed==0);
    puts("runtime host: delayed sensor response leaves game polling active PASS");
    stats_line_cost_ms=12;send("stats\n");advance(120);
    assert(runtime_game()->state==GAME_READY);
    puts("runtime host: sensor sampling continues between slow statistics lines PASS");
    reset();media_missing=true;runtime_init();calibrate();send("start\n");
    assert(runtime_game()->state==GAME_READY);
    media_missing=false;send("recover\nstart\n");assert(runtime_game()->state==GAME_COUNTDOWN);
    puts("runtime: concurrent inputs, commands, bounded export, faults/retry, reset PASS");
    return 0;
}

#endif
