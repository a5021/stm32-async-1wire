/**
 * @file app.h
 * @brief Shared application layer for the example projects
 * 
 * Bundles everything an example application needs: the DS18B20 driver API
 * plus a small platform layer (system clock, USART1 TX ring buffer, busy
 * LED, polled millisecond clock) behind a single header, so the demos stay
 * short and readable.
 *
 * Usage:
 * 1. #include "app.h" (defines UART_TX_BUF_SIZE, or -D on the command line)
 * 2. Call app_init() once at startup
 * 3. Use uart_write_*() to enqueue strings to the non-blocking TX ring buffer
 * 4. Call uart_poll_tx() periodically to feed the UART from the buffer
 * 5. Pace the measurement cycles with app_millis(): the driver measures one
 *    cycle per ds18b20_start_measure() and is idle until then
 *
 * Nothing here installs an interrupt: the millisecond clock is the SysTick
 * counter read by polling, so an example build has no ISR at all. With
 * -DOW_LOW_POWER=1 the driver itself sleeps through its long stages
 * (UIE + SEVONPEND, still without an NVIC interrupt).
 */

#ifndef APP_H
#define APP_H

#include "ds18b20.h"
#include "onewire.h"
#include <stdint.h>

/**
 * @brief Split tenths of a degree into whole degrees and remaining tenths
 * @param[in] tenths Temperature in tenths of a degree (negative allowed)
 * @param[out] whole Whole degrees, truncated toward zero like C division
 * @param[out] frac Remaining tenths, carrying the sign of @p tenths
 * @note Cortex-M0/M0+ have no hardware divider, so plain `/ 10` pulls in the
 *       signed-division helper (~470 B of flash). There a subtract loop is
 *       cheaper; cores with a divider keep the native expression.
 */
#if defined(__ARM_ARCH_6M__) || defined(__ARM_ARCH_8M_BASE__)
static inline void app_temp_split(int16_t tenths, int* whole, int* frac) {
    int negative = tenths < 0;
    uint16_t magnitude = negative ? (uint16_t)(-(int32_t)tenths) : (uint16_t)tenths;
    uint16_t q = 0u;
    while (magnitude >= 10u) {
        magnitude -= 10u;
        q++;
    }
    *whole = negative ? -(int)q : (int)q;
    *frac = negative ? -(int)magnitude : (int)magnitude;
}
#else
/* A macro here expands to the original expressions, so cores with a divider
 * keep the exact same code as before. */
#define app_temp_split(tenths, whole, frac) \
    do {                                    \
        *(whole) = (tenths) / 10;           \
        *(frac) = (tenths) % 10;            \
    } while (0)
#endif

/* The application layer always needs an explicit clock: unlike the port core
 * (which falls back to SystemCoreClock), an undefined OW_SYSCLK_MHZ
 * would read as 0 in the #if ladders below and silently select the /1
 * divisors with a vacuous _Static_assert. Fail loudly instead. */
#ifndef OW_SYSCLK_MHZ
#error "app.h: OW_SYSCLK_MHZ is required (pass -DOW_SYSCLK_MHZ=<MHz>); the SystemCoreClock fallback lives in the port core only"
#endif

#ifndef UART_TX_BUF_SIZE
#define UART_TX_BUF_SIZE 128u /**< Default TX ring buffer size (power of two) */
#endif

#if (UART_TX_BUF_SIZE & (UART_TX_BUF_SIZE - 1u)) != 0
#error "UART_TX_BUF_SIZE must be a power of two (e.g., 128, 256, 512, 1024)."
#endif

/** Mask for ring buffer index wrapping (power of two optimization) */
#define UART_TX_IDX_MASK (UART_TX_BUF_SIZE - 1u)
/** UART baud rate register value with rounding for accuracy */
#define USART_BRR_CALC(PCLK, BAUD) (((PCLK) + ((BAUD) / 2)) / (BAUD))

/* --- F4 APB prescalers and the console divisor derived from them -----------
 *
 * app.c programs RCC->CFGR from these divisors and derives the console UART
 * divisor from the same place, so the two cannot disagree. This lives in the
 * header rather than in app.c because the register write it feeds is inside
 * hardware_init(), which is #if !defined(DS18B20_TEST_HARNESS) - i.e. no host
 * build ever compiles it. Pinning the value here is what gives the F4 suite any
 * reach over it at all.
 *
 * That gap was not hypothetical: the divisor used to be a per-clock ternary
 * chain (168 ? 42 : 84 ? 42 : SYSCLK) with no 180MHz case, so the F446 fell
 * through to the raw-HSI default and sized BRR for PCLK2 = 180MHz when the part
 * runs 45/90. The result was a UART that worked perfectly at twice the wrong
 * baud rate, on a clean build. The divisors are the datasheet limits, which
 * differ per part (F407 42/84, F446 45/90) but fall out of the same /4 and /2 -
 * which is exactly why adding a clock to app.c alone is not enough.
 */
#if defined(OW_FAMILY_F4)
#if (OW_SYSCLK_MHZ) == 180 || (OW_SYSCLK_MHZ) == 168
#define OW_F4_APB1_DIV 4u
#define OW_F4_APB2_DIV 2u
#elif (OW_SYSCLK_MHZ) == 84
#define OW_F4_APB1_DIV 2u
#define OW_F4_APB2_DIV 2u
#else
/* Raw HSI and raw HSE: neither programs RCC->CFGR, so both buses stay /1. */
#define OW_F4_APB1_DIV 1u
#define OW_F4_APB2_DIV 1u
#endif
/** @brief APB1 peripheral clock in MHz (USART3 console path) */
#define OW_F4_PCLK1_MHZ ((OW_SYSCLK_MHZ) / OW_F4_APB1_DIV)
/** @brief APB2 peripheral clock in MHz (USART1 console path) */
#define OW_F4_PCLK2_MHZ ((OW_SYSCLK_MHZ) / OW_F4_APB2_DIV)
/** @brief Console BRR on the default USART1/APB2 path, at 115200 baud */
#define OW_F4_CONSOLE_BRR USART_BRR_CALC(OW_F4_PCLK2_MHZ * 1000000u, 115200)
/** @brief Console BRR on the optional OW_UART_USART3/APB1 path */
#define OW_F4_CONSOLE_BRR_APB1 USART_BRR_CALC(OW_F4_PCLK1_MHZ * 1000000u, 115200)

/* PCLK reaches USART_BRR_CALC as integer MHz, so a clock that is not a whole
 * multiple of its prescaler would be rounded here and quietly shift the baud
 * rate. Every supported F4 clock divides evenly; this says so. */
_Static_assert((OW_SYSCLK_MHZ) % (int)OW_F4_APB1_DIV == 0 &&
                   (OW_SYSCLK_MHZ) % (int)OW_F4_APB2_DIV == 0,
               "F4: PCLK is derived as SYSCLK/div in integer MHz, so SYSCLK must divide by both APB prescalers");
#endif /* OW_FAMILY_F4 */

/* --- G4 console divisor ----------------------------------------------------
 *
 * Same shape as the F4 block above, simpler: this backend leaves every APB
 * prescaler at /1 on both supported clocks (170 HSE+PLL, 16 raw HSI16), so
 * PCLK2 = SYSCLK and the divisor is one line. It still lives here rather
 * than in app.c for the same reason: the register write it feeds is inside
 * hardware_init(), which no host build compiles, so this is the host suite's
 * only reach over it (test_timing.c::test_g4_console_baud_divisor). */
#if defined(OW_FAMILY_G4)
/** @brief APB2 peripheral clock in MHz (USART1 console path; APB2 stays /1) */
#define OW_G4_PCLK2_MHZ ((OW_SYSCLK_MHZ))
/** @brief Console BRR on USART1/APB2 at 115200 baud */
#define OW_G4_CONSOLE_BRR USART_BRR_CALC(OW_G4_PCLK2_MHZ * 1000000u, 115200)
#endif /* OW_FAMILY_G4 */

/* --- L4 console divisor ----------------------------------------------------
 *
 * Same shape as G4: USART1 is on APB2, left at /1 on both supported clocks
 * (80MHz HSI16+PLL and 16MHz raw HSI16), so PCLK2 = SYSCLK.  It lives here for
 * the same reason: the BRR write is inside hardware_init(), which no host
 * build compiles, so test_timing pins OW_L4_CONSOLE_BRR instead.
 */
#if defined(OW_FAMILY_L4)
/** @brief APB2 peripheral clock in MHz (USART1 console path; APB2 stays /1) */
#define OW_L4_PCLK2_MHZ ((OW_SYSCLK_MHZ))
/** @brief Console BRR on USART1/APB2 at 115200 baud */
#define OW_L4_CONSOLE_BRR USART_BRR_CALC(OW_L4_PCLK2_MHZ * 1000000u, 115200)
#endif /* OW_FAMILY_L4 */

/* --- H5 console divisor ----------------------------------------------------
 *
 * Same shape as G4: USART1 is on APB2, left at /1, so PCLK2 = SYSCLK and the
 * divisor is one line. It still lives here rather than in app.c for the same
 * reason: the register write it feeds is inside hardware_init(), which no
 * host build compiles, so this is the host suite's only reach over it
 * (test_timing.c::test_h5_console_baud_divisor). */
#if defined(OW_FAMILY_H5)
/** @brief APB2 peripheral clock in MHz (USART1 console path; APB2 stays /1) */
#define OW_H5_PCLK2_MHZ ((OW_SYSCLK_MHZ))
/** @brief Console BRR on USART1/APB2 at 115200 baud */
#define OW_H5_CONSOLE_BRR USART_BRR_CALC(OW_H5_PCLK2_MHZ * 1000000u, 115200)
#endif /* OW_FAMILY_H5 */

/* --- C5 console divisor ----------------------------------------------------
 *
 * USART1 is on APB2, left at /1, so PCLK2 = SYSCLK.  The C5 144MHz clock is
 * HSE through the PSI, so this is one line like G4/H5. */
#if defined(OW_FAMILY_C5)
/** @brief APB2 peripheral clock in MHz (USART1 console path; APB2 stays /1) */
#define OW_C5_PCLK2_MHZ ((OW_SYSCLK_MHZ))
/** @brief Console BRR on USART1/APB2 at 115200 baud */
#define OW_C5_CONSOLE_BRR USART_BRR_CALC(OW_C5_PCLK2_MHZ * 1000000u, 115200)
#endif /* OW_FAMILY_C5 */

/* --- U5 console divisor ----------------------------------------------------
 *
 * USART1 is on APB2, left at /1, so PCLK2 = SYSCLK.  Both supported clocks
 * (160MHz from the HSE through PLL1, 16MHz HSI16) keep APB2 at /1, so this is
 * one line like G4/H5/C5. */
#if defined(OW_FAMILY_U5)
/** @brief APB2 peripheral clock in MHz (USART1 console path; APB2 stays /1) */
#define OW_U5_PCLK2_MHZ ((OW_SYSCLK_MHZ))
/** @brief Console BRR on USART1/APB2 at 115200 baud */
#define OW_U5_CONSOLE_BRR USART_BRR_CALC(OW_U5_PCLK2_MHZ * 1000000u, 115200)
#endif /* OW_FAMILY_U5 */

/* --- H7 console divisor ----------------------------------------------------
 *
 * USART1 is on APB2. In both H7 PLL modes PCLK2 is 120MHz: at 240/240,
 * HCLK=240 and APB2=/2; at 480/240, HPRE=/2 makes HCLK=240 before APB2=/2.
 * PCLK2 follows the timer kernel clock, not the CPU frequency. In raw HSI
 * mode all divisors stay /1. It still lives here
 * rather than in app.c for the same reason: the register write it feeds is
 * inside hardware_init(), which no host build compiles, so this is the host
 * suite's only reach over it (test_timing.c::test_h7_console_baud_divisor).
 * the selected PCLK2 is integral MHz; this says so. */
#if defined(OW_FAMILY_H7)
/** @brief APB2 peripheral clock in MHz (USART1 console path) */
#if ((OW_SYSCLK_MHZ) == 240 || (OW_SYSCLK_MHZ) == 480) && (OW_TIM1_MHZ) == 240
/* TIM1=2*PCLK2 with APB2=/2, so PCLK2 = TIM1/2 = 120MHz. */
#define OW_H7_PCLK2_MHZ ((OW_TIM1_MHZ) / 2u)
#elif (OW_SYSCLK_MHZ) == 64 && (OW_TIM1_MHZ) == 64
/* Raw HSI: every prescaler stays /1 at reset, so PCLK2 = SYSCLK. */
#define OW_H7_PCLK2_MHZ ((OW_SYSCLK_MHZ))
#else
#error "H7 console clock supports 240/240, 480/240, or raw 64/64 MHz only"
#endif
/** @brief Console BRR on USART1/APB2 at 115200 baud */
#define OW_H7_CONSOLE_BRR USART_BRR_CALC(OW_H7_PCLK2_MHZ * 1000000u, 115200)
#if (OW_SYSCLK_MHZ) == 64
_Static_assert((OW_H7_PCLK2_MHZ) == (OW_TIM1_MHZ),
               "H7: raw-HSI APB2 and TIM1 clocks must match");
#else
_Static_assert((OW_H7_PCLK2_MHZ) * 2u == (OW_TIM1_MHZ),
               "H7: APB2 timer clock must be 2 x PCLK2");
#endif
#endif /* OW_FAMILY_H7 */
/* --- F7 console divisor ----------------------------------------------------
 *
 * The console rides USART3 on PD8, the NUCLEO-F767ZI's ST-LINK VCP, so the
 * divisor follows APB1 rather than APB2. At 216MHz PPRE1=/4 gives PCLK1 =
 * 54MHz; the raw-HSI16 bring-up clock leaves every prescaler at /1. This lives
 * here rather than in app.c for the same reason as the other families: the
 * BRR write is inside hardware_init(), which no host build compiles, so
 * test_timing pins OW_F7_CONSOLE_BRR instead.
 */
#if defined(OW_FAMILY_F7)
#if (OW_SYSCLK_MHZ) == 216
#define OW_F7_APB1_DIV 4u
#define OW_F7_APB2_DIV 2u
#elif (OW_SYSCLK_MHZ) == 16
#define OW_F7_APB1_DIV 1u
#define OW_F7_APB2_DIV 1u
#else
#error "F7 console clock supports 216MHz (HSE or HSI PLL) and 16MHz raw HSI only"
#endif
/** @brief APB1 peripheral clock in MHz (USART3 console path) */
#define OW_F7_PCLK1_MHZ ((OW_SYSCLK_MHZ) / OW_F7_APB1_DIV)
/** @brief APB2 peripheral clock in MHz (TIM1 kernel clock path) */
#define OW_F7_PCLK2_MHZ ((OW_SYSCLK_MHZ) / OW_F7_APB2_DIV)
/** @brief Console BRR on USART3/APB1 at 115200 baud */
#define OW_F7_CONSOLE_BRR USART_BRR_CALC(OW_F7_PCLK1_MHZ * 1000000u, 115200)
/* The raw-HSI clock leaves both prescalers at /1, where the modulo is
 * trivially zero; cppcheck flags that as moduloofone, so only the divided
 * clocks need the assertion. */
#if (OW_F7_APB1_DIV) != 1 || (OW_F7_APB2_DIV) != 1
_Static_assert((OW_SYSCLK_MHZ) % (int)OW_F7_APB1_DIV == 0 &&
                   (OW_SYSCLK_MHZ) % (int)OW_F7_APB2_DIV == 0,
               "F7: PCLK is derived as SYSCLK/div in integer MHz, so SYSCLK must divide by both APB prescalers");
#endif
#endif /* OW_FAMILY_F7 */

/**
 * @brief Initialize system clock, USART1 TX and the busy LED GPIO
 * @note One call instead of configure_system_clock() + hardware_init()
 */
void app_init(void);

#if !defined(DS18B20_TEST_HARNESS)
/**
 * @brief Milliseconds since app_init(), from the polled SysTick counter
 * @return Counter in ms (wraps after ~49 days)
 * @note Non-blocking: a single register read, no interrupt and no waiting.
 *       SysTick runs at 1 kHz with its interrupt disabled, so the build that
 *       uses this still contains no interrupt handler at all. Must be called
 *       at least once per millisecond - any polling main loop does.
 */
uint32_t app_millis(void);
#endif

#if defined(DS18B20_TEST_HARNESS) && (defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7))
/**
 * @brief Configure system clock (exposed for the F4/F7/G4/L4/C5/H5/H7 host harness)
 * @note On target builds this is file-local and force-inlined in app.c.
 *       Under DS18B20_TEST_HARNESS the F4/G4/L4/C5 suite drives the real clock
 *       path against the RCC/FLASH mocks (test_timing), so it needs external
 *       linkage. Other families keep the function out of the harness.
 */
void configure_system_clock(void);
#endif

#if defined(DS18B20_TEST_HARNESS) && (defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7))
/**
 * @brief Whether the requested clock actually started (F4/F7/G4/L4/C5/H5/H7 harness surface)
 * @note F4/G4/L4/C5/H5/H7 report a clock that never came up through this rather than through a
 *       return value: changing configure_system_clock()'s signature changed
 *       codegen in the families that cannot fail, for no benefit. 1 = running,
 *       0 = a bounded oscillator, regulator/supply, or clock-switch wait failed.
 */
uint8_t app_clock_ok(void);
#endif

#if defined(OW_FAMILY_F7)
/* Stages at which the F7 216MHz bring-up can fail; reported by
 * app_f7_clock_failure() after configure_system_clock() returns with
 * app_clock_ok() == 0. Values are stable for log/test comparison. */
enum {
    OW_F7_CLOCK_FAIL_NONE = 0u,
    OW_F7_CLOCK_FAIL_VOS_READY,
    OW_F7_CLOCK_FAIL_HSE_READY,
    OW_F7_CLOCK_FAIL_HSI_READY,
    OW_F7_CLOCK_FAIL_PLL_READY,
    OW_F7_CLOCK_FAIL_OD_READY,
    OW_F7_CLOCK_FAIL_ODSW_READY,
    OW_F7_CLOCK_FAIL_SYSCLK_SWITCH,
    OW_F7_CLOCK_FAIL_CLOCK_RATE
};
uint8_t app_f7_clock_failure(void);
#endif
#if defined(OW_FAMILY_H7)
/* Stages at which the H7 bring-up can fail; reported by
 * app_h7_clock_failure() after configure_system_clock() returns with
 * app_clock_ok() == 0. Values are stable for log/test comparison. */
enum {
    OW_H7_CLOCK_FAIL_NONE = 0u,
    OW_H7_CLOCK_FAIL_DEVICE_REVISION,
    OW_H7_CLOCK_FAIL_SUPPLY_CONFIG,
    OW_H7_CLOCK_FAIL_SUPPLY_READY,
    OW_H7_CLOCK_FAIL_VOS1_READY,
    OW_H7_CLOCK_FAIL_VOS0_READY,
    OW_H7_CLOCK_FAIL_HSE_READY,
    OW_H7_CLOCK_FAIL_PLL1_READY,
    OW_H7_CLOCK_FAIL_SYSCLK_SWITCH,
    OW_H7_CLOCK_FAIL_CLOCK_RATE,
    OW_H7_CLOCK_FAIL_HSI_CLOCK_RATE
};
uint8_t app_h7_clock_failure(void);
#endif

/**
 * @brief Advance USART1 transmission by at most one byte (non-blocking)
 * @note Must be called periodically to feed the UART from the ring buffer
 */
void uart_poll_tx(void);

/**
 * @brief Block until every enqueued byte has been transmitted
 * @note Blocking, intended for diagnostic/blocking code paths only
 */
void uart_flush(void);

/**
 * @brief Enqueue a single byte into the USART1 TX ring buffer (non-blocking)
 * @param[in] b Byte to enqueue
 * @return 1 if enqueued, 0 if the buffer is full (byte dropped)
 * @note Never blocks: when the buffer is full the byte is dropped so the
 *       caller's code path stays non-blocking.
 */
int uart_tx_enqueue_byte(int b);

/**
 * @brief Enqueue a null-terminated string (non-blocking)
 * @param[in] s Null-terminated string to enqueue
 * @return Number of characters actually enqueued (may be less than strlen)
 */
int uart_write_str(const char* s);

/**
 * @brief Enqueue an integer as a decimal string (non-blocking)
 * @param[in] value Integer value to enqueue (full 32-bit range supported)
 * @return Number of characters actually enqueued
 */
int uart_write_int(int value);

/**
 * @brief Enqueue a byte as two uppercase hexadecimal digits (non-blocking)
 * @param[in] b Byte to enqueue
 * @return Number of characters actually enqueued (0, 1 or 2)
 */
int uart_write_hex(uint8_t b);

#endif // APP_H
