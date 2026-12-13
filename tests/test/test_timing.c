/* ============================================================
 *  test_timing.c - Timing Register Regression Tests
 *
 *  Verifies the actual register values each bus operation programs
 *  into TIM1 (ARR/RCR/CCR2/CCR3) against the DS18B20 timing spec.
 *  Unlike a constant re-check, this locks the real driver output.
 * ============================================================ */

#include "ds18b20.h"
#include "ds18b20_test_access.h"
#include "hw_model.h"
#include "mock_target.h"
#include "onewire.h"
#include "unity.h"
#if defined(STM32F4) || defined(STM32F7) || defined(STM32G4) || defined(STM32L4) || defined(STM32C5) || defined(STM32H5) || defined(STM32U5) || defined(STM32H7)
#include "app.h" /* configure_system_clock() test surface */
#endif

void test_timing_reset_programs_timeout_and_pulse(void) {
    hw_reset_all();
    test_bus_reset();
    /* RESET_TIMEOUT = 2 * RESET_PULSE_MIN = 960µs, pulse = 480µs */
    TEST_ASSERT_EQUAL_UINT16(960, (uint16_t)mock_tim1.ARR);
    /* one slot: RCR = 0 */
    TEST_ASSERT_EQUAL_UINT32(0, mock_tim1.RCR);
    /* capture ops preload the output CCR with 0 via OCxPE (hardware bus release) */
    TEST_ASSERT_TRUE(MOCK_TIM_OUT_CCMR & MOCK_TIM_OUT_PE);
    TEST_ASSERT_EQUAL_UINT16(0, (uint16_t)MOCK_TIM_OUT_CCR);
}

void test_timing_command_programs_slot_period(void) {
    hw_reset_all();
    ow_pulse_t cmd[17];
    for (int i = 0; i < 16; i++) {
        cmd[i] = (i & 1) ? ONEWIRE_ONE_PULSE : ONEWIRE_ZERO_PULSE;
    }
    cmd[16] = 0;
    test_bus_send_command_n(cmd, 16);
    /* ARR = one_pulse + zero_pulse + guard_band */
    TEST_ASSERT_EQUAL_UINT16((uint16_t)(ONEWIRE_ONE_PULSE + ONEWIRE_ZERO_PULSE + ONEWIRE_GUARD_BAND),
                             (uint16_t)mock_tim1.ARR);
    /* RCR = slots - 1 */
    TEST_ASSERT_EQUAL_UINT32(15, mock_tim1.RCR);
    /* the slot-end marker compare triggers the DMA reload at one_pulse + zero_pulse */
    TEST_ASSERT_EQUAL_UINT32((uint32_t)(ONEWIRE_ONE_PULSE + ONEWIRE_ZERO_PULSE), MOCK_TIM_MARKER_CCR);
}

void test_timing_read_programs_72_slots(void) {
    hw_reset_all();
    test_bus_read_data();
    /* 72 data slots: RCR = 71 */
    TEST_ASSERT_EQUAL_UINT32(71, mock_tim1.RCR);
    TEST_ASSERT_EQUAL_UINT16((uint16_t)(ONEWIRE_ONE_PULSE + ONEWIRE_ZERO_PULSE + ONEWIRE_GUARD_BAND),
                             (uint16_t)mock_tim1.ARR);
    /* capture ops preload the output CCR with 0 via OCxPE (hardware bus release) */
    TEST_ASSERT_TRUE(MOCK_TIM_OUT_CCMR & MOCK_TIM_OUT_PE);
    TEST_ASSERT_EQUAL_UINT32(0, MOCK_TIM_OUT_CCR);
}

void test_timing_wait_conversion_750ms(void) {
    hw_reset_all();
    test_bus_wait_conversion();
    /* PAUSE_750MS = 62500 ticks * 12 periods * 1µs = 750ms */
    TEST_ASSERT_EQUAL_UINT32(62500, mock_tim1.ARR);
    TEST_ASSERT_EQUAL_UINT32(11, mock_tim1.RCR);
}

void test_timing_long_wait_arr_rcr(void) {
    uint16_t arr;
    uint8_t rcr;
    hw_reset_all();
    /* Generic long idle-HIGH wait: the caller states a duration, the engine
     * picks the timer periods. The plan must cover the request and must not
     * overshoot it by more than one period. The driver no longer has a
     * cycle-pause knob, so the plan of a long timer pass is covered here. */
    test_bus_wait_plan(5000000u, &arr, &rcr);
    TEST_ASSERT_TRUE((uint32_t)(rcr + 1u) * (uint32_t)arr >= 5000000u);
    TEST_ASSERT_TRUE((uint32_t)(rcr + 1u) * (uint32_t)arr < 5000000u + 65535u);
    test_bus_wait_start(5000000u);
    TEST_ASSERT_EQUAL_UINT32(arr, mock_tim1.ARR);
    TEST_ASSERT_EQUAL_UINT32(rcr, mock_tim1.RCR);
}

void test_timing_wait_plan_rule(void) {
    /* The rule, spelled out: the fewest periods the 16-bit ARR allows
     * (N = ceil(us / 65535)), then the shortest period that still covers the
     * request (ARR = ceil(us / N)). The total is never short of the request
     * and overshoots it by less than one period - and N is minimal, so the
     * wait costs the fewest timer periods the timer can express. */
    static const struct {
        uint32_t us;
        uint16_t arr;
        uint8_t rcr;
    } k_plan[] = {
        {1u, 1u, 0u}, /* one tick                        */
        {1000u, 1000u, 0u}, /* the scan-mode scheduling bridge */
        {11000u, 11000u, 0u}, /* the DS2431 EEPROM hold-off    */
        {93750u, 46875u, 1u}, /* DS18B20 9-bit  tCONV = 93.75 ms */
        {187500u, 62500u, 2u}, /* DS18B20 10-bit tCONV = 187.5 ms */
        {375000u, 62500u, 5u}, /* DS18B20 11-bit tCONV = 375 ms */
        {750000u, 62500u, 11u}, /* DS18B20 12-bit tCONV = 750 ms */
    };
    for (unsigned i = 0; i < sizeof(k_plan) / sizeof(k_plan[0]); i++) {
        uint16_t arr;
        uint8_t rcr;
        uint32_t total;
        test_bus_wait_plan(k_plan[i].us, &arr, &rcr);
        TEST_ASSERT_EQUAL_UINT16(k_plan[i].arr, arr);
        TEST_ASSERT_EQUAL_UINT8(k_plan[i].rcr, rcr);
        total = (uint32_t)(rcr + 1u) * (uint32_t)arr;
        TEST_ASSERT_TRUE(total >= k_plan[i].us);
        TEST_ASSERT_TRUE(total < k_plan[i].us + (uint32_t)arr);
    }
}

/*-------------------------------------------------------------
 *  The wait plan over the whole domain, not a table of values
 *
 *  The rule (ow_port_plan_wait) is N = ceil(us / 65535) periods of
 *  ARR = ceil(us / N) microseconds. The table test above pins the exact
 *  values the driver happens to use; the tests below pin what the rule
 *  MEANS, for every duration the timer can reach.
 *
 *  The reachable domain is 256 * 65535 = 16776960 microseconds, so the
 *  sweep is exhaustive rather than sampled - and it costs a fraction of a
 *  second. The Unity assertions stay OUT of the loop (16.8 million
 *  assertion calls would dominate the run): the sweep records the first
 *  violation and the test reports it once.
 * -----------------------------------------------------------*/
#define OW_WAIT_REACH_US (256u * 65535u)

void test_timing_wait_plan_property(void) {
    uint32_t violations = 0u;
    uint32_t bad_us = 0u;
    uint16_t bad_arr = 0u;
    uint8_t bad_rcr = 0u;

    /* us = 0 is the documented degenerate case: one tick, one period. */
    {
        uint16_t arr;
        uint8_t rcr;
        test_bus_wait_plan(0u, &arr, &rcr);
        TEST_ASSERT_EQUAL_UINT16(1u, arr);
        TEST_ASSERT_EQUAL_UINT8(0u, rcr);
    }

    for (uint32_t us = 1u; us <= OW_WAIT_REACH_US; us++) {
        uint16_t arr;
        uint8_t rcr;
        uint32_t n;
        uint32_t total;
        test_bus_wait_plan(us, &arr, &rcr);
        n = (uint32_t)rcr + 1u;
        total = n * (uint32_t)arr;
        /* I1 the total is never shorter than the request; I2 the overshoot is
         * less than one period; I3 N is minimal (fewer periods could not
         * cover the request); I4 the periods fit the timer's reach; I5 ARR is
         * minimal for that N (a shorter period could not cover the request).
         * I3 and I4 give N = ceil(us / 65535) exactly, I1 and I5 give
         * ARR = ceil(us / N) exactly. */
        if (n >= 1u && n <= 256u && arr >= 1u && total >= us &&
            (total - us) < (uint32_t)arr && ((n - 1u) * 65535u) < us &&
            (n * 65535u) >= us && (n * ((uint32_t)arr - 1u)) < us) {
            continue;
        }
        violations++;
        if (violations == 1u) {
            bad_us = us;
            bad_arr = arr;
            bad_rcr = rcr;
        }
    }

    if (violations != 0u) {
        printf("  wait plan breaks its invariants at us=%lu: ARR=%lu RCR=%lu\n",
               (unsigned long)bad_us, (unsigned long)bad_arr, (unsigned long)bad_rcr);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, violations);
}

/* The plan a request beyond the timer's reach must get: the reach itself. */
typedef struct {
    uint32_t count;
    uint32_t us;
    uint16_t arr;
    uint8_t rcr;
} wait_violation_t;

static void wait_plan_expect_clamp(uint32_t us, wait_violation_t* v) {
    uint16_t arr;
    uint8_t rcr;
    test_bus_wait_plan(us, &arr, &rcr);
    /* 256 periods of 65535 us: the reach, and not a truncated register. */
    if (((uint32_t)rcr + 1u) == 256u && arr == 65535u) {
        return;
    }
    v->count++;
    if (v->count == 1u) {
        v->us = us;
        v->arr = arr;
        v->rcr = rcr;
    }
}

void test_timing_wait_plan_clamp(void) {
    wait_violation_t v = {0u, 0u, 0u, 0u};

    /* The window right above the reach, where the clamp first bites. */
    for (uint32_t us = OW_WAIT_REACH_US + 1u; us <= OW_WAIT_REACH_US + 4096u; us++) {
        wait_plan_expect_clamp(us, &v);
    }
    /* A stride across the rest of the range, up to the last value that can
     * be added to without wrapping. */
    for (uint32_t us = OW_WAIT_REACH_US + 4097u; us <= 0xFFFFFFFFu - 65537u; us += 65537u) {
        wait_plan_expect_clamp(us, &v);
    }
    /* The top of the range, where an unclamped period would wrap the 16-bit
     * ARR around to zero. */
    for (uint32_t us = 0xFFFFFFFFu - 4095u; us < 0xFFFFFFFFu; us++) {
        wait_plan_expect_clamp(us, &v);
    }
    wait_plan_expect_clamp(0xFFFFFFFFu, &v);

    if (v.count != 0u) {
        printf("  wait plan not clamped at us=%lu: ARR=%lu RCR=%lu\n", (unsigned long)v.us,
               (unsigned long)v.arr, (unsigned long)v.rcr);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, v.count);
}

void test_timing_temperature_formula(void) {
    /* raw = 0x0164 = 356 -> 22.25°C -> 223 tenths (round-half-away-from-zero) */
    TEST_ASSERT_EQUAL_INT(223, (int)(((int32_t)0x0164 * 10 + 8) / 16));
    /* raw = 0x0000 -> 0 */
    TEST_ASSERT_EQUAL_INT(0, (int)(((int32_t)0x0000 * 10 + 8) / 16));
}

/*-------------------------------------------------------------
 *  Test: APB prescaler for TIM1 bus must be /1.
 *
 *  STM32 rule: if APB prescaler != 1, TIM clock = 2 × PCLK.
 *  This doubles the tick rate and breaks every µs-based timing
 *  constant (slots, reset pulse, conversion wait).
 *
 *  configure_system_clock() must NOT divide the APB bus feeding
 *  TIM1.  This test catches the mistake at the register level.
 *
 *  F0: TIM1 on APB2, PPRE defaults /1.  ✓
 *  F1: TIM1 on APB2, PPRE2 stays /1 (PPRE1=/2 is OK — different bus).  ✓
 *  G0: single APB bus, PPRE defaults /1.  ✓
 * -----------------------------------------------------------*/
#if defined(STM32H7) && ((OW_TIM1_MHZ) == 240) && (((OW_SYSCLK_MHZ) == 240) || ((OW_SYSCLK_MHZ) == 480))
/* Everything configure_system_clock() waits on, in the state the silicon
 * reaches when the H7 path succeeds: Rev V device, LDO selected, ACTVOSRDY
 * up, VOS0 requested, SYSCFG clocked, HSE and PLL1 locked, SYSCLK already
 * reported as PLL1. A failure test presets this, then removes exactly the
 * one flag (or arms the bounded wait) whose stage it pins. */
static void h7_clock_ready(void) {
    mock_dbgmcu.IDCODE = (0x2003u << DBGMCU_IDCODE_REV_ID_Pos) | STM32H7_DEV_ID;
    mock_rcc.CR = RCC_CR_HSERDY | RCC_CR_PLL1RDY;
    mock_rcc.CFGR = RCC_CFGR_SWS_PLL1;
    mock_rcc.APB4ENR = RCC_APB4ENR_SYSCFGEN;
    mock_pwr.CR3 = PWR_CR3_SCUEN | PWR_CR3_LDOEN;
    mock_pwr.CSR1 = PWR_CSR1_ACTVOSRDY;
    mock_pwr.D3CR = PWR_D3CR_VOSRDY;
    mock_syscfg.PWRCR = SYSCFG_PWRCR_ODEN;
}
#endif
#if defined(STM32F7)
/* Everything configure_system_clock() waits on in the state the 216MHz path
 * reaches when it succeeds: source ready, PLL locked, VOS active and both
 * over-drive stages acknowledged, SYSCLK already reported as PLL. A failure
 * test presets this, then removes exactly the flag (or arms the bounded wait)
 * whose stage it pins. */
static void f7_clock_ready(void) {
    mock_rcc.CR = RCC_CR_HSIRDY | RCC_CR_HSERDY | RCC_CR_PLLRDY;
    mock_rcc.CFGR = RCC_CFGR_SWS_PLL;
    mock_pwr.CSR1 = PWR_CSR1_VOSRDY | PWR_CSR1_ODRDY | PWR_CSR1_ODSWRDY;
}
#endif

void test_apb_prescaler_div1_for_tim1(void) {
    hw_reset_all();
    ds18b20_init();
    /* PSC must equal SYSCLK_MHZ - 1 (1µs tick at full SYSCLK) */
    TEST_ASSERT_EQUAL_UINT16(OW_TIM1_MHZ - 1, (uint16_t)mock_tim1.PSC);

#if defined(STM32F0)
    /* F0: single APB bus — PPRE must be /1 (field = 0) */
    TEST_ASSERT_EQUAL_UINT32(0, mock_rcc.CFGR & RCC_CFGR_PPRE_Msk);
#elif defined(STM32F1)
    /* F1: TIM1 on APB2 → PPRE2 must be /1 (field = 0) */
    TEST_ASSERT_EQUAL_UINT32(0, mock_rcc.CFGR & RCC_CFGR_PPRE2_Msk);
#elif defined(STM32F4)
    /* Preset the ready/status flags configure_system_clock() waits on: the mock
     * does not model hardware self-setting of HSERDY/PLLRDY/SWS. */
    mock_rcc.CR = RCC_CR_HSERDY | RCC_CR_PLLRDY;
    mock_rcc.CFGR = RCC_CFGR_SWS_PLL;
#if (OW_SYSCLK_MHZ) == 180
    /* The F446's 180MHz waits on two more flags, on the regulator instead of the
     * clock tree. The mock does not model the ramp-up either, so they are
     * preset here and the asserts below then check that the code actually
     * *enabled* over-drive - which is the part a rewrite could silently drop,
     * and unlike a missing bit on a GPIO that failure is out-of-spec silicon
     * rather than a wrong pin. */
    mock_pwr.CSR = PWR_CSR_ODRDY | PWR_CSR_ODSWRDY;
#endif
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
#if (OW_SYSCLK_MHZ) == 180
    /* PWR sits on APB1, so its clock has to be on before PWR->CR is writable.
     * Without this the two CR writes are dropped and the part runs 180MHz
     * without over-drive - still boots, just outside its rating. */
    TEST_ASSERT_EQUAL_UINT32(RCC_APB1ENR_PWREN, mock_rcc.APB1ENR & RCC_APB1ENR_PWREN);
    /* Both halves of the RM0390 §5.4.6 sequence, in order: ODEN -> ODRDY, then
     * ODSWEN -> ODSWRDY. Checking only ODEN would pass a build that waited on
     * ODRDY twice and never enabled over-drive switching. */
    TEST_ASSERT_EQUAL_UINT32(PWR_CR_ODEN, mock_pwr.CR & PWR_CR_ODEN);
    TEST_ASSERT_EQUAL_UINT32(PWR_CR_ODSWEN, mock_pwr.CR & PWR_CR_ODSWEN);
    /* 180MHz shares the 168MHz wait-state row (5 WS) but not the APB numbers:
     * the F446 allows APB1 = 45MHz and APB2 = 90MHz, so /4 and /2 are the same
     * divisors the F407 uses and reach 45/90 rather than 42/84. The whole ACR is
     * compared rather than the wait-state field alone: app.c assigns it in one
     * write, so this also pins the prefetch and cache enables, which a masked
     * read would have let drift. (The field mask is 3 bits on the F407 and 4 on
     * the F446, so there is no single mask to read it with anyway.) */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN |
                                 FLASH_ACR_LATENCY_5WS,
                             mock_flash.ACR);
#endif
    /* APB1 is /4 at 168MHz and at the F446's 180MHz, and /2 at 84MHz - /4 and /2
     * both land PCLK1 on 42MHz while 180MHz's /4 lands it on 45MHz, the F446's
     * own limit - and APB2 is /2 in all three, so TIM1 = 2 x PCLK2 = SYSCLK
     * either way, which is the 1us tick invariant. Derived from the configured
     * clock rather than hardcoded, so the 84MHz F401 and 180MHz F446 host builds
     * check their own values. */
#if (OW_SYSCLK_MHZ) == 168 || (OW_SYSCLK_MHZ) == 180
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_PPRE1_DIV4, mock_rcc.CFGR & RCC_CFGR_PPRE1_Msk);
#else
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_PPRE1_DIV2, mock_rcc.CFGR & RCC_CFGR_PPRE1_Msk);
#endif
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_PPRE2_DIV2, mock_rcc.CFGR & RCC_CFGR_PPRE2_Msk);
#if (OW_SYSCLK_MHZ) == 168 || (OW_SYSCLK_MHZ) == 84 || (OW_SYSCLK_MHZ) == 180
    /* The M divider is the one field a wrong crystal breaks silently: PLLM =
     * OW_HSE_MHZ puts the PLL input at 1MHz and PLLN = 2 x SYSCLK sets the VCO.
     * Nothing else in the suite looks at PLLCFGR, which is how an F401 on a
     * 25MHz crystal lost its M=25 and reverted to M=8 without a single test
     * objecting. An 8MHz crystal still has to give M=8/N=336 at 168MHz,
     * M=8/N=168 at 84MHz and M=8/N=360 at 180MHz; a 25MHz board gives
     * M=25/N=168. Field widths: PLLM is 5 bits, PLLN is 9. */
    TEST_ASSERT_EQUAL_UINT32(OW_HSE_MHZ,
                             (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLM_Pos) & 0x1Fu);
    TEST_ASSERT_EQUAL_UINT32(
        (OW_SYSCLK_MHZ) * 2u,
        (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLN_Pos) & 0x1FFu);
#endif
#elif defined(STM32F7)
    f7_clock_ready();
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
#if (OW_SYSCLK_MHZ) == 216
    /* PWR clock on, VOS scale 1 (0b11, not VOS_0 alone), both over-drive
     * halves enabled, 7 wait states + prefetch + ART. */
    TEST_ASSERT_EQUAL_UINT32(RCC_APB1ENR_PWREN, mock_rcc.APB1ENR & RCC_APB1ENR_PWREN);
    TEST_ASSERT_EQUAL_UINT32(3u << PWR_CR1_VOS_Pos, mock_pwr.CR1 & PWR_CR1_VOS);
    TEST_ASSERT_EQUAL_UINT32(PWR_CR1_ODEN, mock_pwr.CR1 & PWR_CR1_ODEN);
    TEST_ASSERT_EQUAL_UINT32(PWR_CR1_ODSWEN, mock_pwr.CR1 & PWR_CR1_ODSWEN);
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_ARTEN | FLASH_ACR_LATENCY_7WS,
                             mock_flash.ACR);
    /* APB1 /4 = 54MHz, APB2 /2 = 108MHz; TIM1 = 2 x PCLK2 = 216MHz. */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_PPRE1_DIV4, mock_rcc.CFGR & RCC_CFGR_PPRE1_Msk);
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_PPRE2_DIV2, mock_rcc.CFGR & RCC_CFGR_PPRE2_Msk);
#if defined(OW_F7_PLL_HSI)
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.PLLCFGR & RCC_PLLCFGR_PLLSRC_HSE);
    TEST_ASSERT_EQUAL_UINT32(16u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLM_Pos) & 0x3Fu);
    TEST_ASSERT_BITS_LOW(RCC_CR_HSEBYP | RCC_CR_HSEON, mock_rcc.CR);
#else
    TEST_ASSERT_EQUAL_UINT32(RCC_PLLCFGR_PLLSRC_HSE, mock_rcc.PLLCFGR & RCC_PLLCFGR_PLLSRC_HSE);
    TEST_ASSERT_EQUAL_UINT32(OW_HSE_MHZ, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLM_Pos) & 0x3Fu);
#if OW_F7_HSE_BYPASS
    TEST_ASSERT_BITS_HIGH(RCC_CR_HSEBYP, mock_rcc.CR);
#else
    TEST_ASSERT_BITS_LOW(RCC_CR_HSEBYP, mock_rcc.CR);
#endif
#endif
    TEST_ASSERT_EQUAL_UINT32(432u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLN_Pos) & 0x1FFu);
    TEST_ASSERT_EQUAL_UINT32(0u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLP_Pos) & 0x3u);
    TEST_ASSERT_EQUAL_UINT32(9u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLQ_Pos) & 0xFu);
    TEST_ASSERT_EQUAL_UINT32(2u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLR_Pos) & 0x7u);
#else
    /* Raw HSI16: 0 wait states + prefetch/ART, no over-drive, APB /1. */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_ARTEN, mock_flash.ACR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_pwr.CR1 & (PWR_CR1_ODEN | PWR_CR1_ODSWEN));
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR & RCC_CFGR_PPRE1_Msk);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR & RCC_CFGR_PPRE2_Msk);
#endif
#elif defined(STM32G0)
    /* G0: single APB bus — PPRE must be /1 (field = 0) */
    TEST_ASSERT_EQUAL_UINT32(0, mock_rcc.CFGR & RCC_CFGR_PPRE_Msk);
#elif defined(STM32G4)
    /* Preset the ready/status flags configure_system_clock() waits on: the mock
     * does not model hardware self-setting of HSERDY/PLLRDY. SWS is preset
     * only on the PLL path - the raw-HSI16 path must leave CFGR untouched. */
    mock_rcc.CR = RCC_CR_HSERDY | RCC_CR_PLLRDY;
#if (OW_SYSCLK_MHZ) == 170
    mock_rcc.CFGR = RCC_CFGR_SWS_PLL;
#endif
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    /* APB1 and APB2 stay /1 at every G4 clock, so TIM1 = PCLK2 = SYSCLK
     * directly - no x2 doubling (the ow_port 1us-tick invariant). */
    TEST_ASSERT_EQUAL_UINT32(0, mock_rcc.CFGR & RCC_CFGR_PPRE1_Msk);
    TEST_ASSERT_EQUAL_UINT32(0, mock_rcc.CFGR & RCC_CFGR_PPRE2_Msk);
#if (OW_SYSCLK_MHZ) == 170
    /* Range 1 Boost (PWR_CR1.VOS = 00) before the PLL starts: 170MHz is above
     * the 150MHz Range-1 ceiling, and running it there is out of spec. PWR
     * sits on APB1, so its clock has to be on before CR1 is writable -
     * without it the VOS write is dropped and the part runs 170MHz in the
     * reset scale. The mock's VOSF starts clear, so the transition wait
     * passes; asserting the write is what would catch a dropped one. */
    TEST_ASSERT_EQUAL_UINT32(RCC_APB1ENR1_PWREN, mock_rcc.APB1ENR1 & RCC_APB1ENR1_PWREN);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_pwr.CR1 & PWR_CR1_VOS);
    /* The switch write happened (SW was 0 in the preset, now PLL). */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_SW_PLL, mock_rcc.CFGR & RCC_CFGR_SW);
    /* Whole ACR compared: app.c assigns it in one write (prefetch + caches +
     * latency), so this pins all three. */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN |
                                 FLASH_ACR_LATENCY_8WS,
                             mock_flash.ACR);
    /* M = HSE/2 aims the PLL input at 4MHz (the PLLM field holds divider-1,
     * so an 8MHz crystal needs field=1 to get divider=2 -> 4MHz PLL input).
     * N = SYSCLK/2, R stays /2 (field 0) with PLLREN selecting it. Nothing
     * else in the suite looks at these fields: a wrong crystal breaks M
     * silently (the PLL never locks, or locks marginally below the 2.66MHz
     * input window), which is the F4 M-field lesson applied here. Field
     * widths: PLLM 4 bits, PLLN 7, PLLR 2. The M expectation is a literal,
     * not the code's own formula: asserting the formula proved nothing when
     * the formula itself forgot the minus-1. */
#if (OW_HSE_MHZ) == 8
    TEST_ASSERT_EQUAL_UINT32(1u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLM_Pos) & 0xFu);
#endif
    TEST_ASSERT_EQUAL_UINT32((OW_SYSCLK_MHZ) / 2u,
                             (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLN_Pos) & 0x7Fu);
    TEST_ASSERT_EQUAL_UINT32(0u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLR_Pos) & 0x3u);
    TEST_ASSERT_EQUAL_UINT32(RCC_PLLCFGR_PLLREN, mock_rcc.PLLCFGR & RCC_PLLCFGR_PLLREN);
    /* PLLSRC uses the ST selection value (HSE = both bits, HSI16 = bit 1)
     * that stm32g474xx.h and the Cube HAL agree on - not the RM table order,
     * which is why this asserts the value rather than trusting the name. */
    TEST_ASSERT_EQUAL_UINT32(RCC_PLLCFGR_PLLSRC_HSE, mock_rcc.PLLCFGR & RCC_PLLCFGR_PLLSRC);
#else
    /* Raw HSI16: nothing configured - CFGR, PLL and flash latency stay reset. */
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.PLLCFGR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_flash.ACR);
#endif
#elif defined(STM32L4)
    /* Preset the ready flags configure_system_clock() waits on: the mock does
     * not model the oscillator start or the PLL lock. SWS is preset because
     * the mock does not mirror SW -> SWS; the switch write preserves it. */
    mock_rcc.CR = RCC_CR_HSIRDY | RCC_CR_PLLRDY;
#if (OW_SYSCLK_MHZ) == 80
    mock_rcc.CFGR = RCC_CFGR_SWS_PLL;
#else
    mock_rcc.CFGR = RCC_CFGR_SWS_HSI;
#endif
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    /* APB1 and APB2 stay /1 at both L4 clocks, so TIM1 = PCLK2 = SYSCLK. */
    TEST_ASSERT_EQUAL_UINT32(0, mock_rcc.CFGR & RCC_CFGR_PPRE1_Msk);
    TEST_ASSERT_EQUAL_UINT32(0, mock_rcc.CFGR & RCC_CFGR_PPRE2_Msk);
    /* MSI is the reset clock and must be turned off after the switch. */
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_MSION);
#if (OW_SYSCLK_MHZ) == 80
    /* Range 1 (VOS = 01) before the clock: 80MHz is above the Range-2
     * ceiling, so running in the reset scale is out of spec. PWR sits on
     * APB1, so its clock has to be on before CR1 is writable. */
    TEST_ASSERT_EQUAL_UINT32(RCC_APB1ENR1_PWREN, mock_rcc.APB1ENR1 & RCC_APB1ENR1_PWREN);
    TEST_ASSERT_EQUAL_UINT32(PWR_CR1_VOS_0, mock_pwr.CR1 & PWR_CR1_VOS);
    /* The switch happened. */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_SW_PLL, mock_rcc.CFGR & RCC_CFGR_SW);
    /* 4 wait states + prefetch (RM0351 Table 10: 80MHz at Range 1). */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_4WS,
                             mock_flash.ACR);
    /* HSI16 (16MHz) / M=1 x N=10 / R=2 -> 80MHz. Field widths: PLLM 3 bits,
     * PLLN 7, PLLR 2. Asserted as literals, not the code's own formulas. */
    TEST_ASSERT_EQUAL_UINT32(0u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLM_Pos) & 0x7u);
    TEST_ASSERT_EQUAL_UINT32(10u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLN_Pos) & 0x7Fu);
    TEST_ASSERT_EQUAL_UINT32(0u, (mock_rcc.PLLCFGR >> RCC_PLLCFGR_PLLR_Pos) & 0x3u);
    TEST_ASSERT_EQUAL_UINT32(RCC_PLLCFGR_PLLREN, mock_rcc.PLLCFGR & RCC_PLLCFGR_PLLREN);
    TEST_ASSERT_EQUAL_UINT32(RCC_PLLCFGR_PLLSRC_HSI,
                             mock_rcc.PLLCFGR & RCC_PLLCFGR_PLLSRC);
#else
    /* Raw HSI16: the reset clock is MSI, so SW must move to HSI16; no PLL. */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_SW_HSI, mock_rcc.CFGR & RCC_CFGR_SW);
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN, mock_flash.ACR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.PLLCFGR);
#endif
#elif defined(STM32C5)
#if (OW_SYSCLK_MHZ) == 144
    /* HSE -> PSI at 144MHz: HSERDY and PSISRDY are presets because the mock
     * does not model the oscillator start or the PSI lock; SWS is preset to
     * PSIS (11) because the mock does not mirror SW -> SWS. */
    mock_rcc.CR1 = RCC_CR1_HSERDY | RCC_CR1_PSISRDY;
    mock_rcc.CFGR1 = RCC_CFGR1_SWS;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    /* PSI reference = 8MHz crystal (PSIREF = 001), output = 144MHz
     * (PSIFREQ = 01), source HSE (PSIREFSRC = 00). */
    TEST_ASSERT_EQUAL_UINT32(RCC_CR2_PSIREF_0 | RCC_CR2_PSIFREQ_0,
                             mock_rcc.CR2 &
                                 (RCC_CR2_PSIREFSRC | RCC_CR2_PSIREF | RCC_CR2_PSIFREQ));
    TEST_ASSERT_EQUAL_UINT32(RCC_CR1_PSISON, mock_rcc.CR1 & RCC_CR1_PSISON);
    /* 4 wait states at 144MHz (C5 encoding: LATENCY_4 = 5). */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_LATENCY_4, mock_flash.ACR);
    /* SYSCLK switched to PSIS (SW = 11). */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR1_SW, mock_rcc.CFGR1 & RCC_CFGR1_SW);
#elif (OW_SYSCLK_MHZ) == 48
    /* HSIDIV3 is the reset source: no waits, no flash change, no mux move. */
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR1 & RCC_CFGR1_SW);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_flash.ACR);
#elif (OW_SYSCLK_MHZ) == (OW_HSE_MHZ)
    /* Raw HSE: HSERDY waited on, 0 wait states, SW = HSE (10). */
    mock_rcc.CR1 = RCC_CR1_HSERDY;
    mock_rcc.CFGR1 = RCC_CFGR1_SWS_1;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_flash.ACR);
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR1_SW_1, mock_rcc.CFGR1 & RCC_CFGR1_SW);
#else
#error "test_timing: C5 console supports 144 (HSE->PSI), 48 (HSIDIV3) or HSE_MHZ (raw HSE)"
#endif
    /* APB prescalers stay at reset /1 on every C5 path: the clock code never
     * writes CFGR2, so TIM1 = PCLK2 = SYSCLK directly. */
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR2);
#elif defined(STM32H5)
#if (OW_SYSCLK_MHZ) == 64
    /* HSI-64 bring-up: flash latency + HSI divider only, no waits (HSI is
     * already running), so no failure flag and no ready-flag presetting. */
    configure_system_clock();
    /* 3 WS + prefetch in one write (covers 64MHz in every voltage range). */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_3WS,
                             mock_flash.ACR);
    /* Divider to /1: reset is /2 (32MHz SYSCLK). */
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_HSIDIV);
    /* APB prescalers stay at reset /1: TIM1 = PCLK2 = SYSCLK directly. */
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR2 &
                                     (RCC_CFGR2_HPRE | RCC_CFGR2_PPRE1 | RCC_CFGR2_PPRE2));
#elif (OW_SYSCLK_MHZ) == 250
    /* Preset the status flags the three waits poll: the mock does not model
     * the regulator ramp (VOSRDY), the oscillator start (HSERDY) or the PLL
     * lock (PLL1RDY), and all start clear, so a path that drops a wait blocks
     * here rather than passing. SWS is preset to PLL1 because the mock does
     * not mirror SW -> SWS; the switch write preserves the SWS field. */
    mock_rcc.CR = RCC_CR_HSERDY | RCC_CR_PLL1RDY;
    mock_rcc.CFGR1 = RCC_CFGR1_SWS;
    mock_pwr.VOSSR = PWR_VOSSR_VOSRDY;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    /* VOS0 (VOS = 11) raised before the clock: 250MHz is above the 180MHz
     * range-1 ceiling, so running it in the reset scale is out of spec. */
    TEST_ASSERT_EQUAL_UINT32(PWR_VOSCR_VOS, mock_pwr.VOSCR & PWR_VOSCR_VOS);
    /* 5 WS + prefetch in one write (ST RCC HAL Table 1: 190 < HCLK <= 250). */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_5WS,
                             mock_flash.ACR);
    /* SYSCLK switched to PLL1 (SW = 11). */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR1_SW, mock_rcc.CFGR1 & RCC_CFGR1_SW);
    /* The PLL input is pinned at HSE/4 = 4MHz, so M = HSE/4, N = 125 (500MHz
     * VCO), P = 2. Source is HSE (both bits), RGE = 01 (the 4..8MHz window),
     * wide VCO (VCOSEL clear) and only the P output enabled: SYSCLK is taken
     * from PLL1P, so R/Q stay off. Asserted as literals rather than the code's
     * own formulas, because a wrong crystal is exactly what these silently
     * break. Field widths: PLL1M 6 bits, PLL1N 9, PLL1P 7. */
    TEST_ASSERT_EQUAL_UINT32(
        RCC_PLL1CFGR_PLL1SRC | RCC_PLL1CFGR_PLL1RGE_1 | RCC_PLL1CFGR_PLL1PEN,
        mock_rcc.PLL1CFGR & ~RCC_PLL1CFGR_PLL1M);
    TEST_ASSERT_EQUAL_UINT32((OW_HSE_MHZ) / 4u,
                             (mock_rcc.PLL1CFGR >> RCC_PLL1CFGR_PLL1M_Pos) & 0x3Fu);
    TEST_ASSERT_EQUAL_UINT32(124u,
                             (mock_rcc.PLL1DIVR >> RCC_PLL1DIVR_PLL1N_Pos) & 0x1FFu);
    TEST_ASSERT_EQUAL_UINT32(1u,
                             (mock_rcc.PLL1DIVR >> RCC_PLL1DIVR_PLL1P_Pos) & 0x7Fu);
    /* APB prescalers stay at reset /1: TIM1 = PCLK2 = SYSCLK directly. */
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR2 &
                                     (RCC_CFGR2_HPRE | RCC_CFGR2_PPRE1 | RCC_CFGR2_PPRE2));
#elif (OW_SYSCLK_MHZ) == (OW_HSE_MHZ)
    /* Raw HSE: no PLL, 0 wait states, only HSERDY waited on. SWS is preset to
     * HSE for the same reason as the PLL path above. */
    mock_rcc.CR = RCC_CR_HSERDY;
    mock_rcc.CFGR1 = RCC_CFGR1_SWS_1;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    /* 8MHz is 0 WS in every voltage range: prefetch only, latency left 0. */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN, mock_flash.ACR);
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR1_SW_1, mock_rcc.CFGR1 & RCC_CFGR1_SW);
    /* No PLL1 programmed or started on this path. */
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.PLL1CFGR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.PLL1DIVR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_PLL1ON);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR2 &
                                     (RCC_CFGR2_HPRE | RCC_CFGR2_PPRE1 | RCC_CFGR2_PPRE2));
#endif
#elif defined(STM32U5)
#if (OW_SYSCLK_MHZ) == 160
    /* 160MHz HSE25+PLL1: HSERDY, PLL1RDY, VOSRDY and BOOSTRDY are presets
     * because the mock does not model the oscillator start, the PLL lock,
     * the regulator ramp or the EPOD booster. SWS is preset to PLL1 (11)
     * because the mock does not mirror SW -> SWS. */
    mock_rcc.CR = RCC_CR_HSERDY | RCC_CR_PLL1RDY;
    mock_rcc.CFGR1 = RCC_CFGR1_SWS;
    mock_pwr.VOSR = PWR_VOSR_VOSRDY | PWR_VOSR_BOOSTRDY;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    /* PWR is clocked from AHB3 before VOSR is written. */
    TEST_ASSERT_EQUAL_UINT32(RCC_AHB3ENR_PWREN, mock_rcc.AHB3ENR & RCC_AHB3ENR_PWREN);
    /* VOS range 1 (11) and the EPOD booster. */
    TEST_ASSERT_EQUAL_UINT32(PWR_VOSR_VOS, mock_pwr.VOSR & PWR_VOSR_VOS);
    TEST_ASSERT_EQUAL_UINT32(PWR_VOSR_BOOSTEN,
                             mock_pwr.VOSR & PWR_VOSR_BOOSTEN);
    /* 4 WS + prefetch in one write. */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_4WS,
                             mock_flash.ACR);
    /* PLL1: HSE (11), 4..8MHz input window, M = 5, MBOOST = DIV2, R enabled. */
    TEST_ASSERT_EQUAL_UINT32(
        RCC_PLL1CFGR_PLL1SRC | RCC_PLL1CFGR_PLL1RGE_1 | RCC_PLL1CFGR_PLL1REN,
        mock_rcc.PLL1CFGR & ~(RCC_PLL1CFGR_PLL1M | RCC_PLL1CFGR_PLL1MBOOST));
    TEST_ASSERT_EQUAL_UINT32(4u, (mock_rcc.PLL1CFGR >> RCC_PLL1CFGR_PLL1M_Pos) & 0xFu);
    TEST_ASSERT_EQUAL_UINT32(
        1u, (mock_rcc.PLL1CFGR >> RCC_PLL1CFGR_PLL1MBOOST_Pos) & 0xFu);
    TEST_ASSERT_EQUAL_UINT32(63u, (mock_rcc.PLL1DIVR >> RCC_PLL1DIVR_PLL1N_Pos) & 0x1FFu);
    TEST_ASSERT_EQUAL_UINT32(1u, (mock_rcc.PLL1DIVR >> RCC_PLL1DIVR_PLL1R_Pos) & 0x7Fu);
    /* SYSCLK switched to PLL1 (SW = 11). */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR1_SW, mock_rcc.CFGR1 & RCC_CFGR1_SW);
#elif (OW_SYSCLK_MHZ) == 16
    /* HSI16: the reset clock is MSI 4MHz, so the path starts HSI16,
     * waits for HSIRDY, raises the flash latency to 1 WS and switches SW to
     * HSI16 (01). HSIRDY and SWS are preset because the mock does not model
     * the oscillator start and does not mirror SW -> SWS. */
    mock_rcc.CR = RCC_CR_HSIRDY;
    mock_rcc.CFGR1 = RCC_CFGR1_SWS_0;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_PRFTEN | FLASH_ACR_LATENCY_1WS,
                             mock_flash.ACR);
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR1_SW_0, mock_rcc.CFGR1 & RCC_CFGR1_SW);
#else
#error "test_timing: U5 supports 160 (HSE25+PLL1) or 16 (HSI16)"
#endif
#elif defined(STM32H7)
#if ((OW_SYSCLK_MHZ) == 240 || (OW_SYSCLK_MHZ) == 480) && (OW_TIM1_MHZ) == 240
    /* H743 Rev V. The mock does not model PWR supply, VOS or oscillator
     * transitions, so preset their ready flags. */
    h7_clock_ready();
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_NONE, app_h7_clock_failure());
    /* Supply selection is committed before voltage scaling (HAL's
     * HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY) ordering). */
    TEST_ASSERT_EQUAL_UINT32(PWR_CR3_LDOEN,
                             mock_pwr.CR3 & (PWR_CR3_SCUEN | PWR_CR3_LDOEN | PWR_CR3_BYPASS));
    TEST_ASSERT_EQUAL_UINT32(PWR_CSR1_ACTVOSRDY,
                             mock_pwr.CSR1 & PWR_CSR1_ACTVOSRDY);
    /* VOS1 is selected before Rev V VOS0 overdrive; D3CR retains the VOS1
     * request while SYSCFG.PWRCR.ODEN activates VOS0 for HCLK=240MHz. */
    TEST_ASSERT_EQUAL_UINT32(PWR_D3CR_VOS_1 | PWR_D3CR_VOS_0,
                             mock_pwr.D3CR & PWR_D3CR_VOS);
    TEST_ASSERT_EQUAL_UINT32(SYSCFG_PWRCR_ODEN, mock_syscfg.PWRCR & SYSCFG_PWRCR_ODEN);
    TEST_ASSERT_EQUAL_UINT32(RCC_APB4ENR_SYSCFGEN, mock_rcc.APB4ENR & RCC_APB4ENR_SYSCFGEN);
    /* 4 wait states at HCLK=240MHz in Rev V VOS0. */
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_LATENCY_4WS, mock_flash.ACR);
    /* SYSCLK switched to PLL1 (SW = 011). */
    TEST_ASSERT_EQUAL_UINT32(RCC_CFGR_SW_PLL1, mock_rcc.CFGR & RCC_CFGR_SW);
    /* APB1/2/3/4 are all 120MHz; D1CPRE=/1. HCLK is 240MHz in both modes,
     * while HPRE distinguishes CPU/SYSCLK 240 from 480. APB2 timer x2 restores
     * TIM1=240MHz in either mode. */
    TEST_ASSERT_EQUAL_UINT32(RCC_D1CFGR_D1PPRE_DIV2,
                             mock_rcc.D1CFGR & RCC_D1CFGR_D1PPRE);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.D1CFGR & RCC_D1CFGR_D1CPRE);
#if (OW_SYSCLK_MHZ) == 240
    TEST_ASSERT_EQUAL_UINT32(RCC_D1CFGR_HPRE_DIV1,
                             mock_rcc.D1CFGR & RCC_D1CFGR_HPRE);
#else
    TEST_ASSERT_EQUAL_UINT32(RCC_D1CFGR_HPRE_DIV2,
                             mock_rcc.D1CFGR & RCC_D1CFGR_HPRE);
#endif
    TEST_ASSERT_EQUAL_UINT32(RCC_D2CFGR_D2PPRE1_DIV2,
                             mock_rcc.D2CFGR & RCC_D2CFGR_D2PPRE1);
    TEST_ASSERT_EQUAL_UINT32(RCC_D2CFGR_D2PPRE2_DIV2,
                             mock_rcc.D2CFGR & RCC_D2CFGR_D2PPRE2);
    TEST_ASSERT_EQUAL_UINT32(RCC_D3CFGR_D3PPRE_DIV2,
                             mock_rcc.D3CFGR & RCC_D3CFGR_D3PPRE);
    /* The PLL input is pinned at HSE/5 = 5MHz, so M = HSE/5, N = 96
     * (480MHz VCO), P = 2 or 1 for core clock 240 or 480MHz respectively.
     * Source is HSE, RGE = 10 (the 4..8MHz window,
     * RGE_2 - the H7 encoding differs from H5's), wide VCO (VCOSEL clear)
     * and only the P output enabled: SYSCLK is taken from PLL1P, so R/Q
     * stay off. Asserted as literals rather than the code's own formulas,
     * because a wrong crystal is exactly what these silently break.
     * Field widths: DIVM 6 bits, N1 9, P1 7. */
    TEST_ASSERT_EQUAL_UINT32((OW_HSE_MHZ) / 5u,
                             (mock_rcc.PLLCKSELR >> RCC_PLLCKSELR_DIVM1_Pos) & 0x3Fu);
    TEST_ASSERT_EQUAL_UINT32(RCC_PLLCKSELR_PLLSRC_HSE,
                             mock_rcc.PLLCKSELR & RCC_PLLCKSELR_PLLSRC);
    TEST_ASSERT_EQUAL_UINT32(95u,
                             (mock_rcc.PLL1DIVR >> RCC_PLL1DIVR_N1_Pos) & 0x1FFu);
#if (OW_SYSCLK_MHZ) == 240
    TEST_ASSERT_EQUAL_UINT32(1u,
                             (mock_rcc.PLL1DIVR >> RCC_PLL1DIVR_P1_Pos) & 0x7Fu);
#else
    TEST_ASSERT_EQUAL_UINT32(0u,
                             (mock_rcc.PLL1DIVR >> RCC_PLL1DIVR_P1_Pos) & 0x7Fu);
#endif
    TEST_ASSERT_EQUAL_UINT32(RCC_PLLCFGR_PLL1RGE_2 | RCC_PLLCFGR_DIVP1EN,
                             mock_rcc.PLLCFGR);

    /* Rev Y/other devices cannot use the HCLK=240MHz VOS0 setup: reject them
     * before touching PWR, HSE, or PLL. */
    hw_reset_all();
    mock_dbgmcu.IDCODE = (0x1003u << DBGMCU_IDCODE_REV_ID_Pos) | STM32H7_DEV_ID;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_DEVICE_REVISION, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_pwr.D3CR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_HSEON);

    /* Supply configuration that is already locked to something other than LDO
     * is rejected before any voltage scaling or oscillator work. */
    hw_reset_all();
    mock_dbgmcu.IDCODE = (0x2003u << DBGMCU_IDCODE_REV_ID_Pos) | STM32H7_DEV_ID;
    mock_pwr.CR3 = PWR_CR3_BYPASS; /* SCUEN clear, BYPASS set -> not LDO */
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_SUPPLY_CONFIG, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_pwr.D3CR);

    /* LDO selected but ACTVOSRDY never asserts: stop at supply ready. */
    hw_reset_all();
    mock_dbgmcu.IDCODE = (0x2003u << DBGMCU_IDCODE_REV_ID_Pos) | STM32H7_DEV_ID;
    mock_pwr.CR3 = PWR_CR3_LDOEN; /* SCUEN clear, LDO selected -> config passes */
    mock_pwr.CSR1 = 0u; /* ACTVOSRDY clear */
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_SUPPLY_READY, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_pwr.D3CR);

    /* ACTVOSRDY never asserts after the VOS1 write (normal path, no
     * retained ODEN): stop at VOS1 ready. */
    hw_reset_all();
    h7_clock_ready();
    mock_syscfg.PWRCR = 0u; /* no retained ODEN, so the retained path is skipped */
    mock_wait_fail_after(PWR_CSR1_ACTVOSRDY, PWR_CSR1_ACTVOSRDY, 1u);
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_VOS1_READY, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_HSEON);

    /* Retained ODEN path: supply passes, then the wait after clearing ODEN
     * fails, reporting VOS1 ready. */
    hw_reset_all();
    h7_clock_ready();
    /* ODEN already set: h7_clock_ready() presets it */
    mock_wait_fail_after(PWR_CSR1_ACTVOSRDY, PWR_CSR1_ACTVOSRDY, 1u);
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_VOS1_READY, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_HSEON);

    /* VOS1 passes but ACTVOSRDY never asserts after the VOS0 overdrive write. */
    hw_reset_all();
    h7_clock_ready();
    mock_syscfg.PWRCR = 0u;
    mock_wait_fail_after(PWR_CSR1_ACTVOSRDY, PWR_CSR1_ACTVOSRDY, 2u);
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_VOS0_READY, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_HSEON);

    /* Everything through VOS0 ready, then HSE never reports ready. */
    hw_reset_all();
    mock_dbgmcu.IDCODE = (0x2003u << DBGMCU_IDCODE_REV_ID_Pos) | STM32H7_DEV_ID;
    mock_pwr.CR3 = PWR_CR3_SCUEN | PWR_CR3_LDOEN;
    mock_pwr.CSR1 = PWR_CSR1_ACTVOSRDY;
    mock_pwr.D3CR = PWR_D3CR_VOSRDY;
    mock_syscfg.PWRCR = SYSCFG_PWRCR_ODEN;
    mock_rcc.APB4ENR = RCC_APB4ENR_SYSCFGEN;
    mock_rcc.CR = 0u; /* HSERDY clear */
    mock_rcc.CFGR = 0u;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_HSE_READY, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_PLL1ON);

    /* HSE ready but PLL1 never locks. */
    hw_reset_all();
    mock_dbgmcu.IDCODE = (0x2003u << DBGMCU_IDCODE_REV_ID_Pos) | STM32H7_DEV_ID;
    mock_pwr.CR3 = PWR_CR3_SCUEN | PWR_CR3_LDOEN;
    mock_pwr.CSR1 = PWR_CSR1_ACTVOSRDY;
    mock_pwr.D3CR = PWR_D3CR_VOSRDY;
    mock_syscfg.PWRCR = SYSCFG_PWRCR_ODEN;
    mock_rcc.APB4ENR = RCC_APB4ENR_SYSCFGEN;
    mock_rcc.CR = RCC_CR_HSERDY; /* HSERDY set, PLL1RDY clear */
    mock_rcc.CFGR = 0u;
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_PLL1_READY, app_h7_clock_failure());

    /* PLL locked but SYSCLK does not switch to PLL1P. */
    hw_reset_all();
    mock_dbgmcu.IDCODE = (0x2003u << DBGMCU_IDCODE_REV_ID_Pos) | STM32H7_DEV_ID;
    mock_pwr.CR3 = PWR_CR3_SCUEN | PWR_CR3_LDOEN;
    mock_pwr.CSR1 = PWR_CSR1_ACTVOSRDY;
    mock_pwr.D3CR = PWR_D3CR_VOSRDY;
    mock_syscfg.PWRCR = SYSCFG_PWRCR_ODEN;
    mock_rcc.APB4ENR = RCC_APB4ENR_SYSCFGEN;
    mock_rcc.CR = RCC_CR_HSERDY | RCC_CR_PLL1RDY;
    mock_rcc.CFGR = 0u; /* SWS stays 0, never PLL1 */
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_SYSCLK_SWITCH, app_h7_clock_failure());

    /* PLL switched, but the measured SYSCLK does not match the requested one. */
    hw_reset_all();
    h7_clock_ready();
    mock_set_clock_hz((uint32_t)(OW_SYSCLK_MHZ) * 1000000u - 1000000u, 0u);
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_CLOCK_RATE, app_h7_clock_failure());

    /* SYSCLK right, but the measured TIM1/HCLK rate does not match. */
    hw_reset_all();
    h7_clock_ready();
    mock_set_clock_hz((uint32_t)(OW_SYSCLK_MHZ) * 1000000u,
                      (uint32_t)(OW_TIM1_MHZ) * 1000000u - 1000000u);
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_CLOCK_RATE, app_h7_clock_failure());
#elif (OW_SYSCLK_MHZ) == 64 && (OW_TIM1_MHZ) == 64
    /* 64MHz raw HSI: no waits to preset (nothing can time out), no PLL, no
     * VOS change. The divider goes to /1, flash gets a conservative latency,
     * everything else stays at reset (/1 prescalers, HSI selected). */
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(1, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_NONE, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_HSIDIV);
    TEST_ASSERT_EQUAL_UINT32(FLASH_ACR_LATENCY_4WS, mock_flash.ACR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.D1CFGR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.D2CFGR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.D3CFGR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CFGR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.PLLCKSELR);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_PLL1ON);

    /* The measured HSI rate is not the 64MHz the tick was validated at. */
    hw_reset_all();
    mock_set_clock_hz(63000000u, 0u);
    configure_system_clock();
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(OW_H7_CLOCK_FAIL_HSI_CLOCK_RATE, app_h7_clock_failure());
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_HSEON);
    TEST_ASSERT_EQUAL_UINT32(0u, mock_rcc.CR & RCC_CR_PLL1ON);
#else
#error "test_timing: H7 supports 240/240, 480/240, and 64/64 MHz clocks"
#endif
#endif
}

/*-------------------------------------------------------------
 *  onewire_search_start() (onewire.c early-return guard).
 *----------------------------------------------------------*/
void test_search_start_ignored_while_running(void) {
    onewire_search_start(NULL, 1, DS18B20_SEARCH_ROM, 0);
    TEST_ASSERT_TRUE(onewire_search_active());
    /* Second start while the search owns the timer must be ignored. */
    onewire_search_start(NULL, 1, DS18B20_SEARCH_ROM, 0);
    TEST_ASSERT_TRUE(onewire_search_active());
    ds18b20_test_reset_search();
}

/*-------------------------------------------------------------
 *  The IC4F bits must be the ones the tier table in src/ow_port.h
 *  documents, not merely *some* filter.
 *
 *  ICxF is a 4-bit ladder, so almost any wrong value still
 *  configures a plausible-looking filter - it is just a
 *  different time, with no error anywhere. The F446 180MHz
 *  tier is the live example: adding IC4F_2 as well would read
 *  as "bigger filter" but is 0b1111 = fDTS/32 N=8, i.e. 1422ns
 *  rather than the 533ns of IC4F_0|IC4F_1|IC4F_3. So pin the
 *  expected value per clock instead of trusting the comment.
 *-------------------------------------------------------------*/
void test_ic4f_matches_the_documented_tier(void) {
    uint32_t expected;
    hw_reset_all();
    /* A reset goes through ow_port_capture(), which is what programs CCMR2 with
     * the filter - so run a real operation rather than reading a register that
     * nothing has touched. */
    test_bus_reset();

#if (OW_TIM1_MHZ) <= 8
    expected = TIM_CCMR2_IC4F_1; /* fCK_INT, N=4 */
#elif (OW_TIM1_MHZ) <= 16
    expected = TIM_CCMR2_IC4F_0 | TIM_CCMR2_IC4F_1; /* fCK_INT, N=8 */
#elif (OW_TIM1_MHZ) <= 72
    expected = TIM_CCMR2_IC4F_0 | TIM_CCMR2_IC4F_1 | TIM_CCMR2_IC4F_2; /* fDTS/4, N=8 */
#elif (OW_TIM1_MHZ) <= 168
    expected = TIM_CCMR2_IC4F_3; /* fDTS/8, N=6 */
#else
    expected = TIM_CCMR2_IC4F_0 | TIM_CCMR2_IC4F_1 | TIM_CCMR2_IC4F_3; /* fDTS/16, N=6 */
#endif
    TEST_ASSERT_EQUAL_UINT32(expected, mock_tim1.CCMR2 & 0xF000u);
}

#if defined(STM32F4)
/*-------------------------------------------------------------
 *  The console UART divisor must follow the APB prescalers.
 *
 *  This is the check that was missing when 180MHz was added. The
 *  divisor was a per-clock ternary chain with no 180MHz case, so
 *  it fell through to the raw-HSI default and sized BRR for
 *  PCLK2 = 180MHz when the part runs 45/90: BRR came out exactly
 *  2x too large and the console ran at ~57600 baud. A clean
 *  compile, a working UART, and a symptom ("garbage in the
 *  terminal") that reads like a bad cable rather than a wrong
 *  clock.
 *
 *  Asserted on the value rather than on the register, because the
 *  register write lives in hardware_init() - inside
 *  #if !defined(DS18B20_TEST_HARNESS), so no host build has ever
 *  compiled it on any family. That is why the arithmetic moved to
 *  app.h: this is the only reach the host suite has over it, so the
 *  expected numbers are spelled out here instead of being
 *  recomputed the same way the code computes them.
 *-------------------------------------------------------------*/
void test_console_baud_divisor(void) {
    uint32_t pclk2_expected;
    uint32_t brr_expected;
    switch ((OW_TIM1_MHZ)) {
    case 180:
        pclk2_expected = 90; /* APB2 /2 at the F446's 180MHz */
        break;
    case 168:
        pclk2_expected = 84; /* APB2 /2 at the F407's 168MHz */
        break;
    case 84:
        pclk2_expected = 42; /* APB2 /2 at the F401's 84MHz */
        break;
    default:
        pclk2_expected = (OW_SYSCLK_MHZ); /* raw HSI/HSE: APB2 stays /1 */
        break;
    }
    TEST_ASSERT_EQUAL_UINT32(pclk2_expected, (uint32_t)OW_F4_PCLK2_MHZ);

    /* 115200 baud: BRR = round(PCLK / 115200) with the register carrying
     * USARTDIV = mantissa + fraction/16. */
    brr_expected = (pclk2_expected * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_F4_CONSOLE_BRR);
    /* Sanity on the arithmetic itself: at every supported clock the divisor
     * must land in a sane BRR range. A SYSCLK-sized mistake gives ~1563 at
     * 180MHz, i.e. double this. */
    TEST_ASSERT_TRUE(brr_expected > 50u && brr_expected < 2000u);
}
#endif /* STM32F4 */

#if defined(STM32F7)
/*-------------------------------------------------------------
 *  F7 console divisor: USART3 rides APB1, so PCLK1 = 54MHz at 216MHz
 *  (PPRE1=/4) and 16MHz on the raw-HSI bring-up clock. The BRR write
 *  lives in hardware_init(), which no host build compiles, so this
 *  pins the app.h value the target actually programs.
 *-------------------------------------------------------------*/
void test_f7_console_baud_divisor(void) {
    uint32_t pclk1_expected = ((OW_SYSCLK_MHZ) == 216) ? 54u : 16u;
    uint32_t brr_expected = (pclk1_expected * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(pclk1_expected, (uint32_t)OW_F7_PCLK1_MHZ);
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_F7_CONSOLE_BRR);
    TEST_ASSERT_TRUE(brr_expected > 50u && brr_expected < 2000u);
}
#endif /* STM32F7 */

#if defined(STM32F7) && (OW_SYSCLK_MHZ) == 216
/* Every bounded wait in the F7 216MHz path must abort and name its stage. The
 * mock presets the ready flags, so without this test a rewrite could drop a
 * wait entirely and still pass the success-path clock test. */
static void f7_expect_failure(uint8_t stage) {
    TEST_ASSERT_EQUAL_UINT8(0, app_clock_ok());
    TEST_ASSERT_EQUAL_UINT8(stage, app_f7_clock_failure());
}
void test_f7_clock_failure_stages(void) {
    /* Source never reports ready. */
    hw_reset_all();
    f7_clock_ready();
#if defined(OW_F7_PLL_HSI)
    mock_rcc.CR &= ~RCC_CR_HSIRDY;
    mock_wait_fail_after(RCC_CR_HSIRDY, RCC_CR_HSIRDY, 0);
#else
    mock_rcc.CR &= ~RCC_CR_HSERDY;
    mock_wait_fail_after(RCC_CR_HSERDY, RCC_CR_HSERDY, 0);
#endif
    configure_system_clock();
#if defined(OW_F7_PLL_HSI)
    f7_expect_failure(OW_F7_CLOCK_FAIL_HSI_READY);
#else
    f7_expect_failure(OW_F7_CLOCK_FAIL_HSE_READY);
#endif
    /* PLL never locks. */
    hw_reset_all();
    f7_clock_ready();
    mock_rcc.CR &= ~RCC_CR_PLLRDY;
    mock_wait_fail_after(RCC_CR_PLLRDY, RCC_CR_PLLRDY, 0);
    configure_system_clock();
    f7_expect_failure(OW_F7_CLOCK_FAIL_PLL_READY);
    /* VOSRDY does not follow the PLL. */
    hw_reset_all();
    f7_clock_ready();
    mock_pwr.CSR1 &= ~PWR_CSR1_VOSRDY;
    mock_wait_fail_after(PWR_CSR1_VOSRDY, PWR_CSR1_VOSRDY, 0);
    configure_system_clock();
    f7_expect_failure(OW_F7_CLOCK_FAIL_VOS_READY);
    /* Over-drive enable never acknowledges. */
    hw_reset_all();
    f7_clock_ready();
    mock_pwr.CSR1 &= ~PWR_CSR1_ODRDY;
    mock_wait_fail_after(PWR_CSR1_ODRDY, PWR_CSR1_ODRDY, 0);
    configure_system_clock();
    f7_expect_failure(OW_F7_CLOCK_FAIL_OD_READY);
    /* Over-drive switching never acknowledges. ODSWRDY and HSERDY are both
     * bit 17, and the seam matches on the bit value only: let the HSE wait
     * pass first, then fail the ODSW one. The HSI build has no HSE wait. */
    hw_reset_all();
    f7_clock_ready();
    mock_pwr.CSR1 &= ~PWR_CSR1_ODSWRDY;
#if defined(OW_F7_PLL_HSI)
    mock_wait_fail_after(PWR_CSR1_ODSWRDY, PWR_CSR1_ODSWRDY, 0);
#else
    mock_wait_fail_after(PWR_CSR1_ODSWRDY, PWR_CSR1_ODSWRDY, 1);
#endif
    configure_system_clock();
    f7_expect_failure(OW_F7_CLOCK_FAIL_ODSW_READY);
    /* SYSCLK never reports the PLL as its source. */
    hw_reset_all();
    f7_clock_ready();
    mock_rcc.CFGR = 0u;
    mock_wait_fail_after(RCC_CFGR_SWS, RCC_CFGR_SWS_PLL, 0);
    configure_system_clock();
    f7_expect_failure(OW_F7_CLOCK_FAIL_SYSCLK_SWITCH);
}
#endif

#if defined(STM32G4)
/*-------------------------------------------------------------
 *  The console UART divisor must follow the APB prescalers.
 *
 *  Same gap the F4 divisor check closes: the BRR write lives in
 *  hardware_init() - inside #if !defined(DS18B20_TEST_HARNESS), so no host
 *  build has ever compiled it on any family - and a per-clock table without
 *  the new clock falls through silently. The G4 backend leaves APB2 at /1
 *  at both clocks, so PCLK2 = SYSCLK; asserting the app.h value pins that
 *  against both executables (170 default, 16 second clock).
 *-------------------------------------------------------------*/
void test_g4_console_baud_divisor(void) {
    uint32_t brr_expected;

    TEST_ASSERT_EQUAL_UINT32((OW_SYSCLK_MHZ), (uint32_t)OW_G4_PCLK2_MHZ);

    /* 115200 baud: BRR = round(PCLK / 115200). */
    brr_expected = ((OW_SYSCLK_MHZ) * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_G4_CONSOLE_BRR);
    /* Sanity on the arithmetic itself: at every supported clock the divisor
     * must land in a sane BRR range. */
    TEST_ASSERT_TRUE(brr_expected > 50u && brr_expected < 2000u);
}
#endif /* STM32G4 */

#if defined(STM32L4)
/*-------------------------------------------------------------
 *  The console UART divisor must follow the APB prescalers.
 *
 *  The BRR write lives in hardware_init() - inside
 *  #if !defined(DS18B20_TEST_HARNESS), so no host build has ever compiled it -
 *  and a per-clock table without the new clock falls through silently. The L4
 *  backend leaves APB2 at /1 at both clocks, so PCLK2 = SYSCLK; asserting the
 *  app.h value pins that against both executables (80 default, 16 second).
 *-------------------------------------------------------------*/
void test_l4_console_baud_divisor(void) {
    uint32_t brr_expected;

    TEST_ASSERT_EQUAL_UINT32((OW_SYSCLK_MHZ), (uint32_t)OW_L4_PCLK2_MHZ);

    /* 115200 baud: BRR = round(PCLK / 115200). */
    brr_expected = ((OW_SYSCLK_MHZ) * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_L4_CONSOLE_BRR);
    /* At 80MHz the divisor is 694; at 16MHz it is 139. A SYSCLK-sized
     * mistake (using the reset 4MHz MSI, say) would give 35. */
    TEST_ASSERT_TRUE(brr_expected > 50u && brr_expected < 2000u);
}
#endif /* STM32L4 */

#if defined(STM32H5)
/*-------------------------------------------------------------
 *  The console UART divisor must follow the APB prescalers.
 *
 *  Same gap the G4 divisor check closes: the BRR write lives in
 *  hardware_init() - inside #if !defined(DS18B20_TEST_HARNESS), so no host
 *  build has ever compiled it on any family. The H5 backend leaves APB2 at
 *  /1, so PCLK2 = SYSCLK; asserting the app.h value pins that.
 *-------------------------------------------------------------*/
void test_h5_console_baud_divisor(void) {
    uint32_t brr_expected;

    TEST_ASSERT_EQUAL_UINT32((OW_SYSCLK_MHZ), (uint32_t)OW_H5_PCLK2_MHZ);

    /* 115200 baud: BRR = round(PCLK / 115200). */
    brr_expected = ((OW_SYSCLK_MHZ) * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_H5_CONSOLE_BRR);
    /* Sanity on the arithmetic itself: the divisor must land in the USARTDIV
     * range the 12-bit mantissa can hold at every H5 clock - 69 at 8MHz, 556
     * at 64MHz and 2171 at 250MHz. A SYSCLK-sized mistake (using the reset
     * 32MHz HSI, say) would give ~278 at the 250MHz build. */
    TEST_ASSERT_TRUE(brr_expected > 50u && brr_expected < 4096u);
}
#endif /* STM32H5 */

#if defined(STM32C5)
/*-------------------------------------------------------------
 *  The console UART divisor must follow the APB prescalers.
 *
 *  Same gap the G4/H5 divisor checks close: the BRR write lives in
 *  hardware_init() - inside #if !defined(DS18B20_TEST_HARNESS), so no host
 *  build has ever compiled it on any family. The C5 backend leaves APB2 at
 *  /1, so PCLK2 = SYSCLK; asserting the app.h value pins that. At 144MHz the
 *  divisor is 1250, at 48MHz 417 and at 8MHz 69 - a reset-clock mistake at
 *  144MHz (using the 48MHz HSIDIV3 source) would give 417 instead.
 *-------------------------------------------------------------*/
void test_c5_console_baud_divisor(void) {
    uint32_t brr_expected;

    TEST_ASSERT_EQUAL_UINT32((OW_SYSCLK_MHZ), (uint32_t)OW_C5_PCLK2_MHZ);

    /* 115200 baud: BRR = round(PCLK / 115200). */
    brr_expected = ((OW_SYSCLK_MHZ) * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_C5_CONSOLE_BRR);
    /* Sanity on the arithmetic itself: the divisor must land in the USARTDIV
     * range the 12-bit mantissa can hold at every C5 clock. */
    TEST_ASSERT_TRUE(brr_expected > 50u && brr_expected < 4096u);
}
#endif /* STM32C5 */
#if defined(STM32U5)
/*-------------------------------------------------------------
 *  The console UART divisor must follow the APB prescalers.
 *
 *  Same gap the G4/H5/C5 divisor checks close: the BRR write lives in
 *  hardware_init() - inside #if !defined(DS18B20_TEST_HARNESS), so no host
 *  build has ever compiled it on any family. The U5 backend leaves APB2 at
 *  /1, so PCLK2 = SYSCLK; asserting the app.h value pins that. At 160MHz the
 *  divisor is 1389 and at 16MHz it is 139. */
void test_u5_console_baud_divisor(void) {
    uint32_t brr_expected;
    TEST_ASSERT_EQUAL_UINT32((OW_SYSCLK_MHZ), (uint32_t)OW_U5_PCLK2_MHZ);
    /* 115200 baud: BRR = round(PCLK / 115200). */
    brr_expected = ((OW_SYSCLK_MHZ) * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_U5_CONSOLE_BRR);
    /* Sanity on the arithmetic itself: the divisor must land in the USARTDIV
     * range the 12-bit mantissa can hold at every U5 clock. */
    TEST_ASSERT_TRUE(brr_expected > 20u && brr_expected < 4096u);
}
#endif /* STM32U5 */

#if defined(STM32H7)
/*-------------------------------------------------------------
 *  The console UART divisor must follow the APB prescalers.
 *
 *  Same gap the G4/H5 divisor checks close: the BRR write lives in
 *  hardware_init() - inside #if !defined(DS18B20_TEST_HARNESS), so no host
 *  build has ever compiled it on any family. The H7 backend divides APB2
 *  by 2, so PCLK2 = SYSCLK/2 (120MHz at 240MHz); asserting the app.h value
 *  pins that. At 120MHz the divisor is 1042 - a SYSCLK-sized mistake (using
 *  240MHz straight) would give 2083 instead. On raw HSI every prescaler
 *  stays /1, so PCLK2 = SYSCLK (64MHz, divisor 556).
 *-------------------------------------------------------------*/
void test_h7_console_baud_divisor(void) {
    uint32_t brr_expected;

#if ((OW_SYSCLK_MHZ) == 240 || (OW_SYSCLK_MHZ) == 480) && (OW_TIM1_MHZ) == 240
    TEST_ASSERT_EQUAL_UINT32(120u, (uint32_t)OW_H7_PCLK2_MHZ);

    /* 115200 baud: BRR = round(PCLK / 115200). */
    brr_expected = (120u * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_H7_CONSOLE_BRR);
    TEST_ASSERT_EQUAL_UINT32(1042u, brr_expected);
#elif (OW_SYSCLK_MHZ) == 64 && (OW_TIM1_MHZ) == 64
    TEST_ASSERT_EQUAL_UINT32((OW_SYSCLK_MHZ), (uint32_t)OW_H7_PCLK2_MHZ);

    /* 115200 baud: BRR = round(PCLK / 115200). */
    brr_expected = ((OW_SYSCLK_MHZ) * 1000000u + 57600u) / 115200u;
    TEST_ASSERT_EQUAL_UINT32(brr_expected, (uint32_t)OW_H7_CONSOLE_BRR);
    TEST_ASSERT_EQUAL_UINT32(556u, brr_expected);
#else
#error "test_timing: H7 console supports 240/240, 480/240, or 64/64 MHz"
#endif
}
#endif /* STM32H7 */

void run_test_timing(void) {
    TEST_RUN(test_timing_reset_programs_timeout_and_pulse);
    TEST_RUN(test_timing_command_programs_slot_period);
    TEST_RUN(test_timing_read_programs_72_slots);
    TEST_RUN(test_timing_wait_conversion_750ms);
    TEST_RUN(test_timing_long_wait_arr_rcr);
    TEST_RUN(test_timing_wait_plan_rule);
    TEST_RUN(test_timing_wait_plan_property);
    TEST_RUN(test_timing_wait_plan_clamp);
    TEST_RUN(test_timing_temperature_formula);
    TEST_RUN(test_apb_prescaler_div1_for_tim1);
    TEST_RUN(test_ic4f_matches_the_documented_tier);
#if defined(STM32F4)
    TEST_RUN(test_console_baud_divisor);
#endif
#if defined(STM32F7)
    TEST_RUN(test_f7_console_baud_divisor);
#if (OW_SYSCLK_MHZ) == 216
    TEST_RUN(test_f7_clock_failure_stages);
#endif
#endif
#if defined(STM32G4)
    TEST_RUN(test_g4_console_baud_divisor);
#endif
#if defined(STM32L4)
    TEST_RUN(test_l4_console_baud_divisor);
#endif
#if defined(STM32H5)
    TEST_RUN(test_h5_console_baud_divisor);
#endif
#if defined(STM32C5)
    TEST_RUN(test_c5_console_baud_divisor);
#endif
#if defined(STM32U5)
    TEST_RUN(test_u5_console_baud_divisor);
#endif
#if defined(STM32H7)
    TEST_RUN(test_h7_console_baud_divisor);
#endif
    TEST_RUN(test_search_start_ignored_while_running);
}
