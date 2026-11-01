/* Minimal declarations from the documented Wokwi Chips API v1 ABI.
 * https://docs.wokwi.com/chips-api/ . No simulator implementation is embedded. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
void *memcpy(void *destination, const void *source, size_t length) {
    uint8_t *d = destination; const uint8_t *s = source;
    for (size_t i = 0; i < length; ++i) d[i] = s[i];
    return destination;
}
typedef int32_t pin_t;
typedef uint32_t spi_dev_t;
typedef uint32_t chip_timer_t;
enum {LOW=0,HIGH=1,INPUT=0,OUTPUT=1,INPUT_PULLUP=2,INPUT_PULLDOWN=3,OUTPUT_LOW=16,OUTPUT_HIGH=17,BOTH=3};
#define IMPORT(name) __attribute__((import_name(name)))
__attribute__((export_name("__wokwi_api_version_1"))) int api_version(void){return 1;}
extern __attribute__((export_name("chipInit"))) void chip_init(void);
typedef struct {void *user_data; uint32_t edge; void (*pin_change)(void *,pin_t,uint32_t);} pin_watch_config_t;
typedef struct {void *user_data;pin_t sck,mosi,miso;uint32_t mode;void (*done)(void *,uint8_t *,uint32_t);uint32_t reserved[8];} spi_config_t;
typedef struct {void *user_data;void (*callback)(void *);uint32_t reserved[8];} timer_config_t;
extern IMPORT("pinInit") pin_t pin_init(const char *,uint32_t);
extern IMPORT("pinRead") uint32_t pin_read(pin_t);
extern IMPORT("pinWrite") void pin_write(pin_t,uint32_t);
extern IMPORT("pinMode") void pin_mode(pin_t,uint32_t);
extern IMPORT("pinWatch") bool pin_watch(pin_t,const pin_watch_config_t *);
extern IMPORT("spiInit") spi_dev_t spi_init(const spi_config_t *);
extern IMPORT("spiStart") void spi_start(spi_dev_t,uint8_t *,uint32_t);
extern IMPORT("spiStop") void spi_stop(spi_dev_t);
extern IMPORT("timerInit") chip_timer_t timer_init(const timer_config_t *);
extern IMPORT("timerStart") void timer_start(chip_timer_t,uint32_t,bool);
extern IMPORT("timerStop") void timer_stop(chip_timer_t);
