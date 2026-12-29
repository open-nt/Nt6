# Agent Notes

## Project

Nt is a small, MIT-licensed, clean-room implementation of a subset of the
Qt 6 API (modules `NtCore`, `NtNetwork`, `NtSerialPort`, `NtSql`, `NtDBus`, `NtSvg`, `NtConcurrent`, `NtXml` and `NtTest`;
headers in `include/Qt*/`, sources in `src/`). Tools: `ntmoc` (a moc replacement)
and `ndoc` (the documentation generator). Source files start with
`// MIT License - see LICENSE`.

## Third-party material

Everything in the libraries and tools is MIT licensed, with one exception that is kept apart: `third_party/` holds
material under other licenses, as published, with its `LICENSE` and a `README.md` that says where it comes from.
`third_party/material-symbols` (Google's icons, Apache-2.0) is compiled only into `NtMaterialSymbols`. Do not make
another library or tool use it, do not copy its files into `src/` or `include/` (whose files say they are MIT), and
keep it in its own CMake component and packages (`nt6-material-symbols`). `third_party/sqlite` (the SQLite amalgamation, public domain) is compiled into `NtSql` as the SQLite of `QSQLITE` when the system has none and always on Android; see its `README.md`. `third_party/simple-icons` (Simple Icons logos, CC0; the logos are trademarks of their owners, approved 2026-12-03) is compiled only into `NtBrandIcons` (`nt6-brand-icons`) and its font `NtBrands.ttf`; the same rules as for Material Symbols. `third_party/fontawesome-free` (Font Awesome Free 7, fonts SIL OFL 1.1, icons CC BY 4.0, approved 2026-12-03) is compiled only into `NtFontAwesome` (`nt6-fontawesome`); keep the fonts unmodified. `assets/icons` (Nt Icons, MIT) is drawn for Nt, except the icons that follow Lucide's strokes (ISC, about 240, listed in `assets/icons/NOTICE.md`); `assets/icons/NOTICE.md` has the notice and is installed with the development files. `third_party/icon-packs` (Lucide ISC, Material Design Icons Apache-2.0, Phosphor, Tabler, Eva, Simple Line and Bootstrap Icons MIT, Codicons CC-BY-4.0; approved 2026-12-03 with "add more high value fonts") is compiled only into `NtIconPacks` (`nt6-icon-packs`). `third_party/noto-sans` (Noto Sans, Noto Sans Bold and Noto Sans Mono, SIL OFL 1.1, approved 2026-12-05 with the FreeType port of Emscripten) is embedded only into WebAssembly builds of `NtGui` and, with `CONFIG_NT_GUI_NOTO_SANS`, Zephyr builds of it; keep the fonts unmodified. `third_party/os-logos` (the Tux, Windows 11, Android robot and Zephyr logos, from Wikimedia Commons and the Zephyr repository; attribution licenses, Apache-2.0 and trademarks, approved 2026-12-07 with "look for real logos to use add to third party") is used only by the landing page in `site/`, which `packaging/docs-site.sh` copies them to; keep the files unmodified and the credits in the page footer. `third_party/flag-emblems` (flags from Wikimedia Commons, public domain except the flag of Oman, Open Government Licence - Oman 1.0) is compiled only into `NtFlags`; keep the files unmodified. `third_party/yang` (YANG modules of the IETF and IANA, Revised BSD, and of the IEEE, copyright IEEE with permission to reproduce them for their intended purpose; approved 2026-12-29) is for development and tests: nothing compiles or installs it; keep the files unmodified. New third-party material needs the user's
approval first.

## Platform support

Nt should be cross-platform, targeting:

- Linux
- Android
- Windows
- macOS (OSX)
- Zephyr (Nt Core and Nt Network, and Nt GUI and Nt Widgets on a board's display; see `doc/zephyr.h`)
- The web (WebAssembly, Nt Core and Nt GUI; see `doc/wasm.h`)

**Linux first, portability later.** Develop and validate on Linux now. Don't
add other-platform support prematurely, but avoid design choices that make it
hard later (e.g. keep platform-specific code isolated and prefer portable
C++/CMake constructs over Linux-only APIs where it costs little).

## Look and feel

**On Linux, Nt's Fusion style must follow the Linux Fusion style of Qt 6.** A Qt application built against Nt and
drawn with Fusion should look like the same
application built against Qt on the same desktop: metrics, spacing and control drawing, the light and
dark palettes, the desktop's interface font and accent colour, mnemonics and style sheets. A visible difference is a
bug. Do not give Fusion on Linux a look of its own. Fusion is the default style on Linux, with one decided exception
(2026-12-01): on GNOME (the `xcb` platform, `XDG_CURRENT_DESKTOP` listing `GNOME`) the NtAdwaita style
(`doc/internal/gnome-style-plan.md`) is the default, since 2026-12-02, from 6.2.0. Users go back with
`-style Fusion` or `QT_STYLE_OVERRIDE=Fusion`. Tests that look for Fusion's colors set it themselves.

- Compare with real Qt: build one small program against both, render both on the same platform plugin
  (`QT_QPA_PLATFORM=xcb`, so that the scale is the same) with `QWidget::grab()`, and compare the pictures. Check a
  dark and a light desktop.
- Nt stays clean-room: take colours and sizes from what Qt draws and from its public documentation, never from Qt's
  source.
- This is about Fusion on Linux. Other styles (`QMaterialStyle`, and those planned in `doc/internal/`) have their
  own specifications. Compare with Qt with Fusion selected in both.

## Windows

The Windows port (Core, GUI, Widgets and a few more; see `doc/windows.h`) is cross built with
`cmake/nt-mingw-w64.toolchain.cmake`. Windows-only code lives in `src/windows/` and
`src/gui/platforms/windows/`; keep `<windows.h>` out of everything else. Core sources that need POSIX calls
include `src/windows/ntposix_windows_p.h` after all other headers (it renames `stat`). `./check.sh` does not
build for Windows: after touching Core, the platform layer or that code, build and run `tests/windows`
(see its `CMakeLists.txt`).

## Web

The WebAssembly port (Core and GUI; see `doc/wasm.h`) builds with Emscripten (`emcmake cmake`). Web-only code lives in
`src/gui/platforms/wasm/` and behind `__EMSCRIPTEN__` in `src/dispatcher.cpp` (the event loop yields to the browser
with Asyncify) and `src/gui/qfontengine.cpp` (the embedded fonts). Inside `EM_JS` bodies use no `//` comments: the
body becomes one line. `./check.sh` does not build for the web: after touching Core, the platform layer or that code,
build `tests/wasm` (see its `CMakeLists.txt`); `.github/workflows/wasm.yml` does so on every pull request.

## Zephyr

`zephyr/` makes the repository a Zephyr module; `CONFIG_NT` builds with `NT_ZEPHYR=ON`, which
keeps Nt Core and Nt Network, and the modules that their `CONFIG_NT_*` options turn on, and drops the classes listed in `doc/zephyr.h`. The GUI platform is `src/gui/platforms/zephyr/`; what it does to pixels, touches and keys is in `qzephyrdisplay_p.h`, which needs no Zephyr and is tested on the host (`tests/test_zephyr_display.cpp`). Zephyr-only code
lives in `src/zephyr/`. Two headers are force-included there instead of scattering `#ifdef`s:
`include/QtCore/qstdthreads_zephyr_p.h` (the `std::mutex` family, which the Zephyr SDK's libstdc++
lacks) and `src/zephyr/ntposix_zephyr_p.h` (POSIX functions Zephyr lacks). Do not use
`std::thread` or `std::this_thread::get_id()` in Core or Network: neither works there; use
`QtPrivate::startDetachedThread()` or QThread. `./check.sh` does not build for Zephyr; after touching
platform code, build `zephyr/hello` of the examples repository (github.com/open-nt/nt6-examples, checked out
next to Nt) with west (e.g. `-b mimxrt1170_evk/mimxrt1176/cm7`) and run `zephyr/qemu`
(`west build -b mps2/an385 zephyr/qemu -t run -- -DNT_ROOT=$PWD/../Nt`), which must print `Nt sample: PASS`. After touching Nt GUI or Nt Widgets for Zephyr, also build `tests/zephyr/gui` for `mps3/corstone300/an547` and run it with `tests/zephyr/gui/run.sh`, which must print `Nt GUI on Zephyr: PASS`. After touching the Mbed TLS backend (`src/network/qtlsbackend_mbedtls.cpp`) or QDtls, build `tests/zephyr/dtls` for `mps2/an385` and run it with `tests/zephyr/dtls/run.sh`, which must print `Nt DTLS on Zephyr: PASS`; on Linux, `-DNT_USE_MBEDTLS=ON` with an Mbed TLS 4 that CMake finds (`MbedTLS_DIR`) runs `nt_dtls_tests` on the same backend. A cross build gets `ntmoc`/`ntrcc` from `cmake/NtHostTools.cmake`.

## Before every commit: `./check.sh`

`./check.sh` is the quality gate and **must pass before committing**; CI runs
the same script. `./check.sh --quick` skips the sanitizer build, and
`./check.sh --install-hook` installs a git pre-commit hook that runs it.
`./check.sh --fix` reformats changed lines with clang-format.

It checks, in order:

- file hygiene (no tabs, trailing whitespace or CRLF; every `.h`/`.cpp` starts
  with `// MIT License - see LICENSE`; public headers use `#pragma once`)
- no `TODO`, `FIXME`, `HACK` or `XXX` markers; use `TODO(#<issue>)` instead
- every `src/**/*.cpp` is listed once in `CMakeLists.txt`
- a Release build with `-Werror` (see `cmake/NtCompilerOptions.cmake`), and each
  public header compiling on its own
- all tests, and complete ndoc coverage (`--strict --require-complete`)
- clang-format on the lines you changed (`.clang-format`), clang-tidy on `src/`
  (`.clang-tidy`) and cppcheck (`.cppcheck-suppressions`)
- the tests again under AddressSanitizer and UBSan, and the thread, future and concurrent tests under
  ThreadSanitizer (skipped if the toolchain has no TSan runtime and
  `NT_CHECK_ALLOW_MISSING=1` is set, or if TSan cannot start, as in unprivileged containers)

Fix findings rather than suppressing them. When a suppression is justified, keep
it narrow (`// NOLINT(<check>)` with a reason, or an entry with a comment in
`.cppcheck-suppressions`) and never disable a warning globally to get green.
New public API needs ndoc comments and tests in the same change.

## Versions

The project follows semver.org: the `VERSION` file, git tags, release names, release asset names and
CI artifact names all use the SemVer spelling (`6.0.0-rc.4`). Only the dpkg `Version:` field, the
`.deb` file names and any inter-package `Depends: pkg (>= <ver>)` use a tilde (`6.0.0~rc.4`), because
dpkg reads the hyphen as a Debian revision and would sort the pre-release above `6.0.0`. Convert only
the first hyphen after MAJOR.MINOR.PATCH: in CMake `string(REGEX REPLACE "^([0-9]+\\.[0-9]+\\.[0-9]+)-" "\\1~" ...)`
(see `cmake/NtPackaging.cmake`), in bash `${VER/-/\~}` and always escape the tilde, since `${VER/-/~}`
expands to `$HOME`. `packaging/semver-assets.sh` restores the SemVer spelling in the `.deb` names when
they are attached to a release.

## Build options

- `-DNT_WARNINGS_AS_ERRORS=ON` makes warnings errors (off by default so a newer
  compiler cannot break a consumer's build; `check.sh` turns it on).
- `-DNT_HARDENING=ON` (default) adds stack protector, `_FORTIFY_SOURCE`, CET and
  RELRO/now flags to optimised builds.
- `-DNT_SANITIZE="address;undefined"` (or `thread`) builds with sanitizers.
- A build without `CMAKE_BUILD_TYPE` defaults to Release.
- Use `qsizetype`/`std::size_t` consistently and cast explicitly; `-Wconversion`
  and `-Wsign-conversion` are on. Keep both `EAGAIN` and `EWOULDBLOCK` checks:
  they are equal on Linux but not on every platform.

## Meta-objects (ntmoc)

The libraries are processed by `ntmoc` like user code. A header in `include/Qt*/` that declares
`Q_OBJECT` or `Q_GADGET` gets a generated `moc_<header>.cpp` (see `nt_moc_library()` in
`cmake/NtMoc.cmake`), and the source file that implements the class must end with
`#include "moc_<header>.cpp"`. Including it keeps the meta-object in the same object file as the
class, so it is linked whenever the class is used from a static library. Declare properties with
`Q_PROPERTY`, enumerations with `Q_ENUM`, and give each class the signals and slots it has in Qt.

## Documentation (ndoc)

The docs are published with GitHub Pages from `open-nt/Nt6` by `.github/workflows/docs.yml`, at
https://open-nt.github.io/Nt6/ and, once the custom domain is set up, https://open-nt.org/
(registered at Cloudflare on 2026-11-13; its DNS records must stay "DNS only", not proxied, so
GitHub can serve the site and issue its certificate). `packaging/docs-site.sh` builds one copy per
release under `/<version>/`, main under `/dev/`, and the latest release again at the root, next to
the apt repository under `/apt`; `versions.json` at the root feeds the version switcher. The root
`index.html` is the landing page, `site/index.html`: write its links to the docs as `@DOCS@<page>.html`
and the script points each at the latest release, or at `/dev/` if the release lacks the page.

The final releases (no release candidates) are also served from the Cloudflare R2 bucket behind
https://packages.open-nt.org, with no egress fees: apt at the root (amd64, arm64), dnf under
`/rpm/el<N>/<arch>` (x86_64, aarch64) and pacman under `/arch/<arch>` (x86_64). `.github/workflows/r2-repos.yml`
rebuilds them with `packaging/{apt,rpm,pacman}-repo.sh --releases-only`, each in its own container;
`slsa.yml` runs it after each final release (setup steps in its header).

Reference documentation is generated by **ndoc** (`tools/ndoc`, full syntax in
`tools/ndoc/README.md`) from `/*! ... */` comments in the code. Configuration is
`doc/ndoc.conf`; the CMake `docs` target runs it with `--strict --require-complete`. Free-standing
pages live in `doc/*.h` (comment only, not part of the library).

Every public class and member must be documented. Run
`ndoc --require-complete doc/ndoc.conf` to list what is missing (also written to
`coverage.txt` in the output directory). The syntax is a subset of QDoc, so
write comments as you would in Qt.

### Rules

- Put a `/*! */` comment directly above the declaration or out-of-class
  definition (`.h` or `.cpp`). Class comments use `\class`.
- Start a function comment in the Qt style: "Returns ...", "Sets ... to
  \a value.", "Constructs ...", "Destroys ...".
- Refer to parameters with `\a name`; ndoc checks them against the declaration.
- Use `\c` for inline code, `\sa` for see-also, `\l{target}{label}` for links.
- Add `\since` for new API, `\overload` / `\reimp` where applicable, and
  `\internal` for anything that should not be documented.
- Every class gets a `\differences` ... `\enddifferences` block listing what
  differs from Qt (missing functions, narrower types, threading limits).
- Every enum `\value` must be described or `\omitvalue`d.
- Keep `\fn` signatures on one line. `*_p.h` files are not scanned.
- Code in the documentation goes in `\code` ... `\endcode` blocks. The example programs live in
  github.com/open-nt/nt6-examples, not in this repository, so nothing is quoted from them with `\snippet`.

### Example

```cpp
/*!
    \class QTimer
    \brief The QTimer class provides repetitive and single-shot timers.

    A QTimer emits timeout() each time its interval elapses. Connect that
    signal to whatever should run, then call start():

    \code
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [] { poll(); });
    timer.start(250);
    \endcode

    \differences
    Intervals are stored as an \c int number of milliseconds. There is no
    timer type or \c remainingTime().
    \enddifferences

    \sa {Signals and Slots}
*/

/*!
    Constructs a timer with the given \a parent. The timer is not started.
*/
QTimer::QTimer(QObject *parent) : QObject(parent) {}

/*!
    Returns \c true if the timer is running; otherwise returns \c false.

    \sa start(), stop()
*/
bool QTimer::isActive() const { return m_id != 0; }
```
