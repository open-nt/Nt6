#!/bin/bash
# MIT License - see LICENSE
#
# Writes expected/ with Qt's lconvert ($LCONVERT, by default /usr/lib/qt6/bin/lconvert).
set -euo pipefail
LCONVERT=${LCONVERT:-/usr/lib/qt6/bin/lconvert}
dir=$(cd "$(dirname "$0")" && pwd)
rm -rf "$dir/expected"
"$dir/run_cases.sh" "$LCONVERT" "$dir/expected"
