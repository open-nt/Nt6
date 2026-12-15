#!/bin/bash
# MIT License - see LICENSE
#
# Writes the expected .qm files of tests/linguist/cases.txt with Qt's lrelease (by default /usr/lib/qt6/bin/lrelease),
# so that nt_linguist_tests can compare ntlrelease's output with Qt's without Qt installed.
set -euo pipefail
LRELEASE=${LRELEASE:-/usr/lib/qt6/bin/lrelease}
cd "$(dirname "$0")"
grep -v '^#' cases.txt | while read -r ts qm options; do
    # shellcheck disable=SC2086 # the options are words
    "$LRELEASE" -silent $options "$ts" -qm "$qm" >/dev/null 2>&1
done
