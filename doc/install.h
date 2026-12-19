// MIT License - see LICENSE
//
// Install guide page for the NDoc documentation. This file holds only a
// documentation comment and is not part of the library.

/*!
    \page install.html
    \title Installing Nt
    \ingroup start
    \brief Installing Nt from the .deb, .rpm and pacman packages for Ubuntu, Enterprise Linux and Arch Linux.

    Nt is packaged for these systems. Each package is built on the system it is
    for, so that its dependencies and C++ runtime match.

    \table
    \header
        \li System
        \li Format
        \li Packages
    \row
        \li Ubuntu 22.04, 24.04 and 26.04
        \li \c .deb
        \li \c libnt6-dev, \c nt6-tools, \c nt6-linguist, \c nt6-designer, \c nt6-tsnplanner and \c nt6-markdown
    \row
        \li Enterprise Linux 9 and 10 (RHEL, Rocky Linux, AlmaLinux)
        \li \c .rpm
        \li \c nt6-devel, \c nt6-tools, \c nt6-linguist, \c nt6-designer, \c nt6-tsnplanner and \c nt6-markdown
    \row
        \li Arch Linux
        \li \c .pkg.tar.zst (pacman)
        \li \c nt6, with everything in one package
    \endtable

    The development package (\c libnt6-dev or \c nt6-devel) holds the headers,
    the static libraries and the CMake package. The tools package holds
    \c ntmoc and \c ntrcc, replacements for Qt's moc and rcc, and \c ndoc,
    the documentation generator. Install both to build a Qt-style project.
    \c nt6-linguist holds \c ntlupdate, \c ntlrelease and \c ntlconvert, which
    \c qt_add_translations() runs (see \l{nt-linguist.html}{Using Nt Linguist}),
    and \c nt6-designer holds the form editor \c ntdesigner and its library
    (see \l{nt-designer.html}{Using Nt Designer}). \c nt6-tsnplanner holds \c nttsnplanner, the window that plans
    the gate schedule and streams of a time-sensitive network interface (see \l{nttsnplanner.html}{The TSN Planner});
    it needs no other Nt package. \c nt6-markdown holds \c ntmarkdown, the Markdown Viewer, which shows and edits
    Markdown documents in tabs with their Mermaid diagrams (see \l{ntmarkdown.html}{Using Nt Markdown Viewer}), with
    its desktop entry and icon; it needs no other Nt package either:

    \code
    sudo apt install nt6-markdown      # Ubuntu
    sudo dnf install nt6-markdown      # Enterprise Linux
    \endcode

    The installer (see below) has it as \b{Nt Markdown Viewer}, under Tools.

    The packages need a C++17 compiler and CMake 3.18 or newer to be useful, which
    the sections below install too. Nt is statically linked, so a program built with
    it needs no Nt package to run.

    \section1 Getting the Packages

    Packages are attached to each release on the
    \l{https://github.com/open-nt/Nt6/releases}{GitHub releases page}. Download
    the ones for your system and release. The file names carry the version, which
    is the one in the \c VERSION file of the source tree; the examples below use
    6.1.0, so replace it with the version you download.

    \table
    \header
        \li System
        \li Files
    \row
        \li Ubuntu 22.04
        \li \c{libnt6-dev_6.1.0-1~ubuntu22.04_amd64.deb}, \c{nt6-tools_6.1.0-1~ubuntu22.04_amd64.deb}
    \row
        \li Ubuntu 24.04
        \li \c{libnt6-dev_6.1.0-1~ubuntu24.04_amd64.deb}, \c{nt6-tools_6.1.0-1~ubuntu24.04_amd64.deb}
    \row
        \li Ubuntu 26.04
        \li \c{libnt6-dev_6.1.0-1~ubuntu26.04_amd64.deb}, \c{nt6-tools_6.1.0-1~ubuntu26.04_amd64.deb}
    \row
        \li Enterprise Linux 9
        \li \c{nt6-devel-6.1.0-1.el9.x86_64.rpm}, \c{nt6-tools-6.1.0-1.el9.x86_64.rpm}
    \row
        \li Enterprise Linux 10
        \li \c{nt6-devel-6.1.0-1.el10.x86_64.rpm}, \c{nt6-tools-6.1.0-1.el10.x86_64.rpm}
    \row
        \li Arch Linux
        \li \c{nt6-6.1.0-1-x86_64.pkg.tar.zst}
    \endtable

    With the \c gh command line tool, for example on Ubuntu 24.04:

    \code
    gh release download v6.1.0 --repo open-nt/Nt6 --pattern '*ubuntu24.04*'
    \endcode

    Or with \c curl:

    \code
    curl -LO https://github.com/open-nt/Nt6/releases/download/v6.1.0/libnt6-dev_6.1.0-1~ubuntu24.04_amd64.deb
    curl -LO https://github.com/open-nt/Nt6/releases/download/v6.1.0/nt6-tools_6.1.0-1~ubuntu24.04_amd64.deb
    \endcode

    Every build of the main branch also uploads its packages as artifacts of the
    workflow run, named \c packages-ubuntu-22.04, \c packages-ubuntu-24.04,
    \c packages-ubuntu-26.04 (and the same with \c -arm64 for arm64),
    \c packages-el9, \c packages-el10 (and the same with \c -aarch64),
    \c packages-arch, \c packages-snap and \c packages-snap-arm64.

    \note Install the packages built for your system. A package built for another
    release of the same system is not tested there and is not supported.

    \section1 Ubuntu 22.04, 24.04 and 26.04

    \section2 From the apt repository

    The Ubuntu packages of every final release, for amd64 and arm64, are also
    in a signed apt repository, so that \c{apt upgrade} picks up new releases.
    Add its key and the sources for your release (the suite is your release's
    code name: \c jammy, \c noble or \c resolute), then install:

    \code
    sudo install -d -m 0755 /etc/apt/keyrings
    sudo curl -fsSLo /etc/apt/keyrings/nt6.gpg https://packages.open-nt.org/nt6.gpg
    sudo tee /etc/apt/sources.list.d/nt6.sources > /dev/null <<EOF
    Types: deb
    URIs: https://packages.open-nt.org
    Suites: $(. /etc/os-release && echo "$VERSION_CODENAME")
    Components: main
    Signed-By: /etc/apt/keyrings/nt6.gpg
    EOF
    sudo apt update
    sudo apt install g++ cmake libnt6-dev nt6-tools nt6-linguist
    \endcode

    This repository has final releases only. Pre-releases such as \c 6.1.0-rc1
    are in the \c testing component of a second copy, signed with the same
    key, at \c https://open-nt.github.io/Nt6/apt; use that URI with
    \c{Components: main testing} to get them as well. arm64 packages start
    with the first release after 6.0.4.

    \section2 From the downloaded packages

    Install the compiler and CMake, then the two packages. \c apt installs a local
    file when its name starts with \c{./} or a path:

    \code
    sudo apt update
    sudo apt install g++ cmake
    sudo apt install ./libnt6-dev_6.1.0-1~ubuntu24.04_amd64.deb ./nt6-tools_6.1.0-1~ubuntu24.04_amd64.deb
    \endcode

    Use the file names for your release. To remove them again:

    \code
    sudo apt remove libnt6-dev nt6-tools nt6-linguist nt6-designer nt6-tsnplanner nt6-markdown
    \endcode

    On Ubuntu 22.04 the packaged CMake is 3.22, which is new enough. The libraries
    are installed in \c{/usr/lib/x86_64-linux-gnu}.

    \section1 Enterprise Linux 9 and 10

    This covers RHEL, Rocky Linux and AlmaLinux. The packages are built on Rocky
    Linux and are binary compatible with the others.

    \section2 From the dnf repository

    The packages of every final release, for x86_64 and aarch64, are also in a
    dnf repository with signed metadata, so that \c{dnf upgrade} picks up new
    releases. Add the repository file, which picks the \c el9 or \c el10 packages
    for your system, then install:

    \code
    sudo curl -fsSLo /etc/yum.repos.d/nt6.repo https://packages.open-nt.org/nt6.repo
    sudo dnf install gcc-c++ cmake nt6-devel nt6-tools nt6-linguist
    \endcode

    \c dnf asks once to import the signing key, the same key as the apt
    repository's.

    \section2 From the downloaded packages

    Install the compiler and CMake, then the two packages. \c dnf installs a local
    file when given its path, and resolves the dependencies from the repositories:

    \code
    sudo dnf install gcc-c++ cmake
    sudo dnf install ./nt6-devel-6.1.0-1.el9.x86_64.rpm ./nt6-tools-6.1.0-1.el9.x86_64.rpm
    \endcode

    On Enterprise Linux 10 use the \c el10 files. To remove them again:

    \code
    sudo dnf remove nt6-devel nt6-tools nt6-linguist nt6-designer nt6-tsnplanner nt6-markdown
    \endcode

    The libraries are installed in \c{/usr/lib64}.

    \section1 Arch Linux

    \section2 From the pacman repository

    The package of every final release, for x86_64, is also in a signed pacman
    repository named \c nt6, so that \c{pacman -Syu} picks up new releases. Trust
    the signing key, the same key as the apt repository's, add the repository to
    \c{/etc/pacman.conf} and install:

    \code
    curl -fsSLo /tmp/nt6.asc https://packages.open-nt.org/nt6.asc
    sudo pacman-key --add /tmp/nt6.asc
    sudo pacman-key --lsign-key "$(gpg --show-keys --with-colons /tmp/nt6.asc | awk -F: '$1 == "fpr" { print $10; exit }')"
    sudo tee -a /etc/pacman.conf > /dev/null <<'EOF'

    [nt6]
    SigLevel = Required
    Server = https://packages.open-nt.org/arch/$arch
    EOF
    sudo pacman -Syu gcc cmake nt6
    \endcode

    \section2 From the downloaded package

    Install the compiler and CMake, then the package. \c{pacman -U} installs a
    local file:

    \code
    sudo pacman -S --needed gcc cmake
    sudo pacman -U nt6-6.1.0-1-x86_64.pkg.tar.zst
    \endcode

    To remove it again:

    \code
    sudo pacman -R nt6
    \endcode

    The package is built against the Arch Linux packages of the day, so install
    it on an up-to-date system (\c{sudo pacman -Syu}).

    \section1 Snap

    The snap carries the tools, the Markdown Viewer and the development files in one package. It is
    built for \c amd64 and \c arm64 (including NVIDIA Jetson) on \c core24 and is
    published to the Snap Store as \l{https://snapcraft.io/open-nt6}{open-nt6}.
    snapd picks the build for your architecture:

    \code
    sudo snap install open-nt6
    \endcode

    Releases of a pre-release version (\c 6.0.0-rc2, for example) are on the \c candidate
    channel until a final release reaches \c stable; until then install with
    \c{sudo snap install open-nt6 --channel=candidate}.

    To install the snap of a release instead, download \c{open-nt6_<version>_amd64.snap}
    or \c{open-nt6_<version>_arm64.snap} from the releases page and run
    \c{sudo snap install --dangerous open-nt6_<version>_<arch>.snap}. Both are
    covered by the release provenance described at the end of this page.

    The commands are \c open-nt6.ntmoc, \c open-nt6.ntrcc and \c open-nt6.ndoc, and
    \c ntmoc, \c ntrcc and \c ndoc once the Snap Store has granted the aliases, or after
    \c{sudo snap alias open-nt6.ntmoc ntmoc}, \c{sudo snap alias open-nt6.ntrcc ntrcc} and
    \c{sudo snap alias open-nt6.ndoc ndoc}.

    The snap also holds the Markdown Viewer: it is in the menu of the desktop as \b{Nt Markdown Viewer}, and its
    command is \c open-nt6.ntmarkdown (\c{sudo snap alias open-nt6.ntmarkdown ntmarkdown} makes it \c ntmarkdown).
    It opens documents in your home directory and on removable media, shows its window through X11 (XWayland on a
    Wayland desktop) and uses the fonts of the system.

    The snap is strictly confined: the tools read and write files in your home
    directory, not elsewhere. The headers, static libraries and CMake package are
    in \c{/snap/open-nt6/current/usr}; to build against them, pass
    \c{-DCMAKE_PREFIX_PATH=/snap/open-nt6/current/usr} to CMake. Remove the snap with
    \c{sudo snap remove open-nt6}.

    To build the snap yourself, configure Nt and build the \c snap target:

    \code
    cmake -S . -B build
    cmake --build build --target snap
    \endcode

    This runs \c snapcraft in LXD or Multipass and writes
    \c{open-nt6_<version>_<arch>.snap} to the build directory. CI builds each
    architecture natively, the arm64 snap on a hosted arm64 runner. On a machine
    running Ubuntu 24.04 that has no container runtime, such as a Jetson, pass
    \c{-DNT_SNAPCRAFT_ARGS=--destructive-mode}.

    \section1 GitHub Actions

    A project that builds against Nt on GitHub's hosted runners can install
    it from the package repositories with the \c setup-nt6 action, on the
    Ubuntu runners and in Ubuntu, Enterprise Linux 9 and 10 (AlmaLinux,
    Rocky Linux) and Arch Linux job containers:

    \code
    steps:
      - uses: actions/checkout@v4
      - uses: open-nt/Nt6/.github/actions/setup-nt6@main
        with:
          version: latest        # or a release, such as 6.2.1
      - run: cmake -S . -B build -G Ninja && cmake --build build
    \endcode

    It installs the development files and tools of Nt, CMake, the C++
    compiler and Ninja; the \c packages, \c toolchain and
    \c extra-packages inputs change what it installs. A job can
    also run in the image \c ghcr.io/open-nt/nt6, which has all of them
    and Xvfb already installed, so it has no install step:

    \code
    jobs:
      build:
        runs-on: ubuntu-latest
        container: ghcr.io/open-nt/nt6:latest
        steps:
          - uses: actions/checkout@v4
          - run: cmake -S . -B build -G Ninja && cmake --build build
    \endcode

    The tags name a version of Nt and a system. \c 6.2.3-alma10 is that
    release and never changes; \c 6.2-alma10 follows the newest 6.2.x
    release, \c 6-alma10 the newest 6.x and \c alma10 the newest of all.
    Without the system (\c 6.2.3, \c 6.2, \c 6, \c latest) they are
    Ubuntu 24.04. To get the fixes of a minor version and nothing newer,
    pin a project to \c{<major>.<minor>-<system>}. The systems are
    \c 22.04, \c 24.04 and \c 26.04 for Ubuntu, \c alma9 and \c alma10
    for AlmaLinux 9 and 10, and \c arch for Arch Linux. The images are for amd64 and arm64, Arch Linux's for amd64
    only; \c alma10 has no Xvfb, since Enterprise Linux 10 has no X
    server (use \c{QT_QPA_PLATFORM=offscreen}). Both hold final releases
    only.

    \section1 Using Nt

    The headers are in \c{/usr/include/nt6}, away from the headers of a Qt
    installation, so the two do not clash. Find Nt from CMake:

    \code
    find_package(Nt6 6 REQUIRED)

    add_executable(app main.cpp counter.h)
    target_link_libraries(app PRIVATE Nt6::Network)   # Nt::Network works too
    nt_enable_automoc(app)                            # ntmoc, for Q_OBJECT classes
    nt_enable_autorcc(app)                            # ntrcc, for .qrc files
    \endcode

    The package provides \c{Nt6::Core}, \c{Nt6::Network}, \c{Nt6::SerialPort}, \c{Nt6::Sql}, \c{Nt6::DBus}, \c{Nt6::HttpServer},
    \c{Nt6::WebSockets}, \c{Nt6::Gui}, \c{Nt6::Widgets}, \c{Nt6::Svg}, \c{Nt6::SvgWidgets}, \c{Nt6::Pdf}, \c{Nt6::PdfWidgets}, \c{Nt6::PrintSupport}, \c{Nt6::Charts}, \c{Nt6::OpenGL}, \c{Nt6::OpenGLWidgets}, \c{Nt6::Qml}, \c{Nt6::Concurrent}, \c{Nt6::Xml}, \c{Nt6::Test},
    the tools \c{Nt6::moc}, \c{Nt6::rcc} and \c{Nt6::ndoc}, and the helper functions
    \c nt_enable_automoc(), \c nt_wrap_cpp(), \c nt_enable_autorcc(), \c nt_add_resources()
    (see \l{The Nt Resource System}) and \c nt_add_docs(). Check the installation with:

    \code
    ntmoc --version
    ntrcc --version
    ndoc --version
    \endcode

    \c{ntpaths --query} prints where the installation keeps its files, as Qt's \c qtpaths does (see \l{ntpaths}).

    The libraries are static, so a program that links \c{Nt6::Network} also needs the OpenSSL
    development package, one that links \c{Nt6::Sql} that of SQLite (\c{libsqlite3-dev}) and, if Nt was built with the \c QPSQL driver, of PostgreSQL (\c{libpq-dev}), and one that links \c{Nt6::Gui} or \c{Nt6::Widgets} needs those of
    FreeType, fontconfig, HarfBuzz (if Nt was built with it, to shape complex scripts), libjpeg (optional, for JPEG
    images) and XCB (\c{libssl-dev libfreetype-dev libfontconfig-dev libharfbuzz-dev libjpeg-dev libxcb1-dev} on
    Ubuntu). One that links \c{Nt6::Multimedia} needs FFmpeg's libraries (\c{libavformat-dev libavcodec-dev
    libavutil-dev libswscale-dev libswresample-dev}) if Nt was built with them: Nt plays video and compressed audio
    in QMediaPlayer through FFmpeg when CMake finds them (\c{-DNT_MULTIMEDIA_FFMPEG=AUTO}, the default; \c ON
    to require them, \c OFF to play WAV files only). FFmpeg is linked dynamically and stays under its own LGPL
    licence. The \c hello and \c widgets directories of the \l{Nt Examples}{examples repository} are standalone projects
    to start from.

    Coming from Qt, read \l{The Nt Resource System} for how \c{.qrc} files are compiled with \c ntrcc, and
    \l{Using Nt Widgets} for user interfaces.

    For a device without an operating system of this kind, Nt Core and Nt Network cross build
    as a module of the Zephyr RTOS; see \l{Nt on Zephyr}.

    See \l{Nt Brand Guide} for the logo and the way to write Nt's name.

    \section1 Verifying a Download

    Each release has SHA-256 checksum files, \c SHA256SUMS-<system>-<arch>.txt, next to
    the packages. Download the one for your system into the same directory and run:

    \code
    sha256sum --check --ignore-missing SHA256SUMS-*.txt
    \endcode

    Releases also carry SLSA level 3 build provenance, \c multiple.intoto.jsonl,
    which records that the packages were built from this repository by its GitHub
    workflows. Check a package with
    \l{https://github.com/slsa-framework/slsa-verifier}{slsa-verifier}:

    \code
    slsa-verifier verify-artifact libnt6-dev_6.1.0-1~ubuntu24.04_amd64.deb \
        --provenance-path multiple.intoto.jsonl \
        --source-uri github.com/open-nt/Nt6 --source-tag v6.1.0
    \endcode

    \section1 Building the Packages Yourself

    Build the packages for your own system, or for all the systems above in Docker
    containers, from a checkout of the source:

    \code
    packaging/build.sh                    # this machine; the packages are written to dist/
    packaging/build-packages.sh           # every system above, in containers
    packaging/build-packages.sh el9 arch  # some of them
    \endcode

    Or use CPack directly. It picks \c .deb, \c .rpm or a pacman package from
    \c{/etc/os-release}:

    \code
    cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr
    cmake --build build
    cpack --config build/CPackConfig.cmake
    \endcode

    Pass \c{-G DEB}, \c{-G RPM} or \c{-G External} to \c cpack to choose the
    format; \c External writes the pacman package. To install without a package,
    run \c{cmake --install build}. Remove those files again with
    \c{cmake --build build --target uninstall} (\c{make uninstall}), which uses the
    \c install_manifest.txt written by the install.

    \sa {Nt Brand Guide}
*/
