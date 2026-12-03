CC ?= cc
PLATFORM := $(shell uname -s)-$(shell uname -m)
BUILD ?= build/$(PLATFORM)
CFLAGS ?= -std=c11 -O0 -g -Wall -Wextra -Werror
CPPFLAGS += -I../firmware/Devices -I../firmware/App -I../firmware/Platform
APP = ../firmware/App/difficulty.c ../firmware/App/game.c ../firmware/App/pose.c ../firmware/App/history.c ../firmware/App/button.c ../firmware/App/score_store.c
DEVICE = ../firmware/Devices/mpu6050.c
RUNTIME = ../firmware/Platform/log_format.c  ../firmware/Platform/runtime.c ../firmware/Platform/perf.c
SUITES = test_game test_pose test_driver test_runtime test_store test_tx_stream test_difficulty test_board_pot test_bus_pacing test_timer_extend test_systick_micros test_journal_events test_board_uart
HEADERS = $(wildcard ../firmware/App/*.h ../firmware/Devices/*.h ../firmware/Platform/*.h fixtures/*.h)
.PHONY: test clean sanitize
test: $(SUITES:%=$(BUILD)/%)
	@set -e; for suite in $(SUITES); do ./$(BUILD)/$$suite; done
$(BUILD):
	mkdir -p "$@"
$(BUILD)/test_bus_pacing: test_bus_pacing.c $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -o "$@"
$(BUILD)/test_board_pot: test_board_pot.c ../firmware/Platform/board_pot.c $(HEADERS) | $(BUILD)
	$(CC) -Ifake_hal $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -o "$@"
$(BUILD)/test_board_uart: test_board_uart.c ../firmware/Platform/board_uart.c ../firmware/Platform/tx_stream.c fake_uart/main.h $(HEADERS) | $(BUILD)
	$(CC) -Ifake_uart $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -o "$@"
$(BUILD)/test_tx_stream: test_tx_stream.c ../firmware/Platform/tx_stream.c $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -o "$@"
$(BUILD)/test_driver: test_driver.c $(DEVICE) $(APP) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -lm -o "$@"
$(BUILD)/test_runtime: test_runtime.c $(APP) $(DEVICE) $(RUNTIME) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -lm -o "$@"
$(BUILD)/test_journal_events: test_runtime.c $(APP) $(DEVICE) $(RUNTIME) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DBALANCE_HOST_JOURNAL $(filter %.c,$^) -lm -o "$@"
$(BUILD)/test_store: test_store.c $(APP) $(DEVICE) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -lm -o "$@"
$(BUILD)/%: %.c $(APP) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(filter %.c,$^) -lm -o "$@"
sanitize:
	$(MAKE) test BUILD=build/$(PLATFORM)/sanitize CFLAGS='-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer'
clean:
	rm -rf build
