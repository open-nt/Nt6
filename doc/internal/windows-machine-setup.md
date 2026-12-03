# Setting up a Windows machine for Nt

Status: plan (2026-12-02). The Windows port (`doc/windows.h`) and the Fluent style (`doc/fluent.h`) have only been run under
Wine 10, on Linux. Nothing has run on Windows itself. A Windows machine, or a CI runner, is what turns the port from
"compiles and passes under Wine" into something that can be called supported.

## What the machine is for

1. **A first real run** of the kit that Linux builds (`tests/windows`, `allwidgets`, `gallery`): static programs, so a plain
   Windows 11 install is enough, with no toolchain. This needs no setup beyond copying the zip.
2. **Building natively**, so that Windows problems are found on Windows and not in a cross build: the port of the toolchain
   and a CI job.
3. **Looking at the Fluent style next to real Windows 11 controls**, in light and dark, at 100%, 150% and 200%, on one
   and two monitors. The pictures in `doc/images/windows11` have only been compared by eye with memory.

## The machine

- Windows 11 (22H2 or later, which has Mica and the system backdrop attribute that step 3 of the Fluent plan needs).
  A virtual machine will do for everything except a second monitor with its own scale and touch/pen; for those a
  physical laptop, or a VM with two virtual displays at different scales, is needed.
- Git, CMake 3.16 or later, Ninja.
- **MinGW-w64 first, MSVC later.** The code builds with MinGW-w64 with POSIX threads today; the simplest native build is
  MSYS2 (`pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja`), whose default
  C runtime is UCRT. The Linux cross build uses the older `msvcrt`; that the two behave alike (UTF-8 code page from the
  manifest, `mmap`, `stat`) is the first thing to check. FreeType needs nothing installed: CMake downloads and builds it.
- Then, for packaging and CI, Visual Studio 2022 Build Tools (MSVC and clang-cl) once the sources are made to build with them
  (see below).

```sh
cmake -S . -B build-win -G Ninja -DNT_USE_ZLIB=OFF
cmake --build build-win
cmake -S tests/windows -B build-win-tests -G Ninja
cmake --build build-win-tests && build-win-tests/nt_windows_core_tests.exe && build-win-tests/nt_windows_gui_tests.exe
```

A native build does not use `cmake/nt-mingw-w64.toolchain.cmake`; `WIN32` is set by CMake, and the host tools `ntmoc` and
`ntrcc` are built in the same build (no cross-compiling host tools).

## Checklist for the first real run

- Core tests print PASS; `os=` says Windows 11 and the build number.
- GUI tests print PASS, and `window.bmp` shows the widgets with Segoe UI (Wine had only DejaVu).
- `allwidgets`: the style is `windows11` and follows the accent (Settings, Personalisation, Colours) and dark mode, also
  while the program runs (`WM_SETTINGCHANGE`, `ImmersiveColorSet`).
- Per-monitor DPI: drag a window between monitors of different scale; geometry, text and the backing store follow
  (`WM_DPICHANGED`, `QWindowsWindow::reportGeometry`). Written from the documentation, never run.
- Moving and resizing a window keeps timers and animations of the program running (the modal loop timer).
- Keyboard: dead keys, AltGr, Alt+F4, Alt+Space, shortcuts; a text input method (Japanese or Chinese) commits text, and
  the missing pre-edit text is as documented.
- Clipboard text to and from Notepad. Windows 10, if a machine is at hand: the style looks the same.
- Fonts: the scan of `C:\Windows\Fonts` at start (a few hundred files) costs how long?
- Wine-only assumptions to look for: the window position (the host window manager moved windows there), `GetFinalPathNameByHandle`
  for `readlink()`, symbolic links needing developer mode.

## Making the sources build with MSVC and clang-cl

Not started. Known work: `<unistd.h>`, `<dirent.h>` and `<sys/time.h>` do not exist (the shim in `src/windows/` would have to
supply them, as it does for MinGW's missing functions); GNU attributes and `__PRETTY_FUNCTION__`; `std::thread` is fine, the
`pthread` calls in `qthread.cpp` are not (a Win32 thread implementation, with `QThread::terminate()` through `TerminateThread`);
`ssize_t`; `/permissive-` and the warning set in `cmake/NtCompilerOptions.cmake`. Do this after a native MinGW build runs.

## CI

A `windows-latest` job in `.github/workflows` that builds with MSYS2, runs `tests/windows` and uploads the pictures
(`window.bmp`) as an artifact. The GUI test needs an interactive desktop session, which the hosted runners have. `check.sh`
stays Linux; the job is separate. Also then: a release asset with the kit (static programs), and later an installer.

## Open points

- Whether the project owns a Windows machine, rents one, or relies on the hosted runner and a user's laptop.
- Code signing for the kit, before it goes to anyone else (SmartScreen warns about unsigned downloads).
- ARM64 Windows (a cross build with `aarch64-w64-mingw32` or MSVC ARM64).
