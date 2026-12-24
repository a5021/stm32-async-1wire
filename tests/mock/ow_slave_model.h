#ifndef OW_SLAVE_MODEL_H
#define OW_SLAVE_MODEL_H

/* Host-test virtual 1-Wire slave.
 *
 * The hardware model only simulates TIM1/DMA registers. This module sits on
 * top of it: it decodes the master's write slots into protocol bytes, keeps
 * per-device ROM/scratchpad state, and answers read slots as a DS18B20 would.
 * It also validates the slot stream (one/zero pulse encoding, trailing bus
 * release, search direction bits) so protocol regressions show up as test
 * failures instead of being hidden by hand-written capture tables.
 *
 * Test-only: lives in tests/mock and never reaches firmware builds.
 */

#include <stdint.h>

#define OW_SLAVE_MAX_DEVICES 4u
#define OW_SLAVE_ROM_BYTES 8u
#define OW_SLAVE_SCRATCHPAD_BYTES 9u

/* Clear devices, counters, transaction log and search state. */
void ow_slave_reset(void);

/* Add a DS18B20 with a complete 8-byte ROM (including its CRC-8).
 * Returns the device index (0..OW_SLAVE_MAX_DEVICES-1), or 0xFF when full. */
uint8_t ow_slave_add_device(const uint8_t rom[OW_SLAVE_ROM_BYTES]);

/* Device configuration used by the protocol scenarios. */
void ow_slave_set_alarm(uint8_t index, uint8_t alarm);
void ow_slave_set_external_power(uint8_t index, uint8_t external);
void ow_slave_set_scratchpad(uint8_t index, const uint8_t scratch[OW_SLAVE_SCRATCHPAD_BYTES]);
void ow_slave_get_scratchpad(uint8_t index, uint8_t scratch[OW_SLAVE_SCRATCHPAD_BYTES]);

/* Install ow_slave_capture() as the hw_model capture source. */
void ow_slave_install(void);

/* hw_model capture hook: returns the pulse duration for one capture slot. */
uint16_t ow_slave_capture(uint32_t idx);

/* Feed the just-completed hardware operation to the slave protocol engine.
 * Call after hw_run_until_uif() returns, before polling the driver again. */
void ow_slave_observe_op(void);

/* Protocol diagnostics. */
uint32_t ow_slave_protocol_errors(void);
uint32_t ow_slave_reset_ops(void);
uint32_t ow_slave_tx_count(void);
uint8_t ow_slave_tx_byte(uint32_t index);

#endif /* OW_SLAVE_MODEL_H */
