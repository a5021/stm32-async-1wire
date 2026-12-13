# chips/f767zi.mk — STM32F767ZI on the NUCLEO-F767ZI (MB1137)
#
# Part identity ONLY. See chips/f103xb.mk for what does and does not belong
# here, and for the "no trailing comment on an assignment line" rule.
#
# The F7 backend is shared by the whole family as it stands: TIM1 CH3 on PA10,
# the CH4 indirect capture off TI3, and the DMA2 request pair (Stream2 CHSEL=6
# carries TIM1_CH2, Stream4 CHSEL=6 carries TIM1_CH4) map the same way on every
# F7 part, so there is no per-part code in the ow_mcu.h F7 section - only
# memory sizes, the CMSIS device layer and the clock default differ.
#
# 216MHz, HSE 8MHz + PLL. 216MHz is the part's ceiling and also the TIM1
# ceiling: APB2 is /2 (108MHz) and the APB timer doubles, so TIM1 = 216MHz =
# SYSCLK and the shared core's 1us tick stays exact. 216MHz requires
# over-drive; app.c enables VOS scale 1 and the ODEN/ODSWEN sequence.
#
# The board's HSE is the ST-LINK MCO (8MHz) driven onto PH0, so app.c starts
# HSE in bypass mode by default. A board with a real crystal can set
# -DOW_F7_HSE_BYPASS=0.
#
# 2MB flash / 384KB DMA-visible SRAM. The linker script puts everything in
# SRAM1 (0x20020000, 368KB) + SRAM2 (16KB, contiguous): the 128KB DTCM at
# 0x20000000 is CPU-only and not reachable by DMA, so a pulse or capture
# buffer placed there would silently never transfer.
#
# No J-Flash project (the bench flashes via ST-Link); ST-Link flashing and
# debugging do not need one.
# CMSIS device macro; selects stm32f767xx.h via stm32f7xx.h
CHIP_DEV_DEF = -DSTM32F767xx
CHIP_DEVICE_HDR = $(CMSIS_DEVICE_DIR)/stm32f767xx.h
CHIP_STARTUP = $(CMSIS_DEVICE_DIR)/startup_stm32f767xx.s
# 2MB flash / 384KB SRAM1+SRAM2
CHIP_LINKER = port/stm32f7/STM32F767ZI_FLASH.ld
CHIP_JFLASH =
CHIP_JDEBUG = port/stm32f7/project-f767zi.jdebug
CHIP_SVD = $(CMSIS_DEVICE_DIR)/STM32F7x7.svd
# Board oscillator: ST-LINK MCO on PH0, started in bypass mode by app.c.
CHIP_HSE_MHZ = 8
# Default build clock. Override per build with SYSCLK_MHZ=/HSE_MHZ=.
CHIP_SYSCLK_MHZ = 216
