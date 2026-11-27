#include "runtime.h"
#include "board.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t clock_ms;
static uint16_t pot=2048;
static bool pressed,led,adc_works=true,rx_overflow,tx_overflow;
static unsigned tx_space=2047,reads;
static BusResult bus_failure;
static char rx[8192],output[400000];
static size_t rx_head,rx_tail,output_len;
static BusResult read_bus(void *ctx,uint8_t address,uint8_t reg,uint8_t *data,size_t n) {
    (void)ctx; ++reads;
    if (bus_failure) return bus_failure;
    if (address!=0x68) return BUS_NACK;
    if(reg==0x75){assert(n==1);data[0]=0x68;}
    else {assert(reg==0x3b && n==14);memset(data,0,n);data[4]=0x40;}
    return BUS_OK;
}
static BusResult write_bus(void *c,uint8_t a,uint8_t r,const uint8_t *d,size_t n) {
    (void)c;(void)a;(void)r;(void)d;(void)n;return bus_failure;
}
void board_init(void) {}
SensorBus board_sensor_bus(void){return (SensorBus){0,read_bus,write_bus};}
bool board_read_pot(uint16_t *value){*value=pot;return adc_works;}
bool board_button(void){return pressed;}
uint32_t board_millis(void){return clock_ms;}
unsigned board_tx_space(void){return tx_space;}
void board_imu_marker(bool on){(void)on;}
void board_led(bool on){led=on;}
int board_get_char(void){return rx_tail==rx_head?-1:(unsigned char)rx[rx_tail++];}
bool board_rx_overflow(void){bool v=rx_overflow;rx_overflow=false;return v;}
bool board_tx_overflow(void){bool v=tx_overflow;tx_overflow=false;return v;}
int board_put_char(int ch){
    assert(output_len+1<sizeof(output));output[output_len++]=(char)ch;output[output_len]=0;return ch;
}
static void queue_bytes(const char *s,size_t n){assert(rx_head+n<sizeof(rx));memcpy(rx+rx_head,s,n);rx_head+=n;}
static void send(const char *s){queue_bytes(s,strlen(s));runtime_poll();}
static void advance(unsigned duration){for(unsigned i=0;i<duration;++i){++clock_ms;runtime_poll();}}
static void calibrate(void){
    send("calibrate\n");advance(1000);
    assert(runtime_game()->state==GAME_READY);
}
static void reset(void){
    clock_ms=0;rx_head=rx_tail=output_len=0;output[0]=0;
    pressed=led=rx_overflow=tx_overflow=false;adc_works=true;bus_failure=BUS_OK;
    pot=2048;tx_space=2047;runtime_init();
}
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
    advance(2);assert(runtime_game()->state==GAME_COUNTDOWN);
    advance(100);assert(runtime_game()->state==GAME_COUNTDOWN);
    pressed=false;advance(31);pressed=true;advance(31);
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
    tx_space=0;send("status\n");tx_space=2047;tx_overflow=true;runtime_poll();
    send("status\n");assert(strstr(output,"tx_dropped="));
    reset();send("export\n");advance(1);assert(strstr(output,"export=end count=0"));
    bus_failure=BUS_NACK;runtime_init();assert(runtime_game()->state==GAME_FAULT);
    send("calibrate\n");assert(runtime_game()->state==GAME_FAULT);
    bus_failure=BUS_OK;reset();
    assert(runtime_game()->state==GAME_UNCALIBRATED && runtime_game()->number==0);
    puts("runtime: concurrent inputs, commands, bounded export, faults/retry, reset PASS");
    return 0;
}
