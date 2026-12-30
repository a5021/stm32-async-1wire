#ifndef MOCK_TARGET_H
#define MOCK_TARGET_H
/* Target dispatcher for the host-test mocks: pulls in the device stand-in
 * matching the backend under test (STM32F0 / STM32F1 / STM32F3 / STM32F4 /
 * STM32F7 / STM32G0 / STM32G4 / STM32L4 / STM32C5 / STM32H5 / STM32U5 / STM32H7,
 * passed as -D by the host build). */
#if defined(STM32F0)
#include "stm32f0xx.h"
#elif defined(STM32F3)
#include "stm32f3xx.h"
#elif defined(STM32F4)
#include "stm32f4xx.h"
#elif defined(STM32F7)
#include "stm32f7xx.h"
#elif defined(STM32G0)
#include "stm32g0xx.h"
#elif defined(STM32G4)
#include "stm32g4xx.h"
#elif defined(STM32L4)
#include "stm32l4xx.h"
#elif defined(STM32C5)
#include "stm32c5xx.h"
#elif defined(STM32H5)
#include "stm32h5xx.h"
#elif defined(STM32U5)
#include "stm32u5xx.h"
#elif defined(STM32H7)
#include "stm32h7xx.h"
#else
#include "stm32f1xx.h"
#endif

/* Both backends share the same TIM1 channel roles: PWM output on CH3/CCR3
 * (preload OC3PE in CCMR2), indirect capture on CH4/CCR4 (IC4 <- TI3), and
 * the slot-end marker compare on CC2/CCR2. Only the DMA channel numbers and
 * the GPIO pin configuration differ; those live in the per-target mock
 * headers via the CMSIS instance names. */
#define MOCK_TIM_OUT_CCMR (mock_tim1.CCMR2)
#define MOCK_TIM_OUT_PE TIM_CCMR2_OC3PE
#define MOCK_TIM_OUT_CCR (mock_tim1.CCR3)
#define MOCK_TIM_MARKER_CCR (mock_tim1.CCR2)
#define MOCK_TIM_CAP_CCR (mock_tim1.CCR4)
#define MOCK_TIM_FEED_DE TIM_DIER_CC2DE
#define MOCK_TIM_CAP_DE TIM_DIER_CC4DE
#define MOCK_TIM_OUT_CCE TIM_CCER_CC3E
#define MOCK_TIM_CAP_CCE TIM_CCER_CC4E

/* --- DMA model abstraction -------------------------------------------------
 * The hw_model works on one feed and one capture channel per family. F0/F1/G0/
 * G4 use DMA1 channels with the CCR/CNDTR/CPAR/CMAR register names and 8-bit
 * memory cells; F4/F7/H7 use DMA streams with CR/NDTR/PAR/M0AR. H5/U5 GPDMA and C5
 * LPDMA use CTR1/CTR2/CBR1/CSAR/CDAR; the stream mocks union the legacy field
 * spellings valid, so the model can name a field uniformly; only the
 * ENABLE/MSIZE bit spellings and the memory-cell width genuinely differ and
 * are abstracted here. */
#define MOCK_DMA_FEED mock_feed_ch /* feed channel storage */
#define MOCK_DMA_CAP mock_dma1_ch4 /* capture channel storage */
#if defined(STM32F4) || defined(STM32F7) || defined(STM32H7)
#define MOCK_DMA_FEED_EN DMA_SxCR_EN
#define MOCK_DMA_CAP_EN DMA_SxCR_EN
#define MOCK_DMA_CAP_MSIZE_0 DMA_SxCR_MSIZE_0
#else
#define MOCK_DMA_FEED_EN DMA_CCR_EN
#define MOCK_DMA_CAP_EN DMA_CCR_EN
#define MOCK_DMA_CAP_MSIZE_0 DMA_CCR_MSIZE_0
#endif

/* --- capture-count semantics: classic CNDTR vs GPDMA/LPDMA BNDT ---
 * Classic DMA1/F4 count *transfers* in CNDTR/NDTR. H5/U5 GPDMA and C5 LPDMA
 * count *source bytes* in CBR1.BNDT: each halfword capture transfer (the
 * CCR4 source is a halfword, SDW_LOG2 = 1) consumes 2 BNDT bytes, so an
 * N-transfer capture programs the register with 2*N.  Tests therefore
 * assert the register value for N transfers through MOCK_CAP_CNDTR(), and
 * the model converts between bytes and transfers with
 * MOCK_CAP_TRANSFERS() / MOCK_CAP_BYTES_PER_XFR. The feed source is an
 * 8-bit cell (1 byte per transfer) on every family, so feed BNDT/CNDTR
 * unchanged. */
#if defined(STM32H5) || defined(STM32C5) || defined(STM32U5)
#define MOCK_CAP_BYTES_PER_XFR 2u
#define MOCK_CAP_CNDTR(n) ((n) * 2u)
#define MOCK_CAP_TRANSFERS(cndtr) ((cndtr) / 2u)
#else
#define MOCK_CAP_BYTES_PER_XFR 1u
#define MOCK_CAP_CNDTR(n) (n)
#define MOCK_CAP_TRANSFERS(cndtr) (cndtr)
#endif

/* --- bus pin state, family-neutral ------------------------------------------
 * The bus pin is PA10 on every family, but the CMSIS fields that say "alternate
 * function" and "open-drain" are spelled three different ways: F0/F4/G4 use
 * MODER10 with OTYPER for the output stage, F1 configures the pin through
 * the legacy CRH CNF10 field, and G0's CMSIS drops the R (MODE10, not
 * MODER10).
 *
 * A test that only wants to know which state the pin is in should ask through
 * these three. test_parasite.c, test_active_drive.c and test_state_machine.c
 * each carried its own copy of the spelling, and a fourth copy is what made the
 * mocks' wrong MODER10 bit field invisible - the same word in a test file reads
 * as deliberate, where a wrong value in a mock does not.
 *
 * MOCK_PIN_AT_MAX_SPEED is the F1 CRH MODE10 field; the other families have an
 * equivalent two-bit speed field in OSPEEDR, so a test asking about drive
 * strength should read that field itself - the value the driver programs is
 * pinned per family by test_port_init_contract.c. */
#if defined(STM32F1)
#define MOCK_PIN_IS_AF() (((mock_gpioa.CRH & GPIO_CRH_CNF10_1) != 0u))
#define MOCK_PIN_IS_OD() (((mock_gpioa.CRH & GPIO_CRH_CNF10_0) != 0u))
#define MOCK_PIN_IS_PP() (((mock_gpioa.CRH & GPIO_CRH_CNF10_0) == 0u))
#define MOCK_PIN_AT_MAX_SPEED() (((mock_gpioa.CRH & GPIO_CRH_MODE10) == GPIO_CRH_MODE10_1))
#else
#if defined(STM32G0) || defined(STM32H5) || defined(STM32C5) || defined(STM32U5)
#define MOCK_PIN_MODER GPIO_MODER_MODE10
#define MOCK_PIN_MODE_AF GPIO_MODER_MODE10_1
#define MOCK_PIN_MODE_AF_0 GPIO_MODER_MODE10_0
#define MOCK_PIN_OTYPE GPIO_OTYPER_OT10
#elif defined(STM32H7)
#define MOCK_PIN_MODER GPIO_MODER_MODER10
#define MOCK_PIN_MODE_AF GPIO_MODER_MODER10_1
#define MOCK_PIN_MODE_AF_0 GPIO_MODER_MODER10_0
#define MOCK_PIN_OTYPE GPIO_OTYPER_OT10
#else
#define MOCK_PIN_MODER GPIO_MODER_MODER10
#define MOCK_PIN_MODE_AF GPIO_MODER_MODER10_1
#define MOCK_PIN_MODE_AF_0 GPIO_MODER_MODER10_0
#define MOCK_PIN_OTYPE GPIO_OTYPER_OT_10
#endif
/* mode 0b10 is alternate function, which is what the timer needs on the pin */
#define MOCK_PIN_IS_AF() (((mock_gpioa.MODER & MOCK_PIN_MODE_AF) != 0u) && \
                          ((mock_gpioa.MODER & MOCK_PIN_MODE_AF_0) == 0u))
#define MOCK_PIN_IS_OD() (((mock_gpioa.OTYPER & MOCK_PIN_OTYPE) != 0u))
#define MOCK_PIN_IS_PP() (((mock_gpioa.OTYPER & MOCK_PIN_OTYPE) == 0u))
#endif
#endif /* MOCK_TARGET_H */
