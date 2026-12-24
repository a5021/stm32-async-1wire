/* Host-test virtual 1-Wire slave: see ow_slave_model.h. */

#include "ow_slave_model.h"

#include "hw_model.h"
#include "mock_target.h"
#include "onewire.h"

#include <string.h>

#define OW_SLAVE_MAX_TX_BYTES 256u
#define OW_SLAVE_PENDING_MAX 16u

#define OW_SLAVE_RESET_CAPTURE 510u
#define OW_SLAVE_PRESENCE_CAPTURE 700u
#define OW_SLAVE_ABSENT_CAPTURE 100u

typedef struct {
    uint8_t rom[OW_SLAVE_ROM_BYTES];
    uint8_t scratch[OW_SLAVE_SCRATCHPAD_BYTES];
    uint8_t eeprom[3]; /* TH, TL, CFG copied by Copy Scratchpad */
    uint8_t alarm;
    uint8_t external; /* 1 = VDD powered, 0 = parasite powered */
} ow_slave_dev_t;

static ow_slave_dev_t devices[OW_SLAVE_MAX_DEVICES];
static uint8_t device_count;

static uint8_t pending_response[OW_SLAVE_PENDING_MAX];
static uint8_t pending_len;

static uint8_t search_active;
static uint8_t search_bit; /* next ROM bit position, 0..64 */
static uint8_t search_eligible; /* device bitmask still in the search */
static uint8_t search_id_bit;
static uint8_t search_cmp_bit;

static uint8_t tx_bytes[OW_SLAVE_MAX_TX_BYTES];
static uint32_t tx_count;
static uint32_t protocol_errors;
static uint32_t reset_ops;

static uint8_t all_devices_mask(void) {
    return (uint8_t)((1u << device_count) - 1u);
}

static uint8_t alarm_devices_mask(void) {
    uint8_t mask = 0;
    for (uint8_t i = 0; i < device_count; i++) {
        if (devices[i].alarm != 0u) {
            mask |= (uint8_t)(1u << i);
        }
    }
    return mask;
}

static void update_scratchpad_crc(ow_slave_dev_t* dev) {
    dev->scratch[OW_SLAVE_SCRATCHPAD_BYTES - 1u] = onewire_crc8(dev->scratch, 8u);
}

static void reset_device(ow_slave_dev_t* dev, const uint8_t rom[OW_SLAVE_ROM_BYTES]) {
    static const uint8_t power_on_scratchpad[OW_SLAVE_SCRATCHPAD_BYTES] = {0x50, 0x05, 0x4B, 0x46, 0x7F,
                                                                           0xFF, 0x08, 0x10, 0x00};
    memcpy(dev->rom, rom, OW_SLAVE_ROM_BYTES);
    memcpy(dev->scratch, power_on_scratchpad, OW_SLAVE_SCRATCHPAD_BYTES);
    update_scratchpad_crc(dev);
    dev->eeprom[0] = dev->scratch[2];
    dev->eeprom[1] = dev->scratch[3];
    dev->eeprom[2] = dev->scratch[4];
    dev->alarm = 0;
    dev->external = 1;
}

void ow_slave_reset(void) {
    memset(devices, 0, sizeof(devices));
    device_count = 0;
    memset(pending_response, 0, sizeof(pending_response));
    pending_len = 0;
    search_active = 0;
    search_bit = 0;
    search_eligible = 0;
    search_id_bit = 1;
    search_cmp_bit = 1;
    memset(tx_bytes, 0, sizeof(tx_bytes));
    tx_count = 0;
    protocol_errors = 0;
    reset_ops = 0;
}

uint8_t ow_slave_add_device(const uint8_t rom[OW_SLAVE_ROM_BYTES]) {
    if (device_count >= OW_SLAVE_MAX_DEVICES) {
        return 0xFFu;
    }
    uint8_t index = device_count++;
    reset_device(&devices[index], rom);
    return index;
}

void ow_slave_set_alarm(uint8_t index, uint8_t alarm) {
    if (index < device_count) {
        devices[index].alarm = alarm ? 1u : 0u;
    }
}

void ow_slave_set_external_power(uint8_t index, uint8_t external) {
    if (index < device_count) {
        devices[index].external = external ? 1u : 0u;
    }
}

void ow_slave_set_scratchpad(uint8_t index, const uint8_t scratch[OW_SLAVE_SCRATCHPAD_BYTES]) {
    if (index < device_count) {
        memcpy(devices[index].scratch, scratch, OW_SLAVE_SCRATCHPAD_BYTES);
        devices[index].eeprom[0] = scratch[2];
        devices[index].eeprom[1] = scratch[3];
        devices[index].eeprom[2] = scratch[4];
    }
}

void ow_slave_get_scratchpad(uint8_t index, uint8_t scratch[OW_SLAVE_SCRATCHPAD_BYTES]) {
    if (index < device_count) {
        memcpy(scratch, devices[index].scratch, OW_SLAVE_SCRATCHPAD_BYTES);
    } else {
        memset(scratch, 0xFF, OW_SLAVE_SCRATCHPAD_BYTES);
    }
}

void ow_slave_install(void) { hw_set_capture_source(ow_slave_capture); }

static void search_bits_at(uint8_t bit_index, uint8_t* id_bit, uint8_t* cmp_bit) {
    uint8_t any_zero = 0;
    uint8_t any_one = 0;
    if (bit_index < (OW_SLAVE_ROM_BYTES * 8u)) {
        for (uint8_t i = 0; i < device_count; i++) {
            if ((search_eligible & (uint8_t)(1u << i)) == 0u) {
                continue;
            }
            uint8_t rom_bit = (uint8_t)((devices[i].rom[bit_index / 8u] >> (bit_index % 8u)) & 1u);
            if (rom_bit != 0u) {
                any_one = 1;
            } else {
                any_zero = 1;
            }
        }
    }
    if (any_zero == 0u && any_one == 0u) {
        *id_bit = 1; /* nobody drives: idle line reads as 1 */
        *cmp_bit = 1;
    } else if (any_zero != 0u && any_one != 0u) {
        *id_bit = 0; /* discrepancy: both true and complement read as 0 */
        *cmp_bit = 0;
    } else if (any_one != 0u) {
        *id_bit = 1;
        *cmp_bit = 0;
    } else {
        *id_bit = 0;
        *cmp_bit = 1;
    }
}

static void search_filter_direction(uint8_t bit_index, uint8_t direction) {
    uint8_t kept = 0;
    for (uint8_t i = 0; i < device_count; i++) {
        if ((search_eligible & (uint8_t)(1u << i)) == 0u) {
            continue;
        }
        uint8_t rom_bit = (uint8_t)((devices[i].rom[bit_index / 8u] >> (bit_index % 8u)) & 1u);
        if (rom_bit == direction) {
            kept |= (uint8_t)(1u << i);
        }
    }
    if (kept == 0u) {
        protocol_errors++;
    }
    search_eligible = kept;
}

static uint16_t pulse_from_bit(uint8_t bit) { return bit ? (uint16_t)ONEWIRE_ONE_PULSE : (uint16_t)ONEWIRE_ZERO_PULSE; }

uint16_t ow_slave_capture(uint32_t idx) {
    uint32_t rcr = (uint32_t)(mock_tim1.RCR & 0xFFu);

    if (rcr == 0u) { /* reset + presence (a single-slot write captures nothing) */
        if (device_count == 0u) {
            return OW_SLAVE_ABSENT_CAPTURE;
        }
        return (idx == 0u) ? OW_SLAVE_RESET_CAPTURE : OW_SLAVE_PRESENCE_CAPTURE;
    }

    if (rcr == 1u) { /* Search ROM id/cmp bit pair */
        if (idx == 0u) {
            if (!search_active || search_bit >= (OW_SLAVE_ROM_BYTES * 8u)) {
                protocol_errors++;
                search_id_bit = 1;
                search_cmp_bit = 1;
            } else {
                search_bits_at(search_bit, &search_id_bit, &search_cmp_bit);
            }
            return pulse_from_bit(search_id_bit);
        }
        if (idx == 1u) {
            if (search_active && search_bit < (OW_SLAVE_ROM_BYTES * 8u)) {
                search_bit++;
            }
            return pulse_from_bit(search_cmp_bit);
        }
        return 0u;
    }

    if (rcr == 2u) { /* merged direction write + next id/cmp pair */
        if (idx == 0u) {
            uint16_t dir_pulse = hw_op_initial_ccr3();
            if (dir_pulse != (uint16_t)ONEWIRE_ONE_PULSE && dir_pulse != (uint16_t)ONEWIRE_ZERO_PULSE) {
                protocol_errors++;
            } else if (!search_active || search_bit == 0u || search_bit > (OW_SLAVE_ROM_BYTES * 8u)) {
                protocol_errors++;
            } else {
                search_filter_direction((uint8_t)(search_bit - 1u),
                                        (dir_pulse == (uint16_t)ONEWIRE_ONE_PULSE) ? 1u : 0u);
            }
            if (search_active && search_bit < (OW_SLAVE_ROM_BYTES * 8u)) {
                search_bits_at(search_bit, &search_id_bit, &search_cmp_bit);
            } else {
                search_id_bit = 1;
                search_cmp_bit = 1;
            }
            return 0u; /* the write-slot capture is ignored by the driver */
        }
        if (idx == 1u) {
            return pulse_from_bit(search_id_bit);
        }
        if (idx == 2u) {
            if (search_active && search_bit < (OW_SLAVE_ROM_BYTES * 8u)) {
                search_bit++;
            }
            return pulse_from_bit(search_cmp_bit);
        }
        return 0u;
    }

    /* Whole-byte read (8 slots per byte; RCR = slots - 1). */
    if (idx < (uint32_t)pending_len * 8u) {
        uint8_t bit = (uint8_t)((pending_response[idx / 8u] >> (idx % 8u)) & 1u);
        return pulse_from_bit(bit);
    }
    return (uint16_t)ONEWIRE_ONE_PULSE; /* idle bus reads as 1 */
}

static void handle_function(uint8_t command, uint8_t selected, const uint8_t* payload, uint8_t payload_len) {
    switch (command) {
    case 0xBE: /* Read Scratchpad */
        if (payload_len != 0u) {
            protocol_errors++;
            return;
        }
        pending_len = 0;
        for (uint8_t i = 0; i < device_count; i++) {
            if ((selected & (uint8_t)(1u << i)) != 0u) {
                memcpy(pending_response, devices[i].scratch, OW_SLAVE_SCRATCHPAD_BYTES);
                pending_len = OW_SLAVE_SCRATCHPAD_BYTES;
                break;
            }
        }
        return;
    case 0x4E: /* Write Scratchpad: TH, TL, CFG */
        if (payload_len != 3u) {
            protocol_errors++;
            return;
        }
        for (uint8_t i = 0; i < device_count; i++) {
            if ((selected & (uint8_t)(1u << i)) != 0u) {
                devices[i].scratch[2] = payload[0];
                devices[i].scratch[3] = payload[1];
                devices[i].scratch[4] = payload[2];
                update_scratchpad_crc(&devices[i]);
            }
        }
        return;
    case 0x44: /* Convert T */
        if (payload_len != 0u) {
            protocol_errors++;
        }
        return;
    case 0x48: /* Copy Scratchpad */
        if (payload_len != 0u) {
            protocol_errors++;
            return;
        }
        for (uint8_t i = 0; i < device_count; i++) {
            if ((selected & (uint8_t)(1u << i)) != 0u) {
                devices[i].eeprom[0] = devices[i].scratch[2];
                devices[i].eeprom[1] = devices[i].scratch[3];
                devices[i].eeprom[2] = devices[i].scratch[4];
            }
        }
        return;
    case 0xB8: /* Recall EEPROM */
        if (payload_len != 0u) {
            protocol_errors++;
            return;
        }
        for (uint8_t i = 0; i < device_count; i++) {
            if ((selected & (uint8_t)(1u << i)) != 0u) {
                devices[i].scratch[2] = devices[i].eeprom[0];
                devices[i].scratch[3] = devices[i].eeprom[1];
                devices[i].scratch[4] = devices[i].eeprom[2];
                update_scratchpad_crc(&devices[i]);
            }
        }
        return;
    case 0xB4: { /* Read Power Supply: bit 0 = 0 parasite, 1 external */
        if (payload_len != 0u) {
            protocol_errors++;
            return;
        }
        uint8_t external = 0u;
        if (selected != 0u) {
            external = 1u;
            for (uint8_t i = 0; i < device_count; i++) {
                if ((selected & (uint8_t)(1u << i)) != 0u && devices[i].external == 0u) {
                    external = 0u;
                }
            }
        }
        pending_response[0] = external ? 0xFFu : 0x00u;
        pending_len = 1;
        return;
    }
    default:
        protocol_errors++;
        return;
    }
}

static void process_write_bytes(const uint8_t* bytes, uint8_t count) {
    if (count == 0u) {
        protocol_errors++;
        return;
    }
    uint8_t command = bytes[0];
    if (command == 0x33u) { /* Read ROM (bare) */
        if (count != 1u) {
            protocol_errors++;
            return;
        }
        pending_len = 0;
        if (device_count != 0u) {
            memcpy(pending_response, devices[0].rom, OW_SLAVE_ROM_BYTES);
            pending_len = OW_SLAVE_ROM_BYTES;
        }
    } else if (command == 0x55u) { /* Match ROM */
        if (count < 10u) {
            protocol_errors++;
            return;
        }
        uint8_t selected = 0;
        for (uint8_t i = 0; i < device_count; i++) {
            if (memcmp(devices[i].rom, &bytes[1], OW_SLAVE_ROM_BYTES) == 0) {
                selected = (uint8_t)(1u << i);
                break;
            }
        }
        handle_function(bytes[9], selected, &bytes[10], (uint8_t)(count - 10u));
    } else if (command == 0xCCu) { /* Skip ROM */
        if (count < 2u) {
            protocol_errors++;
            return;
        }
        handle_function(bytes[1], all_devices_mask(), &bytes[2], (uint8_t)(count - 2u));
    } else if (command == 0xF0u || command == 0xECu) { /* Search / Alarm Search */
        if (count != 1u) {
            protocol_errors++;
            return;
        }
        search_active = 1;
        search_bit = 0;
        search_eligible = (command == 0xECu) ? alarm_devices_mask() : all_devices_mask();
        pending_len = 0;
    } else {
        protocol_errors++;
    }
}

static void reset_bus_state(void) {
    pending_len = 0;
    search_active = 0;
    search_bit = 0;
    search_eligible = 0;
}

void ow_slave_observe_op(void) {
    const uint32_t rcr = (uint32_t)(mock_tim1.RCR & 0xFFu);
    const uint32_t captures = hw_capture_count();
    const hw_ccr3_feed_log_t* feed = hw_ccr3_feed_log();
    const uint32_t feed_count = feed->count;

    if (captures == 2u && rcr == 0u && feed_count == 0u) { /* reset */
        reset_ops++;
        reset_bus_state();
        return;
    }

    if (captures == 0u && feed_count == 0u && rcr == 0u) { /* single-slot write */
        /* The final Search ROM direction is written with the OC3PE preload:
         * the active pulse was already moved to the shadow register by the
         * driver's update event and is not visible in CCR3 at timer start.
         * The leaf was already selected by the previous 63 merged slots. */
        if (search_active && search_bit == (OW_SLAVE_ROM_BYTES * 8u)) {
            search_active = 0;
        }
        return; /* timed waits also land here and are ignored */
    }

    if (captures == 0u && feed_count > 0u) { /* command/payload write */
        uint32_t slots = rcr + 1u;
        if (slots > 128u || feed_count != slots || (slots % 8u) != 0u) {
            protocol_errors++;
            return;
        }
        if (feed->values[slots - 1u] != ONEWIRE_RELEASE_PULSE) {
            protocol_errors++;
        }
        uint16_t words[128];
        uint8_t bytes[OW_SLAVE_MAX_TX_BYTES];
        uint8_t nbytes = (uint8_t)(slots / 8u);
        words[0] = hw_op_initial_ccr3();
        for (uint32_t i = 1u; i < slots; i++) {
            words[i] = feed->values[i - 1u];
        }
        memset(bytes, 0, sizeof(bytes));
        for (uint32_t i = 0u; i < slots; i++) {
            if (words[i] == (uint16_t)ONEWIRE_ONE_PULSE) {
                bytes[i / 8u] |= (uint8_t)(1u << (i % 8u));
            } else if (words[i] != (uint16_t)ONEWIRE_ZERO_PULSE) {
                protocol_errors++;
                return;
            }
        }
        for (uint8_t i = 0; i < nbytes; i++) {
            if (tx_count < OW_SLAVE_MAX_TX_BYTES) {
                tx_bytes[tx_count++] = bytes[i];
            } else {
                protocol_errors++;
            }
        }
        process_write_bytes(bytes, nbytes);
        return;
    }

    if (captures == 2u && rcr == 1u) { /* search id/cmp pair */
        return;
    }

    if (captures == 3u && rcr == 2u) { /* merged search direction + pair */
        if (feed_count != 3u || feed->values[0] != (uint16_t)ONEWIRE_ONE_PULSE ||
            feed->values[1] != (uint16_t)ONEWIRE_ONE_PULSE ||
            feed->values[2] != ONEWIRE_RELEASE_PULSE) {
            protocol_errors++;
        }
        return;
    }

    if (captures > 0u && rcr >= 7u) { /* byte read */
        if (captures != rcr + 1u) {
            protocol_errors++;
        }
        pending_len = 0;
        return;
    }
    /* Timed waits (no feed, no capture) need no protocol state update. */
}

uint32_t ow_slave_protocol_errors(void) { return protocol_errors; }
uint32_t ow_slave_reset_ops(void) { return reset_ops; }
uint32_t ow_slave_tx_count(void) { return tx_count; }

uint8_t ow_slave_tx_byte(uint32_t index) { return (index < tx_count) ? tx_bytes[index] : 0xFFu; }
