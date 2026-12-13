/**
 * @file ow_stats.c
 * @brief 1-Wire signal statistics implementation.
 * @see ow_stats.h for the public API.
 */

#include "ow_stats.h"
#include "ds18b20.h"
#include "onewire.h"

#if OW_STATS_ENABLE

#include <string.h>

#if defined(OW_FAMILY_F0)
#include "stm32f0xx.h"
#elif defined(OW_FAMILY_F3)
#include "stm32f3xx.h"
#elif defined(OW_FAMILY_F4)
#include "stm32f4xx.h"
#elif defined(OW_FAMILY_F7)
#include "stm32f7xx.h"
#elif defined(OW_FAMILY_G0)
#include "stm32g0xx.h"
#elif defined(OW_FAMILY_G4)
#include "stm32g4xx.h"
#elif defined(OW_FAMILY_L4)
#include "stm32l4xx.h"
#elif defined(OW_FAMILY_C5)
#include "stm32c5xx.h"
#elif defined(OW_FAMILY_H5)
#include "stm32h5xx.h"
#elif defined(OW_FAMILY_U5)
#include "stm32u5xx.h"
#elif defined(OW_FAMILY_H7)
#include "stm32h7xx.h"
#else
#include "stm32f1xx.h"
#endif

/* ---- private state ---- */

static ow_stats_t st;

/** Non-blocking dump state. */
static uint32_t dump_phase; /**< 0 = idle, 1+ = active */
static uint32_t dump_sensor; /**< current sensor index */

/* ---- histogram helpers ---- */

static uint8_t hist_bucket(uint8_t pulse) {
    if (pulse <= 2) return 0;
    if (pulse <= 4) return 1;
    if (pulse <= 6) return 2;
    if (pulse <= 9) return 3;
    if (pulse <= 12) return 4;
    if (pulse <= 14) return 5;
    if (pulse <= 19) return 6;
    if (pulse <= 24) return 7;
    if (pulse <= 29) return 8;
    if (pulse <= 39) return 9;
    if (pulse <= 49) return 10;
    if (pulse <= 59) return 11;
    return 12;
}

/* ---- sensor lookup ---- */

static uint8_t sensor_find_or_alloc(const uint8_t* rom) {
    if (!rom) return OW_STATS_MAX_SENSORS;
    for (uint8_t i = 0; i < st.sensor_count; i++) {
        if (memcmp(st.sensors[i].rom, rom, 8) == 0) return i;
    }
    if (st.sensor_count < OW_STATS_MAX_SENSORS) {
        uint8_t idx = st.sensor_count++;
        memcpy(st.sensors[idx].rom, rom, 8);
        st.sensors[idx].min_pulse = 0xFF;
        st.sensors[idx].max_pulse = 0;
        return idx;
    }
    return OW_STATS_MAX_SENSORS;
}

/* ---- public API ---- */

void ow_stats_init(void) {
    memset(&st, 0, sizeof(st));
    dump_phase = 0;
}

void ow_stats_capture_pulse(const volatile uint8_t* pulse, uint8_t n,
                            const uint8_t* rom) {
    uint8_t si = sensor_find_or_alloc(rom);
    for (uint8_t i = 0; i < n; i++) {
        uint8_t p = pulse[i];
        st.histogram[hist_bucket(p)]++;
        if (si < OW_STATS_MAX_SENSORS) {
            if (p < st.sensors[si].min_pulse) st.sensors[si].min_pulse = p;
            if (p > st.sensors[si].max_pulse) st.sensors[si].max_pulse = p;
        }
    }
    if (si < OW_STATS_MAX_SENSORS) {
        st.sensors[si].count++;
    }
}

void ow_stats_count_error(int16_t error, const uint8_t* rom) {
    uint8_t si = sensor_find_or_alloc(rom);
    if (si < OW_STATS_MAX_SENSORS) {
        switch (error) {
        case DS18B20_TEMP_ERROR_CRC_FAIL:
            st.sensors[si].crc_err++;
            break;
        case DS18B20_TEMP_ERROR_NO_SENSOR:
            st.sensors[si].no_presence++;
            break;
        default:
            st.sensors[si].generic_err++;
            break;
        }
    }
    st.total_errors++;
}

void ow_stats_capture_overrun(void) {
    st.capture_overruns++;
}

void ow_stats_dump_start(void) {
    dump_phase = 1;
    dump_sensor = 0;
}

uint8_t ow_stats_dump_poll(void) {
    if (dump_phase == 0) return 1;

    /* Each poll call enqueues one line into the non-blocking UART TX ring
     * buffer.  The main loop drains the buffer via uart_poll_tx(), so nothing
     * here blocks on the USART.  UART_TX_BUF_SIZE is chosen per app (default
     * 128 B, examples 256 B, the 6_statistics example 1024 B) so the longest single line fits
     * without overflowing; the dump itself streams across poll calls. */
    switch (dump_phase) {
    case 1:
        ow_stats_puts("--- stats [");
        ow_stats_print_int(st.total_cycles);
        ow_stats_puts(" c] ---\r\n");
        dump_phase = 2;
        dump_sensor = 0;
        break;

    case 2:
        if (dump_sensor < st.sensor_count) {
            const ow_stats_sensor_t* s = &st.sensors[dump_sensor];
            for (uint32_t j = 0; j < 8; j++) {
                ow_stats_print_hex(s->rom[j]);
                if (j != 7) ow_stats_tx_enqueue(' ');
            }
            ow_stats_tx_enqueue(':');
            ow_stats_print_int(s->min_pulse);
            ow_stats_tx_enqueue('-');
            ow_stats_print_int(s->max_pulse);
            ow_stats_tx_enqueue(' ');
            ow_stats_tx_enqueue('n');
            ow_stats_print_int(s->count);
            ow_stats_tx_enqueue(' ');
            ow_stats_tx_enqueue('e');
            ow_stats_print_int(s->crc_err + s->no_presence + s->generic_err);
            ow_stats_puts("\r\n");
            dump_sensor++;
        } else {
            dump_phase = 3;
        }
        break;

    case 3:
        ow_stats_puts("h:");
        for (uint32_t i = 0; i < OW_STATS_HIST_BUCKETS; i++) {
            if (st.histogram[i]) {
                ow_stats_print_int(i);
                ow_stats_tx_enqueue('=');
                ow_stats_print_int(st.histogram[i]);
                ow_stats_tx_enqueue(' ');
            }
        }
        ow_stats_puts("\r\n");
        dump_phase = 4;
        break;

    case 4:
        ow_stats_puts("t=");
        ow_stats_print_int(st.total_cycles);
        ow_stats_puts("c ");
        ow_stats_print_int(st.total_errors);
        ow_stats_puts("e ");
        ow_stats_print_int(st.capture_overruns);
        ow_stats_puts("o\r\n");
        dump_phase = 0;
        break;
    }

    return (dump_phase == 0) ? 1 : 0;
}

void ow_stats_reset(void) {
    uint32_t n = st.sensor_count;
    uint8_t roms[OW_STATS_MAX_SENSORS][8];
    for (uint32_t i = 0; i < n; i++) {
        memcpy(roms[i], st.sensors[i].rom, 8);
    }
    memset(&st, 0, sizeof(st));
    for (uint32_t i = 0; i < n; i++) {
        memcpy(st.sensors[i].rom, roms[i], 8);
        st.sensors[i].min_pulse = 0xFF;
    }
    st.sensor_count = n;
}

uint32_t ow_stats_tick(void) {
    return ++st.total_cycles;
}

/* ---- weak default output callbacks ---- */

__attribute__((weak)) void ow_stats_putchar(char c) { (void)c; }

__attribute__((weak)) void ow_stats_puts(const char* s) { (void)s; }

__attribute__((weak)) void ow_stats_print_int(int32_t v) { (void)v; }

__attribute__((weak)) void ow_stats_print_hex(uint8_t v) { (void)v; }

__attribute__((weak)) void ow_stats_tx_enqueue(char c) { (void)c; }

#endif /* OW_STATS_ENABLE */
