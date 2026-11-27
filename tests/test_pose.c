#include "pose.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
    int32_t roll = 12345;
    assert(pose_roll((int32_t[]){0,0,1000}, &roll) && roll == 0);
    assert(pose_roll((int32_t[]){0,259,966}, &roll) && abs(roll-15000)<50);
    assert(pose_roll((int32_t[]){0,-259,966}, &roll) && abs(roll+15000)<50);
    assert(!pose_roll((int32_t[]){0,0,0}, &roll));
    assert(!pose_roll((int32_t[]){0,0,2000}, &roll));
    assert(!pose_roll((int32_t[]){0,1000,0}, &roll));
    assert(!pose_roll((int32_t[]){INT_MAX,INT_MAX,INT_MAX}, &roll));
    assert(pose_roll((int32_t[]){0,0,850}, &roll));
    assert(pose_roll((int32_t[]){0,0,1150}, &roll));
    assert(!pose_roll((int32_t[]){0,0,849}, &roll));
    assert(!pose_roll((int32_t[]){0,0,1151}, &roll));
    assert(pose_tolerance(0)==2000 && pose_tolerance(2048)==6000);
    assert(pose_tolerance(4095)==10000 && pose_tolerance(65535)==10000);
    PoseCalibration c; pose_calibration_begin(&c);
    for (unsigned i=0;i<49;++i) assert(!pose_calibration_feed(&c,i*20,500,true));
    assert(pose_calibration_feed(&c,980,500,true));
    assert(c.count==50 && c.baseline==500 && !c.failed);
    assert(pose_calibration_feed(&c,1000,500,true));
    pose_calibration_begin(&c);
    assert(!pose_calibration_feed(&c,UINT32_MAX-10,-500,true));
    assert(!pose_calibration_feed(&c,9,500,true));
    assert(pose_calibration_feed(&c,29,501,true) && c.failed);
    assert(pose_calibration_feed(&c,49,0,true));
    pose_calibration_begin(&c);
    assert(pose_calibration_feed(&c,0,10001,true) && c.failed);
    pose_calibration_begin(&c);
    assert(pose_calibration_feed(&c,0,0,false) && c.failed);
    pose_calibration_begin(&c);
    assert(!pose_calibration_feed(&c,0,0,true));
    assert(pose_calibration_feed(&c,41,0,true) && c.failed);
    pose_calibration_begin(&c);
    assert(!pose_calibration_feed(&c,0,0,true));
    assert(pose_calibration_feed(&c,0,0,true) && c.failed);
    puts("pose: signed roll, physical validity, calibration, ADC endpoints PASS");
    return 0;
}
