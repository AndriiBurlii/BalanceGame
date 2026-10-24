#include "runtime.h"
#include "board.h"
#include "game.h"
#include "pose.h"
#include "history.h"
#include "button.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#ifndef BUILD_ID
#define BUILD_ID "local"
#endif
static Game game;
static PoseCalibration calibration;
static ScoreHistory history;
static ScoreSnapshot snapshot;
static GameButton button;
static Mpu6050 imu;
static ImuSample sample;
static uint32_t imu_due, adc_due, status_due, retry_at, adc_at;
static bool imu_ok, adc_ok, exporting, discard;
static unsigned export_position, command_length, bringup_ticks;
static uint32_t bringup_at;
static uint16_t adc_raw;
static char command[48];
static uint32_t dropped_lines;

static bool line(const char *format, ...) {
    char text[240];
    va_list args;
    va_start(args, format);
    int count = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (count < 0 || (unsigned)count + 2 >= sizeof(text) ||
        board_tx_space() < (unsigned)count + 2) { ++dropped_lines; return false; }
    for (int i = 0; i < count; ++i) (void)board_put_char(text[i]);
    (void)board_put_char('\r'); (void)board_put_char('\n');
    return true;
}
static void print_result(const char *prefix, const GameResult *r) {
    (void)line("%s game=%lu outcome=%s completed=%u tolerance_mdeg=%ld duration_ms=%lu reason=%s",
        prefix, (unsigned long)r->number, game_outcome_name((GameOutcome)r->outcome),
        r->completed, (long)r->tolerance_mdeg, (unsigned long)r->duration_ms,
        game_reason_name((GameReason)r->reason));
}
static void collect_result(void) {
    if (!game.result_pending) return;
    history_append(&history, game.result);
    print_result("result", &game.result);
    game.result_pending = false;
}
static void status(uint32_t now) {
    uint32_t elapsed = game.state == GAME_ROUND ? now - game.round_started : 0;
    (void)line("t_ms=%lu state=%s game=%lu round=%u target_mdeg=%ld roll_mdeg=%ld valid=%u tol_mdeg=%ld hold_ms=%lu left_ms=%lu adc=%u",
        (unsigned long)now, game_state_name(game.state), (unsigned long)game.number,
        game.completed < 3 ? game.completed + 1 : 3, (long)game_target(&game),
        (long)(game.roll_mdeg - game.baseline_mdeg), game.sample_valid,
        (long)(game_active(&game) ? game.tolerance_mdeg : pose_tolerance(adc_raw)),
        (unsigned long)game_hold_ms(&game, now),
        (unsigned long)(elapsed <= 20000 ? 20000 - elapsed : 0), adc_raw);
}
static bool start(uint32_t now) {
    return !bringup_ticks && adc_ok && now - adc_at <= 100 &&
           game_start(&game, now, pose_tolerance(adc_raw));
}
static void begin_calibration(uint32_t now) {
    if (!game_calibrate_begin(&game)) { (void)line("command=calibrate accepted=0"); return; }
    bringup_ticks = 0;
    BusResult result = mpu6050_init(&imu);
    imu_ok = result == BUS_OK;
    retry_at = now;
    if (!imu_ok) game_bus_fault(&game, now);
    else pose_calibration_begin(&calibration);
    (void)line("command=calibrate accepted=%u bus=%u", imu_ok, result);
}
static void execute(uint32_t now) {
    bool accepted = false;
    if (!strcmp(command, "calibrate")) { begin_calibration(now); return; }
    if (!strcmp(command, "start")) accepted = start(now);
    else if (!strcmp(command, "abort")) accepted = game_abort(&game, now);
    else if (!strcmp(command, "status")) {
        status(now);
        (void)line("history=%u overwritten=%lu tx_dropped=%lu adc_ok=%u imu_ok=%u",
                   history.count, (unsigned long)history.overwritten,
                   (unsigned long)dropped_lines, adc_ok, imu_ok);
        return;
    } else if (!strcmp(command, "export")) {
        if (exporting) { (void)line("export=busy"); return; }
        history_snapshot(&history, &snapshot);
        exporting = true; export_position = 0;
        (void)line("export=begin count=%u overwritten=%lu", snapshot.count,
                   (unsigned long)snapshot.overwritten);
        return;
    } else if (!strcmp(command, "probe")) {
        uint8_t id = 0;
        SensorBus bus = board_sensor_bus();
        BusResult result = bus.read(bus.context, imu.address, 0x75, &id, 1);
        (void)line("probe address=0x%02x id=0x%02x bus=%u", imu.address, id, result);
        if (result != BUS_OK || id != 0x68) game_bus_fault(&game, now);
        return;
    } else if (!strcmp(command, "imuaddr 0x68") || !strcmp(command, "imuaddr 0x69")) {
        imu.address = command[11] == '9' ? 0x69 : 0x68;
        BusResult result = mpu6050_init(&imu);
        imu_ok = result == BUS_OK; retry_at = now;
        game_bus_fault(&game, now);
        (void)line("imuaddr=0x%02x bus=%u calibration_required=1", imu.address, result);
        return;
    } else if (!strcmp(command, "bringup") && !game_active(&game) &&
               game.state != GAME_CALIBRATING) {
        bringup_ticks = 4; bringup_at = now;
        (void)line("bringup=begin led_diagnostic=1");
        return;
    }
    (void)line("command=%s accepted=%u", command, accepted);
}
static void receive(uint32_t now) {
    if (board_rx_overflow()) { discard = true; command_length = 0; }
    for (unsigned budget = 0; budget < 64; ++budget) {
        int ch = board_get_char();
        if (ch < 0) break;
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (discard) (void)line("command=rejected reason=line");
            else if (command_length) { command[command_length] = 0; execute(now); collect_result(); }
            command_length = 0; discard = false;
        } else if (ch < 32 || ch > 126 || command_length >= sizeof(command) - 1) {
            discard = true; command_length = 0;
        } else if (!discard) command[command_length++] = (char)ch;
    }
}
void runtime_init(void) {
    game_init(&game); memset(&history, 0, sizeof(history));
    memset(&snapshot, 0, sizeof(snapshot)); memset(&button, 0, sizeof(button));
    exporting = discard = false; command_length = export_position = dropped_lines = 0;
    bringup_ticks = 0; memset(&sample, 0, sizeof(sample));
    board_init();
    imu = (Mpu6050){board_sensor_bus(), 0x68};
    BusResult result = mpu6050_init(&imu);
    imu_ok = result == BUS_OK;
    adc_ok = board_read_pot(&adc_raw);
    uint32_t now = board_millis();
    adc_at = retry_at = imu_due = adc_due = status_due = now;
    board_led(false);
    (void)line("BalanceGame build=%s state=uncalibrated storage=RAM", BUILD_ID);
    (void)line("selftest imu=%u bus=%u adc=%u raw=%u gpio=%u uart=1",
               imu_ok, result, adc_ok, adc_raw, board_button());
    if (!imu_ok) game_bus_fault(&game, now);
}
void runtime_poll(void) {
    uint32_t now = board_millis();
    if (now - adc_due >= 50) {
        adc_due = now;
        adc_ok = board_read_pot(&adc_raw);
        if (adc_ok) adc_at = board_millis();
    }
    if (!imu_ok && now - retry_at >= 1000) {
        retry_at = now;
        imu_ok = mpu6050_init(&imu) == BUS_OK;
        if (imu_ok) (void)line("imu=recovered calibration_required=1");
    }
    if (imu_ok && now - imu_due >= 20) {
        imu_due = now;
        board_imu_marker(true);
        BusResult result = mpu6050_read(&imu, &sample);
        uint32_t measured = board_millis();
        board_imu_marker(false);
        if (result != BUS_OK) {
            imu_ok = false; retry_at = measured;
            game_bus_fault(&game, measured);
            (void)line("imu=fault bus=%u", result);
        } else {
            int32_t roll = 0;
            bool valid = pose_roll(sample.accel_mg, &roll);
            game_sample(&game, measured, roll, valid);
            if (game.state == GAME_CALIBRATING &&
                pose_calibration_feed(&calibration, measured, roll, valid)) {
                game_calibrate_end(&game, !calibration.failed, calibration.baseline);
                (void)line("calibration=%s count=%u baseline_mdeg=%ld",
                    calibration.failed ? "rejected" : "ready", calibration.count,
                    (long)game.baseline_mdeg);
            }
        }
    }
    now = board_millis();
    collect_result();
    if (button_poll(&button, board_button(), now)) {
        bool accepted = game_active(&game) ? game_abort(&game, now) : start(now);
        (void)line("t_ms=%lu button=press accepted=%u", (unsigned long)now, accepted);
        collect_result();
    }
    receive(now);
    game_tick(&game, board_millis());
    collect_result();
    if (exporting && board_tx_space() >= 480) {
        if (export_position < snapshot.count)
            print_result("score", &snapshot.entries[export_position++]);
        else { (void)line("export=end count=%u", snapshot.count); exporting = false; }
    }
    now = board_millis();
    if (now - status_due >= 200) { status_due = now; status(now); }
    if (bringup_ticks && now - bringup_at >= 1000) {
        bringup_at = now;
        (void)line("tick=%u t_ms=%lu led=%u", 5 - bringup_ticks,
                   (unsigned long)now, bringup_ticks % 2);
        board_led((bringup_ticks-- % 2) != 0);
        if (!bringup_ticks) board_led(false);
    } else if (!bringup_ticks) board_led(game.holding && game.state == GAME_ROUND);
    if (board_tx_overflow()) ++dropped_lines;
}
const Game *runtime_game(void) { return &game; }
