#!/bin/bash
# MIT License - see LICENSE
#
# Runs ntlupdate (the first argument) on every JavaScript and QML case of cases.txt and compares what it writes and prints with
# expected/, which Qt's lupdate wrote. With Qt's lupdate installed ($LUPDATE, by default /usr/lib/qt6/bin/lupdate),
# also runs it again and compares with that.
set -uo pipefail
dir=$(cd "$(dirname "$0")" && pwd)
LUPDATE=${LUPDATE:-/usr/lib/qt6/bin/lupdate}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"$dir/run_cases.sh" "$1" "$work/nt"
failed=0
diff -ru "$dir/expected" "$work/nt" || failed=1
if [ -x "$LUPDATE" ]; then
    "$dir/run_cases.sh" "$LUPDATE" "$work/qt"
    diff -ru "$work/qt" "$work/nt" || failed=1
else
    echo "no lupdate at $LUPDATE: compared with expected/ only"
fi
[ $failed = 0 ] && echo "ntlupdate agrees with lupdate on every case"
exit $failed
