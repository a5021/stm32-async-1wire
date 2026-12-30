/**
 * @file app.c
 * @brief Shared application layer implementation (UART TX, system clock, LED)
 */

#include "app.h"
#if defined(OW_FAMILY_F0)
#include "stm32f0xx.h"
#elif defined(OW_FAMILY_F3)
#include "stm32f3xx.h"
#elif defined(OW_FAMILY_F4)
#include "stm32f4xx.h"
#elif defined(OW_FAMILY_F7)
#include "stm32f7xx.h"
#include "system_stm32f7xx.h"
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
#include "system_stm32h7xx.h"
#else
#include "stm32f1xx.h"
#endif

// ======== USART1 TX ring buffer ========
static uint32_t uart_tx_head = 0; // write index - points to next free slot
static uint32_t uart_tx_tail = 0; // read index - points to oldest data
static uint8_t uart_tx_buf[UART_TX_BUF_SIZE]; // circular buffer for UART transmission

/**
 * @brief Advance USART1 transmission by at most one byte (non-blocking)
 * @note Must be called periodically to feed the UART from the ring buffer
 */
void uart_poll_tx(void) {
#if defined(OW_FAMILY_F0) || defined(OW_FAMILY_F3) || defined(OW_FAMILY_L4)
    // F0/F3/L4 unified USART naming: TXE lives in ISR, data goes to TDR.
    // F3 spells the flag plain USART_ISR_TXE - unlike G0 there is no TXFNF.
    if ((USART1->ISR & USART_ISR_TXE) && (uart_tx_tail != uart_tx_head)) {
        // Get byte from buffer at tail position
        uint8_t b = uart_tx_buf[uart_tx_tail];
        // Advance tail pointer with wrap-around
        uart_tx_tail = (uart_tx_tail + 1u) & UART_TX_IDX_MASK;
        // Write byte to UART data register for transmission
        USART1->TDR = b;
    }
#elif defined(OW_FAMILY_F7)
    /* F7 console: USART3 on PD8 is the NUCLEO-F767ZI's ST-LINK VCP. The F7
     * USART is v2 (ISR/TDR), not the F1/F4 SR/DR pair. */
    if ((USART3->ISR & USART_ISR_TXE) && (uart_tx_tail != uart_tx_head)) {
        uint8_t b = uart_tx_buf[uart_tx_tail];
        uart_tx_tail = (uart_tx_tail + 1u) & UART_TX_IDX_MASK;
        USART3->TDR = b;
    }
#elif defined(OW_FAMILY_G0) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7)
    // G0/G4/C5/H5/H7 use the modern USART naming: TXE/TXFNF lives in ISR, data in TDR
    if ((USART1->ISR & USART_ISR_TXE_TXFNF) && (uart_tx_tail != uart_tx_head)) {
        uint8_t b = uart_tx_buf[uart_tx_tail];
        uart_tx_tail = (uart_tx_tail + 1u) & UART_TX_IDX_MASK;
        USART1->TDR = b;
    }
#else
    // Check if UART is ready to transmit (TXE flag set) and buffer not empty.
    // Optional OW_UART_USART3 selects USART3/PB10 instead of USART1 (TX on PB6).
#if defined(OW_UART_USART3)
    if ((USART3->SR & USART_SR_TXE) && (uart_tx_tail != uart_tx_head)) {
        uint8_t b = uart_tx_buf[uart_tx_tail];
        uart_tx_tail = (uart_tx_tail + 1u) & UART_TX_IDX_MASK;
        USART3->DR = b;
    }
#else
    if ((USART1->SR & USART_SR_TXE) && (uart_tx_tail != uart_tx_head)) {
        // Get byte from buffer at tail position
        uint8_t b = uart_tx_buf[uart_tx_tail];
        // Advance tail pointer with wrap-around
        uart_tx_tail = (uart_tx_tail + 1u) & UART_TX_IDX_MASK;
        // Write byte to UART data register for transmission
        USART1->DR = b;
    }
#endif
#endif
}

/**
 * @brief Block until every enqueued byte has been transmitted
 * @note Blocking, intended for diagnostic/blocking code paths only; the
 *       demos keep the non-blocking uart_poll_tx() discipline.
 */
void uart_flush(void) {
    while (uart_tx_tail != uart_tx_head) {
        uart_poll_tx();
    }
}

/**
 * @brief Enqueue a single byte into the UART transmit buffer (non-blocking)
 * @param[in] b Byte to enqueue
 * @return 1 if enqueued, 0 if the buffer is full (byte dropped)
 * @note Never blocks: when the buffer is full the byte is dropped so the
 *       caller's code path stays non-blocking.
 */
int uart_tx_enqueue_byte(int b) {
    uint32_t head = uart_tx_head;
    // Calculate next head position with wrap-around using power-of-two mask
    uint32_t next = (head + 1u) & UART_TX_IDX_MASK;
    if (next != uart_tx_tail) { // Room is available
        uart_tx_buf[head] = (uint8_t)b; // Store byte at current head position
        uart_tx_head = next; // Update head pointer
        return 1;
    }
    return 0; // Buffer full - drop the byte to stay non-blocking
}

/**
 * @brief Enqueue an entire null-terminated string (non-blocking)
 * @param[in] s Null-terminated string to enqueue
 * @return Number of characters actually enqueued (may be less than strlen)
 */
int uart_write_str(const char* s) {
    const char* start = s;
    while (*s) {
        if (uart_tx_enqueue_byte(*s)) {
            s++;
        } else {
            break; // Buffer full - stop to stay non-blocking
        }
    }
    return (int)(s - start);
}

/**
 * @brief Convert integer to string and enqueue for UART transmission
 * @param[in] value Integer value to convert and transmit
 * @return Number of characters enqueued
 * @note Buffer holds 12 chars, enough for the full int32 range (-2147483648)
 */
int uart_write_int(int value) {
    char buf[12]; // enough for -2147483648 and '\0'
    char* p = buf + sizeof(buf) - 1;
    *p = '\0';

    if (value == 0) { // Special case for zero
        *(--p) = '0';
    } else {
        int is_negative = 0;
        unsigned int uvalue;

        if (value < 0) { // Handle negative numbers
            is_negative = 1;
            uvalue = (unsigned int)-(value + 1) + 1;
        } else {
            uvalue = (unsigned int)value;
        }

        do { // Convert digits from least significant to most significant
            *(--p) = '0' + (uvalue % 10);
            uvalue /= 10;
        } while (uvalue);

        if (is_negative) *(--p) = '-'; // Add negative sign if needed
    }
    return uart_write_str(p);
}

/**
 * @brief Enqueue one byte as two uppercase hexadecimal digits (non-blocking)
 * @param[in] b Byte to convert and transmit
 * @return Number of characters actually enqueued (0, 1 or 2)
 */
int uart_write_hex(uint8_t b) {
    static const char hex[] = "0123456789ABCDEF";
    int n = 0;
    n += uart_tx_enqueue_byte(hex[(b >> 4) & 0x0F]);
    n += uart_tx_enqueue_byte(hex[b & 0x0F]);
    return n;
}

/* ---- ow_stats output callbacks (strong definitions) ---- */

void ow_stats_putchar(char c) {
    uart_tx_enqueue_byte((int)c);
}

void ow_stats_puts(const char* s) {
    uart_write_str(s);
}

void ow_stats_print_int(int32_t v) {
    uart_write_int((int)v);
}

void ow_stats_print_hex(uint8_t v) {
    uart_write_hex(v);
}

void ow_stats_tx_enqueue(char c) {
    uart_tx_enqueue_byte((int)c);
}

/* Hardware bring-up (system clock, USART1 TX, LED GPIO) with full register
 *-level access.  Excluded from the host test build, which only exercises the
 * non-blocking UART ring buffer above — except configure_system_clock(),
 * which the F4/G4/L4/C5/H5/H7 harness compiles (and test_timing drives)
 * against the RCC and FLASH mocks. hardware_init/app_init/ds18b20_busy stay
 * target-only. */

#if !defined(DS18B20_TEST_HARNESS) || defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7)
/**
 * @brief Configure system clock
 * @note The source is derived from OW_SYSCLK_MHZ (see onewire.h).
 *       F1: 72MHz via HSE+PLL x9, or raw HSI at 8MHz. F030x6 has no HSE:
 *       48MHz via HSI/2+PLL x12, or raw HSI at 8MHz. G031x6 has no HSE:
 *       64MHz via HSI16+PLL (M=1, N=8, R=2), or raw HSI16 at 16MHz.
 *       F4: 180MHz (F446, HSE+PLL with the over-drive sequence), 168MHz
 *       (F405/F407) or 84MHz (the F401 cap) via HSE+PLL, raw HSI
 *       at 16MHz, or raw HSE at the crystal's own frequency.
 *       G4: 170MHz via HSE+PLL (M=2, N=85, R=2), or raw HSI16 at 16MHz.
 *       L4: 80MHz via HSI16+PLL (M=1, N=10, R=2, Range 1, 4 WS), or raw
 *       HSI16 at 16MHz. No HSE path: the NUCLEO-L476RG crystal is unpopulated.
 *       C5: 144MHz via HSE + PSI, the 48MHz HSIDIV3 reset source, or raw HSE
 *       at the crystal's own frequency.
 *       H5: 64MHz raw HSI (bring-up clock), raw HSE at the crystal's own
 *       frequency, or 250MHz (the H503 ceiling) via HSE + PLL1.
 *       H7: 240MHz via HSE+PLL (M = HSE/5, N = 96, P = 2) - the TIM1 ==
 *       SYSCLK ceiling, not the 480MHz silicon cap.
 * @note On F4 the crystal comes from OW_HSE_MHZ, a *board* property, because
 *       one part ships on boards with different crystals. A wrong value cannot
 *       be caught at compile time - the PLL simply never locks - so the three
 *       waits that can never end are bounded (HSERDY, PLLRDY, and the F446's
 *       two over-drive flags).
 * @note On failure the flag is cleared and the clock tree is left untouched: the
 *       1us tick, SysTick and the console divisor are all compiled against the
 *       requested OW_SYSCLK_MHZ, so carrying on from the reset HSI would
 *       scale every 1-Wire timing by an unknown factor. app_init() reports the
 *       reason over the console and stops.
 */
#if defined(OW_FAMILY_F3) || defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7)
/* Set by configure_system_clock() and read by app_init(). A return value would
 * have been the obvious channel, but changing the signature changed codegen in
 * families that can never fail, so the state is a flag and the signature is
 * untouched. Declared for every clock on the families that can fail at all;
 * the raw-oscillator clocks simply never clear it.
 *
 * F3 is here for the same reason F4 is, and by the same mechanism: its 72MHz
 * default runs off the external oscillator, which on the F3-DISCOVERY is the
 * 8MHz square wave the ST-LINK drives onto OSC_IN. Drive that board from
 * something other than the ST-LINK and HSERDY never arrives, which without
 * this would be an unbounded wait on a board that looks dead with no output.
 * H5 is here for the HSE and HSE+PLL clocks, which start the board crystal and
 * can fail the same way. */
static uint8_t ow_clock_ok = 1u;

#if defined(OW_FAMILY_F7)
static uint8_t ow_f7_clock_failure = OW_F7_CLOCK_FAIL_NONE;
#endif
#if defined(OW_FAMILY_H7)
static uint8_t ow_h7_clock_failure = OW_H7_CLOCK_FAIL_NONE;
#endif

/* The wait helper is excluded for the one clock on each family that configures
 * nothing - the MCU is already on its reset oscillator - and so has no wait to
 * bound, which -Werror would otherwise report as an unused function. That
 * clock is 16MHz on F4 (raw HSI), 8MHz on F3 (raw HSI again: RCC_CFGR.SW=00
 * selects HSI undivided, the /2 only feeding the PLL), 16MHz on G4 (raw HSI16)
 * and 64MHz on H5 (raw HSI: reset already divides the 64MHz HSI to the 32MHz
 * HSIDIV default, so the only write is the divider). */
#if defined(OW_FAMILY_F3)
#define OW_CLOCK_NEEDS_WAIT ((OW_SYSCLK_MHZ) != 8)
#elif defined(OW_FAMILY_L4)
#define OW_CLOCK_NEEDS_WAIT 1 /* both 80MHz and 16MHz start HSI16 and switch to it */
#elif defined(OW_FAMILY_H5)
#define OW_CLOCK_NEEDS_WAIT ((OW_SYSCLK_MHZ) != 64)
#elif defined(OW_FAMILY_U5)
#define OW_CLOCK_NEEDS_WAIT 1 /* both 160MHz and 16MHz start an oscillator and wait */
#elif defined(OW_FAMILY_C5)
#define OW_CLOCK_NEEDS_WAIT ((OW_SYSCLK_MHZ) != 48) /* 48MHz is the reset source; HSE/PSI paths wait */
#elif defined(OW_FAMILY_F7)
#define OW_CLOCK_NEEDS_WAIT ((OW_SYSCLK_MHZ) != 16) /* 216MHz starts HSE/HSI, the PLL and over-drive */
#elif defined(OW_FAMILY_H7)
#define OW_CLOCK_NEEDS_WAIT ((OW_SYSCLK_MHZ) != 64) /* raw HSI configures nothing, so nothing to wait on */
#else
#define OW_CLOCK_NEEDS_WAIT ((OW_SYSCLK_MHZ) != 16)
#endif
#if OW_CLOCK_NEEDS_WAIT
/* Bounded wait for a hardware flag. Nothing time-based is running yet -
 * SysTick starts in app_time_init(),
 * after the clock - so this is an iteration count rather than a calibrated
 * timeout: generous enough that a real PLL always wins, small enough that a
 * missing external clock stops the boot instead of hanging with a silent
 * console. */
#define OW_CLOCK_FLAG_TIMEOUT 4000000u
#if defined(DS18B20_TEST_HARNESS) && (defined(OW_FAMILY_H7) || defined(OW_FAMILY_F7))
/* The host mock is plain memory and cannot drop ACTVOSRDY between the supply
 * wait and a later VOS wait the way the PMU does, so the VOS stages would be
 * unreachable. Tests arm "the next matching wait fails" instead
 * (mock_wait_fail_after() in tests/mock/hw_model.h). On target the macro is a
 * constant 0 and the branch compiles away. */
uint8_t mock_wait_should_fail(uint32_t mask, uint32_t value);
#define OW_WAIT_MAY_FAIL(mask, value) mock_wait_should_fail((mask), (value))
#else
#define OW_WAIT_MAY_FAIL(mask, value) 0u
#endif
static uint8_t ow_wait_flag(volatile uint32_t* reg, uint32_t bit) {
    if (OW_WAIT_MAY_FAIL(bit, bit))
        return 0u;
    uint32_t n = OW_CLOCK_FLAG_TIMEOUT;
    while (n && !(*reg & bit))
        n--;
    return (*reg & bit) ? 1u : 0u;
}
#if (defined(OW_FAMILY_H7) && ((OW_SYSCLK_MHZ) == 240 || (OW_SYSCLK_MHZ) == 480) && \
     (OW_TIM1_MHZ) == 240) ||                                                       \
    (defined(OW_FAMILY_F7) && (OW_SYSCLK_MHZ) == 216)
static uint8_t ow_wait_mask(volatile uint32_t* reg, uint32_t mask, uint32_t value) {
    if (OW_WAIT_MAY_FAIL(mask, value))
        return 0u;
    uint32_t n = OW_CLOCK_FLAG_TIMEOUT;
    while (n && ((*reg & mask) != value))
        n--;
    return ((*reg & mask) == value) ? 1u : 0u;
}
#endif

/* Every clock wait has the same failure contract: stop the boot rather than
 * run the 1us tick on a clock the timings were not built for. The _EX form
 * also records which H7 supply/PLL stage failed for the fatal message. */
#define OW_CLOCK_WAIT_OR_ABORT_EX(reg, bit, on_fail) \
    do {                                             \
        if (!ow_wait_flag(&(reg), (bit))) {          \
            on_fail;                                 \
            ow_clock_ok = 0u;                        \
            return;                                  \
        }                                            \
    } while (0)
#define OW_CLOCK_WAIT_OR_ABORT(reg, bit) OW_CLOCK_WAIT_OR_ABORT_EX((reg), (bit), (void)0)
#endif
#endif

#if defined(DS18B20_TEST_HARNESS) && (defined(OW_FAMILY_F3) || defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7))
/* The F3/F4/G4/L4/C5/H5 host harness needs to know whether the clock started, since that
 * is now a flag rather than a return value. It lives here, not beside the console
 * helpers: those sit in the !DS18B20_TEST_HARNESS block, so under the harness
 * this would be compiled away while app.h still declares it. */
uint8_t app_clock_ok(void) {
    return ow_clock_ok;
}
#if defined(OW_FAMILY_F7)
uint8_t app_f7_clock_failure(void) {
    return ow_f7_clock_failure;
}
#endif
#if defined(OW_FAMILY_H7)
uint8_t app_h7_clock_failure(void) {
    return ow_h7_clock_failure;
}
#endif
#endif

void configure_system_clock(void) {
#if defined(OW_FAMILY_F0)
#if (OW_SYSCLK_MHZ) == 48
    // PLL input is HSI/2 = 4MHz; x12 gives 48MHz. Configure the multiplier
    // before enabling the PLL so it locks on a valid clock (per RM0360).
    RCC->CFGR = RCC_CFGR_PLLMUL12;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY))
        ;
    // Flash latency for 48MHz operation (1 wait state)
    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY;
    // Switch system clock to PLL
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
        ;
#elif (OW_SYSCLK_MHZ) == 8
    // Raw HSI: the MCU already runs on the internal 8MHz RC after reset —
    // nothing to configure
#else
#error "Unsupported OW_SYSCLK_MHZ for F0: use 48 (HSI+PLL) or 8 (raw HSI)"
#endif
#elif defined(OW_FAMILY_F3)
/* STM32F3 clock tree, and the reason the supported set is what it is.
 *
 * This family has no HSI16 - only HSI at 8MHz - and PLLSRC (RM0316 9.4.2,
 * the xB/C part) offers exactly two PLL inputs: HSI/2, or HSE/PREDIV. PLLMUL
 * runs 2..16. That fixes the whole reachable set:
 *
 *     4MHz x 16 = 64MHz   <- the HSI ceiling, not a choice
 *     8MHz x  9 = 72MHz   <- the part ceiling, and the only route to it
 *
 * so the two PLL clocks below are the two ends of what the silicon allows, and
 * 72MHz is out of reach from the internal RC. It needs the external oscillator:
 * on the STM32F3-DISCOVERY that is the 8MHz square wave the ST-LINK drives onto
 * OSC_IN, which is why it is read in bypass mode (RCC_CR.HSEBYP) rather than
 * through a crystal oscillator. PREDIV=1 is its reset value, so the 72MHz path
 * writes no CFGR2 at all.
 *
 * APB1 is capped at 36MHz and APB2 runs at full speed (RM0316 3.2.3), so APB1
 * goes to /2 and APB2 stays /1. TIM1 is on APB2: with a prescaler of 1 the
 * timer clock is PCLK2 = SYSCLK rather than the doubled 2 x PCLK a prescaler
 * other than 1 would give, which is what keeps the ow_port 1us-tick invariant
 * and OW_PORT_TIM_PRESCALER at SYSCLK_MHZ - 1 across all three clocks.
 *
 * There is no over-drive sequence here (that is F4-only) and no voltage scale to
 * set: this family has no PWR_CR.VOS field, so the mistake that cost a day on
 * the F446 cannot be made on an F3. Flash is 2 wait states for both PLL clocks
 * (RM0316: 48 < HCLK <= 72MHz) and 0 at the raw 8MHz.
 */
#define OW_F3_PPRE (RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV1)
#if (OW_SYSCLK_MHZ) == 8
    /* Raw HSI: RCC_CFGR.SW = 00 selects HSI undivided after reset, so the part
     * is already running at the requested clock and nothing is configured. The
     * /2 in PLLSRC divides the PLL *input* only, not SYSCLK - which is why this
     * is 8MHz and not 4MHz, the same fact F0's raw-HSI path relies on. */
    _Static_assert((OW_SYSCLK_MHZ) <= 24u,
                   "F3: the raw-HSI path programs 0 flash wait states, valid to 24MHz");
#elif (OW_SYSCLK_MHZ) == 64 || (OW_SYSCLK_MHZ) == 72
#if (OW_SYSCLK_MHZ) == 64
    /* HSI/2 = 4MHz, PLLMUL16 - the highest the internal RC can reach. */
#define OW_F3_PLL_SRC RCC_CFGR_PLLSRC_HSI_DIV2
#define OW_F3_PLL_MUL RCC_CFGR_PLLMUL16
    /* Verify the divider arithmetic rather than trusting the comment: 4 x 16. */
    _Static_assert((8u / 2u) * 16u == (OW_SYSCLK_MHZ),
                   "F3: 64MHz is HSI/2 (4MHz) x PLLMUL16");
#else
    /* HSE undivided (PREDIV = 1, its reset value) x PLLMUL9. PLLSRC is the
     * xB/C one-bit encoding here; the xD/E parts use a two-bit field with a
     * PREDIV1 entry, which is a different register layout and a separate
     * backend. */
#define OW_F3_PLL_SRC RCC_CFGR_PLLSRC_HSE_PREDIV
#define OW_F3_PLL_MUL RCC_CFGR_PLLMUL9
    _Static_assert((OW_HSE_MHZ) / 1u * 9u == (OW_SYSCLK_MHZ),
                   "F3: 72MHz is HSE/PREDIV1 x PLLMUL9; the board oscillator is 8MHz");
    /* Bypass: the ST-LINK drives OSC_IN with a square wave, not a crystal. */
    RCC->CR |= RCC_CR_HSEBYP | RCC_CR_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSERDY);
#endif
    /* Flash: 2 wait states for 48 < HCLK <= 72MHz, prefetch on. No caches on
     * this family (the F4 ICEN/DCEN bits have no counterpart). */
    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY_2;
    /* Configure the multiplier and the APB prescalers before enabling the PLL,
     * so it locks on a valid input (RM0316: PLLSRC is writable only with the
     * PLL disabled). */
    RCC->CFGR = OW_F3_PLL_MUL | OW_F3_PLL_SRC | OW_F3_PPRE;
    RCC->CR |= RCC_CR_PLLON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_PLLRDY);
    /* Switch SYSCLK to the PLL. Left unbounded, as on F4 and F1: with the PLL
     * already locked and selected, this cannot hang. */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
        ;
#else
#error "Unsupported OW_SYSCLK_MHZ for F3: use 8 (raw HSI), 64 (HSI/2 + PLL x16, the HSI ceiling) or 72 (HSE/PREDIV + PLL x9, the part ceiling)"
#endif
#undef OW_F3_PPRE
#elif defined(OW_FAMILY_F4)
/* HSE + PLL, shared by both F4 target clocks.
 *
 * The crystal frequency is a property of the *board* and the target clock of the
 * *application*, so they arrive as separate knobs: OW_HSE_MHZ and
 * OW_SYSCLK_MHZ. Aiming the PLL input at exactly 1MHz - the value ST
 * recommends, mid-window of the 1-2MHz range - makes both dividers fall out:
 *
 *   PLLM = OW_HSE_MHZ        ->  PLL input = 1MHz
 *   PLLN = 2 * SYSCLK        ->  VCO = 2*SYSCLK, and PLLP = 2 divides it back
 *
 * An 8MHz crystal therefore lands on the historical M=8 with N=336 (168MHz),
 * N=168 (84MHz) or N=360 (180MHz) - the 168/336 pair is the configuration the
 * F407DISCOVERY was validated at - while a 25MHz board reaches the F401's 84MHz
 * cap with M=25/N=168. Deriving the dividers beats encoding one crystal per
 * target: the old code hardcoded M=8, so a 25MHz crystal could not reach its cap
 * at all, and the lock wait never ended.
 *
 * A clock the part cannot reach is rejected here rather than at runtime. The
 * per-part ceiling lives in the ow_board.h F4 block (OW_F4_MAX_SYSCLK_MHZ): 180MHz is a
 * real frequency on the F446 and an out-of-spec one on an F407, and the two do
 * not differ by a divisor - they differ by over-drive, flash latency and APB
 * limits, so a build that asked for 180 on an F407 could not be made correct
 * by scaling the PLL down.
 */
#if (OW_SYSCLK_MHZ) > (OW_F4_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this F4 part's ceiling (OW_F4_MAX_SYSCLK_MHZ in the ow_board.h F4 block). 180MHz needs the F446's over-drive; 168 and 84 are the F407/F401 clocks."
#endif

    /* The APB prescalers this backend programs, and the console divisor derived
 * from them, live in app.h (OW_F4_APB1_DIV / OW_F4_APB2_DIV /
 * OW_F4_PCLK*_MHZ / OW_F4_CONSOLE_BRR) so the host suite can assert the value.
 * See the comment there for why a per-clock table in this file was a bug
 * waiting to happen. */

#if (OW_SYSCLK_MHZ) == 168 || (OW_SYSCLK_MHZ) == 84 || (OW_SYSCLK_MHZ) == 180
#define OW_F4_PLLM OW_HSE_MHZ
#define OW_F4_PLLN ((OW_SYSCLK_MHZ) * 2u)

    _Static_assert(OW_F4_PLLM >= 2u && OW_F4_PLLM <= 63u,
                   "F4: PLLM is 5 bits wide (2..63), so a crystal outside that cannot be "
                   "divided down to a 1MHz PLL input - check HSE_MHZ");
    _Static_assert(OW_F4_PLLN <= 511u, "F4: PLLN is 9 bits wide");
    _Static_assert(OW_F4_PLLN >= 100u && OW_F4_PLLN <= 432u,
                   "F4: the VCO must be 100..432MHz (RM0090/RM0368); at a 1MHz PLL input "
                   "the VCO equals PLLN");

/* Start HSE and bring the PLL to lock, returning 0 on either timeout. Q=7 keeps
 * the tree CubeMX-canonical and puts 48MHz on USB at 168MHz; USB is unused here
 * either way. */
#define OW_F4_PLL_START()                                                                    \
    do {                                                                                     \
        RCC->CR |= RCC_CR_HSEON;                                                             \
        OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSERDY);                                      \
        RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSE | (OW_F4_PLLM << RCC_PLLCFGR_PLLM_Pos) |       \
                       (OW_F4_PLLN << RCC_PLLCFGR_PLLN_Pos) | (0u << RCC_PLLCFGR_PLLP_Pos) | \
                       (7u << RCC_PLLCFGR_PLLQ_Pos);                                         \
        RCC->CR |= RCC_CR_PLLON;                                                             \
        OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_PLLRDY);                                      \
    } while (0)

#if (OW_SYSCLK_MHZ) == 180
    OW_F4_PLL_START();
    /* Over-drive (RM0390 §5.4.6), the one thing 180MHz needs that 168 does not.
     * Ordered like ST's own RCC_ClockConfig example: lock the PLL, turn OD on and
     * wait for it, and only then raise the flash latency and switch SYSCLK - the
     * core never runs fast before its wait states and voltage are right.
     *
     * Both waits are bounded and report through the same clock-failure flag as
     * the PLL, because a stuck ODRDY/ODSWRDY is as fatal as an unlocked PLL:
     * without it the 180MHz switch is out of spec. PWR sits on APB1, so its
     * clock has to be enabled before CR can be written at all.
     *
     * This stays in the 180 branch rather than being hoisted into the shared PLL
     * code on purpose: stm32f407xx.h defines none of these four bits (the F407
     * caps at 168 and never needs OD), so a shared version would not compile
     * there. */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    /* PWR_CR.VOS is deliberately not written. RM0390 (Power controller, "Bits
     * 15:14 VOS[1:0]") gives the whole field:
     *
     *   00: Reserved (Scale 3 mode selected)
     *   01: Scale 3 mode
     *   10: Scale 2 mode
     *   11: Scale 1 mode (reset value)
     *
     * The reset value is therefore already Scale 1, which is the scale 180MHz
     * is rated for, and the part was measured coming up that way: PWR_CR read
     * 0x0003C000 with ODEN and ODSWEN both set, i.e. VOS = 0b11.
     *
     * Do not "fix" this by writing PWR_CR_VOS_0. The bit suffix is not a scale
     * selector: _0 sets bit 14, so VOS becomes 0b01, which is Scale 3 - the
     * lowest scale, and the opposite of what is wanted here. The F407's VOS is
     * a single bit where 1 does mean Scale 1, and carrying that reading over to
     * the F446's two-bit field inverts it.
     *
     * RM0390 also constrains any future write: VOS "can be modified only when
     * the PLL is OFF", and "the new value programmed is active only when the
     * PLL is ON", with Scale 3 selected automatically while the PLL is off. So
     * a scale change would have to be written here, before the PLL switch
     * further down - not after it. */
    PWR->CR |= PWR_CR_ODEN;
    OW_CLOCK_WAIT_OR_ABORT(PWR->CSR, PWR_CSR_ODRDY);
    /* Over-drive in the power-saving path; required by the same sequence even
     * though this application never enters a low-power mode. */
    PWR->CR |= PWR_CR_ODSWEN;
    OW_CLOCK_WAIT_OR_ABORT(PWR->CSR, PWR_CSR_ODSWRDY);
    // Flash latency: 5 wait states, the same table row as 168MHz (RM0390): the
    // 180MHz cap moves the voltage-scale-1 limit, not the wait-state count.
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN |
                 FLASH_ACR_LATENCY_5WS;
    // APB1 /4 = 45MHz, APB2 /2 = 90MHz (both at the F446's datasheet limits -
    // different numbers from the F407's 42/84, which is why this is a separate
    // branch rather than a shared block). TIM1 is on APB2: with a prescaler != 1
    // the timer clock is doubled, so TIM1 = 2 * 90 = 180MHz = SYSCLK (the
    // ow_port 1us-tick invariant), which is what keeps
    // OW_PORT_TIM_PRESCALER at SYSCLK_MHZ - 1.
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2)) |
                RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;
#elif (OW_SYSCLK_MHZ) == 168
    OW_F4_PLL_START();
    // Flash latency: 5 wait states for 150 < HCLK <= 168MHz (RM0090). 168MHz is
    // the max without over-drive, so over-drive is not enabled.
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN |
                 FLASH_ACR_LATENCY_5WS;
    // APB1 /4 = 42MHz, APB2 /2 = 84MHz (both at their datasheet limits). TIM1
    // is on APB2: with a prescaler != 1 the timer clock is doubled, so
    // TIM1 = 2 * 84 = 168MHz = SYSCLK (the ow_port 1us-tick invariant).
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2)) |
                RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;
#elif (OW_SYSCLK_MHZ) == 84
    OW_F4_PLL_START();
    // Flash latency: 2 wait states, covering 60 < HCLK <= 90MHz at voltage scale 1
    // (RM0368). 84MHz needs 2, not 1.
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN |
                 FLASH_ACR_LATENCY_2WS;
    // APB1 /2 = 42MHz, APB2 /2 = 42MHz (both at their datasheet limits). TIM1
    // is on APB2: with a prescaler != 1 the timer clock is doubled, so
    // TIM1 = 2 * 42 = 84MHz = SYSCLK (the ow_port 1us-tick invariant).
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2)) |
                RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_PPRE2_DIV2;
#endif
    // Switch system clock to PLL. Left unbounded, as before: with the PLL already
    // locked and selected this cannot hang.
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
        ;
#elif (OW_SYSCLK_MHZ) == 16
    // Raw HSI: the MCU already runs on the internal 16MHz RC after reset -
    // nothing to configure (APB2 stays /1, so TIM1 = HSI = 16MHz)
#elif (OW_SYSCLK_MHZ) == (OW_HSE_MHZ)
    /* Raw HSE: SYSCLK straight off the crystal, no PLL, so the core clock *is* the
     * crystal. Selected only when the requested clock equals it, which is the
     * point: asking for 8MHz on a 25MHz board used to compile and run with every
     * 1-Wire timing scaled by 3.125, silently. */
    _Static_assert((OW_SYSCLK_MHZ) <= 30u,
                   "F4: the raw-HSE path programs 0 flash wait states, valid to 30MHz");
    RCC->CR |= RCC_CR_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSERDY);
    // Flash latency: 0 wait states (<= 30MHz); caches on for deterministic timing.
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    // APB1/APB2 stay /1, so TIM1 = SYSCLK = HSE.
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSE;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSE)
        ;
#else
#error "Unsupported OW_SYSCLK_MHZ for F4: use 168 or 84 (HSE+PLL, crystal via HSE_MHZ), 180 on an F446 (HSE+PLL+over-drive), 16 (raw HSI), or a value equal to HSE_MHZ (raw HSE)"
#endif
#elif defined(OW_FAMILY_G0)
#if (OW_SYSCLK_MHZ) == 64
    // HSI16 is on and stable right after reset. PLL source must be selected
    // explicitly: on this family PLLSRC=00 means "no clock sent to the PLL",
    // HSI16 encodes as 10 (RCC_PLLCFGR_PLLSRC_HSI). M(=1) xN(=8) R(=2) then
    // gives 64MHz; PLLREN enables the PLLR output the SYSCLK mux uses.
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI | RCC_PLLCFGR_PLLN_3 |
                   RCC_PLLCFGR_PLLR_0 | RCC_PLLCFGR_PLLREN;
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY))
        ;
    // Flash latency: 2 wait states above 48MHz (RM0444)
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_1;
    // Switch system clock to PLLRCLK
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLLRCLK;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLLRCLK)
        ;
#elif (OW_SYSCLK_MHZ) == 16
    // Raw HSI16: the MCU already runs on the internal 16MHz RC after reset —
    // nothing to configure
#else
#error "Unsupported OW_SYSCLK_MHZ for G0: use 64 (HSI16+PLL) or 16 (raw HSI16)"
#endif
#elif defined(OW_FAMILY_G4)
/* STM32G4 clock tree (RM0440 §7): HSE + PLL to 170MHz, or raw HSI16.
 *
 *   HSE / M(=2)            = 4MHz PLL input (mid-window of 2.66..16MHz)
 *   4MHz x N(=85)          = 340MHz VCO (inside 64..344MHz)
 *   340MHz / R(=2)         = 170MHz SYSCLK
 *
 * M and N fall out of OW_HSE_MHZ and OW_SYSCLK_MHZ the same way the F4
 * dividers do: M = HSE/2 aims the PLL input at exactly 4MHz (mid-window of
 * the 2.66..16MHz range), N = SYSCLK/2 with the R divider at 2 puts the VCO
 * at 2*SYSCLK. A board with a different crystal keeps working by changing
 * HSE_MHZ alone, as long as it divides by 2 (static-asserted below). A clock
 * the part cannot reach is rejected against OW_G4_MAX_SYSCLK_MHZ
 * (the ow_mcu.h G4 section).
 *
 * APB1/APB2 stay /1 at both clocks (every peripheral here is within its
 * limit at full speed), so TIM1 = PCLK2 = SYSCLK directly - no x2 doubling
 * (the ow_port 1us-tick invariant), which is what keeps
 * OW_PORT_TIM_PRESCALER at SYSCLK_MHZ - 1.
 *
 * Voltage scaling is selected explicitly, and this is the step the first
 * bring-up missed. The G4 has three ranges, not two: Range 1 tops out at
 * 150MHz, and 170MHz needs Range 1 Boost (PWR_CR1.VOS = 00). The reset value
 * is Range 1, so skipping this runs 170MHz out of spec - and the symptom is
 * exactly what an out-of-spec core gives: garbage on the console and a dead
 * debug port, while the 16MHz HSI build next to it works fine. PWR sits on
 * APB1, so its clock is enabled first; VOS is written with the PLL still
 * off (RM0440: the scale can only change then), and the VOSF wait is bounded
 * like every other wait that can never end.
 *
 * Flash latency is programmed before the switch so the core never runs fast
 * without its wait states. 8 is conservative by a row on purpose: excess
 * wait states cost flash fetch cycles only, while too few hardfault the
 * switch - and the 170MHz hardware matrix, not this comment, is the proof.
 */
#if (OW_SYSCLK_MHZ) > (OW_G4_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this G4 part's ceiling (OW_G4_MAX_SYSCLK_MHZ in the ow_board.h G4 block). 170MHz is the G474 cap."
#endif

#define OW_G4_PLLM (((OW_HSE_MHZ) / 4u) - 1u)
#define OW_G4_PLLN ((OW_SYSCLK_MHZ) / 2u)

    _Static_assert((OW_HSE_MHZ) % 4u == 0u,
                   "G4: PLLM field = HSE/4 - 1 for a 4MHz PLL input, so HSE must divide by 4");
    _Static_assert(OW_G4_PLLM <= 15u,
                   "G4: PLLM is 4 bits wide (0..15) - check HSE_MHZ");
    _Static_assert(OW_G4_PLLN >= 8u && OW_G4_PLLN <= 127u,
                   "G4: PLLN is 7 bits wide (8..127)");
    _Static_assert((OW_SYSCLK_MHZ) % 2u == 0u,
                   "G4: PLLN is SYSCLK/2 with the R divider at 2, so the clock must divide by 2");

#if (OW_SYSCLK_MHZ) == 170
    RCC->CR |= RCC_CR_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSERDY);
    /* Range 1 Boost before the PLL starts (see above): PWR clock on first,
     * VOS = 00, then wait out the transition. */
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    PWR->CR1 &= (uint32_t)~PWR_CR1_VOS;
    {
        uint32_t vos_guard = OW_CLOCK_FLAG_TIMEOUT;
        while (vos_guard && (PWR->SR2 & PWR_SR2_VOSF))
            vos_guard--;
        if (PWR->SR2 & PWR_SR2_VOSF) {
            ow_clock_ok = 0u;
            return;
        }
    }
    /* PLLSRC uses the ST selection value (HSE = both bits, HSI16 = bit 1 -
     * the odd-looking encoding both stm32g474xx.h and the Cube HAL agree on),
     * PLLM/PLLN from above, R/2 kept at reset with PLLREN selecting it. */
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSE | (OW_G4_PLLM << RCC_PLLCFGR_PLLM_Pos) |
                   (OW_G4_PLLN << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLREN;
    RCC->CR |= RCC_CR_PLLON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_PLLRDY);
    // Flash latency: 8 wait states + prefetch + caches, before the switch.
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN |
                 FLASH_ACR_LATENCY_8WS;
    // Switch system clock to PLLRCLK. Left unbounded, as on F4: with the PLL
    // already locked and selected this cannot hang. (G4 SW encoding is
    // 1=HSI16, 2=HSE, 3=PLL - not the F1/F4 0/1/2.)
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
        ;
#elif (OW_SYSCLK_MHZ) == 16
    // Raw HSI16: the MCU already runs on the internal 16MHz RC after reset -
    // nothing to configure (APB stays /1, so TIM1 = HSI16 = 16MHz)
#else
#error "Unsupported OW_SYSCLK_MHZ for G4: use 170 (HSE+PLL, crystal via HSE_MHZ) or 16 (raw HSI16)"
#endif
#undef OW_G4_PLLM
#undef OW_G4_PLLN
#elif defined(OW_FAMILY_L4)
/* STM32L4 clock tree (RM0351): HSI16 + PLL to 80MHz, or raw HSI16 at 16MHz.
 *
 *   HSI16 (16MHz) / M(=1)   = 16MHz PLL input (4..16MHz window)
 *   16MHz x N(=10)          = 160MHz VCO (64..344MHz)
 *   160MHz / R(=2)          = 80MHz SYSCLK
 *
 * The NUCLEO-L476RG has no HSE crystal populated, so there is deliberately no
 * crystal path here: both clocks are internal.  The reset clock is MSI at
 * 4MHz, which is why even the 16MHz mode has to turn HSI16 on, wait for
 * HSIRDY and switch SW to HSI16.  80MHz additionally needs voltage Range 1
 * (VOS = 01; the reset value is Range 2) and 4 flash wait states before the
 * switch.  AHB/APB stay /1 at both clocks, so TIM1 = PCLK2 = SYSCLK and the
 * shared core's PSC = SYSCLK_MHZ - 1 is the 1us tick.
 *
 * HSI16 is internal and always starts, but every wait is bounded anyway: the
 * same discipline as the HSE/PLL families means a misconfigured tree stops
 * with a readable reason instead of hanging.
 */
#if (OW_SYSCLK_MHZ) > (OW_L4_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this L4 part's ceiling (OW_L4_MAX_SYSCLK_MHZ in the ow_board.h L4 block). 80MHz is the L476 Range-1 cap."
#endif
#if (OW_SYSCLK_MHZ) == 80
    /* PWR is on APB1: gate it before CR1 is writable, then raise Range 1 and
     * wait out the regulator transition. */
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_VOS) | PWR_CR1_VOS_0;
    {
        uint32_t vos_guard = OW_CLOCK_FLAG_TIMEOUT;
        while (vos_guard && (PWR->SR2 & PWR_SR2_VOSF))
            vos_guard--;
        if (PWR->SR2 & PWR_SR2_VOSF) {
            ow_clock_ok = 0u;
            return;
        }
    }
    /* HSI16 on and stable before the PLL locks on it. */
    RCC->CR |= RCC_CR_HSION;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSIRDY);
    /* PLL is off after reset, so PLLCFGR is writable. Source HSI16 (10b),
     * M = 1 (field 0), N = 10, R = 2 (field 0) with PLLREN selecting PLLR. */
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI | (0u << RCC_PLLCFGR_PLLM_Pos) |
                   (10u << RCC_PLLCFGR_PLLN_Pos) | (0u << RCC_PLLCFGR_PLLR_Pos) |
                   RCC_PLLCFGR_PLLREN;
    RCC->CR |= RCC_CR_PLLON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_PLLRDY);
    // Flash latency: 4 wait states + prefetch, before the switch.
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_4WS;
    // Switch SYSCLK to PLLRCLK. With the PLL locked and selected this cannot
    // hang; left unbounded like the other PLL families.
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
        ;
    // MSI is no longer needed.
    RCC->CR &= (uint32_t)~RCC_CR_MSION;
#elif (OW_SYSCLK_MHZ) == 16
    /* Raw HSI16: the reset clock is MSI, so switch explicitly. 0 wait states
     * is valid to 26MHz at every voltage range (RM0351); prefetch on. */
    RCC->CR |= RCC_CR_HSION;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSIRDY);
    FLASH->ACR = FLASH_ACR_PRFTEN;
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI)
        ;
    RCC->CR &= (uint32_t)~RCC_CR_MSION;
#else
#error "Unsupported OW_SYSCLK_MHZ for L4: use 80 (HSI16+PLL) or 16 (raw HSI16)"
#endif
#elif defined(OW_FAMILY_C5)
/* STM32C5 clock tree: HSE -> PSI at 144MHz, the 48MHz HSIDIV3 reset point,
 * or the 8MHz crystal straight to SYSCLK. All three leave the AHB/APB
 * prescalers at their reset /1, so TIM1 = PCLK2 = SYSCLK directly, which is
 * what keeps the ow_port 1us-tick invariant and OW_PORT_TIM_PRESCALER at
 * SYSCLK_MHZ - 1. */
#if (OW_SYSCLK_MHZ) > (OW_C5_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this C5 part's ceiling (OW_C5_MAX_SYSCLK_MHZ in ow_board.h). 144MHz is the C552 cap."
#endif
#if (OW_SYSCLK_MHZ) == 144
    /* HSE -> PSI 144MHz, the vendor-recommended path. PSI source is the 8MHz
     * crystal, PSI reference is 8MHz and the PSI output is 144MHz. */
    RCC->CR1 |= RCC_CR1_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR1, RCC_CR1_HSERDY);
    RCC->CR2 = (RCC->CR2 & ~(RCC_CR2_PSIREFSRC | RCC_CR2_PSIREF | RCC_CR2_PSIFREQ)) |
               RCC_CR2_PSIREF_0 | RCC_CR2_PSIFREQ_0; // HSE, 8MHz, 144MHz
    RCC->CR1 |= RCC_CR1_PSISON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR1, RCC_CR1_PSISRDY);
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_4;
    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW) | RCC_CFGR1_SW; // PSIS = 11
    while ((RCC->CFGR1 & RCC_CFGR1_SWS) != RCC_CFGR1_SWS)
        ;
#elif (OW_SYSCLK_MHZ) == 48
    /* HSIDIV3 is the reset source (48MHz). Keep it selected; the reset flash
     * latency (3 WS) is safe at this clock. */
    RCC->CFGR1 &= (uint32_t)~RCC_CFGR1_SW;
    while ((RCC->CFGR1 & RCC_CFGR1_SWS) != 0u)
        ;
#elif (OW_SYSCLK_MHZ) == (OW_HSE_MHZ)
    /* Raw HSE: the board crystal straight to SYSCLK, no PLL or PSI. At 8MHz
     * zero flash wait states are enough. */
    RCC->CR1 |= RCC_CR1_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR1, RCC_CR1_HSERDY);
    FLASH->ACR &= (uint32_t)~FLASH_ACR_LATENCY;
    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW) | RCC_CFGR1_SW_1; // HSE = 10
    while ((RCC->CFGR1 & RCC_CFGR1_SWS) != RCC_CFGR1_SWS_1)
        ;
#else
#error "Unsupported OW_SYSCLK_MHZ for C5: use 48 (HSIDIV3), 144 (HSE->PSI) or a value equal to HSE_MHZ (raw HSE)"
#endif
#elif defined(OW_FAMILY_U5)
/* STM32U5 clock tree: 160MHz HSE25+PLL1 (the default) or 16MHz HSI16.
 * Both leave the AHB/APB prescalers at their reset /1,
 * so TIM1 = PCLK2 = SYSCLK directly, which is what keeps the ow_port 1us-tick
 * invariant and OW_PORT_TIM_PRESCALER at SYSCLK_MHZ - 1.
 *
 * 160MHz: the 25MHz crystal feeds PLL1 through M = 5 (5MHz input, the 4..8MHz
 * RGE window), N = 64 (320MHz VCO, inside the 128..544MHz wide range) and
 * R = 2.  SYSCLK is taken from PLL1R, not PLL1P: on this family the SW = 11
 * mux selects the R output, and enabling only PLL1P would leave SWS at MSI.
 * The part needs VOS range 1 and the EPOD
 * booster: VOS1 and BOOSTEN are raised, and the bounded waits stop the boot
 * rather than run the 1-Wire timings on the wrong clock.  PLL1MBOOST is DIV2
 * (12.5MHz EPOD input).  Flash latency is 4 WS (128 < HCLK <= 160 at 1.2V).
 *
 * 16MHz HSI16: the reset clock is MSI 4MHz, so HSI16 is started and selected
 * explicitly.  At the reset voltage range (VOS4, 0.9V) the flash needs 1 WS
 * for 8 < HCLK <= 16 (STM32CubeU5 HAL RCC Table 1); 0 WS is valid only to
 * 8MHz.
 *
 * MSI 4MHz is the reset clock and only the failure state: a bounded wait that
 * never completes leaves the tree there, so app_init() reports the error on
 * the 4MHz console divisor and stops.  A 4MHz build is not supported (the
 * polled read path returns CRC failures at that clock). */
#if (OW_SYSCLK_MHZ) > (OW_U5_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this U5 part's ceiling (OW_U5_MAX_SYSCLK_MHZ in ow_board.h). 160MHz is the U585 cap."
#endif
#if (OW_SYSCLK_MHZ) == 160
#define OW_U5_PLL_INPUT_MHZ 5u
#define OW_U5_PLLM ((OW_HSE_MHZ) / OW_U5_PLL_INPUT_MHZ)
#define OW_U5_PLLN 64u
#define OW_U5_PLLR 2u
#define OW_U5_PLLMBOOST_DIV2 1u /* PLL1MBOOST encoding: 0=DIV1, 1=DIV2, ... */
    _Static_assert((OW_HSE_MHZ) == 25u,
                   "U5: the 160MHz path is pinned to the 25MHz crystal (M = HSE/5)");
    _Static_assert((OW_HSE_MHZ) % OW_U5_PLL_INPUT_MHZ == 0u,
                   "U5: the PLL input is HSE/5 = 5MHz by design");
    _Static_assert(OW_U5_PLLM >= 1u && OW_U5_PLLM <= 16u,
                   "U5: PLL1M is 4 bits (1..16)");
    _Static_assert((OW_U5_PLL_INPUT_MHZ)*OW_U5_PLLN / OW_U5_PLLR == (OW_SYSCLK_MHZ),
                   "U5: HSE/5 x 64 / 2 must land on the requested 160MHz");
    /* PWR is on AHB3 on this family; VOSR is not writable until its clock is
     * gated on.  Read back so the peripheral sees the clock before the write. */
    RCC->AHB3ENR |= RCC_AHB3ENR_PWREN;
    (void)RCC->AHB3ENR;
    /* VOS range 1 (VOS = 11) before raising the clock. */
    PWR->VOSR = (PWR->VOSR & ~PWR_VOSR_VOS) | PWR_VOSR_VOS;
    OW_CLOCK_WAIT_OR_ABORT(PWR->VOSR, PWR_VOSR_VOSRDY);
    /* 4 WS + prefetch in one write, before the clock moves. */
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_4WS;
    /* HSE on and stable before the PLL locks on it. */
    RCC->CR |= RCC_CR_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSERDY);
    /* PLL1 is off after reset: source HSE, 4..8MHz input window, M = 5,
     * EPOD divider DIV2, R output enabled (SYSCLK = PLL1R on U5). */
    RCC->PLL1CFGR = RCC_PLL1CFGR_PLL1SRC | RCC_PLL1CFGR_PLL1RGE_1 |
                    ((OW_U5_PLLM - 1u) << RCC_PLL1CFGR_PLL1M_Pos) |
                    (OW_U5_PLLMBOOST_DIV2 << RCC_PLL1CFGR_PLL1MBOOST_Pos) |
                    RCC_PLL1CFGR_PLL1REN;
    RCC->PLL1DIVR = ((OW_U5_PLLN - 1u) << RCC_PLL1DIVR_PLL1N_Pos) |
                    ((OW_U5_PLLR - 1u) << RCC_PLL1DIVR_PLL1R_Pos);
    RCC->CR |= RCC_CR_PLL1ON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_PLL1RDY);
    /* EPOD booster is required at 160MHz. */
    PWR->VOSR |= PWR_VOSR_BOOSTEN;
    OW_CLOCK_WAIT_OR_ABORT(PWR->VOSR, PWR_VOSR_BOOSTRDY);
    /* Switch SYSCLK to PLL1 (SW = 11). */
    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW) | RCC_CFGR1_SW;
    while ((RCC->CFGR1 & RCC_CFGR1_SWS) != RCC_CFGR1_SWS)
        ;
#elif (OW_SYSCLK_MHZ) == 16
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_1WS;
    RCC->CR |= RCC_CR_HSION;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSIRDY);
    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW) | RCC_CFGR1_SW_0; // HSI16 = 01
    while ((RCC->CFGR1 & RCC_CFGR1_SWS) != RCC_CFGR1_SWS_0)
        ;
#else
#error "Unsupported OW_SYSCLK_MHZ for U5: use 160 (HSE25+PLL1) or 16 (HSI16)"
#endif
#elif defined(OW_FAMILY_H5)
/* STM32H5 clock tree: raw HSI (the bring-up clock), raw HSE, or HSE + PLL1 at
 * the part ceiling.  All three leave the AHB/APB prescalers at their reset /1,
 * so TIM1 = PCLK2 = SYSCLK directly, which is what keeps the ow_port 1us-tick
 * invariant and OW_PORT_TIM_PRESCALER at SYSCLK_MHZ - 1.
 *
 * 64MHz raw HSI: HSI runs at 64MHz but reset divides it to 32MHz
 * (HSIDIV=/2), so the only write is the divider to /1 - no oscillator to
 * start, no PLL to lock, no clock switch, and therefore no wait that can hang
 * and no failure flag.  Flash latency is programmed before raising the clock:
 * 3 WS covers 64MHz in every voltage range (VOS3 tops at 80MHz with 3WS), so
 * this holds whatever the reset VOS is; prefetch is required with any WS > 0.
 *
 * The two crystal clocks are the first paths on this family that can fail, so
 * they go through the same bounded waits and ow_clock_ok flag the F4/G4 paths
 * use.  A wrong OW_HSE_MHZ is not a compile error - the oscillator simply never
 * reports ready - so the HSE and PLL waits are bounded and app_init() stops
 * with the reason rather than running on a clock its timings were not built
 * for. */
#if (OW_SYSCLK_MHZ) > (OW_H5_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this H5 part's ceiling (OW_H5_MAX_SYSCLK_MHZ in the ow_board.h H5 block). 250MHz is the H503 cap."
#endif
#if (OW_SYSCLK_MHZ) == 64
    /* raw HSI, as above */
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_3WS;
    RCC->CR &= (uint32_t)~RCC_CR_HSIDIV;
#elif (OW_SYSCLK_MHZ) == 250
    /* 250MHz, the H503 ceiling, from the board crystal.
     *
     * The PLL input is aimed at exactly 4MHz (the lower half of the 4..8MHz HSE
     * input window, RGE = 01) by dividing the crystal: M = HSE/4.  With the
     * input pinned at 4MHz the VCO multiplier and output divider are pinned too
     * - N = 125 gives a 500MHz VCO (inside the 192..836MHz wide range,
     * VCOSEL = 0) and P = 2 halves it to 250.  SYSCLK is taken from PLL1P, the
     * P output (the SYS mux source), so P is the divider that matters, not R/Q.
     *
     * 250MHz needs voltage range 0 (VOS0, 1.2V; the range-1 ceiling is 180MHz)
     * and 5 flash wait states (ST RCC HAL Table 1: 190 < HCLK <= 250).  VOS0
     * and the wait states are raised before the clock so the part is briefly
     * over-provisioned rather than under.  PWR is in the always-on domain on
     * this family (no RCC enable bit), so VOSCR is writable with no clock gate. */
#define OW_H5_PLL_INPUT_MHZ 4u
#define OW_H5_PLLM ((OW_HSE_MHZ) / OW_H5_PLL_INPUT_MHZ)
#define OW_H5_PLLN 125u
#define OW_H5_PLLP 2u
    _Static_assert((OW_HSE_MHZ) % OW_H5_PLL_INPUT_MHZ == 0u,
                   "H5: the PLL input is HSE/4 = 4MHz by design, so the crystal must divide by 4");
    _Static_assert(OW_H5_PLLM >= 1u && OW_H5_PLLM <= 63u, "H5: PLL1M is 6 bits (1..63)");
    _Static_assert((OW_H5_PLL_INPUT_MHZ)*OW_H5_PLLN / OW_H5_PLLP == (OW_SYSCLK_MHZ),
                   "H5: HSE/M x 125 / 2 must land on the requested 250MHz (M = HSE/4)");
    // VOS0 (VOS = 11 -> PWR_VOSCR_VOS), then wait for the regulator
    PWR->VOSCR = (PWR->VOSCR & ~PWR_VOSCR_VOS) | PWR_VOSCR_VOS;
    OW_CLOCK_WAIT_OR_ABORT(PWR->VOSSR, PWR_VOSSR_VOSRDY);
    // 5 wait states + prefetch in one write, before the clock moves
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_5WS;
    // HSE on and stable before the PLL locks on it
    RCC->CR |= RCC_CR_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSERDY);
    // PLL1 is off after reset and has not been started, so its dividers are
    // writable now (RM0481: PLL1CFGR/PLL1DIVR only when PLL1ON = 0).  Source
    // is HSE (PLL1SRC = 11), input range RGE = 01 for 4..8MHz, wide VCO, and
    // the P output enabled because that is the one the SYSCLK mux selects.
    RCC->PLL1CFGR = RCC_PLL1CFGR_PLL1SRC | RCC_PLL1CFGR_PLL1RGE_1 |
                    ((OW_H5_PLLM) << RCC_PLL1CFGR_PLL1M_Pos) | RCC_PLL1CFGR_PLL1PEN;
    RCC->PLL1DIVR = ((OW_H5_PLLN - 1u) << RCC_PLL1DIVR_PLL1N_Pos) |
                    ((OW_H5_PLLP - 1u) << RCC_PLL1DIVR_PLL1P_Pos);
    RCC->CR |= RCC_CR_PLL1ON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_PLL1RDY);
    // Switch SYSCLK to PLL1 (SW = 11).  Left unbounded, as on F4/G4: with the
    // PLL already locked and selected this cannot hang.
    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW) | RCC_CFGR1_SW;
    while ((RCC->CFGR1 & RCC_CFGR1_SWS) != RCC_CFGR1_SWS)
        ;
#elif (OW_SYSCLK_MHZ) == (OW_HSE_MHZ)
    /* Raw HSE: SYSCLK straight off the crystal, no PLL.  Selected only when the
     * requested clock equals the crystal, like F4/G4, so a mismatch is a build
     * error rather than every 1-Wire timing scaled by an unknown factor.  8MHz
     * is 0 wait states in every voltage range, so the flash is left at reset
     * 0 WS (prefetch on). */
    _Static_assert((OW_SYSCLK_MHZ) <= 16u,
                   "H5: the raw-HSE path programs 0 flash wait states, valid to 16MHz");
    FLASH->ACR = FLASH_ACR_PRFTEN;
    RCC->CR |= RCC_CR_HSEON;
    OW_CLOCK_WAIT_OR_ABORT(RCC->CR, RCC_CR_HSERDY);
    RCC->CFGR1 = (RCC->CFGR1 & ~RCC_CFGR1_SW) | RCC_CFGR1_SW_1; // HSE = 10
    while ((RCC->CFGR1 & RCC_CFGR1_SWS) != RCC_CFGR1_SWS_1)
        ;
#else
#error "Unsupported OW_SYSCLK_MHZ for H5: use 64 (raw HSI), 250 (HSE+PLL) or a value equal to HSE_MHZ (raw HSE)"
#endif
#elif defined(OW_FAMILY_H7)
/* H7 startup, deliberately ordered from reset state rather than relying on
 * debugger/previous-firmware power configuration:
 *
 *  1. Confirm a supported H743 Rev V device. HCLK=240MHz needs VOS0,
 *     which is only available on Rev V; older revisions must not run it.
 *  2. Select the board's LDO supply in PWR_CR3 and wait for ACTVOSRDY. At
 *     power-on SCUEN is set and ACTVOSRDY is clear (limited Run* mode); VOS
 *     writes before supply configuration are not valid.
 *  3. Request VOS1 and wait for ACTVOSRDY, then enable the Rev V VOS0
 *     overdrive through SYSCFG.PWRCR.ODEN and wait for ACTVOSRDY again.
 *  4. Set the bus clocks. In 240/240 mode SYSCLK=HCLK=TIM1=240MHz. In
 *     480/240 mode SYSCLK/core=480MHz, HPRE=/2 gives HCLK=240MHz, and APB2
 *     /2 plus timer x2 gives TIM1=240MHz. APB1/2/3/4 are 120MHz in both.
 *  5. Raise Flash latency, start HSE and PLL1, then switch SYSCLK to PLL1P.
 *
 * PLL1: HSE/5 = 5MHz input, N=96 gives a 480MHz wide-range VCO. P=2 selects
 * 240MHz SYSCLK or P=1 selects 480MHz SYSCLK. Flash latency is four wait
 * states for HCLK=240MHz in Rev V VOS0. D-cache stays off because SRAM1
 * buffers are shared with DMA and this backend has no cache maintenance hooks.
 * HSE and PLL waits are bounded and report their stage. */
#if (OW_SYSCLK_MHZ) > (OW_H7_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this H7 core ceiling (OW_H7_MAX_SYSCLK_MHZ in the ow_board.h H7 block). 480MHz requires Rev V VOS0."
#endif
#if (OW_TIM1_MHZ) > (OW_H7_MAX_TIM1_MHZ)
#error "OW_TIM1_MHZ exceeds the H7 1-Wire timer ceiling (OW_H7_MAX_TIM1_MHZ)."
#endif
#if (OW_SYSCLK_MHZ) == 240 && (OW_TIM1_MHZ) == 240
#define OW_H7_PLL_INPUT_MHZ 5u
#define OW_H7_PLLM ((OW_HSE_MHZ) / OW_H7_PLL_INPUT_MHZ)
#define OW_H7_PLLN 96u
#define OW_H7_PLLP 2u
#define OW_H7_HPRE RCC_D1CFGR_HPRE_DIV1
#elif (OW_SYSCLK_MHZ) == 480 && (OW_TIM1_MHZ) == 240
#define OW_H7_PLL_INPUT_MHZ 5u
#define OW_H7_PLLM ((OW_HSE_MHZ) / OW_H7_PLL_INPUT_MHZ)
#define OW_H7_PLLN 96u
#define OW_H7_PLLP 1u
#define OW_H7_HPRE RCC_D1CFGR_HPRE_DIV2
#elif (OW_SYSCLK_MHZ) == 64 && (OW_TIM1_MHZ) == 64
#define OW_H7_HSI_CLOCK 1
#else
#error "Unsupported H7 clocks: use SYSCLK/TIM1=240/240, 480/240, or raw HSI 64/64 MHz"
#endif
#if (OW_SYSCLK_MHZ) != 64
    _Static_assert((OW_HSE_MHZ) % OW_H7_PLL_INPUT_MHZ == 0u,
                   "H7: the PLL input is HSE/5 = 5MHz by design, so the crystal must divide by 5");
    _Static_assert(OW_H7_PLLM >= 1u && OW_H7_PLLM <= 63u, "H7: PLL1M is 6 bits (1..63)");
    _Static_assert((OW_HSE_MHZ) / OW_H7_PLLM == OW_H7_PLL_INPUT_MHZ,
                   "H7: the PLL input is HSE/M = 5MHz by design");
    _Static_assert(OW_H7_PLL_INPUT_MHZ * OW_H7_PLLN / OW_H7_PLLP == (OW_SYSCLK_MHZ),
                   "H7: HSE/M x 96 / P must land on the requested SYSCLK (M = HSE/5)");

    ow_clock_ok = 1u;
    ow_h7_clock_failure = OW_H7_CLOCK_FAIL_NONE;

    /* 240MHz HCLK requires VOS0 on H743, available only on Rev V.
     * DBGMCU_IDCODE is common to H743 (DEV_ID=0x450); REV_ID=0x2003 is
     * Rev V. Reject other revisions rather than running out of spec. */
    if ((DBGMCU->IDCODE & DBGMCU_IDCODE_DEV_ID) != 0x450u ||
        (DBGMCU->IDCODE & DBGMCU_IDCODE_REV_ID) != (0x2003u << DBGMCU_IDCODE_REV_ID_Pos)) {
        ow_h7_clock_failure = OW_H7_CLOCK_FAIL_DEVICE_REVISION;
        ow_clock_ok = 0u;
        return;
    }

    /* Configure LDO supply just as HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY):
     * clear the update-enable and bypass bits, retain LDOEN, then wait for
     * ACTVOSRDY before touching the voltage scale. If supply configuration
     * was already locked, accept only the same LDO selection. */
    const uint32_t supply_mask = PWR_CR3_SCUEN | PWR_CR3_LDOEN | PWR_CR3_BYPASS;
    if (PWR->CR3 & PWR_CR3_SCUEN) {
        PWR->CR3 = (PWR->CR3 & ~supply_mask) | PWR_CR3_LDOEN;
    } else if ((PWR->CR3 & (PWR_CR3_LDOEN | PWR_CR3_BYPASS)) != PWR_CR3_LDOEN) {
        ow_h7_clock_failure = OW_H7_CLOCK_FAIL_SUPPLY_CONFIG;
        ow_clock_ok = 0u;
        return;
    }
    OW_CLOCK_WAIT_OR_ABORT_EX(PWR->CSR1, PWR_CSR1_ACTVOSRDY, ow_h7_clock_failure = OW_H7_CLOCK_FAIL_SUPPLY_READY;);

    /* SYSCFG is needed for the Rev V VOS0 transition. Enable it before
     * touching ODEN. If a system reset retained ODEN, return through VOS1
     * first; this makes the startup sequence safe to repeat. */
    RCC->APB4ENR |= RCC_APB4ENR_SYSCFGEN;
    (void)RCC->APB4ENR;
    if (SYSCFG->PWRCR & SYSCFG_PWRCR_ODEN) {
        SYSCFG->PWRCR &= ~SYSCFG_PWRCR_ODEN;
        OW_CLOCK_WAIT_OR_ABORT_EX(PWR->CSR1, PWR_CSR1_ACTVOSRDY, ow_h7_clock_failure = OW_H7_CLOCK_FAIL_VOS1_READY;);
    }

    /* H743 Rev V VOS0 entry must pass through VOS1 first. */
    PWR->D3CR = (PWR->D3CR & ~PWR_D3CR_VOS) | PWR_D3CR_VOS_1 | PWR_D3CR_VOS_0;
    OW_CLOCK_WAIT_OR_ABORT_EX(PWR->CSR1, PWR_CSR1_ACTVOSRDY, ow_h7_clock_failure = OW_H7_CLOCK_FAIL_VOS1_READY;);
    SYSCFG->PWRCR |= SYSCFG_PWRCR_ODEN;
    OW_CLOCK_WAIT_OR_ABORT_EX(PWR->CSR1, PWR_CSR1_ACTVOSRDY, ow_h7_clock_failure = OW_H7_CLOCK_FAIL_VOS0_READY;);

    // 4 wait states for VOS0, HCLK = 240MHz (H743 Rev V data sheet).
    FLASH->ACR = FLASH_ACR_LATENCY_4WS;
    // D1CPRE=/1; HCLK is /1 at SYSCLK=240 or /2 at SYSCLK=480.
    RCC->D1CFGR = (RCC->D1CFGR & ~(RCC_D1CFGR_D1CPRE | RCC_D1CFGR_HPRE |
                                   RCC_D1CFGR_D1PPRE)) |
                  RCC_D1CFGR_D1CPRE_DIV1 | OW_H7_HPRE |
                  RCC_D1CFGR_D1PPRE_DIV2;
    RCC->D2CFGR = (RCC->D2CFGR & ~(RCC_D2CFGR_D2PPRE1 | RCC_D2CFGR_D2PPRE2)) |
                  RCC_D2CFGR_D2PPRE1_DIV2 | RCC_D2CFGR_D2PPRE2_DIV2;
    RCC->D3CFGR = (RCC->D3CFGR & ~RCC_D3CFGR_D3PPRE) | RCC_D3CFGR_D3PPRE_DIV2;
    // HSE on and stable before the PLL locks on it
    RCC->CR |= RCC_CR_HSEON;
    OW_CLOCK_WAIT_OR_ABORT_EX(RCC->CR, RCC_CR_HSERDY, ow_h7_clock_failure = OW_H7_CLOCK_FAIL_HSE_READY;);
    // PLL1 is off after reset and has not been started, so its dividers are
    // writable now (RM0433: PLLCKSELR/PLLCFGR/PLL1DIVR only when PLL1ON = 0).
    // Source is HSE, input range RGE = 10 (4..8MHz, RGE_2 - the encoding
    // differs from H5, where 4..8MHz is RGE_1), wide VCO (VCOSEL = 0),
    // and the P output enabled because that is the one the SYSCLK mux selects.
    RCC->PLLCKSELR = (RCC->PLLCKSELR & ~(RCC_PLLCKSELR_PLLSRC | RCC_PLLCKSELR_DIVM1)) |
                     RCC_PLLCKSELR_PLLSRC_HSE | ((OW_H7_PLLM) << RCC_PLLCKSELR_DIVM1_Pos);
    RCC->PLLCFGR = RCC_PLLCFGR_PLL1RGE_2 | RCC_PLLCFGR_DIVP1EN;
    RCC->PLL1DIVR = ((OW_H7_PLLN - 1u) << RCC_PLL1DIVR_N1_Pos) |
                    ((OW_H7_PLLP - 1u) << RCC_PLL1DIVR_P1_Pos);
    RCC->CR |= RCC_CR_PLL1ON;
    OW_CLOCK_WAIT_OR_ABORT_EX(RCC->CR, RCC_CR_PLL1RDY, ow_h7_clock_failure = OW_H7_CLOCK_FAIL_PLL1_READY;);
    // Switch SYSCLK to PLL1 (SW = 011), with a bounded status wait.
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL1;
    if (!ow_wait_mask(&RCC->CFGR, RCC_CFGR_SWS_Msk, RCC_CFGR_SWS_PLL1)) {
        ow_h7_clock_failure = OW_H7_CLOCK_FAIL_SYSCLK_SWITCH;
        ow_clock_ok = 0u;
        return;
    }
    SystemCoreClockUpdate();
    if (!onewire_clock_ok(SystemCoreClock / 1000000u) ||
        (SystemD2Clock / 1000000u) != (OW_TIM1_MHZ)) {
        ow_h7_clock_failure = OW_H7_CLOCK_FAIL_CLOCK_RATE;
        ow_clock_ok = 0u;
        return;
    }
#elif defined(OW_H7_HSI_CLOCK)
    /* Raw HSI: the bring-up and no-PLL fallback clock. No VOS change (the
     * reset scale already runs HSI), no HSE, no PLL, no prescaler writes:
     * D1CPRE/HPRE/D2PPRE1/D2PPRE2/D3PPRE stay /1 at reset, so TIM1 = PCLK2 =
     * SYSCLK directly. The only write is the HSIDIV divider to /1 (reset may
     * divide, as on H5) plus a conservative flash latency: 4 WS covers
     * 64MHz in any voltage range, and running the reset WS would be safe
     * too - this write just pins the number the tick was validated with. */
    FLASH->ACR = FLASH_ACR_LATENCY_4WS;
    RCC->CR &= (uint32_t)~RCC_CR_HSIDIV;
    SystemCoreClockUpdate();
    if (!onewire_clock_ok(SystemCoreClock / 1000000u)) {
        ow_h7_clock_failure = OW_H7_CLOCK_FAIL_HSI_CLOCK_RATE;
        ow_clock_ok = 0u;
        return;
    }
#else
#error "Unsupported H7 clock configuration"
#endif
#undef OW_H7_PLL_INPUT_MHZ
#undef OW_H7_PLLM
#undef OW_H7_PLLN
#undef OW_H7_PLLP
#undef OW_H7_HPRE
#undef OW_H7_HSI_CLOCK
#elif defined(OW_FAMILY_F7)
/* F7 216MHz bring-up, ordered from the reset state:
 *
 *  1. PWR clock on, VOS scale 1 (no VOSRDY wait: the flag follows the active
 *     scale and is only meaningful once the PLL runs).
 *  2. Start the PLL source: HSE in bypass mode (the NUCLEO-F767ZI feeds PH0
 *     from the ST-LINK MCO) or HSI16.  The source is selected by
 *     -DOW_F7_PLL_HSI; HSE is the default because it is the more accurate
 *     reference for the 1-Wire timing.
 *  3. Program the PLL: input 1MHz, N=432, P=2 -> VCO 432MHz, SYSCLK 216MHz.
 *     Q=9 gives 48MHz for USB; R=2 matches the reset value.
 *  4. Enable over-drive and wait for both ready flags.  216MHz is out of spec
 *     without it; 180MHz is the scale-1 ceiling without over-drive.
 *  5. Raise the flash latency to 7 WS + prefetch + ART, then switch SYSCLK
 *     with HPRE=/1, PPRE1=/4 (54MHz), PPRE2=/2 (108MHz).  TIM1 = 2 x PCLK2 =
 *     216MHz = SYSCLK, so the shared 1us tick stays exact.
 *
 * Every wait is bounded and reports its stage through ow_f7_clock_failure,
 * because a stuck HSE/HSI/PLL/VOS/OD wait is as fatal as a wrong divider.
 * SystemCoreClockUpdate() is arithmetic, not a frequency measurement: a wrong
 * HSE still yields 216 in software, so the bench must confirm the real clock. */
#if (OW_SYSCLK_MHZ) > (OW_F7_MAX_SYSCLK_MHZ)
#error "OW_SYSCLK_MHZ exceeds this F7 part's ceiling (OW_F7_MAX_SYSCLK_MHZ in the ow_board.h F7 block)"
#endif
#if (OW_SYSCLK_MHZ) == 216
#if defined(OW_F7_PLL_HSI)
#define OW_F7_PLLM 16u
#define OW_F7_PLLSRC 0u
#else
#define OW_F7_PLLM (OW_HSE_MHZ)
#define OW_F7_PLLSRC RCC_PLLCFGR_PLLSRC_HSE
#endif
#define OW_F7_PLLN 432u
    _Static_assert(OW_F7_PLLM >= 2u && OW_F7_PLLM <= 63u,
                   "F7: PLLM is 6 bits (2..63); the PLL input must stay 1..2MHz");
    _Static_assert(OW_F7_PLLN <= 432u, "F7: PLLN is 9 bits and the VCO tops out at 432MHz");
#if defined(OW_F7_PLL_HSI)
    _Static_assert(16u / OW_F7_PLLM == 1u,
                   "F7: HSI16/PLLM must give the 1MHz PLL input");
#else
    _Static_assert((OW_HSE_MHZ) / OW_F7_PLLM == 1u,
                   "F7: HSE/PLLM must give the 1MHz PLL input");
#endif
    _Static_assert(OW_F7_PLLN / 2u == (OW_SYSCLK_MHZ),
                   "F7: a 1MHz PLL input and P=2 make SYSCLK = PLLN/2");
    ow_clock_ok = 1u;
    ow_f7_clock_failure = OW_F7_CLOCK_FAIL_NONE;
    /* PWR is on APB1; its clock must be on before CR1/CSR1 are writable. */
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    /* VOS scale 1 before the PLL is started: the field is 0b11 for scale 1
     * (the bit suffix is not a scale number; VOS_0 alone selects scale 3).
     * Do not wait for VOSRDY here: on F7 the flag reports the *active* scale,
     * and the active scale is only re-evaluated once the PLL runs (the same
     * RM0390 note the F4 over-drive branch records). The reset value is
     * already scale 1, so this write is an explicit no-op on a cold boot and
     * the first meaningful ready flag is ODRDY below. */
    PWR->CR1 = (PWR->CR1 & ~PWR_CR1_VOS) | (3u << PWR_CR1_VOS_Pos);
#if defined(OW_F7_PLL_HSI)
    RCC->CR |= RCC_CR_HSION;
    OW_CLOCK_WAIT_OR_ABORT_EX(RCC->CR, RCC_CR_HSIRDY,
                              ow_f7_clock_failure = OW_F7_CLOCK_FAIL_HSI_READY;);
#else
#if OW_F7_HSE_BYPASS
    /* ST-LINK MCO on PH0: bypass mode, not a crystal oscillator. */
    RCC->CR |= RCC_CR_HSEBYP | RCC_CR_HSEON;
#else
    RCC->CR |= RCC_CR_HSEON;
#endif
    OW_CLOCK_WAIT_OR_ABORT_EX(RCC->CR, RCC_CR_HSERDY,
                              ow_f7_clock_failure = OW_F7_CLOCK_FAIL_HSE_READY;);
#endif
    RCC->PLLCFGR = OW_F7_PLLSRC | (OW_F7_PLLM << RCC_PLLCFGR_PLLM_Pos) |
                   (OW_F7_PLLN << RCC_PLLCFGR_PLLN_Pos) |
                   (0u << RCC_PLLCFGR_PLLP_Pos) | (9u << RCC_PLLCFGR_PLLQ_Pos) |
                   (2u << RCC_PLLCFGR_PLLR_Pos);
    RCC->CR |= RCC_CR_PLLON;
    OW_CLOCK_WAIT_OR_ABORT_EX(RCC->CR, RCC_CR_PLLRDY,
                              ow_f7_clock_failure = OW_F7_CLOCK_FAIL_PLL_READY;);
    /* VOSRDY reports the *active* scale, which is only re-evaluated once the
     * PLL runs (the same RM0390 note the F4 over-drive branch records). Check
     * it now, before over-drive and before SYSCLK leaves HSI: a bootloader
     * that left scale 3 would otherwise run 216MHz out of spec. */
    OW_CLOCK_WAIT_OR_ABORT_EX(PWR->CSR1, PWR_CSR1_VOSRDY,
                              ow_f7_clock_failure = OW_F7_CLOCK_FAIL_VOS_READY;);
    /* Over-drive: ODEN -> ODRDY, then ODSWEN -> ODSWRDY (RM0410). */
    PWR->CR1 |= PWR_CR1_ODEN;
    OW_CLOCK_WAIT_OR_ABORT_EX(PWR->CSR1, PWR_CSR1_ODRDY,
                              ow_f7_clock_failure = OW_F7_CLOCK_FAIL_OD_READY;);
    PWR->CR1 |= PWR_CR1_ODSWEN;
    OW_CLOCK_WAIT_OR_ABORT_EX(PWR->CSR1, PWR_CSR1_ODSWRDY,
                              ow_f7_clock_failure = OW_F7_CLOCK_FAIL_ODSW_READY;);
    /* 7 wait states cover 210 < HCLK <= 216MHz (RM0410). */
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ARTEN | FLASH_ACR_LATENCY_7WS;
    __DSB();
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2 |
                               RCC_CFGR_SW)) |
                RCC_CFGR_HPRE_DIV1 | RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2 |
                RCC_CFGR_SW_PLL;
    if (!ow_wait_mask(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_PLL)) {
        ow_f7_clock_failure = OW_F7_CLOCK_FAIL_SYSCLK_SWITCH;
        ow_clock_ok = 0u;
        return;
    }
    SystemCoreClockUpdate();
    if (!onewire_clock_ok(SystemCoreClock / 1000000u)) {
        ow_f7_clock_failure = OW_F7_CLOCK_FAIL_CLOCK_RATE;
        ow_clock_ok = 0u;
        return;
    }
#undef OW_F7_PLLM
#undef OW_F7_PLLN
#undef OW_F7_PLLSRC
#elif (OW_SYSCLK_MHZ) == 16
    /* Raw HSI16: the reset source. No PLL, no over-drive, no prescaler writes;
     * TIM1 = PCLK2 = SYSCLK. 0 wait states is valid to 30MHz. */
    FLASH->ACR = FLASH_ACR_PRFTEN | FLASH_ACR_ARTEN;
    SystemCoreClockUpdate();
    if (!onewire_clock_ok(SystemCoreClock / 1000000u)) {
        ow_f7_clock_failure = OW_F7_CLOCK_FAIL_CLOCK_RATE;
        ow_clock_ok = 0u;
        return;
    }
#else
#error "Unsupported OW_SYSCLK_MHZ for F7: use 216 (HSE or HSI + PLL, over-drive) or 16 (raw HSI)"
#endif
#else /* F1 */
#if (OW_SYSCLK_MHZ) == 72
    // Enable HSI and HSE oscillators
    RCC->CR = RCC_CR_HSION | RCC_CR_HSEON;
    // Wait for HSE to stabilize - HSERDY is the hardware stabilization
    // indicator, so no fixed delay is required
    while (!(RCC->CR & RCC_CR_HSERDY))
        ;
    // Configure PLL: HSE source, multiply by 9, APB1 prescaler /2
    RCC->CFGR = RCC_CFGR_PLLSRC | RCC_CFGR_PLLMULL9 | RCC_CFGR_PPRE1_DIV2;
    // Enable PLL only after HSE is confirmed stable, so the PLL locks on a
    // valid clock (per RM0008: HSE must be ready before enabling the PLL)
    RCC->CR |= RCC_CR_PLLON;
    // Wait for the PLL to lock
    while (!(RCC->CR & RCC_CR_PLLRDY))
        ;
    // Configure flash latency for 72MHz operation
    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY_2;
    // Switch system clock to PLL
    RCC->CFGR = RCC_CFGR_PLLSRC | RCC_CFGR_PLLMULL9 | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_SW_PLL;
    // Wait for system clock switch to PLL
    while ((RCC->CFGR & RCC_CFGR_SWS_PLL) != RCC_CFGR_SWS_PLL)
        ;
    // Disable HSI oscillator
    RCC->CR &= ~RCC_CR_HSION;
#elif (OW_SYSCLK_MHZ) == 8
    // Raw HSI: the MCU already runs on the internal 8MHz RC after reset —
    // nothing to configure
#else
#error "Unsupported OW_SYSCLK_MHZ for F1: use 72 (HSE+PLL) or 8 (raw HSI)"
#endif
#endif
}
#endif /* !DS18B20_TEST_HARNESS || OW_FAMILY_F4 || OW_FAMILY_G4 || OW_FAMILY_L4 || OW_FAMILY_C5 || OW_FAMILY_H5 || OW_FAMILY_U5 || OW_FAMILY_H7 */

#if !defined(DS18B20_TEST_HARNESS)
/**
 * @brief Initialize microcontroller peripherals for UART communication and LED control
 * @note F0: same PA9 UART via MODER/AFR, LED on PA4 (no GPIOC on F030x6).
 *       F1: USART1 TX on PA9 (AF push-pull), LED on PC13. F3: same PA9
 *       UART (AF7) and LED on PE8, active high. F4: USART1 TX on PB6 (AF7;
 *       the F4DISCOVERY has no USART1-to-ST-LINK route on PA9), LED on
 *       PD12, with an optional OW_UART_USART3 path on PB10. G0: UART TX on
 *       logical PA9 (PA11 pad after the SYSCFG remap, see the ow_mcu.h G0 section),
 *       LED on PA4 (no PC13 bonded out on TSSOP20). G4: USART1 TX on PA9
 *       (AF7, external
 *       USB-UART - the WeAct board has no VCP), blue LED on PA8 (WeAct BSP:
 *       CxT6 = PA8; PC13 on this board is the user button). H5: USART1 TX on
 *       PA9 (AF7, external USB-UART), blue LED on PC13, active-low (bench-
 *       verified). The F4 console pin is PB6 because that is
 *       where the F4DISCOVERY's ST-LINK VCP is, and it is also where a WeAct
 *       F446RET6's CP210x VCP answers (measured); for a board whose VCP is on
 *       PA9, build with -DOW_UART_USART1_PA9. The F4 busy LED defaults to PD12
 *       (LD4 green on the F4DISCOVERY, active high); a board whose LED is on
 *       PB2 - the WeAct F446RET6 bench has it there, labelled "B2" on the
 *       silkscreen, active high (per the WeAct schematic) - opts in with
 *       -DOW_F4_LED_PB2.
 */
#if defined(OW_FAMILY_F3) || defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7)
__STATIC_FORCEINLINE void app_set_console_baud(uint32_t pclk_mhz) {
#if defined(OW_UART_USART3) || defined(OW_FAMILY_F7)
    /* An F4-only knob: USART3 sits on APB1. No F3 build defines it. */
    USART3->BRR = USART_BRR_CALC(pclk_mhz * 1000000u, 115200);
#else
    USART1->BRR = USART_BRR_CALC(pclk_mhz * 1000000u, 115200);
#endif
}
#endif

__STATIC_FORCEINLINE void hardware_init(void) {
#if defined(OW_FAMILY_F4)
    // Enable AHB1 GPIOA/GPIOD/GPIOB and APB2 USART1 clocks (GPIOA/DMA2/TIM1 clock is
    // enabled by ow_port_init())
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN | RCC_AHB1ENR_GPIODEN | RCC_AHB1ENR_GPIOBEN;

    // APB bus clocks for the console UART, derived from the prescalers this
    // file programs (OW_F4_APB1_DIV/OW_F4_APB2_DIV above), not restated here:
    // 168MHz and 180MHz -> APB1 /4, APB2 /2 (42/84 and 45/90); 84MHz -> /2, /2
    // (42/42); raw 16/8MHz -> /1, /1 (both = SYSCLK).
    // Test: tests/test/test_timing.c::test_console_baud_divisor()

    // F4 busy LED. Default (F4DISCOVERY): LD4 (green) on PD12, active high
    // (pin -> LED -> GND). With -DOW_F4_LED_PB2 the bench WeAct F446RET6's
    // B2 LED is used instead (silkscreen "B2" = PB2, active high per the
    // manufacturer): no extra port clock is needed because GPIOB is already
    // enabled for the PB6 console pin.
#if defined(OW_F4_LED_PB2)
    GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODER2) | GPIO_MODER_MODER2_0;
    GPIOB->OTYPER &= ~GPIO_OTYPER_OT_2;
#else
    GPIOD->MODER = (GPIOD->MODER & ~GPIO_MODER_MODER12) | GPIO_MODER_MODER12_0;
#endif

    // Optional OW_UART_USART3 selects USART3 TX on PB10 (AF7) instead of
    // USART1 on PB6 (the STM32F4DISCOVERY has no USART1-to-ST-LINK route).
    // USART3 is on APB1.
#if defined(OW_UART_USART3)
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART3EN;
    GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODER10) | GPIO_MODER_MODER10_1;
    GPIOB->OTYPER &= ~GPIO_OTYPER_OT_10;
    GPIOB->AFR[1] = (GPIOB->AFR[1] & ~GPIO_AFRH_AFSEL10) | (7u << GPIO_AFRH_AFSEL10_Pos); /* AF7 = USART3 */
    // PCLK1: OW_F4_APB1_DIV at the configured SYSCLK (/4 at 168 and 180MHz,
    // /2 at 84MHz, /1 on the raw clocks).
    app_set_console_baud(OW_F4_PCLK1_MHZ);
    USART3->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART3; TX enable only
#else
    /* USART1 TX pin. PB6 is the F4DISCOVERY default because that board routes
     * its ST-LINK virtual COM port there; it is not a general F4 default. A
     * WeAct F446RET6 also answers on PB6 (measured - its CP210x VCP is wired
     * there, not on PA9), so the default works on both boards without flags.
     *
     * The pin stays a knob because a board that puts its VCP on PA9 would be
     * silent, and silently so: the clock-failure banner would go out the same
     * missing pin, so "no output" could not be told apart from "the clock never
     * started". Hence OW_UART_USART1_PA9, default unchanged.
     *
     * PA9 is safe alongside the bus: the ow_mcu.h F4 section takes PA10 for TIM1_CH3 and
     * PA11 for the logic-analyzer marker, and only PA10 would clash with a
     * board's USART1_RX - which nothing here configures, the console is TX only.
     */
#if defined(OW_UART_USART1_PA9)
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT_9;
    /* PA9 is pin 9, so it is in the high half: AFRH / AFR[1]. The F4 headers
     * define GPIO_AFRH_AFSEL9* and no GPIO_AFRL_AFSEL9 at all, which is what a
     * build with -DOW_UART_USART1_PA9 catches immediately - the F0/G0 PA9 path
     * below reads the same register and gets this right. */
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (7u << GPIO_AFRH_AFSEL9_Pos); /* AF7 = USART1 */
#else
    // Configure PB6 as alternate function push-pull output (AF7 = USART1_TX).
    // The F4DISCOVERY has no USART1-to-ST-LINK route on PA9, so the console
    // rides USART1 on PB6 (AF7); PA9 stays free.
    GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODER6) | GPIO_MODER_MODER6_1;
    GPIOB->OTYPER &= ~GPIO_OTYPER_OT_6;
    GPIOB->AFR[0] = (GPIOB->AFR[0] & ~GPIO_AFRL_AFSEL6) | (7u << GPIO_AFRL_AFSEL6_Pos); /* AF7 = USART1 */
#endif
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
    // USART1 is on APB2: OW_F4_APB2_DIV at the configured SYSCLK (/2 at 168,
    // 180 and 84MHz, /1 on the raw clocks).
    app_set_console_baud(OW_F4_PCLK2_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#endif
#elif defined(OW_FAMILY_F7)
    /* Console on USART3 PD8 (AF7) - the board routes PD8/PD9 to the
     * ST-LINK virtual COM port, so the same USB cable that flashes the board
     * also carries the console. PA9 is not an option on this board: it is
     * wired to the USB FS VBUS divider. The busy LED is LD1 (green) on PB0,
     * active high.
     *
     * USART3 is on APB1: PCLK1 = 54MHz at 216MHz (PPRE1=/4), or 16MHz on the
     * raw-HSI bring-up clock. The BRR is derived from OW_F7_CONSOLE_BRR's
     * source in app.h, so the host suite pins the divisor. */
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIODEN | RCC_AHB1ENR_GPIOBEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART3EN;
    /* PD8: alternate function push-pull, AF7 = USART3_TX (AFRH field 0). */
    GPIOD->MODER = (GPIOD->MODER & ~GPIO_MODER_MODER8) | GPIO_MODER_MODER8_1;
    GPIOD->OTYPER &= ~GPIO_OTYPER_OT_8;
    GPIOD->AFR[1] = (GPIOD->AFR[1] & ~GPIO_AFRH_AFRH0) | (7u << GPIO_AFRH_AFRH0_Pos);
    /* PB0: plain push-pull output for the busy LED. */
    GPIOB->MODER = (GPIOB->MODER & ~GPIO_MODER_MODER0) | GPIO_MODER_MODER0_0;
    GPIOB->OTYPER &= ~GPIO_OTYPER_OT_0;
    app_set_console_baud(OW_F7_PCLK1_MHZ);
    USART3->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART3; TX enable only
#elif defined(OW_FAMILY_F3)
    /* Console on PA9, LED on PE8 - the STM32F3-DISCOVERY (MB1035B).
     *
     * PA9 is the natural choice here: USART1_TX is AF7 on this pin, and it
     * sits next to PA10 without touching it, so the bus and the console share
     * the port. (The F4 backend needs the -DOW_UART_USART1_PA9 equivalent
     * because its board routes the VCP to PB6 instead; this board's ST-LINK
     * VCP is on PA2/PA3, so an external USB-UART on PA9 is what this pin is
     * for, and that is how the F3 numbers were taken.)
     *
     * LED: all eight indicators on MB1035B are on GPIOE, PE8..PE15, per ST's
     * own BSP header. PE8 is LED4 (blue). Active high, which is the opposite of
     * F0's assumed PA4 and F1's PC13 - ST's BSP_LED_On writes GPIO_PIN_SET here
     * - so the polarity in ds18b20_busy() is the other way round from those.
     */
    RCC->AHBENR |= RCC_AHBENR_GPIOAEN | RCC_AHBENR_GPIOEEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    // PA9: alternate function push-pull, AF7 = USART1_TX. Pin 9 is in the high
    // half of AFR, so AFR[1] field 1 - named AFRH_AFRH1 on this family, which
    // has no AFRH_AFSEL* macros at all.
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT_9;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFRH1) | (7u << GPIO_AFRH_AFRH1_Pos);

    // PE8: plain push-pull output for the busy LED, active high.
    GPIOE->MODER = (GPIOE->MODER & ~GPIO_MODER_MODER8) | GPIO_MODER_MODER8_0;
    GPIOE->OTYPER &= ~GPIO_OTYPER_OT_8;

    // USART1 is on APB2, which this backend leaves at /1 at every supported
    // clock (8, 64, 72) - see configure_system_clock() - so PCLK2 = SYSCLK and
    // the divisor needs no separate clock variable.
    app_set_console_baud(OW_SYSCLK_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#elif defined(OW_FAMILY_F0) || defined(OW_FAMILY_G0)
    // Enable clock for GPIOA and USART1 (G0: GPIO on IOPENR, USART1 on APBENR2)
#if defined(OW_FAMILY_G0)
    RCC->IOPENR |= RCC_IOPENR_GPIOAEN;
    RCC->APBENR2 |= RCC_APBENR2_USART1EN;
#else
    RCC->AHBENR |= RCC_AHBENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;
#endif

    // Configure PA9 as alternate function push-pull output (F0: AF1, G0: AF1
    // = USART1_TX; on G0 the signal lands on the PA11 pad via SYSCFG remap)
#if defined(OW_FAMILY_G0)
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODE9) | GPIO_MODER_MODE9_1;
#else
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;
#endif
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (1u << GPIO_AFRH_AFSEL9_Pos);

    // Configure PA4 as general purpose output for LED control
#if defined(OW_FAMILY_G0)
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODE4) | GPIO_MODER_MODE4_0;
#else
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER4) | GPIO_MODER_MODER4_0;
#endif

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    USART1->BRR = USART_BRR_CALC((OW_SYSCLK_MHZ) * 1000000u, 115200); // PCLK = SYSCLK
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#elif defined(OW_FAMILY_G4)
    /* Console on PA9 (AF7 = USART1_TX), busy LED on PA8 (push-pull output).
     *
     * The WeAct board wires no UART to USB, so the console rides an external
     * USB-UART dongle on PA9 - TX only, like every other family. PA9 sits
     * next to PA10 without touching it, so the bus and the console share the
     * port. The blue LED is on PA8 (WeAct BSP board.h: CxT6 = PA8, CxU6 =
     * PC6) - NOT PC13, which is the user button on this board. PA8 needs no
     * extra clock (GPIOA is already on) and no OTYPER change (push-pull is
     * the reset state).
     *
     * USART1 is on APB2, which this backend leaves at /1 at every supported
     * clock (170, 16) - see configure_system_clock() - so PCLK2 = SYSCLK and
     * the divisor needs no separate clock variable (test pins it through
     * OW_G4_CONSOLE_BRR in app.h). */
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    // PA9: alternate function push-pull, AF7 = USART1_TX (pin 9 is in AFR[1]).
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT_9;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (7u << GPIO_AFRH_AFSEL9_Pos);

    // PA8: plain push-pull output for the busy LED, active-high
    // (bench-verified: the WeAct G474 Long blue LED lights on pin HIGH).
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER8) | GPIO_MODER_MODER8_0;

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    app_set_console_baud(OW_G4_PCLK2_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#elif defined(OW_FAMILY_L4)
    /* Console on PA9 (AF7 = USART1_TX), busy LED on PA5 (NUCLEO-L476RG LD2).
     *
     * The NUCLEO VCP is USART2 (PA2/PA3), but this bench uses an external
     * USB-TTL adapter on USART1 PA9 so the console can be watched independently
     * of the ST-LINK. TX only, like every other family. PA9 sits next to PA10
     * without touching it, so the bus and the console share the port.
     *
     * PA5 is the green user LED, active-high. Push-pull is the reset state, so
     * only the mode bits change.
     *
     * USART1 is on APB2, left at /1 at both supported clocks (80, 16) - see
     * configure_system_clock() - so PCLK2 = SYSCLK and the divisor needs no
     * separate clock variable (test pins it through OW_L4_CONSOLE_BRR in
     * app.h). */
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    // PA9: alternate function push-pull, AF7 = USART1_TX.
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT_9;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (7u << GPIO_AFRH_AFSEL9_Pos);

    // PA5: plain push-pull output for the busy LED, active-high.
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER5) | GPIO_MODER_MODER5_0;

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    app_set_console_baud(OW_L4_PCLK2_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#elif defined(OW_FAMILY_C5)
    /* Console on PA9 (AF7 = USART1_TX), busy LED on PE2 (push-pull output).
     * The WeAct board lights the LED on pin LOW, like the H503 board. */
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOEEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    // PA9: alternate function push-pull, AF7 = USART1_TX (pin 9 is in AFR[1]).
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODE9) | GPIO_MODER_MODE9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT9;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (7u << GPIO_AFRH_AFSEL9_Pos);

    // PE2: plain push-pull output for the busy LED.
    GPIOE->MODER = (GPIOE->MODER & ~GPIO_MODER_MODE2) | GPIO_MODER_MODE2_0;

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    app_set_console_baud(OW_C5_PCLK2_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE;
#elif defined(OW_FAMILY_U5)
    /* Console on PA9 (AF7 = USART1_TX), busy LED on PC13 (push-pull output).
     *
     * The bare U585CIU6 board has an external USB-UART on PA9 - TX only, like
     * every other family. PA9 sits next to PA10 without touching it, so the
     * bus and the console share the port. PC13 is the spare pad wired to the
     * busy LED on the bench adapter.
     *
     * USART1 is on APB2, left at /1 - so PCLK2 = SYSCLK (test pins it through
     * OW_U5_CONSOLE_BRR in app.h). */
    RCC->AHB2ENR1 |= RCC_AHB2ENR1_GPIOAEN | RCC_AHB2ENR1_GPIOCEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    // PA9: alternate function push-pull, AF7 = USART1_TX (pin 9 is in AFR[1]).
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODE9) | GPIO_MODER_MODE9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT9;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (7u << GPIO_AFRH_AFSEL9_Pos);

    // PC13: plain push-pull output for the busy LED (push-pull is the reset state).
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODE13) | GPIO_MODER_MODE13_0;

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    app_set_console_baud(OW_U5_PCLK2_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#elif defined(OW_FAMILY_H5)
    /* Console on PA9 (AF7 = USART1_TX), busy LED on PC13 (push-pull output).
     *
     * The WeAct board wires no UART to USB, so the console rides an external
     * USB-UART dongle on PA9 - TX only, like every other family. PA9 sits
     * next to PA10 without touching it, so the bus and the console share the
     * port. The blue LED is on PC13 (stm32duino variant pin map and the WeAct
     * schematic agree); polarity active-low, bench-verified (active-high drove
     * it inverted - on during the pause, like the G4 bring-up showed).
     *
     * USART1 is on APB2, left at /1 - so PCLK2 = SYSCLK (test pins it through
     * OW_H5_CONSOLE_BRR in app.h). */
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOCEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    // PA9: alternate function push-pull, AF7 = USART1_TX (pin 9 is in AFR[1]).
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODE9) | GPIO_MODER_MODE9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT9;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (7u << GPIO_AFRH_AFSEL9_Pos);

    // PC13: plain push-pull output for the busy LED (push-pull is the reset state).
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODE13) | GPIO_MODER_MODE13_0;

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    app_set_console_baud(OW_H5_PCLK2_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#elif defined(OW_FAMILY_H7)
    /* Console on PA9 (AF7 = USART1_TX), busy LED on PE3 (push-pull output).
     *
     * The WeAct board wires no UART to USB, so the console rides an external
     * USB-UART dongle on PA9 - TX only, like every other family. PA9 sits
     * next to PA10 without touching it, so the bus and the console share the
     * port. The user LED is on PE3 (Zephyr/NuttX board files and the WeAct
     * schematic agree); polarity active-high (source), bench-confirmed.
     *
     * USART1 is on APB2 with D2PPRE2=/2, so PCLK2 = HCLK/2 (test pins it
     * through OW_H7_CONSOLE_BRR in app.h). The BRR is derived from PCLK2,
     * which remains 120MHz in both 240/240 and 480/240 modes. */
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOEEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;

    // PA9: alternate function push-pull, AF7 = USART1_TX (pin 9 is in AFR[1]).
    GPIOA->MODER = (GPIOA->MODER & ~GPIO_MODER_MODER9) | GPIO_MODER_MODER9_1;
    GPIOA->OTYPER &= ~GPIO_OTYPER_OT9;
    GPIOA->AFR[1] = (GPIOA->AFR[1] & ~GPIO_AFRH_AFSEL9) | (7u << GPIO_AFRH_AFSEL9_Pos);

    // PE3: plain push-pull output for the busy LED (push-pull is the reset state).
    GPIOE->MODER = (GPIOE->MODER & ~GPIO_MODER_MODER3) | GPIO_MODER_MODER3_0;

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    app_set_console_baud(OW_H7_PCLK2_MHZ);
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#else
    // Enable clock for GPIOA, USART1, and GPIOC peripherals
    RCC->APB2ENR |= (RCC_APB2ENR_IOPAEN | RCC_APB2ENR_USART1EN | RCC_APB2ENR_IOPCEN);

    // Configure PA9 as alternate function push-pull output, 2MHz speed
    // Clear existing configuration bits
    GPIOA->CRH &= ~(GPIO_CRH_MODE9 | GPIO_CRH_CNF9);
    // Set alternate function push-pull output mode, 2MHz speed
    GPIOA->CRH |= (GPIO_CRH_MODE9_1 | GPIO_CRH_CNF9_1);

    // Configure PC13 as general purpose output, 2MHz speed for LED control
    GPIOC->CRH &= ~(GPIO_CRH_MODE13 | GPIO_CRH_CNF13);
    GPIOC->CRH |= GPIO_CRH_MODE13_1;

    // Configure USART1: 115200 baud, 8 data bits, no parity, 1 stop bit, TX only
    USART1->BRR = USART_BRR_CALC((OW_SYSCLK_MHZ) * 1000000u, 115200); // PCLK2 = SYSCLK
    USART1->CR1 = USART_CR1_TE | USART_CR1_UE; // Enable USART1; TX enable only
#endif
}

void app_time_init(void); /* defined below, with the polled millisecond clock */

/**
 * @brief Initialize system clock, USART1 TX and the busy LED GPIO
 */
#if defined(OW_FAMILY_F3) || defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7)
/**
 * @brief Report a clock that never started, then stop.
 * @note Called with the console already up so the reason can be printed, which is
 *       the whole point: an unbounded PLL wait used to leave the board looking
 *       dead with no output at all. The clock tree is deliberately left alone -
 *       the 1us tick, SysTick and the console divisor are all compiled against
 *       the requested OW_SYSCLK_MHZ, so carrying on from the reset
 *       oscillator would scale every 1-Wire timing by an unknown factor.
 *       Stopping, and naming the knob to fix, is the honest outcome.
 */
static void app_stop_on_clock_failure(void) {
#if defined(OW_FAMILY_F3)
    /* The F3 default cannot come from the internal RC at all: with PLLMUL
     * topping out at 16 on a 4MHz HSI/2 input, 64MHz is the internal ceiling
     * and 72MHz needs the external oscillator. On the F3-DISCOVERY that is the
     * ST-LINK's MCO square wave, so the one-line fix is to keep the ST-LINK
     * attached - or to ask for a clock the internal RC can actually make. */
    static const char msg[] =
        "\r\nFATAL: the system clock did not start.\r\n"
        "  The external oscillator never reported ready, so the requested\r\n"
        "  clock is not running. At 72MHz the F3 PLL needs the board's 8MHz\r\n"
        "  external clock, which on the F3-DISCOVERY is driven by the ST-LINK\r\n"
        "  and is read in bypass mode: keep the ST-LINK connected, or build\r\n"
        "  with SYSCLK_MHZ=64 (HSI/2+PLL, the internal ceiling) or\r\n"
        "  SYSCLK_MHZ=8 (raw HSI).\r\n"
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#elif defined(OW_FAMILY_G4)
    /* The G4 170MHz clock runs off the board crystal through the PLL: HSE/2
     * must be 4MHz and N = SYSCLK/2. If HSE_MHZ does not match the crystal on
     * this board the PLL cannot lock. */
    static const char msg[] =
        "\r\nFATAL: the system clock did not start.\r\n"
        "  HSE or the PLL never reported ready, so the requested clock is not\r\n"
        "  running. On G4 the PLL input is HSE_MHZ/2: if that does not match\r\n"
        "  the crystal on this board the PLL cannot lock. Rebuild with the\r\n"
        "  real crystal, or run from the internal RC with SYSCLK_MHZ=16.\r\n"
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#elif defined(OW_FAMILY_C5)
    /* The 144MHz clock needs HSE ready before PSI can use it as its reference;
     * the raw 8MHz path needs HSE directly. A missing or wrong crystal leaves
     * the clock at the 48MHz reset source. */
    static const char msg[] =
        "\r\nFATAL: the system clock did not start.\r\n"
        "  HSE or PSI never reported ready, so the requested clock is not\r\n"
        "  running. The C5 144MHz path uses HSE as the PSI reference; check\r\n"
        "  the 8MHz crystal and HSE_MHZ. Rebuild with SYSCLK_MHZ=48 for the\r\n"
        "  internal HSIDIV3 clock.\r\n"
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#elif defined(OW_FAMILY_H5)
    /* The H5 250MHz clock runs the PLL off the board crystal with the input
     * pinned at HSE/4 = 4MHz: if HSE_MHZ does not match the crystal on this
     * board the PLL cannot lock. */
    static const char msg[] =
        "\r\nFATAL: the system clock did not start.\r\n"
        "  HSE or PLL1 never reported ready, so the requested clock is not\r\n"
        "  running. On H5 the 250MHz clock aims the PLL input at HSE/4 = 4MHz:\r\n"
        "  if HSE_MHZ does not match the crystal on this board the PLL cannot\r\n"
        "  lock. Rebuild with the real crystal, or run from the internal RC\r\n"
        "  with SYSCLK_MHZ=64 (raw HSI).\r\n"
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#elif defined(OW_FAMILY_L4)
    /* L4 is HSI16-only: there is no crystal to get wrong. A failure here means
     * the internal oscillator or the PLL never reported ready, which points at
     * OW_SYSCLK_MHZ outside the clock tree app.c implements, or at hardware. */
    static const char msg[] =
        "\r\nFATAL: the system clock did not start.\r\n"
        "  HSI16 or the PLL never reported ready, so the requested clock is not\r\n"
        "  running. This backend is HSI16-only (the NUCLEO-L476RG crystal is not\r\n"
        "  populated): use SYSCLK_MHZ=80 (HSI16+PLL) or SYSCLK_MHZ=16 (raw\r\n"
        "  HSI16).\r\n"
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#elif defined(OW_FAMILY_F7)
    const char* msg;
    switch (ow_f7_clock_failure) {
    case OW_F7_CLOCK_FAIL_VOS_READY:
        msg = "\r\nFATAL: VOS scale 1 did not reach VOSRDY after the PLL locked.\r\n";
        break;
    case OW_F7_CLOCK_FAIL_HSE_READY:
        msg = "\r\nFATAL: HSE did not report ready. The Nucleo feeds PH0 from the ST-LINK MCO (8MHz, bypass); check the ST-LINK USB and OW_F7_HSE_BYPASS.\r\n";
        break;
    case OW_F7_CLOCK_FAIL_HSI_READY:
        msg = "\r\nFATAL: HSI16 did not report ready.\r\n";
        break;
    case OW_F7_CLOCK_FAIL_PLL_READY:
        msg = "\r\nFATAL: the PLL did not lock. Check HSE_MHZ and the PLL dividers.\r\n";
        break;
    case OW_F7_CLOCK_FAIL_OD_READY:
        msg = "\r\nFATAL: over-drive did not reach ODRDY (216MHz needs it).\r\n";
        break;
    case OW_F7_CLOCK_FAIL_ODSW_READY:
        msg = "\r\nFATAL: over-drive switching did not reach ODSWRDY.\r\n";
        break;
    case OW_F7_CLOCK_FAIL_SYSCLK_SWITCH:
        msg = "\r\nFATAL: SYSCLK did not switch to the PLL.\r\n";
        break;
    case OW_F7_CLOCK_FAIL_CLOCK_RATE:
        msg = "\r\nFATAL: SystemCoreClock disagrees with OW_SYSCLK_MHZ. Check the PLL dividers and HSE/HSI selection.\r\n";
        break;
    default:
        msg = "\r\nFATAL: F7 clock initialization failed.\r\n";
        break;
    }
    static const char tail[] =
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#elif defined(OW_FAMILY_H7)
    const char* msg;
    switch (ow_h7_clock_failure) {
    case OW_H7_CLOCK_FAIL_DEVICE_REVISION:
        msg = "\r\nFATAL: 240MHz H7 clock requires DEV_ID 0x450, silicon Rev V (REV_ID 0x2003) for VOS0.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_SUPPLY_CONFIG:
        msg = "\r\nFATAL: PWR supply is locked to a source other than LDO.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_SUPPLY_READY:
        msg = "\r\nFATAL: PWR supply setup did not reach ACTVOSRDY.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_VOS1_READY:
        msg = "\r\nFATAL: VOS1 transition did not reach ACTVOSRDY.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_VOS0_READY:
        msg = "\r\nFATAL: VOS0 overdrive did not reach ACTVOSRDY.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_HSE_READY:
        msg = "\r\nFATAL: HSE did not report ready. Check HSE_MHZ and the crystal.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_PLL1_READY:
        msg = "\r\nFATAL: PLL1 did not report ready. Check HSE/5 = 5MHz input and PLL settings.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_SYSCLK_SWITCH:
        msg = "\r\nFATAL: SYSCLK did not switch to PLL1P.\r\n";
        break;
    case OW_H7_CLOCK_FAIL_CLOCK_RATE:
        msg = "\r\nFATAL: measured core/HCLK clocks disagree with OW_SYSCLK_MHZ/OW_TIM1_MHZ.\r\n";
        break;
    default:
        msg = "\r\nFATAL: H7 clock initialization failed.\r\n";
        break;
    }
    static const char tail[] =
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#else
    static const char msg[] =
        "\r\nFATAL: the system clock did not start.\r\n"
        "  HSE or the PLL never reported ready, so the requested clock is not\r\n"
        "  running. On F4 the PLL input is derived from HSE_MHZ: if that does not\r\n"
        "  match the crystal on this board the PLL cannot lock. Rebuild with the\r\n"
        "  real crystal, or run from the internal RC with SYSCLK_MHZ=16.\r\n"
        "  Stopping on purpose - the 1us tick is compiled for the requested clock,\r\n"
        "  so the bus could not be timed correctly from here.\r\n";
#endif
    /* The divisor is for the reset oscillator, not the clock that was asked for.
     * F3/F4/G4 reset on their 16MHz internal RC. H5 resets on the 64MHz HSI with
     * HSIDIV=/2, i.e. 32MHz, and the tree is left alone on failure, so the
     * console divisor differs. H7 reads the live variable instead of assuming
     * the reset divider: SystemCoreClockUpdate() accounts for HSIDIV, so the
     * message stays readable whatever the reset clock is. */
#if defined(OW_FAMILY_H5)
    app_set_console_baud(32u);
#elif defined(OW_FAMILY_U5)
    /* The U5 tree is left on the MSI 4MHz reset source when the HSE, PLL1 or
     * EPOD start fails, so the console divisor follows MSI, not the requested
     * 160MHz. */
    app_set_console_baud(4u);
#elif defined(OW_FAMILY_C5)
    /* The C5 tree is left on the 48MHz HSIDIV3 reset source when a wait fails. */
    app_set_console_baud(48u);
#elif defined(OW_FAMILY_L4)
    /* The L4 clock tree is left at the reset MSI 4MHz when a wait fails: no
     * SW switch has happened, so the console divisor must follow MSI, not the
     * requested HSI16/PLL rate. */
    app_set_console_baud(4u);
#elif defined(OW_FAMILY_H7)
    SystemCoreClockUpdate();
    if ((RCC->CFGR & RCC_CFGR_SWS_Msk) == RCC_CFGR_SWS_PLL1)
        app_set_console_baud(OW_H7_PCLK2_MHZ);
    else
        app_set_console_baud((SystemCoreClock / 1000000u));
#else
    app_set_console_baud(16u);
#endif
    uint32_t guard = 4000000u;
    const char* p = msg;
    while (*p && guard) {
        int n = uart_write_str(p);
        if (n > 0)
            p += n;
        uart_poll_tx();
        guard--;
    }
#if defined(OW_FAMILY_F7) || defined(OW_FAMILY_H7)
    p = tail;
    while (*p && guard) {
        int n = uart_write_str(p);
        if (n > 0)
            p += n;
        uart_poll_tx();
        guard--;
    }
#endif
    for (;;)
        uart_poll_tx();
}
#endif

void app_init(void) {
    configure_system_clock();
    hardware_init();
    app_time_init();
#if defined(OW_FAMILY_F3) || defined(OW_FAMILY_F4) || defined(OW_FAMILY_F7) || defined(OW_FAMILY_G4) || defined(OW_FAMILY_L4) || defined(OW_FAMILY_C5) || defined(OW_FAMILY_H5) || defined(OW_FAMILY_U5) || defined(OW_FAMILY_H7)
    if (!ow_clock_ok)
        app_stop_on_clock_failure();
#endif
    /* Let the bus settle before the application's first transaction.
     *
     * Measured on a WeAct F446RET6 with 7 DS18B20 in parasite power: the first
     * search after a reset finds nothing, and every later one finds all seven.
     * A logic analyzer shows the bus is correct on the failing boot - 480.81us
     * reset pulses, 115.38us responses, nominal slots - so this is not bus
     * timing and not a firmware bug. It tracks how long the sensors have been
     * idle: after a programming cycle or a long idle they do not answer the
     * first reset.
     *
     * Bracketed by measurement, not chosen: 5ms failed 5 of 5 first boots, 50ms
     * passed 2 of 3, 200ms passed 3 of 3, and 400ms and 1000ms were also clean.
     * 200ms is the smallest value with margin, and it costs nothing at boot.
     *
     * This lives in the example harness rather than the driver on purpose: it is
     * a power-on settling concern of this wiring, and baking a 200ms wait into
     * the library would tax every user of a normally powered bus. Nothing on the
     * bus is touched before the application's first transaction, so settling here
     * settles before that transaction. */
    {
        uint32_t settle = app_millis();
        while ((app_millis() - settle) < 200u) {
        }
    }
}

/* ---- Polled millisecond clock (no interrupt, no waiting) ----
 *
 * The driver measures only when the application asks it to, so the application
 * owns the cadence. The clock is the ARM SysTick counter running at 1 kHz with
 * its interrupt *disabled*: no handler is installed and no NVIC bit is enabled.
 * The main loop just reads COUNTFLAG - set once per wrap - and folds it into a
 * millisecond counter, so app_millis() costs a single register read and never
 * waits. A missed tick can only happen if the loop does not run for a whole
 * millisecond, which is the one rule the examples follow. */

static uint32_t app_ms;

/**
 * @brief Start the polled millisecond clock
 * @note Called from app_init() after the system clock is configured, because
 *       the reload is derived from that clock (1 kHz from HCLK).
 */
void app_time_init(void) {
    app_ms = 0;
    SysTick->LOAD = ((uint32_t)(OW_SYSCLK_MHZ) * 1000u) - 1u;
    SysTick->VAL = 0;
    /* CLKSOURCE | ENABLE, deliberately without TICKINT: the counter runs and
     * sets COUNTFLAG, but never enters an exception handler. */
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

/**
 * @brief Milliseconds since app_time_init()
 * @return Counter in ms (wraps after ~49 days)
 * @note Non-blocking: reads the SysTick status flag and folds a wrap into the
 *       counter. Must be called at least once per millisecond, which any
 *       polling main loop does.
 */
uint32_t app_millis(void) {
    if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) {
        (void)SysTick->CTRL; /* reading CTRL clears COUNTFLAG */
        app_ms++;
    }
    return app_ms;
}

/**
 * @brief Busy indicator - toggles LED during measurement
 * @param[in] action 0 = idle, non-zero = busy
 * @note Non-blocking LED control using atomic BSRR register operations.
 *       Strong definition overrides the weak one in the DS18B20 driver.
 *       F0: LED on PA4 (active low assumed). F1: LED on PC13 (active low).
 *       F3: LED on PE8 (active high - the STM32F3-DISCOVERY's indicators are
 *       active high, so this is the opposite of F0 and F1).
 *       F4 (STM32F4DISCOVERY): LD4 green on PD12 (active high). F4 with
 *       -DOW_F4_LED_PB2: the WeAct F446RET6 bench LED on PB2 (active high).
 *       G4: blue LED on PA8 (WeAct BSP: CxT6 = PA8; PC13 on this board is
 *       the user button, not an LED). Polarity is active-high, verified on
 *       the bench (active-low drove it inverted: on during the pause, off
 *       during the measurement).
 *       H5: blue LED on PC13 (WeAct STM32H503Cx Core Board). Polarity is
 *       active-low, verified on the bench (active-high drove it inverted,
 *       the same as the G4 bring-up).
 *       H7: blue LED on PE3 (WeAct Studio STM32H7XX). Polarity is
 *       active-high (source), bench-confirmed (active-low drove it inverted).
 *       L4: green LD2 on PA5 (NUCLEO-L476RG), active-high.
 */
void ds18b20_busy(unsigned action) {
#if defined(OW_FAMILY_F3)
    // PE8 is active high on the F3-DISCOVERY, so "busy" is a set, not a reset.
    GPIOE->BSRR = action ? GPIO_BSRR_BS_8 : GPIO_BSRR_BR_8;
#elif defined(OW_FAMILY_F0) || defined(OW_FAMILY_G0)
    if (action) {
        // Turn LED on (PA4 low)
#if defined(OW_FAMILY_G0)
        GPIOA->BSRR = GPIO_BSRR_BR4;
#else
        GPIOA->BSRR = GPIO_BSRR_BR_4;
#endif
    } else {
        // Turn LED off (PA4 high)
#if defined(OW_FAMILY_G0)
        GPIOA->BSRR = GPIO_BSRR_BS4;
#else
        GPIOA->BSRR = GPIO_BSRR_BS_4;
#endif
    }
#elif defined(OW_FAMILY_F4)
#if defined(OW_F4_LED_PB2)
    // PB2 is active high on the WeAct bench board (per its schematic), the
    // same polarity as the F4DISCOVERY's PD12, so "busy" is a set.
    if (action) {
        GPIOB->BSRR = GPIO_BSRR_BS2;
    } else {
        GPIOB->BSRR = GPIO_BSRR_BR2;
    }
#else
    if (action) {
        // Turn LED on (PD12 high)
        GPIOD->BSRR = GPIO_BSRR_BS12;
    } else {
        // Turn LED off (PD12 low)
        GPIOD->BSRR = GPIO_BSRR_BR12;
    }
#endif
#elif defined(OW_FAMILY_G4)
    /* PA8, active-high: the WeAct G474 Long blue LED lights on pin HIGH
     * (verified on the bench: active-low drove it inverted - on during the
     * pause, off during the measurement). */
    if (action) {
        GPIOA->BSRR = GPIO_BSRR_BS8;
    } else {
        GPIOA->BSRR = GPIO_BSRR_BR8;
    }
#elif defined(OW_FAMILY_L4)
    /* PA5, active-high: the NUCLEO-L476RG green LD2 lights on pin HIGH. */
    if (action) {
        GPIOA->BSRR = GPIO_BSRR_BS5;
    } else {
        GPIOA->BSRR = GPIO_BSRR_BR5;
    }
#elif defined(OW_FAMILY_C5)
    /* PE2, active-low: the WeAct C5 board lights the LED on pin LOW. */
    if (action) {
        GPIOE->BSRR = GPIO_BSRR_BR2;
    } else {
        GPIOE->BSRR = GPIO_BSRR_BS2;
    }
#elif defined(OW_FAMILY_H5)
    /* PC13, active-low: the WeAct H503 board lights the LED on pin LOW
     * (bench-verified: active-high drove it inverted - on during the pause,
     * off during the measurement, the same lesson as the G4 bring-up). */
    if (action) {
        GPIOC->BSRR = GPIO_BSRR_BR13;
    } else {
        GPIOC->BSRR = GPIO_BSRR_BS13;
    }
#elif defined(OW_FAMILY_F7)
    /* PB0, active-high: LD1 green on the NUCLEO-F767ZI. */
    if (action) {
        GPIOB->BSRR = GPIO_BSRR_BS0;
    } else {
        GPIOB->BSRR = GPIO_BSRR_BR0;
    }
#elif defined(OW_FAMILY_H7)
    /* PE3, active-high (source): the WeAct Studio STM32H7XX board lights the
     * LED on pin HIGH (bench-confirmed: active-low drove it inverted - on
     * during the pause, off during the measurement). */
    if (action) {
        GPIOE->BSRR = GPIO_BSRR_BS3;
    } else {
        GPIOE->BSRR = GPIO_BSRR_BR3;
    }
#else
    if (action) {
        // Turn LED on (PC13 low due to pull-up LED configuration)
        // BSRR BR register: atomic bit reset operation
        GPIOC->BSRR = GPIO_BSRR_BR13;
    } else {
        // Turn LED off (PC13 high)
        // BSRR BS register: atomic bit set operation
        GPIOC->BSRR = GPIO_BSRR_BS13;
    }
#endif
}
#endif /* !DS18B20_TEST_HARNESS */
