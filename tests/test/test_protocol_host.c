/* ============================================================
 *  test_protocol_host.c - Protocol-level host tests
 *
 *  Runs the real DS18B20 driver against a stateful virtual 1-Wire
 *  slave (tests/mock/ow_slave_model.c) instead of hand-written
 *  capture tables. The model decodes the master's write slots,
 *  answers reads, and flags malformed slot streams, so these tests
 *  exercise the protocol end to end: ROM commands, Search ROM,
 *  Alarm Search, Match ROM, scratchpad read/write, Copy/Recall,
 *  Convert T and the absence case.
 * ============================================================ */

#include "ds18b20.h"
#include "ds18b20_test_access.h"
#include "ds18b20_test_spy.h"
#include "hw_model.h"
#include "mock_target.h"
#include "onewire.h"
#include "ow_slave_model.h"
#include "unity.h"

#include <string.h>

static uint8_t g_found_roms[4][OW_SLAVE_ROM_BYTES];
static uint8_t g_found_count;

static uint8_t found_sink(const uint8_t* rom) {
    if (g_found_count < 4u) {
        memcpy(g_found_roms[g_found_count], rom, OW_SLAVE_ROM_BYTES);
    }
    g_found_count++;
    return 0;
}

static void make_rom(uint8_t rom[OW_SLAVE_ROM_BYTES], uint8_t serial) {
    rom[0] = 0x28;
    rom[1] = serial;
    rom[2] = 0x11;
    rom[3] = 0x22;
    rom[4] = 0x33;
    rom[5] = 0x44;
    rom[6] = 0x55;
    rom[7] = ds18b20_crc8(rom, 7);
}

static void make_scratchpad(uint8_t sd[OW_SLAVE_SCRATCHPAD_BYTES], uint8_t lsb, uint8_t msb, uint8_t th,
                            uint8_t tl, uint8_t cfg) {
    sd[0] = lsb;
    sd[1] = msb;
    sd[2] = th;
    sd[3] = tl;
    sd[4] = cfg;
    sd[5] = 0xFF;
    sd[6] = 0x08;
    sd[7] = 0x10;
    sd[8] = ds18b20_crc8(sd, 8);
}

static uint8_t rom_equals(const uint8_t* a, const uint8_t* b) {
    return (uint8_t)(memcmp(a, b, OW_SLAVE_ROM_BYTES) == 0);
}

static void found_reset(void) {
    g_found_count = 0;
    memset(g_found_roms, 0, sizeof(g_found_roms));
}

static void protocol_bus_begin(void) {
    ow_slave_reset();
    ow_slave_install();
}

static void drive_poll(uint8_t (*poll)(void)) {
    uint16_t guard = 0;
    for (;;) {
        if (poll()) {
            break;
        }
        if (mock_tim1.CR1 & TIM_CR1_CEN) {
            TEST_ASSERT_TRUE(hw_run_until_uif(256));
            ow_slave_observe_op();
        }
        if (++guard > 4000u) {
            break;
        }
    }
    TEST_ASSERT_TRUE(guard <= 4000u);
}

static void assert_tx_byte(uint32_t index, uint8_t expected) {
    TEST_ASSERT_TRUE(index < ow_slave_tx_count());
    TEST_ASSERT_EQUAL_HEX8(expected, ow_slave_tx_byte(index));
}

/*-------------------------------------------------------------
 *  1. Bare Read ROM command (0x33)
 * -----------------------------------------------------------*/
void test_protocol_read_rom_bare_command(void) {
    protocol_bus_begin();
    uint8_t rom[OW_SLAVE_ROM_BYTES];
    uint8_t got[OW_SLAVE_ROM_BYTES] = {0};
    make_rom(rom, 0x01);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom));

    ds18b20_read_rom(got);
    drive_poll(ds18b20_read_rom_poll);

    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_last_command_ok());
    TEST_ASSERT_EQUAL_HEX8(rom[7], ds18b20_crc8(got, 7));
    TEST_ASSERT_TRUE(rom_equals(rom, got));
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(1, ow_slave_tx_count());
    assert_tx_byte(0, 0x33);
    TEST_ASSERT_EQUAL_UINT32(1, ow_slave_reset_ops());
}

/*-------------------------------------------------------------
 *  2. Search ROM finds both devices and emits 0xF0 per pass
 * -----------------------------------------------------------*/
void test_protocol_search_rom_two_devices(void) {
    protocol_bus_begin();
    uint8_t rom_a[OW_SLAVE_ROM_BYTES];
    uint8_t rom_b[OW_SLAVE_ROM_BYTES];
    make_rom(rom_a, 0x11);
    make_rom(rom_b, 0x22);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom_a));
    TEST_ASSERT_EQUAL_UINT8(1, ow_slave_add_device(rom_b));
    found_reset();

    ds18b20_search_start(found_sink, 4);
    drive_poll(ds18b20_search_poll);

    TEST_ASSERT_EQUAL_UINT8(2, ds18b20_search_count());
    TEST_ASSERT_EQUAL_UINT8(2, g_found_count);
    uint8_t seen_a = 0;
    uint8_t seen_b = 0;
    for (uint8_t i = 0; i < 2u; i++) {
        if (rom_equals(g_found_roms[i], rom_a)) {
            seen_a = 1;
        }
        if (rom_equals(g_found_roms[i], rom_b)) {
            seen_b = 1;
        }
        TEST_ASSERT_EQUAL_HEX8(0, ds18b20_crc8(g_found_roms[i], 8));
    }
    TEST_ASSERT_TRUE(seen_a);
    TEST_ASSERT_TRUE(seen_b);
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(2, ow_slave_tx_count());
    assert_tx_byte(0, 0xF0);
    assert_tx_byte(1, 0xF0);
    TEST_ASSERT_TRUE(ow_slave_reset_ops() >= 2u);
}

/*-------------------------------------------------------------
 *  3. Alarm Search skips a non-alarmed device
 * -----------------------------------------------------------*/
void test_protocol_alarm_search_only_alarmed(void) {
    protocol_bus_begin();
    uint8_t rom_a[OW_SLAVE_ROM_BYTES];
    uint8_t rom_b[OW_SLAVE_ROM_BYTES];
    make_rom(rom_a, 0x31);
    make_rom(rom_b, 0x32);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom_a));
    TEST_ASSERT_EQUAL_UINT8(1, ow_slave_add_device(rom_b));
    ow_slave_set_alarm(0, 1);
    ow_slave_set_alarm(1, 0);
    found_reset();

    ds18b20_alarm_search_start(found_sink, 4);
    drive_poll(ds18b20_alarm_search_poll);

    TEST_ASSERT_EQUAL_UINT8(1, g_found_count);
    TEST_ASSERT_TRUE(rom_equals(g_found_roms[0], rom_a));
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(1, ow_slave_tx_count());
    assert_tx_byte(0, 0xEC);
}

/*-------------------------------------------------------------
 *  4. Match ROM addresses only the selected scratchpad
 * -----------------------------------------------------------*/
void test_protocol_match_rom_read_scratchpad(void) {
    protocol_bus_begin();
    uint8_t rom_a[OW_SLAVE_ROM_BYTES];
    uint8_t rom_b[OW_SLAVE_ROM_BYTES];
    uint8_t scratch_a[OW_SLAVE_SCRATCHPAD_BYTES];
    uint8_t scratch_b[OW_SLAVE_SCRATCHPAD_BYTES];
    uint8_t got[OW_SLAVE_SCRATCHPAD_BYTES];
    make_rom(rom_a, 0x41);
    make_rom(rom_b, 0x42);
    make_scratchpad(scratch_a, 0x50, 0x05, 0x4B, 0x46, 0x7F);
    make_scratchpad(scratch_b, 0x64, 0x01, 0x4B, 0x46, 0x7F);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom_a));
    TEST_ASSERT_EQUAL_UINT8(1, ow_slave_add_device(rom_b));
    ow_slave_set_scratchpad(0, scratch_a);
    ow_slave_set_scratchpad(1, scratch_b);

    ds18b20_select(rom_b);
    ds18b20_read_scratchpad(got);
    drive_poll(ds18b20_read_scratchpad_poll);

    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_last_command_ok());
    TEST_ASSERT_TRUE(memcmp(got, scratch_b, OW_SLAVE_SCRATCHPAD_BYTES) == 0);
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(10, ow_slave_tx_count());
    assert_tx_byte(0, 0x55);
    for (uint32_t i = 0; i < OW_SLAVE_ROM_BYTES; i++) {
        assert_tx_byte(1u + i, rom_b[i]);
    }
    assert_tx_byte(9, 0xBE);
}

/*-------------------------------------------------------------
 *  5. Write Scratchpad reaches the slave and recomputes its CRC
 * -----------------------------------------------------------*/
void test_protocol_write_scratchpad_updates_slave(void) {
    protocol_bus_begin();
    uint8_t rom[OW_SLAVE_ROM_BYTES];
    uint8_t sd[OW_SLAVE_SCRATCHPAD_BYTES];
    uint8_t got[OW_SLAVE_SCRATCHPAD_BYTES];
    make_rom(rom, 0x51);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom));

    ds18b20_set_alarm_thresholds(0x55, 0x33);
    drive_poll(ds18b20_set_alarm_thresholds_poll);

    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_last_command_ok());
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(5, ow_slave_tx_count());
    assert_tx_byte(0, 0xCC);
    assert_tx_byte(1, 0x4E);
    assert_tx_byte(2, 0x55);
    assert_tx_byte(3, 0x33);
    assert_tx_byte(4, 0x7F);
    ow_slave_get_scratchpad(0, sd);
    TEST_ASSERT_EQUAL_HEX8(0x55, sd[2]);
    TEST_ASSERT_EQUAL_HEX8(0x33, sd[3]);
    TEST_ASSERT_EQUAL_HEX8(0x7F, sd[4]);
    TEST_ASSERT_EQUAL_HEX8(ds18b20_crc8(sd, 8), sd[8]);

    ds18b20_read_scratchpad(got);
    drive_poll(ds18b20_read_scratchpad_poll);
    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_last_command_ok());
    TEST_ASSERT_TRUE(memcmp(got, sd, OW_SLAVE_SCRATCHPAD_BYTES) == 0);
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(7, ow_slave_tx_count());
    assert_tx_byte(5, 0xCC);
    assert_tx_byte(6, 0xBE);
}

/*-------------------------------------------------------------
 *  6. Copy Scratchpad / Recall EEPROM round-trip
 * -----------------------------------------------------------*/
void test_protocol_copy_recall_eeprom(void) {
    protocol_bus_begin();
    uint8_t rom[OW_SLAVE_ROM_BYTES];
    uint8_t sd[OW_SLAVE_SCRATCHPAD_BYTES];
    make_rom(rom, 0x61);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom));

    ds18b20_set_alarm_thresholds(0x55, 0x33);
    drive_poll(ds18b20_set_alarm_thresholds_poll);
    ds18b20_copy_scratchpad();
    drive_poll(ds18b20_copy_scratchpad_poll);
    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_last_command_ok());

    ds18b20_set_alarm_thresholds(0x11, 0x22);
    drive_poll(ds18b20_set_alarm_thresholds_poll);
    ow_slave_get_scratchpad(0, sd);
    TEST_ASSERT_EQUAL_HEX8(0x11, sd[2]);
    TEST_ASSERT_EQUAL_HEX8(0x22, sd[3]);

    ds18b20_recall_eeprom();
    drive_poll(ds18b20_recall_eeprom_poll);
    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_last_command_ok());
    ow_slave_get_scratchpad(0, sd);
    TEST_ASSERT_EQUAL_HEX8(0x55, sd[2]);
    TEST_ASSERT_EQUAL_HEX8(0x33, sd[3]);
    TEST_ASSERT_EQUAL_HEX8(0x7F, sd[4]);
    TEST_ASSERT_EQUAL_HEX8(ds18b20_crc8(sd, 8), sd[8]);
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());

    TEST_ASSERT_EQUAL_UINT32(14, ow_slave_tx_count());
    assert_tx_byte(5, 0xCC);
    assert_tx_byte(6, 0x48);
    assert_tx_byte(12, 0xCC);
    assert_tx_byte(13, 0xB8);
}

/*-------------------------------------------------------------
 *  7. Full measurement cycle: Convert T then Read Scratchpad
 * -----------------------------------------------------------*/
void test_protocol_measurement_cycle(void) {
    protocol_bus_begin();
    uint8_t rom[OW_SLAVE_ROM_BYTES];
    uint8_t sd[OW_SLAVE_SCRATCHPAD_BYTES];
    make_rom(rom, 0x71);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom));
    make_scratchpad(sd, 0x64, 0x01, 0x4B, 0x46, 0x7F); /* 22.25 C */
    ow_slave_set_scratchpad(0, sd);

    ds18b20_start_measure();
    hw_tim_update_event(); /* model the EGR=UG kick explicitly */
    uint16_t guard = 0;
    for (;;) {
        ds18b20_poll();
        if (test_spy_complete_called) {
            break;
        }
        if (mock_tim1.CR1 & TIM_CR1_CEN) {
            TEST_ASSERT_TRUE(hw_run_until_uif(256));
            ow_slave_observe_op();
        }
        if (++guard > 2000u) {
            break;
        }
    }

    TEST_ASSERT_TRUE(guard <= 2000u);
    TEST_ASSERT_TRUE(test_spy_complete_called);
    TEST_ASSERT_EQUAL_INT16(223, test_spy_complete_value);
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(4, ow_slave_tx_count());
    assert_tx_byte(0, 0xCC);
    assert_tx_byte(1, 0x44);
    assert_tx_byte(2, 0xCC);
    assert_tx_byte(3, 0xBE);
    TEST_ASSERT_EQUAL_UINT32(2, ow_slave_reset_ops());
}

/*-------------------------------------------------------------
 *  8. No device: abort before any command is transmitted
 * -----------------------------------------------------------*/
void test_protocol_no_presence_aborts(void) {
    protocol_bus_begin();
    uint8_t got[OW_SLAVE_ROM_BYTES];
    memset(got, 0xAA, sizeof(got));

    ds18b20_read_rom(got);
    drive_poll(ds18b20_read_rom_poll);

    TEST_ASSERT_EQUAL_UINT8(0, ds18b20_last_command_ok());
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_tx_count());
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(1, ow_slave_reset_ops());
    for (uint8_t i = 0; i < OW_SLAVE_ROM_BYTES; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xAA, got[i]);
    }
}

/*-------------------------------------------------------------
 *  9. Corrupted scratchpad CRC is passed through, not trusted
 * -----------------------------------------------------------*/
void test_protocol_bad_scratchpad_crc_not_trusted(void) {
    protocol_bus_begin();
    uint8_t rom[OW_SLAVE_ROM_BYTES];
    uint8_t sd[OW_SLAVE_SCRATCHPAD_BYTES];
    uint8_t got[OW_SLAVE_SCRATCHPAD_BYTES];
    make_rom(rom, 0x81);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom));
    make_scratchpad(sd, 0x64, 0x01, 0x4B, 0x46, 0x3F); /* claims 10 bit */
    sd[8] ^= 0xFFu;
    ow_slave_set_scratchpad(0, sd);
    ds18b20_test_set_resolution(12);

    ds18b20_read_scratchpad(got);
    drive_poll(ds18b20_read_scratchpad_poll);

    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_last_command_ok());
    TEST_ASSERT_TRUE(memcmp(got, sd, OW_SLAVE_SCRATCHPAD_BYTES) == 0);
    TEST_ASSERT_EQUAL_UINT8(12, ds18b20_get_resolution());
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
}

/*-------------------------------------------------------------
 * 10. Read Power Supply answers the wiring bit
 * -----------------------------------------------------------*/
void test_protocol_detect_parasite(void) {
    protocol_bus_begin();
    uint8_t rom[OW_SLAVE_ROM_BYTES];
    make_rom(rom, 0x91);
    TEST_ASSERT_EQUAL_UINT8(0, ow_slave_add_device(rom));
    ow_slave_set_external_power(0, 0);

    ds18b20_detect_parasite();
    drive_poll(ds18b20_detect_parasite_poll);

    TEST_ASSERT_EQUAL_UINT8(1, ds18b20_parasite_mode());
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_protocol_errors());
    TEST_ASSERT_EQUAL_UINT32(2, ow_slave_tx_count());
    assert_tx_byte(0, 0xCC);
    assert_tx_byte(1, 0xB4);
}

/*-------------------------------------------------------------
 * 11. Checker rejects a malformed slot encoding
 * -----------------------------------------------------------*/
void test_protocol_checker_rejects_bad_slot(void) {
    protocol_bus_begin();
    ow_pulse_t cmd[9];
    for (uint8_t i = 0; i < 8u; i++) {
        cmd[i] = (i & 1u) ? (ow_pulse_t)ONEWIRE_ONE_PULSE : (ow_pulse_t)ONEWIRE_ZERO_PULSE;
    }
    cmd[3] = (ow_pulse_t)(ONEWIRE_ONE_PULSE + 1u); /* neither ONE nor ZERO */
    cmd[8] = ONEWIRE_RELEASE_PULSE;
    hw_register_buf(&cmd[1]);

    test_bus_send_command_n(cmd, 8);
    TEST_ASSERT_TRUE(hw_run_until_uif(256));
    ow_slave_observe_op();

    TEST_ASSERT_TRUE(ow_slave_protocol_errors() > 0u);
    TEST_ASSERT_EQUAL_UINT32(0, ow_slave_tx_count());
}

void run_test_protocol_host(void) {
    TEST_RUN(test_protocol_read_rom_bare_command);
    TEST_RUN(test_protocol_search_rom_two_devices);
    TEST_RUN(test_protocol_alarm_search_only_alarmed);
    TEST_RUN(test_protocol_match_rom_read_scratchpad);
    TEST_RUN(test_protocol_write_scratchpad_updates_slave);
    TEST_RUN(test_protocol_copy_recall_eeprom);
    TEST_RUN(test_protocol_measurement_cycle);
    TEST_RUN(test_protocol_no_presence_aborts);
    TEST_RUN(test_protocol_bad_scratchpad_crc_not_trusted);
    TEST_RUN(test_protocol_detect_parasite);
    TEST_RUN(test_protocol_checker_rejects_bad_slot);
}
