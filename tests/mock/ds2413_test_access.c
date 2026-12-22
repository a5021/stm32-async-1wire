/* Single translation unit that compiles the DS2413 driver together with the
 * shared 1-Wire layer and test accessors. Build ONLY this TU for the driver;
 * do not compile src/ds2413.c or src/onewire.c separately, or their static
 * state would not be shared with the accessors. */
#define HOST_BUILD 1
#include "ds2413_test_access.h"
#include "../src/ds2413.c"
#include "../src/onewire.c"
#include "hw_model.h"

void ds2413_test_register_buffers(void) {
    /* ctx.u.cap aliases ctx.u.cmd and ctx.u.pulse (one union): the reset and
     * reply captures both start at &ctx.u.cap, and the write feed DMA sources
     * from &ctx.u.cmd[1] (slot 0 is applied to CCR3 by software). */
    hw_register_buf((const void*)&ctx.u.cap);
    hw_register_buf((const void*)&ctx.u.cmd[1]);
}

uint16_t ds2413_test_get_cmd_pulse(uint8_t i) {
    return (uint16_t)((const ow_pulse_t*)ctx.u.cmd)[i];
}
