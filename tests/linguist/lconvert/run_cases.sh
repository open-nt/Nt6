#!/bin/bash
# MIT License - see LICENSE
#
# Runs a converter (the first argument: ntlconvert or Qt's lconvert) on the cases of cases.txt whose names match the
# optional third argument, and writes into the directory of the second argument, for each case, <name>/<output> and
# <name>/log: what it printed on both channels and its exit code.
set -uo pipefail
tool=$1
out=$2
filter=${3:-}
dir=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
grep -v '^#' "$dir/cases.txt" | while read -r name output args; do
    [ -n "$filter" ] && ! [[ $name =~ $filter ]] && continue
    rm -rf "$work/run"
    cp -r "$dir/inputs" "$work/run"
    mkdir -p "$out/$name"
    # shellcheck disable=SC2086 # the arguments are words
    if [ "$output" = - ]; then
        (cd "$work/run" && "$tool" $args >"$out/$name/stdout" 2>"$out/$name/log"; echo "exit $?" >>"$out/$name/log")
    else
        (cd "$work/run" && "$tool" -o "$output" $args >"$out/$name/log" 2>&1; echo "exit $?" >>"$out/$name/log")
        [ -f "$work/run/$output" ] && cp "$work/run/$output" "$out/$name/"
    fi
done
