#include "mpu6050.h"
#include "pose.h"
#include "game.h"
#include "fixtures/wokwi_mpu6050.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t reg, value;
    bool read;
} Exchange;
static const Exchange startup[] = {
    {0x75,0x68,true}, {0x6b,1,false}, {0x6b,1,true},
    {0x19,9,false}, {0x19,9,true}, {0x1a,3,false}, {0x1a,3,true},
    {0x1b,0,false}, {0x1b,0,true}, {0x1c,0,false}, {0x1c,0,true}
};
typedef struct {
    unsigned cursor, rejected_exchange;
    uint8_t identity;
    BusResult failure;
    bool sampling;
    int corrupt_read;
    uint8_t frame[14];
} Wire;
static void word(uint8_t *bytes, int16_t value) {
    bytes[0]=(uint8_t)((uint16_t)value>>8);
    bytes[1]=(uint8_t)value;
}
static BusResult transact(Wire *w,uint8_t address,uint8_t reg,bool reading,uint8_t *data,size_t count) {
    assert(address==0x68);
    if (w->sampling) {
        assert(reading && reg==0x3b && count==14);
        if (w->failure!=BUS_OK) return w->failure;
        memcpy(data,w->frame,14);
        return BUS_OK;
    }
    unsigned position=w->cursor++;
    assert(position<sizeof(startup)/sizeof(startup[0]));
    Exchange expected=startup[position];
    assert(reading==expected.read && reg==expected.reg && count==1);
    if (position==w->rejected_exchange) return w->failure;
    if (reading) *data=reg==0x75 ? w->identity : (position==(unsigned)w->corrupt_read ? (uint8_t)(expected.value ^ (reg==0x1b || reg==0x1c ? 8u : 1u)) : expected.value);
    else assert(*data==expected.value);
    return BUS_OK;
}
static BusResult transfer_wire(void *ctx,uint8_t address,uint8_t reg,uint8_t *data,size_t count,int reading) {
    return transact(ctx,address,reg,reading != 0,data,count);
}

static Mpu6050 connect(Wire *wire) {
    *wire=(Wire){.rejected_exchange=99,.identity=0x68};
    Mpu6050 device={{wire,transfer_wire},0x68};
    assert(mpu6050_init(&device)==BUS_OK);
    assert(wire->cursor==11);
    wire->sampling=true;
    return device;
}
static void startup_failures(void) {
    for (unsigned exchange=0;exchange<11;++exchange) {
        for (BusResult reason=BUS_NACK;reason<=BUS_ERROR;++reason) {
            Wire wire={.rejected_exchange=exchange,.identity=0x68,.failure=reason};
            Mpu6050 device={{&wire,transfer_wire},0x68};
            assert(mpu6050_init(&device)==reason);
            assert(wire.cursor==exchange+1); /* no commands after failure */
        }
    }
    for (unsigned position=2; position<=10; position+=2) {
        Wire wire={.rejected_exchange=99,.identity=0x68,.corrupt_read=(int)position};
        Mpu6050 device={{&wire,transfer_wire},0x68};
        assert(mpu6050_init(&device)==BUS_ERROR && wire.cursor==position+1);
    }
    assert(mpu6050_init(NULL)==BUS_ERROR);
    Wire wire={.rejected_exchange=99,.identity=0xff};
    Mpu6050 device={{&wire,transfer_wire},0x68};
    assert(mpu6050_init(&device)==BUS_ERROR && wire.cursor==1);
}
static void game_transport(bool fail_before_win) {
    Wire wire; Mpu6050 device=connect(&wire);
    Game g;game_init(&g);
    assert(game_calibrate_begin(&g));
    game_calibrate_end(&g,true,0);
    word(wire.frame+4,16384);
    ImuSample measured;
    assert(mpu6050_read(&device,&measured)==BUS_OK);
    int32_t roll=0;assert(pose_roll(measured.accel_mg,&roll));
    game_sample(&g,0,roll,true);
    assert(game_start(&g,0,2000));
    for (uint32_t now=20;now<=11100;now+=20) {
        /* Synthetic gravity vectors for BalanceGame targets, not captured bytes. */
        const int16_t y[]={0,4240,-4240};
        const int16_t z[]={16384,15826,15826};
        unsigned target=g.completed<3?g.completed:2;
        word(wire.frame+2,y[target]);word(wire.frame+4,z[target]);
        if (fail_before_win && g.completed==2 && game_hold_ms(&g,now)>=2980)
            wire.failure=BUS_TIMEOUT;
        ImuSample previous=measured;
        BusResult status=mpu6050_read(&device,&measured);
        if(status!=BUS_OK) {
            assert(!memcmp(&previous,&measured,sizeof(measured)));
            game_bus_fault(&g,now);
            break;
        }
        assert(pose_roll(measured.accel_mg,&roll));
        game_sample(&g,now,roll,true);
        if(g.state==GAME_RESULT)break;
    }
    if(fail_before_win)
        assert(g.result.outcome==GAME_INVALID && g.result.completed==2 && !g.holding);
    else assert(g.result.outcome==GAME_WON && g.result.completed==3);
}
static void units_and_output_preservation(void) {
    Wire wire;Mpu6050 device=connect(&wire);
    word(wire.frame,-8192);word(wire.frame+2,0);word(wire.frame+4,16384);
    word(wire.frame+6,-340);word(wire.frame+8,262);word(wire.frame+10,-393);
    ImuSample observed;
    assert(mpu6050_read(&device,&observed)==BUS_OK);
    assert(observed.accel_mg[0]==-500 && observed.accel_mg[2]==1000);
    assert(observed.gyro_mdps[0]==2000 && observed.gyro_mdps[1]==-3000);
    assert(observed.temperature_mc==35530);
    ImuSample before=observed;
    for (BusResult reason=BUS_NACK;reason<=BUS_ERROR;++reason) {
        wire.failure=reason;
        assert(mpu6050_read(&device,&observed)==reason);
        assert(!memcmp(&before,&observed,sizeof(before)));
    }
}
static void signed_boundaries(void) {
    uint8_t frame[14]={0}; ImuSample sample;
    word(frame,-32768); word(frame+2,32767); word(frame+4,-1);
    word(frame+6,-32768); word(frame+8,-32768); word(frame+10,32767);
    mpu6050_decode(frame,&sample);
    assert(sample.accel_mg[0]==-2000 && sample.accel_mg[1]==1999 && sample.accel_mg[2]==0);
    assert(sample.gyro_mdps[0]==-250137 && sample.gyro_mdps[1]==250129);
    assert(sample.temperature_mc==-59846);
}
static void captured_positive_roll(void) {
    Wire wire; Mpu6050 device=connect(&wire);
    memcpy(wire.frame,wokwi_positive_roll,sizeof(wire.frame));
    ImuSample sample;
    assert(mpu6050_read(&device,&sample)==BUS_OK);
    assert(sample.accel_mg[0]==0 && sample.accel_mg[1]==250 && sample.accel_mg[2]==1000);
    assert(sample.gyro_mdps[0]==0 && sample.gyro_mdps[1]==0 && sample.gyro_mdps[2]==0);
    assert(sample.temperature_mc==24001);
    int32_t roll;
    assert(pose_roll(sample.accel_mg,&roll) && roll==14036);
}
int main(void) {
    startup_failures();units_and_output_preservation();signed_boundaries();
    game_transport(false);game_transport(true);
    captured_positive_roll();
    puts("driver: scripted exchanges, units, three targets and pre-win bus failure PASS; synthetic scenarios and own Wokwi captured positive-roll frame");
    return 0;
}
