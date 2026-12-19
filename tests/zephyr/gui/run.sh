#!/bin/sh
# MIT License - see LICENSE
#
# Runs the Nt GUI test built for mps3/corstone300/an547 in QEMU, and passes when it prints "Nt GUI on Zephyr: PASS".
#   tests/zephyr/gui/run.sh <build directory> [seconds] [verdict]
# Another test built with the same overlay runs the same way, and names the start of its verdict line; the Nt Quick
# Ultralite test (tests/qul/zephyr) prints "Nt Quick Ultralite on Zephyr: PASS".
# The image is linked into the board's DDR (boards/mps3_corstone300_an547.overlay), because Nt with widgets does not
# fit in its 4 MB of code memory. The CPU still starts from the vector table at 0x10000000, so the first two words of
# the image (its stack pointer and reset handler) are put there.
set -eu
build=${1:?usage: run.sh <build directory> [seconds] [verdict]}
seconds=${2:-120}
verdict=${3:-Nt GUI on Zephyr}
bin="$build/zephyr/zephyr.bin"
elf="$build/zephyr/zephyr.elf"
vec="$build/zephyr/nt_vectors.bin"
log="$build/zephyr/nt_gui_test.log"
head -c 8 "$bin" > "$vec"
rm -f "$log"
qemu-system-arm -machine mps3-an547 -nographic -monitor none -serial stdio \
    -device loader,file="$vec",addr=0x10000000 -kernel "$elf" > "$log" 2>&1 &
qemu=$!
# The test does not power the board off, so stop the emulator once it has printed its verdict.
waited=0
while kill -0 "$qemu" 2>/dev/null && ! grep -q "$verdict: " "$log" 2>/dev/null; do
    if [ "$waited" -ge "$seconds" ]; then
        echo "$verdict: no verdict after $seconds seconds" >> "$log"
        break
    fi
    sleep 1
    waited=$((waited + 1))
done
kill "$qemu" 2>/dev/null || true
wait "$qemu" 2>/dev/null || true
cat "$log"
grep -q "$verdict: PASS" "$log"
