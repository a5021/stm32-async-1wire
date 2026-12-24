/* ============================================================
 *  test_main.c - Host test runner
 *
 *  Build:  make test            (host toolchain, runs on the PC)
 *  Driver: tests/mock/ds18b20_test_access.c (compiles src/ds18b20.c)
 *  HW:     tests/mock/hw_model.c (TIM1/DMA behavioural model)
 * ============================================================ */

#include "ds18b20_test_access.h"
#include "ds18b20_test_spy.h"
#include "hw_model.h"
#include "ow_slave_model.h"
#include "ow_stats.h"
#include "unity.h"

int unity_failures = 0;

void setUp(void) {
    hw_reset_all();
    ds18b20_test_register_buffers();
    ds18b20_test_reset_ctx();
    ds18b20_test_reset_search();
    ds18b20_test_reset_resolution();
    ds18b20_test_reset_txn();
    test_spy_reset();
    ow_stats_init();
    ow_slave_reset();
}

void tearDown(void) {
    /* nothing to clean up */
}

extern void run_test_scratchpad(void);
extern void run_test_state_machine(void);
extern void run_test_bus_release(void);
extern void run_test_search(void);
extern void run_test_alarm_search(void);
extern void run_test_crc8(void);
extern void run_test_pulse_encoding(void);
extern void run_test_presence(void);
extern void run_test_rom_addressing(void);
extern void run_test_timing(void);
extern void run_test_temperature(void);
extern void run_test_resolution(void);
extern void run_test_broadcast(void);
extern void run_test_read_rom(void);
extern void run_test_alarm_thresholds(void);
extern void run_test_eeprom(void);
extern void run_test_parasite(void);
extern void run_test_dmamux(void);
extern void run_test_dma(void);
extern void run_test_dma_contract(void);
extern void run_test_port_init_contract(void);
extern void run_test_ow_stats(void);
extern void run_test_rcr_limits(void);
extern void run_test_clock_check(void);
extern void run_test_tim_model(void);
extern void run_test_protocol_host(void);
extern void run_test_harness_api(void);
extern void run_test_app_uart(void);
#ifdef OW_TEST_PARAM_GUARD
extern void run_test_param_guard(void);
#endif
#if OW_LOW_POWER
extern void run_test_lowpower(void);
#endif

int main(void) {
    run_test_scratchpad();
    run_test_state_machine();
    run_test_bus_release();
    run_test_search();
    run_test_alarm_search();
    run_test_crc8();
    run_test_pulse_encoding();
    run_test_presence();
    run_test_rom_addressing();
    run_test_timing();
    run_test_temperature();
    run_test_resolution();
    run_test_broadcast();
    run_test_read_rom();
    run_test_alarm_thresholds();
    run_test_eeprom();
    run_test_parasite();
    run_test_dmamux();
    run_test_dma();
    run_test_dma_contract();
    run_test_port_init_contract();
    run_test_ow_stats();
    run_test_rcr_limits();
    run_test_clock_check();
    run_test_tim_model();
    run_test_protocol_host();
    run_test_harness_api();
    run_test_app_uart();
#ifdef OW_TEST_PARAM_GUARD
    run_test_param_guard();
#endif
#if OW_LOW_POWER
    run_test_lowpower();
#endif
    printf("%s: %d failure(s)\n", unity_failures ? "FAIL" : "PASS", unity_failures);
    return unity_failures ? 1 : 0;
}
