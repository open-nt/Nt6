#!/bin/bash
# MIT License - see LICENSE
#
# Runs ntlrelease (the first argument) and Qt's lrelease ($LRELEASE, by default /usr/lib/qt6/bin/lrelease) on every
# case of cases.txt and compares the .qm files and what both print. Exits with 77 (skipped) if lrelease is missing.
set -uo pipefail
NTLRELEASE=$1
LRELEASE=${LRELEASE:-/usr/lib/qt6/bin/lrelease}
[ -x "$LRELEASE" ] || { echo "no lrelease at $LRELEASE: skipped"; exit 77; }
dir=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failed=0
while read -r ts qm options; do
    [[ -z "$ts" || "$ts" == \#* ]] && continue
    cp "$dir/$ts" "$work/in.ts"
    # shellcheck disable=SC2086 # the options are words
    (cd "$work" && "$LRELEASE" $options in.ts -qm qt.qm >qt.out 2>/dev/null)
    # shellcheck disable=SC2086
    (cd "$work" && "$NTLRELEASE" $options in.ts -qm nt.qm >nt.out 2>/dev/null)
    sed -i 's/qt\.qm/OUT/' "$work/qt.out"
    sed -i 's/nt\.qm/OUT/' "$work/nt.out"
    if ! cmp -s "$work/qt.qm" "$work/nt.qm"; then
        echo "FAIL $qm: the .qm files differ"
        failed=1
    fi
    if ! diff -u "$work/qt.out" "$work/nt.out"; then
        echo "FAIL $qm: the output differs"
        failed=1
    fi
done <"$dir/cases.txt"
[ $failed = 0 ] && echo "ntlrelease and lrelease agree on every case"
exit $failed
