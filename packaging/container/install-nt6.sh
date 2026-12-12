#!/bin/sh
# MIT License - see LICENSE
#
# Installs Nt 6 and a C++ toolchain into the image (packaging/container/Dockerfile).
# NT_VERSION is a release such as 6.2.1, or latest; NT_PACKAGES the Nt packages.
set -eu
export DEBIAN_FRONTEND=noninteractive
. /etc/os-release
apt-get update -qq
apt-get install -y -qq --no-install-recommends ca-certificates curl
install -d -m 0755 /etc/apt/keyrings
curl -fsSLo /etc/apt/keyrings/nt6.gpg https://packages.open-nt.org/nt6.gpg
printf 'Types: deb\nURIs: https://packages.open-nt.org\nSuites: %s\nComponents: main\nSigned-By: /etc/apt/keyrings/nt6.gpg\n' \
    "$VERSION_CODENAME" > /etc/apt/sources.list.d/nt6.sources
apt-get update -qq
pkgs=
for p in ${NT_PACKAGES:-libnt6-dev nt6-tools}; do
    if [ "${NT_VERSION:-latest}" = latest ]; then
        pkgs="$pkgs $p"
    else
        v=$(apt-cache madison "$p" | awk -v want="$NT_VERSION" '{ split($3, a, "-"); if (a[1] == want) { print $3; exit } }')
        [ -n "$v" ] || { echo "Nt $NT_VERSION has no $p for $VERSION_CODENAME" >&2; exit 1; }
        pkgs="$pkgs $p=$v"
    fi
done
# shellcheck disable=SC2086
apt-get install -y -qq --no-install-recommends $pkgs cmake g++ ninja-build make git pkg-config xauth xvfb
rm -rf /var/lib/apt/lists/*
