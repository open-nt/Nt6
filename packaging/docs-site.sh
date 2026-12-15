#!/usr/bin/env bash
# MIT License - see LICENSE
#
# Builds the documentation site with one copy of the docs per release.
#
#   packaging/docs-site.sh --ndoc NDOC --output DIR [--url URL] [--installer RUN] [TAG...]
#
# Writes the docs of the working tree (strict, as the docs target does) to
# DIR/dev, the docs of each TAG to DIR/<version>, where <version> is the tag's
# VERSION file, and the newest TAG (the first one given) again to DIR itself, so
# links to the root keep working and show the latest release. DIR/versions.json
# lists the versions for the switcher in each page header, and DIR/badges holds
# the README badge of the working tree.
#
# Each tag is built from a temporary git worktree with the given NDOC, so old
# releases get the current look; a tag whose docs fail to build is skipped with
# a warning.
#
# DIR/index.html is the landing page, site/index.html of the working tree, in
# place of the start page of the docs: each @DOCS@ link goes to the latest
# release's docs when they have the page and to dev/ otherwise, @VERSION@
# becomes the latest release (or dev) and @URL@ the URL below, where its link
# preview image is copied too. URL is where DIR is published (default:
# the url in doc/ndoc.conf); it gives every page its absolute address and the
# location of versions.json. The other pages of site/ (downloads.html) are
# written next to it the same way, with site/site.css.
#
# RUN is the graphical Linux installer (nt6-<version>-Linux.run, built by
# installer.yml from the working tree): it is copied to DIR/download/ and the
# downloads page links to it, with its size and SHA-256. Without it the page
# points to the releases. docs.yml publishes the result to GitHub Pages, next
# to the apt repository.
set -euo pipefail

ndoc=
output=
url=
installer=
tags=()

while [ $# -gt 0 ]; do
    case "$1" in
    --ndoc) ndoc=$2; shift 2 ;;
    --output) output=$2; shift 2 ;;
    --url) url=$2; shift 2 ;;
    --installer) installer=$2; shift 2 ;;
    -h | --help) sed -n '2,32p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
    -*) echo "docs-site.sh: unknown option $1" >&2; exit 2 ;;
    *) tags+=("$1"); shift ;;
    esac
done
if [ -z "$ndoc" ] || [ -z "$output" ]; then
    echo "docs-site.sh: --ndoc and --output are required" >&2
    exit 2
fi

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
ndoc=$(realpath "$ndoc")
mkdir -p "$output"
output=$(realpath "$output")
if [ -z "$url" ]; then
    url=$(sed -n 's/^url *= *//p' "$root/doc/ndoc.conf")
fi
url=${url%/}/

work=$(mktemp -d)
cleanup() {
    for tree in "$work"/tree-*; do
        [ -d "$tree" ] && git -C "$root" worktree remove --force "$tree"
    done
    rm -rf "$work"
}
trap cleanup EXIT

# json_string TEXT: TEXT as a JSON string; versions and tags need no escaping beyond quotes.
json_string() { printf '"%s"' "${1//\"/\\\"}"; }

# Releases made before ndoc had a favicon key get the icons too; every release has them in assets/.
favicon='favicon=../assets/nt-logo.svg ../assets/nt-logo.png'

entries=$(printf '{"name": "dev", "path": "dev/"}')
latest=

rm -rf "${output:?}/dev"
"$ndoc" --strict --require-complete -o "$output/dev" \
    --doc-version dev --set "url=${url}dev/" --set "versions=${url}versions.json" \
    "$root/doc/ndoc.conf"

for tag in "${tags[@]}"; do
    tree=$work/tree-${tag//\//-}
    git -C "$root" worktree add --quiet --detach "$tree" "$tag"
    version=$(head -n 1 "$tree/VERSION" | tr -d '[:space:]')
    case "$version" in
    '' | dev | apt | badges | */* | .*)
        echo "::warning::docs-site.sh: skipping $tag, whose VERSION '$version' is not a usable directory name"
        continue
        ;;
    esac
    rm -rf "${output:?}/$version"
    if ! "$ndoc" -o "$output/$version" --doc-version "$version" --set "url=${url}${version}/" --set "versions=${url}versions.json" \
        --set "$favicon" "$tree/doc/ndoc.conf"; then
        echo "::warning::docs-site.sh: the docs of $tag failed to build; leaving them out"
        rm -rf "${output:?}/$version"
        continue
    fi
    entries+=", {\"name\": $(json_string "$version"), \"path\": $(json_string "$version/")}"
    if [ -z "$latest" ]; then
        latest=$version
        "$ndoc" -o "$work/root" --doc-version "$version" --set "url=$url" --set "versions=${url}versions.json" \
            --set "$favicon" "$tree/doc/ndoc.conf"
        cp -R "$work/root/." "$output/"
    fi
done

# The installer, if given, goes to download/; the downloads page shows its name, size and checksum.
rm -rf "${output:?}/download"
installer_name='' installer_size='' installer_sha='' installer_commit=''
if [ -n "$installer" ]; then
    mkdir -p "$output/download"
    cp "$installer" "$output/download/"
    installer_name=$(basename "$installer")
    installer_size="$(( ($(stat -c %s "$installer") + 524288) / 1048576 )) MB"
    installer_sha=$(sha256sum "$installer" | cut -d ' ' -f 1)
    installer_commit=$(git -C "$root" rev-parse HEAD)
fi

# The pages of site/: a link to @DOCS@<page>, or to an image such as @DOCS@images/<file>.png, goes to
# the latest release's copy if it has one and to dev/ otherwise, and a bare @DOCS@ to the start page
# of the latest docs.
docs=dev/
[ -n "$latest" ] && docs=$latest/
for source in "$root"/site/*.html; do
    landing=$(cat "$source")
    for page in $(grep -oE '@DOCS@[A-Za-z0-9._/-]*\.(html|png|svg|jpg)' <<< "$landing" | sort -u); do
        page=${page#@DOCS@}
        dir=dev/
        [ -n "$latest" ] && [ -f "$output/$latest/$page" ] && dir=$latest/
        [ -f "$output/$dir$page" ] || echo "::warning::docs-site.sh: $(basename "$source") links to $page, which no docs have"
        landing=${landing//@DOCS@$page/$dir$page}
    done
    landing=${landing//@DOCS@/$docs}
    landing=${landing//@VERSION@/${latest:-dev}}
    landing=${landing//@URL@/$url}
    # The folder the installer suggests, ~/Nt/<version>; the latest release without an installer.
    installer_version=${installer_name#nt6-}
    installer_version=${installer_version%-Linux.run}
    landing=${landing//@INSTALLER_VERSION@/${installer_version:-${latest:-dev}}}
    landing=${landing//@INSTALLER_URL@/download/$installer_name}
    landing=${landing//@INSTALLER_NAME@/$installer_name}
    landing=${landing//@INSTALLER_SIZE@/$installer_size}
    landing=${landing//@INSTALLER_SHA256@/$installer_sha}
    landing=${landing//@INSTALLER_COMMIT_SHORT@/${installer_commit:0:7}}
    landing=${landing//@INSTALLER_COMMIT@/$installer_commit}
    # Keep the blocks for whether there is an installer, and drop the others with their markers.
    if [ -n "$installer" ]; then keep=INSTALLER drop=NO_INSTALLER; else keep=NO_INSTALLER drop=INSTALLER; fi
    printf '%s\n' "$landing" |
        sed -e "/<!-- @IF_${drop} -->/,/<!-- @ENDIF_${drop} -->/d" \
            -e "/<!-- @IF_${keep} -->/d" -e "/<!-- @ENDIF_${keep} -->/d" > "$output/$(basename "$source")"
done
cp "$root/site/site.css" "$output/"
# Its link preview (Open Graph and Twitter card), made by assets/social/make_landing_card.py.
cp "$root/assets/social/nt-social-14-landing-1200x630.png" "$output/"
# The OS logos of the platform cards.
mkdir -p "$output/logos"
cp "$root"/third_party/os-logos/*.svg "$output/logos/"
# Their notices: the Tux license asks for them to come with the file.
cp "$root/third_party/os-logos/README.md" "$output/logos/"

printf '{"latest": %s, "versions": [%s]}\n' "$(json_string "${latest:-dev}")" "$entries" > "$output/versions.json"

cmake -DVERSION_FILE="$root/VERSION" -DOUTPUT_DIR="$output/badges" -P "$root/cmake/NtBadge.cmake"
echo "docs-site.sh: wrote ${output} (latest: ${latest:-none})"
