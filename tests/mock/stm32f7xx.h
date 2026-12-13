#ifndef STM32F7XX_MOCK_H
#define STM32F7XX_MOCK_H
/* Host-build stand-in for the STM32F7 CMSIS device header.
 * Provides just enough register types, instance symbols and bit-field
 * constants for the DS18B20 driver and the F7 clock path, plus the compiler
 * helpers they expect. Register/bit names follow the real stm32f767xx.h
 * spelling (DMA_Stream_TypeDef with CR/NDTR/PAR/M0AR, DMA_SxCR_*, MODER/
 * OTYPER/AFR, RCC_AHB1ENR, RCC_APB2ENR, PWR_CR1/PWR_CSR1, USART v2
 * ISR/TDR) so tests catch wrong-symbol bugs.
 *
 * DMA streams: DMA2_Stream2 (feed, TIM1_CH2) and DMA2_Stream4 (capture,
 * TIM1_CH4), each with CHSEL=6, exactly like the F4 backend. The stream
 * struct keeps the legacy F1-style field aliases (CCR/CNDTR/CPAR/CMAR) in
 * anonymous unions so the target-agnostic hw_model and the register-level
 * tests read one storage through either spelling.
 *
 * Defines the family macro like the real stm32f7xx.h so the ow_board.h
 * PlatformIO/CubeMX fallback path is exercised on the host too. */
#define STM32F7 1
#include "mock_port_hooks.h"
#include "ow_config.h"
#include <stdint.h>
/* --- Register types (host mocks, one instance each) --- */
typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t SMCR;
    volatile uint32_t DIER;
    volatile uint32_t SR;
    volatile uint32_t EGR;
    volatile uint32_t CCMR1;
    volatile uint32_t CCMR2;
    volatile uint32_t CCER;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ARR;
    volatile uint8_t RCR;
    volatile uint32_t CCR1;
    volatile uint32_t CCR2;
    volatile uint32_t CCR3;
    volatile uint32_t CCR4;
    volatile uint32_t BDTR;
    volatile uint32_t DCR;
    volatile uint32_t DMAR;
} TIM1_TypeDef;
/* DMA stream registers: real F7 spelling CR/NDTR/PAR/M0AR, with the legacy
 * F1-style names exposed as aliases to the same storage. */
typedef struct {
    union {
        volatile uint32_t CR;
        volatile uint32_t CCR;
    };
    union {
        volatile uint32_t NDTR;
        volatile uint32_t CNDTR;
    };
    union {
        volatile uint32_t PAR;
        volatile uint32_t CPAR;
    };
    union {
        volatile uint32_t M0AR;
        volatile uint32_t CMAR;
    };
} DMA_Stream_TypeDef;
typedef DMA_Stream_TypeDef DMA1_Channel_TypeDef;
typedef struct {
    volatile uint32_t LISR;
    volatile uint32_t HISR;
    volatile uint32_t LIFCR;
    volatile uint32_t HIFCR;
} DMA_TypeDef;
typedef struct {
    volatile uint32_t MODER;
    volatile uint32_t OTYPER;
    volatile uint32_t OSPEEDR;
    volatile uint32_t PUPDR;
    volatile uint32_t IDR;
    volatile uint32_t ODR;
    volatile uint32_t BSRR;
    volatile uint32_t LCKR;
    volatile uint32_t AFR[2];
} GPIO_TypeDef;
typedef struct {
    volatile uint32_t CR;
    volatile uint32_t PLLCFGR;
    volatile uint32_t CFGR;
    volatile uint32_t CIR;
    volatile uint32_t AHB1ENR;
    volatile uint32_t APB1ENR;
    volatile uint32_t APB2ENR;
} RCC_TypeDef;
/* Power control: VOS scale 1 and the over-drive pair used by the 216MHz path.
 * F7 has CR1/CSR1/CR2/CSR2; only the first pair is touched here. */
typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t CSR1;
    volatile uint32_t CR2;
    volatile uint32_t CSR2;
} PWR_TypeDef;
typedef struct {
    volatile uint32_t ACR;
    volatile uint32_t KEYR;
    volatile uint32_t OPTKEYR;
    volatile uint32_t SR;
    volatile uint32_t CR;
    volatile uint32_t OPTCR;
} FLASH_TypeDef;
/* USART v2 (F7): ISR/TDR, not the F1/F4 SR/DR pair. */
typedef struct {
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t CR3;
    volatile uint32_t BRR;
    volatile uint32_t GTPR;
    volatile uint32_t RTOR;
    volatile uint32_t RQR;
    volatile uint32_t ISR;
    volatile uint32_t ICR;
    volatile uint32_t RDR;
    volatile uint32_t TDR;
} USART_TypeDef;
/* Instances: pointers so the port core's (*TIM1), (*DMA2_Stream2), etc. work. */
extern TIM1_TypeDef mock_tim1;
extern DMA_Stream_TypeDef mock_dma1_ch4; /* DMA2_Stream4: CC4 capture */
extern DMA_Stream_TypeDef mock_feed_ch; /* DMA2_Stream2: CC2 slot-end feed */
extern DMA_TypeDef mock_dma2;
extern GPIO_TypeDef mock_gpioa;
extern RCC_TypeDef mock_rcc;
extern USART_TypeDef mock_usart1;
extern USART_TypeDef mock_usart3;
extern FLASH_TypeDef mock_flash;
extern PWR_TypeDef mock_pwr;
#define TIM1 (&mock_tim1)
#define DMA2_Stream2 (&mock_feed_ch)
#define DMA2_Stream4 (&mock_dma1_ch4)
#define DMA2 (&mock_dma2)
#define GPIOA (&mock_gpioa)
#define RCC (&mock_rcc)
#define USART1 (&mock_usart1)
#define USART3 (&mock_usart3)
#define FLASH (&mock_flash)
#define PWR (&mock_pwr)
/* --- Bit-field constants used by the driver (F7 spellings) --- */
#define RCC_AHB1ENR_GPIOAEN 0x00000001u
#define RCC_AHB1ENR_GPIOBEN 0x00000002u
#define RCC_AHB1ENR_GPIODEN 0x00000008u
#define RCC_AHB1ENR_DMA2EN 0x00400000u
#define RCC_APB2ENR_TIM1EN 0x00000001u
#define RCC_APB2ENR_USART1EN 0x00000010u
#define RCC_APB1ENR_PWREN 0x10000000u
#define RCC_APB1ENR_USART3EN 0x00040000u
#define RCC_CR_HSION 0x00000001u
#define RCC_CR_HSIRDY 0x00000002u
#define RCC_CR_HSEON 0x00010000u
#define RCC_CR_HSERDY 0x00020000u
#define RCC_CR_HSEBYP 0x00040000u
#define RCC_CR_PLLON 0x01000000u
#define RCC_CR_PLLRDY 0x02000000u
#define RCC_PLLCFGR_PLLSRC_HSE 0x00400000u
#define RCC_PLLCFGR_PLLM_Pos 0u
#define RCC_PLLCFGR_PLLN_Pos 6u
#define RCC_PLLCFGR_PLLP_Pos 16u
#define RCC_PLLCFGR_PLLQ_Pos 24u
#define RCC_PLLCFGR_PLLR_Pos 28u
#define RCC_CFGR_SW 0x00000003u
#define RCC_CFGR_SW_PLL 0x00000002u
#define RCC_CFGR_SWS 0x0000000Cu
#define RCC_CFGR_SWS_PLL 0x00000008u
#define RCC_CFGR_HPRE 0x000000F0u
#define RCC_CFGR_HPRE_DIV1 0x00000000u
#define RCC_CFGR_PPRE1 0x00001C00u
#define RCC_CFGR_PPRE1_Msk 0x00001C00u
#define RCC_CFGR_PPRE1_DIV4 0x00001400u
#define RCC_CFGR_PPRE2 0x0000E000u
#define RCC_CFGR_PPRE2_Msk 0x0000E000u
#define RCC_CFGR_PPRE2_DIV2 0x00008000u
#define FLASH_ACR_PRFTEN 0x00000100u
#define FLASH_ACR_ARTEN 0x00000200u
#define FLASH_ACR_LATENCY_0WS 0x00000000u
#define FLASH_ACR_LATENCY_5WS 0x00000005u
#define FLASH_ACR_LATENCY_7WS 0x00000007u
#define PWR_CR1_VOS 0x0000C000u
#define PWR_CR1_VOS_Pos 14u
#define PWR_CR1_ODEN 0x00010000u
#define PWR_CR1_ODSWEN 0x00020000u
#define PWR_CSR1_VOSRDY 0x00004000u
#define PWR_CSR1_ODRDY 0x00010000u
#define PWR_CSR1_ODSWRDY 0x00020000u
#define GPIO_MODER_MODER10 0x00300000u
#define GPIO_MODER_MODER10_0 0x00100000u
#define GPIO_MODER_MODER10_1 0x00200000u
#define GPIO_OTYPER_OT_10 0x00000400u
#define GPIO_OTYPER_OT10 0x00000400u
#define GPIO_OSPEEDR_OSPEEDR10 0x00300000u
#define GPIO_OSPEEDR_OSPEEDR10_Pos 20u
#define GPIO_AFRH_AFRH2 0x00000F00u
#define GPIO_AFRH_AFRH2_Pos 8u
#define USART_ISR_TXE 0x00000080u
#define USART_CR1_TE 0x00000008u
#define USART_CR1_UE 0x00000001u
#define TIM_BDTR_MOE 0x00008000u
#define TIM_EGR_UG 0x00000001u
#define TIM_SR_UIF 0x00000001u
#define TIM_SR_CC4OF 0x00001000u
#define TIM_CR1_CEN 0x00000001u
#define TIM_CR1_URS 0x00000004u
#define TIM_CR1_OPM 0x00000008u
#define TIM_CCMR2_OC3M_0 0x00000010u
#define TIM_CCMR2_OC3M_1 0x00000020u
#define TIM_CCMR2_OC3M_2 0x00000040u
#define TIM_CCMR2_OC3PE 0x00000008u
#define TIM_CCMR2_CC4S_1 0x00000200u
#define TIM_CCMR2_IC4F_0 0x00001000u
#define TIM_CCMR2_IC4F_1 0x00002000u
#define TIM_CCMR2_IC4F_2 0x00004000u
#define TIM_CCMR2_IC4F_3 0x00008000u
#define TIM_CCER_CC3E 0x00000100u
#define TIM_CCER_CC4E 0x00001000u
#define TIM_DIER_CC2DE 0x00000400u
#define TIM_DIER_CC4DE 0x00001000u
#define TIM_DIER_UIE 0x00000001u
#define DMA_SxCR_EN 0x00000001u
#define DMA_SxCR_DIR_0 0x00000040u
#define DMA_SxCR_MINC 0x00000400u
#define DMA_SxCR_PSIZE_0 0x00000800u
#define DMA_SxCR_MSIZE_0 0x00002000u
#define DMA_SxCR_MSIZE_1 0x00004000u
#define DMA_SxCR_PL_1 0x00020000u
#define DMA_SxCR_CHSEL_Pos 25U
/* F7 LIFCR leaves bits 12..15 reserved: stream2 starts at bit 16 (not the
 * F4's bit 12), stream3 at 22. Values from stm32f767xx.h. */
#define DMA_LIFCR_CFEIF2 0x00010000u
#define DMA_LIFCR_CDMEIF2 0x00040000u
#define DMA_LIFCR_CTEIF2 0x00080000u
#define DMA_LIFCR_CHTIF2 0x00100000u
#define DMA_LIFCR_CTCIF2 0x00200000u
#define DMA_HIFCR_CFEIF4 0x00000001u
#define DMA_HIFCR_CDMEIF4 0x00000004u
#define DMA_HIFCR_CTEIF4 0x00000008u
#define DMA_HIFCR_CHTIF4 0x00000010u
#define DMA_HIFCR_CTCIF4 0x00000020u
#define DMA_CCR_EN DMA_SxCR_EN
#define DMA_CCR_DIR DMA_SxCR_DIR_0
#define DMA_CCR_MINC DMA_SxCR_MINC
#define DMA_CCR_PSIZE_0 DMA_SxCR_PSIZE_0
#define DMA_CCR_MSIZE_0 DMA_SxCR_MSIZE_0
#define DMA_CCR_MSIZE_1 DMA_SxCR_MSIZE_1
/* --- Compiler helpers the driver expects from CMSIS --- */
#ifndef __STATIC_FORCEINLINE
#define __STATIC_FORCEINLINE static __attribute__((always_inline)) inline
#endif
#ifndef __STATIC_INLINE
#define __STATIC_INLINE static inline
#endif
#ifndef __WEAK
#define __WEAK __attribute__((weak))
#endif
#define __DSB() ((void)0)
/* Low-power WFE stubs: see mock_lowpower.h. */
#define MOCK_TIM1_UP_IRQ_VALUE 25
#include "mock_lowpower.h"
#define TIM1_UP_TIM10_IRQn MOCK_TIM1_UP_IRQn
#endif /* STM32F7XX_MOCK_H */
