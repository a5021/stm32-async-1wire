#!/usr/bin/env python3
"""Parsing tests for the HIL harness: a mangled UART line must not fail a run.

Run: python tests/hil/test_parsing.py   (make test-hil-parsing)

Why this exists: the capture can mangle a line in more than one way, and both
were seen on the F103 parasite bench. The tail of the low-power mode line was
lost and the next line followed it; in another capture, noise on the wire
replaced "nabled - WFE " with eight bytes of rubbish. The checks compared
lines for equality, so either one failed the whole run. Worse, a mangled
*measurement* line was reported as a sensor error, because "not a
temperature" was read as "an error" - a line the capture mangled was counted
as a device that failed.

The cases below replay the artefacts that were actually captured
(bench_logs/hil/lowpower_*.log), not synthetic ones.
"""

import os
import sys
import types

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import common  # noqa: E402
import ds2431  # noqa: E402
import lowpower  # noqa: E402

# The captured artefact: the mode line lost its tail and the next line was
# glued onto it. The lone replacement character is the byte the capture could
# not vouch for.
TORN_MODE_LINE = (
    "OW_LOW_POWER enabled - WFE sleep on stages > 1"
    "�"
    "  ROM: 28 20 78 92 07 00 00 67"
)

# The other captured artefact: noise on the wire replaced the middle of the
# mode line - "nabled - WFE " - with rubbish. The marker at the start of the
# line survived, which is what the check is about.
CORRUPTED_MODE_LINE = (
    "OW_LOW_POWER e\x05j\x02�\x19\x15�sleep on stages > 1ms"
)

# What the firmware prints when the low-power path is off.
DISABLED_MODE_LINE = "OW_LOW_POWER disabled - busy-poll only"

# A measurement line cut off in the middle of the value.
TORN_MEASUREMENT = "28 20 78 92 07 00 00 67: 26."

# A measurement line whose value is a real error phrase.
REAL_ERROR = "28 20 78 92 07 00 00 67: CRC check failed."

# A measurement line whose value is a real temperature.
REAL_MEASUREMENT = "28 20 78 92 07 00 00 67: 26.2 C"

failures = []


def check(what, condition):
    if condition:
        print("  ok   %s" % what)
    else:
        print("  FAIL %s" % what)
        failures.append(what)


def test_line_has():
    print("line_has")
    check(
        "a corrupted mode line still carries its marker",
        common.line_has(CORRUPTED_MODE_LINE, lowpower.MODE),
    )
    check(
        "a torn mode line still carries its marker",
        common.line_has(TORN_MODE_LINE, lowpower.MODE),
    )
    check(
        "an intact line carries its marker",
        common.line_has(lowpower.MODE, lowpower.MODE),
    )
    check(
        "a corrupted mode line is not read as the disabled variant",
        not common.line_has(CORRUPTED_MODE_LINE, lowpower.MODE_DISABLED),
    )
    check(
        "the disabled variant is recognised",
        common.line_has(DISABLED_MODE_LINE, lowpower.MODE_DISABLED),
    )
    check(
        "the disabled variant carries the common marker too",
        common.line_has(DISABLED_MODE_LINE, lowpower.MODE),
    )
    check(
        "a line that lost its marker does not match",
        not common.line_has("sleep on stages > 1ms", lowpower.MODE),
    )
    check(
        "an unrelated line does not match",
        not common.line_has("Found 7 device(s). Measuring each in turn.",
                            lowpower.MODE),
    )


def test_parse_measurement():
    print("parse_measurement")
    m = common.parse_measurement(TORN_MEASUREMENT)
    check("a torn measurement is not a device error", m is None)

    m = common.parse_measurement(REAL_ERROR)
    check("a real error is still an error", m is not None and m[2] is not None)

    m = common.parse_measurement(REAL_MEASUREMENT)
    check(
        "a real reading is still a reading",
        m is not None and m[1] == 26.2 and m[2] is None,
    )

    m = common.parse_measurement(
        "28 20 78 92 07 00 00 67: no sensor detected."
    )
    check("the long error wording is an error", m is not None and m[2] is not None)

    m = common.parse_measurement("28 20 78 92 07 00 00 67: CRC fail")
    check("the short error wording is an error", m is not None and m[2] is not None)


def test_census():
    print("census line")
    m = common.FOUND_RE.match("Found 7 device(s). Measuring each in turn.")
    check("an intact census line gives the count", m is not None and m.group(1) == "7")
    m = common.FOUND_RE.match("Found 7 dev")
    check("a torn census line still gives the count", m is not None and m.group(1) == "7")
    m = common.FOUND_RE.match("Found device(s)")
    check("a census line with no count gives none", m is None)


class _StubSerial:
    """The slice of pyserial the LineReader uses, fed one canned capture."""

    def __init__(self, data):
        self._data = data
        self.timeout = 0.0

    def read(self, _size):
        data, self._data = self._data, b""
        return data


class _Ctx:
    def __init__(self, seed):
        self.seed = seed
        self.window = 0.05
        self.lines = []


def _capture(mode_line):
    return (
        "DS18B20 7_low_power (low power) starting...\r\n"
        "Searching 1-Wire bus...\r\n" + mode_line + "\r\n"
        "28 20 78 92 07 00 00 67: 26.2 C\r\n"
    ).encode("ascii", "replace")


def test_lowpower_check():
    print("lowpower check, end to end")
    for name, mode_line in (
        ("a corrupted mode line", CORRUPTED_MODE_LINE),
        ("a torn mode line", TORN_MODE_LINE),
        ("an intact mode line", lowpower.MODE + " - WFE sleep on stages > 1ms"),
    ):
        ctx = _Ctx(b"")
        ok, detail = lowpower.run(_StubSerial(_capture(mode_line)), ctx)
        check("the check passes with %s (%s)" % (name, detail), ok)

    # A firmware built without the low-power define must still be rejected:
    # the marker is shared by both variants, so the wording is what tells
    # them apart.
    ctx = _Ctx(b"")
    ok, detail = lowpower.run(_StubSerial(_capture(DISABLED_MODE_LINE)), ctx)
    check("the check rejects the disabled variant (%s)" % detail, not ok)


def test_f7_bench_profile():
    print("the F767ZI bench profile")
    saved_mcu, saved_ext = common.MCU, common.BUILD_EXT
    saved_marker = common.MARKER
    saved_env = os.environ.pop("HIL_EXT", None)
    saved_marker_env = os.environ.pop("HIL_MARKER", None)
    try:
        common.select_bench("STM32F767xx")
        check("the part macro reaches the build", common.MCU == "STM32F767xx")
        check("the profile builds the parasite guard band",
              "OW_PARASITE_POWER=1" in common.BUILD_EXT)
        check("the profile uses the F767ZI part file",
              common.chip_for("STM32F767xx") == "f767zi")
        check("the profile's default clock is 216MHz",
              common.sysclk_for("f767zi") == 216)
        check("no LA marker by default (PA11 is USB FS DM)", not common.MARKER)
    finally:
        common.MCU, common.BUILD_EXT = saved_mcu, saved_ext
        common.MARKER = saved_marker
        if saved_env is not None:
            os.environ["HIL_EXT"] = saved_env
        if saved_marker_env is not None:
            os.environ["HIL_MARKER"] = saved_marker_env


def test_log_identity():
    print("the run's identity header")
    version = common.library_version()
    check("the version comes from inc/ow_version.h",
          version not in (None, "", "?"))
    check("the part comes from the Makefile, not a second table",
          common.chip_for("STM32F103xB") == "f103xb")
    check("the clock comes from chips/<part>.mk",
          common.sysclk_for("f103xb") == 72)

    header = common.log_header("ds2431", "8_ds2431", mcu="STM32F103xB")
    fields = dict(
        word.split("=", 1)
        for line in header
        if line.startswith("# hil: ")
        for word in line[6:].split()
    )
    check("the bench and the clock are named",
          fields.get("mcu") == "STM32F103xB"
          and fields.get("sysclk") == "72MHz")
    # A source archive has no .git: there is no commit to name, and the header
    # says so instead of pretending. A real checkout must name its commit.
    has_git = bool(common._git("rev-parse", "--short", "HEAD"))
    if has_git:
        check("the tree identifies itself",
              fields.get("fw") == version
              and fields.get("commit") not in (None, "", "?"))
    else:
        check("a source archive without .git names the commit as unknown",
              fields.get("fw") == version and fields.get("commit") == "?")
    check("an image hash is only written when there is an image",
          "sha256" not in fields)
    check("a run with no build flags says so",
          fields.get("ext") == "none")
    check("the UART buffer the harness asked for is named",
          fields.get("uart_tx") ==
          (str(common.UART_TX_SIZE) if common.UART_TX_SIZE else "shipped"))

    # A split clock is part of the identity only when SYSCLK != TIM1; equal
    # clocks omit the field so the common case stays a single word.
    saved_sysclk = os.environ.get("HIL_SYSCLK_MHZ")
    saved_tim1 = os.environ.get("HIL_TIM1_MHZ")
    os.environ["HIL_SYSCLK_MHZ"] = "240"
    os.environ["HIL_TIM1_MHZ"] = "240"
    header2 = common.log_header("ds2431", "8_ds2431", mcu="STM32F103xB")
    fields2 = dict(
        word.split("=", 1)
        for line in header2
        if line.startswith("# hil: ")
        for word in line[6:].split()
    )
    check("equal clocks omit tim1", "tim1" not in fields2)
    os.environ["HIL_SYSCLK_MHZ"] = "480"
    os.environ["HIL_TIM1_MHZ"] = "240"
    header3 = common.log_header("ds2431", "8_ds2431", mcu="STM32F103xB")
    fields3 = dict(
        word.split("=", 1)
        for line in header3
        if line.startswith("# hil: ")
        for word in line[6:].split()
    )
    check("split clocks carry tim1", fields3.get("tim1") == "240MHz")
    if saved_sysclk is None:
        os.environ.pop("HIL_SYSCLK_MHZ", None)
    else:
        os.environ["HIL_SYSCLK_MHZ"] = saved_sysclk
    if saved_tim1 is None:
        os.environ.pop("HIL_TIM1_MHZ", None)
    else:
        os.environ["HIL_TIM1_MHZ"] = saved_tim1

    saved_mcu, saved_ext = common.MCU, common.BUILD_EXT
    saved_env = os.environ.pop("HIL_EXT", None)
    try:
        common.select_bench("STM32F103xB")
        bench = common.log_header("low", "7_low_power", mcu="STM32F103xB")
    finally:
        common.MCU, common.BUILD_EXT = saved_mcu, saved_ext
        if saved_env is not None:
            os.environ["HIL_EXT"] = saved_env
    bench_fields = dict(
        word.split("=", 1)
        for line in bench
        if line.startswith("# hil: ")
        for word in line[6:].split()
    )
    check("the bench's pull-up and the example's define are both named",
          bench_fields.get("ext")
          == "-DOW_PARASITE_POWER=1,-DOW_LOW_POWER=1")


class _FakeUart:
    """Just enough of the serial port for LineReader: bytes, then silence."""

    def __init__(self, text):
        self.data = text.encode("ascii")
        self.timeout = 0.0

    def read(self, size):
        chunk, self.data = self.data[:size], self.data[size:]
        return chunk


def _ds2431_transcript(devices, verdict=ds2431.READ_BACK_OK):
    """The lines examples/8_ds2431 prints for one run, per device."""
    lines = ["Found %d device(s)." % len(devices)]
    for rom, baseline, readback in devices:
        lines += [
            "Selected ROM: " + rom,
            "  EEPROM: " + baseline,
            "  EEPROM: " + readback,
            "  " + verdict,
        ]
    lines.append("Demo done.")
    return "\r\n".join(lines) + "\r\n"


def test_ds2431_check_follows_the_example():
    print("the ds2431 HIL check reads the example's next value")
    rom_a = "2D F8 47 60 26 00 00 69"
    rom_b = "2D C9 AB 5D 26 00 00 9D"
    base_a = "10 20 30 40 50 60 70 80"
    next_a = "11 21 31 41 51 61 71 81"
    base_b = "FF 00 01 02 03 04 05 FE"
    next_b = "00 01 02 03 04 05 06 FF"
    ctx = types.SimpleNamespace(seed=b"", window=2.0, lines=[])

    good = _ds2431_transcript(
        [(rom_a, base_a, next_a), (rom_b, base_b, next_b)])
    ok, message = ds2431.run(_FakeUart(good), ctx)
    check("baseline+1 on every device passes (%s)" % message, ok)

    stale = _ds2431_transcript([(rom_a, base_a, base_a)])
    ok, message = ds2431.run(_FakeUart(stale), ctx)
    check("a copy that did not take fails the increment",
          not ok and "baseline+1" in message)

    lying = _ds2431_transcript(
        [(rom_a, base_a, next_a)], verdict=ds2431.READ_BACK_BAD)
    ok, message = ds2431.run(_FakeUart(lying), ctx)
    check("a DIFFERS verdict fails even with the right bytes",
          not ok and "DIFFERS" in message)

    silent = _ds2431_transcript([(rom_a, base_a, next_a)], verdict="")
    ok, message = ds2431.run(_FakeUart(silent), ctx)
    check("a device with no read-back verdict fails",
          not ok and "no read-back verdict" in message)


def main():
    test_line_has()
    test_parse_measurement()
    test_census()
    test_f7_bench_profile()
    test_log_identity()
    test_ds2431_check_follows_the_example()
    test_lowpower_check()
    if failures:
        print("test_parsing: FAILED (%d)" % len(failures))
        return 1
    print("test_parsing: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
