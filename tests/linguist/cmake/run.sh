#!/bin/bash
# MIT License - see LICENSE
#
# run.sh <nt-build-dir>
#
# Builds project/ against Nt as a user would: Nt's Core, tools and CMake package are installed into a temporary
# prefix, then update_translations writes the TS files, a German translation is filled in, the build makes and embeds
# the .qm files and app prints the translated strings (expected-app.txt). A second round edits a source and updates
# again. When Qt's LinguistTools package is installed, the same is done with Qt and every TS file, the .qm files made,
# the variables the commands returned and the program's output must be the same. Exits 77 (skipped) without a C++
# compiler for the project.
set -euo pipefail

build=$(cd "$1" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap '[ -n "${KEEP:-}" ] || rm -rf "$work"' EXIT

prefix="$work/prefix"
for component in Base NtCore Tool_ntmoc Tool_ntrcc Tool_ntlupdate Tool_ntlrelease Tool_ntlconvert; do
    cmake --install "$build" --prefix "$prefix" --component "$component" >/dev/null
done
generator=()
if [ -z "${CMAKE_GENERATOR:-}" ] && command -v ninja >/dev/null; then
    generator=(-G Ninja)
fi

# Fills in the German translations of the first round.
translate() {
    sed -z -i \
        -e 's|<source>Hello</source>\n        <translation type="unfinished"></translation>|<source>Hello</source>\n        <translation>Hallo</translation>|' \
        -e 's|<source>From the library</source>\n        <translation type="unfinished"></translation>|<source>From the library</source>\n        <translation>Aus der Bibliothek</translation>|' \
        -e 's|<translation type="unfinished">\n            <numerusform></numerusform>\n            <numerusform></numerusform>|<translation>\n            <numerusform>%n Datei</numerusform>\n            <numerusform>%n Dateien</numerusform>|' \
        "$1"
}

# run <name> <package> [cmake arguments...]: builds the project in $work/<name> and gathers what it made in
# $work/<name>/result.
run() {
    local name="$1" dir="$work/$1" package="$2"
    shift 2
    mkdir -p "$dir/result"
    cp -r "$here/project" "$dir/src"
    if ! cmake -S "$dir/src" -B "$dir/build" "${generator[@]}" -DNT_TEST_PACKAGE="$package" "$@" \
        >"$dir/configure.log" 2>&1; then
        cat "$dir/configure.log"
        return 1
    fi
    cmake --build "$dir/build" --target update_translations >"$dir/update1.log" 2>&1 ||
        { cat "$dir/update1.log"; return 1; }
    translate "$dir/src/i18ndemo_de.ts"
    cmake --build "$dir/build" >"$dir/build.log" 2>&1 || { cat "$dir/build.log"; return 1; }
    (cd "$dir/build" && ./app) >"$dir/result/app.txt"
    (cd "$dir/src" && find . -name '*.ts' | sort | while read -r ts; do
        mkdir -p "$dir/result/round1/$(dirname "$ts")"
        cp "$ts" "$dir/result/round1/$ts"
    done)
    (cd "$dir/build" && find . -name '*.qm' -not -path './CMakeFiles/*' | sort) >"$dir/result/qm-files.txt"
    sed "s|^$name/||" "$dir/build/vars.txt" >"$dir/result/vars.txt"

    # Round two: a source changes, and the translated files take the change.
    sed -i 's/"Hello"/"Hello again"/' "$dir/src/main.cxx"
    cmake --build "$dir/build" --target update_translations >"$dir/update2.log" 2>&1 ||
        { cat "$dir/update2.log"; return 1; }
    (cd "$dir/src" && find . -name '*.ts' | sort | while read -r ts; do
        mkdir -p "$dir/result/round2/$(dirname "$ts")"
        cp "$ts" "$dir/result/round2/$ts"
    done)
}

if ! command -v c++ >/dev/null && ! command -v g++ >/dev/null && ! command -v clang++ >/dev/null; then
    echo "no C++ compiler: skipped"
    exit 77
fi

run nt Nt6 -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF
if ! diff -u "$here/expected-app.txt" "$work/nt/result/app.txt"; then
    echo "app built against Nt did not print the translations"
    exit 1
fi
for ts in i18ndemo_de.ts i18ndemo_fr_CA.ts i18ndemo_en.ts extra/app_ja.ts; do
    if [ ! -s "$work/nt/result/round2/$ts" ]; then
        echo "update_translations did not write $ts"
        exit 1
    fi
done

# cmake --find-package leaves a CMakeFiles directory where it runs: in $work, not in the caller's directory.
if (cd "$work" && cmake --find-package -DNAME=Qt6LinguistTools -DCOMPILER_ID=GNU -DLANGUAGE=CXX -DMODE=EXIST) \
    >/dev/null 2>&1 ||
    [ -d /usr/lib/x86_64-linux-gnu/cmake/Qt6LinguistTools ] || [ -n "${QT_DIR:-}" ]; then
    if run qt Qt6; then
        if ! diff -ru "$work/qt/result" "$work/nt/result"; then
            echo "Nt and Qt differ (- Qt, + Nt)"
            exit 1
        fi
        echo "Nt and Qt agree"
    else
        echo "Qt's LinguistTools could not build the project: compared with expected-app.txt only"
    fi
else
    echo "Qt's LinguistTools is not installed: compared with expected-app.txt only"
fi
