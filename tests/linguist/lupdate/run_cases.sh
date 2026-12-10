#!/bin/bash
# MIT License - see LICENSE
#
# Runs the lupdate tool given as first argument on every case of cases.txt and writes, to the directory given as
# second argument, <case>.ts (the TS file afterwards) and <case>.out (what it printed: standard output, then a line
# "--- stderr" and standard error, with the directory of the case left out of file names). A third argument limits
# the cases to those whose names match it (an extended regular expression).
set -uo pipefail
tool=$1
out=$2
only=${3:-.}
dir=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
while read -r name round ts args; do
    [[ -z "$name" || "$name" == \#* ]] && continue
    [[ "$name" =~ $only ]] || continue
    work=$(mktemp -d)
    cp -r "$dir/round1/." "$work/"
    [ "$round" = 2 ] && cp -r "$dir/round2/." "$work/"
    [ "$ts" != - ] && cp "$dir/$ts" "$work/app_de.ts"
    extra=(-ts app_de.ts)
    [[ "$args" == -project* ]] && extra=()
    # shellcheck disable=SC2086 # the arguments are words
    (cd "$work" && "$tool" $args "${extra[@]}" >stdout.txt 2>stderr.txt)
    { cat "$work/stdout.txt"; echo "--- stderr"; cat "$work/stderr.txt"; } | sed "s#$work/##g" >"$out/$name.out"
    cp "$work/app_de.ts" "$out/$name.ts"
    rm -rf "$work"
done <"$dir/cases.txt"
