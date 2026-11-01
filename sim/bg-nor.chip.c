/* Deliberately bounded W25Q32 command subset for BalanceGame tests.
 * Model timing/partial programming is an assumption, not silicon validation.
 * No retention across stopping/restarting the complete simulator. */
#include "chip-api.h"
#define CAPACITY (4u * 1024u * 1024u)
static uint8_t cells[CAPACITY], page[256], byte;
static pin_t cs, power, busy_pin;
static spi_dev_t spi;
static chip_timer_t work;
static uint32_t address, offset, received, progress, operation_address, operation_length;
static uint8_t opcode, status, operation;
static bool powered;

static void tick(void *unused) {
    (void)unused;
    /* A timer callback already queued at completion or power cut must not
     * erase cells or clear a subsequent WREN while no operation is active. */
    if (!powered || !operation) return;
    if (operation == 2) {
        /* 30 chunks over 3 ms, including deterministic torn prefixes on cut. */
        unsigned limit = (++progress * operation_length + 29u) / 30u;
        if (limit > operation_length) limit = operation_length;
        for (unsigned i = 0; i < limit; ++i)
            cells[(operation_address & ~255u) | ((operation_address + i) & 255u)] &= page[i];
        if (progress < 30) return;
    } else {
        /* 45 ms erase in 45 chunks. Physical partial erase is unspecified. */
        unsigned begin = progress * 4096u / 45u;
        unsigned end = ++progress * 4096u / 45u;
        for (unsigned i = begin; i < end; ++i) cells[operation_address + i] = 0xff;
        if (progress < 45) return;
    }
    status = 0; operation = 0; pin_write(busy_pin, LOW); timer_stop(work);
}
static void done(void *unused, uint8_t *buffer, uint32_t count) {
    (void)unused;
    if (!count || !powered || pin_read(cs)) return;
    uint8_t input = buffer[0], output = 0xff;
    if (!received++) {
        opcode = input; address = offset = 0;
    } else if ((opcode == 3 || opcode == 2 || opcode == 0x20) && received <= 4) {
        address = ((address << 8) | input) & (CAPACITY - 1);
    } else if (opcode == 2 && !(status & 1u)) {
        if (offset < 256) page[offset++] = input;
    } else if (opcode == 3 && !(status & 1u)) ++address;
    if (opcode == 5) output = status;
    if (opcode == 0x9f) {
        static const uint8_t id[] = {0xef,0x40,0x16};
        output = received <= 3 ? id[received - 1] : 0xff;
    }
    if (opcode == 3 && received >= 4 && !(status & 1u)) output = cells[address & (CAPACITY - 1)];
    byte = output; spi_start(spi, &byte, 1);
}
static void select_change(void *unused, pin_t pin, uint32_t value) {
    (void)unused; (void)pin;
    if (!value && powered) { received = 0; opcode = 0; byte = 0xff; spi_start(spi, &byte, 1); }
    else {
        spi_stop(spi);
        if (!powered || (status & 1u)) return;
        if (opcode == 6) status |= 2;
        if ((status & 2u) && ((opcode == 2 && offset && received >= 5) || (opcode == 0x20 && received == 4))) {
            operation = opcode; operation_address = opcode == 0x20 ? address & ~4095u : address;
            operation_length = offset; progress = 0; status = 1; pin_write(busy_pin, HIGH);
            timer_start(work, opcode == 2 ? 100 : 1000, true);
        }
    }
}
static void power_change(void *unused, pin_t pin, uint32_t value) {
    (void)unused; (void)pin;
    powered = value != 0;
    if (!powered) { timer_stop(work); spi_stop(spi); status = operation = 0; pin_write(busy_pin, LOW); }
}
void chip_init(void) {
    for (unsigned i = 0; i < CAPACITY; ++i) cells[i] = 0xff;
    cs = pin_init("CS", INPUT_PULLUP); power = pin_init("PWR", INPUT_PULLDOWN);
    busy_pin = pin_init("BUSY", OUTPUT_LOW);
    spi_config_t config = {.sck = pin_init("SCK", INPUT), .mosi = pin_init("MOSI", INPUT),
        .miso = pin_init("MISO", INPUT), .mode = 0, .done = done};
    spi = spi_init(&config);
    timer_config_t timer = {.callback = tick}; work = timer_init(&timer);
    pin_watch_config_t selected = {.edge = BOTH, .pin_change = select_change}; pin_watch(cs, &selected);
    pin_watch_config_t supply = {.edge = BOTH, .pin_change = power_change}; pin_watch(power, &supply);
    powered = pin_read(power) != 0;
}
