# Nt Installer Framework

A clean-room, MIT implementation of the Qt Installer Framework (Qt IFW): the tools that turn a `config/` and a
`packages/` directory into an offline or online installer, the installer itself with its wizard, component scripts and
operations, and the maintenance tool that updates and removes what was installed.

Written 2026-12-10. Milestone 1 and the wizard are written, and Nt has an installer made with CPack (see "Status" at the end); the rest is not started.

## What "compatible" means here

Qt IFW is GPL-3.0 (with the Qt exception for the tools), so nothing is taken from its source. The reference is its public
documentation (doc.qt.io/qtinstallerframework) and what its tools do when they are run. Three surfaces are documented well
enough to follow exactly, and they are the compatibility target:

| Surface | Follows Qt IFW |
| --- | --- |
| Input of the tools: `config/config.xml`, `packages/<name>/meta/package.xml`, `data/`, licences, `.ui` pages, `.qm` files | yes, same elements and meaning |
| Scripting API: `installer`, `component`, `gui`, `buttons`, `QMessageBox`, `QFileDialog`, `QDesktopServices`, `systemInfo`, `InstallerProxyFactory`, control scripts (`Controller`) and component scripts (`Component`) | yes, same names and signatures |
| Operations (`Copy`, `Extract`, `CreateDesktopEntry`, `Execute`, ... with undo) | yes, same names and arguments |
| Command lines of the tools and of the installer (`install`, `update`, `remove`, `list`, `search`, `check-updates`, `purge`, `create-offline`, `--root`, `--accept-licenses`, `--confirm-command`, `--script`, ...) | yes |
| Online repository layout (`Updates.xml`, `<name>/<version>meta.*`, `<version><archive>` and its `.sha1`) | yes, with the archive formats below |
| Installed files (`maintenancetool`, `maintenancetool.ini`, `maintenancetool.dat`, `components.xml`, `network.xml`, `InstallationLog.txt`) | same names, `components.xml` and `network.xml` same content |
| Layout of the installer binary and of `maintenancetool.dat`, the protocol of the elevated helper | **no**: undocumented in Qt, so Nt has its own |
| C++ API (`QInstaller::PackageManagerCore`, `Component`, `PackageManagerGui`, the pages) | the documented subset |

So a project's `config/` and `packages/` tree builds with `ntbinarycreator` unchanged and its scripts run unchanged; an
installer made by Qt's `binarycreator` is not readable by Nt's tools, and the other way round.

## What Nt already has, and what is missing

Has: `QWizard`/`QWizardPage`, `QTreeView`, `QProgressBar`, `QTextBrowser`, `QMessageBox`, `QFileDialog`; `QJSEngine` with
`newQObject()` (properties, slots, invokables, `signal.connect(fn)`) and the translation extension; `QNetworkAccessManager`
with TLS (OpenSSL), `QLocalServer`/`QLocalSocket`, `QHttpServer` (for the tests); `QProcess`, `QSettings`, `QSaveFile`,
`QLockFile`, `QTemporaryDir`, `QStorageInfo`, `QCryptographicHash`, `QTranslator`, `QResource`, `QCommandLineParser`,
`QXmlStreamReader`, `QDom*`, `qCompress` (system zlib), Zstandard for resources.

Missing, in the order the milestones need them:

1. **An archive reader and writer.** Nt has zlib and Zstandard and nothing that reads or writes a container. See
   "Archives".
2. **`QUiLoader`** (Nt UI Tools). `<UserInterfaces>` pages are `.ui` files loaded at run time, and scripts reach their
   widgets by object name. Nt has no `uic` and no `QUiLoader`. It is a module of its own (`NtUiTools`,
   `include/QtUiTools/`), useful outside the installer, and milestone 4 waits for it.
3. **`QNetworkProxy`/`QNetworkProxyFactory`**: the proxy settings of the installer and `InstallerProxyFactory`.
4. **A static, self-contained build of an Nt Widgets program on Linux.** An installer is one file that must start on a
   machine that has nothing of Nt. Needs a look at what a static `NtWidgets` program still loads at run time (xcb or
   Wayland libraries, FreeType, fontconfig, OpenSSL) and a decision on each: link statically, `dlopen` and degrade, or
   embed (the Noto fonts in `third_party/noto-sans` are approved for WebAssembly only; using them here needs approval).
5. **Windows**: Nt Network is not in the Windows build, `QProcess` is POSIX only, and the installer needs the registry
   (the uninstall entry), `IShellLink` (`CreateShortcut`), UAC elevation and a maintenance tool that can replace and
   delete itself. All of it goes in `src/windows/`. See milestone 7.

## Shape

**Library `NtInstaller`** (`include/QtInstaller/`, `src/installer/`, namespace `QInstaller` as in Qt, component and package
`nt6-installer-framework`). Depends on Core, Network, Xml, Qml (for `QJSEngine` only), and on Widgets and UiTools for the
GUI part, which is split so that the headless engine links without Widgets:

- engine: `Settings` (config.xml), `Repository`, `PackageManagerCore`, `Component` and the component model (dependencies,
  `AutoDependOn`, `Default`, `Virtual`, `ForcedInstallation`, `Essential`, `Replaces`, `SortingPriority`, version
  comparison), metadata and archive download jobs with resume and SHA-1 check, the operation registry with undo and the
  operation log, `ScriptEngine`, `BinaryContent` (the appended payload), the `components.xml` writer and reader.
- GUI: `PackageManagerGui` (a `QWizard`) and the pages `IntroductionPage`, `TargetDirectoryPage`,
  `ComponentSelectionPage`, `LicenseAgreementPage`, `StartMenuDirectoryPage`, `ReadyForInstallationPage`,
  `PerformInstallationPage`, `FinishedPage`, `RestartPage`, plus dynamic pages from `.ui` files; `WizardStyle`, the
  banner, logo, watermark and style sheet of config.xml.

**Tools** (`tools/`, named after the memory note `nt-tool-prefix`, same options as Qt's): `ntinstallerbase` (the stub
that becomes every installer and maintenance tool), `ntbinarycreator`, `ntrepogen`, `ntarchivegen`, `ntdevtool`
(`dump`, `update`, `operation`).

**Binary layout** (Nt's own, documented in `doc/installer.h`): `ntinstallerbase`, then the payload (an `ntrcc` binary
resource with config.xml, the metadata, scripts, translations; then the component archives of an offline installer),
then a fixed-size trailer with offsets, sizes, a SHA-256 of the payload and a magic number. The maintenance tool is the
same stub with the payload in `maintenancetool.dat` beside it, so the stub can be replaced by an update.

**Elevation.** Operations run in the installer process until one needs rights it lacks (`installer.gainAdminRights()`,
an operation marked `admin`, a target directory that is not writable). Then the stub starts itself as a helper through
`pkexec` (Linux) or `ShellExecute "runas"` (Windows), and the two talk over a `QLocalSocket` in a directory with mode
0700, authenticated with a random key passed on the helper's standard input. The helper does only the listed
operations (file operations, `Execute`, settings); it does not run scripts. The helper checks the peer's user id.

## Archives

Qt IFW's default is 7z; since 4.1 its tools also take `--archive-format` `zip`, `tar.gz`, `tar.bz2` and `tar.xz`.

- Milestone 1 writes and reads **`tar.gz`** and **`zip`** with the zlib Nt already links, and **`tar.zst`** as an Nt
  extension. The code is an internal `QInstaller` archive class with a streaming interface (extract while downloading,
  report progress per file, keep permissions, symlinks and modification times).
- **`tar.xz`** with the system `liblzma` (0BSD) when it is found, as zlib is today.
- **7z** is the one that decides whether Nt can read a repository made by Qt's `repogen` with default settings. It
  needs the LZMA SDK (public domain) in `third_party/`, as SQLite is, or an own LZMA2 decoder. **This needs the user's
  approval** and is milestone 6; nothing before it depends on it. Until then `ntbinarycreator` and `ntrepogen` default
  to `tar.xz` (or `tar.gz` without liblzma) and refuse `--archive-format 7z` with a message.

## Milestones

Each ends with `./check.sh` passing, ndoc comments with `\differences` on the public classes, and tests.

1. **Engine, offline, headless (Linux).** `Settings`, the package.xml reader, the component model, archives
   (`tar.gz`, `zip`, `tar.xz`), the operations that need no desktop (`Copy`, `Move`, `SimpleMoveFile`, `Delete`,
   `Mkdir`, `Rmdir`, `AppendFile`, `PrependFile`, `Replace`, `LineReplace`, `Execute`, `Extract`, `CreateLink`,
   `CopyDirectory`, `ConsumeOutput`, `Settings`, `License`, `MinimumProgress`) with undo, `BinaryContent`,
   `ntarchivegen`, `ntbinarycreator --offline-only`, `ntinstallerbase install|list|search --root ... --accept-licenses
   --confirm-command`, `components.xml`, the maintenance tool and `remove`/`purge`. Test: build an installer from
   `tests/installer/`, install into a `QTemporaryDir`, compare the tree, remove, check that it is gone and that a
   failed operation rolls back.
2. **Scripting.** `ScriptEngine` on `QJSEngine`: component scripts (`Component.prototype.createOperations`,
   `component.addOperation()`, `addElevatedOperation()`, `loaded`, `installer.value()/setValue()`, the predefined
   variables `@TargetDir@`, `@HomeDir@`, `@ApplicationsDir@`, ...), control scripts and `--script`, `systemInfo`,
   `installer.execute()`, `qsTr()` with the package's `.qm` files. Test: the documented examples of Qt IFW, written again
   from their description, run with the same result. Anything `QJSEngine` lacks is fixed in Nt Qml, not worked around.
3. **Online.** `ntrepogen` (also `--update`), `Updates.xml`, `<RemoteRepositories>`, repository categories, metadata
   and archive download with resume, SHA-1 check, retry and mirrors, `<RepositoryUpdate>` (add, remove, replace),
   `check-updates`, `update`, `create-offline`, `network.xml`, `QNetworkProxy`. Test: a repository served by
   `QHttpServer` on 127.0.0.1; install version 1, publish version 2, update, add a component, remove one.
4. **GUI.** `QUiLoader` (`NtUiTools`) first, then `PackageManagerGui` and the pages, `gui.pageById()`,
   `gui.currentPageWidget()`, `gui.clickButton()`, `installer.addWizardPage()`/`addWizardPageItem()`,
   `<UserInterfaces>`, the settings dialog, the styling of config.xml, the maintenance tool's introduction page
   (add or remove, update, remove all). Test: control scripts drive the whole wizard on the offscreen platform; pictures
   of each page beside Qt IFW's, Fusion in both, as AGENTS.md asks for Fusion (the wizard is a `QWizard`, so a
   difference is a `QWizard` bug).
5. **Linux desktop and elevation.** `CreateDesktopEntry`, `InstallIcons`, `RegisterFileType` (the XDG files and
   tools), `EnvironmentVariable`, `GlobalConfig`, the `pkexec` helper, the static build of the stub (missing item 4),
   `nt6-installer-framework` in deb, rpm and pacman, `doc/installer.h` and a tutorial. An example in
   nt6-examples. At this point Nt can ship a Linux installer of itself.
6. **7z** (after approval, see "Archives"), then a cross test with Qt IFW where it is installed: Nt installs from a
   repository made by Qt's `repogen`, Qt's installer installs from one made by `ntrepogen`.
7. **Windows.** Depends on the Windows port growing Nt Network and `QProcess`. Then `CreateShortcut`, the registry
   uninstall entry, `RegisterFileType` and `EnvironmentVariable` on the registry, UAC, a stub with an icon, version
   resource and manifest, the maintenance tool replacing and deleting itself, Authenticode signing left to the user's
   `signtool` step. Tested under Wine and on Windows, as the rest of the port is; `doc/windows.h` then gets its installer.
   The order of the work is in "Windows installer" below.
8. **macOS**, when Nt has a macOS port: the `.app` bundle of the installer, `.dmg` creation, `sign` options.

## Windows installer

Planned 2026-12-10, after the Windows port ran on Windows itself and not only under Wine. Aim: an offline
`nt6-<version>-Windows.exe` on the downloads page beside the Linux `.run`, with the same wizard (Fluent style by
default there), that installs the MinGW-w64 build of Nt for one user without UAC. The online parts (milestone 3)
stay Linux-only until Nt Network is in the Windows build.

1. **Installer base for Windows (offline).** Cross build `ntinstallerbase`, `ntbinarycreator` and
   `ntarchivegen` with `cmake/nt-mingw-w64.toolchain.cmake`. What differs goes into `src/windows/`:
   - the stub reads the payload appended to its own `.exe`;
   - paths use `\`, there are no POSIX permission bits, and `CreateLink` makes a copy where no symlink privilege
     is held;
   - the maintenance tool cannot delete itself while it runs: it copies itself to `%TEMP%`, runs from there,
     and the copy is removed with `MoveFileExW(..., MOVEFILE_DELAY_UNTIL_REBOOT)`;
   - `Execute` waits on `QProcess` once the port has it; until then the installer of Nt uses no `Execute`.

   Test: `tests/windows` gains an installer test (build a two-component installer, install, remove), run under
   Wine and on Windows.
2. **Windows payload from CPack.** A second CPack IFW configuration for the MinGW build:
   - `CPACK_IFW_INSTALLERBASE_EXECUTABLE` is the Windows `ntinstallerbase.exe`, and the host `ntbinarycreator`
     joins it to the payload (`--template`);
   - the payload is the static `.a` libraries, the headers, the CMake package, and `ntmoc.exe`, `ntrcc.exe` and
     `ndoc.exe` cross built for Windows;
   - the components are the libraries the Windows port has, with the same groups as on Linux;
   - the default target is `@HomeDir@/Nt/<version>`, as on Linux.

   Check: a hello world builds with MinGW-w64 against the install on Windows.
3. **Desktop integration, per user.** These need no administrator:
   - a Start menu entry for the maintenance tool (`CreateShortcut` with `IShellLink`);
   - the uninstall entry under `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall`;
   - `EnvironmentVariable` in `HKCU\Environment`, so `CMAKE_PREFIX_PATH` can point at the install;
   - an icon, a version resource and an `asInvoker` manifest for the stub.
4. **CI.** `installer.yml` gains a Windows job:
   - cross build on Ubuntu with MinGW-w64, and an unattended install under Wine;
   - then a `windows-latest` job downloads the `.exe`, installs headless (`--root ... --accept-licenses
     --confirm-command install`), and builds and runs a test program with the runner's MinGW-w64;
   - `slsa.yml` attaches the `.exe` and hashes it with the rest;
   - `docs.yml` passes it to `docs-site.sh`, whose `--installer` then takes one file per platform, and the
     "Coming soon" block of `site/downloads.html` becomes the download.
5. **Signing.** Unsigned at first: SmartScreen warns on the first runs, and the downloads page says so. An
   Authenticode certificate is the user's decision (cost, who holds the key); when there is one, a `signtool` step
   in CI with the key in a secret, as `APT_SIGNING_KEY` is kept.

Later, outside this plan: an MSVC build (the port is MinGW only), and a machine-wide install with UAC (milestone 7's
elevation).

## Nt-only additions (after milestone 3, each off by default)

- A SHA-256 beside every SHA-1 in `Updates.xml` (extra element, ignored by Qt's installer), checked when present.
- Signed repositories: a detached signature of `Updates.xml` checked against a key in config.xml. Qt IFW relies on
  HTTPS and SHA-1 alone; with the SHA-256 above a signed `Updates.xml` covers every archive.

## Risks

- **`QJSEngine` coverage.** Real installer scripts are ES5-style with a few ES6 features; the interpreter is Nt's own,
  so milestone 2 starts by running a set of public installer scripts' constructs through it.
- **The static stub** decides the size and the reach of every installer; if xcb cannot be linked statically the stub
  falls back to `dlopen` and to the headless mode with a clear message.
- **Undocumented behaviour** (dependency resolution corner cases, the order of operations, what the maintenance tool
  does with a changed `<Replaces>`): settled by running Qt IFW's tools and recording the result in the tests.
- **Scope.** Qt IFW is large; milestones 1 to 3 give a usable headless product and are the part to do first.

## Status (2026-12-10)

Milestone 1 is written: the library `NtInstaller` (`include/QtInstaller/`, `src/installer/`: `Settings`, `Operation` and the
18 operations, `Component`, `PackageManagerCore`), the tools `ntinstallerbase`, `ntbinarycreator` and `ntarchivegen`,
the page `doc/installer.h` and `tests/test_installer.cpp`, which builds installers and runs them.

Decided on the way:

* The payload is a table of named segments, not an `ntrcc` resource: `config/...`, `metadata/Updates.xml`,
  `metadata/<package>/<meta file>`, `archives/<package>/<version><archive>`. Each segment has its own SHA-256, checked
  when it is read, and the trailer has one of the table (`src/installer/binarycontent_p.h`). Hashing the whole payload at
  every start would read gigabytes.
* The packages of an installer are listed as an `Updates.xml`, the format of a repository, so that milestone 3 reads
  packages the same way from both.
* `tar.zst` is written and read too. `tar.bz2` is not (no bzip2 in Nt).
* The headers keep Qt IFW's file names (`packagemanagercore.h`, `component.h`), so `nt_moc_library()` takes
  `NT_MOC_HEADER_GLOB` for headers that do not start with `q`.
* A file that an operation replaced or deleted comes back when the installation fails, not when the component is removed
  later: the copies live in a temporary directory of the run.
* Removing an installation removes the target directory only when it is empty (and the empty directories the installer
  made above it); `purge` removes it whole. What Qt does with a non-empty directory has to be looked at with its tools.
* `QFile::copy()` did not keep the permissions of the file, which Qt does; fixed in Nt Core with this work.

Left of milestone 1: `ntdevtool`. The installer program is not static yet (milestone 5), and the module is in the
development package, not in a package of its own.

Also written (2026-12-10), ahead of milestone 4: the wizard, `NtInstallerGui` (`QInstaller::PackageManagerGui` and
`PackageManagerPage`, `include/QtInstallerGui/`, `src/installergui/`, `tests/test_installer_gui.cpp`), which
`ntinstallerbase` opens when it is started without a command on a desktop. Its default look follows the dark Qt online
installer in Nt's colours: pine ground with a neon glow from the lower left, the steps at the left (done and current
white, the rest neon), the page title large at the top, the `<Logo>` at the top right, outlined buttons. Forced
components are greyed through the palette, not a style sheet: Nt's style sheets have no `::item:disabled` yet.

Nt's own installer is made with CPack (`cmake/NtPackaging.cmake`, target `installer`): the IFW generator, pointed at
`ntbinarycreator` and `ntinstallerbase`. For that the install components are now one per library (`Nt<Module>`, with
`Nt6<Module>Targets.cmake`, read by `Nt6Config.cmake` if present, in dependency order), one per tool (`Tool_<name>`:
component names ignore case, and `ntcast` would be `NtCast`) and `Base`. The groups `Development` and `Tools` make
`libnt6-dev` and `nt6-tools` as before. For IFW only (`build/NtCPackProject.cmake`, the `CPACK_PROJECT_CONFIG_FILE`)
the libraries are sorted into kinds under "Nt <version>", the tools are virtual and depend on by their library
(ntmoc, ntrcc, ndoc → Core; ntprotobufgen → Protobuf; the installer tools → Installer; ntgltfview → Gltf), and
`ntcast` and `ntdisplayemu` are left out. CMake 4.2's IFW generator crashes when a component outside any group
depends on one in a group, so the icon libraries get their dependencies only there.
