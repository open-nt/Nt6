#!/bin/bash
# MIT License - see LICENSE
#
# Writes expected/ with Qt's lupdate ($LUPDATE, by default /usr/lib/qt6/bin/lupdate), and translated.ts from
# expected/first.ts: most messages translated, some left unfinished or empty, every plural form filled.
set -euo pipefail
LUPDATE=${LUPDATE:-/usr/lib/qt6/bin/lupdate}
dir=$(cd "$(dirname "$0")" && pwd)
rm -rf "$dir/expected"
# Round one first: translated.ts is made from it before the cases of round two run.
"$dir/run_cases.sh" "$LUPDATE" "$dir/expected" '^first'
python3 - "$dir/expected/first.ts" "$dir/translated.ts" <<'PY'
import re, sys
s = open(sys.argv[1]).read()
n = 0
def fill(m):
    global n
    n += 1
    body = m.group(0)
    src = re.search(r'<source>(.*?)</source>', body, re.S).group(1)
    if 'numerus="yes"' in body:
        body = body.replace('<translation type="unfinished">', '<translation>')
        body = body.replace('<numerusform></numerusform>', '<numerusform>[de] %s</numerusform>' % src, 1)
        return body.replace('<numerusform></numerusform>', '<numerusform>[de] %s (plural)</numerusform>' % src)
    empty = '<translation type="unfinished"></translation>'
    if n % 5 == 0:
        return body
    if n % 5 == 3:
        return body.replace(empty, '<translation type="unfinished">[de?] %s</translation>' % src)
    return body.replace(empty, '<translation>[de] %s</translation>' % src)
open(sys.argv[2], 'w').write(re.sub(r'<message[^>]*>.*?</message>', fill, s, flags=re.S))
PY
"$dir/run_cases.sh" "$LUPDATE" "$dir/expected" '^second'
"$dir/run_cases.sh" "$LUPDATE" "$dir/expected" '^(probes|encoding|alias)'
