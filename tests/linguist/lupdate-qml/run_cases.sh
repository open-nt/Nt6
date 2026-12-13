#!/bin/bash
# MIT License - see LICENSE
#
# Runs the lupdate tool given as first argument on every case of cases.txt and writes, to the directory given as
# second argument, <case>.ts (the TS file afterwards, if it wrote one) and <case>.out (what it printed: standard output,
# then a line "--- stderr" and standard error, then "--- exit" and the exit code, with the directory of the case left
# out of file names). A third argument limits the cases to those whose names match it (an extended regular expression).
set -uo pipefail
# The globs of cases.txt expand in byte order (export-x1.js before export-x10.js) whatever the locale.
unset LC_ALL
export LC_COLLATE=C
tool=$1
out=$2
only=${3:-.}
dir=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
while read -r name source ts args; do
    [[ -z "$name" || "$name" == \#* ]] && continue
    [[ "$name" =~ $only ]] || continue
    work=$(mktemp -d)
    if [ "$source" = p ]; then
        cp -R "$dir/probes/." "$work/"
    else
        cp -R "$dir/round1/." "$work/"
        [ "$source" = 2 ] && cp -R "$dir/round2/." "$work/"
    fi
    [ "$ts" != - ] && cp "$dir/$ts" "$work/app_de.ts"
    # shellcheck disable=SC2086 # the arguments are words, and globs to expand in the case's directory
    (cd "$work" && "$tool" $args -ts app_de.ts >stdout.txt 2>stderr.txt)
    status=$?
    { cat "$work/stdout.txt"; echo "--- stderr"; cat "$work/stderr.txt"; echo "--- exit $status"; } |
        sed "s#$work/##g" >"$out/$name.out"
    [ -e "$work/app_de.ts" ] && cp "$work/app_de.ts" "$out/$name.ts"
    rm -rf "$work"
done <"$dir/cases.txt"
