#!/bin/sh
# MIT License - see LICENSE
#
# Runs the DTLS test built for mps2/an385 in QEMU, and passes when it prints "Nt DTLS on Zephyr: PASS".
#   tests/zephyr/dtls/run.sh <build directory> [seconds]
set -eu
build=${1:?usage: run.sh <build directory> [seconds]}
seconds=${2:-300}
verdict="Nt DTLS on Zephyr"
elf="$build/zephyr/zephyr.elf"
log="$build/zephyr/nt_dtls_test.log"
rm -f "$log"
qemu-system-arm -cpu cortex-m3 -machine mps2-an385 -nographic -monitor none -serial stdio -kernel "$elf" \
    > "$log" 2>&1 &
qemu=$!
# The test does not power the board off, so stop the emulator once it has printed its verdict, or once the board has
# halted on a fatal error.
waited=0
while kill -0 "$qemu" 2>/dev/null && ! grep -q -e "$verdict: " -e "ZEPHYR FATAL ERROR" "$log" 2>/dev/null; do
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
