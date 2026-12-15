# Nt for VS Code

A set of VS Code extensions for writing, building, running and debugging Nt applications. They work like the Qt
Extension for VS Code (doc.qt.io/vscodeext, source github.com/qt-labs/vscodeext). The extensions live in a new
repository, **open-nt/nt6-vscode**, next to nt6-examples.

Written 2026-12-10. Milestone 0 has started: `ntpaths` is written and the extension repository is scaffolded
locally (see "Status" at the end).

## How Qt does it (the reference)

Qt's extension is an extension pack. Each part is a separate Marketplace extension from `theqtcompany`, and they
share an npm package. The notes below describe version 1.19 on the dev branch (1.16.0 was the last release with a
blog post, 2026-08-31).

| Qt extension | What it does |
| --- | --- |
| `qt-lib` (npm package, not an extension) | Shared code: logging, XML, settings and telemetry. Every extension depends on it as `file:../qt-lib`. |
| `qt-core` | Finds Qt installations: it checks the default install root on start, and also offers `Qt: Register Qt installation` and `Register Qt (qtpaths or qmake)` (setting `qt-core.additionalQtPaths`). It also has documentation search (Ctrl+F1 on the word under the cursor), the Welcome page, the Examples and Courses browsers, and the new-project wizard (presets, then a CMake kit). Languages: `.qrc` with its own custom editor, `.qss`, `.qdoc*`, `.ts`, `.ui`. `.ui` opens through a custom editor that launches Qt Widgets Designer. Other parts: open a file in Linguist, and the profiler trace viewer (`.qtd`, `.qzt`). |
| `qt-cpp` | Writes one CMake Tools kit per Qt version into `.vscode/cmake-kits.json` and rescans when VS Code starts. It depends on `qt-core` and `ms-vscode.cmake-tools`. It supplies launch snippets for `cppdbg` with gdb or lldb, `cppvsdbg`, and Chrome for WebAssembly. Those snippets use command variables: `${command:qt-cpp.qtDir}`, `qt-cpp.natvis`, `qt-cpp.QT_QPA_PLATFORM_PLUGIN_PATH`, `qt-cpp.QML_IMPORT_PATH` and `qt-cpp.minGWgdb`. Natvis files from a `debugging_helpers` submodule show Qt types in the debugger. It has a `Qt` task type and a grammar injection into C++ for Qt keywords. |
| `qt-qml` | QML and `qmldir` grammars, and an LSP client for `qmlls`. Qt 6.8 or later is needed; the extension downloads qmlls or uses `qmlls.customExePath`. It runs qmllint, provides a `qml` debug adapter (launch and attach, `-qmljsdebugger=`), QML live preview and the QML profiler. |
| `qt-ui` | Deprecated. Its features moved into `qt-core`. |
| `qt-python`, `qt-csharp` | PySide and C#. Not relevant to Nt. |
| Packs | All, C++, WebAssembly and Python. |

Other details:

- Every extension sets `untrustedWorkspaces: false`. The extensions need VS Code 1.94 or later.
- The extensions collect anonymous telemetry.
- The extensions are licensed under LGPL-3.0 or Qt Commercial.
- The repository has no npm workspaces. Root scripts run `npm ci` in each package.
- The build uses esbuild, with mocha and `@vscode/test-electron`. A tmgrammar test checks the grammars and natvis
  golden files check the visualizers.

## What we copy and what we leave out

**Copy:**

- The split into one base extension, the language extensions that depend on it, and a pack. The base extension
  owns installations and exports an API to the others.
- Kits made for CMake Tools rather than a build system of our own.
- Launch snippets that call commands to get paths, so `launch.json` never has an absolute path in it.
- `.ui` files open in the designer through a custom editor.
- Documentation search on the word under the cursor.

**Leave out:**

- Telemetry. Nt sends nothing.
- Downloading binaries at run time. qmlls is downloaded this way; Nt's tools come from the user's Nt installation.
- Per-package `npm ci` scripts. We use npm workspaces instead.
- Python and C#.
- Separate extensions with one feature each. `qt-ui` shows where that ends: it was merged back into `qt-core`.

**Clean-room.** Qt's extension is LGPL-3.0. Nt takes its behaviour from Qt's public documentation and package
manifests, as AGENTS.md requires for the libraries. No TypeScript, grammars, natvis files or icons are copied. The
grammars and visualizers are written from scratch, and they could not be reused anyway: Nt's types have their own
memory layout, so Qt's natvis would show wrong values.

## The extension set

The publisher is `open-nt`. Each extension is published to the VS Code Marketplace and to Open VSX (for VSCodium
and the other forks). Everything is MIT licensed.

| Extension | Depends on | What it covers |
| --- | --- | --- |
| `nt-lib` (npm package in the repository) | | Shared code: reading `ntpaths`, the installation model, process running, logging and test helpers |
| `open-nt.nt-core` | | Installations, documentation, Nt Designer, Linguist files, `.qrc`, `.qss`, ndoc comments, new project, examples |
| `open-nt.nt-cpp` | `nt-core`, `ms-vscode.cmake-tools` | Kits, build tasks, ntmoc problem matcher, launch and debug, pretty printers |
| `open-nt.nt-qml` | `nt-core` | QML grammar, the Nt QML language server, preview |
| `open-nt.nt-targets` | `nt-cpp` | Android, Web, Windows cross builds and Zephyr: kits, deployment, run and debug |
| `open-nt.nt` (pack) | | All of the above |

Targets get their own extension rather than living in `nt-cpp`. Most users build only for the desktop and should
not be asked to configure the NDK, Emscripten or west. The target extension is also the one part that Qt's
extension has no counterpart for.

### nt-core

**Installations.** Each installation is described by one `ntpaths` query (see "Nt-side work"). The extension looks
for installations in these places, in this order:

1. the `nt.installations` setting
2. `Nt6_DIR` and `CMAKE_PREFIX_PATH` in the environment
3. `/usr/local`, `/usr` and `~/.local`
4. the folder of the Nt installer (`QtInstaller`)
5. the Windows kit folders

The first time it finds an installation it shows a notification: "Use Nt 6.2.1 at /usr/local?". The command
`Nt: Register Installation` takes an `ntpaths` binary or a prefix. A status bar item shows the active installation
and its version. When `ntpaths` is missing (Nt older than this plan), the extension falls back to parsing
`lib/cmake/Nt6/Nt6ConfigVersion.cmake`. The other extensions use the installation API that `nt-core` exports
(`getInstallations()`, `onDidChangeInstallations`, `toolPath(name)`).

**Documentation.**

- `Nt: Search Documentation` and Ctrl+F1 on the word under the cursor. The index is the ndoc output of the active
  version. It comes from `share/doc/nt6` when the docs are installed, or from `https://open-nt.org/<version>/`
  otherwise, chosen with `versions.json`.
- Pages open in a webview, or in the browser when `nt.docs.external` is set.
- Hover links on Qt class names in C++ point to the Nt page. They also mention `\differences` when the class has
  some, which users porting from Qt need.

**Files.**

| File | Support |
| --- | --- |
| `.ui` | Custom editor "Nt Designer launcher": opens `ntdesigner` from the installation. A Designer that is not Nt's can be set with `nt.designer.path`. A text grammar is also provided. |
| `.ts` | Grammar and an outline (contexts and messages). The command `Nt: Release Translations` runs `ntlrelease`. Opening the files in Nt Linguist will wait for the Linguist plan's later milestones. |
| `.qrc` | Grammar, plus checks on the paths and links to them. A visual editor comes later. |
| `.qss` | Grammar, plus completion of the selectors and properties that Nt's style sheets support. |
| `.nsb` (ntsb) | Read-only view of the shader variants |
| `.glb` / `.gltf` | Open in `ntgltfview` |

**ndoc.** An injection grammar highlights `\a`, `\c`, `\sa`, `\l`, `\differences` and the other commands inside
`/*! */` comments. A snippet adds the class block, including `\differences`. `Nt: Preview Documentation` runs
`ndoc` on the current file into a temporary folder and shows the page. This serves both Nt's own contributors and
users who document their code with ndoc.

**New project and examples.** The templates are the CMake projects of nt6-examples: widgets app, QML app, console,
Zephyr app and Android app. A Welcome page lists them. The wizard writes `CMakePresets.json`, `.vscode/settings.json`
and `launch.json`, as Qt's example browser does.

### nt-cpp

**Kits.** One kit per registered installation and host compiler, written to `.vscode/cmake-kits.json`. Each kit
sets `CMAKE_PREFIX_PATH` to the prefix and puts the tools folder on `PATH`. The kit list is updated when VS Code
starts; `nt.cpp.autoKits: false` turns that off. When a project has a `CMakePresets.json`, the extension does
nothing to its kits.

**Build.**

- A `nt` task type, with problem matchers for `ntmoc`, `ntuic`, `ntrcc` and `ndoc --strict`.
- A grammar injection for `Q_OBJECT`, `Q_PROPERTY`, `signals:`, `slots:` and `emit`.

**Launch.** Snippets cover:

- gdb with `cppdbg` on Linux and on MinGW
- lldb on macOS, for later
- a `cppvsdbg` variant only if Nt ever builds with MSVC

The snippets use `${command:nt-cpp.prefix}`, `${command:nt-cpp.prettyPrinters}`, `${command:nt-cpp.pluginPath}`
and `${command:nt-cpp.qmlImportPath}`. A "Run with style" picker sets `QT_STYLE_OVERRIDE` (Fusion, NtAdwaita,
Material, Fluent), because the default style on GNOME is not Fusion.

**Pretty printers.** These are gdb Python printers for the main types:

- strings: `QString`, `QByteArray`, `QChar`, `QLatin1String`
- containers: `QList`, `QVector`, `QHash`, `QMap`, `QSet`
- `QVariant`
- smart pointers: `QSharedPointer`, `QPointer`
- `QObject` (shows the class name from the meta-object and `objectName`)
- date and time: `QDate`, `QTime`, `QDateTime`
- `QUrl`, `QPoint`, `QSize`, `QRect`, `QColor`, `QJsonValue`

The printers are installed **with Nt** (in `share/nt6/gdb/`), not bundled in the extension. That keeps each version
of the printers with the memory layout it describes. The extension only finds them and adds
`-iex source <path>` to the setup commands. lldb formatters, and natvis for an MSVC build, come later in the same
place.

### nt-qml

- **Grammar.** QML and `qmldir` grammars written for Nt. The language id stays `qml`, so other QML tooling still
  sees the files as QML.
- **Language server.** The client starts `ntqmlls` from the active installation (see "Nt-side work"). The first
  version only reports diagnostics, using Nt's QML parser and type registry: unknown types, unknown properties and
  bad imports. Completion, hover and go to definition follow.
- **Preview.** `Nt: Preview QML` runs the file in a preview host (`ntqmlpreview`, a thin `QQmlEngine` host) and
  reloads it on save.
- **Not planned:** a QML debug adapter or profiler. Nt has no QML debugging protocol; that would need its own plan.

### nt-targets

**Android.**

- A kit made from the NDK and the Nt Android build (`nt-android.toolchain.cmake`).
- Build the APK with the Qt6-style flow in `NtAndroidApk.cmake`.
- Install and launch with `adb`.
- `logcat` filtered to the app, in an output channel.
- Native debugging with `lldb-server` comes later.

**Web.**

- An Emscripten kit (`emcmake`).
- `Nt: Serve` runs a local server with the COOP/COEP headers that threaded builds need.
- A Chrome debug snippet.

**Windows (cross build).**

- A MinGW kit from `nt-mingw-w64.toolchain.cmake`.
- Run under Wine for a quick check.
- Debug with gdb, with `-iex source` loading the printers for the Windows layout.

**Zephyr.**

- These are not CMake Tools kits. They are tasks and views on top of `west`:
  - a board picker (EVKB, mps2/an385, ...)
  - `west build` with `-DNT_ROOT`
  - `west flash` with linkserver
  - `Nt: Run in QEMU`, which uses the `zephyr/qemu` sample
- A serial monitor for `/dev/ttyACM*`, with the line ending and baud rate settings from the Zephyr memories.
- Debug uses `cortex-debug` if it is installed. It is not a dependency.

## Nt-side work (in this repository)

The extensions need four things from Nt. Each one is useful on its own, so it is planned here rather than in the
extension repository.

1. **`ntpaths`** (tool, `tools/ntpaths`). Prints JSON with the following fields: `version`, `prefix`, `bindir`,
   `libdir`, `cmakedir`, `plugindir`, `qmlimportdir`, `docdir`, the installed modules, the build target (host,
   android-arm64, wasm, mingw, zephyr) and the paths to the tools. It works like Qt's `qtpaths --query`, which
   should also be accepted for scripts written against Qt.
2. **gdb pretty printers** (`share/nt6/gdb/nt6printers.py`). Tests build a small program, run it under
   `gdb -batch` and compare the output with golden files. They run in `./check.sh` when gdb is present.
3. **`ntqmlls`**. An LSP server over stdio that uses `src/qml` (parser and `qqmltypes`). It starts with diagnostics
   only.
4. **`ntqmlpreview`**. A small `QQmlEngine` host that reloads the file when it changes.

Optional: install the ndoc HTML as `share/doc/nt6` in a `nt6-doc` package, so the documentation search works
offline.

## The repository

Layout of `open-nt/nt6-vscode`:

```
packages/nt-lib/          shared TypeScript, unit tested with vitest
extensions/nt-core/
extensions/nt-cpp/
extensions/nt-qml/
extensions/nt-targets/
extensions/nt/            the extension pack (manifest only)
grammars/test/            vscode-tmgrammar-test fixtures
test/fixtures/            tiny CMake projects for the integration tests
```

**Tooling.**

- npm workspaces, TypeScript in strict mode and esbuild (one bundle per extension).
- eslint and prettier.
- `@vscode/test-electron` for the integration tests. They run under xvfb against Nt installed from
  packages.open-nt.org.
- A `check.sh` that matches Nt's quality gate: lint, typecheck, unit tests, grammar tests, integration tests and
  `vsce package`.
- The MIT header and the issue-reference rule for to-do markers from AGENTS.md, adjusted for TypeScript.

**Versions.** The Marketplace accepts only `MAJOR.MINOR.PATCH`, so pre-releases cannot use the `-rc.N` spelling.
They are published with `vsce publish --pre-release` on odd minor versions, and releases on even ones. This
departs from Nt's version rules and should be written into the repository's AGENTS.md. Each extension states the
oldest Nt it supports. Without `ntpaths` it works in the reduced mode described under nt-core.

**CI.**

- GitHub Actions on Linux, plus a Windows job for the MinGW kit paths.
- Tagging a release publishes to the Marketplace and Open VSX. This needs the `VSCE_PAT` and `OVSX_PAT` secrets.

**Workspace trust.** Unlike Qt, the extensions support untrusted workspaces in a limited mode: grammars and the
documentation search still work, and anything that runs a tool is disabled.

## Living alongside Qt's extension

Users who port from Qt will often have both extensions installed. To keep them from conflicting:

- `nt-core` detects `theqtcompany.qt-core`.
- When it is present, `nt-core` registers its `.ui` custom editor at priority `option` instead of `default`.
- Kit names are prefixed with "Nt", so they never clash with Qt's kits in `cmake-kits.json`.
- For a project that calls `find_package(Qt6)`, the Nt kit sets `CMAKE_PREFIX_PATH` to Nt. On desktop, Nt installs
  `Qt6Config.cmake` only for Android, so such projects need either a `find_package(Nt6)` switch or the Qt6 shim
  installed on desktop too. See the open questions.

## Milestones

| # | Scope | Done when |
| --- | --- | --- |
| 0 | Repository, nt-lib, CI and publishing to Open VSX. In Nt: `ntpaths`. | An empty nt-core installs from Open VSX and shows the Nt version in the status bar |
| 1 | Installations, kits, build and the ntmoc matcher, gdb launch snippets | Open nt6-examples, pick the Nt kit, build, press F5 and stop at a breakpoint |
| 2 | gdb pretty printers (Nt side) and wiring them into the launch | Golden tests pass; `QString`, `QList<QString>` and `QVariant` show their values in VS Code |
| 3 | Designer launcher, `.ts`, `.qrc` and `.qss` support, ndoc highlighting and preview, documentation search | Ctrl+F1 on `QTimer` opens its Nt page; a `.ui` opens in ntdesigner |
| 4 | nt-targets: Android and Web | APK installed and running on the phone from VS Code; wasm build served and debugged in Chrome |
| 5 | nt-targets: Zephyr and the Windows cross build | `Nt: Run in QEMU` prints `Nt sample: PASS`; EVKB flashed from VS Code |
| 6 | nt-qml: grammar, `ntqmlls` diagnostics, preview | A typo in a QML property name is underlined |
| 7 | New project wizard, Welcome page, examples browser, the pack | A new widgets app is made, built and run from the Welcome page |

## Open questions (recommendations first)

- **Qt projects on the desktop.** Install the `Qt6Config.cmake` shim on every platform, not only on Android, so
  that a Qt project builds against an Nt kit unchanged. The alternative is a kit setting that adds a
  `-DQT_USE_NT=ON` convention. Recommended: the shim. It matches what Nt already does on Android and needs nothing
  in the user's project.
- **One repository or one per extension.** Recommended: one repository, as Qt does. The extensions share nt-lib
  and are released together.
- **Bundle the printers or install them with Nt.** Recommended: install with Nt, for the layout reasons above.
  Bundle a copy only as a fallback for Nt versions that predate the printers.
- **Name.** "Nt for VS Code", with the extensions named "Nt Core", "Nt C++", "Nt QML" and "Nt Targets".

## Status

- 2026-12-10: `ntpaths` (`tools/ntpaths`, page `doc/ntpaths.h`, tests `tests/test_ntpaths.cpp`). It has `--query`
  (qmake and json formats, Qt's property names plus `NT_VERSION` and `NT_INSTALL_CMAKE`), the QStandardPaths options
  of `qtpaths`, and `--describe`, the JSON object the extensions read (version, build, platform, arch, `relocated`,
  `paths`, `modules`, `tools`). An installation that was moved is found from the folder `ntpaths` runs in when that
  prefix holds `lib/cmake/Nt6/Nt6Config.cmake`. It is installed in the `Tool_ntpaths` component (`nt6-tools`).
  Cross builds install no `ntpaths`, so `nt-core` still needs the `Nt6ConfigVersion.cmake` fallback for Android,
  Web and Zephyr prefixes.
- 2026-12-11: the repository is scaffolded locally at `../nt6-vscode` (not on GitHub yet). It has npm workspaces,
  `nt-lib` (discovery: `ntpaths --describe`, then the CMake package; 13 vitest tests), `open-nt.nt-core` (status bar,
  Register / Select / Rescan / Show commands, settings `nt.installations` and `nt.activeInstallation`, which are
  restricted in untrusted workspaces, and API version 1 in `src/api.ts`), and the `open-nt.nt` pack. `./check.sh`
  covers prettier, eslint, tsc, vitest, the bundles and the `.vsix` files, and `--integration` runs the tests inside
  VS Code: 3 pass against the installed VS Code. `ci.yml` (Linux with Nt from packages.open-nt.org and xvfb, plus
  Windows) and `release.yml` (Marketplace and Open VSX, odd minor versions as pre-releases) are written but have not
  run.
- Left in milestone 0: create `open-nt/nt6-vscode` on GitHub and push; register the `open-nt` publisher on the
  Marketplace and the namespace on Open VSX, and add the `VSCE_PAT` and `OVSX_PAT` secrets; give the extensions an
  icon. The first release with `ntpaths` makes CI exercise the ntpaths path; until then it exercises the CMake
  fallback.
