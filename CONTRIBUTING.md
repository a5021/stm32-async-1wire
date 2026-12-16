# Contributing to stm32-async-1wire

First off, thank you for taking the time to contribute! This is a
small, focused bare-metal 1-Wire library for STM32 — a generic
non-blocking bus layer with the DS18B20 driver as its first client —
and every issue and pull request makes it better.

## Code of Conduct

This project and everyone participating in it is governed by the
[Code of Conduct](CODE_OF_CONDUCT.md). By participating you agree to
uphold this code.

## How can I contribute?

### Reporting bugs

Before creating a bug report, please check the [Troubleshooting](docs/troubleshooting.md)
guide — most hardware issues are wiring-related.

When creating an issue, use the **Bug Report** template and include:

- Your hardware setup (board, sensor, wiring, pull-up resistor)
- Clock configuration (HSE+PLL 72 MHz or `SYSCLK_MHZ=8`)
- Build output and any UART diagnostics you see
- What you expected to happen vs. what actually happened

### Requesting features

Use the **Feature Request** template. Explain the use case and, if
possible, how it fits the driver's design goals (non-blocking,
interrupt-free, minimal CPU usage).

### Submitting code

1. Fork the repository and create a feature branch:
   `git checkout -b feature/AmazingFeature`
2. Make your changes. Follow the existing code style:
   - 4-space indentation, K&R braces, left-aligned pointer stars
     (see `.clang-format`)
   - Use the `clang-format` version that CI pins, listed in the `format` job of
     [`.github/workflows/ci.yml`](.github/workflows/ci.yml) — that job is the
     definition of the expected version, so it is where the number is read from
     rather than copied here. A different release can disagree about the same
     source, which shows up as a violation CI reports on a file you never
     touched, or as a file you formatted correctly being rejected.
   - Keep the driver non-blocking and interrupt-free
   - Register-level access only — no HAL/LL
3. Make sure `make` builds cleanly (it builds with `-Wall -Werror`),
   and `make SYSCLK_MHZ=8` for the 8 MHz RC variant.
4. Run the code quality checks used in CI. `make check` is the local pre-push
   gate: formatting (`make format-check`, or `make format` to rewrite in
   place), shell linting (`make check-shell`), static analysis
   (`make cppcheck`), the version declarations, the public-API snapshot, the
   HIL parsers, the Search ROM trace decoder, the example captures and the
   published stress report. The same checks run as separate CI jobs; the file
   list, the cppcheck passes and the suppression list live in the Makefile, so
   a local run and the workflow cannot drift apart.
   - `make cppcheck` needs the CMSIS headers of every family; on a fresh clone
     run `make deps-all` once.
   - `make check-shell` needs ShellCheck (`apt install shellcheck`).
   - Use the `clang-format` release the `format` job pins (step 2 above);
     `make format-check` prints the one it invoked.
5. Update the relevant guide under `docs/` (or the README for the overview) and
   the [CHANGELOG](CHANGELOG.md) if your change
   affects behavior or usage.
6. Commit your changes with a concise, descriptive message.
7. Push to the branch and open a Pull Request using the PR template.

## Style guide

- Follow the existing naming conventions in `inc/` and `src/`.
- Keep functions short and focused on a single responsibility.
- Prefer explicit register access via the register macros in `src/ow_port.h`.
- Do not introduce `delay_us()` calls or interrupt handlers.

## Build checklist

```bash
make                # release build (must succeed with -Werror)
make SYSCLK_MHZ=8   # 8MHz variant
make debug          # optional, for debugging
make test           # host suite (F1); test-all-families = f0/f1/f3/f4/f7/g0/g4/l4/c5/h5/u5/h7
make test-ds2431    # the DS2431 EEPROM driver suite
make test-ds2413    # the DS2413 switch driver suite
make test-lowpower  # same suite with the -DOW_LOW_POWER=1 WFE path
make test-ndebug    # same suite with asserts compiled out
make test-clocks    # per-family clock-default compile checks
make test-chips     # chips/<part>.mk part matrix (needs no toolchain)
make check-shell    # ShellCheck over tests/*.sh and tests/ci/*.sh
```

Thanks again for helping improve this driver!
