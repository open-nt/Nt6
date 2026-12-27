#!/usr/bin/env bash
# MIT License - see LICENSE
#
# Describes the GitHub release of TAG if its description is empty, so that a description written by
# hand, before or after the release was made, is never replaced. slsa.yml runs it for each version tag:
# the SLSA generator makes the release first, without a description.
#
# The description is the message of the commit that set VERSION ("6.5.0: ...", if the commits since the
# last release have one for TAG) and the notes that GitHub generates (the pull requests and a link to
# the changes). Needs gh, with GH_TOKEN and GH_REPO, and the whole history of TAG, checked out.
#
#   packaging/release-notes.sh [--print] TAG
#
# --print writes the description to standard output and changes nothing.
set -euo pipefail

print=0
if [ "${1:-}" = --print ]; then
    print=1
    shift
fi
tag=${1:?usage: release-notes.sh [--print] TAG}

if [ "$print" = 0 ]; then
    body=$(gh release view "$tag" --json body --jq '.body // ""') # stops the script if it cannot be read
    if [[ $body == *[![:space:]]* ]]; then
        echo "release-notes.sh: $tag has a description already"
        exit 0
    fi
fi

# The message without its trailers and without the version in front, and each paragraph on one line,
# since a release shows every line break.
notes=
message=$(git log -1 --format=%B "$tag" -- VERSION)
if [[ $message == "${tag#v}: "* ]]; then
    notes=$(sed -E '/^(Co-Authored-By|Signed-off-by):/Id' <<< "${message#"${tag#v}: "}" | awk '
        /^[[:space:]]*$/ { if (line != "") print line "\n"; line = ""; next }
        /^[-*] / && line != "" { print line; line = "" }
        { sub(/^[[:space:]]+/, ""); line = line == "" ? $0 : line " " $0 }
        END { if (line != "") print line }')
    notes=${notes^}
fi

generated=$(gh api "repos/{owner}/{repo}/releases/generate-notes" -f tag_name="$tag" --jq .body)
notes=${notes:+$notes$'\n\n'}$generated

if [ "$print" = 1 ]; then
    printf '%s\n' "$notes"
    exit 0
fi
printf '%s\n' "$notes" | gh release edit "$tag" --notes-file - > /dev/null
echo "release-notes.sh: described $tag"
