#!/bin/sh
# MIT License - see LICENSE
#
# Installs Nt 6 from https://packages.open-nt.org (final releases only) with a C++ toolchain, on
# Ubuntu (apt), on Enterprise Linux 9 and 10 such as AlmaLinux and Rocky Linux (dnf) and on Arch
# Linux (pacman, x86_64). Used by the CI image (packaging/container/Dockerfile) and the setup-nt6
# action (.github/actions/setup-nt6/action.yml). Runs as root, or with sudo otherwise.
#
#   NT_VERSION    a release such as 6.2.1, or latest (default)
#   NT_PACKAGES   the Nt packages (default libnt6-dev nt6-tools; the Debian names libnt6-dev and
#                 the RPM name nt6-devel are each turned into the other where needed)
#   NT_TOOLCHAIN  1 (default) also installs CMake, the C++ compiler and Ninja; 0 does not
#   NT_EXTRA      more distribution packages, as named on that distribution
#   NT_IMAGE      1 adds what the CI image has besides (git, make, pkg-config, Xvfb) and cleans
#                 the package caches
#   GITHUB_OUTPUT if set, version=<installed version> is written to it
set -eu

sudo=
[ "$(id -u)" -eq 0 ] || sudo=sudo
want=${NT_VERSION:-latest}
. /etc/os-release

case " $ID ${ID_LIKE:-} " in
*" ubuntu "*)
    export DEBIAN_FRONTEND=noninteractive
    if ! command -v curl > /dev/null; then
        $sudo apt-get update -qq
        $sudo apt-get install -y -qq --no-install-recommends ca-certificates curl
    fi
    $sudo install -d -m 0755 /etc/apt/keyrings
    $sudo curl -fsSLo /etc/apt/keyrings/nt6.gpg https://packages.open-nt.org/nt6.gpg
    printf 'Types: deb\nURIs: https://packages.open-nt.org\nSuites: %s\nComponents: main\nSigned-By: /etc/apt/keyrings/nt6.gpg\n' \
        "$VERSION_CODENAME" | $sudo tee /etc/apt/sources.list.d/nt6.sources > /dev/null
    $sudo apt-get update -qq
    pkgs=
    for p in ${NT_PACKAGES:-libnt6-dev nt6-tools}; do
        [ "$p" = nt6-devel ] && p=libnt6-dev
        if [ "$want" = latest ]; then
            pkgs="$pkgs $p"
        else
            # The repository's versions carry a distribution suffix (6.2.1-1~ubuntu24.04).
            v=$(apt-cache madison "$p" | awk -v want="$want" '{ split($3, a, "-"); if (a[1] == want) { print $3; exit } }')
            [ -n "$v" ] || { echo "install-nt6: Nt $want has no $p for $VERSION_CODENAME at packages.open-nt.org" >&2; exit 1; }
            pkgs="$pkgs $p=$v"
        fi
    done
    # libjpeg, which the GUI libraries link, and the Vulkan headers, which <QtGui> includes: the
    # development package depends on them from 6.2.2.
    tools="libjpeg-dev libvulkan-dev"
    [ "${NT_TOOLCHAIN:-1}" = 0 ] || tools="$tools cmake g++ ninja-build"
    [ "${NT_IMAGE:-0}" = 0 ] || tools="$tools make git pkg-config xauth xvfb"
    # shellcheck disable=SC2086
    $sudo apt-get install -y -qq --no-install-recommends $pkgs $tools ${NT_EXTRA:-}
    [ "${NT_IMAGE:-0}" = 0 ] || $sudo rm -rf /var/lib/apt/lists/*
    installed=$(dpkg-query -W -f='${Version}' libnt6-dev 2> /dev/null || true)
    ;;
*" rhel "* | *" centos "*)
    major=${VERSION_ID%%.*}
    if [ "$major" != 9 ] && [ "$major" != 10 ]; then
        echo "install-nt6: packages.open-nt.org has Enterprise Linux 9 and 10, not $PRETTY_NAME" >&2
        exit 1
    fi
    $sudo curl -fsSLo /etc/yum.repos.d/nt6.repo https://packages.open-nt.org/nt6.repo
    $sudo rpm --import https://packages.open-nt.org/nt6.asc
    # Ninja is in CodeReady Builder (crb).
    $sudo dnf -y -q install dnf-plugins-core
    $sudo dnf config-manager --set-enabled crb
    pkgs=
    for p in ${NT_PACKAGES:-nt6-devel nt6-tools}; do
        [ "$p" = libnt6-dev ] && p=nt6-devel
        if [ "$want" = latest ]; then pkgs="$pkgs $p"; else pkgs="$pkgs $p-$want"; fi
    done
    tools="libjpeg-turbo-devel vulkan-headers"
    [ "${NT_TOOLCHAIN:-1}" = 0 ] || tools="$tools cmake gcc-c++ ninja-build"
    if [ "${NT_IMAGE:-0}" != 0 ]; then
        tools="$tools make git pkgconf-pkg-config"
        # Enterprise Linux 10 has no X server, Xvfb included: use QT_QPA_PLATFORM=offscreen there.
        [ "$major" = 9 ] && tools="$tools xorg-x11-server-Xvfb xorg-x11-xauth"
    fi
    # shellcheck disable=SC2086
    $sudo dnf -y -q install --setopt=install_weak_deps=False $pkgs $tools ${NT_EXTRA:-}
    [ "${NT_IMAGE:-0}" = 0 ] || $sudo dnf clean all
    installed=$(rpm -q --qf '%{VERSION}' nt6-devel 2> /dev/null || true)
    ;;
*" arch "*)
    arch=$(uname -m)
    if [ "$arch" != x86_64 ]; then
        echo "install-nt6: packages.open-nt.org has Arch Linux packages for x86_64 only, not $arch" >&2
        exit 1
    fi
    $sudo pacman-key --init > /dev/null 2>&1 || true
    curl -fsSLo /tmp/nt6.asc https://packages.open-nt.org/nt6.asc
    $sudo pacman-key --add /tmp/nt6.asc > /dev/null
    fpr=$(gpg --show-keys --with-colons /tmp/nt6.asc 2> /dev/null | awk -F: '$1 == "fpr" { print $10; exit }')
    $sudo pacman-key --lsign-key "$fpr" > /dev/null
    rm -f /tmp/nt6.asc
    if ! grep -q '^\[nt6\]' /etc/pacman.conf; then
        printf '\n[nt6]\nSigLevel = Required\nServer = https://packages.open-nt.org/arch/$arch\n' | $sudo tee -a /etc/pacman.conf > /dev/null
    fi
    # Arch has one package, nt6, with the libraries, the development files and the tools; the
    # icon font packages keep their names.
    pkgs=
    for p in ${NT_PACKAGES:-nt6}; do
        case "$p" in libnt6-dev | nt6-devel | nt6-tools) p=nt6 ;; esac
        case " $pkgs " in *" $p "*) continue ;; esac
        pkgs="$pkgs $p"
    done
    tools="libjpeg-turbo vulkan-headers"
    [ "${NT_TOOLCHAIN:-1}" = 0 ] || tools="$tools cmake gcc ninja"
    [ "${NT_IMAGE:-0}" = 0 ] || tools="$tools make git pkgconf xorg-server-xvfb xorg-xauth"
    # shellcheck disable=SC2086
    $sudo pacman -Syu --noconfirm --needed $tools ${NT_EXTRA:-}
    if [ "$want" = latest ]; then
        # shellcheck disable=SC2086
        $sudo pacman -S --noconfirm --needed $pkgs
    else
        # The repository database lists the latest release only; the older packages stay in the
        # folder, signed, and pacman -U checks them against the key as well.
        urls=
        for p in $pkgs; do urls="$urls https://packages.open-nt.org/arch/x86_64/$p-$want-1-x86_64.pkg.tar.zst"; done
        # shellcheck disable=SC2086
        $sudo pacman -U --noconfirm $urls
    fi
    [ "${NT_IMAGE:-0}" = 0 ] || $sudo pacman -Scc --noconfirm > /dev/null
    installed=$(pacman -Q nt6 2> /dev/null | awk '{ print $2 }' || true)
    ;;
*)
    echo "install-nt6: unsupported distribution ${PRETTY_NAME:-$ID}; packages.open-nt.org has Ubuntu, Enterprise Linux and Arch Linux" >&2
    exit 1
    ;;
esac

installed=${installed%%-*}
echo "Installed Nt ${installed:-(no nt6 development package)}"
[ -z "${GITHUB_OUTPUT:-}" ] || echo "version=$installed" >> "$GITHUB_OUTPUT"
