#include "runtime.h"
#include "board.h"
#include "game.h"
#include "pose.h"
#include "difficulty.h"
#include "history.h"
#include "button.h"
#include "score_store.h"
#include "perf.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "log_format.h"
#include "journal_events.h"
#ifdef BALANCE_RTOS
#include "FreeRTOS.h"
#include "task.h"
#include "rtos_app.h"

#endif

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
static uint32_t imu_due, adc_due, status_due, retry_at;
static bool imu_ok, discard;
static volatile bool exporting;
static unsigned export_position, command_length, bringup_ticks;
static uint32_t bringup_at;
static DifficultyInput difficulty;
static char command[48];
static uint32_t dropped_lines;
static ScoreStore store;
#ifdef BALANCE_JOURNAL_EVENTS
/* Game owns its admission credits and current RAM history. Journal owns the
 * medium, the write queue and the temporary history reconstructed by recover. */
static bool journal_ready, recovery_pending, result_logged;
static unsigned journal_slots;
static bool scanning;
static ScoreHistory recovered_history;
static ScoreStoreScan recovery_scan;
#endif
static PerfStat stats_snapshot[PERF_COUNT];
static unsigned stats_position;
static volatile bool stats_sending;
static bool quiet, response_pin;
static uint32_t store_due, game_due, imu_period = 20;
static uint32_t command_events, command_latency_max, button_events, button_latency_max;
static uint64_t command_latency_sum, button_latency_sum;
static unsigned cut_phase;
static volatile bool imu_pending;
static uint32_t imu_started_us;
static void cancel_imu_read(void) {
    if (imu_pending) { board_imu_cancel(); board_imu_marker(false); imu_pending = false; }
}
static void drop_line(void) {
#ifdef BALANCE_RTOS
    taskENTER_CRITICAL();
#endif
    ++dropped_lines;
#ifdef BALANCE_RTOS
    taskEXIT_CRITICAL();
#endif
}

bool runtime_line(const char *format, ...) {
    char text[240];
    va_list args;
    va_start(args, format);
    int count = log_format(text, sizeof(text), format, args);
    va_end(args);
    if (count < 0 || (unsigned)count + 2 >= sizeof(text)) { drop_line(); return false; }
    text[count] = '\r'; text[count + 1] = '\n';
    if (!board_tx_write((const uint8_t *)text, (size_t)count + 2)) {
        drop_line(); return false;
    }
    return true;
}
#define line runtime_line
static void print_result(const char *prefix, const GameResult *r) {
    (void)line("%s game=%lu outcome=%s completed=%u tolerance_mdeg=%ld duration_ms=%lu reason=%s",
        prefix, (unsigned long)r->number, game_outcome_name((GameOutcome)r->outcome),
        r->completed, (long)r->tolerance_mdeg, (unsigned long)r->duration_ms,
        game_reason_name((GameReason)r->reason));
}
static void persist_queued(const GameResult *result) {
    bool queued = score_store_submit(&store, result);
    (void)line("persist game=%lu queued=%u pending=%u", (unsigned long)result->number, queued, store.queued);
}
static void collect_result(void) {
    if (!game.result_pending) return;
#ifdef BALANCE_JOURNAL_EVENTS
    if (!result_logged) {
        history_append(&history, game.result);
        print_result("result", &game.result);
        result_logged = true;
    }
    JournalRequest request = {.operation = JOURNAL_SUBMIT, .result = game.result};
    if (!journal_post_request(&request)) return;
    if (journal_slots) --journal_slots;
    result_logged = false;
#else
    history_append(&history, game.result);
    print_result("result", &game.result);
    persist_queued(&game.result);
#endif
    game.result_pending = false;
}
typedef struct { char text[240]; unsigned n; bool overflow; } StatusLine;
static void status_text(StatusLine *out, const char *s) {
    while (*s) {
        if (out->n >= sizeof(out->text)) { out->overflow = true; return; }
        out->text[out->n++] = *s++;
    }
}
static void status_unsigned(StatusLine *out, uint32_t value) {
    char digits[10]; unsigned n = 0;
    do { digits[n++] = (char)('0' + value % 10u); value /= 10u; } while (value);
    while (n) {
        if (out->n >= sizeof(out->text)) { out->overflow = true; return; }
        out->text[out->n++] = digits[--n];
    }
}
static void status_signed(StatusLine *out, int32_t value) {
    uint32_t magnitude = (uint32_t)value;
    if (value < 0) { status_text(out, "-"); magnitude = 0u - magnitude; }
    status_unsigned(out, magnitude);
}
static void status(uint32_t now) {
    uint32_t elapsed = game.state == GAME_ROUND ? now - game.round_started : 0;
    StatusLine out; out.n = 0; out.overflow = false;
#define ST(label, value) do { status_text(&out, label); status_unsigned(&out, (uint32_t)(value)); } while (0)
#define SS(label, value) do { status_text(&out, label); status_signed(&out, (int32_t)(value)); } while (0)
    ST("t_ms=", now); status_text(&out, " state="); status_text(&out, game_state_name(game.state));
    ST(" game=", game.number); ST(" round=", game.completed < 3 ? game.completed + 1 : 3);
    SS(" target_mdeg=", game_target(&game)); SS(" roll_mdeg=", game.roll_mdeg - game.baseline_mdeg);
    ST(" valid=", game.sample_valid); SS(" tol_mdeg=", game_active(&game) ? game.tolerance_mdeg : pose_tolerance(difficulty.raw));
    ST(" hold_ms=", game_hold_ms(&game, now)); ST(" left_ms=", elapsed <= 20000 ? 20000 - elapsed : 0);
    ST(" adc=", difficulty.raw); status_text(&out, "\r\n");
#undef ST
#undef SS
    if (out.overflow || !board_tx_write((const uint8_t *)out.text, out.n)) drop_line();
}
static bool start(uint32_t now) {
    int32_t tolerance;
#ifdef BALANCE_JOURNAL_EVENTS
    bool can_store = journal_ready && journal_slots && !recovery_pending && !game.result_pending;
#else
    bool can_store = store.available && store.queued < 4;
#endif
    return !bringup_ticks && can_store &&
           difficulty_for_start(&difficulty, now, &tolerance) && game_start(&game, now, tolerance);
}
static void begin_calibration(uint32_t now) {
    if (!game_calibrate_begin(&game)) { (void)line("command=calibrate accepted=0"); return; }
    cancel_imu_read();
    bringup_ticks = 0;
    BusResult result = mpu6050_init(&imu);
    imu_ok = result == BUS_OK;
    retry_at = now;
    if (!imu_ok) game_bus_fault(&game, now);
    else pose_calibration_begin(&calibration);
    (void)line("command=calibrate accepted=%u bus=%u", imu_ok, result);
}
static void journal_nor(void) {
    uint32_t trace = board_nor_trace();
    ScoreMedia media = board_score_media();
    uint8_t data[32] = {0}, sr = 0xff;
    bool ok = media.read && media.read(media.context, 0, data, sizeof(data)) && media.status(media.context, &sr);
    (void)line("NOR ok=%u trace=%06lx sr=%02x prefix=%02x%02x%02x%02x crc32=%08lx",
        ok, (unsigned long)trace, sr, data[0], data[1], data[2], data[3], (unsigned long)score_crc(data, sizeof(data)));
}
static void journal_stats(void) {
    (void)line("STORE available=%u phase=%u queued=%u durable=%lu rejected=%lu failures=%lu lost=%lu cursor=%lu",
        store.available, store.phase, store.queued, (unsigned long)store.durable,
        (unsigned long)store.rejected, (unsigned long)store.failures,
        (unsigned long)store.queue_lost, (unsigned long)store.cursor);
}
static void journal_cut(unsigned phase) {
    cut_phase = phase;
    (void)line("cut=armed phase=%u model_power=1", phase);
}
static void report_recovery(bool ok, unsigned count, uint32_t rejected) {
    (void)line("storage=recovered ok=%u history=%u rejected=%lu", ok, count, (unsigned long)rejected);
}
#ifdef BALANCE_JOURNAL_EVENTS
static bool request_journal(JournalOperation operation, unsigned phase, const char *name) {
    JournalRequest request = {.operation = operation, .phase = phase};
    if (journal_post_request(&request)) return true;
    (void)line("command=%s accepted=0 reason=journal_busy", name);
    return false;
}
static void finish_recovery(void) {
    scanning = false;
    JournalResult result = {
        .kind = store.available ? JOURNAL_RECOVERED : JOURNAL_RECOVERY_FAILED,
        .last_number = store.last_number,
        .rejected = store.rejected,
        .history = &recovered_history,
    };
    journal_post_result(&result);
}
void runtime_journal_request(const JournalRequest *request) {
    switch (request->operation) {
    case JOURNAL_SUBMIT: persist_queued(&request->result); break;
    case JOURNAL_NOR: journal_nor(); break;
    case JOURNAL_STATS: journal_stats(); break;
    case JOURNAL_CUT: journal_cut(request->phase); break;
    case JOURNAL_RECOVER:
        board_flash_power(true);
        scanning = score_store_scan_begin(&store, board_score_media(), &recovered_history, &recovery_scan);
        if (!scanning) finish_recovery();
        break;
    }
}
void runtime_journal_result(const JournalResult *result) {
    switch (result->kind) {
    case JOURNAL_COMMITTED:
        ++journal_slots;
        break;
    case JOURNAL_FAILED:
        journal_ready = false;
        break;
    case JOURNAL_RECOVERED:
    case JOURNAL_RECOVERY_FAILED:
        history = *result->history;
        journal_ready = result->kind == JOURNAL_RECOVERED;
        if (journal_ready) game.number = result->last_number;
        journal_slots = journal_ready ? 4u : 0u;
        recovery_pending = false;
        report_recovery(journal_ready, history.count, result->rejected);
        break;
    }
}
#endif
static void execute(uint32_t now) {
    bool accepted = false;
#ifdef BALANCE_RTOS
    if (!strcmp(command, "tasks")) { rtos_report(); return; }
#endif
    if (!strcmp(command, "rig on") || !strcmp(command, "rig off")) {
        board_fixture(command[5] == 'n'); (void)line("rig=%s fixture=simulation", command + 4); return;
    } else if (!strcmp(command, "nor")) {
#ifdef BALANCE_JOURNAL_EVENTS
        (void)request_journal(JOURNAL_NOR, 0, "nor");
#else
        journal_nor();
#endif
        return;
    } else if (!strcmp(command, "stats reset")) {
        cancel_imu_read(); imu_due = board_millis();
        perf_reset(board_micros()); command_events = command_latency_max = button_events = button_latency_max = 0;
        command_latency_sum = button_latency_sum = 0;
        (void)line("stats=reset t_ms=%lu", (unsigned long)now); return;
    } else if (!strcmp(command, "stats")) {
        if (stats_sending) { (void)line("stats=busy"); return; }
        cancel_imu_read(); imu_due = board_millis();
#ifdef BALANCE_RTOS
        taskENTER_CRITICAL();
#endif
        memcpy(stats_snapshot, perf_stats, sizeof(stats_snapshot));
        uint64_t busy_us = perf_busy_us;
        uint32_t started_us = perf_started_us;
        stats_position = 0; stats_sending = true;
#ifdef BALANCE_RTOS
        taskEXIT_CRITICAL();
#endif
        uint32_t window = board_micros() - started_us;
        (void)line("MEASURE t_ms=%lu t_us=%lu window_us=%lu task_us=%lu active_permille=%lu polling_cpu=1000 stack=%u heap_peak=%u",
            (unsigned long)now, (unsigned long)board_micros(), (unsigned long)window,
            (unsigned long)busy_us, (unsigned long)(window ? busy_us * 1000u / window : 0),
            board_stack_used(), board_heap_peak());
        (void)line("EVENT command_n=%lu command_avg_us=%lu command_max_us=%lu button_n=%lu button_avg_us=%lu button_max_us=%lu rx_lost=%lu tx_dropped=%lu",
            (unsigned long)command_events, (unsigned long)(command_events ? command_latency_sum / command_events : 0),
            (unsigned long)command_latency_max, (unsigned long)button_events,
            (unsigned long)(button_events ? button_latency_sum / button_events : 0),
            (unsigned long)button_latency_max, (unsigned long)board_rx_losses(), (unsigned long)dropped_lines);
#ifdef BALANCE_JOURNAL_EVENTS
        (void)request_journal(JOURNAL_STATS, 0, "stats");
#else
        journal_stats();
#endif
        return;
    } else if (!strcmp(command, "quiet on") || !strcmp(command, "quiet off")) {
        quiet = command[7] == 'n'; (void)line("quiet=%u", quiet); return;
    } else if (!strcmp(command, "load 20") || !strcmp(command, "load 10") ||
               !strcmp(command, "load 5") || !strcmp(command, "load 2") || !strcmp(command, "load 1")) {
        unsigned value = 0; for (unsigned i = 5; command[i]; ++i) value = value * 10 + (unsigned)(command[i] - '0');
        imu_period = value; imu_due = now; (void)line("load_imu_ms=%u diagnostic=1", value); return;
    } else if (!strcmp(command, "cut body") || !strcmp(command, "cut commit") || !strcmp(command, "cut erase")) {
        unsigned phase = command[4] == 'b' ? SCORE_BODY : command[4] == 'c' ? SCORE_COMMIT : SCORE_ERASING;
#ifdef BALANCE_JOURNAL_EVENTS
        (void)request_journal(JOURNAL_CUT, phase, "cut");
        return;
    } else if (!strcmp(command, "recover") && !game_active(&game) && !journal_ready &&
               !recovery_pending && !game.result_pending) {
        recovery_pending = request_journal(JOURNAL_RECOVER, 0, "recover");
#else
        journal_cut(phase);
        return;
    } else if (!strcmp(command, "recover") && !game_active(&game) && !store.available) {
        board_flash_power(true);
        bool ok = score_store_open(&store, board_score_media(), &history);
        if (ok) game.number = store.last_number;
        report_recovery(ok, history.count, store.rejected);
#endif
        return;
    } else if (!strcmp(command, "reset")) { board_reboot(); return; }
    if (!strcmp(command, "calibrate")) { begin_calibration(now); return; }
    if (!strcmp(command, "start")) accepted = start(now);
    else if (!strcmp(command, "abort")) accepted = game_abort(&game, now);
    else if (!strcmp(command, "status")) {
        status(now);
        (void)line("history=%u overwritten=%lu tx_dropped=%lu adc_ok=%u imu_ok=%u tx_errors=%lu",
                   history.count, (unsigned long)history.overwritten,
                   (unsigned long)dropped_lines, difficulty.valid, imu_ok, (unsigned long)board_tx_errors());
        return;
    } else if (!strcmp(command, "export")) {
        if (exporting) { (void)line("export=busy"); return; }
        history_snapshot(&history, &snapshot);
        if (line("export=begin count=%u overwritten=%lu", snapshot.count,
                 (unsigned long)snapshot.overwritten)) {
            export_position = 0; exporting = true;
        }
        return;
    } else if (!strcmp(command, "probe")) {
        cancel_imu_read();
        uint8_t id = 0;
        SensorBus bus = board_sensor_bus();
        BusResult result = bus.transfer(bus.context, imu.address, 0x75, &id, 1, 1);
        (void)line("probe address=0x%02x id=0x%02x bus=%u", imu.address, id, result);
        if (result != BUS_OK || id != 0x68) game_bus_fault(&game, now);
        return;
    } else if (!strcmp(command, "imuaddr 0x68") || !strcmp(command, "imuaddr 0x69")) {
        cancel_imu_read();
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
    (void)now;
    if (board_rx_overflow()) { discard = true; command_length = 0; }
    for (unsigned budget = 0; budget < 64; ++budget) {
        int ch = board_get_char();
        if (ch < 0) break;
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (discard) (void)line("command=rejected reason=line");
            else if (command_length) {
                uint32_t start_us = board_micros(), received_us = board_rx_time();
                uint32_t latency = start_us - received_us;
                ++command_events; command_latency_sum += latency;
                if (latency > command_latency_max) command_latency_max = latency;
                command[command_length] = 0; execute(board_millis()); collect_result();
                perf_record(PERF_COMMAND, start_us, board_micros());
            }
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
    imu_pending = false;
    stats_sending = quiet = response_pin = false; cut_phase = 0; imu_period = 20;
    command_events = command_latency_max = button_events = button_latency_max = 0;
    command_latency_sum = button_latency_sum = 0;
    bool storage_ok = score_store_open(&store, board_score_media(), &history);
    if (storage_ok) game.number = store.last_number;
#ifdef BALANCE_JOURNAL_EVENTS
    journal_ready = storage_ok;
    journal_slots = storage_ok ? 4u : 0u;
    recovery_pending = result_logged = scanning = false;
#endif
    imu = (Mpu6050){board_sensor_bus(), 0x68};
    BusResult result = mpu6050_init(&imu);
    imu_ok = result == BUS_OK;
    uint16_t pot = 0;
    bool pot_ok = board_read_pot(&pot);
    uint32_t now = board_millis();
    difficulty_observe(&difficulty, pot_ok, pot, now);
    retry_at = imu_due = adc_due = status_due = store_due = game_due = now;
    perf_reset(board_micros());
    board_led(false);
    (void)line("BalanceGame build=%s state=uncalibrated storage=SPI_NOR ready=%u restored=%u t_ms=%lu t_us=%lu", BUILD_ID,
        storage_ok, history.count, (unsigned long)now, (unsigned long)board_micros());
    (void)line("selftest imu=%u bus=%u adc=%u raw=%u gpio=%u uart=1",
               imu_ok, result, difficulty.valid, difficulty.raw, board_button());
    if (!imu_ok) game_bus_fault(&game, now);
}
void runtime_poll(void) {
    uint32_t loop_start = board_micros(), t0;
    uint32_t now = board_millis();
    if (now - adc_due >= 50) {
        t0 = board_micros();
        perf_release(PERF_ADC, t0, 50000, (now - adc_due - 50) * 1000);
        adc_due += ((now - adc_due) / 50) * 50;
        uint16_t pot = 0;
        bool pot_ok = board_read_pot(&pot);
        difficulty_observe(&difficulty, pot_ok, pot, board_millis());
        perf_record(PERF_ADC, t0, board_micros());
    }
    if (!imu_ok && now - retry_at >= 1000) {
        t0 = board_micros();
        retry_at = now;
        imu_ok = mpu6050_init(&imu) == BUS_OK;
        if (imu_ok) (void)line("imu=recovered calibration_required=1");
        perf_record(PERF_RETRY, t0, board_micros());
    }
    now = board_millis();
    if (imu_ok && !imu_pending && now - imu_due >= imu_period) {
        t0 = board_micros();
        perf_release(PERF_IMU, t0, imu_period * 1000, (now - imu_due - imu_period) * 1000);
        imu_due += ((now - imu_due) / imu_period) * imu_period;
        board_imu_marker(true);
        imu_started_us = t0;
        imu_pending = board_imu_begin(imu.address);
        if (!imu_pending) {
            board_imu_marker(false); imu_ok = false; retry_at = now;
            game_bus_fault(&game, now);
            (void)line("imu=fault bus=%u", BUS_ERROR);
        }
    }
    if (imu_pending) {
        uint8_t data[14]; BusResult result;
        if (board_imu_poll(data, &result)) {
        imu_pending = false;
        uint32_t measured = board_millis();
        board_imu_marker(false);
        if (result != BUS_OK) {
            imu_ok = false; retry_at = measured;
            game_bus_fault(&game, measured);
            (void)line("imu=fault bus=%u", result);
        } else {
            mpu6050_decode(data, &sample);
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
        perf_record(PERF_IMU, imu_started_us, board_micros());
        }
    }
    now = board_millis();
    collect_result();
    bool button_level = board_button();
    now = board_millis();
    if (button_poll(&button, button_level, now)) {
        t0 = board_micros();
        bool accepted = game_active(&game) ? game_abort(&game, now) : start(now);
        uint32_t reacted = board_micros(), edge = board_button_time();
        uint32_t latency = reacted - edge;
        ++button_events; button_latency_sum += latency;
        if (latency > button_latency_max) button_latency_max = latency;
        response_pin = !response_pin; board_probe(1, response_pin);
        (void)line("EVT button_edge_us=%lu reaction_us=%lu latency_us=%lu accepted=%u",
            (unsigned long)edge, (unsigned long)reacted, (unsigned long)latency, accepted);
        (void)line("t_ms=%lu button=press accepted=%u", (unsigned long)now, accepted);
        collect_result();
        perf_record(PERF_BUTTON, t0, board_micros());
    }
    receive(now);
    now = board_millis();
    if (now - game_due >= 1) {
        t0 = board_micros();
        perf_release(PERF_GAME, t0, 1000, (now - game_due - 1) * 1000); game_due = now;
        game_tick(&game, now); collect_result();
        perf_record(PERF_GAME, t0, board_micros());
    }
    runtime_background();
    now = board_millis();
    if (now - status_due >= 200) {
        status_due += ((now - status_due) / 200) * 200;
        if (!quiet) { t0 = board_micros(); status(now); perf_record(PERF_STATUS, t0, board_micros()); }
    }
    if (bringup_ticks && now - bringup_at >= 1000) {
        bringup_at = now;
        (void)line("tick=%u t_ms=%lu led=%u", 5 - bringup_ticks,
                   (unsigned long)now, bringup_ticks % 2);
        board_led((bringup_ticks-- % 2) != 0);
        if (!bringup_ticks) board_led(false);
    } else if (!bringup_ticks) board_led(game.holding && game.state == GAME_ROUND);
    board_tx_service();
    perf_record(PERF_LOOP, loop_start, board_micros());
}
bool runtime_imu_pending(void) { return imu_pending; }
#ifdef BALANCE_JOURNAL_EVENTS
void runtime_journal_tick(void) {
    if (scanning) {
        /* Limit each dispatch to four slot reads. */
        for (unsigned slot = 0; slot < 4; ++slot) {
            if (!score_store_scan_step(&store, &recovered_history, &recovery_scan)) {
                finish_recovery();
                break;
            }
        }
        return;
    }
#else
static void journal_tick(void) {
#endif
    uint32_t now = board_millis();
    if (now - store_due >= 1 && store.queued && store.available) {
        store_due = now;
        uint32_t started = board_micros();
        uint32_t durable_before = store.durable;
        (void)score_store_step(&store, now);
        if (store.durable != durable_before) {
            (void)line("persist game=%lu committed=1", (unsigned long)store.last_number);
#ifdef BALANCE_JOURNAL_EVENTS
            JournalResult result = {.kind = JOURNAL_COMMITTED, .last_number = store.last_number};
            journal_post_result(&result);
#endif
        }
        if (!store.available) {
            (void)line("storage=fault new_start_blocked=1 queued=%u", store.queued);
#ifdef BALANCE_JOURNAL_EVENTS
            JournalResult result = {.kind = JOURNAL_FAILED};
            journal_post_result(&result);
#endif
        }
        board_probe(0, store.phase != SCORE_IDLE && store.phase != SCORE_FAILED);
        if (cut_phase && (unsigned)store.phase == cut_phase && now - store.operation_at >= 1) {
            board_flash_power(false); cut_phase = 0;
            (void)line("power=model_cut phase=%u t_us=%lu", store.phase, (unsigned long)board_micros());
        }
        perf_record(PERF_STORE, started, board_micros());
    }
}
void runtime_background(void) {
    uint32_t t0;
#ifndef BALANCE_JOURNAL_EVENTS
    journal_tick();
#endif
    if (exporting && board_tx_space() >= 480) {
        t0 = board_micros();
        if (export_position < snapshot.count)
            print_result("score", &snapshot.entries[export_position++]);
        else { (void)line("export=end count=%u", snapshot.count); exporting = false; }
        perf_record(PERF_EXPORT, t0, board_micros());
    }
    if (stats_sending && !imu_pending && board_tx_space() >= 700) {
        PerfStat *s = &stats_snapshot[stats_position];
        (void)line("STAT name=%s n=%lu min_us=%lu avg_us=%lu max_us=%lu jitter_min_us=%ld jitter_max_us=%ld missed=%lu late_max_us=%lu deadline_misses=%lu",
            perf_name((PerfId)stats_position), (unsigned long)s->count, (unsigned long)s->min,
            (unsigned long)(s->count ? s->sum / s->count : 0), (unsigned long)s->max,
            (long)s->jitter_min, (long)s->jitter_max, (unsigned long)s->missed,
            (unsigned long)s->late_max, (unsigned long)s->deadline_misses);
        if (++stats_position == PERF_COUNT) { stats_sending = false; (void)line("stats=end"); }
    }
    board_tx_service();
}
const Game *runtime_game(void) { return &game; }
