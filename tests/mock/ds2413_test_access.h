#ifndef DS2413_TEST_ACCESS_H
#define DS2413_TEST_ACCESS_H
#include <stdint.h>

/* Register the DS2413 driver's DMA buffers with hw_model so its
 * truncated-address resolution can find them. Call once after hw_reset_all(). */
void ds2413_test_register_buffers(void);

/* Command pulse value at bit slot i (ow_pulse_t widened to uint16_t). */
uint16_t ds2413_test_get_cmd_pulse(uint8_t i);

#endif /* DS2413_TEST_ACCESS_H */
