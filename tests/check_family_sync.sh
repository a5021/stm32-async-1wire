#!/bin/sh
# tests/check_family_sync.sh - keep a new STM32 family wired into every table
#
# Adding a backend touches the Makefile, CMakeLists.txt, cmake/ow_flags.cmake,
# inc/ow_board.h, the host-test mocks/scripts and the docs tables. Each of
# those is updated by hand, and a missed copy broke a gate or a documented
# list more than once (the CMake OW_TARGET=f7 mapping fell through to f1, the
# header-hygiene FAMS list skipped F7, the PlatformIO manifest check compiled
# four of six sources). This script takes the family list from the Makefile
# (OW_KNOWN_TARGETS) and checks the other hand-maintained copies agree, so
# adding family 13 fails here instead of at configure time or in a stale
# doc table.
#
# Text parsing only (no toolchain, no cmake), so it runs anywhere check_chips.sh
# does.
#
# Usage: sh tests/check_family_sync.sh    (make test-family-sync is the entry)

set -u

cd "$(dirname "$0")/.." || exit 1

MK=Makefile
fail=0

say_fail() {
    echo "  $*"
    fail=1
}

for f in "$MK" CMakeLists.txt cmake/ow_flags.cmake inc/ow_board.h \
    tests/mock/mock_target.h tests/check_header_hygiene.sh \
    tests/check_library_manifest.sh config/cmsis_pins.mk; do
    if [ ! -f "$f" ]; then
        echo "  missing $f" >&2
        exit 1
    fi
done

targets=$(sed -n 's/^OW_KNOWN_TARGETS[ \t]*=[ \t]*//p' "$MK" | tr -d '\r')
known_mcus=$(sed -n 's/^OW_KNOWN_MCUS[ \t]*=[ \t]*//p' "$MK" | tr -d '\r')
if [ -z "$targets" ]; then
    echo "  no OW_KNOWN_TARGETS in $MK" >&2
    exit 1
fi

upper() { echo "$1" | tr '[:lower:]' '[:upper:]'; }
lower() { echo "$1" | tr '[:upper:]' '[:lower:]'; }
sorted_words() { echo "$*" | tr '[:space:]' '\n' | sed '/^$/d' | sort | tr '\n' ' ' | sed 's/ $//'; }

# Makefile OW_MCU_TARGET_* table: STM32 macro -> family
mcu_family=$(sed -n 's/^OW_MCU_TARGET_\([A-Za-z0-9_]*\)[ \t]*=[ \t]*\([A-Za-z0-9_]*\).*/\1 \2/p' "$MK" | tr -d '\r')
family_of_mcu() {
    printf '%s\n' "$mcu_family" | awk -v m="$1" '$1 == m { print $2; exit }'
}

# ---- Makefile --------------------------------------------------------------
host_targets=$(sed -n 's/^OW_HOST_TEST_TARGETS[ \t]*=[ \t]*//p' "$MK" | tr -d '\r')
if [ "$(sorted_words "$host_targets")" != "$(sorted_words "$targets")" ]; then
    say_fail "OW_HOST_TEST_TARGETS ($host_targets) != OW_KNOWN_TARGETS ($targets)"
fi

deps_mcus=$(awk '
    /^deps-all:/ { inb = 1; next }
    inb && /^[ \t]/ {
        if ($0 ~ /download-deps/) {
            s = $0
            if (match(s, /OW_MCU=[A-Za-z0-9_]+/)) print substr(s, RSTART + 7, RLENGTH - 7)
            else print "__DEFAULT__"
        }
        next
    }
    inb { inb = 0 }
' "$MK" | tr -d '\r')
deps_fams=
for m in $deps_mcus; do
    if [ "$m" = "__DEFAULT__" ]; then
        fam=f1
    else
        fam=$(family_of_mcu "$m")
    fi
    if [ -z "$fam" ]; then
        say_fail "deps-all names $m, which is not in OW_MCU_TARGET_*"
    else
        deps_fams="$deps_fams $fam"
    fi
done
for fam in $targets; do
    case " $deps_fams " in
        *" $fam "*) ;;
        *) say_fail "Makefile deps-all does not download an MCU for family $fam" ;;
    esac
done

cpp_mcus=$(awk '
    /^CPPCHECK_PASSES[ \t]*=/ { inb = 1 }
    inb {
        s = $0
        while (match(s, /-DSTM32[A-Za-z0-9_]+/)) {
            print substr(s, RSTART + 2, RLENGTH - 2)
            s = substr(s, RSTART + RLENGTH)
        }
        if ($0 !~ /\\[ \t]*$/) inb = 0
    }
' "$MK" | tr -d '\r')
cpp_fams=
for m in $cpp_mcus; do
    fam=$(family_of_mcu "$m")
    if [ -z "$fam" ]; then
        say_fail "CPPCHECK_PASSES names -D$m, which is not in OW_MCU_TARGET_*"
    else
        cpp_fams="$cpp_fams $fam"
    fi
done
for fam in $targets; do
    case " $cpp_fams " in
        *" $fam "*) ;;
        *) say_fail "Makefile CPPCHECK_PASSES has no pass for family $fam" ;;
    esac
done

missing_chain=$(awk -v targets="$targets" '
    BEGIN { n = split(targets, t, " "); for (i = 1; i <= n; i++) want[t[i]] = 1 }
    { sub(/\r$/, "") }
    /^ifeq \(\$\(OW_TARGET\),[a-z0-9]+\)/ || /^else ifeq \(\$\(OW_TARGET\),[a-z0-9]+\)/ {
        f = $0; sub(/.*OW_TARGET\),/, "", f); sub(/\).*/, "", f); cur = f; next
    }
    /^else$/ { cur = "f1"; next }
    /^MCU[ \t]*=/ { if (cur != "") has_mcu[cur] = 1; next }
    /^SRC[ \t]*=/ { if (cur != "") has_src[cur] = 1; next }
    END {
        for (f in want)
            if (!(f in has_mcu) || !(f in has_src)) print f
    }
' "$MK")
if [ -n "$missing_chain" ]; then
    say_fail "Makefile OW_TARGET chain has no MCU/SRC entry for: $(echo "$missing_chain" | tr '\n' ' ')"
fi

for fam in $targets; do
    FAM=$(upper "$fam")
    grep -q "^CMSIS_DOWNLOADS_${FAM}[ \t]*=" "$MK" || say_fail "Makefile has no CMSIS_DOWNLOADS_${FAM} block"
    grep -q "\$(CMSIS_DOWNLOADS_${FAM})" "$MK" || say_fail "Makefile CMSIS_DOWNLOADS does not include \$(CMSIS_DOWNLOADS_${FAM})"
    grep -q "^CMSIS_DEVICE_REF_${FAM}[ \t]*=" config/cmsis_pins.mk || say_fail "config/cmsis_pins.mk has no CMSIS_DEVICE_REF_${FAM}"
done

chip_fams=
for part in chips/*.mk; do
    [ -f "$part" ] || continue
    macro=$(sed -n 's/^CHIP_DEV_DEF[ \t]*=[ \t]*//p' "$part" | sed 's/[ \t]*#.*$//' | sed 's/[ \t]*$//' | tr -d '\r')
    macro=${macro#-D}
    fam=$(family_of_mcu "$macro")
    if [ -z "$fam" ]; then
        say_fail "$part: CHIP_DEV_DEF $macro is not in Makefile OW_MCU_TARGET_*"
    else
        chip_fams="$chip_fams $fam"
    fi
done
for fam in $targets; do
    case " $chip_fams " in
        *" $fam "*) ;;
        *) say_fail "no chips/<part>.mk belongs to family $fam" ;;
    esac
done

# ---- CMakeLists.txt --------------------------------------------------------
cmake_mcus=$(sed -n 's/^set(OW_KNOWN_MCUS[ \t]*//p' CMakeLists.txt | sed 's/)[ \t]*$//' | tr -d '\r')
if [ "$(sorted_words "$cmake_mcus")" != "$(sorted_words "$known_mcus")" ]; then
    say_fail "CMakeLists.txt OW_KNOWN_MCUS != Makefile OW_KNOWN_MCUS"
fi

cmake_mcu_strings=$(sed -n 's/^set_property(CACHE OW_MCU PROPERTY STRINGS[ \t]*//p' CMakeLists.txt | sed 's/)[ \t]*$//' | tr -d '\r')
if [ "$(sorted_words "$cmake_mcu_strings")" != "$(sorted_words "$known_mcus")" ]; then
    say_fail "CMakeLists.txt OW_MCU PROPERTY STRINGS != Makefile OW_KNOWN_MCUS"
fi

cmake_target_strings=$(sed -n 's/^set_property(CACHE OW_TARGET PROPERTY STRINGS[ \t]*//p' CMakeLists.txt | sed 's/)[ \t]*$//' | tr -d '\r')
if [ "$(sorted_words "$cmake_target_strings")" != "$(sorted_words "$targets")" ]; then
    say_fail "CMakeLists.txt OW_TARGET PROPERTY STRINGS != Makefile OW_KNOWN_TARGETS"
fi

# ---- cmake/ow_flags.cmake --------------------------------------------------
ow_flags=$(awk '
    { sub(/\r$/, "") }
    /OW_TARGET STREQUAL "[a-z0-9]+"/ {
        f = $0; sub(/.*OW_TARGET STREQUAL "/, "", f); sub(/".*/, "", f); revcur = f; next
    }
    /set\(OW_MCU "STM32/ {
        if (revcur != "") {
            v = $0; sub(/.*set\(OW_MCU "/, "", v); sub(/".*/, "", v)
            rev[revcur] = v
            revcur = ""
        }
        next
    }
    /^(if|elseif)\(OW_MCU STREQUAL/ { cond = $0; next }
    /^[ \t]+OW_MCU STREQUAL/ { cond = cond " " $0; next }
    /set\(OW_FAMILY[ \t]/ {
        v = $0; sub(/.*set\(OW_FAMILY[ \t]+/, "", v); sub(/\).*/, "", v)
        if (cond != "") {
            s = cond
            while (match(s, /STM32[A-Za-z0-9_]+/)) {
                fwd[substr(s, RSTART, RLENGTH)] = v
                s = substr(s, RSTART + RLENGTH)
            }
            cond = ""
        }
        next
    }
    END {
        for (f in rev) print "rev", f, rev[f]
        for (m in fwd) print "mac", m, fwd[m]
    }
' cmake/ow_flags.cmake)
for fam in $targets; do
    tok=$(printf '%s\n' "$ow_flags" | awk -v f="$fam" '$1 == "rev" && $2 == f { print $3; exit }')
    if [ -z "$tok" ]; then
        say_fail "cmake/ow_flags.cmake has no OW_TARGET '$fam' -> OW_MCU mapping"
        continue
    fi
    mapped=$(printf '%s\n' "$ow_flags" | awk -v m="$tok" '$1 == "mac" && $2 == m { print $3; exit }')
    if [ "$mapped" != "$fam" ]; then
        say_fail "cmake/ow_flags.cmake: OW_TARGET '$fam' maps to $tok, whose forward block is family '$mapped'"
    fi
done

# ---- headers, mocks, test scripts, docs tables -----------------------------
fams_line=$(sed -n 's/^FAMS="\(.*\)"$/\1/p' tests/check_header_hygiene.sh | tr -d '\r')
expected_fams=
for fam in $targets; do
    expected_fams="$expected_fams STM32$(upper "$fam")"
done
if [ "$(sorted_words "$fams_line")" != "$(sorted_words "$expected_fams")" ]; then
    say_fail "tests/check_header_hygiene.sh FAMS ($fams_line) != expected ($expected_fams)"
fi

manifest_targets=$(sed -n 's/^for target in \(.*\); do$/\1/p' tests/check_library_manifest.sh | tr -d '\r')
expected_upper=
for fam in $targets; do
    expected_upper="$expected_upper $(upper "$fam")"
done
if [ "$(sorted_words "$manifest_targets")" != "$(sorted_words "$expected_upper")" ]; then
    say_fail "tests/check_library_manifest.sh target list ($manifest_targets) != expected ($expected_upper)"
fi

for fam in $targets; do
    FAM=$(upper "$fam")
    LOW=$(lower "$fam")

    grep -Eq "^#define[[:space:]]+OW_FAMILY_${FAM}([[:space:]]|$)" inc/ow_board.h ||
        say_fail "inc/ow_board.h does not define OW_FAMILY_${FAM}"

    grep -q "stm32${LOW}xx.h" tests/mock/mock_target.h ||
        say_fail "tests/mock/mock_target.h has no stm32${LOW}xx.h include"
    if [ "$fam" != "f1" ]; then
        grep -q "defined(STM32${FAM})" tests/mock/mock_target.h ||
            say_fail "tests/mock/mock_target.h has no defined(STM32${FAM}) branch"
    fi

    grep -q "^| STM32${FAM} |" README.md ||
        say_fail "README.md has no family table row for STM32${FAM}"
    grep -Eq "^[[:space:]]*\| STM32${FAM} \|" docs/architecture.md ||
        say_fail "docs/architecture.md Supported families table has no row for STM32${FAM}"
    grep -Eq "^\| STM32${FAM}" docs/getting-started.md ||
        say_fail "docs/getting-started.md clock table has no row for STM32${FAM}"
    grep -Eq "^### STM32${FAM}" docs/hardware.md ||
        say_fail "docs/hardware.md has no bench section for STM32${FAM}"
done

if [ "$fail" -ne 0 ]; then
    echo "test-family-sync: FAILED"
    exit 1
fi

count=$(echo "$targets" | wc -w | tr -d ' ')
echo "test-family-sync: OK ($count families cross-checked)"
