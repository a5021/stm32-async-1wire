# STM32F7 backend (STM32F767ZI) — hardware notes

Bring-up notes for the F7 section in `src/ow_mcu.h`. The operating invariants
live in the code comments and in the "Required Timer Capabilities" section of
`README.md`; this file keeps the board-specific facts and bench results.

## Bench (NUCLEO-F767ZI, MB1137)

`st-info --probe`: `chip_id 0x451` (STM32F76x/F77x), 2048 KB flash, 512 KB
SRAM, VDD 3.255 V, ST-LINK V2-1. Console is **USART3 PD8 (AF7)**, the on-board
ST-LINK virtual COM port (COM11 on the bench). No external USB-UART is needed.

Validated on 2026-12-13:

- **216 MHz from HSE 8 MHz** (ST-LINK MCO on PH0, `HSEBYP`), VOS scale 1,
  over-drive, 7 WS: 7 x DS18B20 in parasite power, all ROMs found, temperatures
  correct (26.x C).
- **216 MHz from HSI16+PLL** (`-DOW_F7_PLL_HSI`, M=16): same 7 sensors, same
  readings.
- **16 MHz raw HSI** (`SYSCLK_MHZ=16`): same 7 sensors.
- **9_multi**: 7 x DS18B20 + DS2431 `2D F8 47 60 26 00 00 69` + DS2413
  `3A 9F 47 03 00 00 00 3A`; peak/low records read, PIOA/PIOB exercised.
- **8_ds2431**: Write Scratchpad -> Read Scratchpad -> Copy -> Read Memory,
  read-back matches.
- **6_statistics**: 10 sweeps / 70 conversions, `0e 0o` (0 errors, 0
  overruns).

Without `-DOW_PARASITE_POWER=1` the first DS18B20 reading was 127.9 C (the
no-conversion value); with it, 26.7 C. The flag is required on a parasite bus.

## Electrical / pin cautions

- **PA10 is also USB_OTG_FS_ID.** The port muxes it to AF1 (TIM1_CH3), but the
  board net stays connected. A micro-A cable would ground ID while the parasite
  strong pull-up drives the same pin HIGH. Keep the USB FS connector unused.
- **PA9 is USB_OTG_FS_VBUS** (divider). That is why the console is USART3 PD8,
  not USART1 PA9.
- **DTCM is not DMA-reachable.** The linker places everything in SRAM1+SRAM2
  (`0x20020000`, 384 KB). Do not move pulse/capture buffers into the 128 KB
  DTCM at `0x20000000`.
- The strong pull-up is the PA10 pin in AF push-pull, as on every other
  backend. Check the droop with the full parasite fleet before adding devices.

## Clock notes

- 216 MHz needs VOS scale 1 **and** over-drive. `ODRDY`/`ODSWRDY` are the
  flags that gate the switch; `VOSRDY` reports the **active** scale and stays
  clear while the PLL is off. The boot sequence writes VOS scale 1, starts the
  PLL, then checks `VOSRDY` and only then enables over-drive.
- The default HSE is the ST-LINK MCO (8 MHz) in bypass mode. A board with a
  real 8 MHz crystal builds with `-DOW_F7_HSE_BYPASS=0`; the PLL input is still
  HSE/M = 1 MHz, N=432, P=2.
- HSI16 tolerance is the usual RC tolerance; it is a bring-up/no-ST-LINK
  option, not the metrology default.
