#!/bin/bash
# MIT License - see LICENSE
#
# Runs ntlconvert (the first argument) on every case of cases.txt and compares what it writes and prints with
# expected/, which Qt's lconvert wrote. With Qt's lconvert installed ($LCONVERT, by default
# /usr/lib/qt6/bin/lconvert), also runs it again and compares with that.
set -uo pipefail
dir=$(cd "$(dirname "$0")" && pwd)
LCONVERT=${LCONVERT:-/usr/lib/qt6/bin/lconvert}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"$dir/run_cases.sh" "$1" "$work/nt"
failed=0
diff -ru "$dir/expected" "$work/nt" || failed=1
if [ -x "$LCONVERT" ]; then
    "$dir/run_cases.sh" "$LCONVERT" "$work/qt"
    diff -ru "$work/qt" "$work/nt" || failed=1
else
    echo "no lconvert at $LCONVERT: compared with expected/ only"
fi
[ $failed = 0 ] && echo "ntlconvert agrees with lconvert on every case"
exit $failed
