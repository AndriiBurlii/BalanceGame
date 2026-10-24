#include "mpu6050.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct { BusResult failure; uint8_t id; unsigned writes; } Fake;
static BusResult read_bus(void *ctx,uint8_t address,uint8_t reg,uint8_t *data,size_t length) {
    Fake *f=ctx; assert(address==0x68);
    if (f->failure) return f->failure;
    if (reg==0x75) { assert(length==1); *data=f->id; }
    else {
        assert(reg==0x3b && length==14);
        /* Constructed register values, not a captured Wokwi transaction. */
        uint8_t bytes[14]={0x40,0,0xc0,0,0x20,0,0x01,0x54,0,0x83,0xff,0x7d,0,0};
        memcpy(data,bytes,14);
    }
    return BUS_OK;
}
static BusResult write_bus(void *ctx,uint8_t addr,uint8_t reg,const uint8_t *data,size_t length) {
    Fake *f=ctx;
    const uint8_t expected[][2]={{0x6b,1},{0x19,9},{0x1a,3},{0x1b,0},{0x1c,0}};
    assert(addr==0x68 && length==1 && f->writes<5);
    assert(reg==expected[f->writes][0] && *data==expected[f->writes][1]);
    ++f->writes;
    return f->failure;
}
static BusResult fail_write(void *ctx,uint8_t a,uint8_t r,const uint8_t *d,size_t n) {
    (void)ctx;(void)a;(void)r;(void)d;(void)n;return BUS_TIMEOUT;
}
int main(void) {
    Fake f={BUS_OK,0x68,0};Mpu6050 m={{&f,read_bus,write_bus},0x68};
    assert(mpu6050_init(&m)==BUS_OK && f.writes==5);
    ImuSample s;
    assert(mpu6050_read(&m,&s)==BUS_OK);
    assert(s.accel_mg[0]==1000 && s.accel_mg[1]==-1000 && s.accel_mg[2]==500);
    assert(s.gyro_mdps[0]==1000 && s.gyro_mdps[1]==-1000 && s.temperature_mc==37530);
    ImuSample previous=s;
    for (BusResult failure=BUS_NACK;failure<=BUS_ERROR;++failure) {
        f.failure=failure;
        assert(mpu6050_init(&m)==failure);
        assert(mpu6050_read(&m,&s)==failure);
        assert(!memcmp(&s,&previous,sizeof(s)));
    }
    f.failure=BUS_OK;f.id=0x69;
    assert(mpu6050_init(&m)==BUS_ERROR);
    f.id=0x68;m.bus.write=fail_write;
    assert(mpu6050_init(&m)==BUS_TIMEOUT);
    puts("driver: ID, configuration order, signed units, NACK/timeout/error PASS");
    return 0;
}
