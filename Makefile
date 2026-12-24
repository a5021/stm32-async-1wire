# Select the example application:
#   0_dma_pressure      (diagnostic: feed-channel margin under memory load)
#   1_basic             (single sensor, Skip ROM)
#   2_device_search     (device search + per-device polling)
#   3_round_robin       (device search + sequential polling of every sensor)
#   4_scan_mode         (device search + simultaneous broadcast conversion)
#   5_commands          (device search + command transactions: ROM, power supply,
#                        TH/TL, Copy/Recall EEPROM)
#   6_statistics        (device search + sequential polling with signal statistics)
#   7_low_power         (device search + WFE sleep on long stages)
#   8_ds2431            (DS2431 EEPROM: Read/Write/Read/Copy Scratchpad cycle)
#   make                     -> builds 1_basic   (ds18b20_1_basic.elf)
#   make APP=0_dma_pressure  -> builds 0_dma_pressure
#   make APP=2_device_search -> builds 2_device_search
#   make APP=3_round_robin   -> builds 3_round_robin
#   make APP=4_scan_mode     -> builds 4_scan_mode
#   make APP=5_commands      -> builds 5_commands
#   make APP=6_statistics    -> builds 6_statistics
#   make APP=7_low_power     -> builds 7_low_power
#   make APP=8_ds2431        -> builds 8_ds2431
APP ?= 1_basic
ifeq ($(filter $(APP),0_dma_pressure 1_basic 2_device_search 3_round_robin 4_scan_mode 5_commands 6_statistics 7_low_power 8_ds2431 9_multi),)
$(error APP must be '0_dma_pressure', '1_basic', '2_device_search', '3_round_robin', '4_scan_mode', '5_commands', '6_statistics', '7_low_power', '8_ds2431' or '9_multi')
endif

# 6_statistics is the signal-statistics example: enable the optional stats module by
# default and widen the stats window to 5000 measurement rounds.  Parasite power is
# deliberately NOT set here (it is bus-hardware dependent) — pass EXT="-DOW_PARASITE_POWER=1"
# when the 1-Wire bus is parasite-powered.
ifeq ($(APP),6_statistics)
# Only OW_STATS_ENABLE is forced: the dump period (STATS_DUMP_SWEEPS) is defined
# once, in the example's own source, so it is reachable and overridable. Forcing
# it here with `override ... +=` also defeated any value passed as EXT=..., since
# the appended define lands last on the command line and the last one wins.
override EXT += -DOW_STATS_ENABLE=1
endif

# Define the name of the project target and the build directory
TARGET = ds18b20_$(APP)
BUILD_DIR = build

# CMSIS directory structure for third-party build dependencies
CMSIS_CORE_DIR   = CMSIS/core
CMSIS_DEVICE_DIR = CMSIS/device

# Define the C source files, assembly source file, linker script, and preprocessor definitions
# OW_MCU selects one exact STMicroelectronics device macro and is the primary
# selector: f0 STM32F030x6, f1 STM32F103xB, f3 STM32F303xC, f4 STM32F407xx /
# STM32F401xC / STM32F446xx, f7 STM32F767xx, g0 STM32G031xx, g4 STM32G474xx,
# l4 STM32L476xx, c5 STM32C552xx, h5 STM32H503xx, u5 STM32U585xx,
# h7 STM32H743xx.
#   make OW_MCU=STM32F030x6
#   make OW_MCU=STM32L476xx APP=1_basic SYSCLK_MHZ=16
#   make OW_MCU=STM32H503xx APP=2_device_search SYSCLK_MHZ=250 HSE_MHZ=8
#   make OW_MCU=STM32H743xx APP=2_device_search SYSCLK_MHZ=480 TIM1_MHZ=240
#   make OW_MCU=STM32F767xx APP=2_device_search
#   make OW_MCU=STM32F767xx APP=6_statistics EXT="-DOW_F7_PLL_HSI -DOW_PARASITE_POWER=1"
# OW_TARGET selects the MCU family and remains accepted for compatibility:
# f0 (STM32F030x6), f1 (STM32F103xB, default),
# f3 (STM32F303xC), f4 (STM32F407xx / STM32F401 family), f7 (STM32F767xx),
# g0 (STM32G031xx), g4 (STM32G474CB, e.g. the WeAct G474 Long),
# l4 (STM32L476RG, e.g. the NUCLEO-L476RG), c5 (STM32C552xx),
# h5 (STM32H503xx), u5 (STM32U585xx) or h7 (STM32H743xx).
#   make                -> F1 firmware
#   make OW_TARGET=f0   -> F0 firmware
#   make OW_TARGET=f3   -> F3 firmware (STM32F303VC, e.g. the F3-DISCOVERY)
#   make OW_TARGET=g0   -> G0 firmware
#   make OW_TARGET=f4   -> F4 firmware (default part f407xx)
#   make OW_TARGET=f7   -> F7 firmware (default part f767zi)
#   make OW_TARGET=g4   -> G4 firmware (default part g474cb)
#   make OW_TARGET=l4   -> L4 firmware (default part l476rg)
#   make OW_TARGET=c5   -> C5 firmware (default part c552ce)
#   make OW_TARGET=h5   -> H5 firmware (default part h503cb)
#   make OW_TARGET=u5   -> U5 firmware (default part u585ci)
#   make OW_TARGET=h7   -> H7 firmware (default part h743vi)
#
# OW_CHIP selects the part *within* the family and remains accepted for
# compatibility; its value is the name of a
# chips/<part>.mk file, which carries the part identity (CMSIS device macro,
# device header, startup file, linker script, debugger projects, SVD and the
# default system clock). Everything shared by a whole family stays here.
#   make OW_TARGET=f4 OW_CHIP=f401xc
#
# OW_MCU is the primary selector. OW_TARGET and OW_CHIP remain accepted for
# compatibility, but when OW_MCU is set they must either be unset or agree
# with it. Board-level defaults stay in the selected chips/<part>.mk for now.
OW_MCU ?=
OW_KNOWN_MCUS = STM32F030x6 STM32F103xB STM32F303xC STM32F407xx STM32F401xC STM32F446xx STM32F767xx STM32G031xx STM32G474xx STM32L476xx STM32C552xx STM32H503xx STM32U585xx STM32H743xx
OW_MCU_TARGET_STM32F030x6 = f0
OW_MCU_CHIP_STM32F030x6 = f030x6
OW_MCU_TARGET_STM32F103xB = f1
OW_MCU_CHIP_STM32F103xB = f103xb
OW_MCU_TARGET_STM32F303xC = f3
OW_MCU_CHIP_STM32F303xC = f303xc
OW_MCU_TARGET_STM32F407xx = f4
OW_MCU_CHIP_STM32F407xx = f407xx
OW_MCU_TARGET_STM32F401xC = f4
OW_MCU_CHIP_STM32F401xC = f401xc
OW_MCU_TARGET_STM32F446xx = f4
OW_MCU_CHIP_STM32F446xx = f446xx
OW_MCU_TARGET_STM32F767xx = f7
OW_MCU_CHIP_STM32F767xx = f767zi
OW_MCU_TARGET_STM32G031xx = g0
OW_MCU_CHIP_STM32G031xx = g031xx
OW_MCU_TARGET_STM32G474xx = g4
OW_MCU_CHIP_STM32G474xx = g474cb
OW_MCU_TARGET_STM32L476xx = l4
OW_MCU_CHIP_STM32L476xx = l476rg
OW_MCU_TARGET_STM32C552xx = c5
OW_MCU_CHIP_STM32C552xx = c552ce
OW_MCU_TARGET_STM32H503xx = h5
OW_MCU_CHIP_STM32H503xx = h503cb
OW_MCU_TARGET_STM32U585xx = u5
OW_MCU_CHIP_STM32U585xx = u585ci
OW_MCU_TARGET_STM32H743xx = h7
OW_MCU_CHIP_STM32H743xx = h743vi
OW_TARGET_ORIGIN := $(origin OW_TARGET)
OW_CHIP_ORIGIN := $(origin OW_CHIP)
ifneq ($(OW_MCU),)
ifeq ($(filter $(OW_MCU),$(OW_KNOWN_MCUS)),)
$(error OW_MCU='$(OW_MCU)' is not a known MCU. Use one of: $(OW_KNOWN_MCUS))
endif
OW_MCU_TARGET := $(OW_MCU_TARGET_$(OW_MCU))
OW_MCU_CHIP := $(OW_MCU_CHIP_$(OW_MCU))
ifeq ($(OW_MCU_TARGET),)
$(error internal error: OW_MCU='$(OW_MCU)' has no target mapping)
endif
ifeq ($(OW_MCU_CHIP),)
$(error internal error: OW_MCU='$(OW_MCU)' has no part mapping)
endif
ifneq ($(OW_TARGET_ORIGIN),undefined)
ifneq ($(OW_TARGET),$(OW_MCU_TARGET))
$(error OW_TARGET='$(OW_TARGET)' conflicts with OW_MCU='$(OW_MCU)' (expected '$(OW_MCU_TARGET)'))
endif
else
OW_TARGET := $(OW_MCU_TARGET)
endif
ifneq ($(OW_CHIP_ORIGIN),undefined)
ifneq ($(OW_CHIP),$(OW_MCU_CHIP))
$(error OW_CHIP='$(OW_CHIP)' conflicts with OW_MCU='$(OW_MCU)' (expected '$(OW_MCU_CHIP)'))
endif
else
OW_CHIP := $(OW_MCU_CHIP)
endif
endif
ifeq ($(OW_TARGET),)
ifeq ($(OW_TARGET_ORIGIN),undefined)
OW_TARGET := f1
endif
endif
# An unknown OW_TARGET or OW_CHIP is a hard error. It used to fall through to
# the F1 branch and build the wrong part with a valid-looking binary, which is
# worse than not building at all. An explicitly empty OW_TARGET is still an
# error; only an unset OW_TARGET receives the F1 default. A typo such as
# OW_TARGET=f401-84 therefore cannot silently compile a Blue Pill.
OW_KNOWN_TARGETS = f0 f1 f3 f4 f7 g0 g4 l4 c5 h5 u5 h7
# Host-test families: every backend has a register mock and runs the full
# suite. test-all-families walks this list, so a new backend is added here
# once its mock exists.
OW_HOST_TEST_TARGETS = f0 f1 f3 f4 f7 g0 g4 l4 c5 h5 u5 h7
ifeq ($(filter $(OW_TARGET),$(OW_KNOWN_TARGETS)),)
$(error OW_TARGET='$(OW_TARGET)' is not a known family. Use one of: $(OW_KNOWN_TARGETS))
endif
ifeq ($(OW_TARGET),f0)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32f0xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m0 -mthumb
else ifeq ($(OW_TARGET),g0)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32g0xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m0plus -mthumb
else ifeq ($(OW_TARGET),f4)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32f4xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m4 -mthumb
else ifeq ($(OW_TARGET),f3)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32f3xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m4 -mthumb
else ifeq ($(OW_TARGET),g4)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32g4xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m4 -mthumb
else ifeq ($(OW_TARGET),l4)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32l4xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m4 -mthumb
else ifeq ($(OW_TARGET),c5)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32c5xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m33 -mthumb
else ifeq ($(OW_TARGET),h5)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32h5xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m33 -mthumb
else ifeq ($(OW_TARGET),u5)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32u5xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
# -mcmse: STM32U5 has TrustZone. Compiling secure (the reset state on every
# TZEN setting) makes the CMSIS aliases resolve to the *_S peripherals, so the
# port does not depend on the option-byte state of the part.
MCU = -mcpu=cortex-m33 -mthumb -mcmse
else ifeq ($(OW_TARGET),f7)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32f7xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m7 -mthumb
else ifeq ($(OW_TARGET),h7)
SRC = $(CMSIS_DEVICE_DIR)/system_stm32h7xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m7 -mthumb
else
SRC = $(CMSIS_DEVICE_DIR)/system_stm32f1xx.c examples/$(APP)/main.c src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c examples/app/app.c src/ow_stats.c examples/app/syscall.c
MCU = -mcpu=cortex-m3 -mthumb
endif

# Part selection: pull the part identity in from chips/<part>.mk. The default
# part per family is the one its OW_TARGET name refers to.
ifeq ($(OW_TARGET),f0)
OW_CHIP ?= f030x6
else ifeq ($(OW_TARGET),f3)
OW_CHIP ?= f303xc
else ifeq ($(OW_TARGET),f4)
OW_CHIP ?= f407xx
else ifeq ($(OW_TARGET),g0)
OW_CHIP ?= g031xx
else ifeq ($(OW_TARGET),g4)
OW_CHIP ?= g474cb
else ifeq ($(OW_TARGET),l4)
OW_CHIP ?= l476rg
else ifeq ($(OW_TARGET),c5)
OW_CHIP ?= c552ce
else ifeq ($(OW_TARGET),h5)
OW_CHIP ?= h503cb
else ifeq ($(OW_TARGET),u5)
OW_CHIP ?= u585ci
else ifeq ($(OW_TARGET),f7)
OW_CHIP ?= f767zi
else ifeq ($(OW_TARGET),h7)
OW_CHIP ?= h743vi
else
OW_CHIP ?= f103xb
endif
CHIP_MK = chips/$(OW_CHIP).mk
ifeq ($(wildcard $(CHIP_MK)),)
$(error OW_CHIP='$(OW_CHIP)' has no $(CHIP_MK). Known parts: $(patsubst chips/%.mk,%,$(wildcard chips/*.mk)))
endif
include $(CHIP_MK)

# A comment at the end of an assignment line leaves the whitespace in front of
# '#' inside the value, which silently turns every path below into a name that
# does not exist. Strip once here so a part file written that way still works.
CHIP_DEV_DEF := $(strip $(CHIP_DEV_DEF))
CHIP_DEVICE_HDR := $(strip $(CHIP_DEVICE_HDR))
CHIP_STARTUP := $(strip $(CHIP_STARTUP))
CHIP_LINKER := $(strip $(CHIP_LINKER))
CHIP_JFLASH := $(strip $(CHIP_JFLASH))
CHIP_JDEBUG := $(strip $(CHIP_JDEBUG))
CHIP_SVD := $(strip $(CHIP_SVD))
CHIP_SYSCLK_MHZ := $(strip $(CHIP_SYSCLK_MHZ))

# The part file is authoritative for its own CMSIS macro. For known exact
# macros, require the selected family to match the part, even when OW_MCU was
# not used. Unknown/custom part files keep the previous behaviour.
OW_PART_MACRO := $(patsubst -D%,%,$(CHIP_DEV_DEF))
OW_PART_TARGET := $(OW_MCU_TARGET_$(OW_PART_MACRO))
ifneq ($(OW_PART_TARGET),)
ifneq ($(OW_PART_TARGET),$(OW_TARGET))
$(error OW_CHIP='$(OW_CHIP)' belongs to OW_TARGET='$(OW_PART_TARGET)', not OW_TARGET='$(OW_TARGET)')
endif
endif

# Crystal (HSE) frequency of the *board*, F3, F4, G4, H5 and H7 only. Not part identity: a
# part file may carry a default for the board it is named after, and HSE_MHZ=
# on the command line wins for any other board.
CHIP_HSE_MHZ := $(strip $(CHIP_HSE_MHZ))

ASM = $(CHIP_STARTUP)
# The C5 DFP ships its CMSIS startup as C, not assembly. Compile it through the
# normal C rule and leave the assembler list empty; the file's basename still
# comes from CHIP_STARTUP, so EXTERNAL_DEPS and the linker-script checks keep
# working unchanged.
ifneq ($(filter %.c,$(ASM)),)
SRC += $(CHIP_STARTUP)
ASM :=
endif
LDS = $(CHIP_LINKER)
JFLASH = $(CHIP_JFLASH)
JDEBUG = $(CHIP_JDEBUG)
DEF = $(CHIP_DEV_DEF)
# The part's own clock default; SYSCLK_MHZ still wins when passed explicitly
# (e.g. 16 for a board without an HSE crystal).
ifndef SYSCLK_MHZ
DEF += -DOW_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ)
endif
ifneq ($(CHIP_HSE_MHZ),)
ifndef HSE_MHZ
DEF += -DOW_HSE_MHZ=$(CHIP_HSE_MHZ)
endif
endif
INC = -I. -Iinc -Iexamples/app -I$(CMSIS_CORE_DIR) -I$(CMSIS_DEVICE_DIR)

# Per-app USART1 TX ring buffer size (power of two), overrides the app.h default
UART_TX_SIZE_0_dma_pressure = 256
UART_TX_SIZE_1_basic        = 128
UART_TX_SIZE_2_device_search = 256
UART_TX_SIZE_3_round_robin  = 256
UART_TX_SIZE_4_scan_mode    = 256
UART_TX_SIZE_5_commands     = 256
UART_TX_SIZE_6_statistics    = 1024
UART_TX_SIZE_7_low_power    = 256
UART_TX_SIZE_8_ds2431       = 256
UART_TX_SIZE_9_multi        = 512
DEF += -DUART_TX_BUF_SIZE=$(UART_TX_SIZE_$(APP))

# Optional system clock override:
# make SYSCLK_MHZ=16  →  -DOW_SYSCLK_MHZ=16
# (run on the raw internal RC instead of the family default:
#  STM32F030 = 48MHz HSI/2+PLL x12, STM32F103 = 72MHz HSE+PLL x9,
#  STM32F303 = 72MHz HSE+PLL (or 64 HSI/2+PLL, 8 raw HSI),
#  STM32F407/F401/F446 = 168/84/180MHz HSE+PLL (or 16 raw HSI),
#  STM32G031 = 64MHz HSI16+PLL, STM32G474 = 170MHz HSE+PLL (or 16 raw HSI16);
#  e.g. SYSCLK_MHZ=16 for the raw 16MHz RC on families that have one)
ifdef SYSCLK_MHZ
DEF += -DOW_SYSCLK_MHZ=$(SYSCLK_MHZ)
endif

# Optional timer kernel clock override. Defaults to SYSCLK for all existing
# boards; H7 split-clock builds may request CPU=480MHz and TIM1=240MHz with
# `SYSCLK_MHZ=480 TIM1_MHZ=240`.
ifdef TIM1_MHZ
DEF += -DOW_TIM1_MHZ=$(TIM1_MHZ)
endif

# Crystal frequency override for the F4 and G4 backends:
# make HSE_MHZ=25  ->  -DOW_HSE_MHZ=25
# Separate from SYSCLK_MHZ because the crystal belongs to the board and the
# system clock to the application; the F4 PLL derives its M divider from it, so a
# wrong value leaves the PLL unlocked - which the app now reports instead of
# spinning forever. The G4 PLL field is OW_HSE_MHZ/4 - 1 (divider-minus-1,
# so /2 on the 8MHz WeAct board) the same way.
ifdef HSE_MHZ
DEF += -DOW_HSE_MHZ=$(HSE_MHZ)
endif

# The C5/U5/F7 system file's SystemCoreClockUpdate() needs the crystal value.
# The part file owns the board default; HSE_MHZ= overrides it.
ifneq ($(filter c5 u5 f7,$(OW_TARGET)),)
DEF += -DHSE_VALUE=$(if $(HSE_MHZ),$(HSE_MHZ),$(CHIP_HSE_MHZ))000000
endif

# Optional experimental active-drive write path:
# make OW_DRIVE_ACTIVE=1  →  -DOW_DRIVE_ACTIVE=1
# Pure-write transactions switch PA10 to push-pull so the master actively
# drives BOTH bus levels (faster, stronger write-1); read/reset phases stay
# open-drain. Experimental; kept off by default. See bus electrical-model doc.
ifeq ($(OW_DRIVE_ACTIVE),1)
DEF += -DOW_DRIVE_ACTIVE=1
endif

# Optional compile-time timing preset: one_pulse zero_pulse guard_band short_pulse_max
_OW_TIMING_FAST     := 5 60  3 10
_OW_TIMING_STANDARD := 5 60  5 10
_OW_TIMING_SLOW     := 8 90 20 15
_OW_TIMING_ROBUST   := 10 110 30 18
_OW_TIMING_CUSTOM   := 1 60  1 15

# make TIMING=SLOW|FAST|STANDARD|ROBUST|CUSTOM  →  sets the pulse/guard
# durations for that profile as -DONEWIRE_* defines. Override any single
# value with EXT="-DONEWIRE_GUARD_BAND=..." etc.
ifdef TIMING
  ifeq ($(filter $(TIMING),FAST STANDARD SLOW ROBUST CUSTOM),)
    $(error TIMING must be FAST, STANDARD, SLOW, ROBUST or CUSTOM)
  endif
  DEF += -DONEWIRE_ONE_PULSE=$(word 1, $(_OW_TIMING_$(TIMING)))
  DEF += -DONEWIRE_ZERO_PULSE=$(word 2, $(_OW_TIMING_$(TIMING)))
  DEF += -DONEWIRE_GUARD_BAND=$(word 3, $(_OW_TIMING_$(TIMING)))
  DEF += -DONEWIRE_SHORT_PULSE_MAX=$(word 4, $(_OW_TIMING_$(TIMING)))
endif

# Optimization flags for the compiler. The profiles live in config/optim.mk,
# which the CMake build reads too, so "make and cmake produce the same
# firmware" is enforced by there being only one copy of the flags.
include config/optim.mk
include config/cmsis_pins.mk

OPT = $(OPT_RELEASE)

ifeq ($(filter $(OW_TARGET),$(OPT_NO_LTO)),)
else
OPT := $(filter-out -flto,$(OPT))
endif

# Define the toolchain prefix
TOOLCHAIN := $(if $(GCC_PATH),$(GCC_PATH)/,)arm-none-eabi-

# Wrapper to quote paths with spaces
Q = $(if $(findstring $(space),$(1)),"$(1)",$(1))

CC = $(call Q,$(TOOLCHAIN)gcc)
LD = $(call Q,$(TOOLCHAIN)ld)
AS = $(call Q,$(TOOLCHAIN)gcc) -x assembler-with-cpp
AR = $(call Q,$(TOOLCHAIN)ar)
# Prefer gcc-ar so LTO symbols survive in the archive (mirrors
# cmake/ow_add_library.cmake). Plain arm-none-eabi-ar drops the LTO symbol
# table from the archive index, which breaks -flto builds.
GCC_AR := $(shell command -v arm-none-eabi-gcc-ar 2>/dev/null)
ifneq ($(GCC_AR),)
AR = $(call Q,arm-none-eabi-gcc-ar)
endif
CP = $(call Q,$(TOOLCHAIN)objcopy)
SZ = $(call Q,$(TOOLCHAIN)size)

# Define space for the Q function
space := $(subst ,, )

# Define utility programs used for programming the device
HEX = $(CP) -O ihex
BIN = $(CP) -O binary -S

# Set additional compiler flags for dependencies and object file generation
FLAG = $(MCU) $(DEF) $(INC) -Wall -Werror -Wextra -Wpedantic -Wswitch-enum -fdata-sections -ffunction-sections

JLINK_FLAGS = -openprj$(JFLASH) -open$(BUILD_DIR)/$(TARGET).hex -hide -auto -exit -jflashlog./jflash.log

ifeq ($(OS), Windows_NT)

    STLINK = ST-LINK_CLI.exe
    STLINK_FLAGS = -c UR -V -P $(BUILD_DIR)/$(TARGET).hex -HardRst -Run

    JLINK = JFlash.Exe

else

    UNAME_S := $(shell uname -s)
    ifeq ($(UNAME_S), Linux)
        FLAG += -D LINUX
    endif
    ifeq ($(UNAME_S), Darwin)
        FLAG += -D OSX
    endif
    ifneq ($(filter arm%, $(UNAME_P)),)
        FLAG += -D ARM
    endif

    STLINK = st-flash
    STLINK_FLAGS = --reset --format ihex write $(BUILD_DIR)/$(TARGET).hex

    JLINK = JFlashExe

endif

# The legacy ST-LINK_CLI bundled with the Windows toolchain does not know the
# STM32U5 flash loader. st-flash 1.9 does, and its --format ihex parses the
# Intel HEX instead of writing the ASCII text. Override only for U5 so the
# older families keep their existing Windows path.
ifeq ($(OW_TARGET),u5)
    STLINK = st-flash
    STLINK_FLAGS = --reset --format ihex write $(BUILD_DIR)/$(TARGET).hex
endif

# Set additional compiler flags for dependencies and object file generation
# -MP is dropped: its phony per-header targets defeat the dependency on exactly
# the headers that need to trigger a rebuild. The explicit prerequisite lists in
# the object rule below carry the real dependency set (see there for why the
# depfiles cannot be trusted as generated on Windows).
FLAG += -MMD -MF $(@:%.o=%.d)

# Define linker flags
LIB = -lc -lm -lnosys
LDFLAGS = $(MCU) -specs=nano.specs -T$(LDS) $(LIB) -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref -Wl,--gc-sections

# ---------- compiler / linker version detection ----------
# GCC and GNU ld version detection. Keep this POSIX: Debian/Ubuntu ship mawk,
# and gawk's three-argument match() is a syntax error there, which used to leave
# these empty on every make invocation.
GCC_VERSION := $(firstword $(shell $(CC) -dumpfullversion 2>/dev/null))
GCC_MAJOR   := $(word 1,$(subst ., ,$(GCC_VERSION)))
GCC_GE_12   := $(shell [ -n "$(GCC_MAJOR)" ] && [ "$(GCC_MAJOR)" -ge 12 ] && echo 1)

LD_VERSION  := $(firstword $(shell $(LD) --version 2>/dev/null | sed -n 's/.*[[:space:]]\([0-9][0-9]*\(\.[0-9][0-9]*\)*\).*/\1/p'))
LD_MAJOR    := $(word 1,$(subst ., ,$(LD_VERSION)))
LD_MINOR    := $(word 2,$(subst ., ,$(LD_VERSION)))
LD_GE_2_39  := $(shell [ -n "$(LD_MAJOR)" ] && [ -n "$(LD_MINOR)" ] && { [ "$(LD_MAJOR)" -gt 2 ] || { [ "$(LD_MAJOR)" -eq 2 ] && [ "$(LD_MINOR)" -ge 39 ]; }; } && echo 1)

$(info using GCC $(GCC_VERSION), Binutils $(LD_VERSION))

# ---------- suppress RWX segment warnings ----------
ifneq ($(or $(filter 1,$(GCC_GE_12)),$(filter 1,$(LD_GE_2_39))),)
  LDFLAGS += -Wl,--no-warn-rwx-segments
endif

# =============================================================================
# DEPENDENCY DOWNLOADING SECTION
# =============================================================================

# Tools detection - prefer wget, fall back to curl
WGET := $(shell command -v wget 2> /dev/null)
CURL := $(shell command -v curl 2> /dev/null)
DOWNLOAD_TOOL  = $(or $(WGET),$(CURL))
DOWNLOAD_FLAGS = $(if $(WGET),-q -O,-f -s -S -o)

# Base URLs
RAW_URL = https://raw.githubusercontent.com
ST_URL = $(RAW_URL)/STMicroelectronics/
CMSIS_CORE_URL = $(RAW_URL)/ARM-software/CMSIS_5/$(CMSIS_CORE_REF)/CMSIS/Core/Include
F0_URL = $(ST_URL)cmsis_device_f0/$(CMSIS_DEVICE_REF_F0)
F1_URL = $(ST_URL)cmsis_device_f1/$(CMSIS_DEVICE_REF_F1)
F3_URL = $(ST_URL)cmsis-device-f3/$(CMSIS_DEVICE_REF_F3)
F4_URL = $(ST_URL)cmsis_device_f4/$(CMSIS_DEVICE_REF_F4)
F7_URL = $(ST_URL)cmsis-device-f7/$(CMSIS_DEVICE_REF_F7)
G0_URL = $(ST_URL)cmsis_device_g0/$(CMSIS_DEVICE_REF_G0)
G4_URL = $(ST_URL)cmsis_device_g4/$(CMSIS_DEVICE_REF_G4)
L4_URL = $(ST_URL)cmsis_device_l4/$(CMSIS_DEVICE_REF_L4)
H5_URL = $(ST_URL)cmsis_device_h5/$(CMSIS_DEVICE_REF_H5)
C5_URL = $(ST_URL)stm32c5xx-dfp/$(CMSIS_DEVICE_REF_C5)
U5_URL = $(ST_URL)cmsis_device_u5/$(CMSIS_DEVICE_REF_U5)
H7_URL = $(ST_URL)cmsis_device_h7/$(CMSIS_DEVICE_REF_H7)
SVD_URL_F0 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32F030.svd
SVD_URL_F1 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32F103xx.svd
SVD_URL_F303 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32F303.svd
SVD_URL_F4 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32F407.svd
SVD_URL_F401 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32F401.svd
SVD_URL_F446 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32F446.svd
SVD_URL_F7 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32F7x7.svd
SVD_URL_G0 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32G031.svd
SVD_URL_G4 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32G474xx.svd
SVD_URL_L4 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32L4x6.svd
SVD_URL_C5 = $(C5_URL)/SVD/STM32C552.svd
SVD_URL_U5 = https://raw.githubusercontent.com/cmsis-svd/cmsis-svd-data/$(CMSIS_SVD_REF)/data/STMicro/STM32U585.svd

# Required external files (needed for build but not in repo)
# The part-specific entries come from chips/<part>.mk, so download-deps fetches
# exactly what the selected part needs instead of every part of the family.
ifeq ($(OW_TARGET),f0)
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm0.h
CMSIS_DEVICE_FAMILY_HDR = stm32f0xx.h
CMSIS_SYSTEM_HDR = system_stm32f0xx.h
CMSIS_SYSTEM_SRC = system_stm32f0xx.c
else ifeq ($(OW_TARGET),g0)
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm0plus.h \
                     $(CMSIS_CORE_DIR)/mpu_armv7.h
CMSIS_DEVICE_FAMILY_HDR = stm32g0xx.h
CMSIS_SYSTEM_HDR = system_stm32g0xx.h
CMSIS_SYSTEM_SRC = system_stm32g0xx.c
else ifeq ($(OW_TARGET),f4)
# core_cm4.h includes mpu_armv7.h unconditionally (every Cortex-M4 has an MPU),
# so the F4 build fails on a cold cache without it. core_cm3.h/core_cm0.h reach
# it only behind __MPU_PRESENT, which the F0 and F1 parts do not define.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm4.h \
                     $(CMSIS_CORE_DIR)/mpu_armv7.h
CMSIS_DEVICE_FAMILY_HDR = stm32f4xx.h
CMSIS_SYSTEM_HDR = system_stm32f4xx.h
CMSIS_SYSTEM_SRC = system_stm32f4xx.c
else ifeq ($(OW_TARGET),f7)
# Cortex-M7: core_cm7.h pulls in mpu_armv7.h unconditionally, and
# cachel1_armv7.h for the L1 cache maintenance helpers.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm7.h \
                     $(CMSIS_CORE_DIR)/cachel1_armv7.h \
                     $(CMSIS_CORE_DIR)/mpu_armv7.h
CMSIS_DEVICE_FAMILY_HDR = stm32f7xx.h
CMSIS_SYSTEM_HDR = system_stm32f7xx.h
CMSIS_SYSTEM_SRC = system_stm32f7xx.c
else ifeq ($(OW_TARGET),f3)
# Same as F4: a Cortex-M4, so core_cm4.h pulls in mpu_armv7.h unconditionally.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm4.h \
                     $(CMSIS_CORE_DIR)/mpu_armv7.h
CMSIS_DEVICE_FAMILY_HDR = stm32f3xx.h
CMSIS_SYSTEM_HDR = system_stm32f3xx.h
CMSIS_SYSTEM_SRC = system_stm32f3xx.c
else ifeq ($(OW_TARGET),g4)
# Same as F3/F4: a Cortex-M4, so core_cm4.h pulls in mpu_armv7.h
# unconditionally.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm4.h \
                     $(CMSIS_CORE_DIR)/mpu_armv7.h
CMSIS_DEVICE_FAMILY_HDR = stm32g4xx.h
CMSIS_SYSTEM_HDR = system_stm32g4xx.h
CMSIS_SYSTEM_SRC = system_stm32g4xx.c
else ifeq ($(OW_TARGET),l4)
# Same as F3/F4/G4: a Cortex-M4, so core_cm4.h pulls in mpu_armv7.h
# unconditionally.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm4.h \
                     $(CMSIS_CORE_DIR)/mpu_armv7.h
CMSIS_DEVICE_FAMILY_HDR = stm32l4xx.h
CMSIS_SYSTEM_HDR = system_stm32l4xx.h
CMSIS_SYSTEM_SRC = system_stm32l4xx.c
else ifeq ($(OW_TARGET),h5)
# Cortex-M33: core_cm33.h pulls in mpu_armv8.h unconditionally.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm33.h \
                     $(CMSIS_CORE_DIR)/mpu_armv8.h
CMSIS_DEVICE_FAMILY_HDR = stm32h5xx.h
CMSIS_SYSTEM_HDR = system_stm32h5xx.h
CMSIS_SYSTEM_SRC = system_stm32h5xx.c
else ifeq ($(OW_TARGET),c5)
# Cortex-M33: core_cm33.h pulls in mpu_armv8.h unconditionally.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm33.h \
                     $(CMSIS_CORE_DIR)/mpu_armv8.h
CMSIS_DEVICE_FAMILY_HDR = stm32c5xx.h
CMSIS_SYSTEM_HDR = system_stm32c5xx.h
CMSIS_SYSTEM_SRC = system_stm32c5xx.c
else ifeq ($(OW_TARGET),u5)
# Cortex-M33: core_cm33.h pulls in mpu_armv8.h unconditionally.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm33.h \
                     $(CMSIS_CORE_DIR)/mpu_armv8.h
CMSIS_DEVICE_FAMILY_HDR = stm32u5xx.h
CMSIS_SYSTEM_HDR = system_stm32u5xx.h
CMSIS_SYSTEM_SRC = system_stm32u5xx.c
else ifeq ($(OW_TARGET),h7)
# Cortex-M7: core_cm7.h pulls in mpu_armv7.h unconditionally, and cachel1_armv7.h
# for the L1 cache maintenance helpers.
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm7.h \
                      $(CMSIS_CORE_DIR)/cachel1_armv7.h \
                      $(CMSIS_CORE_DIR)/mpu_armv7.h
CMSIS_DEVICE_FAMILY_HDR = stm32h7xx.h
CMSIS_SYSTEM_HDR = system_stm32h7xx.h
CMSIS_SYSTEM_SRC = system_stm32h7xx.c
else
CMSIS_CORE_HEADERS = $(CMSIS_CORE_DIR)/core_cm3.h
CMSIS_DEVICE_FAMILY_HDR = stm32f1xx.h
CMSIS_SYSTEM_HDR = system_stm32f1xx.h
CMSIS_SYSTEM_SRC = system_stm32f1xx.c
endif
EXTERNAL_DEPS = $(CMSIS_CORE_HEADERS) \
                $(CMSIS_CORE_DIR)/cmsis_compiler.h \
                $(CMSIS_CORE_DIR)/cmsis_gcc.h \
                $(CMSIS_CORE_DIR)/cmsis_version.h \
                $(CMSIS_DEVICE_DIR)/$(CMSIS_DEVICE_FAMILY_HDR) \
                $(CHIP_DEVICE_HDR) \
                $(CMSIS_DEVICE_DIR)/$(CMSIS_SYSTEM_HDR) \
                $(CMSIS_DEVICE_DIR)/$(CMSIS_SYSTEM_SRC) \
                $(CHIP_STARTUP) \
                $(CHIP_SVD)


# License files
CMSIS_CORE_LICENSE_URL = https://raw.githubusercontent.com/ARM-software/CMSIS_5/$(CMSIS_CORE_REF)/LICENSE.txt
DEVICE_F1_LICENSE_URL = https://raw.githubusercontent.com/STMicroelectronics/cmsis_device_f1/$(CMSIS_DEVICE_REF_F1)/License.md

CMSIS_CORE_LICENSE = $(CMSIS_CORE_DIR)/LICENSE.txt
CMSIS_DEVICE_LICENSE = $(CMSIS_DEVICE_DIR)/LICENSE

LICENSE_FILES = $(CMSIS_CORE_LICENSE) $(CMSIS_DEVICE_LICENSE)

# Download function using wget or curl. Retries on transient network
# failures (the CMSIS/CDN hosts occasionally drop a connection) so CI does
# not fail a whole job because of one flaky fetch.
define download_file
	@echo "  Downloading $(1)..."
	@if [ -z "$(DOWNLOAD_TOOL)" ]; then \
		echo "Error: neither wget nor curl found. Please install one of them."; \
		exit 1; \
	fi
	@n=1; ok=0; \
	while [ $$n -le 5 ]; do \
		if $(DOWNLOAD_TOOL) $(DOWNLOAD_FLAGS) "$(2)" "$(1)" && [ -s "$(2)" ]; then \
			ok=1; break; \
		fi; \
		rm -f "$(2)"; \
		echo "    attempt $$n failed, retrying..."; \
		n=$$((n+1)); \
		sleep 2; \
	done; \
	if [ $$ok -eq 1 ]; then echo "    OK"; else rm -f "$(2)"; echo "    FAILED"; exit 1; fi
endef

# Create CMSIS directories
$(CMSIS_CORE_DIR):
	mkdir -p $@

$(CMSIS_DEVICE_DIR):
	mkdir -p $@

# Downloaded files, one entry per line: target | directory | source URL.
# The target and its URL share a line on purpose. Adding a CMSIS device URL
# variable one at a time made it possible to define a URL and miss the rule
# that used it, and the result was every CI job failing on an empty URL.
# Keep them together; the rules below are generated from this table.
# ARM CMSIS Core headers (Apache 2.0)
CMSIS_DOWNLOADS_CORE = \
  core_cm3.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/core_cm3.h \
  core_cm0.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/core_cm0.h \
  core_cm0plus.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/core_cm0plus.h \
  mpu_armv7.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/mpu_armv7.h \
  cmsis_compiler.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/cmsis_compiler.h \
  cmsis_gcc.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/cmsis_gcc.h \
  cmsis_version.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/cmsis_version.h \
  core_cm4.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/core_cm4.h \
  core_cm7.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/core_cm7.h \
  cachel1_armv7.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/cachel1_armv7.h \
  core_cm33.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/core_cm33.h \
  mpu_armv8.h|$(CMSIS_CORE_DIR)|$(CMSIS_CORE_URL)/mpu_armv8.h
# cmsis_device_f0 headers and sources (Apache 2.0)
CMSIS_DOWNLOADS_F0 = \
  stm32f0xx.h|$(CMSIS_DEVICE_DIR)|$(F0_URL)/Include/stm32f0xx.h \
  stm32f030x6.h|$(CMSIS_DEVICE_DIR)|$(F0_URL)/Include/stm32f030x6.h \
  system_stm32f0xx.h|$(CMSIS_DEVICE_DIR)|$(F0_URL)/Include/system_stm32f0xx.h \
  system_stm32f0xx.c|$(CMSIS_DEVICE_DIR)|$(F0_URL)/Source/Templates/system_stm32f0xx.c \
  startup_stm32f030x6.s|$(CMSIS_DEVICE_DIR)|$(F0_URL)/Source/Templates/gcc/startup_stm32f030x6.s
# cmsis_device_f1 headers and sources (Apache 2.0)
CMSIS_DOWNLOADS_F1 = \
  stm32f1xx.h|$(CMSIS_DEVICE_DIR)|$(F1_URL)/Include/stm32f1xx.h \
  stm32f103xb.h|$(CMSIS_DEVICE_DIR)|$(F1_URL)/Include/stm32f103xb.h \
  system_stm32f1xx.h|$(CMSIS_DEVICE_DIR)|$(F1_URL)/Include/system_stm32f1xx.h \
  system_stm32f1xx.c|$(CMSIS_DEVICE_DIR)|$(F1_URL)/Source/Templates/system_stm32f1xx.c \
  startup_stm32f103xb.s|$(CMSIS_DEVICE_DIR)|$(F1_URL)/Source/Templates/gcc/startup_stm32f103xb.s
# cmsis-device-f3 headers and sources (Apache 2.0). The repository spells its
# name with a hyphen, unlike the cmsis_device_* ones above.
CMSIS_DOWNLOADS_F3 = \
  stm32f3xx.h|$(CMSIS_DEVICE_DIR)|$(F3_URL)/Include/stm32f3xx.h \
  stm32f303xc.h|$(CMSIS_DEVICE_DIR)|$(F3_URL)/Include/stm32f303xc.h \
  system_stm32f3xx.h|$(CMSIS_DEVICE_DIR)|$(F3_URL)/Include/system_stm32f3xx.h \
  system_stm32f3xx.c|$(CMSIS_DEVICE_DIR)|$(F3_URL)/Source/Templates/system_stm32f3xx.c \
  startup_stm32f303xc.s|$(CMSIS_DEVICE_DIR)|$(F3_URL)/Source/Templates/gcc/startup_stm32f303xc.s
# cmsis_device_f4 headers and sources (Apache 2.0)
CMSIS_DOWNLOADS_F4 = \
  stm32f4xx.h|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Include/stm32f4xx.h \
  stm32f407xx.h|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Include/stm32f407xx.h \
  stm32f401xc.h|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Include/stm32f401xc.h \
  stm32f446xx.h|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Include/stm32f446xx.h \
  system_stm32f4xx.h|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Include/system_stm32f4xx.h \
  system_stm32f4xx.c|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Source/Templates/system_stm32f4xx.c \
  startup_stm32f407xx.s|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Source/Templates/gcc/startup_stm32f407xx.s \
  startup_stm32f401xc.s|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Source/Templates/gcc/startup_stm32f401xc.s \
  startup_stm32f446xx.s|$(CMSIS_DEVICE_DIR)|$(F4_URL)/Source/Templates/gcc/startup_stm32f446xx.s
# cmsis-device-f7 headers and sources (Apache 2.0). The repository spells its
# name with a hyphen, like cmsis-device-f3.
CMSIS_DOWNLOADS_F7 = \
  stm32f7xx.h|$(CMSIS_DEVICE_DIR)|$(F7_URL)/Include/stm32f7xx.h \
  stm32f767xx.h|$(CMSIS_DEVICE_DIR)|$(F7_URL)/Include/stm32f767xx.h \
  system_stm32f7xx.h|$(CMSIS_DEVICE_DIR)|$(F7_URL)/Include/system_stm32f7xx.h \
  system_stm32f7xx.c|$(CMSIS_DEVICE_DIR)|$(F7_URL)/Source/Templates/system_stm32f7xx.c \
  startup_stm32f767xx.s|$(CMSIS_DEVICE_DIR)|$(F7_URL)/Source/Templates/gcc/startup_stm32f767xx.s
# cmsis_device_g0 headers and sources (Apache 2.0)
CMSIS_DOWNLOADS_G0 = \
  stm32g0xx.h|$(CMSIS_DEVICE_DIR)|$(G0_URL)/Include/stm32g0xx.h \
  stm32g031xx.h|$(CMSIS_DEVICE_DIR)|$(G0_URL)/Include/stm32g031xx.h \
  system_stm32g0xx.h|$(CMSIS_DEVICE_DIR)|$(G0_URL)/Include/system_stm32g0xx.h \
  system_stm32g0xx.c|$(CMSIS_DEVICE_DIR)|$(G0_URL)/Source/Templates/system_stm32g0xx.c \
  startup_stm32g031xx.s|$(CMSIS_DEVICE_DIR)|$(G0_URL)/Source/Templates/gcc/startup_stm32g031xx.s
# cmsis_device_g4 headers and sources (Apache 2.0)
CMSIS_DOWNLOADS_G4 = \
  stm32g4xx.h|$(CMSIS_DEVICE_DIR)|$(G4_URL)/Include/stm32g4xx.h \
  stm32g474xx.h|$(CMSIS_DEVICE_DIR)|$(G4_URL)/Include/stm32g474xx.h \
  system_stm32g4xx.h|$(CMSIS_DEVICE_DIR)|$(G4_URL)/Include/system_stm32g4xx.h \
  system_stm32g4xx.c|$(CMSIS_DEVICE_DIR)|$(G4_URL)/Source/Templates/system_stm32g4xx.c \
  startup_stm32g474xx.s|$(CMSIS_DEVICE_DIR)|$(G4_URL)/Source/Templates/gcc/startup_stm32g474xx.s
# cmsis_device_l4 headers and sources (Apache 2.0)
CMSIS_DOWNLOADS_L4 = \
  stm32l4xx.h|$(CMSIS_DEVICE_DIR)|$(L4_URL)/Include/stm32l4xx.h \
  stm32l476xx.h|$(CMSIS_DEVICE_DIR)|$(L4_URL)/Include/stm32l476xx.h \
  system_stm32l4xx.h|$(CMSIS_DEVICE_DIR)|$(L4_URL)/Include/system_stm32l4xx.h \
  system_stm32l4xx.c|$(CMSIS_DEVICE_DIR)|$(L4_URL)/Source/Templates/system_stm32l4xx.c \
  startup_stm32l476xx.s|$(CMSIS_DEVICE_DIR)|$(L4_URL)/Source/Templates/gcc/startup_stm32l476xx.s
# cmsis_device_h5 headers and sources (Apache 2.0). No SVD upstream
# (cmsis-svd-data carries no STM32H503 file), so the H5 part file leaves
# CHIP_SVD empty; ST-Link flashing and debugging do not need it.
CMSIS_DOWNLOADS_H5 = \
  stm32h5xx.h|$(CMSIS_DEVICE_DIR)|$(H5_URL)/Include/stm32h5xx.h \
  stm32h503xx.h|$(CMSIS_DEVICE_DIR)|$(H5_URL)/Include/stm32h503xx.h \
  system_stm32h5xx.h|$(CMSIS_DEVICE_DIR)|$(H5_URL)/Include/system_stm32h5xx.h \
  system_stm32h5xx.c|$(CMSIS_DEVICE_DIR)|$(H5_URL)/Source/Templates/system_stm32h5xx.c \
  startup_stm32h503xx.s|$(CMSIS_DEVICE_DIR)|$(H5_URL)/Source/Templates/gcc/startup_stm32h503xx.s
# STM32C5 DFP headers and sources (Apache 2.0). The startup file is C, not
# assembly, and lives directly under Source/. The SVD ships in the DFP.
CMSIS_DOWNLOADS_C5 = \
  stm32c5xx.h|$(CMSIS_DEVICE_DIR)|$(C5_URL)/Include/stm32c5xx.h \
  stm32c552xx.h|$(CMSIS_DEVICE_DIR)|$(C5_URL)/Include/stm32c552xx.h \
  system_stm32c5xx.h|$(CMSIS_DEVICE_DIR)|$(C5_URL)/Include/system_stm32c5xx.h \
  system_stm32c5xx.c|$(CMSIS_DEVICE_DIR)|$(C5_URL)/Source/Templates/system_stm32c5xx.c \
  startup_stm32c552xx.c|$(CMSIS_DEVICE_DIR)|$(C5_URL)/Source/startup_stm32c552xx.c
# cmsis_device_u5 headers and sources (Apache 2.0). The startup is assembly in
# Source/Templates/gcc, like the older families; the SVD comes from
# cmsis-svd-data because the device package does not ship one.
CMSIS_DOWNLOADS_U5 = \
  stm32u5xx.h|$(CMSIS_DEVICE_DIR)|$(U5_URL)/Include/stm32u5xx.h \
  stm32u585xx.h|$(CMSIS_DEVICE_DIR)|$(U5_URL)/Include/stm32u585xx.h \
  system_stm32u5xx.h|$(CMSIS_DEVICE_DIR)|$(U5_URL)/Include/system_stm32u5xx.h \
  system_stm32u5xx.c|$(CMSIS_DEVICE_DIR)|$(U5_URL)/Source/Templates/system_stm32u5xx.c \
  startup_stm32u585xx.s|$(CMSIS_DEVICE_DIR)|$(U5_URL)/Source/Templates/gcc/startup_stm32u585xx.s
# cmsis_device_h7 headers and sources (Apache 2.0). No SVD at the pinned
# cmsis-svd-data revision, so the H7 part file leaves CHIP_SVD empty;
# ST-Link flashing and debugging do not need it.
CMSIS_DOWNLOADS_H7 = \
  stm32h7xx.h|$(CMSIS_DEVICE_DIR)|$(H7_URL)/Include/stm32h7xx.h \
  stm32h743xx.h|$(CMSIS_DEVICE_DIR)|$(H7_URL)/Include/stm32h743xx.h \
  system_stm32h7xx.h|$(CMSIS_DEVICE_DIR)|$(H7_URL)/Include/system_stm32h7xx.h \
  system_stm32h7xx.c|$(CMSIS_DEVICE_DIR)|$(H7_URL)/Source/Templates/system_stm32h7xx.c \
  startup_stm32h743xx.s|$(CMSIS_DEVICE_DIR)|$(H7_URL)/Source/Templates/gcc/startup_stm32h743xx.s
# SVD files (debug register views for Ozone / VSCode cortex-debug)
CMSIS_DOWNLOADS_SVD = \
  STM32F030.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_F0) \
  STM32F103xx.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_F1) \
  STM32F303.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_F303) \
  STM32F407.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_F4) \
  STM32F401.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_F401) \
  STM32F446.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_F446) \
  STM32F7x7.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_F7) \
  STM32G031.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_G0) \
  STM32G474xx.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_G4) \
  STM32L4x6.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_L4) \
  STM32C552.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_C5) \
  STM32U585.svd|$(CMSIS_DEVICE_DIR)|$(SVD_URL_U5)

CMSIS_DOWNLOADS = $(CMSIS_DOWNLOADS_CORE) $(CMSIS_DOWNLOADS_F0) \
                 $(CMSIS_DOWNLOADS_F1) $(CMSIS_DOWNLOADS_F3) \
                 $(CMSIS_DOWNLOADS_F4) $(CMSIS_DOWNLOADS_F7) $(CMSIS_DOWNLOADS_G0) \
                 $(CMSIS_DOWNLOADS_G4) $(CMSIS_DOWNLOADS_L4) \
                 $(CMSIS_DOWNLOADS_C5) $(CMSIS_DOWNLOADS_H5) \
                 $(CMSIS_DOWNLOADS_U5) $(CMSIS_DOWNLOADS_H7) \
                 $(CMSIS_DOWNLOADS_SVD)

# Generate the rules. $$(call ...) rather than $(call ...), and $$@ rather
# than $@: the body is expanded twice before the rule ever runs (once by
# $(call), once by $(eval)), and download_file itself carries $$ escapes for
# its own shell variables. Without the extra $ here the retry loop loses its
# $n and every download dies on a syntax error. The two license downloads
# below stay explicit - their targets are variables, not a path.
define CMSIS_DOWNLOAD_RULE
$(word 2,$(1))/$(word 1,$(1)): | $(word 2,$(1))
	$$(call download_file,$(word 3,$(1)),$$@)
endef
$(foreach d,$(CMSIS_DOWNLOADS),$(eval $(call CMSIS_DOWNLOAD_RULE,$(subst |, ,$(d)))))

# License download targets
$(CMSIS_CORE_LICENSE): | $(CMSIS_CORE_DIR)
	$(call download_file,$(CMSIS_CORE_LICENSE_URL),$@)

$(CMSIS_DEVICE_LICENSE): | $(CMSIS_DEVICE_DIR)
	$(call download_file,$(DEVICE_F1_LICENSE_URL),$@)

# Check if files exist and download if missing
check-deps: $(EXTERNAL_DEPS)
	@echo "All build dependencies present"

# Target to download all dependencies
download-deps: check-deps
	@echo "All build dependencies checked/downloaded successfully"

# Target to download all license files
download-licenses: $(LICENSE_FILES)
	@echo "All license files downloaded"

# Downloaded third-party trees: the Makefile CMSIS headers, and the CMake
# FetchContent clones. Deliberately not in 'clean' - dropping the FetchContent
# cache would cost a re-clone on the next cmake configure.
clean-deps:
	rm -rf $(CMSIS_CORE_DIR) $(CMSIS_DEVICE_DIR) _deps

# =============================================================================
# PART MATRIX CHECKS (chips/*.mk)
# =============================================================================
# Checks that every chips/<part>.mk names repository files that exist, that its
# scalars are well formed, and that an unknown family or part is rejected
# instead of falling through to the F1 default. The work lives in a script:
# reading three values out of a flat file and testing them against the
# filesystem is what a shell does well, and doing it here needed a parse-time
# include plus an eval'd conditional plus a sub-make per part.

.PHONY: test-mocks
# Needs the real CMSIS device headers of *every* family to compare against,
# and a plain download-deps only fetches the active OW_TARGET's. Recursing
# per family keeps the requirement with the target instead of with every
# caller, the way clock-ref-check does.
#
# Per *part* as well as per family, because check_mock_headers.sh reads one F4
# mock against two real F4 headers: stm32f407xx.h for the family default and
# stm32f446xx.h for the over-drive bits, which stm32f407xx.h does not define at
# all. Recursing per family alone leaves the F446 header unfetched, and the check
# then fails on a clean checkout with "missing stm32f446xx.h" - which is exactly
# what it did in CI, where nothing had ever downloaded that part. Locally it
# passed only because the header was already sitting in CMSIS/ from earlier work.
#
# These are the parts the script compares against, so adding one to
# tests/check_mock_headers.sh means adding one here too. Flat target:part pairs
# because a foreach nested inside another cannot resolve MOCK_CHECK_PARTS_$(t)
# - the inner reference expands before t is bound and comes out empty.
MOCK_CHECK_PARTS = f0:f030x6 f1:f103xb f3:f303xc f4:f407xx f4:f446xx f7:f767zi g0:g031xx g4:g474cb l4:l476rg c5:c552ce h5:h503cb u5:u585ci h7:h743vi
test-mocks:
	$(foreach tp,$(MOCK_CHECK_PARTS),$(MAKE) OW_TARGET=$(word 1,$(subst :, ,$(tp))) OW_CHIP=$(word 2,$(subst :, ,$(tp))) download-deps &&) true
	@sh tests/check_mock_headers.sh

.PHONY: test-chips
test-chips:
	@sh tests/check_chips.sh

# --- Do the Makefile and CMake MCU tables agree? ---
# The MCU macro -> family/core-flags/system-source mapping is written down twice
# (Makefile OW_MCU_* + the family chain, and cmake/ow_flags.cmake). A new part
# added to only one side would otherwise take the other side's core flags and
# still link. See tests/check_mcu_dispatch.sh - repo-side, no toolchain needed.
.PHONY: test-mcu-dispatch
test-mcu-dispatch:
	@sh tests/check_mcu_dispatch.sh

# --- Do all hand-maintained family tables name every family? ---
# A new backend touches the Makefile, CMake, ow_flags, ow_board.h, the host
# mocks, the test-script family lists and the docs tables. A missed copy used
# to surface as a configure-time error or a stale row. See
# tests/check_family_sync.sh - pure text parsing, no toolchain needed.
.PHONY: test-family-sync
test-family-sync:
	@sh tests/check_family_sync.sh

# --- Do the public headers leak the port's register vocabulary? ---
# The engine is library-internal (src/ow_port.h, reached only by src/onewire.c)
# and written in the register aliases (T1, PA, RC, D13, ...), the OW_BITFIELDS()
# machinery and the register shortcuts; src/ow_port.h defines them at its top and
# withdraws them at its end because every body must see them first. Nothing tied
# that block to the definitions, so a moved include can silently resurrect them -
# which is exactly what shipped in v2.1.0 (8dba9d2). Host compiler only.
# See tests/check_header_hygiene.sh.
.PHONY: test-header-hygiene
test-header-hygiene:
	@sh tests/check_header_hygiene.sh

# --- Removed macro names must be hard errors (see tests/check_removed_macros.sh) ---
# 3.0.0 dropped every compatibility alias, so a consumer still passing
# -DOW_PORT_LOW_POWER=1 compiled and silently lost the feature. The guards in
# inc/ow_board.h and inc/ow_config.h turn that into an #error naming the
# replacement; this check proves each guard fires. Host compiler only, so it
# runs in CI's part-matrix next to the header hygiene, not in `make check`.
.PHONY: test-removed-macros
test-removed-macros:
	@sh tests/check_removed_macros.sh

# --- Public API snapshot (see tests/api/public_api.py) ---
# A text record of the declarations a consumer sees in inc/. It turns an
# accidental rename, removal or signature change into a reviewable diff and
# catches the next 3.0.0-style break at home. No compiler and no ARM
# toolchain: this is a text check, so it belongs in `make check`.
# `update-public-api` is the only way the committed snapshot should change.
.PHONY: test-public-api update-public-api
test-public-api:
	@$(PYTHON) tests/api/public_api.py --check
	@$(PYTHON) tests/api/test_public_api.py

update-public-api:
	@$(PYTHON) tests/api/public_api.py --update

# --- Would the suite notice a broken DMA contract? ---
# Deliberately break the port and see whether the host suite catches it. The
# defect is applied in a scratch git worktree, so the working tree is never
# touched. The full matrix is slow (a full rebuild per mutation per family),
# so it is not part of the normal CI run: `make test-mutations` is the
# on-demand run, and `python tests/mutation_check.py --list` shows the defects
# it injects. The cheap always-on part is the CI canary, which runs one
# mutation on two families with --strict (non-zero exit if it survives).
# See tests/mutation_check.py.
.PHONY: test-mutations
test-mutations:
	@$(PYTHON) tests/mutation_check.py

# --- Does a build produce the firmware it was asked for? ---
# Needs the ARM toolchain, so it cannot live in test-chips or the other
# repo-side checks: it builds two families and compares the resulting bytes.
.PHONY: test-elf-variant
test-elf-variant:
	@sh tests/check_elf_variant.sh

# --- PlatformIO manifest (see tests/check_library_manifest.sh) ---
# PlatformIO has no install tree to check, so library.json is the whole
# contract, and nothing was reading it. Needs python3 and host gcc, both
# present on a stock runner.
.PHONY: test-manifest
test-manifest:
	@sh tests/check_library_manifest.sh

# --- Project version consistency (see tests/check_version.sh) ---
# The version is declared in several places; inc/ds18b20.h is the source the
# others are compared against. Also requires CHANGELOG.md to carry a dated
# section for it, which is the check whose absence let v1.8.1 ship untitled.
test-version:
	@sh tests/check_version.sh

# --- Formatting: one file list, the one CI checks ---
# clang-format is not a build tool, but it is a gate: the `format` job runs it
# on every first-party C source - public headers, engine sources, examples,
# app support, mocks, tests, fuzz harnesses, integration probes and the
# consumer template. That list used to live twice - in the workflow and,
# shorter, in CONTRIBUTING.md - and the two had already drifted, so following
# the instructions could leave a diff CI rejects. Wildcards rather than names,
# so a new public header or test file is covered without editing anything.
#
# The version matters more than the list: a different clang-format release
# reformats the same source differently. Install the release the `format` job
# pins; `format-check` prints the one it is about to use.
CLANG_FORMAT ?= clang-format
FORMAT_FILES = $(wildcard inc/*.h src/*.c src/*.h examples/*/main.c \
                 examples/app/*.c examples/app/*.h tests/mock/*.h \
                 tests/mock/*.c tests/test/*.c tests/fuzz/*.c tests/fuzz/*.h \
                 tests/integration/cmake/*.c \
                 templates/standalone-consumer/*.c \
                 templates/standalone-consumer/*.h)

.PHONY: format format-check
# Rewrite the tree in place.
format:
	@command -v $(CLANG_FORMAT) >/dev/null 2>&1 || { \
		echo "format: clang-format not found - install the release the format job pins" >&2; \
		exit 1; }
	@$(CLANG_FORMAT) -i $(FORMAT_FILES)

# Report only: non-zero as soon as one file would change.
format-check:
	@command -v $(CLANG_FORMAT) >/dev/null 2>&1 || { \
		echo "format-check: clang-format not found - install the release the format job pins" >&2; \
		exit 1; }
	@$(CLANG_FORMAT) --version
	@$(CLANG_FORMAT) --dry-run --Werror $(FORMAT_FILES)

# --- ShellCheck over the repository scripts ---
# The CI scripts gate everything else, so a defect here is expensive: it can
# fail after the expensive work or pass vacuously. Warning level only; the
# info/style classes have no shared baseline in this tree.
SHELLCHECK ?= shellcheck
SHELLCHECK_FILES = $(wildcard tests/*.sh tests/ci/*.sh)

.PHONY: check-shell
check-shell:
	@command -v $(SHELLCHECK) >/dev/null 2>&1 || { \
		echo "check-shell: shellcheck not found - install ShellCheck" >&2; \
		exit 1; }
	@$(SHELLCHECK) --version
	@$(SHELLCHECK) -S warning $(SHELLCHECK_FILES)

# --- Every CMSIS family at once ---
# The cppcheck passes (and the full host matrix in CI) need the device headers
# of all twelve families, and within F4 the F446 is a separate download: the
# pack ships every part header, but the dependency list fetches only the one
# the selected chip names, so F407xx does not bring stm32f446xx.h with it.
# Downloads only what is missing, so it is cheap on a tree that already has
# them; the point is one list instead of a copy in each job, where a job that
# fetched a subset could still save that subset to the cache the others
# restore.
.PHONY: deps-all
deps-all:
	@$(MAKE) --no-print-directory download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32F030x6 download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32F303xC download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32F407xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32F446xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32F767xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32G031xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32G474xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32L476xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32C552xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32H503xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32U585xx download-deps
	@$(MAKE) --no-print-directory OW_MCU=STM32H743xx download-deps

# --- Static analysis: one pass per configuration the preprocessor selects ---
# Not one pass per family: a representative family would never look at the
# branches that exist in only one combination of macros. The F3 PLL is driven
# out of CFGR (PLLSRC/PLLMUL, no PLLN); the F446's 180MHz path is the only
# over-drive user (PWR_CR_ODEN/ODSWEN and the ODRDY/ODSWRDY waits); the G4 and
# H5 raw-RC and PLL paths touch different register sets - DMAMUX1EN against
# GPDMA1EN, TIM1_UP_TIM16_IRQn against TIM1_UP_IRQn, the GPDMA channel layout
# (CTR1/CTR2/CBR1/CSAR/CDAR). cppcheck reads the real CMSIS headers, so each
# pass also proves those spellings exist in the device header, not merely that
# the code compiles for one part.
#
# Every pass names its clock explicitly: the headers no longer guess one, so
# omitting it falls through to app.c's "#error Unsupported OW_SYSCLK_MHZ".
# Add a pass when a new branch is reachable only through a combination of
# macros, or when a new family is added: the device macro is what selects the
# port, so a family without a pass is a family cppcheck never reads.
CPPCHECK ?= cppcheck
CPPCHECK_FLAGS = --enable=warning,style,performance,portability --error-exitcode=1 \
                 --suppress=missingIncludeSystem --suppress=unusedFunction \
                 --suppress=constVariablePointer --suppress=constParameterPointer \
                 --suppress=comparePointers --suppress=knownConditionTrueFalse \
                 --suppress=unsignedLessThanZero
CPPCHECK_INCLUDES = -I. -Iinc -Isrc -Iexamples/app \
                    -I$(CMSIS_CORE_DIR) -I$(CMSIS_DEVICE_DIR)
CPPCHECK_SOURCES = src/ds18b20.c src/ds2431.c src/ds2413.c src/onewire.c src/ow_stats.c \
                   examples/app/app.c $(wildcard examples/*/main.c)
CPPCHECK_DEVICES = stm32f103xb.h stm32f030x6.h stm32g031xx.h stm32f303xc.h \
                   stm32f407xx.h stm32f446xx.h stm32f767xx.h stm32g474xx.h \
                   stm32l476xx.h stm32c552xx.h stm32h503xx.h stm32u585xx.h \
                   stm32h743xx.h
# label|defines (quoted: the shell would read the pipe and the spaces as
# syntax, and each item must stay one word of the for list)
CPPCHECK_PASSES = \
	'f1-72|-DSTM32F103xB -DOW_SYSCLK_MHZ=72 -D__GNUC__' \
	'f0-48|-DSTM32F030x6 -DOW_SYSCLK_MHZ=48 -D__GNUC__' \
	'g0-64|-DSTM32G031xx -DOW_SYSCLK_MHZ=64 -D__GNUC__' \
	'f3-72|-DSTM32F303xC -DOW_SYSCLK_MHZ=72 -DOW_HSE_MHZ=8 -D__GNUC__' \
	'f4-168|-DSTM32F407xx -DOW_SYSCLK_MHZ=168 -D__GNUC__' \
	'f446-180|-DSTM32F446xx -DOW_SYSCLK_MHZ=180 -DOW_HSE_MHZ=8 -D__GNUC__' \
	'f7-216|-DSTM32F767xx -DOW_SYSCLK_MHZ=216 -DOW_HSE_MHZ=8 -D__GNUC__' \
	'f7-hsi216|-DSTM32F767xx -DOW_SYSCLK_MHZ=216 -DOW_F7_PLL_HSI -D__GNUC__' \
	'f7-16|-DSTM32F767xx -DOW_SYSCLK_MHZ=16 -D__GNUC__' \
	'g4-170|-DSTM32G474xx -DOW_SYSCLK_MHZ=170 -D__GNUC__' \
	'g4-16|-DSTM32G474xx -DOW_SYSCLK_MHZ=16 -D__GNUC__' \
	'l4-80|-DSTM32L476xx -DOW_SYSCLK_MHZ=80 -D__GNUC__' \
	'l4-16|-DSTM32L476xx -DOW_SYSCLK_MHZ=16 -D__GNUC__' \
	'c5-144|-DSTM32C552xx -DOW_SYSCLK_MHZ=144 -D__GNUC__' \
	'c5-48|-DSTM32C552xx -DOW_SYSCLK_MHZ=48 -D__GNUC__' \
	'c5-8|-DSTM32C552xx -DOW_SYSCLK_MHZ=8 -DOW_HSE_MHZ=8 -D__GNUC__' \
	'h5-64|-DSTM32H503xx -DOW_SYSCLK_MHZ=64 -D__GNUC__' \
	'h5-250|-DSTM32H503xx -DOW_SYSCLK_MHZ=250 -DOW_HSE_MHZ=8 -D__GNUC__' \
	'h5-8|-DSTM32H503xx -DOW_SYSCLK_MHZ=8 -DOW_HSE_MHZ=8 -D__GNUC__' \
	'u5-160|-DSTM32U585xx -DOW_SYSCLK_MHZ=160 -DOW_HSE_MHZ=25 -D__GNUC__' \
	'u5-16|-DSTM32U585xx -DOW_SYSCLK_MHZ=16 -D__GNUC__' \
	'h7-240|-DSTM32H743xx -DOW_SYSCLK_MHZ=240 -DOW_HSE_MHZ=25 -D__GNUC__' \
	'h7-480-240|-DSTM32H743xx -DOW_SYSCLK_MHZ=480 -DOW_TIM1_MHZ=240 -DOW_HSE_MHZ=25 -D__GNUC__'

.PHONY: cppcheck
cppcheck:
	@command -v $(CPPCHECK) >/dev/null 2>&1 || { \
		echo "cppcheck: not found - install it (apt install cppcheck)" >&2; \
		exit 1; }
	@for h in $(CPPCHECK_DEVICES); do \
		test -f $(CMSIS_DEVICE_DIR)/$$h || { \
			echo "cppcheck: $(CMSIS_DEVICE_DIR)/$$h is missing - run 'make deps-all'" >&2; \
			exit 1; }; \
	done
	@for pass in $(CPPCHECK_PASSES); do \
		label=$${pass%%|*}; \
		defs=$${pass#*|}; \
		echo "cppcheck [$$label]"; \
		$(CPPCHECK) $(CPPCHECK_FLAGS) $(CPPCHECK_INCLUDES) $$defs $(CPPCHECK_SOURCES) || exit 1; \
	done
	@echo "cppcheck: all passes OK"

# --- Everything that needs no compiler ---
# The pre-push gate: formatting, static analysis, the version declarations and
# the HIL parsers. `make test` is the functional suite and `make` the firmware
# build; neither is repeated here.
.PHONY: check
check: format-check check-shell cppcheck test-version test-hil-parsing test-search-trace test-stress-report test-example-captures test-public-api

# --- Library .bss budget (see tests/check_ram_budget.sh) ---
# The phase-union work bought back ~200-430 bytes of .bss; this gate keeps it.
# Needs the Arm toolchain (GCC_PATH as with firmware builds) and CMSIS deps.
# Budgets are exact ceilings per family: any growth must update them knowingly.
.PHONY: test-ram
test-ram:
	@sh tests/check_ram_budget.sh

# --- Hardware-in-the-loop on a real DS18B20 bench (see tests/hil/) ---
# Not in CI: a hosted runner has no ST-Link and no sensors. Identifies the
# attached bench from the probe (HIL_MCU pins one explicitly; STM32F103xB is
# the reference bench and the fallback, STM32H503xx the parasite-powered WeAct
# the harness was written on), builds the chosen example for it, flashes it
# with the STM32CubeProgrammer CLI and reads the UART. Skips (exit 0) when no
# probe or target is attached, so it is safe to run anywhere.
# HIL_SCRIPT=smoke|scan|stats|lowpower|ds2431|ds2413|dma_pressure (default smoke), EXPECTED_DEVICES
# (optional floor on the device count), HIL_PORT (else the harness scans the
# COM ports), HIL_BAUD, HIL_TIMEOUT (fixed window instead of the default
# per-device budget), HIL_EXT (override the bench's EXT; unset uses the bench
# profile's strong pull-up, an explicit empty value means no strong pull-up,
# for an externally powered bus). They are forwarded as env-prefixes because
# the harness reads them from the process environment; HIL_PORT= passes an
# empty-but-present value, which a shell one-liner on Windows cannot.
#
# HIL_EXT is deliberately not given a `?=` default: the harness decides
# between "unset, use the bench profile" and "empty, the caller opted out" by
# whether the variable is present at all. A Makefile default would make every
# run look like the opt-out and silently drop the parasite pull-up.
# Prefer `python` when it is Python 3 (Windows installs it under that name;
# a Cygwin `python3` symlink may not be executable directly), else `python3`
# (Linux/CI). An explicit PYTHON=... still overrides this.
PYTHON ?= $(shell python -c "import sys; sys.exit(sys.version_info[0] != 3)" >/dev/null 2>&1 && echo python || echo python3)
HIL_SCRIPT ?= smoke
HIL_MCU ?=
EXPECTED_DEVICES ?=
HIL_PORT ?=
HIL_BAUD ?= 115200
HIL_TIMEOUT ?=
HIL_EXT_ENV = $(if $(filter undefined,$(origin HIL_EXT)),,HIL_EXT='$(HIL_EXT)')

.PHONY: test-hil
test-hil:
	@HIL_SCRIPT='$(HIL_SCRIPT)' HIL_MCU='$(HIL_MCU)' EXPECTED_DEVICES='$(EXPECTED_DEVICES)' HIL_PORT='$(HIL_PORT)' HIL_BAUD='$(HIL_BAUD)' HIL_TIMEOUT='$(HIL_TIMEOUT)' $(HIL_EXT_ENV) $(PYTHON) tests/hil/run.py '$(HIL_SCRIPT)'

# The harness scripts that need no bench: the UART parsing, the analyzer
# analysis and the wire decoder. A capture can tear a line in the middle of a
# burst, and the checks must not turn that into a failed run or a bogus sensor
# error - this replays the artefact that was actually captured. The wait check
# must be able to go red on a wrong wait, and the decoder must not guess a bit
# or skip a command it does not know, so both are replayed the same way. The
# test-hil recipe is checked too: unset HIL_EXT has to mean "use the bench
# profile", not "opt out of the pull-up".
.PHONY: test-hil-parsing
test-hil-parsing:
	@$(PYTHON) tests/hil/test_parsing.py
	@$(PYTHON) tests/hil/test_la_capture.py
	@$(PYTHON) tests/hil/test_la_decode.py
	@$(PYTHON) tests/hil/test_dma_pressure.py
	@$(PYTHON) tests/hil/test_make.py

# --- Published stress-test report (see tools/stress_report.py) ---
# The report is a deterministic function of docs/stress/results.json, and
# every row links a committed one-frame .sr capture. This gate regenerates it
# and compares, then decodes each capture, so the page cannot drift from the
# measured data. No hardware needed.
.PHONY: test-stress-report
test-stress-report:
	@$(PYTHON) tests/hil/test_stress_report.py

# --- Search ROM wire decoder (see tests/hil/search_trace.py) ---
# Synthetic traces cover a full pass and every truncation point. No hardware
# needed.
.PHONY: test-search-trace
test-search-trace:
	@$(PYTHON) tests/hil/test_search_trace.py

# --- Published example captures (see tests/hil/example_capture.py) ---
# The archives are produced on the F030 bench; this gate checks the committed
# files, their samplerate and the viewer links in docs/examples.md. No
# hardware needed.
.PHONY: test-example-captures
test-example-captures:
	@$(PYTHON) tests/hil/test_example_captures.py

# --- Browser decoder selftest (see tools/1wire_vis/run_selftest.py) ---
# selftest.html is the only executable check of the decoder that ships to
# users. It needs a real browser (file:// loading, DecompressionStream, the
# 32.8 M-sample bundled capture), so this target is not part of `make check`:
# install the pinned Playwright and Chromium first (requirements-selftest.txt).
.PHONY: test-viewer
test-viewer:
	@$(PYTHON) tools/1wire_vis/run_selftest.py

# =============================================================================
# BUILD TARGETS
# =============================================================================

# Set 'all' as the default target
.DEFAULT_GOAL := all

# Build all targets by default: the ELF binary, the HEX file, and the raw binary file
all: download-deps $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin

# Define the object files that need to be built from C and assembly source files.
# Every object is prefixed with the app name and the selected part, because the
# compile flags differ along both axes and a shared object name would otherwise
# be reused stale across invocations:
#   APP=      -DUART_TX_BUF_SIZE
#   OW_TARGET -mcpu / -DOW_SYSCLK_MHZ
#   OW_CHIP   -DSTM32Fxxx, the startup file, the linker script
# The part component is not optional. With only the app prefix, `make OW_TARGET=f1`
# followed by `make OW_TARGET=f0` reused the f1 objects: only the startup and
# system files, whose basenames happen to differ per part, were recompiled, so
# the f0 firmware went on to link Cortex-M3 code compiled against
# src/ow_mcu.h (F1 section) with a 72 MHz prescaler - the two families' bit-slot
# timings differ by that factor. It showed up as a confusing assembler failure
# ("invalid constant after fixup") on the one freshly-named file rather than as
# the stale link it actually was, and switching families within one build tree
# is ordinary usage, not a corner case.
#
# The clock knobs belong in the stamp for the same reason, and harder: SYSCLK_MHZ,
# TIM1_MHZ and HSE_MHZ reach the firmware as -DOW_* defines, so builds that
# differ only in core clock, timer kernel clock or crystal are different firmware.
# Without them in the name, building the 180MHz, raw-HSI 16MHz and raw-HSE 8MHz
# variants of one part in sequence reused the first build's objects for the other
# two, and each of those silently shipped the 180MHz prescaler, bit-slot timings
# and console divisor. That is the most dangerous shape this bug can take: it
# compiles clean, links, and is wrong on hardware only.
#
# The values are the *effective* ones (the command line, else the part default),
# so a default build and an explicit one that agree still share objects.
OW_EFF_SYSCLK := $(if $(SYSCLK_MHZ),$(SYSCLK_MHZ),$(CHIP_SYSCLK_MHZ))
OW_EFF_HSE := $(if $(HSE_MHZ),$(HSE_MHZ),$(CHIP_HSE_MHZ))
OW_TIM1_TAG := $(if $(TIM1_MHZ),_tim$(TIM1_MHZ)mhz,)
# EXT is a per-build knob (-D... user flags) that reaches every translation
# unit, so it belongs in the stamp for the very reason the comment above gives
# for the clock knobs: two builds of the same part that differ only in EXT are
# different firmware, and without EXT in the object name rebuilding one after
# the other silently reuses the first build's objects. Sanitise the flag list
# into a filename-safe tag (spaces -> underscores).
OW_EFF_EXT := $(strip $(EXT))
OW_EXT_TAG := $(subst $(space),_,$(OW_EFF_EXT))
# OPT is a per-build knob like EXT above (release vs `make debug`): two builds
# of the same part that differ only in OPT are different firmware, and without
# OPT in the object name rebuilding one after the other silently reuses the
# first build's objects. Release keeps the historical names; any other profile
# gets the sanitised flag list appended (spaces to underscores, like
# OW_EXT_TAG above), so `make debug`, a custom OPT=... on the command line
# and any future profile each land in their own namespace - sharing one
# fixed tag would only move the same bug one level down.
# Decided at parse time on purpose, using globals only: pattern rules expand
# their targets once when the makefile is parsed, so the target-specific
# value (`debug: OPT = ...`, visible only at use time) would never reach
# them. A command-line OPT=... is global and caught by direct comparison;
# `make debug` (whose OPT is target-specific) is caught through MAKECMDGOALS
# with the tag spelled from OPT_DEBUG, itself global. Sub-makes do not
# inherit goals (test-ram and friends recurse with explicit goals), so their
# objects keep release names.
OPT_TAG = $(if $(filter-out $(subst $(space),_,$(strip $(OPT_RELEASE))),$(subst $(space),_,$(strip $(OPT)))),_opt$(subst $(space),_,$(strip $(OPT))),$(if $(filter debug,$(MAKECMDGOALS)),_opt$(subst $(space),_,$(strip $(OPT_DEBUG))),))
OBJ_STAMP = $(OW_TARGET)_$(OW_CHIP)_$(OW_EFF_SYSCLK)mhz$(OW_TIM1_TAG)$(if $(OW_EFF_HSE),_hse$(OW_EFF_HSE),)$(if $(OW_EFF_EXT),_$(OW_EXT_TAG))$(OPT_TAG)
OBJ = $(addprefix $(BUILD_DIR)/$(APP)_$(OBJ_STAMP)_,$(notdir $(SRC:.c=.o)))
vpath %.c $(sort $(dir $(SRC))) # Set the search path for C source files

OBJ += $(addprefix $(BUILD_DIR)/$(APP)_$(OBJ_STAMP)_,$(notdir $(ASM:.s=.o)))
vpath %.s $(sort $(dir $(ASM))) # Set the search path for A source files

# --- Explicit dependency lists (do NOT rely on the -MMD depfiles) ---
#
# The depfiles this build generates end up with CRLF line endings on Windows,
# and GNU make only honours a trailing backslash as a line continuation when
# it is the very last byte of the line. The CR in front of the LF therefore
# terminates the rule early, so every prerequisite the depfile lists is
# silently dropped: -include still reads the file, but the target keeps only
# the pattern rule's own `%.c` prerequisite.
#
# The failure is invisible and dangerous. `make` prints a normal compile, the
# build is clean, and it links a stale object - editing a header or an
# include-only driver part recompiles nothing. During the F4 rearm bench that
# made several runs flash the previous day's firmware and produced diagnostic
# output that could never appear in the image (the strings were absent from the
# ELF), which sent the investigation after two wrong root causes. Linux CI does
# not see it, the depfiles there use LF.
#
# So the dependencies are listed explicitly instead. Cost: one extra stat per
# header per object, which is negligible next to the compile it may trigger.
OW_INC_HDRS = $(wildcard inc/*.h) $(wildcard src/*.h) $(wildcard examples/app/*.h)

# src/ds18b20.c is an umbrella translation unit: it #includes its driver
# parts below, so editing one of them must rebuild the object file.
# -MP gives each part a phony target of its own, which would otherwise defeat
# the dependency even where depfiles do parse.
# (src/ds2431_txn.c used to be in this list when it was an include-only part;
# it is now a regular TU and is covered by OW_INC_HDRS + its own pattern rule.)
OW_DRIVER_PARTS = src/ds18b20_resolution.c src/ds18b20_txn.c \
                  src/ds18b20_search.c src/ds18b20_measure.c

# Specify how to compile a C source file into an object file
$(BUILD_DIR)/$(APP)_$(OBJ_STAMP)_%.o: %.c $(OW_INC_HDRS) Makefile | $(BUILD_DIR)
	$(CC) -c $(FLAG) $(OPT) $(EXT) $< -o $@

# The ds18b20 umbrella unit needs the include-only parts on top of the shared list.
$(BUILD_DIR)/$(APP)_$(OBJ_STAMP)_ds18b20.o: $(OW_DRIVER_PARTS)

# Specify how to compile an assembly source file into an object file
$(BUILD_DIR)/$(APP)_$(OBJ_STAMP)_%.o: %.s Makefile | $(BUILD_DIR)
	$(AS) -c $(FLAG) $(OPT) $(EXT) -Wa,-a,-ad,-alms=$(BUILD_DIR)/$(APP)_$(OBJ_STAMP)_$(notdir $(<:.s=.lst)) $< -o $@

# Always relink, even when nothing is older than the ELF.
#
# The output name is ds18b20_<APP>.elf, so it encodes the app and nothing else,
# while $(OBJ) is stamped with the family, part and clock. Building one variant
# and then another therefore leaves two different object lists pointing at one
# ELF: after `make OW_TARGET=f0 APP=x` followed by `make OW_TARGET=f4
# OW_CHIP=f446xx APP=x`, the F4 objects are all older than the F0 ELF that is
# still sitting there, make considers the link up to date, and `make program`
# flashes the previous build's hex. It compiles clean, passes every check, and
# puts the wrong firmware on the board - which is how it reached hardware three
# times in one session.
#
# Stamping the output name instead would fix it and break every path that names
# the artefact: st-flash, the J-Flash project, the Ozone project and the README
# all refer to build/ds18b20_<APP>.hex. Forcing the relink keeps those names and
# costs one link invocation. Object-level incrementality - the part that actually
# costs time - is unaffected: $(OBJ) is still per-variant, so a rebuild of the same
# variant recompiles nothing.
.PHONY: FORCE_RELINK
FORCE_RELINK:

# Include the depfiles gcc writes next to the objects (see FLAG).
# NOTE: the depfiles are NOT read. gcc writes them with CRLF on Windows, which
# breaks their continuation lines, and with -MP removed they only ever added
# phony targets. The object rule below carries the real dependency list.

# Specify how to build the final executable file
$(BUILD_DIR)/$(TARGET).elf: $(OBJ) Makefile FORCE_RELINK
	$(CC) $(OBJ) $(LDFLAGS) $(OPT) $(EXT) -o $@
	$(SZ) $@

# Specify how to build the hex file using the elf file
$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(HEX) $< $@

# Specify how to build the bin file using the elf file
$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf | $(BUILD_DIR)
	$(BIN) $< $@

# --- Library-only target ------------------------------------------------------
# Builds just the five driver sources into a static archive, using the same
# flags (CPU core, device macro, clock, includes, optimization) as the
# firmware build. A downstream project links this archive into its own
# firmware and supplies its own CMSIS headers, startup file, linker script
# and syscalls. No examples, no app layer, no vector table needed.
#
#   make OW_MCU=STM32H503xx lib            # build libstm32_async_1wire_<stamp>.a
#   make OW_MCU=STM32H503xx SYSCLK_MHZ=250 lib
#   make OW_TARGET=f1 lib                  # legacy family selector
#
# Link example (plain GCC):
#   arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -T my_app.ld \
#       -Ipath/to/inc -Ipath/to/CMSIS/core -Ipath/to/CMSIS/device \
#       -DSTM32H503xx my_app.c build/libstm32_async_1wire_h5_h503cb_64mhz_hse8.a \
#       -lc -lm -lnosys -Wl,--gc-sections -o my_app.elf
#
LIB_SRC = src/onewire.c src/ds18b20.c src/ds2431.c src/ds2431_txn.c src/ds2413.c src/ow_stats.c
LIB_OBJ_STAMP = $(OW_TARGET)_$(OW_CHIP)_$(OW_EFF_SYSCLK)mhz$(OW_TIM1_TAG)$(if $(OW_EFF_HSE),_hse$(OW_EFF_HSE),)$(if $(OW_EFF_EXT),_$(OW_EXT_TAG))$(OPT_TAG)
LIB_OBJ = $(addprefix $(BUILD_DIR)/lib_$(LIB_OBJ_STAMP)_,$(notdir $(LIB_SRC:.c=.o)))
LIB_ARCHIVE = $(BUILD_DIR)/libstm32_async_1wire_$(LIB_OBJ_STAMP).a

lib: download-deps $(LIB_ARCHIVE)

$(BUILD_DIR)/lib_$(LIB_OBJ_STAMP)_%.o: %.c $(OW_INC_HDRS) Makefile | $(BUILD_DIR)
	$(CC) -c $(FLAG) $(OPT) $(EXT) $< -o $@

$(LIB_ARCHIVE): $(LIB_OBJ) Makefile | $(BUILD_DIR)
	$(AR) rc $@ $^

.PHONY: lib

# Create the build directory if it doesn't exist
$(BUILD_DIR):
	mkdir $@

# Perform the 'debug' target, which enables debug symbols and builds the project
debug: OPT = $(OPT_DEBUG)
debug: download-deps all

# Display compiler version information.
gccversion :
	@$(CC) --version

# Program the device using st-link.
program: $(BUILD_DIR)/$(TARGET).hex
	$(STLINK) $(STLINK_FLAGS)

# Program the device using jlink.
jprogram: $(BUILD_DIR)/$(TARGET).hex
	$(JLINK) $(JLINK_FLAGS)

# Build artifacts, plus anything a CMake install left outside build/ (the
# ci.yml cmake job installs under build/, a local one need not). The glob
# matches nothing on a fresh tree and rm -f on a non-existent path exits 0,
# so this is safe in a 'make clean && make' chain.
.PHONY: clean lib
clean:
	rm -fR $(BUILD_DIR) prefix*/

# =============================================================================
# HOST TESTS (compiled with the host toolchain, run on the build machine)
# The driver is compiled through tests/mock/ds18b20_test_access.c (which
# #includes src/ds18b20.c); hardware behaviour is simulated by hw_model.c.
# =============================================================================

HOST_CC ?= gcc
TEST_MOCK = tests/mock
TEST_DIR  = tests/test
TEST_OUT  = build/test
TEST_SRC  = $(TEST_DIR)/test_main.c \
            $(TEST_DIR)/test_state_machine.c \
            $(TEST_DIR)/test_scratchpad.c \
            $(TEST_DIR)/test_bus_release.c \
            $(TEST_DIR)/test_search.c \
            $(TEST_DIR)/test_alarm_search.c \
            $(TEST_DIR)/test_crc8.c \
            $(TEST_DIR)/test_pulse_encoding.c \
            $(TEST_DIR)/test_presence.c \
            $(TEST_DIR)/test_rom_addressing.c \
            $(TEST_DIR)/test_timing.c \
            $(TEST_DIR)/test_temperature.c \
            $(TEST_DIR)/test_resolution.c \
            $(TEST_DIR)/test_broadcast.c \
            $(TEST_DIR)/test_read_rom.c \
            $(TEST_DIR)/test_alarm_thresholds.c \
            $(TEST_DIR)/test_eeprom.c \
            $(TEST_DIR)/test_parasite.c \
            $(TEST_DIR)/test_dmamux.c \
            $(TEST_DIR)/test_dma.c \
            $(TEST_DIR)/test_dma_contract.c \
            $(TEST_DIR)/test_port_init_contract.c \
            $(TEST_DIR)/test_ow_stats.c \
            $(TEST_DIR)/test_rcr_limits.c \
            $(TEST_DIR)/test_clock_check.c \
            $(TEST_DIR)/test_tim_model.c \
            $(TEST_DIR)/test_protocol_host.c \
             $(TEST_MOCK)/hw_model.c \
            $(TEST_MOCK)/ow_slave_model.c \
            $(TEST_MOCK)/ds18b20_test_spy.c \
            $(TEST_MOCK)/ds18b20_test_access.c \
            $(TEST_MOCK)/ow_stats_test_access.c \
            $(TEST_DIR)/test_harness_api.c \
            $(TEST_DIR)/test_app_uart.c
# Host tests compile at production optimization (-O2 -flto) instead of -O0,
# which re-reads memory by construction.  The compiler-enforced guard for a
# lost 'volatile' qualifier on the DMA capture path is
# -Werror=discarded-qualifiers in TEST_FLAG below: passing a volatile buffer
# into a non-volatile parameter becomes a hard build error, deterministically.
# (LTO alone is not that net -- the synchronous host mock is value-correct, so
# the optimizer may legally forward the mock's DMA writes to the loads, and
# the tests still pass.)  COVERAGE=1 (gcov) conflicts with LTO and opts out
# via TEST_OPT; override anytime with TEST_OPT='' or e.g. TEST_OPT=-O0.
ifeq ($(COVERAGE),1)
TEST_OPT ?= -O0
else
TEST_OPT ?= -O2 -flto
endif
# Pointer<->register casts (driver targets a 32-bit Cortex-M3) are expected
# on a 64-bit host; suppress the size warnings. The compile-only clock checks
# below take the same pair so they stay warning-free as well.
TEST_CAST_FLAGS = -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast
# OW_TARGET=f0 runs the same suite against the STM32F0 backend mock,
# OW_TARGET=g0 against the STM32G0 backend mock.
ifeq ($(OW_TARGET),f0)
TEST_PORT_FLAG = -DSTM32F0
TEST_EXE = $(TEST_OUT)/ds18b20_test_f0.exe
else ifeq ($(OW_TARGET),f3)
TEST_PORT_FLAG = -DSTM32F3
TEST_EXE = $(TEST_OUT)/ds18b20_test_f3.exe
else ifeq ($(OW_TARGET),f4)
TEST_PORT_FLAG = -DSTM32F4
TEST_EXE = $(TEST_OUT)/ds18b20_test_f4.exe
else ifeq ($(OW_TARGET),f7)
TEST_PORT_FLAG = -DSTM32F7
TEST_EXE = $(TEST_OUT)/ds18b20_test_f7.exe
else ifeq ($(OW_TARGET),g0)
TEST_PORT_FLAG = -DSTM32G0
TEST_EXE = $(TEST_OUT)/ds18b20_test_g0.exe
else ifeq ($(OW_TARGET),g4)
TEST_PORT_FLAG = -DSTM32G4
TEST_EXE = $(TEST_OUT)/ds18b20_test_g4.exe
else ifeq ($(OW_TARGET),l4)
TEST_PORT_FLAG = -DSTM32L4
TEST_EXE = $(TEST_OUT)/ds18b20_test_l4.exe
else ifeq ($(OW_TARGET),c5)
TEST_PORT_FLAG = -DSTM32C5
TEST_EXE = $(TEST_OUT)/ds18b20_test_c5.exe
else ifeq ($(OW_TARGET),h5)
TEST_PORT_FLAG = -DSTM32H5
TEST_EXE = $(TEST_OUT)/ds18b20_test_h5.exe
else ifeq ($(OW_TARGET),u5)
TEST_PORT_FLAG = -DSTM32U5 -DOW_HSE_MHZ=$(CHIP_HSE_MHZ)
TEST_EXE = $(TEST_OUT)/ds18b20_test_u5.exe
else ifeq ($(OW_TARGET),h7)
TEST_PORT_FLAG = -DSTM32H7
TEST_EXE = $(TEST_OUT)/ds18b20_test_h7.exe
else ifeq ($(OW_TARGET),f1)
TEST_PORT_FLAG = -DSTM32F1
TEST_EXE = $(TEST_OUT)/ds18b20_test.exe
else
# A known firmware family without a host mock must not inherit the F1 flag:
# it would compile the F1 header at the requested clock and die on its #error,
# which looks like a broken source tree instead of a missing test backend.
# TEST_FLAG is recursive, so this error fires only when a host-test rule
# actually expands it; firmware builds of the same family never touch TEST_FLAG.
TEST_PORT_FLAG = $(error OW_TARGET='$(OW_TARGET)' has no host test backend; host-modeled families: $(OW_HOST_TEST_TARGETS).)
TEST_EXE = $(TEST_OUT)/ds18b20_test_$(OW_TARGET).exe
endif
# Hook for defines only the host suite should see, the counterpart of EXT
# for the firmware build. It is how the port setup contract tables were
# generated: `make test TEST_EXTRA_FLAG=-DOW_PORT_INIT_CAPTURE` makes the
# contract test print what each backend programs instead of asserting, so
# the expectations are the backends' real behaviour rather than my
# reading of them. Empty by default, so the normal suite is unaffected.
TEST_EXTRA_FLAG ?=

# The host suite's clock: mirrors the firmware build, which always passes
# -DOW_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) from chips/<part>.mk. Placed before
# $(TEST_EXTRA_FLAG) on purpose, so an explicit TEST_EXTRA_FLAG clock (e.g.
# the ci 84MHz/25MHz-crystal F4 run) still wins by last-`-D`-wins.
TEST_FLAG = -DHOST_BUILD -DDS18B20_TEST_HARNESS -DOW_STATS_ENABLE=1 $(TEST_PORT_FLAG) -DOW_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) $(TEST_EXTRA_FLAG) -Wall -Wextra -Wswitch-enum \
            -Werror=discarded-qualifiers \
            -Wno-unused-parameter $(TEST_CAST_FLAGS) \
            $(if $(COVERAGE),--coverage,)
# -Isrc exposes the library-internal engine headers (ow_port.h, ow_mcu.h) to
# the host tests that drive the port directly; the library itself reaches them
# by same-directory quote include.  Public consumers never see them.
TEST_INC  = -Iinc -Isrc -Iexamples/app -I$(TEST_MOCK)

# Extra host executables for this family, built and run alongside $(TEST_EXE).
# Empty for every family but F4, which carries a second clock that is a
# genuinely different code path rather than a different constant: the F446's
# 180MHz brings the over-drive sequence and its own PLL branch, and the 168MHz
# F407 clock has neither - stm32f407xx.h does not even define PWR_CR_ODEN. One
# suite, two clocks, so the 180MHz asserts in test_timing.c (PWR clock, ODEN,
# ODSWEN, 5 wait states, PLLN=360) are compiled and run at all, and so a
# regression in that branch cannot hide behind the 168MHz build passing.
ifneq ($(filter f4,$(OW_TARGET)),)
TEST_F4_180_FLAG = $(TEST_FLAG) -DSTM32F446xx -DOW_SYSCLK_MHZ=180
TEST_F4_180_EXE = $(TEST_OUT)/ds18b20_test_f4_180mhz.exe
TEST_EXTRA_EXES = $(TEST_F4_180_EXE)
endif
# Mirror of the F4 second clock: the G4's 16MHz raw-HSI branch is a genuinely
# different code path from the 170MHz HSE+PLL default (no PLL, no flash
# latency change, SWS stays on HSI), so the suite runs at both. The default
# build already covers 170MHz through the header default, hence the extra
# executable forces the low clock instead of the high one.
ifneq ($(filter g4,$(OW_TARGET)),)
TEST_G4_16_FLAG = $(TEST_FLAG) -DSTM32G474xx -DOW_SYSCLK_MHZ=16
TEST_G4_16_EXE = $(TEST_OUT)/ds18b20_test_g4_16mhz.exe
TEST_EXTRA_EXES = $(TEST_G4_16_EXE)
endif
# The L4's 80MHz HSI16+PLL default and 16MHz raw-HSI16 branch are different
# code paths: the low clock turns the PLL on not at all, so a regression in
# either cannot hide behind the other build passing. The default build covers
# 80MHz through chips/l476rg.mk, hence the extra executable forces 16MHz.
ifneq ($(filter l4,$(OW_TARGET)),)
TEST_L4_16_FLAG = $(TEST_FLAG) -DSTM32L476xx -DOW_SYSCLK_MHZ=16
TEST_L4_16_EXE = $(TEST_OUT)/ds18b20_test_l4_16mhz.exe
TEST_EXTRA_EXES = $(TEST_L4_16_EXE)
endif
# H5 carries two extra clocks, both genuinely different code paths from the
# 64MHz raw-HSI default: 250MHz is the HSE+PLL1 branch (VOS0, 5 wait states,
# PLL1CFGR/PLL1DIVR and the CFGR1 switch) and 8MHz is the raw-HSE branch (an
# HSERDY wait, the CFGR1 switch, 0 wait states, no PLL). One suite, three
# clocks, so the per-clock asserts in test_timing.c are compiled and run at
# all, and a regression in either branch cannot hide behind the 64MHz build
# passing. The 250MHz build also compiles app.c's PLL divider invariants
# (_Static_assert on HSE/M x 125 / 2 == 250 with M = HSE/4).
ifneq ($(filter h5,$(OW_TARGET)),)
TEST_H5_250_FLAG = $(TEST_FLAG) -DOW_SYSCLK_MHZ=250 -DOW_HSE_MHZ=8
TEST_H5_250_EXE = $(TEST_OUT)/ds18b20_test_h5_250mhz.exe
TEST_H5_8_FLAG = $(TEST_FLAG) -DOW_SYSCLK_MHZ=8 -DOW_HSE_MHZ=8
TEST_H5_8_EXE = $(TEST_OUT)/ds18b20_test_h5_8mhz.exe
TEST_EXTRA_EXES = $(TEST_H5_250_EXE) $(TEST_H5_8_EXE)
endif
# C5 carries two extra clocks, both genuinely different code paths from the
# 144MHz HSE->PSI default: 48MHz is the HSIDIV3 reset source (no waits, no
# flash change, no mux switch) and 8MHz is the raw-HSE branch (an HSERDY wait,
# the CFGR1 switch, 0 wait states, no PSI). One suite, three clocks, so the
# per-clock asserts in test_timing.c are compiled and run at all.
ifneq ($(filter c5,$(OW_TARGET)),)
TEST_C5_48_FLAG = $(TEST_FLAG) -DOW_SYSCLK_MHZ=48
TEST_C5_48_EXE = $(TEST_OUT)/ds18b20_test_c5_48mhz.exe
TEST_C5_8_FLAG = $(TEST_FLAG) -DOW_SYSCLK_MHZ=8 -DOW_HSE_MHZ=8
TEST_C5_8_EXE = $(TEST_OUT)/ds18b20_test_c5_8mhz.exe
TEST_EXTRA_EXES = $(TEST_C5_48_EXE) $(TEST_C5_8_EXE)
endif
# U5 carries the 160MHz HSE+PLL1 default and the 16MHz HSI16 alternative.
# The extra executable forces 16MHz so the per-clock asserts in
# test_timing.c are compiled and run on both paths.
ifneq ($(filter u5,$(OW_TARGET)),)
TEST_U5_BASE_FLAG = $(filter-out -DOW_SYSCLK_MHZ=%,$(TEST_FLAG))
TEST_U5_16_FLAG = $(TEST_U5_BASE_FLAG) -DOW_SYSCLK_MHZ=16
TEST_U5_16_EXE = $(TEST_OUT)/ds18b20_test_u5_16mhz.exe
TEST_EXTRA_EXES = $(TEST_U5_16_EXE)
endif
# H7 host suite covers the 240/240 default, 64/64 raw-HSI fallback, and the
# split 480/240 mode (core/SYSCLK/TIM1 MHz). The split clock exercises a
# distinct PLL P divider and HPRE path while preserving the driver timer ceiling.
ifneq ($(filter h7,$(OW_TARGET)),)
TEST_H7_BASE_FLAG = $(filter-out -DOW_SYSCLK_MHZ=%,$(TEST_FLAG))
TEST_H7_64_FLAG = $(TEST_H7_BASE_FLAG) -DOW_SYSCLK_MHZ=64 -DOW_TIM1_MHZ=64
TEST_H7_64_EXE = $(TEST_OUT)/ds18b20_test_h7_64mhz.exe
TEST_H7_480_FLAG = $(TEST_H7_BASE_FLAG) -DOW_SYSCLK_MHZ=480 -DOW_TIM1_MHZ=240
TEST_H7_480_EXE = $(TEST_OUT)/ds18b20_test_h7_480_240mhz.exe
TEST_EXTRA_EXES = $(TEST_H7_64_EXE) $(TEST_H7_480_EXE)
endif
# F7 carries two extra clocks besides the HSE 216MHz default: the same 216MHz
# from HSI16+PLL (a different PLL source, same over-drive/latency path) and the
# 16MHz raw-HSI bring-up clock (no PLL, no over-drive, no prescalers). One
# suite, three clocks, so the per-clock asserts in test_timing.c are compiled
# and run at all.
ifneq ($(filter f7,$(OW_TARGET)),)
TEST_F7_BASE_FLAG = $(filter-out -DOW_SYSCLK_MHZ=%,$(TEST_FLAG))
TEST_F7_HSI_FLAG = $(TEST_F7_BASE_FLAG) -DOW_SYSCLK_MHZ=216 -DOW_F7_PLL_HSI
TEST_F7_HSI_EXE = $(TEST_OUT)/ds18b20_test_f7_hsi216mhz.exe
TEST_F7_16_FLAG = $(TEST_F7_BASE_FLAG) -DOW_SYSCLK_MHZ=16
TEST_F7_16_EXE = $(TEST_OUT)/ds18b20_test_f7_16mhz.exe
TEST_F7_CRYSTAL_FLAG = $(TEST_F7_BASE_FLAG) -DOW_SYSCLK_MHZ=216 -DOW_F7_HSE_BYPASS=0
TEST_F7_CRYSTAL_EXE = $(TEST_OUT)/ds18b20_test_f7_crystal216mhz.exe
TEST_EXTRA_EXES = $(TEST_F7_HSI_EXE) $(TEST_F7_16_EXE) $(TEST_F7_CRYSTAL_EXE)
endif

# Per-family suffix for the host-test artefacts, so the six families do not
# share one output file. Defined once because three near-identical nested-if
# chains had already drifted: adding f3 to the low-power one and not the other
# two left the active-drive and ndebug names with an unbalanced paren, which
# only the ndebug job noticed - and it failed on CI while all five host-test
# jobs went red on an artefact name rather than on a test.
TEST_FAM_SUFFIX = $(if $(filter f0,$(OW_TARGET)),_f0,$(if $(filter f3,$(OW_TARGET)),_f3,$(if $(filter f4,$(OW_TARGET)),_f4,$(if $(filter f7,$(OW_TARGET)),_f7,$(if $(filter g0,$(OW_TARGET)),_g0,$(if $(filter g4,$(OW_TARGET)),_g4,$(if $(filter l4,$(OW_TARGET)),_l4,$(if $(filter c5,$(OW_TARGET)),_c5,$(if $(filter h5,$(OW_TARGET)),_h5,$(if $(filter u5,$(OW_TARGET)),_u5,$(if $(filter h7,$(OW_TARGET)),_h7,)))))))))))

# --- DS2431 EEPROM driver (second 1-Wire device driver) host tests ----------
# The DS2431 driver is compiled through tests/mock/ds2431_test_access.c (which
# #includes src/ds2431.c + src/onewire.c); hardware behaviour is simulated by
# hw_model.c, exactly like the DS18B20 suite. It is its own executable because
# the two drivers share the onewire layer's statics and cannot link into one
# binary. Runs as part of every `make test` on the active OW_TARGET, which is
# what also exercises the family-sized command buffer (8-bit ow_pulse_t on
# F0/F1/F3/G0/G4/L4/C5/H5/U5, 16-bit on F4/F7/H7). All variables are defined here, above the
# variant sections, because GNU make expands rule prerequisites as the file is
# read: test-lowpower/test reference these names from earlier recipes.
DS2431_PARTS = src/ds2431_txn.c
TEST_DS2431_SRC = \
    $(TEST_DIR)/test_main_ds2431.c \
    $(TEST_DIR)/test_ds2431.c \
    $(TEST_MOCK)/hw_model.c \
    $(TEST_MOCK)/ds2431_test_access.c
TEST_DS2431_EXE = $(TEST_OUT)/ds2431_test$(TEST_FAM_SUFFIX).exe
TEST_DS2431_LP_EXE = $(TEST_OUT)/ds2431_test_lowpower$(TEST_FAM_SUFFIX).exe
TEST_DS2431_ACTIVE_EXE = $(TEST_OUT)/ds2431_test_active$(TEST_FAM_SUFFIX).exe
TEST_DS2431_NG_EXE = $(TEST_OUT)/ds2431_test_ndebug$(TEST_FAM_SUFFIX).exe

.PHONY: test-ds2431
test-ds2431: $(TEST_DS2431_EXE)
	$(TEST_DS2431_EXE)

$(TEST_DS2431_EXE): $(TEST_DS2431_SRC) src/ds2431.c $(DS2431_PARTS) src/onewire.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_DS2431_SRC) -o $@

$(TEST_DS2431_LP_EXE): $(TEST_DS2431_SRC) src/ds2431.c $(DS2431_PARTS) src/onewire.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_LP_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_DS2431_SRC) -o $@

$(TEST_DS2431_ACTIVE_EXE): $(TEST_DS2431_SRC) src/ds2431.c $(DS2431_PARTS) src/onewire.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_ACTIVE_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_DS2431_SRC) -o $@

$(TEST_DS2431_NG_EXE): $(TEST_DS2431_SRC) src/ds2431.c $(DS2431_PARTS) src/onewire.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_NG_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_DS2431_SRC) -o $@

# --- DS2413 dual-channel switch driver host tests ---------------------------
# One TU: src/ds2413.c is compiled through tests/mock/ds2413_test_access.c
# together with src/onewire.c, and hw_model.c simulates the timer/DMA.
TEST_DS2413_SRC = \
    $(TEST_DIR)/test_main_ds2413.c \
    $(TEST_DIR)/test_ds2413.c \
    $(TEST_MOCK)/hw_model.c \
    $(TEST_MOCK)/ds2413_test_access.c
TEST_DS2413_EXE = $(TEST_OUT)/ds2413_test$(TEST_FAM_SUFFIX).exe

.PHONY: test-ds2413
test-ds2413: $(TEST_DS2413_EXE)
	$(TEST_DS2413_EXE)

$(TEST_DS2413_EXE): $(TEST_DS2413_SRC) src/ds2413.c src/onewire.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_DS2413_SRC) -o $@

# Low-power variant: the same suite re-built with -DOW_LOW_POWER=1.
# MOCK_WFE_HOOK routes the host __WFE() through mock_wfe_set_hook, which lets
# one test deliver the TIM1 update event asynchronously and exercise the
# shared ow_op_done() sleep branch; with no hook installed it is the same
# no-op the plain stub provides, so the rest of the suite is unaffected.
TEST_LP_FLAG = $(TEST_FLAG) -DOW_LOW_POWER=1 -DMOCK_WFE_HOOK
TEST_LP_EXE = $(TEST_OUT)/ds18b20_test_lowpower$(TEST_FAM_SUFFIX).exe

TEST_CLOCK_FLAG = $(if $(filter f0,$(1)),STM32F0,$(if $(filter f3,$(1)),STM32F3,$(if $(filter f4,$(1)),STM32F4,$(if $(filter f7,$(1)),STM32F7,$(if $(filter g0,$(1)),STM32G0,$(if $(filter g4,$(1)),STM32G4,$(if $(filter l4,$(1)),STM32L476xx,$(if $(filter c5,$(1)),STM32C5,$(if $(filter h5,$(1)),STM32H5,$(if $(filter u5,$(1)),STM32U5,$(if $(filter h7,$(1)),STM32H743xx,STM32F1)))))))))))
# This one defaults to _f1 rather than to nothing, so the family-macro compile
# check keeps a distinct object for the default family; $(or) supplies that only
# when the shared suffix is empty.
TEST_CLOCK_OBJ = $(TEST_OUT)/test_sysclk_fallback$(or $(TEST_FAM_SUFFIX),_f1).o
# No-default anti-regression twin: the same source WITHOUT -DOW_SYSCLK_MHZ,
# proving no family header smuggles a fallback default back in.
TEST_CLOCK_NODEFAULT_OBJ = $(TEST_OUT)/test_sysclk_nodefault$(or $(TEST_FAM_SUFFIX),_f1).o
# SystemCoreClock auto-path runner: the only host TU built WITHOUT
# -DOW_SYSCLK_MHZ (see tests/test/test_sysclk_auto.c).
TEST_AUTO_EXE = $(TEST_OUT)/test_sysclk_auto$(or $(TEST_FAM_SUFFIX),_f1).exe
# Per-part F4 fallback compile check: always built as part of `make test`,
# independent of the active OW_TARGET (see F4_PART_CLOCK_CHECKS below).

test: $(TEST_EXE) $(TEST_EXTRA_EXES) $(TEST_CLOCK_OBJ) $(TEST_CLOCK_NODEFAULT_OBJ) $(TEST_AUTO_EXE) clock-ref-check test-ds2431 test-ds2413
	$(TEST_EXE)
	$(TEST_AUTO_EXE)
	$(foreach x,$(TEST_EXTRA_EXES),$(x);)

# --- STM32F1 bus-drive mapping ---------------------------------------------
# OW_BUS_DRIVE is compile-time. Build a tiny register check once per class so
# the F1 MODE10 mapping is pinned independently of the default MAX table row.
TEST_BUS_DRIVE_VALUES = 0 1 2 3
TEST_BUS_DRIVE_EXES = $(foreach v,$(TEST_BUS_DRIVE_VALUES),$(TEST_OUT)/test_bus_drive_f1_$(v).exe)

.PHONY: test-bus-drive
test-bus-drive: $(TEST_BUS_DRIVE_EXES)
	$(foreach x,$(TEST_BUS_DRIVE_EXES),$(x);)

$(TEST_OUT)/test_bus_drive_f1_%.exe: tests/test/test_bus_drive_f1.c $(TEST_MOCK)/hw_model.c $(wildcard inc/*.h src/*.h tests/mock/*.h) Makefile | $(TEST_OUT)
	$(HOST_CC) -DHOST_BUILD -DSTM32F1 -DOW_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) -DOW_BUS_DRIVE=$* $(TEST_CAST_FLAGS) $(TEST_INC) $(TEST_OPT) tests/test/test_bus_drive_f1.c $(TEST_MOCK)/hw_model.c -o $@

ifeq ($(OW_TARGET),f1)
test: test-bus-drive
endif

# --- Per-family wrappers, generated ---------------------------------------
# Every variant is written once for the active OW_TARGET and reached from
# another family through a generated test-<variant>-<family> wrapper, so the set
# of families a variant is checked on is OW_KNOWN_TARGETS in one place instead of
# a hand-maintained list per variant. These were 15 near-identical rules that
# had already drifted: test-f1 was missing (f1 being the default, only bare
# `make test` covered it), and each variant listed its own three families, so
# adding one meant editing four places. test-clocks is generated too, but builds
# a compile-check object rather than delegating to a variant target.
# Variant SUFFIXES, not target names: "base" stands for the plain `test` target.
# Suffixes are what let a single function name both a variant's target and its
# wrapper, so the two can never disagree about how a variant is called. Note that
# an empty list element is not usable as the sentinel - `""` in a Make variable
# is two quote characters, not an empty string.
OW_TEST_VARIANTS = base lowpower active ndebug

ow_variant_target = $(if $(filter base,$(1)),test,test-$(1))
ow_wrapper_name = $(call ow_variant_target,$(1))-$(2)

define OWRULE_TEST_VARIANT
$(call ow_wrapper_name,$(1),$(2)):
	$$(MAKE) OW_TARGET=$(2) $(call ow_variant_target,$(1))
endef

define OWRULE_TEST_CLOCKS
test-clocks-$(1):
	$$(MAKE) OW_TARGET=$(1) $(TEST_OUT)/test_sysclk_fallback_$(1).o $(TEST_OUT)/test_sysclk_nodefault_$(1).o
endef

OW_TEST_WRAPPERS = $(foreach v,$(OW_TEST_VARIANTS),\
                     $(foreach f,$(OW_HOST_TEST_TARGETS),$(call ow_wrapper_name,$(v),$(f)))) \
                   $(foreach f,$(OW_HOST_TEST_TARGETS),test-clocks-$(f))
.PHONY: $(OW_TEST_WRAPPERS)
$(foreach v,$(OW_TEST_VARIANTS),\
   $(foreach f,$(OW_HOST_TEST_TARGETS),$(eval $(call OWRULE_TEST_VARIANT,$(v),$(f)))))
$(foreach f,$(OW_HOST_TEST_TARGETS),$(eval $(call OWRULE_TEST_CLOCKS,$(f))))

# --- Every family in one run ------------------------------------------------
# Bare `make test` and the variant targets cover one OW_TARGET (f1 unless
# selected), and CI spreads the families over a job matrix. This aggregate is
# the local equivalent: it asks every family in OW_KNOWN_TARGETS for its own
# test-<family> wrapper, so the family list lives in one place and a new
# backend is picked up here without editing this target. A hand-written list is
# what made a "run all families" sweep skip f3 once already.
#
# Serialised on purpose: test: depends on clock-ref-check, which builds the
# shared F4 per-part objects in build/test. Under -j two families would compile
# the same object at the same time.
OW_FAMILY_WRAPPERS = $(foreach f,$(OW_HOST_TEST_TARGETS),test-$(f))

.PHONY: test-all-families
.NOTPARALLEL: test-all-families
test-all-families: $(OW_FAMILY_WRAPPERS)
	@echo "all $(words $(OW_HOST_TEST_TARGETS)) host families passed: $(OW_HOST_TEST_TARGETS)"

# --- DMA arbitration priority knob (OW_DMA_PRIO) ---------------------
# OW_DMA_PRIO is compile-time, so the honest check is the whole contract
# suite rebuilt with a non-default class: the table's expected CR/CCR words
# carry the knob's bits (TEST_PRIO_BITS in test_dma_contract.c), which proves
# each backend actually programs them rather than defining a macro nobody
# reads. One family per encoding: f0 = classic DMA1 channel (CCR bits 12..13),
# f4/h7 = stream CR (bits 16..17, f4 adds CHSEL), h5 = GPDMA CCR (bits 22..23).
# A separate TEST_OUT keeps these artefacts apart from the default build.
OW_PRIO_FAMILIES = f0 f4 h5 u5 h7

.PHONY: test-dma-prio $(addprefix test-dma-prio-,$(OW_PRIO_FAMILIES))
.NOTPARALLEL: test-dma-prio
test-dma-prio: $(addprefix test-dma-prio-,$(OW_PRIO_FAMILIES))
	@echo "dma-prio: OW_DMA_PRIO=3 programmed on $(OW_PRIO_FAMILIES)"

$(addprefix test-dma-prio-,$(OW_PRIO_FAMILIES)): test-dma-prio-%:
	@mkdir -p build
	@$(MAKE) --no-print-directory OW_TARGET=$* TEST_OUT=build/test-prio \
	    TEST_EXTRA_FLAG=-DOW_DMA_PRIO=3 test >build/test-dma-prio-$*.log 2>&1
	@echo "dma-prio $*: class 3 reached the register word"

# --- Family-macro clock-value compile check (see test_sysclk_fallback.c) ---
# Compile-only, values mode: verifies that selecting a family through the raw
# family macro (STM32F0/F1/G0, the PlatformIO/STM32CubeMX path) resolves
# OW_FAMILY_*, and that the chips/<part>.mk clock passed explicitly via
# -D matches the literal table and the PLL/ceiling invariants. Runs as part
# of every test build so the part file and the literals can never drift.

$(TEST_CLOCK_OBJ): tests/test/test_sysclk_fallback.c Makefile | $(TEST_OUT)
	$(HOST_CC) -c -DOW_CHIP_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) -DOW_SYSCLK_VALUES_CHECK=1 -DOW_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) -D$(call TEST_CLOCK_FLAG,$(OW_TARGET)) $(TEST_CAST_FLAGS) $(TEST_INC) tests/test/test_sysclk_fallback.c -o $@

# --- No-default anti-regression twin (see test_sysclk_fallback.c) ---
# Compile-only, no -DOW_SYSCLK_MHZ on purpose: fails if any family header
# reintroduces a fallback default, and proves the family macro still resolves
# the backend token (the auto-path a header-less integration gets).

$(TEST_CLOCK_NODEFAULT_OBJ): tests/test/test_sysclk_fallback.c Makefile | $(TEST_OUT)
	$(HOST_CC) -c -DOW_CHIP_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) -D$(call TEST_CLOCK_FLAG,$(OW_TARGET)) $(TEST_CAST_FLAGS) $(TEST_INC) tests/test/test_sysclk_fallback.c -o $@

# --- SystemCoreClock auto-path runner (see tests/test/test_sysclk_auto.c) ---
# The only host TU built WITHOUT -DOW_SYSCLK_MHZ: defines its own
# SystemCoreClock, drives ow_port_init() through every supported frequency
# and checks the PSC plus the runtime IC4F tier. Runs in every `make test`.

$(TEST_AUTO_EXE): tests/test/test_sysclk_auto.c $(TEST_MOCK)/hw_model.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_PORT_FLAG) -DHOST_BUILD $(TEST_CAST_FLAGS) $(TEST_INC) $(TEST_OPT) tests/test/test_sysclk_auto.c $(TEST_MOCK)/hw_model.c -o $@

# --- Per-part F4 clock-value compile check (see test_sysclk_fallback.c) ---
# Compile-only values mode, built as part of every `make test` (via
# clock-ref-check): verifies that selecting the F4 family together with a
# device macro that is not the plain F407 one resolves the F4 backend, with
# *that part's* chips/<part>.mk clock - 84 MHz for the STM32F401 parts,
# 180 MHz for the STM32F446 - checked against the per-part literals instead
# of the 168 MHz F405/F407 value. The macro is taken from chips/<chip>.mk
# rather than repeated here, so renaming the part in one place cannot leave
# this guard testing a macro nothing builds. The nodefault twin (no clock
# -D) proves the part macro resolves the backend with no header default.
#
# Every F4 part with a clock of its own is listed here. Enumerating them in one
# list keeps a newly added variant from silently shipping without a guard - the
# xE part was checked for nothing at all until this was generalised from the
# single f401xc entry it started as, and the F446 is the case that matters most
# (180 MHz is a different PLL branch from 168, not just a different number).
# f407xx is left out on purpose: 168 MHz is the family-wide value that
# test_sysclk_fallback_f4.o already covers with the plain STM32F4 macro.
F4_PART_CLOCK_CHECKS = f401xc f446xx
F4_PART_CLOCK_OBJS = $(foreach c,$(F4_PART_CLOCK_CHECKS),$(TEST_OUT)/test_sysclk_fallback_$(c).o)
F4_PART_NODEFAULT_OBJS = $(foreach c,$(F4_PART_CLOCK_CHECKS),$(TEST_OUT)/test_sysclk_nodefault_$(c).o)

# The stem of the target is the part, so one pattern rule serves every F4 part;
# the sub-make below selects OW_CHIP, which is what makes CHIP_DEV_DEF the right
# part's macro. The chips/f4%.mk prerequisite rebuilds the object when the part
# file changes.
$(TEST_OUT)/test_sysclk_fallback_f4%.o: tests/test/test_sysclk_fallback.c Makefile chips/f4%.mk | $(TEST_OUT)
	$(HOST_CC) -c -DOW_CHIP_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) -DOW_SYSCLK_VALUES_CHECK=1 -DOW_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) -D$(call TEST_CLOCK_FLAG,f4) $(TEST_CAST_FLAGS) $(CHIP_DEV_DEF) -Iinc -Isrc -Iexamples/app -I$(TEST_MOCK) \
	    tests/test/test_sysclk_fallback.c -o $@
$(TEST_OUT)/test_sysclk_nodefault_f4%.o: tests/test/test_sysclk_fallback.c Makefile chips/f4%.mk | $(TEST_OUT)
	$(HOST_CC) -c -DOW_CHIP_SYSCLK_MHZ=$(CHIP_SYSCLK_MHZ) -D$(call TEST_CLOCK_FLAG,f4) $(TEST_CAST_FLAGS) $(CHIP_DEV_DEF) -Iinc -Isrc -Iexamples/app -I$(TEST_MOCK) \
	    tests/test/test_sysclk_fallback.c -o $@

# Built in a sub-make that selects the f4 family and the part, so CHIP_DEV_DEF is
# that part's macro. Recursion is what makes the part file the single source.
.PHONY: clock-ref-check
clock-ref-check:
	$(foreach c,$(F4_PART_CLOCK_CHECKS),$(MAKE) OW_TARGET=f4 OW_CHIP=$(c) $(TEST_OUT)/test_sysclk_fallback_$(c).o $(TEST_OUT)/test_sysclk_nodefault_$(c).o &&) true

.PHONY: test-clocks test-chips
test-clocks: test-chips test-mcu-dispatch test-mocks $(foreach f,$(OW_HOST_TEST_TARGETS),test-clocks-$(f)) clock-ref-check
# Every per-part F4 check, via the list above; kept as a target so the aggregate
# and `make test` reach the same check by a name a reader can find.
test-clocks-f4: clock-ref-check

# --- Opt-in low-power WFE path test build (-DOW_LOW_POWER=1) ---
# Compiles the SAME suite with the low-power path enabled so the
# __WFE()-related code (SEVONPEND, derived long-stage predicate, UIE) is exercised
# on the host. See tests/test/test_lowpower.c.
.PHONY: test-lowpower
test-lowpower: $(TEST_LP_EXE) $(TEST_DS2431_LP_EXE)
	$(TEST_LP_EXE)
	$(TEST_DS2431_LP_EXE)

# src/ds18b20.c is an amalgamated translation unit: the search / txn /
# resolution / measurement code lives in these include-only parts (guarded by
# DS18B20_DRIVER_BUILD). They are listed here as prerequisites because the
# test executables compile the sources directly rather than through per-object
# dependency files.
DS18B20_PARTS = src/ds18b20_resolution.c src/ds18b20_txn.c \
                src/ds18b20_search.c src/ds18b20_measure.c

# The headers the host suites compile against, as prerequisites. The firmware
# build gets this from -MMD depfiles, but the host build is a single gcc call
# producing one .exe, so there is no depfile to read - and without this, editing
# a header leaves the executables untouched. That is not a nuisance: it produced
# a *false pass*. Mutating the 180MHz IC4F tier in src/ow_port.h and re-running
# `make test` reported success, because the binary was stale; only a forced
# rebuild failed. A test that cannot be made to run is worse than no test.
TEST_HDRS = $(wildcard inc/*.h) $(wildcard src/*.h) $(wildcard examples/app/*.h) \
            $(wildcard $(TEST_MOCK)/*.h)

$(TEST_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

# The F4 suite at the F446's 180MHz. Same sources and same test_main, only the
# device macro and the clock differ, so the suite's own expectations have to
# hold at 180MHz as well - the bit-slot constants are µs figures and the TIM
# model is prescaler-driven, which is exactly what should be clock-independent.
# Kept as its own target (rather than a variable in $(TEST_EXE)) so a failure
# names the clock it happened at.
$(TEST_F4_180_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_F4_180_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

# The G4 suite at the 16MHz raw-HSI clock. Same sources and same test_main,
# only the clock differs, so the suite's own expectations have to hold at
# 16MHz as well - the bit-slot constants are us figures and the TIM model is
# prescaler-driven, which is exactly what should be clock-independent. Kept
# as its own target (rather than a variable in $(TEST_EXE)) so a failure
# names the clock it happened at.
$(TEST_G4_16_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_G4_16_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

# The L4 suite at the 16MHz raw-HSI16 clock: same sources and test_main, only
# the clock differs, so a regression in the PLL branch or the direct-HSI branch
# cannot hide behind the other build passing.
$(TEST_L4_16_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_L4_16_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

# The H5 suite at its two crystal clocks. Same sources and same test_main, only
# the clock differs, so the suite's own expectations have to hold at 250MHz and
# 8MHz too - the bit-slot constants are us figures and the TIM model is
# prescaler-driven, which is what should be clock-independent. Kept as their own
# targets (rather than variables in $(TEST_EXE)) so a failure names the clock it
# happened at.
$(TEST_H5_250_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_H5_250_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

$(TEST_H5_8_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_H5_8_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

# The C5 suite at its reset clock and its raw crystal clock. Same sources and
# same test_main, only the clock differs, so the suite's own expectations have
# to hold at 48MHz and 8MHz too - the bit-slot constants are us figures and the
# TIM model is prescaler-driven, which is what should be clock-independent.
$(TEST_C5_48_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_C5_48_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

$(TEST_C5_8_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_C5_8_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@
# The U5 suite at the 4MHz reset MSI clock: same sources and test_main, only
# the clock differs, so a regression in the raw-MSI branch cannot hide behind
# the 16MHz HSI16 build passing.
$(TEST_U5_16_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_U5_16_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

$(TEST_H7_64_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_H7_64_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

$(TEST_H7_480_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_H7_480_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@
# The F7 suite at HSI16+PLL 216MHz and at raw HSI16. Same sources and test_main,
# only the clock source differs, so a regression in either branch cannot hide
# behind the HSE build passing.
$(TEST_F7_HSI_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_F7_HSI_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@
$(TEST_F7_16_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_F7_16_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@
# Crystal instead of the ST-LINK MCO: same 216MHz path with HSEBYP cleared.
$(TEST_F7_CRYSTAL_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_F7_CRYSTAL_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) examples/app/app.c -o $@

$(TEST_LP_EXE): $(TEST_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c tests/test/test_lowpower.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_LP_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_SRC) tests/test/test_lowpower.c examples/app/app.c -o $@

$(TEST_OUT):
	mkdir -p $@

# --- Active-drive (push-pull write) test build (experimental, -DOW_DRIVE_ACTIVE=1) ---
# Runs only the active-drive test set (the full suite's pin-regression assertions
# assume the pin is never toggled outside the parasite strong-pull-up path).
TEST_ACTIVE_SRC = \
    $(TEST_DIR)/test_main_active.c \
    $(TEST_DIR)/test_active_drive.c \
    $(TEST_MOCK)/hw_model.c \
    $(TEST_MOCK)/ds18b20_test_spy.c \
    $(TEST_MOCK)/ds18b20_test_access.c \
    $(TEST_MOCK)/ow_stats_test_access.c \
    examples/app/app.c
TEST_ACTIVE_FLAG = $(TEST_FLAG) -DOW_DRIVE_ACTIVE=1
TEST_ACTIVE_EXE  = $(TEST_OUT)/ds18b20_test_active$(TEST_FAM_SUFFIX).exe

.PHONY: test-active
test-active: $(TEST_ACTIVE_EXE) $(TEST_DS2431_ACTIVE_EXE)
	$(TEST_ACTIVE_EXE)
	$(TEST_DS2431_ACTIVE_EXE)

$(TEST_ACTIVE_EXE): $(TEST_ACTIVE_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_ACTIVE_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_ACTIVE_SRC) -o $@

# --- Release-semantics build (-DNDEBUG + OW_TEST_PARAM_GUARD) ---
# Rebuilds the same suite with the public API asserts compiled out
# (-DNDEBUG), so the onewire_write_slots/read_data reject paths become
# observable as return codes instead of aborting the process. Backend
# reject paths run fail-soft in every test variant.
# See tests/test/test_param_guard.c and test_rcr_limits.c.
TEST_NG_FLAG = $(TEST_FLAG) -DNDEBUG -DOW_TEST_PARAM_GUARD
TEST_NG_SRC  = $(TEST_SRC) $(TEST_DIR)/test_param_guard.c
TEST_NG_EXE  = $(TEST_OUT)/ds18b20_test_ndebug$(TEST_FAM_SUFFIX).exe

.PHONY: test-ndebug
test-ndebug: $(TEST_NG_EXE) $(TEST_DS2431_NG_EXE)
	$(TEST_NG_EXE)
	$(TEST_DS2431_NG_EXE)

$(TEST_NG_EXE): $(TEST_NG_SRC) src/ds18b20.c $(DS18B20_PARTS) src/onewire.c examples/app/app.c $(TEST_HDRS) Makefile | $(TEST_OUT)
	$(HOST_CC) $(TEST_NG_FLAG) $(TEST_INC) $(TEST_OPT) $(TEST_NG_SRC) examples/app/app.c -o $@

# Depfiles are generated but deliberately NOT included: gcc writes them with
# CRLF on Windows, GNU make does not honour a continuation whose backslash is
# followed by CR, so every prerequisite they list is dropped while the include
# itself still succeeds. The object rule carries the same dependencies
# explicitly (OW_INC_HDRS / OW_DRIVER_PARTS).

# =============================================================================
# FUZZ TARGETS (requires Clang with libFuzzer / SanitizerCoverage,
#              or GCC with AddressSanitizer + UndefinedBehaviorSanitizer)
# =============================================================================

FUZZ_CC      ?= clang
FUZZ_CFLAGS  = -fsanitize=fuzzer,address,undefined -g -O1 \
                -DFUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION \
                -DHOST_BUILD -DSTM32F1 -DOW_SYSCLK_MHZ=72 -Iinc -Itests/mock \
                -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast
FUZZ_LDFLAGS = -fsanitize=fuzzer,address,undefined
FUZZ_OUT     = build/fuzz
FUZZ_TIME    ?= 120
FUZZ_HW_MOCK = tests/mock/hw_model.c
FUZZ_SEEDS   = tests/fuzz/corpus
FUZZ_DICT    = tests/fuzz/ds18b20.dict
FUZZ_CORPUS  = $(FUZZ_OUT)/corpus

# Every harness shares the checked-in seed blobs and the command dictionary.
# Fuzzing writes into a per-target corpus under build/ so a run never dirties
# the checkout; CI caches $(FUZZ_CORPUS) to carry coverage across runs.
define run_fuzz
	-@mkdir -p $(FUZZ_CORPUS)/$(1)
	-@cp -n $(FUZZ_SEEDS)/* $(FUZZ_CORPUS)/$(1)/ 2>/dev/null || true
	$(FUZZ_OUT)/$(1) $(FUZZ_CORPUS)/$(1) $(FUZZ_SEEDS) -dict=$(FUZZ_DICT) -max_total_time=$(FUZZ_TIME) -print_final_stats=1
endef

.PHONY: fuzz-crc8 fuzz-crc16 fuzz-decode-pulses fuzz-present fuzz-pair-bits \
        fuzz-encode-byte fuzz-bit-from-pulse \
        fuzz-stats fuzz-ds18b20-decode fuzz-search fuzz-resolution \
        fuzz-measure fuzz-txn fuzz-lowpower fuzz-ds2431-txn fuzz-all

$(FUZZ_OUT):
	mkdir -p $@

# Tier 1-2: standalone onewire.c
fuzz-crc8: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_crc8.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_crc8
	$(call run_fuzz,fuzz_crc8)

# The expected value comes from a bit-wise reference inside the harness, never
# from onewire_crc16() itself, so a wrong table entry cannot cancel out.
fuzz-crc16: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_crc16.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_crc16
	$(call run_fuzz,fuzz_crc16)

fuzz-decode-pulses: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_decode_pulses.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_decode_pulses
	$(call run_fuzz,fuzz_decode_pulses)

fuzz-present: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_present.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_present
	$(call run_fuzz,fuzz_present)

fuzz-pair-bits: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_pair_bits.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_pair_bits
	$(call run_fuzz,fuzz_pair_bits)

fuzz-encode-byte: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_encode_byte.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_encode_byte
	$(call run_fuzz,fuzz_encode_byte)

fuzz-bit-from-pulse: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_bit_from_pulse.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_bit_from_pulse
	$(call run_fuzz,fuzz_bit_from_pulse)

# Tier 3: ow_stats (single-TU, #include)
fuzz-stats: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -Isrc -DOW_STATS_ENABLE=1 \
	    tests/fuzz/fuzz_stats.c $(FUZZ_HW_MOCK) tests/mock/uart_stub.c \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_stats
	$(call run_fuzz,fuzz_stats)

# Tier 4: ds18b20 decode (single-TU via test_access)
fuzz-ds18b20-decode: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -Isrc -DDS18B20_TEST_HARNESS -DOW_STATS_ENABLE=1 \
	    tests/fuzz/fuzz_ds18b20_decode.c src/ow_stats.c \
	    $(FUZZ_HW_MOCK) tests/mock/uart_stub.c \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_ds18b20_decode
	$(call run_fuzz,fuzz_ds18b20_decode)

# Tier 5: Search ROM / Alarm Search state machine (single-TU via test_access).
# The fuzz input drives the capture source; every property is checked with
# abort() so libFuzzer reports the failing input.
fuzz-search: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -Isrc -DDS18B20_TEST_HARNESS -DOW_STATS_ENABLE=1 \
	    tests/fuzz/fuzz_search.c src/ow_stats.c \
	    $(FUZZ_HW_MOCK) tests/mock/uart_stub.c \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_search
	$(call run_fuzz,fuzz_search)

# Tier 6: resolution change state machine (single-TU via test_access); fuzz
# input drives the presence reset and the address mode (Skip vs Match ROM).
fuzz-resolution: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -Isrc -DDS18B20_TEST_HARNESS -DOW_STATS_ENABLE=1 \
	    tests/fuzz/fuzz_resolution.c src/ow_stats.c \
	    $(FUZZ_HW_MOCK) tests/mock/uart_stub.c \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_resolution
	$(call run_fuzz,fuzz_resolution)

# Tier 7: measurement state machine (single + scan + Match ROM + parasite).
# The fuzz input drives the presence resets and every scratchpad read; the
# reference-model oracle checks complete values, indices and resolution.
fuzz-measure: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -Isrc -DDS18B20_TEST_HARNESS -DOW_STATS_ENABLE=1 \
	    tests/fuzz/fuzz_measure.c src/ow_stats.c \
	    $(FUZZ_HW_MOCK) tests/mock/uart_stub.c tests/mock/ds18b20_test_spy.c \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_measure
	$(call run_fuzz,fuzz_measure)

# Tier 8: command-transaction engine (single-TU via test_access); fuzz input
# selects the command and addressing mode, drives the presence reset and the
# read-backs. The reference-model oracle checks ok/resolution/parasite and the
# copied out-buffer; every property is checked with abort().
fuzz-txn: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -Isrc -DDS18B20_TEST_HARNESS -DOW_STATS_ENABLE=1 \
	    tests/fuzz/fuzz_txn.c src/ow_stats.c \
	    $(FUZZ_HW_MOCK) tests/mock/uart_stub.c \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_txn
	$(call run_fuzz,fuzz_txn)

# Tier 9: opt-in low-power path (compiled -DOW_LOW_POWER=1). Fuzzes
# ow_port_long_wait_pending() against its schedule formula, and - with
# -DMOCK_WFE_HOOK routing the host __WFE() through hw_model - drives the
# ow_port_sleep_until_done() loop by delivering the update event after a
# fuzz-chosen number of wake-ups.
# -Isrc: the harness asserts against the engine's own long-stage threshold
# (OW_PORT_LONG_STAGE_US), which lives in the private src/ow_port.h. It used
# to arrive through onewire.h, back when the engine was still public.
fuzz-lowpower: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) -Isrc -DOW_LOW_POWER=1 -DMOCK_WFE_HOOK \
	    tests/fuzz/fuzz_lowpower.c src/onewire.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_lowpower
	$(call run_fuzz,fuzz_lowpower)

# Tier 10: DS2431 EEPROM command-transaction engine (single-TU via
# ds2431_test_access). Fuzz input selects the command (Read Memory / Write /
# Read Scratchpad / Copy), addressing mode and parasite flag, drives the
# presence reset and the read-backs. The reference-model oracle checks
# ok/parasite and the copied out-buffer (including the scratchpad TA/ES echo
# check); every property is checked with abort(). It compiles the driver + the
# shared layer through the accessor TU, so no separate src/onewire.c.
fuzz-ds2431-txn: | $(FUZZ_OUT)
	$(FUZZ_CC) $(FUZZ_CFLAGS) tests/fuzz/fuzz_ds2431_txn.c $(FUZZ_HW_MOCK) \
	    $(FUZZ_LDFLAGS) -o $(FUZZ_OUT)/fuzz_ds2431_txn
	$(call run_fuzz,fuzz_ds2431_txn)

fuzz-all: fuzz-crc8 fuzz-crc16 fuzz-decode-pulses fuzz-present fuzz-pair-bits \
          fuzz-encode-byte fuzz-bit-from-pulse \
          fuzz-stats fuzz-ds18b20-decode fuzz-search fuzz-resolution \
          fuzz-measure fuzz-txn fuzz-lowpower fuzz-ds2431-txn

# Help target
help:
	@echo "Available targets:"
	@echo "  all             - Build project (downloads dependencies if needed) [DEFAULT]"
	@echo "  download-deps   - Download all missing build dependencies"
	@echo "  deps-all        - Download dependencies for every family (cppcheck, full matrix)"
	@echo "  download-licenses - Download third-party license files to CMSIS/"
	@echo "  clean-deps      - Remove downloaded dependencies (CMSIS/, CMake _deps/)"
	@echo "  clean           - Remove build artifacts and CMake install prefixes"
	@echo "  lib             - Build only libstm32_async_1wire_<stamp>.a (driver sources, no examples)"
	@echo "  test            - Build and run host tests (tests/, PC toolchain)"
	@echo "  test-f0         - ... against the STM32F0 backend (also -f1/-f3/-f4/-f7/-g0/-g4/-l4/-c5/-h5/-u5/-h7)"
	@echo "  test-all-families - ... against every host backend in OW_HOST_TEST_TARGETS, one run"
	@echo "  test-lowpower   - ... with -DOW_LOW_POWER=1 (also -f0/-f1/-f3/-f4/-f7/-g0/-g4/-l4/-c5/-h5/-u5/-h7)"
	@echo "  test-ndebug     - ... with NDEBUG (also -f0/-f1/-f3/-f4/-f7/-g0/-g4/-l4/-c5/-h5/-u5/-h7)"
	@echo "  test-active     - ... with the active-drive write path (also -f0/-f1/-f3/-f4/-f7/-g0/-g4/-l4/-c5/-h5/-u5/-h7)"
	@echo "  test-dma-prio   - contract suite with -DOW_DMA_PRIO=3 (f0/f4/h5/u5/h7, one per encoding)"
	@echo "  test-bus-drive  - check every STM32F1 OW_BUS_DRIVE MODE10 mapping"
	@echo "  test-ds2431     - run the DS2431 EEPROM driver suite alone"
	@echo "  test-ds2413     - run the DS2413 switch driver suite alone"
	@echo "  test-chips      - Check the chips/<part>.mk part matrix (no toolchain needed)"
	@echo "  test-mcu-dispatch - Check the Makefile and CMake MCU tables agree (no toolchain needed)"
	@echo "  test-family-sync - Check every family table/list covers OW_KNOWN_TARGETS (no toolchain needed)"
	@echo "  test-header-hygiene - Check the public headers do not leak the port register vocabulary (host gcc)"
	@echo "  test-removed-macros - Check the removed 3.0.0 names are hard #errors naming their replacement (host gcc)"
	@echo "  test-public-api - Check inc/ against the committed public-API snapshot and its canary"
	@echo "  update-public-api - Rewrite tests/api/public-api.txt after a deliberate API change"
	@echo "  test-viewer     - Run the 1-Wire visualizer selftest in headless Chromium (needs Playwright)"
	@echo "  test-mutations  - Break the DMA port on purpose and check the host suite notices (slow; on demand)"
	@echo "  test-clocks     - Check the per-family and per-part clock defaults (also -f0/-f1/-f3/-f4/-f7/-g0/-g4/-l4/-c5/-h5/-u5/-h7)"
	@echo "  test-manifest   - Check the PlatformIO manifests list every source/header"
	@echo "  test-version    - Check the version is declared consistently everywhere"
	@echo "  check           - Pre-push gate: formatting, ShellCheck, cppcheck, version, HIL parsers (no toolchain)"
	@echo "  format-check    - Check formatting with the file list the format job uses"
	@echo "  check-shell     - Check the repository shell scripts with ShellCheck (warning level)"
	@echo "  format          - Rewrite the same files in place"
	@echo "  cppcheck        - Static analysis, one pass per compiled configuration"
	@echo "  test-mocks      - Check the tests/mock register-mock headers (downloads deps)"
	@echo "  test-ram        - Gate the firmware .bss budgets against exact ceilings (Arm toolchain)"
	@echo "  test-hil        - HIL on a real DS18B20/DS2431 bench (F103/H503 auto-detected; ST-Link + UART); skips without hardware"
	@echo "  test-hil-parsing - Check the bench harness, analyzer, wire decoder and HIL_EXT forwarding (no hardware needed)"
	@echo "  test-search-trace - Check the Search ROM wire decoder on synthetic full and truncated traces (no hardware needed)"
	@echo "  test-stress-report - Check the published stress report and its one-frame captures (no hardware needed)"
	@echo "  test-example-captures - Check the committed example captures and their viewer links (no hardware needed)"
	@echo "  test-elf-variant - Check each build links its own objects (Arm toolchain)"
	@echo "  debug           - Build with debug symbols"
	@echo "  fuzz-all        - Fuzz all targets (requires clang or gcc with sanitizers)"
	@echo "  fuzz-crc8       - Fuzz onewire_crc8 (60s)"
	@echo "  fuzz-crc16      - Fuzz onewire_crc16 against a bit-wise reference"
	@echo "  fuzz-measure    - Fuzz the DS18B20 measurement state machine"
	@echo "  fuzz-txn        - Fuzz the DS18B20 command-transaction engine"
	@echo "  fuzz-lowpower   - Fuzz the low-power predicate + WFE sleep (OW_LOW_POWER=1)"
	@echo "  fuzz-ds2431-txn - Fuzz the DS2431 EEPROM command-transaction engine"
	@echo "  program         - Program device using ST-LINK"
	@echo "  jprogram        - Program device using J-LINK"
	@echo "  gccversion      - Show compiler version"
	@echo "  help            - Show this help"
	@echo "Variables:"
	@echo "  APP=0_dma_pressure|1_basic|2_device_search|3_round_robin|4_scan_mode|5_commands|6_statistics|7_low_power|8_ds2431|9_multi - example application to build"
	@echo "  OW_MCU=<mcu>                     - primary selector: one ST device macro selects"
	@echo "                                    family and chip together (STM32F030x6, STM32F103xB,"
	@echo "                                    STM32F303xC, STM32F407xx, STM32F401xC,"
	@echo "                                    STM32F446xx, STM32F767xx, STM32G031xx,"
	@echo "                                    STM32G474xx, STM32L476xx, STM32C552xx,"
	@echo "                                    STM32H503xx, STM32U585xx, STM32H743xx)"
	@echo "  OW_TARGET=f0|f1|f3|f4|f7|g0|g4|l4|c5|h5|u5|h7 - MCU family (firmware build)"
	@echo "  OW_CHIP=<part>                   - part within the family: the name of a"
	@echo "                                    chips/<part>.mk (f030x6, f103xb, f303xc, f407xx,"
	@echo "                                    f401xc, f446xx, f767zi, g031xx, g474cb, l476rg,"
	@echo "                                    c552ce, h503cb, u585ci, h743vi); default per family"
	@echo "  SYSCLK_MHZ=N                     - system clock in MHz, overriding the part"
	@echo "                                    default (f0 48, f1 72, f3 72, f4 168/84/180,"
	@echo "                                    f7 216, g0 64, g4 170, l4 80, c5 144, h5 64,"
	@echo "                                    u5 160, h7 240; 8/16 raw RC)"
	@echo "  TIM1_MHZ=N                       - timer kernel clock in MHz (defaults to SYSCLK_MHZ); H7 supports 480/240 core/TIM1 on Rev V"
	@echo "  HSE_MHZ=N                        - crystal (HSE) in MHz, F3/F4/F7/G4/C5/H5/U5/H7 only"

# *** EOF ***
