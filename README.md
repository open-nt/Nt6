<p align="center"><img src="assets/nt-logo.svg" alt="Nt logo" width="160"></p>

<p align="center"><a href="https://open-nt.github.io/Nt6/"><img src="https://open-nt.github.io/Nt6/badges/version.svg" alt="Nt version"></a></p>

<p align="center">

[![Check](https://github.com/open-nt/Nt6/actions/workflows/check.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/check.yml)
[![Ubuntu 22.04](https://github.com/open-nt/Nt6/actions/workflows/ubuntu-22.04.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/ubuntu-22.04.yml)
[![Ubuntu 24.04](https://github.com/open-nt/Nt6/actions/workflows/ubuntu-24.04.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/ubuntu-24.04.yml)
[![Ubuntu 26.04](https://github.com/open-nt/Nt6/actions/workflows/ubuntu-26.04.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/ubuntu-26.04.yml)
[![Enterprise Linux 9](https://github.com/open-nt/Nt6/actions/workflows/el9.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/el9.yml)
[![Enterprise Linux 10](https://github.com/open-nt/Nt6/actions/workflows/el10.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/el10.yml)
[![Arch Linux](https://github.com/open-nt/Nt6/actions/workflows/arch.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/arch.yml)
[![Android](https://github.com/open-nt/Nt6/actions/workflows/android.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/android.yml)
[![WebAssembly](https://github.com/open-nt/Nt6/actions/workflows/wasm.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/wasm.yml)
[![Docs](https://github.com/open-nt/Nt6/actions/workflows/docs.yml/badge.svg?branch=main)](https://github.com/open-nt/Nt6/actions/workflows/docs.yml)
[![SLSA 3](https://slsa.dev/images/gh-badge-level3.svg)](https://slsa.dev)
[![Snap Store](https://snapcraft.io/open-nt6/badge.svg)](https://snapcraft.io/open-nt6)

</p>

<p align="left"><a href="https://snapcraft.io/open-nt6"><img src="https://snapcraft.io/en/dark/install.svg" alt="Get it from the Snap Store" height="40"></a></p>

# Nt ("Nut")

**Write Qt. Ship MIT.** Nt is a small, MIT-licensed, clean-room implementation of the Qt 6 API in C++17. It keeps Qt's class names and headers (`QObject`, `<QtCore/QTimer>`, `QHttpServer`), so code written for Qt compiles against Nt, and it links statically by default.

- **MIT, all the way down.** The libraries and the tools (`ntmoc`, `ntrcc`, `ntuic`, `ntprotobufgen`, `ntgrpcgen`, `ntrepc`, `ndoc`, `ntgltfview`, `ntdesigner`, `ntlinguist` and the Linguist tools) are MIT licensed, so you can link Nt statically into any program, open or closed. The exceptions are optional icon libraries that keep the licenses of their icons, each a package of its own that nothing else in Nt uses: [Nt Material Symbols](#material-symbols-not-mit) (Apache 2.0), Nt Brand Icons (CC0; the logos are trademarks of their owners), Nt Font Awesome (SIL OFL 1.1 and CC BY 4.0) and Nt Icon Packs (ISC, Apache 2.0, MIT and CC BY 4.0). Nt Flags draws flags that are in the public domain (Oman's is under the Open Government Licence - Oman), and about 240 Nt Icons follow Lucide's strokes (ISC); see `third_party/` and `assets/icons/NOTICE.md`.
- **Source compatible.** `#include <QTimer>`, `Q_OBJECT`, `signals:`, `connect()` and the `Qt6::` CMake targets work as they do in Qt.
- **Built module by module.** More than 50 modules, among them `Nt Core`, `Nt Network`, `Nt Serial Port`, `Nt SQL`, `Nt D-Bus`, `Nt Bluetooth` (classic and Low Energy), `Nt HTTP Server`, `Nt WebSockets`, `Nt GUI`, `Nt Widgets`, `Nt SVG`, `Nt PDF`, `Nt Charts`, `Nt OpenGL`, `Nt OpenGL Widgets`, `Nt Qml`, `Nt Quick`, `Nt Quick 3D`, `Nt Multimedia` (audio and cameras, in C++ and QML), `Nt Positioning`, `Nt Location` (geocoding, routing and maps, in C++ and QML), `Nt TextToSpeech`, `Nt Sensors`, `Nt Protobuf`, `Nt GRPC`, `Nt Remote Objects`, `Nt State Machine`, `Nt SCXML`, `Nt SerialBus` (CAN), `Nt Mqtt`, `Nt Cast`, `Nt ZeroConf` (DNS-SD), `Nt Installer`, `Nt Device` (watchdog and firmware updates), `Nt FM`, `Nt Concurrent`, `Nt XML` and `Nt Test`; [Status](#status) lists what each one has and what is missing.
- **Checked on every commit.** Tests run under AddressSanitizer, UBSan and ThreadSanitizer, and release packages carry SLSA level 3 provenance.

Nt is young: Core, Network, GUI and Widgets are partial. It is developed on Linux/POSIX first; [Android](#android), [Windows](#windows), [macOS](#macos), the web ([WebAssembly](https://open-nt.github.io/Nt6/nt-wasm.html), Core and GUI) and [Zephyr](#zephyr-embedded-headless), headless or on a board's display, are early ports. It is not affiliated with The Qt Company, and no Qt source code is used.

**[Documentation](https://open-nt.github.io/Nt6/)** · **[Install](https://open-nt.github.io/Nt6/install.html)** · **[Examples](https://open-nt.github.io/nt6-examples/)** · **[Contributing](CONTRIBUTING.md)** · **[Discussions](https://github.com/open-nt/Nt6/discussions)**

## Supported hardware

The same list, with each platform's guide, is on the [Supported Devices](https://open-nt.github.io/Nt6/supported-devices.html) page of the documentation.

| Hardware | Platform | Status |
|---|---|---|
| **NXP MIMXRT1170-EVKB** (i.MX RT1176, revision B; `mimxrt1170_evk/mimxrt1176/cm7`) | Zephyr 4.5 | Primary embedded target. Runs Nt GPIO (the user LEDs `led0`/`led1` and button `sw0`, any pin as `gpio9:3`) and Nt Multimedia audio: headphones and a headset microphone on its WM8962 codec through `QAudioHeadset` (bias, gain, impedance matching, microphone and button sensing). Nt Core and Nt Network build for it, Nt GUI and Nt Widgets build for it with NXP's RK055HDMIPI4MA0 MIPI panel and its touch screen (not yet run on the panel), and Nt Tsn runs on its ENET controller with gPTP, following ptp4l on a PC or acting as grandmaster. On a direct link a 1 ms `QTsnCycleTimer` wakes within 36 µs in 99.9% of cycles, and a talker loses no datagrams. The real-time thread keeps the schedule, because Zephyr's driver offloads none of 802.1Qbv, 802.1Qav or launch time, so `setLaunchTime()` is refused. The [`zephyr/tsn-probe`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/tsn-probe) sample lets Nt TSN Planner's Diagnostics tab test the board over the network. See [Zephyr](#zephyr-embedded-headless) and [Using Nt Tsn](https://open-nt.github.io/Nt6/nt-tsn.html). |
| NXP MIMXRT1170-EVK (revision A; `mimxrt1170_evk@A/mimxrt1176/cm7`) | Zephyr 4.5 | Nt Multimedia audio builds for its WM8960, untested, without `QAudioHeadset`. |
| Arm MPS2 AN385 in QEMU (`mps2/an385`) | Zephyr 4.5 | Runs the self-checking [`zephyr/qemu`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/qemu) sample, without audio, and the DTLS test (`tests/zephyr/dtls`): `QDtls` on Mbed TLS over the loopback interface. |
| Arm MPS3 AN547 in QEMU (`mps3/corstone300/an547`) | Zephyr 4.5 | Runs the self-checking GUI test (`tests/zephyr/gui`): widgets on a display held in RAM, touched, typed on and clicked through Zephyr's input subsystem. |
| **Generic Linux**: x86-64 and arm64 PCs and boards | Linux | All modules; audio through ALSA (and PipeWire or PulseAudio), cameras through Video4Linux2. Nt Tsn runs a gate schedule in software on any multi-queue network card, and in hardware on cards that offload it: Intel i210 (launch time, `TxTimeAssist`) and Intel i225 and i226 (the whole schedule, `FullOffload`). |
| **NXP i.MX 95** (Cortex-A55) | Linux | The arm64 packages. Nt Tsn uses gPTP and offloads `taprio` and `cbs` to the ENETC ports and the NETC switch (`FullOffload`). Its Cortex-M cores, under Zephyr, can run 802.1Qbv on the NETC switch's DSA ports (`CONFIG_NET_QBV`). See [Using Nt Tsn](https://open-nt.github.io/Nt6/nt-tsn.html). |
| **NVIDIA Jetson AGX Orin** | Linux (Ubuntu, arm64) | The arm64 packages and the snap. Nt Tsn uses gPTP on the MGBE (10GbE) port with linuxptp; its driver sets scheduled traffic through a private ioctl rather than tc, so Nt Tsn runs the schedule in software. |
| x86-64 Android emulator (Android 15) | Android (NDK r25 or r30, API 26 or newer) | Qt 6 Widgets, OpenGL ES, Vulkan (in software) and multi-touch apps run. See [Android](#android). |
| Motorola moto g04s (`arm64-v8a`, Mali-G57) | Android 14 (NDK r30) | Qt 6 Widgets, Qt Quick (on OpenGL ES), OpenGL ES and Vulkan apps run and survive the background; touch and fling scrolling, the on-screen keyboard, the clipboard and the `QJniObject` tests work, and applications follow the system's dark theme and display size as they change. Multi-touch and rotation have not been tried on it. |
| x86-64 Linux (MinGW-w64 cross build) | Windows 64-bit | The Core and platform tests, and Widgets programs with the Fluent style, run on Windows and under Wine 10. See [Windows](#windows). |

## Quick start

A web service in one file, `main.cpp`:

```cpp
#include <QtCore>
#include <QtHttpServer>
#include <QtNetwork>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);

    QHttpServer server;
    server.route("/hello/<arg>", [](const QString &name) { return QString("Hello, %1!\n").arg(name); });

    auto *tcp = new QTcpServer;
    if (!tcp->listen(QHostAddress::LocalHost, 8080) || !server.bind(tcp))
        return 1;
    return app.exec();
}
```

Its `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.18)
project(hello LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)

find_package(Nt6 6 REQUIRED)

add_executable(hello main.cpp)
target_link_libraries(hello PRIVATE Nt6::HttpServer)
```

Build it, run it and call it:

```sh
cmake -S . -B build && cmake --build build
./build/hello &
curl http://127.0.0.1:8080/hello/Nt      # Hello, Nt!
```

Classes with `Q_OBJECT` need one more line, `nt_enable_automoc(hello)`; see [ntmoc](#ntmoc-mit-moc-replacement).

### Install

| System | Command |
|---|---|
| Ubuntu 22.04, 24.04, 26.04 | add the signed [apt repository](https://open-nt.github.io/Nt6/install.html), then `sudo apt install libnt6-dev nt6-tools nt6-linguist nt6-designer` |
| Any Linux with snapd | `sudo snap install open-nt6` ([Snap Store](https://snapcraft.io/open-nt6); pass `-DCMAKE_PREFIX_PATH=/snap/open-nt6/current/usr` to CMake; the Markdown Viewer is `open-nt6.ntmarkdown`) |
| Enterprise Linux 9 and 10 | add the signed [dnf repository](https://open-nt.github.io/Nt6/install.html), then `sudo dnf install nt6-devel nt6-tools nt6-linguist nt6-designer` |
| Arch Linux | add the signed [pacman repository](https://open-nt.github.io/Nt6/install.html), then `sudo pacman -S nt6` |
| From source | `cmake -S . -B build && cmake --build build && sudo cmake --install build` |

Or use Nt without installing it: `add_subdirectory(Nt6)` in your project and link `Nt::HttpServer`.

### Widgets

Nt Widgets draws its own Fusion-like style, light and dark. This is [`hello_widgets`](https://github.com/open-nt/nt6-examples/blob/main/widgets/hello_widgets.cpp), one of every widget:

<p align="center"><img src="doc/images/hello-widgets-window.png" alt="The hello_widgets example, dark and light" width="720"></p>

### More examples

The example programs live in [nt6-examples](https://github.com/open-nt/nt6-examples), built with CMake against an installed Nt, the way your own project would be; the [Nt Examples](https://open-nt.github.io/Nt6/examples.html) page describes them.

| Example | Shows |
|---|---|
| [`hello`](https://github.com/open-nt/nt6-examples/tree/main/hello) | a standalone project that uses an installed Nt |
| [`signals`](https://github.com/open-nt/nt6-examples/tree/main/signals), [`moc`](https://github.com/open-nt/nt6-examples/tree/main/moc) | signals and slots, and `ntmoc` |
| [`httpserver`](https://github.com/open-nt/nt6-examples/blob/main/httpserver/hello_server.cpp) | routes, JSON, streaming, delayed answers and WebSockets on one port |
| [`websockets`](https://github.com/open-nt/nt6-examples/tree/main/websockets), [`dbus`](https://github.com/open-nt/nt6-examples/tree/main/dbus), [`serialport`](https://github.com/open-nt/nt6-examples/tree/main/serialport), [`sql`](https://github.com/open-nt/nt6-examples/tree/main/sql) | an echo server and client, a clock on the session bus, serial ports, an address book in SQLite |
| [`gui`](https://github.com/open-nt/nt6-examples/tree/main/gui), [`widgets`](https://github.com/open-nt/nt6-examples/tree/main/widgets), [`svg`](https://github.com/open-nt/nt6-examples/tree/main/svg), [`charts`](https://github.com/open-nt/nt6-examples/tree/main/charts), [`opengl`](https://github.com/open-nt/nt6-examples/tree/main/opengl), [`vulkan`](https://github.com/open-nt/nt6-examples/tree/main/vulkan) | a painted window, the widget gallery, SVG rendering, a live chart dashboard, a window rendered with OpenGL, a triangle ray traced with Vulkan |
| [`android`](https://github.com/open-nt/nt6-examples/tree/main/android), [`comms`](https://github.com/open-nt/nt6-examples/tree/main/comms) | Qt 6 projects packaged as Android APKs (widgets, OpenGL ES, Vulkan, multi-touch), and a console chat on the local network with Nt Comms that also builds for Android |
| [`fm`](https://github.com/open-nt/nt6-examples/tree/main/fm) | game sound effects synthesised with FM, chip music and the QML types: [`fmplay`](https://github.com/open-nt/nt6-examples/blob/main/fm/fmplay.cpp) and [`fmqml`](https://github.com/open-nt/nt6-examples/blob/main/fm/fmqml.cpp) |

## Contents

- [Status](#status): what each module implements, and what it does not yet
- [Nt Only](#nt-only): modules, functions and platforms that Qt does not have
- [Qt 6 modules and their Nt names](#qt-6-modules-and-their-nt-names)
- [ntmoc](#ntmoc-mit-moc-replacement), [ntrcc](#ntrcc-mit-rcc-replacement) and [NDoc](#ndoc-mit-documentation-generator): the tools
- [Build](#build) and [Packages](#packages)
- [Contributing](CONTRIBUTING.md), [Security](SECURITY.md) and the [Nt Brand Guide](https://open-nt.github.io/Nt6/brand.html) (artwork in [`assets/brand/`](assets/brand))

## Status

Qt Core has roughly 300 classes; Nt Core has about 180 of them, chosen first for what the other Nt modules need. **Nt Core is not complete.**

### Nt Core: implemented

| Area | Classes |
|---|---|
| Object model | `QObject` (parent/child, `connect`/`disconnect` for member slots, functors, context objects and `SIGNAL()`/`SLOT()` strings, `blockSignals`, `sender()`, `deleteLater()`, `destroyed`, `objectName`, `findChild(ren)`, timers, thread affinity), `QMetaObject::Connection`, `qobject_cast`, `Qt::ConnectionType` (`Auto`, `Direct`, `Queued`), `QFlags` (also from `QFlag` and initializer lists, with `QIncompatibleFlag`), `qOverload`, `QObjectCleanupHandler`, `QSignalMapper` |
| Meta-objects and variants | `QMetaObject` (generated by `ntmoc`; `invokeMethod()` by name, pointer to member function or functor), `QMetaMethod`, `QMetaProperty`, `QMetaEnum`, `QMetaClassInfo`, bindable properties (`QProperty`, `QObjectBindableProperty` with `Q_OBJECT_BINDABLE_PROPERTY()`, `QObjectComputedProperty`, `QBindable` through `BINDABLE` in `Q_PROPERTY` and `QMetaProperty::bindable()`, `QPropertyBinding`, `QPropertyChangeHandler`, `QPropertyNotifier`, update groups), `QMetaType`, `QVariant`, `QSequentialIterable`, `QAssociativeIterable`, `QMetaSequence`, `QMetaAssociation` and `QMetaContainer` (for any container with `begin()`, `end()` and `value_type`), `QTypeRevision`, `QPartialOrdering` |
| Events and loop | `QEvent`, `QTimerEvent`, `QDynamicPropertyChangeEvent`, `QEventLoop`, `QEventLoopLocker`, `QCoreApplication` (`exec`, `quit`, `postEvent`, `sendEvent`, `processEvents`, `aboutToQuit`, `qApp`), `QTimer` (incl. `singleShot`), `QSocketNotifier` (fd readiness via `poll()`) |
| Text and bytes | `QString` (UTF-16, `arg`, `split`, `number`, `toInt`/`toDouble`, UTF-8/Latin-1/UCS-4 conversion, Unicode normalization and full case mapping), `QChar` (Unicode 16 categories, scripts, bidi classes, joining types, mirroring and age), `QLatin1Char`, `QLatin1StringView`, `QStringView`, `QAnyStringView`, `QUtf8StringView`, `QStringConverter`/`QStringEncoder`/`QStringDecoder`, `QStringMatcher`, `QByteArrayMatcher`, `QStaticByteArrayMatcher`, `QLatin1StringMatcher`, `QStringTokenizer`, `QRegularExpression` (+ `QRegularExpressionMatch` and its iterator), `QLocale` (about thirty locales, no CLDR), `QCollator`, `QTextBoundaryFinder`, `QTranslator` (`.qm` files, with `tr()` and `QCoreApplication::installTranslator()`), `QByteArray` (hex, Base64, percent-encoding, number conversion), `QByteArrayView`, `QByteArrayList`, `QStringList`, `QTextStream` (UTF-8, UTF-16, UTF-32 and Latin-1, BOM detection) |
| Containers | `QList`/`QVector`, `QQueue`, `QStack`, `QMap`, `QMultiMap`, `QHash`, `QMultiHash`, `QSet`, `QVarLengthArray`, `QBitArray`, `QCache`, `QContiguousCache`, `QSpan`, `QKeyValueIterator` (with `asKeyValueRange()`), `qHash()`/`qHashRange()`/`qHashMulti()`, `QHashSeed`, the Java-style iterators (`QListIterator`, `QMutableListIterator`, `QMapIterator`, `QMutableMapIterator`, `QHashIterator`, `QSetIterator`, ...) |
| Smart pointers | `QPointer`, `QScopedPointer`, `QScopedArrayPointer`, `QSharedPointer`, `QWeakPointer`, `QEnableSharedFromThis`, `QSharedData`, `QSharedDataPointer`, `QExplicitlySharedDataPointer`, `QScopeGuard`, `QScopedValueRollback`, `QSignalBlocker` |
| Threads | `QThread` (per-thread event loops and queued signals across threads), `QThreadPool`, `QRunnable`, `QThreadStorage`, `QException`, `QAtomicInt`, `QAtomicInteger`, `QAtomicPointer`, `QAtomicScopedValueRollback`, `QMutex`, `QRecursiveMutex`, `QMutexLocker`, `QReadWriteLock` (recursive or not), `QReadLocker`, `QWriteLocker`, `QWaitCondition` (with `QMutex` or `QReadWriteLock`), `QSemaphore`, `QSemaphoreReleaser`; deadline and `std::chrono` overloads |
| Futures | `QFuture`/`QFuture<void>` (state, results, iteration, progress, `cancel`, `suspend`/`resume`, exceptions, `then`/`onCanceled`/`onFailed` with a launch policy, thread pool or context object, `cancelChain`), `QPromise`, `QFutureInterface`, `QFutureWatcher` (signals through the watcher's event loop, pending-results limit), `QFutureSynchronizer`, `QFutureIterator`, `QtFuture::makeReady*`/`makeExceptionalFuture`/`connect`/`whenAll`/`whenAny`, `QAbstractEventDispatcher` and `QAbstractEventDispatcherV2` (a handle onto the thread's dispatcher: timers, `wakeUp`, `interrupt`, `aboutToBlock`/`awake`; from `instance()`, `QThread::eventDispatcher()` or `QCoreApplication::eventDispatcher()`; or a subclass that runs the thread's events, installed with `QThread::setEventDispatcher()` or `QCoreApplication::setEventDispatcher()`), `QAbstractNativeEventFilter` (the events of the `xcb` platform, through `QCoreApplication::installNativeEventFilter()` or a dispatcher) |
| Time and diagnostics | `QElapsedTimer`, `QDeadlineTimer`, `QBasicTimer`, `QDate`, `QTime`, `QDateTime` (UTC, local time, fixed offsets and time zones), `QTimeZone` (the system's IANA database), `QCalendar` (Gregorian, Julian, Milanković, Jalali, Islamic civil), `QChronoTimer`, `QTimeLine`, `QEasingCurve`, `QDebug`, `QDebugStateSaver`, `qDebug()`/`qInfo()`/`qWarning()`/`qCritical()`/`qFatal()`, `qInstallMessageHandler`, `QMessageLogger`, `QLoggingCategory` |
| I/O and file system | `QIODevice` (with read transactions and read/write channels), `QIODeviceBase`, `QBuffer`, `QFileDevice`, `QFile` (permissions, file times, symbolic links), `QDataStream` (Qt's wire format, transactions), `QFileInfo`, `QDir`, `QDirIterator`, `QLockFile`, `QFileSystemWatcher` (inotify), `QSaveFile`, `QTemporaryFile`, `QTemporaryDir`, `QStandardPaths` (XDG), `QSettings` (INI), `QResource` (`:/` paths in `QFile`, `QFileInfo`, `QDir` and `QDirIterator`; resources compiled by `ntrcc`, compressed with Zstandard or zlib) |
| Processes and formats | `QProcess`, `QProcessEnvironment`, `QJsonValue`, `QJsonObject`, `QJsonArray`, `QJsonDocument`, `QMimeDatabase` and `QMimeType` (the freedesktop.org shared-mime-info database, or a built-in table of common types), `QCborValue`, `QCborArray`, `QCborMap`, `QCborStreamReader` and `QCborStreamWriter` (RFC 8949, incremental reading, the extended types, conversion to and from JSON and QVariant, diagnostic notation), `QXmlStreamReader` and `QXmlStreamWriter` (namespaces, entities of the internal DTD subset, incremental parsing, UTF-8/UTF-16/Latin-1) with `QXmlStreamAttributes` and the declaration classes |
| Animation | `QAbstractAnimation`, `QVariantAnimation` (key values, easing curves, `qRegisterAnimationInterpolator()`), `QPropertyAnimation`, `QPauseAnimation`, `QAnimationGroup`, `QSequentialAnimationGroup`, `QParallelAnimationGroup`; see also `QTimeLine` and `QEasingCurve` |
| Item models | `QAbstractItemModel` (with `multiData()`, `QModelRoleData` and `QModelRoleDataSpan`), `QAbstractListModel`, `QAbstractTableModel`, `QModelIndex`, `QPersistentModelIndex`, `QStringListModel`, `QItemSelectionModel`, `QItemSelection`, `QItemSelectionRange`, `QAbstractProxyModel`, `QIdentityProxyModel`, `QSortFilterProxyModel` (filtering, sorting, recursive filtering), `QTransposeProxyModel`, `QConcatenateTablesProxyModel`, `QRangeModel` (lists, tables of tuples, nested ranges, gadgets and QObjects, role maps, and trees through a row protocol), `QMimeData` |
| Geometry | `QPoint`/`QPointF`, `QSize`/`QSizeF`, `QRect`/`QRectF`, `QLine`/`QLineF`, `QMargins`/`QMarginsF` |
| Utilities | `QUrl` (`fromUserInput()`, internationalized host names in Punycode) and `QUrlQuery`, `QUuid`, `QVersionNumber`, `QRandomGenerator`, `QCryptographicHash` (MD4, MD5, SHA-1, SHA-2, SHA-3, Keccak, BLAKE2b, BLAKE2s), `QMessageAuthenticationCode`, `QCommandLineParser`, `QCommandLineOption`, `QSysInfo`, `QOperatingSystemVersion`, `QLibraryInfo`, `QLibrary`, `QPluginLoader` (`Q_PLUGIN_METADATA()` read by ntmoc, static plugins with `Q_IMPORT_PLUGIN()`, `QStaticPlugin`, `QFactoryInterface`), `QSharedMemory` and `QSystemSemaphore` (POSIX shared memory and named semaphores, with `QNativeIpcKey`), `QGlobalStatic`, `QApplicationStatic` (`Q_APPLICATION_STATIC()`), `qfloat16`, `QBEInteger`/`QLEInteger`, `QPermission` with `QCameraPermission`, `QMicrophonePermission`, `QBluetoothPermission`, `QLocationPermission`, `QContactsPermission` and `QCalendarPermission` (`QCoreApplication::checkPermission()`/`requestPermission()`; granted, as there are no permission prompts), `qYieldCpu()` |
| Global functions and macros | the environment (`qgetenv()`, `qputenv()`, `qEnvironmentVariable()` and the rest), `<QtMath>` (`qSin()`, `qDegreesToRadians()`, `qNextPowerOfTwo()`, `M_PI`), `<QtNumeric>` (`qIsNaN()`, `qInf()`, `qFloatDistance()`, `qAddOverflow()`), `<QtAlgorithms>` (`qPopulationCount()`, `qCountTrailingZeroBits()`), `qAsConst()`, `qExchange()`, `qDeleteAll()`, `qMakePair()`, `qToUnderlying()`, the C string functions (`qstrcmp()`, `qstricmp()`, `qstrncpy()`, ...), `qCompress()`/`qUncompress()` (with zlib), `qAppName()`, `qErrnoWarning()`, `qAddPostRoutine()` and `Q_COREAPP_STARTUP_FUNCTION()`, `Q_UNREACHABLE()`, `Q_ASSUME()`, `Q_ASSERT_X()`, `Q_CHECK_PTR()`, `Q_FALLTHROUGH()`, `Q_DISABLE_COPY_MOVE()`, `Q_DECLARE_INTERFACE()`, `Q_DECLARE_TYPEINFO()`, `Q_STATIC_LOGGING_CATEGORY()` and the `Q_DECL_*` keywords |

Known limits: `QDataStream` has no 64-bit container sizes; `QDir` name filters are case-insensitive; `QTimeZone` has no localized names (no CLDR/ICU). Each class's reference page lists how it differs from Qt.

### Nt Core: not implemented yet

- **System and misc:** Windows-only classes (`QWinEventNotifier` and the like)

### Nt Network: implemented

| Class | Notes |
|---|---|
| `QHostAddress` | IPv4/IPv6 parse and format, special addresses (`Any` is dual-stack), `isEqual` with conversion modes, loopback/multicast/link-local/global checks |
| `QAbstractSocket` | state machine, `connectToHost` (IP or name), `bind`, `disconnectFromHost` (flushes pending writes first), buffered async I/O through the event loop, `waitFor*` blocking API, read-buffer limit, socket options, `errorOccurred`, `stateChanged`, `hostFound` |
| `QTcpSocket` | client and accepted-connection sockets |
| `QTcpServer` | `listen`, `newConnection`, `nextPendingConnection`, `waitForNewConnection`, pause/resume accepting, pending-connection limit |
| `QUdpSocket` | `bind`, `writeDatagram`, `readDatagram`, `receiveDatagram`, connected mode, IPv4/IPv6 multicast join/leave |
| `QNetworkDatagram` | data, sender, destination, `makeReply` |
| `QHostInfo` | blocking `fromName`, asynchronous `lookupHost` (functor, with optional context object), `abortHostLookup`, local host and domain names |
| `QNetworkInterface`, `QNetworkAddressEntry` | list interfaces, flags, type, MTU, hardware address, addresses, netmask, broadcast (Linux) |
| `QNetworkInformation` | reachability and transport medium from the kernel's routing tables, with changes from its routing netlink socket (Linux, backend `netlink`); no captive portal or metered detection |
| `QSslSocket`, `QSslServer`, `QSslConfiguration`, `QSslCertificate`, `QSslKey`, `QSslCipher`, `QSslError` | TLS with the system's OpenSSL (built when OpenSSL 1.1.1 or newer is found, `-DNT_USE_OPENSSL=OFF` to leave it out), or with Mbed TLS 4 on Zephyr (`CONFIG_NT_TLS`); `https:` in `QNetworkAccessManager`; the ciphers of a connection restricted with `setCiphers()`, and key exchange groups and other OpenSSL settings with `setBackendConfigurationOption()`, where a restriction that cannot be applied fails the handshake |
| `QDtls`, `QDtlsClientVerifier` | DTLS 1.2 over `QUdpSocket` with the system's OpenSSL, or with Mbed TLS on Zephyr (`CONFIG_NT_DTLS`): client and server handshakes, the cookie exchange of RFC 6347 (stateless, in the verifier, or in a server-side `QDtls`), certificate verification with `ignoreVerificationErrors()`/`resumeHandshake()`, retransmission on `handshakeTimeout()`, an MTU hint, `close_notify`. No pre-shared keys |
| `QLocalSocket`, `QLocalServer` | Unix domain sockets: event-driven and `waitFor*` APIs, access options, stale-socket recovery |
| `QHttpHeaders` | ordered, case-insensitive header fields; names and values are validated, so CR/LF cannot be injected |
| `QNetworkAccessManager`, `QNetworkRequest`, `QNetworkReply`, `QAuthenticator` | HTTP/1.1 and HTTP/2 client (HTTP/2 over TLS when the server picks it in ALPN, or with `Http2DirectAttribute`, prior knowledge over `http`; HPACK written in-tree, `QHttp2Configuration`; `QHttp1Configuration` is stored): `GET`/`HEAD`/`POST`/`PUT`/`DELETE`/custom verbs, chunked and fixed-length bodies, redirects with policies, inactivity timeouts; Basic and Digest (MD5) authentication from the URL, from credentials that worked before, or from `authenticationRequired()`; known headers typed as in Qt (`QString`, `qint64`, `QUrl`, `QDateTime`, `QList<QNetworkCookie>`); a manager-wide redirect policy and auto-deleted replies; HTTP Strict Transport Security with `QHstsPolicy` (policies learned from `https` responses and given by the application, kept in memory) |
| `QPasswordDigestor` | keys derived from passwords with PBKDF1 and PBKDF2 (RFC 8018) |
| `QNetworkCookie`, `QNetworkCookieJar` | `Set-Cookie` parsing (RFC 6265 dates, `Max-Age`, `Domain`, `Path`, `Secure`, `HttpOnly`, `SameSite`), a jar that `QNetworkAccessManager` fills from responses and sends from, with host-only and domain cookies, path matching and secure-only cookies; no public suffix list |
| `QAbstractNetworkCache`, `QNetworkCacheMetaData`, `QNetworkDiskCache` | responses to `GET` stored on disk and reused while fresh (`max-age`, `Expires`, a heuristic from `Last-Modified`), revalidated with `If-None-Match`/`If-Modified-Since` and answered from the cache on `304`, the four `CacheLoadControl` modes, `no-store`, a size limit that removes the oldest entries |
| `QNetworkProxy`, `QNetworkProxyQuery`, `QNetworkProxyFactory` | `QNetworkAccessManager` through an HTTP proxy (requests forwarded, `https` tunnelled with `CONNECT`) or a SOCKS 5 proxy (RFC 1928, user name and password), Basic proxy authentication with `proxyAuthenticationRequired()`, per-manager and application factories, `systemProxyForQuery()` from `http_proxy`, `https_proxy`, `all_proxy` and `no_proxy`. Sockets themselves do not take a proxy |
| `QHttpMultiPart`, `QHttpPart` | MIME multipart bodies (`form-data`, `mixed`, `related`, `alternative`) from byte arrays and devices for `post()`, `put()` and custom verbs |
| `QDnsLookup` and its records | A, AAAA, CNAME, MX, NS, PTR, SRV, TXT and TLSA lookups with Nt's own DNS client: the servers and options of `/etc/resolv.conf` or a server of your own, TCP when an answer is truncated, DNS over TLS, MX and SRV records ordered as RFC 2782 asks, the authenticated-data bit |

Differences from Qt: `QAbstractSocket::connectToHost` resolves names synchronously, although `QNetworkAccessManager` and `QHostInfo::lookupHost` do not block; `QUdpSocket` does not report the destination address or hop limit of received datagrams.

### Nt Network: not implemented yet

`QSctpSocket`, proxies for `QAbstractSocket` and `QTcpServer`, the store of strict transport security policies on disk, `QRestAccessManager`, `QNetworkRequestFactory`, `QFormDataBuilder`, the `h2c` upgrade of HTTP/2, connection reuse and response compression.

### Nt SQL: implemented

Nt SQL gives access to SQL databases, with built-in drivers for SQLite (on the system's `libsqlite3`, or on the SQLite amalgamation that comes with Nt in `third_party/sqlite`, always on Android) and for PostgreSQL (on `libpq`, built when it is found).

| Class | Notes |
|---|---|
| `QSqlDatabase` | named connections that are found from anywhere, a default connection, `cloneDatabase()` for a connection per thread, transactions, `tables()`, `record()`, `primaryIndex()`, drivers of the application with `registerSqlDriver()` |
| `QSqlQuery` | statements with named (`:id`) and positional (`?`) placeholders, bound values that are never part of the SQL text, moving freely through the rows or forward-only, `execBatch()`, `lastInsertId()`, `finish()` |
| `QSqlError`, `QSqlRecord`, `QSqlField`, `QSqlIndex` | errors with the message and the code of the database; rows and columns as values |
| `QSqlDriver`, `QSqlResult`, `QSqlDriverCreator`, `QSqlDriverPlugin` | the interface for drivers, with the SQL generation that the table model uses; drivers from static plugins and from plugins in the `sqldrivers` directories of the library paths |
| `QSqlQueryModel`, `QSqlTableModel` | a read-only model of any `SELECT`; an editable model of one table with filter, sort order and the three edit strategies, which reads a row again after writing it instead of resetting |
| `QSqlRelationalTableModel`, `QSqlRelation` | foreign keys shown as a value of the row that they refer to, with inner or left joins |
| `QSQLITE` driver | files, `:memory:` and temporary databases; the connection options `QSQLITE_BUSY_TIMEOUT`, `QSQLITE_OPEN_READONLY`, `QSQLITE_OPEN_URI`, `QSQLITE_OPEN_NOFOLLOW`, `QSQLITE_ENABLE_SHARED_CACHE`, `QSQLITE_ENABLE_REGEXP`, `QSQLITE_NO_USE_EXTENDED_RESULT_CODES` and `QSQLITE_PASSPHRASE` (an encrypted database, SQLCipher 4 compatible, with SQLite3 Multiple Ciphers; `NT_SQLITE_CIPHER`); notifications when a table changes; the `sqlite3 *` and `sqlite3_stmt *` handles |
| `QPSQL` driver | PostgreSQL on libpq: the connection options of libpq (`sslmode`, `sslrootcert`, `connect_timeout`, `application_name` and so on), prepared statements with positional and named placeholders, `bytea`, `numeric` by the precision policy, dates and times, transactions, `lastInsertId()` from `RETURNING`, the `SQLSTATE` as the error code, `LISTEN`/`NOTIFY` notifications, `cancelQuery()`, the `PGconn *` handle |

Guide: [Using Nt SQL](https://open-nt.github.io/Nt6/nt-sql.html). The [`contacts`](https://github.com/open-nt/nt6-examples/blob/main/sql/contacts.cpp) example keeps an address book in an SQLite file.

Differences from Qt: SQLite and PostgreSQL are the only drivers that come with Nt (others come from driver plugins or `registerSqlDriver()`); `QPSQL` has no batch operations, multiple result sets or out parameters; no `QSqlRelationalDelegate`; `QSqlQuery` can be moved but not copied.

### Nt D-Bus: implemented

Nt D-Bus implements the D-Bus wire protocol itself (no libdbus) and works with `dbus-daemon`, `dbus-broker`, GDBus and sd-bus peers.

| Class | Notes |
|---|---|
| `QDBusConnection` | session, system and activation buses, named connections, peer-to-peer, blocking (`Block`, `BlockWithGui`), asynchronous and callback calls, `registerObject` with all export options and child objects, `registerVirtualObject`, `registerService`, signal connections with argument and signature matching; thread-safe, with one I/O thread for all connections |
| `QDBusAbstractAdaptor`, `QDBusContext`, `QDBusVirtualObject` | exported interfaces with automatic signal relay, delayed and error replies, objects that handle whole sub-trees; `Introspectable`, `Properties` and `Peer` are answered for every object |
| `QDBusAbstractInterface`, `QDBusInterface`, `QDBusConnectionInterface` | proxies with typed methods and relayed signals, remote properties, argument conversion from introspection data, the bus daemon's own interface |
| `QDBusMessage`, `QDBusArgument`, `QDBusMetaType`, `QDBusVariant`, `QDBusObjectPath`, `QDBusSignature`, `QDBusUnixFileDescriptor`, `QDBusError` | the full type system including structures, maps, variants and file-descriptor passing; custom types with `qDBusRegisterMetaType`; every received message is validated |
| `QDBusReply`, `QDBusPendingCall`, `QDBusPendingCallWatcher`, `QDBusPendingReply` | typed replies with signature checks; `QDBusPendingReply` is variadic |
| `QDBusServer`, `QDBusServiceWatcher` | a peer-to-peer server (`EXTERNAL`, optional `ANONYMOUS`), watching names including `org.example.*` wildcards |

Guide: [Using Nt D-Bus](https://open-nt.github.io/Nt6/nt-dbus.html). The [`dbus_clock`](https://github.com/open-nt/nt6-examples/blob/main/dbus/clock.cpp) example exports a clock on the session bus (`dbus_clock server`) and calls it (`dbus_clock client`).

Differences from Qt: only `unix:` addresses (no `tcp:`, `nonce-tcp:` or `autolaunch:`), and no `DBUS_COOKIE_SHA1` authentication; `QDBusInterface` has no meta-object built from introspection, so connect to remote signals with `QDBusConnection::connect()`; no `qdbusxml2cpp`, `qdbuscpp2xml`, `qdbus` or `qdbusviewer` tools.

### Nt Bluetooth: implemented

Nt Bluetooth has the API of Qt Bluetooth. On Linux it talks to BlueZ over Nt D-Bus and opens the kernel's Bluetooth sockets itself (no libbluetooth), with Bluetooth Classic and Low Energy in both roles; on Android it uses `android.bluetooth` through `NtActivity`, for Low Energy in the central role and RFCOMM client sockets (`QBluetoothSocket`).

| Class | Notes |
|---|---|
| `QBluetoothDeviceDiscoveryAgent` | Low Energy scans with a timeout, Bluetooth Classic scans on Linux, `deviceDiscovered` and `deviceUpdated` (signal strength), errors for Bluetooth off, no adapter and missing permissions; never turns Bluetooth on |
| `QLowEnergyController` | `createCentral`, connect and disconnect, service discovery, the ATT MTU, errors for unknown devices, pairing and lost connections; on Linux also `createPeripheral`, `addService`, `startAdvertising` and `stopAdvertising` (a GATT application and an advertisement registered with BlueZ) |
| `QLowEnergyService`, `QLowEnergyCharacteristic`, `QLowEnergyDescriptor` | detail discovery, reads, writes with and without response, notifications and indications through the client configuration descriptor, descriptor reads and writes; local services in the peripheral role |
| `QLowEnergyServiceData`, `QLowEnergyCharacteristicData`, `QLowEnergyDescriptorData`, `QLowEnergyAdvertisingData`, `QLowEnergyAdvertisingParameters`, `QLowEnergyConnectionParameters` | the descriptions of local services and advertisements |
| `QBluetoothSocket`, `QBluetoothServer` (Linux) | RFCOMM and L2CAP sockets on the kernel's `AF_BLUETOOTH` sockets, connecting by channel or by service UUID (through Nt's own SDP client), servers that register their service with BlueZ |
| `QBluetoothServiceDiscoveryAgent`, `QBluetoothServiceInfo` (Linux) | the services of nearby devices, read from their SDP records; records registered with BlueZ |
| `QBluetoothLocalDevice`, `QBluetoothHostInfo` (Linux) | the adapters, power, discoverability, pairing and connected devices |
| `QBluetoothDeviceInfo`, `QBluetoothAddress`, `QBluetoothUuid` | device details (class of device, manufacturer and service data), addresses, 16-, 32- and 128-bit UUIDs with the standard names of services, characteristics, descriptors and protocols |

Guide: [Using Nt Bluetooth](https://open-nt.github.io/Nt6/nt-bluetooth.html).

Differences from Qt: Bluetooth Classic, `QBluetoothLocalDevice` and the peripheral role are on Linux only; values are not read during service discovery; on Linux Nt adds the client configuration descriptor that BlueZ keeps to itself; BlueZ has no connection update and advertising takes no raw data.

### Nt HTTP Server: implemented

Nt HTTP Server is an HTTP/1.1 server for embedding in an application, on top of Nt Network.

| Class | Notes |
|---|---|
| `QHttpServer` | routes with typed path arguments (`/user/<arg>` → `int`, `QString`, `QByteArray`, `double`, `QUrl`, ...), method filters, context objects and member-function slots, after-request handlers, a missing handler |
| `QAbstractHttpServer` | serves any number of `QTcpServer`, `QSslServer` (HTTPS) and `QLocalServer` objects; persistent connections, pipelining, chunked request bodies, `Expect: 100-continue`; malformed or oversized requests are refused, and requests with both `Transfer-Encoding` and `Content-Length` are rejected |
| `QHttpServerRequest`, `QHttpServerResponse`, `QHttpServerResponder` | the request with its absolute URL, headers and body; responses from strings, JSON, bytes or files; writing through the responder, including chunked bodies with trailers, streaming a `QIODevice`, and answering later |
| `QHttpServerRouterRule` | the rule a route returns |
| `QHttpServerWebSocketUpgradeResponse` | WebSocket upgrades on the server's own port: verifiers accept, deny or pass each upgrade request, and accepted connections arrive through `newWebSocketConnection()` as `QWebSocket`s |

Guide: [Using Nt HTTP Server](https://open-nt.github.io/Nt6/nt-httpserver.html). The [`hello_server`](https://github.com/open-nt/nt6-examples/blob/main/httpserver/hello_server.cpp) example is a small web service with JSON, streaming and delayed answers.

```cpp
QHttpServer server;
server.route("/hello/<arg>", [](const QString &name) { return "Hello, " + name; });
auto *tcp = new QTcpServer;
tcp->listen(QHostAddress::Any, 8080);
server.bind(tcp);
```

Differences from Qt: no HTTP/2, no WebSocket upgrades on a `QLocalServer`, no `QHttpServerConfiguration` (rate limits, keep-alive timeout, address filters) and no idle timeout; no `router()`, custom rules or converters; handlers cannot return a `QFuture`; the request size limits are fixed (8 KiB request line, 64 KiB of header fields, 64 MiB body); `QHttpHeaders` takes `QByteArrayView` rather than `QAnyStringView` and knows the common header names only.

### Nt WebSockets: implemented

Nt WebSockets implements the WebSocket protocol (RFC 6455) itself, on top of Nt Network, and interoperates with browsers and other implementations (tested against Python's `websockets`).

| Class | Notes |
|---|---|
| `QWebSocket` | client (`ws:` and `wss:`) and server side; text and binary messages, frame-by-frame signals, fragmentation of large messages, ping/pong with round-trip time, the closing handshake with codes and reasons, size limits on incoming frames and messages, custom request headers, TLS settings |
| `QWebSocketServer` | `ws:` and `wss:` (`SecureMode`) servers; every opening handshake is checked (426 for other versions), handshake timeout, a limit on pending connections, `handleConnection()` for sockets accepted elsewhere |
| `QWebSocketCorsAuthenticator`, `QWebSocketHandshakeOptions`, `QMaskGenerator`, `QWebSocketProtocol` | origin checks, subprotocol negotiation, custom masking keys, versions and close codes |

Every frame from the peer is validated: masking, reserved bits and opcodes, control-frame rules, fragmentation, UTF-8 of text (also across frames) and close codes; a peer that breaks the protocol is sent the matching close code and disconnected. Nt HTTP Server can also accept upgrades on its own port.

Guide: [Using Nt WebSockets](https://open-nt.github.io/Nt6/nt-websockets.html). The [`websocket_echo`](https://github.com/open-nt/nt6-examples/blob/main/websockets/echo.cpp) example is an echo server (`websocket_echo server`) and a client for it (`websocket_echo client ws://127.0.0.1:1234 hello`).

```cpp
QWebSocket socket;
QObject::connect(&socket, &QWebSocket::connected, [&] { socket.sendTextMessage("hello"); });
QObject::connect(&socket, &QWebSocket::textMessageReceived, [](const QString &reply) { qDebug() << reply; });
socket.open(QUrl("ws://127.0.0.1:1234"));
```

Differences from Qt: no extensions (so no `permessage-deflate` compression), no proxies, only version 13 of the protocol, no timeout for a client's opening handshake, and frames are received whole before they are reported; incoming frames and messages are limited to 64 MiB by default (1 GiB at most).

```cpp
QTcpServer server;
server.listen(QHostAddress::LocalHost, 0);
QObject::connect(&server, &QTcpServer::newConnection, [&] {
    QTcpSocket *s = server.nextPendingConnection();
    QObject::connect(s, &QIODevice::readyRead, [s] { s->write(s->readAll().toUpper()); });
});
```

Header names match Qt: `#include <QObject>`, `#include <QtCore/QTimer>`, `#include <QtNetwork/QTcpSocket>`, `#include <QtCore/qobject.h>`.

### Nt GUI: implemented

Nt GUI is layered like Qt GUI: a `QGuiApplication` loads a platform integration (QPA), which creates the windows and delivers input. The platforms are `xcb` (X11, including XWayland), `android` (see [Android](#android)), `windows` (see [Windows](#windows)), `wasm` (a canvas in the browser; see [Nt on the web](https://open-nt.github.io/Nt6/nt-wasm.html)), `ssd1322` (an SSD1322 OLED display; see [Nt GUI](https://open-nt.github.io/Nt6/nt-gui.html)), `linuxfb`, `eglfs` and `wayland` (full screen on embedded Linux through the framebuffer or DRM/KMS with evdev touch and keys, or as a Wayland client; see [Nt GUI on Embedded Linux](https://open-nt.github.io/Nt6/nt-embedded-linux.html)) and `offscreen` (no display, for tests); pick one with `-platform` or `QT_QPA_PLATFORM`.

| Class | Notes |
|---|---|
| `QGuiApplication`, `QScreen` | platform selection, screens (`refreshRate()` and `grabWindow()` on Windows), focus window, keyboard modifiers and mouse buttons, `quitOnLastWindowClosed` |
| `QWindow`, `QBackingStore` | top-level windows: geometry, title, show/hide/close, expose, `requestUpdate`, mouse, wheel, key, focus, enter/leave, move, resize and close events |
| `QPaintDeviceWindow`, `QRasterWindow` | windows you paint on with `QPainter`, repainted from the event loop |
| `QPainter`, `QPaintDevice`, `QPaintEngine`, `QPainterStateGuard`, `QStaticText` | software raster engine, or OpenGL through Nt OpenGL: pen, brush, background, opacity, clipping, transformations, composition modes; rectangles, lines, points, ellipses, arcs, polygons, paths, images, tiled pixmaps, text and static text, with integer and floating-point coordinates, antialiased on request |
| `QPainterPath`, `QTransform`, `QPolygon`, `QPolygonF`, `QLinearGradient`, `QRadialGradient`, `QConicalGradient` | Bezier paths with both fill rules, affine transformations, gradients with spread modes; pens with caps, joins and dashes |
| `QVector2D`, `QVector3D`, `QVector4D`, `QQuaternion`, `QMatrix4x4` | 3D math in `float`: dot and cross products, normals, distances, `project()`/`unproject()`; axis-angle, Euler, `slerp()`; translate/rotate/scale, `perspective()`, `ortho()`, `frustum()`, `lookAt()`, inverse, column-major `data()` for OpenGL. No `QMatrix3x3` or `QGenericMatrix` |
| `QOpenGLContext`, `QOpenGLFunctions`, `QSurfaceFormat`, `QSurface`, `QOffscreenSurface` | OpenGL through EGL, loaded at run time: desktop OpenGL or OpenGL ES contexts, sharing, the OpenGL ES 2.0 functions, swap interval (vsync on or off), multisampling; windows of the `offscreen` platform render into framebuffer objects; on `eglfs` a full-screen window renders straight to the display through GBM, and on `wayland` frames are read back into shared memory |
| `QVulkanInstance`, `QVulkanFunctions`, `QVulkanDeviceFunctions`, `QVulkanWindow`, `QVulkanWindowRenderer` | Vulkan through the loader, opened at run time: layers, extensions and the API version (1.3 by default), the core 1.0 to 1.3 functions of an instance and a device, validation output through `qWarning()` with filters, `surfaceForWindow()` on `xcb` and `android`; a window with device and queue selection, swapchain, depth-stencil, default render pass, multisampling, per-frame synchronization, `grab()` and swapchain recreation on resize. The [`rtriangle`](https://github.com/open-nt/nt6-examples/blob/main/vulkan/rtriangle.cpp) example traces rays with `VK_KHR_ray_tracing_pipeline` (see [Using Nt Vulkan](https://open-nt.github.io/Nt6/nt-vulkan.html)); needs `vulkan/vulkan.h` to build, `QT_CONFIG(vulkan)` tells |
| `QRhi`, `QRhiSwapChain`, `QShader`, `QRhiGles2InitParams`, `QRhiVulkanInitParams` | the rendering hardware interface: buffers, textures, samplers, render buffers, render targets, graphics and compute pipelines, resource update batches and readbacks on the Null, Vulkan and OpenGLES2 (OpenGL ES 3.0+ or OpenGL 3.3+) backends; frames offscreen, or in a window through a swap chain on OpenGLES2 and Null; shaders as SPIR-V made by `ntsb`, or GLSL for OpenGL. See [Using Nt QRhi](https://open-nt.github.io/Nt6/nt-rhi.html) |
| `QFont`, `QFontMetrics` | families found with fontconfig, point or pixel size, weight, italic; metrics, also for a paint device's resolution; `elidedText()`, `drawText()` with alignment, word wrap and clipping, or a `QTextOption`; glyphs are anti-aliased by FreeType; a point is a point on devices of other resolutions, such as a `QPdfWriter`; Hebrew and Arabic in bidirectional order, and Arabic, the Indic scripts, Thai and other complex scripts shaped with HarfBuzz on Linux |
| `QPdfWriter`, `QPagedPaintDevice`, `QPageLayout`, `QPageSize` | PDF documents painted with `QPainter`, page by page: paths, pens with caps, joins and dashes, linear and radial gradients as shadings, images with alpha, opacity, clipping; text as glyph outlines (sharp at any zoom, not selectable); A, B and US page sizes, orientation, margins in any unit; title and creator; Flate compression with zlib |
| `QImage`, `QPixmap`, `QBitmap`, `QPixmapCache`, `QColor`, `QColorConstants`, `QRgb`, `QRgba64`, `QPen`, `QBrush`, `QRegion` | 32-bit images (`RGB32`, `ARGB32`, `ARGB32_Premultiplied`) with implicit sharing, loading and saving of PNG, JPEG, BMP, GIF (read, with animations through `QImageReader`), ICO, CUR, PBM/PGM/PPM, XBM and XPM files; mirroring, RGB swapping, inversion, transformation, masks (alpha, heuristic, from a color), texts, resolution and offset, one-bit data read as black and white; bitmaps as masks of pixmaps, a pixmap cache with a size limit; colors with `#rgb` and SVG names, as RGB, HSV, HSL, CMYK and 64-bit RGBA, and named constants; solid pens and brushes, rectangle-list regions |
| `QImageReader`, `QImageWriter`, `QMovie` | image files by signature, name or suffix, files of several images (frames of animated GIF and WebP, TIFF pages, icon sizes) with their delays and loop counts, and animations played by `QMovie`, also in a `QLabel` (`setMovie()`) |
| `QInputMethod`, `QInputMethodEvent`, `QInputMethodQueryEvent` | input methods: text that is composed before it is committed (preedit) in `QLineEdit`, `QPlainTextEdit` and `QTextEdit`, the queries a widget answers for the cursor, the surrounding text and its hints, and the on-screen keyboard shown and hidden for the widget with the focus; the input method is a module named by `QT_IM_MODULE`, as [Nt Virtual Keyboard](https://open-nt.github.io/Nt6/nt-virtualkeyboard.html) |
| `QUndoCommand`, `QUndoStack`, `QUndoGroup` | undo and redo: commands with children and merging, a stack with a clean state, macros, an undo limit and obsolete commands, undo and redo actions that follow it, and a group of stacks of which one is active |
| `QAction`, `QActionGroup`, `QKeySequence`, `QActionEvent` | what a user can do, shared by menus and shortcuts: text, check state, enabled and visible, a shortcut (a key with modifiers, from a string or a standard key), exclusive groups, and the events for widgets that show actions. No icons, and one key per sequence |
| `QMouseEvent`, `QWheelEvent`, `QKeyEvent`, `QFocusEvent`, `QEnterEvent`, `QPaintEvent`, `QExposeEvent`, `QResizeEvent`, `QMoveEvent`, `QShowEvent`, `QHideEvent`, `QCloseEvent`, `QTouchEvent`, `QTabletEvent`, `QNativeGestureEvent`, `QPointerEvent`, `QSinglePointEvent`, `QEventPoint`, `QInputDevice`, `QPointingDevice` | the event classes, with the `Qt::Key`, `Qt::MouseButton` and `Qt::KeyboardModifier` enums, and the devices they come from; pointer events have points with positions in the receiver, the scene and the screen, and grabbers; window state, status tip, file open, scroll, platform surface and application state events; touch input comes from the `android`, `linuxfb`, `eglfs` and `wayland` platforms, and the first finger is the mouse for what does not take touch events. No gesture classes, and the platforms report every event from the default pointer and keyboard |
| `QTextDocument`, `QTextLayout`, `QTextLine`, `QTextCharFormat`, `QTextBlockFormat`, `QTextOption` | rich text: a document of paragraphs with character and paragraph formats, read from and written as a subset of HTML (headings, bold/italic/underline, fonts, sizes, colors, links, lists, `pre`, rules, alignment and margins), laid out for a width and drawn with a painter; `anchorAt()` for the link at a point; line breaking, cursor positions and format ranges for one paragraph |
| `QAccessible`, `QAccessibleInterface`, `QAccessibleEvent`, `QAccessibleObject`, `QAccessibleWidget` | accessibility: a tree of interfaces with roles, names, states, relations and the text, value, action, selection and table interfaces, events for what changes, interfaces for the common widgets and for Qt Quick items with the `Accessible` attached type, and a bridge to AT-SPI 2 over D-Bus on Linux for Orca and other screen readers; no bridge yet on Windows, macOS, Android, the web or Zephyr ([guide](https://open-nt.github.io/Nt6/nt-accessibility.html)) |
| `QTextCursor`, `QTextDocumentFragment`, `QTextList`, `QTextTable`, `QTextTableCell` | editing rich text: a cursor that sets and merges character and paragraph formats, inserts text, HTML, Markdown, fragments, images, lists and tables, and moves by words, blocks, cells and rows; the cursors of a document follow its changes; undo and redo with edit blocks, `find()` for text and regular expressions, `clone()`; lists of numbered or bulleted items; table cells, and rows and columns inserted and removed |

Guides: [Using Nt GUI](https://open-nt.github.io/Nt6/nt-gui.html) and [Using Nt Vulkan](https://open-nt.github.io/Nt6/nt-vulkan.html). The [`hello_window`](https://github.com/open-nt/nt6-examples/blob/main/gui/hello_window.cpp) example paints a window and follows the mouse; [`rtriangle`](https://github.com/open-nt/nt6-examples/blob/main/vulkan/rtriangle.cpp) renders a turning triangle with hardware ray tracing in a `QVulkanWindow`, on an RTX, RDNA 2 or Arc GPU or Mesa's lavapipe in software.

Not implemented yet: `QVulkanWindow` on platforms other than `xcb` and `android` (the `offscreen` platform has `QVulkanInstance` for headless rendering and compute), text shaping where Nt is built without HarfBuzz (Zephyr, Android, Windows, macOS and the web, where lines are still in bidirectional order and Arabic takes its presentation forms), explicit bidirectional embeddings and isolates, merged table cells and frames other than tables in a `QTextDocument`, cursors made of pixmaps and themed cursors (`QCursor` has the standard shapes, from the cursor font of the X server), RandR multi-screen, and Wayland.

### Nt Widgets: implemented

Nt Widgets builds on Nt GUI. The widgets of a window are painted into the backing store of one native window, so only top-level widgets are `QWindow`s.

| Class | Notes |
|---|---|
| `QApplication` | the style, the default palette, top-level widgets, `activeWindow()`, `focusWidget()`, `closeAllWindows()` |
| `QWidget` | parent/child tree, windows with a parent (`Qt::Window`, `Qt::Dialog`, `Qt::Tool`) that the window manager keeps above it, application- and window-modal windows that block the input of the others, geometry and size limits, size hints and policies, show/hide/enable, palette and font inheritance, painting with `update()`/`repaint()`, mouse (grab, enter/leave, tracking), wheel, key and focus events with propagation to the parent, click and tab focus, `mapTo*()`, `childAt()`, `raise()`/`lower()`, layouts |
| `QLayout`, `QBoxLayout`, `QHBoxLayout`, `QVBoxLayout`, `QLayoutItem`, `QWidgetItem`, `QSpacerItem` | box layouts with stretch factors, spacing, margins, nested layouts, alignment across the box, reversed directions, stretches and spacers; laid out again from the event loop when a size hint changes |
| `QSizePolicy` | the Qt policies |
| `QLabel`, `QPushButton`, `QCheckBox`, `QRadioButton`, `QAbstractButton`, `QButtonGroup` | text with alignment and word wrap, rich text (HTML) with links (`linkActivated`, `linkHovered`); clicked/pressed/released/toggled, checkable and flat buttons, mouse and Space handling, default and auto-default buttons for Return; radio buttons that share a parent are exclusive, and the arrow keys move the choice; button groups with ids that make buttons exclusive across parents |
| `QLineEdit` | one line of text: typing, cursor and selection with keys and mouse, placeholder, password and no-echo modes, maximum length, read-only, `textChanged`/`textEdited`/`returnPressed`/`editingFinished` |
| `QAbstractSlider`, `QSlider`, `QProgressBar`, `QAbstractSpinBox`, `QSpinBox`, `QDoubleSpinBox` | a base class with the range, tracking, `triggerAction()` and inverted controls; a handle to drag (click for a page, keys, wheel, horizontal or vertical); a bar with a text format (`%p`, `%v`, `%m`); an integer or a floating-point number with decimals to type or step, with a prefix, a suffix, wrapping, a special value text, read-only and keyboard tracking |
| `QComboBox` | items to choose from a list that drops down inside the window, above or below the box; keys and wheel change the item without opening it |
| `QGroupBox`, `QTabWidget`, `QTabBar`, `QToolBox` | a titled frame, optionally with a check box that enables its children; pages with a row of tabs that can have close buttons, tool tips and be dragged into another order; a column of items of which one is open |
| `QDateTimeEdit`, `QDateEdit`, `QTimeEdit`, `QCalendarWidget` | dates and times in a display format of sections that the keys and buttons step, typed or picked from a calendar popup, within a range; a month calendar with week numbers, keys and a date range |
| `QCompleter`, `QKeySequenceEdit`, `QFontComboBox`, `QCommandLinkButton` | completion of a line edit from a list of words, in a popup or inline; a shortcut recorder; the fontconfig families in a combo box; a large flat button with a description |
| `QMdiArea`, `QMdiSubWindow` | sub-windows inside an area that the user moves by the title bar, resizes by the edges, minimizes, maximizes and closes; tiling, cascading, activation order, and a tabbed view |
| `QTextBrowser`, `QSplashScreen`, `QRubberBand`, `QFocusFrame`, `QWidgetAction` | a read-only viewer of text and HTML files with backward/forward history, search paths and links to click (`anchorClicked`, `highlighted`); a splash screen with a pixmap and messages that closes when the main window shows; a selection rectangle or line; a frame that follows a widget; actions that put a widget in a tool bar |
| `QGridLayout` | a grid of rows and columns with spans, stretch factors, minimum sizes, alignment and separate horizontal and vertical spacing; shares its algorithm with the box layouts, so the sizes match Qt's |
| `QFormLayout`, `QStackedLayout`, `QStackedWidget` | a form of labels and fields with the Fusion defaults (growing fields, labels on the left), wrapping of rows, row insertion and removal; pages of which one is shown, with `currentChanged`/`widgetRemoved` |
| `QFrame`, `QScrollBar`, `QAbstractScrollArea`, `QScrollArea` | box, panel, line and styled frames with a shadow; a scroll bar (handle, page click, wheel); a base class with a viewport, two scroll bars and margins; a scrolling view of a widget, resizable or not, with `ensureVisible()` |
| `QPlainTextEdit`, `QTextEdit` | plain text of many lines: typing, the arrow, Page, Home and End keys with words and Shift, mouse and double-click selection, wrapping or not, tab stops, undo and redo, read-only, a placeholder, `appendPlainText()` that follows the end of a log; a cursor that moves by characters, words, lines and blocks, selects and edits, with edit blocks. `QTextEdit::setHtml()` shows rich text (read-only: editing goes on with the plain text), `toHtml()` writes it. No clipboard yet |
| `QListWidget`, `QListWidgetItem`, `QAbstractItemView` | a list of text items with single, multi, extended (Control and Shift) and no selection, keys (arrows, Page, Home, End, Space, Return, type-ahead), sorting, colors, alignment, tool tips and scrolling; the base class has the selection mode and the alternating row colors that the table shares |
| `QTreeView`, `QAbstractItemView`, `QHeaderView` | a tree with columns for any `QAbstractItemModel`: expanding and collapsing with the mouse, the keys and from the program, a header whose sections are resized by dragging, row, item and column selection in all selection modes through a `QItemSelectionModel`, sorting by a click on the header (`setSortingEnabled()`), tool tips, lazy models (`fetchMore()`), `pressed`/`clicked`/`doubleClicked`/`activated` |
| `QStyledItemDelegate`, `QAbstractItemDelegate`, `QStyleOptionViewItem` | items drawn from the roles of the model (text, check box, decoration, font, colors, alignment) and edited in place: a line edit, spin box, combo box or date editor by the type of the value, opened by a double click, F2 or typing (`setEditTriggers()`), with Return, Escape and Tab; delegates per view, row and column |
| `QListView` | a column of any model as a list, or in the icon mode as large decorations above their text in rows that wrap: flow down or across, wrapping, spacing, a grid size, uniform item sizes, hidden rows, the model column, `iconSize()`; the arrow keys go to the neighbour in that direction, and dragging selects in the extended mode. Items cannot be dragged around |
| `QTableView` | any table model with a horizontal and a vertical `QHeaderView` and a corner button that selects everything: grid lines in a pen style, cells, rows (a click on a row header) and columns selected with Shift, Control and by dragging, hidden rows and columns (`hideColumn()`, also `QHeaderView::hideSection()`), `resizeColumnsToContents()`, sorting from the header, editing in place, tool tips. No spans |
| `QTreeWidget`, `QTreeWidgetItem` | a tree that keeps its own items: columns and header labels, text, check state, colors, font and any role per column, flags, expanding, sorting (numbers as numbers), `findItems()`, editing of editable items, and signals that tell about items |
| `QCursor`, `QStyleFactory`, widget attributes | `QWidget::setCursor()` and `QGuiApplication::setOverrideCursor()` with the standard shapes; `QWidget::setAttribute()` with `Qt::WA_DeleteOnClose`, `WA_QuitOnClose`, `WA_TransparentForMouseEvents`, `WA_NoMousePropagation`, `WA_OpaquePaintEvent` and the others, `setUpdatesEnabled()`, `setWindowModified()` with the `[*]` placeholder; `QStyleFactory::keys()`/`create()` |
| `QMenu`, `QMenuBar`, `QWidget::addAction()` | popup menus inside the window (a menu is a child widget, so it never leaves the window): entries with mnemonics, shortcuts, check boxes, separators and submenus that open on hover; keys (arrows, Return, Space, Escape, letters), `popup()` and a blocking `exec()`; a menu bar with menus that switch while one is open, Left and Right between them, and Alt+letter. A shortcut of an action works anywhere in the window it was added to. No icons, tear-off or scrolling menus |
| `QMainWindow`, `QToolBar`, `QDockWidget`, `QSizeGrip` | a main window with a menu bar, rows and columns of tool bars, dock widgets around the central widget and a status bar; tool bars of buttons for actions, separators and widgets, with toggle view actions; dock widgets with a title bar that close and float as windows above the main window; a grip that resizes its window. Tool bars and dock widgets cannot be dragged |
| `QDialog`, `QDialogButtonBox`, `QMessageBox`, `QInputDialog`, `QProgressDialog`, `QErrorMessage` | dialogs that are windows above their parent, centered on it, with `exec()`, `open()`, Escape and default buttons; buttons in the order of the platform by role; message boxes with drawn icons, informative and detailed text, a check box and the static `question()`/`warning()`/...; input of a text, an item or a number; progress that shows after a delay and can be canceled; error messages that the user can silence |
| `QFileDialog`, `QColorDialog`, `QFontDialog`, `QWizard`, `QWizardPage` | a file dialog drawn by Nt for opening files, saving with overwrite confirmation and choosing directories, with name filters; colors from a grid, a hue and saturation field, HSV/RGB/alpha and HTML; fonts from the fontconfig families with styles and sizes; wizards with pages, fields (mandatory ones too), commit pages and the Back/Next/Finish buttons |
| `QToolButton`, `QDial`, `QLCDNumber`, `QSplitter`, `QStatusBar` | a tool button with text or an arrow, checkable, flat with `autoRaise`; a dial with notches and wrapping; a seven-segment display in decimal, hex, octal and binary with three segment styles; a splitter with draggable handles, collapsible and stretching panes, as many panes as there are; a status bar with a temporary message, and widgets on the left and permanent ones on the right |
| `QTableWidget`, `QTableWidgetItem`, `QHeaderView` | a table of items with text, alignment, colors, font and a tool tip; row and column headers whose sections the user can resize; a current cell (click and keys), scrolling, alternating row colors, grid lines, inserting and removing rows and columns |
| `QToolTip`, `QHelpEvent`, `QWidget::setToolTip()` | tool tips that appear after the mouse rests, follow the widget under the mouse, and show the text of the nearest widget that has one; `QEvent::ToolTip` for tool tips that depend on the position |
| `QStyle`, `QStyleOption` and its subclasses, `QPalette` | a Fusion-like default style behind `QStyle`, with a light and a dark palette, replaceable with `QApplication::setStyle()`. All of Qt 6's elements, sub-elements, metrics, contents types, state flags, style hints (`styleHint()`) and standard pixmaps (`standardPixmap()` draws the message box icons, arrows and window buttons); complex controls (`drawComplexControl()`, `subControlRect()`, `hitTestComplexControl()`, `QStyleOptionComplex`); `polish()` and `unpolish()` for widgets, the application and its palette (`QWidget::ensurePolished()`, `QEvent::Polish`); every `QStyleOption` subclass of Qt with its members and `qstyleoption_cast()`; `drawItemText()`, `drawItemPixmap()`, `alignedRect()`, `visualRect()` and the slider helpers. Elements that Nt's widgets do not use are drawn with similar ones or not at all |
| `QCommonStyle` | the base of a style written from scratch, which draws everything in the look of the default style and lets a subclass change any part |
| `QUndoView` | the commands of a `QUndoStack`, or of the active stack of a `QUndoGroup`, as a list; a click goes back or forward to that command, and the clean state can have an icon |
| `QProxyStyle`, `QStylePainter` | a style that passes everything on to a base style, so that a subclass changes one metric or element and the base style draws with it (the default style draws through `QStyle::proxy()`); a painter that draws the elements of a widget's style |
| `QItemDelegate`, `QDataWidgetMapper` | the older delegate, drawn in parts (`drawDisplay()`, `drawDecoration()`, `drawCheck()`, `drawFocus()`, `doLayout()`) that a subclass reimplements; a form of widgets that shows one row of a model and writes changes back, on focus loss or with `submit()`, through the delegate and the user property of each widget (`USER true` on the editors, as in Qt) |
| `QGraphicsBlurEffect`, `QGraphicsColorizeEffect`, `QGraphicsOpacityEffect`, `QGraphicsDropShadowEffect` | effects on the items of a `QGraphicsScene`: a blur that spreads past the item, a tint over the gray of the item, translucency with an opacity mask, and a drop shadow. Widgets have no effects (`QWidget::setGraphicsEffect()`) |

Guide: [Using Nt Widgets](https://open-nt.github.io/Nt6/nt-widgets.html). The [`hello_widgets`](https://github.com/open-nt/nt6-examples/blob/main/widgets/hello_widgets.cpp) example has the Nt logo, an SVG resource shown by a `QSvgWidget`, and one of every widget on the pages of a tab widget (its first page, *Nt*, is a showcase of all the widgets, live, and the *Views* page has a table and a scroll area), and [`gallery`](https://github.com/open-nt/nt6-examples/blob/main/widgets/gallery.cpp) shows more: custom widgets, a dark theme, enabling groups of controls, and the same logo.

<p align="center"><img src="doc/images/hello-widgets-nt.png" alt="The Nt page of hello_widgets, which shows every widget" width="360"> <img src="doc/images/hello-widgets-light.png" alt="The pages of hello_widgets, light, with the open list of a combo box" width="360"> <img src="doc/images/hello-widgets-dark.png" alt="The pages of hello_widgets, dark" width="360"></p>
<p align="center"><img src="doc/images/widgets-gallery-light.png" alt="The gallery example, light" width="320"> <img src="doc/images/widgets-gallery-dark.png" alt="The gallery example, dark" width="320"></p>

The examples follow the desktop: it uses twice as many pixels on a high-resolution screen (`QScreen::devicePixelRatio()`, from `Xft.dpi` or `QT_SCALE_FACTOR`) and the dark or light colors of the desktop (`QStyleHints::colorScheme()`, read from the desktop portal). The widget examples use only API that Qt has too, so the `qt` directory of [nt6-examples](https://github.com/open-nt/nt6-examples) builds them against Qt 6 as well (`hello_widgets_qt`, `gallery_qt` in `qt-examples/`) to compare the two side by side.

Not implemented yet: editing of rich text, `QListWidget` and `QTableWidget` deriving from `QListView` and `QTableView` as in Qt, gesture recognition (the `QGesture` classes are there for a recognizer of the application), right-to-left layouts, native dialogs other than the file dialog (which uses the desktop's file chooser through the XDG portal), and dragging tool bars and dock widgets to other areas.

## Nt Only

Nt follows Qt's API, but it also has a few things Qt does not. Code that uses them builds only against Nt, not against Qt. The reference documentation marks each one in the class's *Differences from Qt* section.

### Modules

| Module | CMake target | What it does |
|---|---|---|
| Nt Location Widgets | `Nt::LocationWidgets` | `QGeoMapWidget`: a slippy map for Widgets applications (Qt draws maps only in QML), from Web Mercator XYZ tiles found in an offline directory, a disk cache or on a tile server, with markers, lines, polygons, circles and routes on top, panning and zooming, click signals and coordinate conversion. Guide: [Using Nt Location](https://open-nt.github.io/Nt6/nt-location.html) |
| Nt Comms | `Nt::Comms` | multiplayer sessions on the local network, on Nt Core and Nt Network alone: `QtComms::SessionBrowser` lists the sessions hosts announce by multicast (UDP 47800), `QtComms::Session` hosts or joins one with admission checks, reliable ordered messages over UDP, multicast datagrams (UDP 47801), heartbeats, a shared session clock, host migration and an optional HMAC session key (no encryption), and `QtComms::Chat` is text chat as Cursor on Target GeoChat events, with receipts, a backlog for joiners and an optional bridge to TAK devices (TAK protocol version 0). Guide: [Multiplayer Sessions](https://open-nt.github.io/Nt6/nt-multiplayer.html) |
| Nt Tsn | `Nt::Tsn` | time-sensitive networking on Linux and Zephyr (`CONFIG_NT_TSN`, where the Ethernet driver's PTP clock, gPTP and its Qbv/Qav/TXTIME offloads take the place of the qdiscs): `QTsnClock` reads the system's TAI clock or a NIC's PTP hardware clock, `QTsnCycleTimer` wakes a real-time thread at each cycle of a gate schedule, `QTsnUdpSocket` sends datagrams with launch times (`SO_TXTIME`) and priorities and receives them with timestamps, `QTsnSchedule` (802.1Qbv), `QTsnCreditShaper` (802.1Qav) and `QTsnStream` do the arithmetic, `QTsnConfiguration` reads and checks a JSON plan and `QTsnInterface` installs it as taprio, mqprio, etf and cbs qdiscs over rtnetlink (software, txtime-assist or full offload, as on Intel i225/i226 and the NXP i.MX 95), with `QTsnRingBuffer`, `QTsnStatistics` and `QTsnMonitor` between the real-time thread and the event loop. It also marks traffic classes preemptible and turns on the MAC merge layer (802.1Qbu/802.3br), limits each class's frame size, polices arriving streams with `QTsnStreamFilter` (802.1Qci stream gates and flow meters as clsact/flower filters), sends a stream over redundant paths with `QTsnRedundantUdpSocket` and `QTsnSequenceRecovery` (802.1CB), reads ptp4l's or Zephyr's gPTP status with `QTsnTimeSync`, checks a setup with `QTsnDiagnostics` (the interface, its clock, gPTP, the cycle timer's wake-up latency and a talker test, with findings that say what is wrong), runs the same checks on a device with `QTsnDiagnosticsServer` and `QTsnDiagnosticsClient`, reports transmit timestamps, and writes and reads the plan as IEEE 802.1Q YANG (RFC 7951 JSON) for TSN bridges. Guide: [Using Nt Tsn](https://open-nt.github.io/Nt6/nt-tsn.html) |
| Nt Barcode | `Nt::Barcode` | `QBarcode`: encodes QR Code (versions 1–40, levels L/M/Q/H), Data Matrix ECC 200 (square and rectangular, ASCII/C40/Text/X12/Base 256 mixed for the smallest symbol) and GS1 DataMatrix, Aztec Code (compact and full-range), Code 128, GS1-128, Code 39, Interleaved 2 of 5, ITF-14, EAN-13/EAN-8 and UPC-A/UPC-E with check digits, and draws them as a `QImage`, SVG or with a `QPainter`, with optional human-readable text. Guide: [Using Nt Barcode](https://open-nt.github.io/Nt6/nt-barcode.html) |
| Nt Cast | `Nt::Cast` | a sender for Google Cast devices (Chromecasts, Google and Nest speakers and displays, TVs with Cast), on Nt Network alone, built only when Nt Network has TLS: `QtCast::Discovery` finds them with multicast DNS, `QtCast::Device` connects over TLS and follows their volume and applications, and `QtCast::MediaController` plays a URL on the Default Media Receiver or a receiver of your own; see [Using Nt Cast](https://open-nt.github.io/Nt6/nt-cast.html) |
| Nt ZeroConf | `Nt::ZeroConf` | finds services on the local network, such as SIP servers and printers, and publishes them, with DNS-SD: `QZeroConf` and `QZeroConfService`, the API of the QtZeroConf library, on the Avahi daemon over Nt D-Bus (no `libavahi-client`); Linux only; see [Using Nt ZeroConf](https://open-nt.github.io/Nt6/nt-zeroconf.html) |
| Nt Restconf | `Nt::Restconf` | configures switches, routers and other devices that have YANG models, with RESTCONF (RFC 8040) on Nt Network: `QRestconfClient` reads, creates, replaces, merges and deletes data as JSON, also from devices that speak only XML, calls operations, finds the root resource, sends several edits as one YANG Patch, and receives notifications as a `QRestconfEventStream`; datastores (RFC 8527), query parameters, entity tags and the server's error lists. It sends the YANG that `QTsnConfiguration::toYang()` of Nt Tsn writes to a TSN switch. Guide: [Using Nt Restconf](https://open-nt.github.io/Nt6/nt-restconf.html) |
| Nt Netconf | `Nt::Netconf` | configures the same devices with NETCONF 1.0 and 1.1 (RFC 6241), over SSH with the `ssh` program or over TLS: `QNetconfClient` reads and edits the running, candidate and startup configuration, with locks, validation, confirmed commits that undo themselves, notifications and operations of the device; `QNetconfSchemaLoader` downloads its YANG modules. Guide: [Using Nt Netconf](https://open-nt.github.io/Nt6/nt-netconf.html) |
| Nt Yang | `Nt::Yang` | `QYangContext` reads YANG 1 and 1.1 modules, checks data against them, and converts it between JSON (RFC 7951) and XML, on Nt Core alone. Guide: [Using Nt Yang](https://open-nt.github.io/Nt6/nt-yang.html) |
| Nt Installer | `Nt::Installer` | the engine and tools of the Qt Installer Framework, first stage: `ntbinarycreator` makes an offline installer from a `config.xml` and a packages directory, the installer installs from the command line and leaves a maintenance tool that lists and removes components; `QInstaller::PackageManagerCore`, `Component`, `Operation` and `Settings`; Linux only; see [Using Nt Installer](https://open-nt.github.io/Nt6/nt-installer.html) |
| Nt Flags | `Nt::Flags` | `QCountryFlag`: draws national flags from stripes, crosses, triangles, discs, stars and crescents in the units of each official construction sheet, looked up by ISO 3166-1 code or `QLocale::Territory`, as a `QImage`, SVG or with a `QPainter` (246 of the 249 entries of ISO 3166-1 and the European Union, 230 distinct flags: 60 constructed from their official specifications, the other 170, such as Mexico's, SVG files from Wikimedia Commons in `third_party/flag-emblems`, all public domain except Oman's (Open Government Licence - Oman 1.0, see that folder), with the Union Flag in the cantons of Australia and New Zealand, the flags of England, Scotland and Wales by ISO 3166-2 code, and other official flags such as the Australian Aboriginal Flag). Guide: [Using Nt Flags](https://open-nt.github.io/Nt6/nt-flags.html) |
| Nt FM | `Nt::FM` | FM synthesis of game sound effects from small JSON patches; see [Nt FM](#nt-fm-fm-synthesis-for-game-audio) and the [`fmplay`](https://github.com/open-nt/nt6-examples/blob/main/fm/fmplay.cpp) example |
| Nt FM QML | `Nt::FMQml` | the QML types of Nt FM (`import QtFM`); see the [`fmqml`](https://github.com/open-nt/nt6-examples/blob/main/fm/fmqml.cpp) example |
| Nt Gamepad | `Nt::Gamepad` | Qt Gamepad from Qt 5, brought back: `QGamepad`, `QGamepadManager` and `QGamepadKeyNavigation`, plus SDL GameControllerDB mappings, stable ids across replugging, generic button and axis signals, dead zones and rumble. Reads evdev on Linux, event-driven, with hot plugging. Guide: [Using Nt Gamepad](https://open-nt.github.io/Nt6/nt-gamepad.html); example: [`gamepadinfo`](https://github.com/open-nt/nt6-examples/blob/main/gamepad/gamepadinfo.cpp) |
| Nt glTF | `Nt::Gltf` | `QtGltf::Document`: loads glTF 2.0 scenes (`.gltf` and `.glb`) into meshes with decoded float vertex data and plain index lists, PBR materials, textures (decoded on demand), cameras, `KHR_lights_punctual` lights and world-space instances, ready for a Vulkan renderer or ray tracer. Guide: [Using Nt glTF](https://open-nt.github.io/Nt6/nt-gltf.html); example: [`gltfinfo`](https://github.com/open-nt/nt6-examples/blob/main/gltf/gltfinfo.cpp) |
| Nt GPIO | `Nt::Gpio` | `QGpioLine`: one GPIO line, as input with `valueChanged()`, debounce and bias, or as output. Uses the Linux GPIO character device (v2, Linux 5.10 or later) or Zephyr, where lines are named by the devicetree (`gpio9:3`, `led0`, `sw0`; see [`zephyr/gpio`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/gpio) for the MIMXRT1170-EVKB). Guide: [Using Nt GPIO](https://open-nt.github.io/Nt6/nt-gpio.html); example: [`ptt`](https://github.com/open-nt/nt6-examples/blob/main/gpio/ptt.cpp) |
| Nt Twin | `Nt::Twin` | the world model of a digital twin, on Nt Core and Nt Positioning alone so it runs headless: `QtTwin::Ellipsoid` converts WGS84 latitude, longitude and ellipsoidal height to and from Earth-centred, Earth-fixed coordinates in double precision, `QtTwin::LocalFrame` gives east-north-up frames (and the 4x4 matrix of a 3D Tiles `transform`), `QtTwin::TransverseMercator` and `QtTwin::UtmZone` project to UTM to nanometre accuracy (Krüger series, checked against PROJ), `QtTwin::GeoPosition` converts to and from `QGeoCoordinate`, `QtTwin::SimulationClock` keeps simulation time (rate, pause, deterministic steps, GPS time), and `QtTwin::GnssReceiver` is a simulated GNSS receiver: a `QGeoPositionInfoSource` with a seeded Gauss-Markov error model, denied (jammed) areas and NMEA 0183 output. Moving entities: `QtTwin::EntityState`, `QtTwin::DeadReckoning` (the DIS algorithms and send thresholds), `QtTwin::DisEntityStatePdu` (DIS 7 Entity State PDUs) and `QtTwin::ModelCatalogue` (the models a copy can render, from `models.json`). Guide: [Using Nt Twin](https://open-nt.github.io/Nt6/nt-twin.html) |
| Nt Twin Network | `Nt::TwinNetwork` | `QtTwin::Replicator` shares Nt Twin entities (people, vehicles, aircraft, drones, boats) between the peers of an Nt Comms session as DIS 7, sending on dead-reckoning thresholds with heartbeats, marking silent entities stale, and refusing peers that cannot render every model in the session. Guide: [Multiplayer Sessions](https://open-nt.github.io/Nt6/nt-multiplayer.html) |

### Material 3 Expressive

`QApplication::setStyle("Material3")` (in the colors of the system's theme on Android 12 and later), or a `QMaterialStyle` with a seed color, draws a Qt Widgets application in the [Material 3 Expressive](https://m3.material.io/) look, light or dark, with sizes for fingers; the [`material`](https://github.com/open-nt/nt6-examples/blob/main/android/material.cpp) example shows it. So far push buttons (filled, tonal, outlined, text, elevated), line edits, check boxes, radio buttons, switches (a `QCheckBox` with the property `materialSwitch`), sliders, progress bars, tabs, combo boxes, menus, dialogs, lists, group boxes (as titled cards) and multi-line text editors (as outlined fields) are drawn the Material way, and other widgets (trees and tables among them) like Fusion in the Material colors. Buttons change shape, buttons, check boxes, radio buttons, switches, tabs, list rows and menu rows ripple, switches and check boxes fade, and switch handles, radio dots, slider handles and the line under the tabs move along the springs of the expressive motion scheme (off with `setMotionEnabled(false)`, or on Android when the system removes animations). Of the new Expressive components there are the connected button group (the property `materialButtonGroup` on the widget that holds the buttons), the split button (a `QToolButton` with `MenuButtonPopup`) the floating action button with its menu (a `QPushButton` with `materialButton` `"fab"` and `setMenu()`) and the loading indicator (a busy `QProgressBar` with `materialProgress` `"loading"`); a busy progress bar moves. There are a floating toolbar too (a `QToolBar` with `materialToolBar` `"floating"`) a wavy progress bar (`materialProgress` `"wavy"`) and the five button sizes (`materialButtonSize`) with a square shape; line edits are outlined or filled text fields, with floating labels, supporting text, errors, leading and trailing icons (`QLineEdit::addAction()`), a prefix, a suffix and a character counter. Icon buttons (`materialIconButton`) come in the four styles, and icons of one colour take the colour of what they are on. There are a top app bar (a `QToolBar` with `materialToolBar` `"appBar"`), a bottom navigation bar (a `QTabBar` with `materialTabBar` `"navigationBar"`), a snackbar (the status bar of a `QMainWindow` with `materialStatusBar` `"snackbar"`) and circular progress (`materialProgress` `"circular"`); tooltips are Material's. There are the four chips (a `QPushButton` with `materialChip`), the three cards (a `QFrame` with `materialCard`) and dividers (a `QFrame` line); `QCalendarWidget` is drawn as the date picker. For wide screens there is a navigation rail (a vertical `QTabBar` with `materialTabBar` `"navigationRail"`); icon buttons and navigation destinations take badges (`materialBadge`, `materialBadges`), and dialog buttons are in Android's order. A `QDialog` with `materialSheet` is a modal bottom sheet or navigation drawer. There are a search bar (a `QLineEdit` with `materialTextField` `"search"`), secondary tabs and the time input (a `QTimeEdit` with `materialTimeInput`). Spin boxes are outlined fields with touch-sized buttons, scroll bars thin handles, and on Android dialogs show their title as a headline. The HCT color engine is Nt's own.

### Liquid Glass (iOS and macOS)

`QApplication::setStyle("iOS")` or `setStyle("macOS")` draws a Qt Widgets application in the manner of Apple's design of iOS 26 and macOS 26, on any platform, Linux included. Push buttons, tool buttons, combo boxes, steppers, the selected segment of a tab bar (drawn as a segmented control), the thumbs of switches and sliders while they are held, menus and tool tips are glass that blurs, bends and tints what is under it, drawn on the CPU; text on the glass turns dark or light with what shows through. On iOS a check box is a green switch and every control is at least 44 pixels high; on macOS controls are the Mac's size, check boxes are rounded squares in the accent, and dialog buttons are in the Mac's order. The keys are Qt's (`macOS` is the key of Qt's own style for the Mac, `iOS` the name of Qt Quick Controls' style for iOS); the styles are Nt's own, from Apple's Human Interface Guidelines, with none of Apple's code, artwork or fonts. See [doc/glass.h](doc/glass.h).

### Material Symbols (not MIT)

`Nt::MaterialSymbols` (Nt only) gives a selection of Google's [Material Symbols](https://fonts.google.com/icons), outlined and filled, as a `QIcon` or `QPixmap` in any colour:

```cpp
#include <QMaterialSymbols>
button->setIcon(QMaterialSymbols::icon("search", button->palette().color(QPalette::ButtonText)));
```

```cmake
find_package(Nt6 REQUIRED COMPONENTS Widgets MaterialSymbols)
target_link_libraries(app PRIVATE Nt6::Widgets Nt6::MaterialSymbols)
```

**The icons are licensed under the [Apache License 2.0](third_party/material-symbols/LICENSE), not MIT.** A program that links with this library distributes them, so it has to follow section 4 of that license, which among other things means giving its users a copy of it. The library's own code is MIT. It is kept apart so that you only take the icons on if you want them: no other Nt library or tool uses it, it is installed as its own CMake component (`MaterialSymbols`) and packaged on its own (`nt6-material-symbols`), the snap leaves it out, and `-DNT_BUILD_MATERIAL_SYMBOLS=OFF` leaves it out of a build. [Where the icons come from](third_party/material-symbols/README.md).

### Icon fonts: Nt Icons and Nt Brand Icons (Nt only)

`Nt::Icons` is an icon font drawn for Nt (MIT) in the look of the GNOME symbolic icons, with the freedesktop icon names (`list-add`, `go-next`, `dialog-warning`). It comes in four styles, regular, light and thin outlines and solid, as glyphs for any text, or as a `QIcon` or `QPixmap`:

```cpp
#include <QIconFont>
label->setText(QIconFont::glyph("dialog-warning"));
label->setFont(QIconFont::font(24, QIconFont::Solid));
button->setIcon(QIconFont::icon("edit-find", button->palette().color(QPalette::ButtonText)));
```

`Nt::BrandIcons` holds the logos of social networks, operating systems, some thirty Linux distributions, desktops and well known programs, from [Simple Icons](https://simpleicons.org) (about 130, as `QIcon`, `QPixmap`, SVG or glyph, in the text colour or the brand's own: `QBrandIcons::icon("debian", QBrandIcons::brandColor("debian"))`). The SVG files are CC0, **the logos are trademarks of their owners** ([third_party/simple-icons](third_party/simple-icons/README.md)); the library is installed as its own CMake component (`BrandIcons`), packaged on its own (`nt6-brand-icons`), and `-DNT_BUILD_BRAND_ICONS=OFF` leaves it out. `tools/nticons` builds both fonts.

Both answer to Font Awesome's names (`QIconFont::icon("magnifying-glass")`, `QBrandIcons::icon("x-twitter")`) and draw at its code points. `Nt::FontAwesome` (`QFontAwesome`) packages the [Font Awesome Free](https://fontawesome.com) 7 fonts themselves, about 1,400 solid icons, 170 regular outlines and 570 brands, for 1:1 compatibility; **they are not MIT** (SIL OFL 1.1 for the fonts, CC BY 4.0 for the icons, which asks for attribution to Fonticons, Inc.), so the library is its own CMake component (`FontAwesome`), its own package (`nt6-fontawesome`), left out of the snap, and `-DNT_BUILD_FONTAWESOME=OFF` leaves it out of a build. [Where the fonts come from](third_party/fontawesome-free/README.md).

`Nt::IconPacks` (`QIconPacks`) holds the icon fonts of eight more open projects, some 21,000 icons: [Lucide](https://lucide.dev) (ISC), [Material Design Icons](https://pictogrammers.com/library/mdi/) (Apache-2.0), [Phosphor](https://phosphoricons.com) in regular, bold, light, thin and fill (MIT), [Tabler](https://tabler.io/icons) outline and filled (MIT) [Codicons](https://github.com/microsoft/vscode-codicons) (CC-BY-4.0), [Eva](https://akveo.github.io/eva-icons/), [Simple Line](https://simplelineicons.github.io) and [Bootstrap Icons](https://icons.getbootstrap.com) (MIT): `QIconPacks::icon("phosphor-fill", "heart", color)`. **They are not MIT** and are packaged on their own (`nt6-icon-packs`, CMake component `IconPacks`, left out of the snap; `-DNT_BUILD_ICON_PACKS=OFF` or `-DNT_ICON_PACKS="lucide;phosphor"` to take fewer); each pack loads when it is first used. [Where the fonts come from](third_party/icon-packs/README.md).

```cmake
find_package(Nt6 REQUIRED COMPONENTS Widgets Icons BrandIcons FontAwesome IconPacks)
target_link_libraries(app PRIVATE Nt6::Widgets Nt6::Icons Nt6::BrandIcons Nt6::FontAwesome Nt6::IconPacks)
```

### Additions to Qt classes

| Class | Addition |
|---|---|
| `QByteArray` | `toStdString()` and `stdString()` |
| `QDataStream` | `operator<<` and `operator>>` for `long` and `unsigned long`, written as 64-bit integers on every platform |
| `QSslConfiguration` | `usesSystemCaCertificates()` |

### Platforms and tools

- **Zephyr.** Nt Core, Nt Network, Nt HTTP Server, Nt Mqtt, Nt GPIO, Nt Serial Port, Nt Sensors, Nt SerialBus (CAN and Modbus), the audio part of Nt Multimedia and Nt FM build as a Zephyr module for microcontrollers, and so do Nt GUI and Nt Widgets, which draw on the board's display; see [Zephyr](#zephyr-embedded-headless).
- **Windows.** Nt Core, Network, WebSockets, GUI, Widgets, Svg, Svg Widgets, Xml, Concurrent and Test cross build with MinGW-w64, with a `windows` platform for Nt GUI and the Fluent style (`windows11`), the look of Windows 11, which is the default there; tested on Windows and under Wine; see [Windows](#windows).
- **macOS.** Nt Core, Network, GUI, Widgets, Concurrent, Xml, Svg, Svg Widgets and Test build natively with Apple clang, with a `cocoa` platform for Nt GUI; see [macOS](#macos).
- **The web.** Nt Core and Nt GUI build with Emscripten into WebAssembly, with a `wasm` platform that draws into a canvas and an event loop that yields to the browser; see [Nt on the web](https://open-nt.github.io/Nt6/nt-wasm.html).
- **Android.** Projects written for Qt 6 build with the NDK into APKs with their `CMakeLists.txt` unchanged (`find_package(Qt6)`, `qt_add_executable()`); see [Android](#android).
- **Headset microphones.** `QAudioHeadset` matches the codec's input to a headset microphone by its impedance, and reports the microphone and the headset's button; see [Nt Multimedia](#nt-multimedia-audio-and-cameras).
- **MIT tools.** `ntmoc`, `ntrcc`, `ntprotobufgen` and `ndoc` replace moc, rcc, qtprotobufgen and qdoc; `ntprotobufgen` parses `.proto` files itself, so it needs no `protoc`. Their command lines and CMake functions match Qt's, but the `.rcc` format is Nt's own; see [ntmoc](#ntmoc-mit-moc-replacement), [ntrcc](#ntrcc-mit-rcc-replacement) and [NDoc](#ndoc-mit-documentation-generator). `ntgltfview FILE` shows a glTF 2.0 scene with hardware ray tracing in a `QVulkanWindow`: the metallic-roughness materials with their textures, normal maps and alpha cut-outs, under a camera that orbits, walks inside (`--view`) and is moved with the mouse, keyboard and a gamepad via Nt Gamepad, with ray traced shadows, reflections and glass (`--raytrace on|off`, `--environment FILE.hdr` for the background and what the glass and metal reflect) and optional NVIDIA DLSS Super Resolution (`--dlss`, a build with `-DNT_DLSS_SDK_DIR=<a checkout of NVIDIA/DLSS>`) (`--grab FILE.png` saves a frame, `--devices` lists the GPUs); it is built when Vulkan is found. `nttsnplanner` plans TSN gate schedules and, in its Diagnostics tab, checks them on this computer or on a board running `zephyr/tsn-probe`; see [Using Nt TSN Planner](https://open-nt.github.io/Nt6/nttsnplanner.html). The driving simulation (`ntsim`) is part of ntmapgen.

## Qt 6 modules and their Nt names

The library is called **Nt**, not Qt: modules are `Nt Core`, `Nt Network`, and so on, and CMake targets are `Nt::<Module>` (for example `Nt::Core`, `Nt::Network`, `Nt::SerialPort`, `Nt::DBus`, `Nt::HttpServer`, `Nt::WebSockets`, `Nt::Gui`, `Nt::Widgets`, `Nt::Svg`, `Nt::SvgWidgets`, `Nt::Pdf`, `Nt::PdfWidgets`, `Nt::PrintSupport`, `Nt::Charts`, `Nt::OpenGL`, `Nt::OpenGLWidgets`, `Nt::Qml`, `Nt::Quick`, `Nt::Multimedia`, `Nt::MultimediaWidgets`, `Nt::Location`, `Nt::LocationWidgets`, `Nt::Concurrent`, `Nt::Xml`, `Nt::Test`, `Nt::QuickTest` and `Nt::QuickWidgets` today). The C++ API keeps Qt's class names and headers (`QObject`, `<QtCore/QTimer>`) so Qt code compiles unchanged; `Qt6::Core` remains as an alias of `Nt::Core`.

✔ = Nt has a version (partial unless noted). Blank = not started. Module list checked against the Qt 6 module overview.

### Nt Concurrent: implemented

Nt Concurrent runs functions in the threads of a `QThreadPool` and returns a `QFuture` for what they produce.

| Function | Notes |
|---|---|
| `QtConcurrent::run()` | a function, member function or function object with its arguments, in the global pool or a given one; a function that takes a `QPromise<T> &` first reports several results and progress and can be canceled and suspended |
| `QtConcurrent::task()` | `QTaskBuilder`: `withArguments()`, `onThreadPool()`, `withPriority()`, `spawn()` |
| `map()`, `mapped()`, `mappedReduced()` | on a sequence or a pair of iterators; results in the order of the items; `ReduceOptions` (`UnorderedReduce`, `OrderedReduce`, `SequentialReduce`), initial values, result type named or taken from the reduce function |
| `filter()`, `filtered()`, `filteredReduced()` | the same forms for keeping items |
| `blocking...()` | every map and filter function, run in the pool and the calling thread |

The futures of the map and filter functions report progress, can be canceled and suspended, and rethrow the first exception. Link with `Nt::Concurrent` (or `Qt6::Concurrent`) and include `<QtConcurrent>`.

```cpp
QFuture<QString> text = QtConcurrent::run(readFile, path);
int words = QtConcurrent::blockingMappedReduced(files, countWords, [](int &total, int n) { total += n; });
```

Differences from Qt: items are handed out in blocks of a fixed size rather than an adaptive one; waiting for a non-blocking map from a thread of a saturated pool does not lend that thread to the pool (the `blocking` functions do work there); results of type `bool` cannot be read from a `QFuture`.

### Nt UI Tools: implemented

Nt UI Tools builds the widgets of a form that Qt Widgets Designer saved (a `.ui` file, version 4.0) while the program runs. `Nt::UiTools` (or `Qt6::UiTools`); include `<QtUiTools>`.

```cpp
QUiLoader loader;
QFile file(":/forms/settings.ui");
file.open(QFile::ReadOnly);
QWidget *form = loader.load(&file, parent);
auto *name = form->findChild<QLineEdit *>("nameEdit");
```

It makes the widgets of the Designer widget box and the box, grid, form and stacked layouts, with their properties (enumerations, sets, sizes, size policies, fonts, icons, palettes), layout margins, spacing and stretch, pages of tab widgets, tool boxes and stacked widgets, main windows with menus, tool bars, dock widgets and actions, the items of combo boxes and list, tree and table widgets, button groups, buddies, tab order, signal and slot connections, translations (`QCoreApplication::translate()` with the class of the form as context) and promoted widgets (made as the class they extend, or by a reimplemented `createWidget()`).

Differences from Qt: there are no Designer plug-ins to load; the `locale` property, the `resources` element and language change handling are not used. `ntuic` compiles a `.ui` file to C++ (see [ntuic](#ntuic-mit-uic-replacement)).

### Nt Designer: implemented

`ntdesigner` is a form editor for Qt Widgets Designer forms (`.ui` files), and `Nt::Designer` (or `Qt6::Designer`) is the library under it. A form it saves opens in Qt's Designer and the other way round, and what the editor does not touch is written back as it was read. It has the New Form dialog with templates, form windows in an MDI area, the widget box, the object inspector, the property editor (with the dialogs for fonts, colours, palettes, style sheets, icons, key sequences, locales and translation attributes), and undo and redo for every edit. Widgets are placed, moved and resized with the mouse or the keys on a snapping grid, laid out in boxes, grids, form layouts and splitters, and copied to and from Qt's Designer through the clipboard. The signal/slot, buddy and tab order modes edit on the form, next to the Signal/Slot Editor, the Action Editor (actions dragged onto menus and tool bars) and the Resource Browser (`.qrc` files). It edits pages of tab widgets, stacked widgets, tool boxes and wizards, main windows with menus ("Type Here"), tool bars, dock widgets and status bars, the items of list, tree and table widgets, and promoted widgets, and loads custom widget plugins (`QDesignerCustomWidgetInterface`, with task menu extensions). Forms are previewed with `QUiLoader`; the window keeps its layout, offers a reload when another program changes a form, and restores unsaved forms after a crash.

The guide is [Using Nt Designer](https://open-nt.github.io/Nt6/nt-designer.html); Nt Designer is a component of the installer and the `nt6-designer` package. Not yet: the container, property sheet and member sheet extensions of plugins; the plan is `doc/internal/designer-plan.md`.

### Nt Linguist: implemented

Nt Linguist translates an application as Qt Linguist does: `ntlupdate` collects the texts marked with `tr()` from C++ sources, `.ui` forms, QML and JavaScript into TS files, translators fill them in with `ntlinguist`, `ntlrelease` compiles them into the `.qm` files that `QTranslator` loads, and `ntlconvert` converts and filters them (TS, XLIFF 1.2, gettext PO and POT, phrase books, `.qm`). The command line tools write the same files as Qt's `lupdate`, `lrelease` and `lconvert`, and `find_package(Nt6 COMPONENTS LinguistTools)` gives the CMake functions of Qt's LinguistTools package (`qt_add_translations()`, `qt_add_lupdate()`, `qt_add_lrelease()`).

`ntlinguist` is the window for translators: the contexts, texts and translations of several TS files side by side, plural forms and length variants, validation (accelerators, punctuation, place markers, phrase book matches), guesses from earlier translations and phrase books, find, search and translate, batch translation, statistics, printing, the source code and a preview of the form a text belongs to. The tools are the Nt Linguist component of the installer and the `nt6-linguist` package; the guide is [Using Nt Linguist](https://open-nt.github.io/Nt6/nt-linguist.html). Not yet: the preview of QML files, which waits for Nt Quick; `ntlinguist` shows their source instead.

### Nt XML: implemented

Nt XML is the document object model: a whole XML document in memory as a tree that a program walks, searches, changes and writes out again. It reads with `QXmlStreamReader` of Nt Core and needs nothing else. `Nt::Xml` (or `Qt6::Xml`); include `<QtXml>`.

| Class | Notes |
|---|---|
| `QDomDocument` | `setContent()` from bytes, text, a `QIODevice` or a `QXmlStreamReader`, returning a `ParseResult` with the message, line and column of an error (and the older forms with a `bool` and `QString *errorMsg`), with `UseNamespaceProcessing` and `PreserveSpacingOnlyNodes`; `createElement()`, `createElementNS()` and the other factories, `importNode()`, `elementsByTagName()`, `toString()`, `toByteArray()` |
| `QDomNode` | the handle that the others derive from: the whole tree API (`insertBefore()`, `insertAfter()`, `replaceChild()`, `removeChild()`, `appendChild()`, `prependChild()`, `cloneNode()`, `normalize()`, the siblings and the `firstChildElement()` family), `save()` with indentation and encoding policy, line and column of what was read |
| `QDomElement`, `QDomAttr` | attributes by name or by namespace and local name, as strings, numbers or nodes; `text()`; live `elementsByTagName()` and `elementsByTagNameNS()` |
| `QDomText`, `QDomCDATASection`, `QDomComment`, `QDomCharacterData` | the string functions of the DOM, `splitText()` |
| `QDomProcessingInstruction`, `QDomEntityReference`, `QDomDocumentFragment` | the XML declaration is the first processing instruction of a document; a fragment gives its children when it is inserted |
| `QDomDocumentType`, `QDomEntity`, `QDomNotation`, `QDomImplementation` | the document type with its identifiers, internal subset, unparsed entities and notations; documents made without a document, and the policy for invalid data (`AcceptInvalidData`, `DropInvalidData`, `ReturnNullNode`) |
| `QDomNodeList`, `QDomNamedNodeMap` | live views of the children, of the elements with a tag name and of the attributes |

```cpp
QDomDocument document;
if (const auto result = document.setContent(&file); !result) {
    qWarning() << result.errorMessage << "at line" << result.errorLine;
    return;
}
for (QDomElement e = document.documentElement().firstChildElement("book"); !e.isNull();
     e = e.nextSiblingElement("book"))
    qDebug() << e.attribute("isbn") << e.text();
```

Guide: [Using Nt XML](https://open-nt.github.io/Nt6/nt-xml.html).

Differences from Qt: the attributes of an element keep the order in which they were added; a document that fails to read is left empty; elements nested more than 1024 deep are an error; the nodes of a document that was destroyed go on as trees of their own; a node that is inserted into a tree of another document becomes a node of that document; `QDomDocument::elementById()` returns a null element; the entities of a document type are the unparsed ones; the SAX classes (`QXmlSimpleReader` and the rest), which Qt 6 moved to `Core5Compat`, are not implemented.

### Nt SVG: implemented

Nt SVG reads SVG documents and draws them with a `QPainter`, and writes what a painter draws as SVG. The XML reader and the antialiased rasterizer are its own: shapes are filled and stroked at the resolution of the device, whatever the painter can do itself. `Nt::Svg` needs only Nt GUI; `Nt::SvgWidgets` adds the widget.

| Class | Notes |
|---|---|
| `QSvgRenderer` | loads from a file, a resource or a `QByteArray`; draws the document, or one element by its `id`, into any rectangle of any paint device; default size, view box, aspect ratio modes, `boundsOnElement()`, `elementExists()` |
| `QSvgGenerator` | a paint device that writes rectangles, lines, points and ellipses as SVG elements and images as embedded PNG, to a file or a `QIODevice`; title, description, size, view box, resolution; SVG Tiny 1.2 or SVG 1.1 (with clipping) |
| `QSvgWidget` | shows a document scaled to the widget |

Drawn: `svg`, `g`, `defs`, `symbol`, `use`, `a`, `switch`; `path` (all commands, arcs included), `rect`, `circle`, `ellipse`, `line`, `polyline`, `polygon`; `text` and `tspan`; linear and radial gradients (units, transformations, spread methods, focal point, references); `clipPath`; fills and strokes with opacity, both fill rules, caps, joins, miter limits and dashes; group opacity; transformations; lengths with units; properties from attributes, `style` attributes and `<style>` sheets (element, class and id selectors).

Documents are treated as untrusted input: loading reads only the bytes it is given, nesting and references have a fixed depth, and one drawing visits a bounded number of elements (`QtSvg::AssumeTrustedSource` lifts that limit).

Guide: [Using Nt SVG](https://open-nt.github.io/Nt6/nt-svg.html). The [`svg_viewer`](https://github.com/open-nt/nt6-examples/blob/main/svg/svg_viewer.cpp) example shows a file in a window and writes one with `QSvgGenerator`.

```cpp
QSvgRenderer renderer(QString(":/logo.svg"));
QImage image(256, 256, QImage::Format_ARGB32_Premultiplied);
image.fill(Qt::transparent);
QPainter painter(&image);
renderer.render(&painter);
```

Differences from Qt: static documents only (no SMIL or CSS animation); no `image`, `mask`, `pattern`, `marker`, filters or `textPath`; text is drawn upright in one color with system fonts, following position and scale but not rotation; `preserveAspectRatio` is not read (use `setAspectRatioMode()`); no `load(QXmlStreamReader *)`, `transformForElement()` or `QGraphicsSvgItem`. `QSvgGenerator` writes text as an image of its glyphs, not as `text` elements.

### Nt PDF: implemented

Nt PDF opens PDF documents, renders their pages to images, and finds, selects and searches their text, with the API of Qt PDF. Qt PDF is built on PDFium; Nt PDF is written from the PDF specification (ISO 32000-2) and draws with the antialiased rasterizer of Nt GUI, so it needs nothing but Nt GUI, FreeType (already used for text) and zlib. `Nt::Pdf` (or `Qt6::Pdf`); `Nt::PdfWidgets` (or `Qt6::PdfWidgets`) adds the widgets.

| Class | Notes |
|---|---|
| `QPdfDocument` | loads from a file or a `QIODevice` (a network reply as its data arrives); status, errors, passwords; metadata (title, author, dates as `QDateTime`); page count, sizes in points and page labels (decimal, roman, letters, prefixes); `render()` with rotation, annotations, grayscale, scaled clip rectangles, image formats and fill colours; text with `getAllText()`, `getSelection()` and `getSelectionAtIndex()`; a page model; thread-safe rendering |
| `QPdfSelection`, `QPdfLink` | selected text with its bounds per line; links with page, location, zoom, URL and search context; copying to the clipboard |
| `QPdfPageRenderer` | renders pages in the global thread pool or in the event loop, with request ids |
| `QPdfBookmarkModel` | the outline as a tree model: title, level, page, location, zoom |
| `QPdfSearchModel` | case-insensitive search through every page, with the text around each result |
| `QPdfLinkModel` | the link annotations of a page (internal destinations, named destinations and URLs), `linkAt()` |
| `QPdfPageNavigator` | the current place and a back and forward history |
| `QPdfView` | shows one page or all of them, at a zoom factor or fitted to the width or the view, with margins, spacing and search highlights |
| `QPdfPageSelector` | picks a page by its label |

Read: PDF 1.0 to 2.0, cross-reference tables and streams, object streams, incremental updates, and damaged files whose cross-references are wrong or missing (rebuilt from their objects); Flate, LZW (with predictors), ASCII hex and base-85, run-length and JPEG data; the standard security handler with RC4 (40 to 128 bit), AES-128 and AES-256 (revisions 2 to 6), with the user or the owner password. Drawn: paths with every stroke attribute, clipping, all colour spaces (CMYK as PDFium shows it), functions of all four types, axial, radial and function shadings, tiling and shading patterns, images (with soft masks, stencil masks and colour keys), Type 1, CFF, TrueType and OpenType fonts that are embedded (read with FreeType), system fonts in place of fonts that are not, Type 3 fonts, form XObjects, transparency groups, soft masks, all blend modes, constant opacity and annotation appearances. Text comes from ToUnicode maps, glyph names or the fonts' own tables, in the order of the page, with the spaces and line breaks that the layout implies, for horizontal and rotated text. Files are untrusted input: nesting has fixed limits, and the parser was run under AddressSanitizer on hundreds of real files and on mutated ones.

Guide: [Using Nt PDF](https://open-nt.github.io/Nt6/nt-pdf.html).

```cpp
QPdfDocument document;
if (document.load("manual.pdf") == QPdfDocument::Error::None) {
    const QImage page = document.render(0, (document.pagePointSize(0) * 2).toSize(), {}, QImage::Format_ARGB32,
                                        Qt::white); // 144 dpi, on white
    const QString text = document.getAllText(0).text();
}
```

Differences from Qt: JPEG 2000, CCITT and JBIG2 images and mesh shadings (types 4 to 7) are not drawn; only the identity CMaps are predefined (CJK text needs embedded CMaps or ToUnicode maps to be read); XFA forms and the QML types are not implemented; text is extracted in content order, so combining accents stay where the document put them. Pages look like PDFium's: on 565 pages of real documents compared with PDFium, the median difference per pixel is under 2 levels in 255.

### Nt Print Support: implemented

Nt Print Support prints with the Qt Print Support API. A `QPrinter` paints PDF with the engine of `QPdfWriter` and, on Linux, hands it to CUPS through `lp`; printers are read with `lpstat` and `lpoptions`, so no CUPS library is needed to build or run, and without CUPS a printer writes PDF files.

| Class | Notes |
|---|---|
| `QPrinter` | paint device for a printer or a PDF file; output formats, printer name, copies and collation, duplex, color mode, page order, full page, page and paper rectangles in any unit, page ranges, `abort()` |
| `QPrinterInfo` | the printers of CUPS: name, description, location, make and model, default, remote, state, page sizes, resolutions, duplex and color modes |
| `QPrintDialog`, `QAbstractPrintDialog` | printer or PDF file, page size and orientation, print range, copies, collation, reverse order, color and two-sided printing; option tabs |
| `QPageSetupDialog` | page size, orientation and margins |
| `QPrintPreviewWidget`, `QPrintPreviewDialog` | the pages of `paintRequested()`, one under another, facing or all at once, zoomed or fitted; orientation, page setup and printing from the dialog |

Guide: [Using Nt Print Support](https://open-nt.github.io/Nt6/nt-printsupport.html).

Differences from Qt: the document is always PDF and CUPS converts it for the printer; text is drawn as outlines, as in `QPdfWriter`; previews are painted at 96 dpi on images; the dialogs are always Nt's own; no printers on Windows, macOS or the web yet.

### Nt Charts: implemented

Nt Charts has the API of Qt Charts: line, spline, scatter, area, bar (grouped, stacked, percent, vertical and horizontal) and pie or donut charts, with value, logarithmic, date-time and category axes, a legend, eight themes, zooming and mouse signals. Shapes are drawn antialiased by the rasterizer of Nt SVG. Link with `Nt::Charts`.

<p align="center"><img src="doc/images/charts/qlineseries.png" alt="A line chart" width="320"> <img src="doc/images/charts/qbarseries.png" alt="A bar chart" width="320"> <img src="doc/images/charts/qpieseries.png" alt="A pie chart" width="320"></p>

| Class | Notes |
|---|---|
| `QChart` | series, axes, title, legend, themes, margins, plot area, `createDefaultAxes()`, `zoomIn()`, `zoom()`, `scroll()`, `zoomReset()`, `mapToValue()`, `mapToPosition()`, `paint()` to any painter |
| `QChartView` | shows a chart; rubber band zooming; mouse events reach the series |
| `QLineSeries`, `QSplineSeries`, `QScatterSeries` | points, markers, point labels; `replace()` for live data |
| `QAreaSeries` | between two line series, or down to zero |
| `QBarSet`, `QBarSeries`, `QStackedBarSeries`, `QPercentBarSeries`, and the horizontal ones | value labels and their positions, bar width |
| `QPieSeries`, `QPieSlice` | holes, partial circles, exploded slices, labels outside or inside |
| `QValueAxis`, `QLogValueAxis`, `QDateTimeAxis`, `QBarCategoryAxis` | fixed or dynamic ticks, minor grid lines, shades, printf-style label formats, reversed axes |
| `QLegend` | four sides, rectangle, circle or series markers |

Guide: [Using Nt Charts](https://open-nt.github.io/Nt6/nt-charts.html), with pictures of each kind of chart and theme. The [`chart_dashboard`](https://github.com/open-nt/nt6-examples/blob/main/charts/dashboard.cpp) example shows four charts, one of them live.

Differences from Qt: `QChart` is a `QObject` and `QChartView` a `QWidget`, with no graphics scene; no animations, polar charts, box plots, candlesticks, `QCategoryAxis`, `QColorAxis`, model mappers or `QLegendMarker`; labels are drawn upright; a series has at most one axis of each orientation.

### Nt OpenGL: implemented

Nt OpenGL renders with OpenGL in windows, widgets and offscreen, and lets `QPainter` draw with OpenGL. Contexts come from EGL, which Nt loads at run time, so neither building nor running Nt needs an OpenGL library unless a program uses one. Link with `Nt::OpenGL`, or `Nt::OpenGLWidgets` for `QOpenGLWidget`.

| Class | Notes |
|---|---|
| `QOpenGLWindow` | `initializeGL()`, `resizeGL()`, `paintGL()`, `paintUnderGL()`/`paintOverGL()`, `frameSwapped()`, partial updates (blit and blend), `grabFramebuffer()`; a `QPainter` on the window draws with OpenGL |
| `QOpenGLPaintDevice` | `QPainter` through OpenGL into the bound framebuffer: paths (stencil, then cover, both fill rules), pens, gradients, transformations, images, text and clip regions, drawn with the same geometry as the raster engine; antialiased by multisampling |
| `QOpenGLFramebufferObject`, `QOpenGLFramebufferObjectFormat` | texture or multisampled targets with depth and stencil, `toImage()`, `blitFramebuffer()` |
| `QOpenGLBuffer`, `QOpenGLVertexArrayObject` | vertex, index and pixel buffers, shared between copies: `allocate()`, `read()`, `write()`, `map()`, `mapRange()`; vertex array objects with `Binder`, also through `GL_OES_vertex_array_object` |
| `QOpenGLExtraFunctions` (Nt GUI) | the OpenGL ES 3.0 functions on OpenGL ES 3 and desktop OpenGL 3.3: vertex arrays, instancing, blits, multisampled renderbuffers, several render targets, uniform buffers, samplers, queries, syncs, transform feedback |
| `QOpenGLWidget` (`Nt::OpenGLWidgets`) | `initializeGL()`, `resizeGL()`, `paintGL()` into a (multisampled) framebuffer object that is copied onto the widget, so the window needs no OpenGL; `QPainter` inside `paintGL()` draws with OpenGL; `grabFramebuffer()` also when hidden; `aboutToCompose()`, `frameSwapped()`, `aboutToResize()`, `resized()` |

On an NVIDIA RTX 5070 Ti, `painting --bench` draws the flower scene of the QPainter documentation (800×600, 4× multisampling) in 1.5 ms with OpenGL against 9.4 ms in software, and gradients in 0.09 ms against 7.5 ms. With `QSurfaceFormat::setSwapInterval(0)` frames are not held to the display's refresh rate.

Guide: [Using Nt OpenGL](https://open-nt.github.io/Nt6/nt-opengl.html). The [`glwindow`](https://github.com/open-nt/nt6-examples/blob/main/opengl/glwindow.cpp) example renders with OpenGL and QPainter and prints its frame rate, with or without vsync; [`painting --gl`](https://github.com/open-nt/nt6-examples/blob/main/gui/painting.cpp) shows the painter scenes in a `QOpenGLWindow`.

Differences from Qt: EGL only (X11 through XCB, and headless), so no GLX, WGL or CGL yet; no `QOpenGLTexture`; `QOpenGLExtraFunctions` stops at OpenGL ES 3.0; `QOpenGLWidget` reads each frame back with `glReadPixels()` rather than compositing it on the GPU, and its contexts do not share; no `QPainter::beginNativePainting()`; antialiasing needs multisampling.

### Nt Qml: JavaScript and the QML engine

Nt Qml runs JavaScript and QML documents. The JavaScript engine is Nt's own interpreter of ECMAScript 2017 without classes, generators, async functions and destructuring; QObjects take part in scripts with their properties, methods and signals. The QML engine makes objects from documents, with bindings that follow their dependencies, signal handlers, declared properties, signals, functions, aliases and enumerations, C++ types registered with `qmlRegisterType()`, types written in QML (directories, `qmldir` modules, inline components), singletons, and the QtQml types. Link with `Nt::Qml`.

| Class | Notes |
|---|---|
| `QJSEngine`, `QJSValue`, `QJSValueIterator` | evaluate, call, objects and arrays, QObjects with signals connectable from scripts, errors with file and line, `throwError()`, interruption, console and translation extensions, garbage collection |
| `QQmlEngine`, `QQmlContext`, `QQmlComponent` | documents from files, resources or data; contexts and context properties; `beginCreate()`/`completeCreate()`, initial properties; warnings with locations; image providers (`addImageProvider()`) |
| `QQmlApplicationEngine` | loads the main document; `Qt.quit()` and `Qt.exit()` |
| `qmlRegisterType()` and the rest of `<qqml.h>`, `QQmlListProperty`, `QQmlParserStatus` | C++ types, singletons, uncreatable types, QML files as types, default and list properties |
| `QQmlPropertyMap`, `QQmlListReference`, `QQmlExpression`, `QQmlScriptString`, `QJSPrimitiveValue` | keys and values that bindings read and write as properties; list properties from C++; expressions evaluated in a context and scope, with change notifications; unevaluated bindings for C++ properties; JavaScript primitives with the language's arithmetic and comparisons |
| `QtObject`, `Timer`, `Connections`, `Component` | the QtQml module, and the `Qt` object |
| `Settings`, `StandardPaths`, the permission types | `import QtCore` (`Qt6::QmlCore`): properties kept in QSettings, QStandardPaths as URLs, `CameraPermission` and the others |
| `WorkerScript` | `import QtQml.WorkerScript` (`Qt6::QmlWorkerScript`): a script run in a thread of its own, with messages both ways |

Guides: [Using Nt Qml](https://open-nt.github.io/Nt6/nt-qml.html) (JavaScript) and [Using Nt QML](https://open-nt.github.io/Nt6/nt-qml-language.html) (documents). The [`js_scripting`](https://github.com/open-nt/nt6-examples/blob/main/qml/scripting.cpp) and [`hello_qml`](https://github.com/open-nt/nt6-examples/blob/main/qml/hello_qml.cpp) examples show both.

Differences from Qt: interpreted, not compiled; no `Binding`; no JavaScript modules or `.js` imports; no network URLs; `QML_ELEMENT` macros compile but types are registered with `qmlRegisterType()`.

### Nt Quick: QML user interfaces

Nt Quick draws QML user interfaces: items in a `QQuickWindow` or `QQuickView`, drawn by a scene graph on the GPU with QRhi (OpenGL ES 3.0 or OpenGL 3.3) on Android, eglfs, Wayland and X11, and in software elsewhere (linuxfb, Zephyr, or `QT_QUICK_BACKEND=software` on a board with no GPU). On the GPU, rectangles, images and the built-in materials are batched triangles, and text and other painted items are rasterized into textures kept between frames. Link with `Nt::Quick`; documents `import QtQuick` and `QtQuick.Window`.

| Class or type | Notes |
|---|---|
| `QQuickItem`, `QQuickPaintedItem` | the visual tree, geometry, implicit sizes, anchors, focus and key, mouse and hover events, `updatePaintNode()`, painting with QPainter |
| `QQuickWindow`, `QQuickView` | rendering on the GPU with QRhi or in software, chosen at run time; `rhi()`, `swapChain()`, `grabWindow()`, loading a document as the root item |
| `QQuickImageProvider`, `QQuickAsyncImageProvider`, `QQuickImageResponse`, `QQuickTextureFactory` | `image://` sources of `Image` made by C++ code: images, pixmaps and textures, on a thread of the global pool for `asynchronous` images and `ForceAsynchronousImageLoading`, and responses that finish later and are cancelled when the source changes |
| `QQuickItemGrabResult` | `QQuickItem::grabToImage()` from C++ and from QML (`item.grabToImage(function(result) {...}, Qt.size(w, h))`): the item painted in software into an image, also outside a window, `saveToFile()` and an `itemgrabber:` URL for `Image` |
| `QSGNode` and its subclasses, `QSGGeometry`, the flat, vertex-color and texture materials | the scene graph that items give the renderer |
| `Item`, `Rectangle`, `Text`, `TextInput`, `TextEdit`, `Image`, `MouseArea`, `Keys`, `KeyNavigation`, `FocusScope` | the visual types, their input and focus; `TextEdit` edits plain, rich and Markdown text, and its `TextDocument` loads and saves files |
| `TapHandler`, `DragHandler`, `HoverHandler`, `WheelHandler`, `PinchHandler`, `PointHandler` | pointer handlers: taps, double taps and long presses, drags with axis limits, hover and cursors, wheel steps written to a property, two-finger pinch to scale and rotate |
| `BorderImage`, `AnimatedImage`, `Flipable`, `Shortcut`, `Rotation`, `Scale`, `Translate` | nine-patch images with stretched, repeated or rounded tiles; animated GIF and WebP; an item with a front and a back that shows the side its transform faces; key shortcuts for a window or the application; `Item.transform` |
| `Column`, `Row`, `Grid`, `Flow`, `Repeater`, `Loader`, `Window` | positioners, delegates, components loaded on demand, windows declared in QML |
| `State`, `Transition`, `PropertyChanges`, the animations, `Behavior` | states, transitions and animations, also as value sources (`NumberAnimation on x`); `RotationAnimation` (clockwise, counterclockwise or the shortest way), `SmoothedAnimation` and `SpringAnimation`, which keep their speed when a `Behavior` retargets them, and `FrameAnimation` |
| `FontMetrics`, `TextMetrics`, `FontLoader`, `SystemPalette` | font and text metrics, fonts loaded from files and resources, the colors of the application palette |
| `Flickable`, `ListView`, `GridView`, `PathView`, `ListModel`, `ListElement` | dragging, flicking and the wheel with bounds that overshoot and come back; views that make delegates only for the entries in view, with a current item, a highlight, a header and footer, keys and `positionViewAtIndex()`; a path view with `PathAttribute` values, highlight ranges and snapping; list models written in QML or filled from scripts |
| `TableView`, `TreeView` | the cells of a table model made only for the part in view, with row and column spacing, size providers that can hide rows and columns, `setColumnWidth()`, `syncView`, `positionViewAtCell()`, selection and a current cell from the mouse and the keys through an `ItemSelectionModel`, resizing by dragging, editing with `TableView.editDelegate`; a tree model shown as rows that expand and collapse, from the program, the keys and a double click, with `expandRecursively()`, `expandToIndex()`, `depth()` and `rootIndex` |
| `ObjectModel`, `DelegateModel`, `Instantiator`, `ItemSelectionModel` (also `import QtQml.Models`, `Qt6::QmlModels`) | items that a view or a `Repeater` shows as they are, with `ObjectModel.index`; a model and its delegate as one object, with `rootIndex` to show the children of an item of a tree; `DelegateChooser` (also `import Qt.labs.models`) to pick a delegate by role, row or column; objects made from a delegate for each entry of a model, without a visual parent; the selection and current item of a model |

`import QtQuick.Layouts` gives `RowLayout`, `ColumnLayout`, `GridLayout` and `StackLayout`, with the `Layout` attached properties: minimum, preferred and maximum sizes, `fillWidth` and `fillHeight`, `alignment`, margins, stretch factors, and the cell, row and column spans of a grid. They are part of `Nt::Quick` (also `Qt6::QuickLayouts`).

`import QtQuick.Controls` (or `QtQuick.Controls.Basic`) gives the controls, drawn in one built-in light look. They are part of `Nt::Quick` (also `Qt6::QuickControls2`). `QQuickStyle` (`<QtQuickControls2/QQuickStyle>`) takes the style from `setStyle()`, `-style` or `QT_QUICK_CONTROLS_STYLE` and reports it with `name()`, but every style draws as Basic.

| Types | Notes |
|---|---|
| `Button`, `ToolButton`, `RoundButton`, `CheckBox`, `RadioButton`, `Switch`, `ButtonGroup` | clicks, `pressed` and `checked`, tristate check boxes, exclusive groups, `autoRepeat`, keys |
| `Slider`, `ProgressBar`, `BusyIndicator`, `SpinBox`, `TextField`, `TextArea` | ranges with `stepSize` and `snapMode`, editable spin boxes, text entry with placeholder text; multi-line plain text with wrapping, undo and redo, in a `ScrollView` or with `TextArea.flickable` |
| `ComboBox` | models of numbers, string lists, arrays of objects with `textRole` and `valueRole`, `find()`, keys and wheel |
| `Label`, `Pane`, `Frame`, `GroupBox`, `ToolBar`, `Page`, `TabBar`, `TabButton` | containers with padding, a page's header and footer, tabs |
| `Popup`, `Dialog`, `StackView`, `ApplicationWindow` | popups with close policies and modality, dialogs with standard buttons, `push()` and `pop()`, a window's menu bar, header and footer |
| `Menu`, `MenuItem`, `MenuSeparator`, `MenuBar`, `MenuBarItem`, `Action`, `ActionGroup` | menus of items, actions and cascading sub-menus with keys, `popup()` at a point; a window's menu bar; actions shared by buttons and menus, exclusive groups |
| `ScrollBar`, `ScrollIndicator`, `ScrollView` | bars attached to any `Flickable` (`ScrollBar.vertical`) that follow it and drag it; a pane that scrolls its content, or the `ListView` inside it |
| `ItemDelegate`, `CheckDelegate`, `RadioDelegate`, `SwitchDelegate`, `SwipeDelegate` | rows for views, with the indicator at the right-hand end; rows swiped aside to show items behind them |
| `HorizontalHeaderView`, `VerticalHeaderView`, `TableViewDelegate`, `TreeViewDelegate` | headers that follow a `TableView` and show the header data of its model, resizing its columns or rows by dragging; cells that show the display role and the selection; tree cells indented by depth, with an indicator that expands and collapses the row |
| `MonthGrid`, `DayOfWeekRow`, `WeekNumberColumn`, `CalendarModel` | the days of a month in the locale's week, the names of the week days, ISO week numbers, a model of the months between two dates |
| `RangeSlider`, `Dial`, `Tumbler`, `DelayButton`, `ToolSeparator` | two handles that keep their order; a knob turned round or dragged; a wheel of entries; a button held down to act |
| `ToolTip`, `Drawer` | tool tips for any item (`ToolTip.text`, `ToolTip.visible`) with a delay and a timeout; a panel from an edge of the window, dragged open from that edge |

`import QtQuick.Dialogs` gives `MessageDialog`, `ColorDialog`, `FontDialog`, `FileDialog` (open one or several files, or save one, with name filters and a default suffix) and `FolderDialog`. They open in the window they belong to, drawn with the controls; there are no native dialogs. They are part of `Nt::Quick` (also `Qt6::QuickDialogs2`).
| `Container`, `SwipeView`, `PageIndicator`, `DialogButtonBox`, `SplitView` | pages changed by swiping, with `SwipeView.isCurrentItem`; dots for the pages; a row of standard buttons with roles; items with handles that resize them, with the `SplitView` attached sizes |

`import QtQuick.Shapes` gives `Shape` and `ShapePath`, which draw vector paths filled with colours or `LinearGradient`, `RadialGradient` and `ConicalGradient` and stroked with solid or dashed pens, from the path elements of `QtQuick`: `PathLine`, `PathQuad`, `PathCubic`, `PathArc`, `PathAngleArc`, `PathCurve`, `PathSvg`, `PathPolyline`, `PathMultiline`, `PathRectangle`, `PathText` and `PathMove`. `Canvas` draws with the HTML canvas API: paths, arcs, transformations, gradients and patterns, text, images, image data, shadows, clipping and compositing. They suit gauges, compass roses and symbols on vehicle displays, and are part of `Nt::Quick` (also `Qt6::QuickShapes`).

Guide: [Using Nt Quick](https://open-nt.github.io/Nt6/nt-quick.html).

Differences from Qt: no groups of `DelegateModel`, `TableView` without moving rows and columns or animated positioning, and views without sections, snapping, highlight ranges or add and remove transitions; no `LayoutMirroring`; Controls have no styles other than the built-in look (no Material, Universal, Fusion or Imagine); header views cannot move columns or rows, and `TableViewDelegate` has no built-in editor; drawers, swipe views and tool tips move without animation, and action shortcuts are not bound to keys; no `ShaderEffect`, `ShaderEffectSource` or `CustomParticle`, and no WebGL in `Canvas`; pointer handlers see no tablets or touchpad gestures, and filtering items such as `Flickable` do not see what goes to handlers; one render thread, and no Vulkan, Metal or Direct3D.

### Nt Quick 3D: 3D scenes in QML

Nt Quick 3D draws 3D scenes declared in QML: `import QtQuick3D` gives `View3D`, `SceneEnvironment`, `Node`, `Model`, the cameras, the lights, `PrincipledMaterial`, `DefaultMaterial` and `Texture`, and `import QtQuick3D.AssetUtils` gives `RuntimeLoader`, which shows glTF 2.0 files read with Nt glTF. Link with `Nt::Quick3D` (also `Qt6::Quick3D`). `View3D.pick()` finds the model under a point, for touch screens; C++ can give models their meshes (`QQuick3DGeometry`) and textures their pixels (`QQuick3DTextureData`). Nt Quick gives QML the `vector2d`, `vector3d`, `vector4d` and `quaternion` value types and `Qt.vector3d()` and its companions.

Nt draws the scenes in software with a renderer of its own (depth buffer, clipping, perspective-correct texturing, metallic-roughness shading of directional, point and spot lights, transparency and supersampling), so a view works the same with OpenGL or without, on every platform and in tests. Not yet: shadows, image-based lighting and sky boxes, post-processing effects, custom materials, instancing, skinning and morphing, `Repeater3D` and `Loader3D`, particles, the helpers, and a renderer on the GPU. Guide: [Using Nt Quick 3D](https://open-nt.github.io/Nt6/nt-quick3d.html); example: [`vehicle_view`](https://github.com/open-nt/nt6-examples/blob/main/quick3d/vehicle_view.cpp).

### Nt FM: FM synthesis for game audio

Nt FM has no Qt counterpart. It synthesises game sound effects in real time with four-operator FM, so a game ships JSON patches of a few hundred bytes instead of WAV files, and each play can vary in pitch and texture. Link with `Nt::FM`; it needs only Nt Core.

| Class | Notes |
|---|---|
| `QtFM::Engine` | real-time voices with stealing by priority, level and age; lock-free, allocation-free audio thread; sample-accurate delayed starts; buses and master gain with a soft-clip limiter; `render()` for pull mode; `renderToWav()` |
| `QtFM::Patch` | JSON and CBOR, seeded random variance per play, generators for nine categories (native or within a chip's limits), mutation, `fitsChip()`, AdLib SBI import |
| `QtFM::VoiceHandle` | weak handle: stop, and smoothed pitch, gain, pan, filter, LFO and modulation index |
| `QtFM::AudioOutput` | backend interface; ALSA (loaded at run time) is the default on Linux |
| `QtFM::ChipCore`, `QtFM::Chip` | Nt FM's own clean-room OPL2 and OPL3 emulation, run in the engine's render; sample-accurate register writes; OPL patches play on chip channels through `play()` |
| `QtFM::MusicPlayer` | VGM/VGZ, DRO and IMF music on OPL2/OPL3 cores of its own, with loop points |
| `FmSound`, `FmSoundBank`, `FmSequence`, `FmMusic`, `FmPatch`, `FmEngine` (QML, `Nt::FMQml`) | `import QtFM`: a sound is one element, with pitch, gain and pan bound live, random pitch per play and an instance cap |
| `QtFM::MidiFile`, `QtFM::MidiPlayer` | Standard MIDI Files (formats 0-2, tempo maps, sustain pedal, volume, pan, bend) played with a built-in General MIDI bank of FM instruments and drums, or on the emulated OPL3 as a Sound Blaster would; controller changes reach sounding notes; streamed sample-accurately |
| `QtFM::PatchBank`, `QtFM::Sequence` | named sets of patches in JSON or CBOR, AdLib IBK banks and SBI export, C headers for targets without files; notes on a tempo grid, each starting on its exact sample |

The synthesiser: eight OPN/OPM algorithms or the two OPL connections, the OPL2 waveforms plus square, saw and triangle, DAHDSR envelopes with curvature, pitch envelope, slide and arpeggio, one LFO, white and NES-style LFSR noise, a state-variable filter with sweep, and a bit crusher.

Guide: [Using Nt FM](https://open-nt.github.io/Nt6/nt-fm.html), with the patch format. The [`fmplay`](https://github.com/open-nt/nt6-examples/blob/main/fm/fmplay.cpp) example plays, generates, renders and benchmarks sounds and music; [`fmqml`](https://github.com/open-nt/nt6-examples/blob/main/fm/fmqml.cpp) does it from a QML document.

Not yet: OPLL, OPN2, OPM and SN76489 emulation (so no Mega Drive or MSX music), RAD files, the fixed-point path for microcontrollers without an FPU, oversampling, and backends other than ALSA and, on Zephyr, the audio codec (`CONFIG_NT_FM`, played through Nt Multimedia on the MIMXRT1170-EVKB's WM8962).

### Nt Multimedia: audio and cameras

Nt Multimedia has the audio and camera parts of Qt Multimedia. Link with `Nt::Multimedia` (or `Qt6::Multimedia`); it needs Nt Core and Nt GUI. On Linux it uses ALSA, loaded at run time, so it builds without ALSA's headers and reaches PipeWire and PulseAudio through ALSA's `default` device, and Video4Linux2 for cameras.

| Class | Notes |
|---|---|
| `QAudioFormat`, `QtAudio` (`QAudio`) | sample rate, channel count or configuration, `UInt8`/`Int16`/`Int32`/`Float` samples, byte, frame and duration conversions; the state and error enums and `convertVolume()` |
| `QMediaDevices`, `QAudioDevice`, `QCameraDevice`, `QCameraFormat` | the audio inputs and outputs and the cameras, the default ones first, with each camera's formats, sizes and frame rates; `audioInputsChanged`/`audioOutputsChanged`/`videoInputsChanged` when a device is plugged in or out |
| `QAudioSink`, `QAudioSource` | raw samples played or recorded in pull mode (from or to a `QIODevice`) or push mode, with suspend and resume, buffer size, volume, processed and elapsed time; a worker thread does the blocking I/O |
| `QSoundEffect` | a WAV file held in memory and played with low latency, with loops (or `Infinite`), volume and mute |
| `QMediaPlayer`, `QAudioOutput` | WAV files, and with FFmpeg (`-DNT_MULTIMEDIA_FFMPEG=AUTO`, the default, `ON` or `OFF`; linked dynamically, LGPL) video and compressed audio, played from disk, a resource or a `QIODevice`: video to a `QVideoSink`, `QVideoWidget` or `QGraphicsVideoItem`, synchronised to the audio, decoded with VA-API where the GPU can (`NT_MEDIA_HWDECODE=auto|vaapi|none`, `NT_MEDIA_VAAPI_DEVICE`) and in software otherwise; play, pause, stop, seeking, loops, playback rate (pitch follows speed), position and duration, metadata, status and errors; the output sets the device, volume and mute |
| `QAudioDecoder`, `QAudioBuffer`, `QAudioFrame` | WAV files decoded into buffers, converted to another sample format, channel count or (by linear interpolation) sample rate; buffers that share their samples, read as typed frames (`S16S`, `F32M`, ...) |
| `QMediaCaptureSession`, `QCamera`, `QVideoSink` | a camera streaming to a sink from a thread of its own, in a chosen or automatic format, with errors when it fails or is unplugged; the microphone played back on an audio output |
| `QVideoWidget` (`Nt::MultimediaWidgets`) | a widget that shows a camera, scaled with the aspect ratio kept, stretched or cropped, drawn with `QPainter`; full screen |
| `QVideoFrame`, `QVideoFrameFormat` | frames in memory that share their pixels: mapping, planes, start and end times, rotation and mirroring; `toImage()` from packed RGB, YUYV, UYVY, NV12, NV21, P010, YUV420P, YV12, YUV422P, grey and JPEG, in BT.601 or BT.709 and video or full range |
| `QImageCapture` | pictures taken from the camera's stream, scaled to a resolution if set, as a `QImage` or saved as JPEG or PNG |
| `QAudioHeadset` (Nt only) | the microphone of a headset on the board's codec: `setMicrophoneImpedance()` picks the bias and gain for a dynamic (below 1 kΩ) or electret microphone, with the bias level, the gain (−23.25 to +54 dB on the WM8962), the codec channel and input pin also settable, and `microphoneConnectedChanged`/`buttonPressedChanged` from the codec's sensing; on Zephyr with the WM8962 (MIMXRT1170-EVKB), and on Linux through the ALSA mixer (boost and capture volume, input source, jack detection; bias and button where the driver has them) |
| `QMediaRecorder`, `QAudioInput`, `QMediaFormat`, `QMediaMetaData` | the microphone recorded to a WAV file, with pause, duration, numbered files in a folder and text tags (title, artist, date, ...) in its `LIST/INFO` chunk; the input sets the device, gain and mute |
| QML: `import QtMultimedia` (`Nt::MultimediaQuick`) | `MediaPlayer` (with `autoPlay`), `VideoOutput`, `AudioOutput`, `AudioInput`, `CaptureSession`, `Camera`, `ImageCapture` (a `preview` that an `Image` shows, `saveToFile()`), `MediaRecorder`, `SoundEffect` and `MediaDevices`, whose devices and formats scripts read field by field. `VideoOutput` draws with `QPainter`: fill mode, quarter-turn orientation, mirroring, `sourceRect`, `contentRect`, `endOfStreamPolicy` and `clearOutput()`. A target that links Nt Multimedia and Nt Quick gets the module, as a Qt application does |

WAV files with 8, 16, 24 or 32-bit integer or 32 or 64-bit floating-point samples, up to 8 channels, can be played and decoded. Guide: [Using Nt Multimedia](https://open-nt.github.io/Nt6/nt-multimedia.html). Examples: [`audiodevices`](https://github.com/open-nt/nt6-examples/blob/main/multimedia/audiodevices.cpp) lists the devices and plays a tone, [`audioplayer`](https://github.com/open-nt/nt6-examples/blob/main/multimedia/audioplayer.cpp) plays a WAV file, [`camera`](https://github.com/open-nt/nt6-examples/blob/main/multimedia/camera.cpp) lists the cameras, streams and saves a picture, [`viewfinder`](https://github.com/open-nt/nt6-examples/blob/main/multimedia/viewfinder.cpp) shows a camera in a window, [`recorder`](https://github.com/open-nt/nt6-examples/blob/main/multimedia/recorder.cpp) records the microphone, and [`decoder`](https://github.com/open-nt/nt6-examples/blob/main/multimedia/decoder.cpp) decodes a file to 16 kHz mono.

On Zephyr the audio classes (not cameras, `QMediaPlayer` or `QMediaRecorder`) work through the I2S and audio codec drivers.

Not yet: video playback and recording (no video codecs), compressed audio (MP3, AAC, Ogg, FLAC), GPU drawing of video, `ScreenCapture` and `WindowCapture`, camera controls (focus, zoom, exposure), pitch-preserving playback rates, and backends other than ALSA, Video4Linux2 and Zephyr's audio drivers.

### Essentials

| Qt module | Nt library | Done |
|---|---|---|
| Qt Core | Nt Core | ✔ (partial, see Status) |
| Qt D-Bus | Nt D-Bus | ✔ (see Status) |
| Qt GUI | Nt GUI | ✔ (partial, see Status) |
| Qt Network | Nt Network | ✔ (partial, see Status) |
| Qt Qml | Nt Qml | ✔ (partial, see Status) |
| Qt Qml Core | Nt Qml Core | ✔ (part of Nt Qml: `Settings`, `StandardPaths`, the permission types) |
| Qt Qml WorkerScript | Nt Qml WorkerScript | ✔ (part of Nt Qml) |
| Qt Qml Models | Nt Qml Models | ✔ (partial, part of Nt Quick: `ListModel`, `ObjectModel`, `DelegateModel`, `Instantiator`, `ItemSelectionModel`) |
| Qt Quick | Nt Quick | ✔ (partial, see Status) |
| Qt Quick Controls | Nt Quick Controls | ✔ (partial, part of Nt Quick) |
| Qt Quick Dialogs | Nt Quick Dialogs | ✔ (part of Nt Quick: `MessageDialog`, `ColorDialog`, `FontDialog`, `FileDialog`, `FolderDialog`, drawn with Nt Quick Controls, not native) |
| Qt Quick Layouts | Nt Quick Layouts | ✔ (part of Nt Quick) |
| Qt Quick Test | Nt Quick Test | ✔ (`TestCase`, `SignalSpy`, `QUICK_TEST_MAIN`; reports as Nt Test does. Guide: [Using Nt Quick Test](https://open-nt.github.io/Nt6/nt-quicktest.html)) |
| Qt Test | Nt Test | ✔ |
| Qt Widgets | Nt Widgets | ✔ (partial, see Status) |

### Add-ons

| Qt module | Nt library | Done |
|---|---|---|
| Qt Active Qt | Nt Active Qt |  |
| (none, [Nt Only](#nt-only)) | Nt Barcode | ✔ |
| (none, [Nt Only](#nt-only)) | Nt Flags | ✔ (partial) |
| Qt Bluetooth | Nt Bluetooth | ✔ (every class of Qt Bluetooth on Linux, through BlueZ over Nt D-Bus and the kernel's Bluetooth sockets: device and service discovery, `QBluetoothSocket` and `QBluetoothServer` over RFCOMM and L2CAP, `QBluetoothLocalDevice`, and Bluetooth Low Energy as central and peripheral; Low Energy in the central role and RFCOMM client sockets on Android, through `android.bluetooth`. Guide: [Using Nt Bluetooth](https://open-nt.github.io/Nt6/nt-bluetooth.html)) |
| Qt Canvas Painter | Nt Canvas Painter |  |
| Qt CoAP | Nt CoAP | ✔ (`QCoapClient` with GET, PUT, POST and DELETE, confirmable messages retransmitted with back-off, separate responses, Block1 and Block2 transfers (RFC 7959), observation with freshness checks (RFC 7641), discovery at a server or a multicast group (RFC 6690) and forward proxies; checked against aiocoap. No DTLS: `coaps` and the secure modes are refused. |
| Qt Concurrent | Nt Concurrent | ✔ |
| (none, [Nt Only](#nt-only)) | Nt FM | ✔ (see Status) |
| Qt Feedback (Qt 5 only, [Nt Only](#nt-only)) | Nt Feedback | ✔ (haptics: `QFeedbackHapticsEffect`, `QFeedbackActuator` and the theme effects of `QFeedbackEffect`; the vibrator of an Android device, no actuators on the other platforms yet; no file effects, envelope or period) |
| Qt Gamepad (Qt 5 only, [Nt Only](#nt-only)) | Nt Gamepad | ✔ (Linux) |
| (none, [Nt Only](#nt-only)) | Nt GPIO | ✔ |
| Qt Graphs | Nt Graphs | ✔ 2D (part of Nt Quick, also `Qt6::Graphs`: `GraphsView` with value, category and date axes, line, spline, scatter, area, bar and pie series, `GraphsTheme` and its themes, delegates, selection, dragging, pan and zoom, and the model mappers; colours and layout matched to what Qt Graphs draws; QML only, as the C++ class names are those of Nt Charts; no 3D) |
| Qt GRPC | Nt GRPC | ✔ (clients: `QGrpcHttp2Channel` over Nt's own HTTP/2 (`http` with prior knowledge, `https` with ALPN, `unix` sockets), `QGrpcClientBase`, `QGrpcCallReply`, `QGrpcServerStream`, `QGrpcClientStream`, `QGrpcBidiStream`, `QGrpcStatus`, `QGrpcCallOptions`, `QGrpcChannelOptions` (deadlines, metadata, TLS), `QGrpcSerializationFormat` (binary and JSON), `QAbstractGrpcChannel` for channels of your own; `ntgrpcgen` with `qt_add_grpc()` generating the clients of the services of `.proto` files without `protoc`. No server, compression or QML. Guide: [Using Nt GRPC](https://open-nt.github.io/Nt6/nt-grpc.html)) |
| Qt Help | Nt Help |  |
| Qt HTTP Server | Nt HTTP Server | ✔ (see Status) |
| Qt Image Formats | Nt Image Formats | ✔ (built into Nt GUI rather than plugins: TIFF (pages, strips and tiles, none/PackBits/LZW/Deflate, read and write), WebP (still and animated, through the system's libwebp loaded at run time), ICNS, TGA (read) and WBMP; `QImageReader` reads files of several images (`imageCount()`, `nextImageDelay()`, `loopCount()`). No MNG or JPEG 2000) |
| Qt Lottie Animation | Nt Lottie Animation |  |
| Qt Multimedia | Nt Multimedia | ✔ (audio and cameras, Linux; see Status) |
| Qt Network Authorization | Nt Network Authorization | ✔ (OAuth 2.0: `QOAuth2AuthorizationCodeFlow` with PKCE, `QOAuth2DeviceAuthorizationFlow` (RFC 8628), `QAbstractOAuth2` (refresh, auto refresh, OpenID Connect nonce and ID token, request modifiers), `QOAuthHttpServerReplyHandler`, `QOAuthOobReplyHandler`. No OAuth 1 or URI scheme handler. Guide: [Using Nt Network Authorization](https://open-nt.github.io/Nt6/nt-networkauth.html)) |
| Qt NFC | Nt NFC |  |
| Qt OPC UA | Nt OPC UA |  |
| Qt OpenGL | Nt OpenGL | ✔ (see Status) |
| Qt OpenGL Widgets | Nt OpenGL Widgets | ✔ (`QOpenGLWidget`; see Nt OpenGL in Status) |
| Qt Positioning | Nt Positioning | ✔ (`QGeoCoordinate`, `QGeoRectangle`, `QGeoCircle`, `QGeoPath`, `QGeoPolygon`, `QGeoAddress`, `QGeoLocation`, `QGeoPositionInfo`, `QGeoSatelliteInfo`, `QGeoPositionInfoSource`, `QNmeaPositionInfoSource`, `QGeoSatelliteInfoSource`, `QNmeaSatelliteInfoSource`; in QML (`import QtPositioning`) `PositionSource` (from a named source, an NMEA log or stream with `nmeaSource`, or the source `nmea`), `Position`, `SatelliteSource`, `Address`, `Location`, `PluginParameter`, the `QtPositioning` singleton and the value types `coordinate`, `geoShape`, `geoRectangle`, `geoCircle`, `geoPath`, `geoPolygon` and `geoSatelliteInfo`. Guide: [Using Nt Positioning](https://open-nt.github.io/Nt6/nt-positioning.html)) |
| Qt Print Support | Nt Print Support | ✔ (`QPrinter`, `QPrinterInfo`, `QPrintDialog`, `QPageSetupDialog`, `QPrintPreviewDialog`, `QPrintPreviewWidget`; CUPS on Linux through its command line tools, PDF everywhere. Guide: [Using Nt Print Support](https://open-nt.github.io/Nt6/nt-printsupport.html)) |
| Qt Protobuf | Nt Protobuf | ✔ (`QProtobufMessage`, `QProtobufSerializer` (binary, byte-compatible with `protoc`, unknown fields kept), `QProtobufJsonSerializer` (proto3 JSON mapping), the `QtProtobuf` scalar types, and `ntprotobufgen` with `qt_add_protobuf()` generating Qt-style message classes from proto2 and proto3 files without needing `protoc`: nested types, enums, repeated, packed, maps, oneof, optional, imports; the well-known types built in (`Nt Protobuf Well-Known Types`: `Timestamp`, `Duration`, `QtProtobuf::Any`, `Struct`/`Value`, `FieldMask`, wrappers, with their JSON forms), `property()` on every field and `QProtobufRepeatedIterator`; no QML yet (gRPC is Nt GRPC). Guide: [Using Nt Protobuf](https://open-nt.github.io/Nt6/nt-protobuf.html)) |
| Qt Qml Compiler | Nt Qml Compiler |  |
| Qt Qml Design Support | Nt Qml Design Support |  |
| Qt Qml Network | Nt Qml Network | ✔ (part of Nt Qml, also `Qt6::QmlNetwork`: `XMLHttpRequest`, `QQmlNetworkAccessManagerFactory` and `QQmlEngine::networkAccessManager()`, documents and `XmlListModel` sources at http(s) URLs, and the `NetworkInformation` singleton of `import QtNetwork`; documents are fetched synchronously, no `responseXML` or binary responses) |
| Qt Qml XmlListModel | Nt Qml XmlListModel | ✔ (part of Nt Qml: `XmlListModel`, `XmlListModelRole`; local files, resources, http(s) URLs and text) |
| Qt Quick 3D | Nt Quick 3D | ✔ (partial: `View3D`, `SceneEnvironment`, `Node`, `Model` with the built-in meshes or C++ geometry (`QQuick3DGeometry`), the perspective, orthographic and custom cameras, directional, point and spot lights, `PrincipledMaterial`, `DefaultMaterial`, `Texture` with image files or C++ texture data (`QQuick3DTextureData`), picking, and `RuntimeLoader` for glTF files; drawn in software, with no shadows, image-based lighting, effects or custom materials. Guide: [Using Nt Quick 3D](https://open-nt.github.io/Nt6/nt-quick3d.html)) |
| Qt Quick 3D Physics | Nt Quick 3D Physics |  |
| Qt Quick Effects | Nt Quick Effects | ✔ (part of Nt Quick, also `Qt6::QuickEffects`: `MultiEffect` with colour changes, blur, shadow and masks, and `RectangularShadow`, computed on the CPU with blur widths matched to Qt's; `layer.enabled` and `layer.effect` on every item, and `Qt.vector2d/3d/4d()`; no custom shaders) |
| Qt Quick Particles | Nt Quick Particles | ✔ (part of Nt Quick, also `Qt6::QuickParticles`: `ParticleSystem`, groups, emitters and trails, directions and shapes, `ImageParticle` with colours, rotation, sprites and entry effects, `ItemParticle`, and the affectors including scripted ones; simulated on the CPU, with the motion of the affectors and the look of the particles matched to Qt's; no `CustomParticle`) |
| Qt Quick Timeline | Nt Quick Timeline | ✔ (part of Nt Quick: `Timeline`, `KeyframeGroup`, `Keyframe`, `TimelineAnimation` with `pingPong`; no `keyframeSource`) |
| Qt Quick Widgets | Nt Quick Widgets | ✔ (`QQuickWidget`; the scene is drawn in software into the widget) |
| Qt Remote Objects | Nt Remote Objects | ✔ (`QRemoteObjectNode`, `QRemoteObjectHost`, `QRemoteObjectRegistryHost` and `QRemoteObjectRegistry`, replicas generated by `ntrepc` from `.rep` files with `qt_add_repc_sources()`, `qt_add_repc_replicas()` and `qt_add_repc_merged()` (`PROP` with every modifier, `SLOT`, `SIGNAL`, `ENUM`, `POD`), `QRemoteObjectDynamicReplica` with a meta-object built at run time, any QObject as a source, `QRemoteObjectPendingReply`, `QRemoteObjectPendingCallWatcher`, persisted properties and heartbeats; `tcp://` and `local:` addresses or any `QIODevice`. Nodes speak a protocol of Nt's own, not Qt's. No model replicas, `CLASS` sub-objects, proxies or QML. Guide: [Using Nt Remote Objects](https://open-nt.github.io/Nt6/nt-remoteobjects.html)) |
| Qt SCXML | Nt SCXML | ✔ (`QScxmlStateMachine` reading W3C SCXML documents at run time with `fromFile()`/`fromData()`: `<state>`, `<parallel>`, `<final>`, `<history>`, `<initial>`, `<transition>`, `<onentry>`/`<onexit>`, `<datamodel>`, `<donedata>` and the executable content `<raise>`, `<send>` (delays, `#_internal`, `qt:signal`), `<log>`, `<assign>`, `<cancel>`, `<if>`, `<foreach>`, `<script>`; the null and ECMAScript data models (`QScxmlNullDataModel`, `QScxmlEcmaScriptDataModel` on the JavaScript engine of Nt Qml), early and late binding, `connectToState()`, `connectToEvent()`, `submitEvent()`, `QScxmlEvent`, `QScxmlError`. No `<invoke>`, `qscxmlc`, C++ data model or QML. Guide: [Using Nt State Machine and Nt SCXML](https://open-nt.github.io/Nt6/nt-statemachine.html)) |
| Qt Sensors | Nt Sensors | ✔ (all 18 sensor types of Qt 6 with their readings and filters, `QSensorManager` and `QSensorBackend` for sensors of your own; Linux Industrial I/O devices and the ACPI lid, Android sensors and Zephyr sensor drivers; orientation, tilt, rotation, compass, altimeter and light level computed from the base sensors where the platform has none; polled at the data rate; in QML (`import QtSensors`) every sensor and reading by its QML name and the `QmlSensors` singleton; no gestures or plugins. Guide: [Using Nt Sensors](https://open-nt.github.io/Nt6/nt-sensors.html)) |
| Qt Serial Bus | Nt SerialBus | ✔ (CAN: `QCanBus`, `QCanBusDevice`, `QCanBusDeviceInfo`, `QCanBusFrame`, `QCanBusFactory`; backends `socketcan` (Linux, CAN FD, filters, error frames, kernel time stamps), `zephyrcan` (Zephyr CAN drivers, bit rates, loopback, bus status, reset) and `virtualcan` (in-process bus); `QCanFrameProcessor`, `QCanDbcFileParser` and the signal, message and unique identifier descriptions (Intel and Motorola signals, floats, text, nested multiplexing); Modbus clients and servers over TCP (`QModbusTcpClient`, `QModbusTcpServer`) and RTU (`QModbusRtuSerialClient`, `QModbusRtuSerialServer`); no vendor CAN backends, Modbus ASCII or Read Device Identification. Guide: [Using Nt SerialBus](https://open-nt.github.io/Nt6/nt-serialbus.html)) |
| Qt MQTT | Nt Mqtt | ✔ (`QMqttClient`, `QMqttSubscription`, `QMqttMessage`, `QMqttTopicName`, `QMqttTopicFilter`: MQTT 5, 3.1.1 and 3.1 over TCP, TLS or any `QIODevice`, QoS 0/1/2 both ways, retained messages, last will, keep-alive; MQTT 5 properties (`QMqttConnectionProperties`, `QMqttPublishProperties`, `QMqttSubscriptionProperties` and the rest), reason codes, topic aliases and enhanced authentication; also on Zephyr. No resending after a reconnect. Guide: [Using Nt Mqtt](https://open-nt.github.io/Nt6/nt-mqtt.html)) |
| — (Nt only) | Nt Device | `QWatchdog` (Linux `/dev/watchdog`, Zephyr watchdog drivers; auto-feed from the event loop, reset cause) and `QFirmwareUpdate` (MCUboot images into `slot1_partition` on Zephyr with test boot and confirm; a file or partition on Linux). Guide: [Using Nt Device](https://open-nt.github.io/Nt6/nt-device.html) |
| — (Nt only) | Nt Cast | `QtCast::Discovery`, `QtCast::Device`, `QtCast::MediaController`: finds Cast devices (mDNS, IPv4), connects over TLS (devices are not authenticated), volume, launching and stopping applications, messages of custom receivers, and loading, playing, pausing, seeking and stopping media on the Default Media Receiver. No queues, text tracks or IPv6. Guide: [Using Nt Cast](https://open-nt.github.io/Nt6/nt-cast.html) |
| — (QtZeroConf library) | Nt ZeroConf | `QZeroConf`, `QZeroConfServiceData`: browsing for a type of service (IPv4, IPv6 or both), with address, port, host and TXT record, and publishing one, with another name if it is taken. Linux with the Avahi daemon only. Guide: [Using Nt ZeroConf](https://open-nt.github.io/Nt6/nt-zeroconf.html) |
| — (Nt only) | Nt Restconf | `QRestconfClient`, `QRestconfRequest`, `QRestconfReply`, `QRestconfError`, `QRestconfEventStream`, `QRestconfYangPatch`: a RESTCONF client (RFC 8040) with data in JSON or XML, YANG Patch (RFC 8072) and datastores (RFC 8527). No server. Guide: [Using Nt Restconf](https://open-nt.github.io/Nt6/nt-restconf.html) |
| — (Nt only) | Nt Netconf | `QNetconfClient`, `QNetconfReply`, `QNetconfError`, `QNetconfFilter`, `QNetconfSchemaLoader`: a NETCONF client over SSH (needs the `ssh` program; not on Windows), TLS (RFC 7589) or a connection of your own. No server, and no functions for the operations of RFC 8526. Guide: [Using Nt Netconf](https://open-nt.github.io/Nt6/nt-netconf.html) |
| — (Nt only) | Nt Yang | `QYangContext`, `QYangError`: YANG modules, validation and conversion between JSON and XML. `must`, `when` and the targets of references are not checked. Guide: [Using Nt Yang](https://open-nt.github.io/Nt6/nt-yang.html) |
| Qt Installer Framework | Nt Installer | `QInstaller::PackageManagerCore`, `Component`, `Operation`, `Settings`; `ntinstallerbase`, `ntbinarycreator`, `ntarchivegen`. Offline installers on Linux from the command line (`install`, `remove`, `purge`, `list`, `search`), dependencies, licenses, 18 operations with undo, rollback of a failed installation; archives are tar (gzip, xz, Zstandard) and zip. No scripts, repositories, updates, wizard, 7z, desktop operations or elevation yet, and the installer binary has its own layout. Guide: [Using Nt Installer](https://open-nt.github.io/Nt6/nt-installer.html) |
| Qt Serial Port | Nt Serial Port | ✔ (POSIX terminals on Linux; the UARTs of Zephyr with `CONFIG_NT_SERIALPORT`) |
| Qt Shader Tools | Nt Shader Tools |  |
| Qt Spatial Audio | Nt Spatial Audio |  |
| Qt SQL | Nt SQL | ✔ |
| Qt State Machine | Nt State Machine | ✔ (`QStateMachine`, `QState` (exclusive and parallel children), `QFinalState`, `QHistoryState` (shallow and deep), `QAbstractTransition` (external and internal), `QSignalTransition`, `QEventTransition`, `QStateMachine::SignalEvent` and `WrappedEvent`; the algorithm of the SCXML recommendation with eventless transitions, prioritized and delayed events, error states, property assignment and restoration, and animations of assigned properties. No `QKeyEventTransition`, `QMouseEventTransition` or QML. Guide: [Using Nt State Machine and Nt SCXML](https://open-nt.github.io/Nt6/nt-statemachine.html)) |
| Qt SVG | Nt SVG | ✔ (see Status) |
| Qt TextToSpeech | Nt TextToSpeech | ✔ (`QTextToSpeech`, `QVoice`; engines `android` (`android.speech.tts`), `speechd` (speech-dispatcher on Linux, over its socket, no libspeechd), both with word-by-word progress, `piper` (Piper neural voices on Linux, run as a process, sentence by sentence) and `flite` (CMU Flite on Linux, loaded with `dlopen`, with word-by-word progress), all with pause and resume; no `synthesize()`. Guide: [Using Nt TextToSpeech](https://open-nt.github.io/Nt6/nt-texttospeech.html)) |
| (none, [Nt Only](#nt-only)) | Nt Twin | ✔ (geodesy, entities, DIS) |
| (none, [Nt Only](#nt-only)) | Nt Twin Network | ✔ |
| (none, [Nt Only](#nt-only)) | Nt Comms | ✔ |
| (none, [Nt Only](#nt-only)) | Nt Tsn | ✔ (Linux, Zephyr) |
| Qt UI Tools | Nt UI Tools | ✔ (`QUiLoader`; see [Nt UI Tools](#nt-ui-tools-implemented)) |
| Qt Designer | Nt Designer | ✔ (the form editor `ntdesigner`; see [Nt Designer](#nt-designer-implemented)) |
| Qt Linguist | Nt Linguist | ✔ (`ntlinguist`, `ntlupdate`, `ntlrelease`, `ntlconvert`; see [Nt Linguist](#nt-linguist-implemented)) |
| Qt Virtual Keyboard | Nt Virtual Keyboard | ✔ (`QVirtualKeyboardInputContext`, `QVirtualKeyboardInputEngine`, `QVirtualKeyboardAbstractInputMethod`, `QVirtualKeyboardSelectionListModel`; an on-screen keyboard for touch screens, loaded with `QT_IM_MODULE=qtvirtualkeyboard` and the default on Zephyr with `CONFIG_NT_VIRTUALKEYBOARD`: English, Korean (Hangul composed as it is typed), Arabic, Hebrew, Greek and Russian keys, symbols, digits for number fields, other letters on a long press, and the window made shorter above the keys. No QML types, handwriting or word prediction. Guide: [Using Nt Virtual Keyboard](https://open-nt.github.io/Nt6/nt-virtualkeyboard.html)) |
| Qt Wayland Compositor | Nt Wayland Compositor | ✔ (core and xdg-shell; see [Using Nt Wayland Compositor](https://open-nt.github.io/Nt6/nt-waylandcompositor.html)) |
| Qt WebChannel | Nt WebChannel | ✔ (`QWebChannel` and `QWebChannelAbstractTransport` speaking the protocol of Qt WebChannel, an own `qwebchannel.js` with the same API at `:/qtwebchannel/qwebchannel.js` (callbacks or promises), QObjects handed over by reference, batched property updates; `import QtWebChannel` with `WebChannel` and `WebChannel.id` in Nt WebChannel Quick. No QWebEngine integration. Guide: [Using Nt WebChannel](https://open-nt.github.io/Nt6/nt-webchannel.html)) |
| Qt WebSockets | Nt WebSockets | ✔ (see Status) |
| Qt WebView | Nt WebView |  |
| Qt XML | Nt XML | ✔ (see Status) |
| Qt 5 Compatibility APIs: Graphical Effects | Nt 5 Compatibility APIs: Graphical Effects |  |
| Qt 5 Core Compatibility APIs | Nt 5 Core Compatibility APIs |  |

### Add-ons in technology preview

| Qt module | Nt library | Done |
|---|---|---|
| Qt Labs Platform | Nt Labs Platform | ✔ (`import Qt.labs.platform`: `Menu`, `MenuItem`, `MenuSeparator`, `MenuItemGroup`, `MenuBar`, `SystemTrayIcon`, the five dialogs and `StandardPaths`, shown by Nt Widgets as Qt does where the platform has no native ones; needs a QApplication. `MenuBar` is kept but not shown, as with Qt on a desktop without a global menu bar. Guide: [Using Nt Quick](https://open-nt.github.io/Nt6/nt-quick.html)) |
| Qt Labs StyleKit | Nt Labs StyleKit |  |
| Qt Location | Nt Location | ✔ (`QGeoServiceProvider` with a built-in OpenStreetMap provider (Nominatim and OSRM) and `registerServiceProvider()`, `QGeoCodingManager`, `QGeoRoutingManager` and their engines and replies, `QGeoRoute`, `QGeoRouteSegment`, `QGeoManeuver`, `QGeoRouteRequest`; in QML (`import QtLocation`) `Map` and `MapView` with tiles from the OpenStreetMap servers, a server of your own, an offline directory or a disk cache, `MapQuickItem`, `MapCircle`, `MapRectangle`, `MapPolyline`, `MapPolygon`, `MapRoute`, `Plugin`, `GeocodeModel`, `RouteModel` and `RouteQuery`, and the value types `route`, `routeSegment` and `routeManeuver`. No places, navigation, map rotation or tilt. Maps in Widgets applications with the Nt-only `QGeoMapWidget`. Guide: [Using Nt Location](https://open-nt.github.io/Nt6/nt-location.html)) |
| Qt OpenAPI | Nt OpenAPI |  |
| Qt TaskTree | Nt TaskTree | ✔ (`QTaskTree` running recipes of a `Group` in the seven workflow policies, in sequence, in parallel or with a limit; `Storage`, setup and done handlers, `For`, `Forever`, `If`, `When`, the operators, `withTimeout()`, `withCancel()`, `withAccept()` and `withLog()`; tasks for processes, thread functions, network requests, TCP sockets, timeouts, barriers, signals and nested trees, `QCustomTask` for others, and the four runners. Guide: [Using Nt TaskTree](https://open-nt.github.io/Nt6/nt-tasktree.html)) |

### Deprecated add-ons

| Qt module | Nt library | Done |
|---|---|---|
| Qt 3D | Nt 3D |  |
| Qt Charts | Nt Charts | ✔ (see Status) |
| Qt Data Visualization | Nt Data Visualization |  |

### Extension modules

| Qt module | Nt library | Done |
|---|---|---|
| Qt PDF | Nt PDF | ✔ (see Status; the QML types are not implemented) |
| Qt WebEngine | Nt WebEngine |  |

### Commercial modules

| Qt module | Nt library | Done |
|---|---|---|
| Qt Insight Tracker | Nt Insight Tracker |  |
| Qt Quick Ultralite (Qt for MCUs) | Nt Quick Ultralite | ✔ (the C++ runtime, without Nt Core, and `ntqmltocpp`, which compiles QML to C++; also on Zephyr with `CONFIG_NT_QUL`. Guide: [Nt Quick Ultralite](https://open-nt.github.io/Nt6/nt-quick-ultralite.html)) |
| Qt VNC Server | Nt VNC Server |  |

## ntmoc: MIT moc replacement

Qt's moc is not used. `ntmoc` (`tools/ntmoc`) is a small MIT scanner that generates the bodies of signals declared without one:

```cpp
class Counter : public QObject {
    Q_OBJECT
public:
    void setValue(int v) { emit valueChanged(v); }
signals:
    void valueChanged(int value);   // body generated by ntmoc
};
```

It handles namespaces, nested classes, overloaded signals (use `qOverload`), default arguments and unnamed parameters. Signals with a hand-written body (`{ emitSignal(&Counter::valueChanged, value); }`) also work without ntmoc. Limitations: classes must have `Q_OBJECT`; signals of template classes are not supported; parameter names are guessed by a heuristic, not a C++ parser.

### CMake

AUTOMOC, driven by ntmoc (see [`moc`](https://github.com/open-nt/nt6-examples/tree/main/moc) in nt6-examples):

```cmake
add_subdirectory(Nt6)                      # or include Nt's CMakeLists.txt
add_executable(app main.cpp counter.h)
target_link_libraries(app PRIVATE Nt::Core)
nt_enable_automoc(app)                     # sets AUTOMOC and AUTOMOC_EXECUTABLE
```

Explicit form, like `qt_wrap_cpp`:

```cmake
nt_wrap_cpp(moc_sources counter.h)
add_executable(app main.cpp ${moc_sources})
```

ntmoc also accepts the moc command line CMake's AUTOMOC uses (`-o`, `-I`, `-D`, `@file`, `--output-dep-file`, `--version`), and is available as `Nt::moc` (and `Qt6::moc`).

Everything else (`signals:`, `slots:`, `emit`, `Q_OBJECT`, pointer-to-member `connect`, slots taking fewer arguments than the signal) is source compatible. Define `QT_NO_KEYWORDS` to use `Q_SIGNALS`/`Q_SLOTS`/`Q_EMIT`.

## ntrcc: MIT rcc replacement

Qt's rcc is not used. `ntrcc` (`tools/ntrcc`) compiles `.qrc` resource collection files into C++ that registers the resources when the program starts, or into a binary `.rcc` file for `QResource::registerResource()`. Files are compressed with Zstandard or zlib when that saves at least 70% (`--compress-algo`, `--compress`, `--threshold` and the matching `<file>` attributes change it); zlib and libzstd are used when they are found at configure time (`-DNT_USE_ZLIB=OFF`, `-DNT_USE_ZSTD=OFF`).

```cmake
add_executable(app main.cpp app.qrc)
nt_enable_autorcc(app)                      # CMAKE_AUTORCC works too: Qt6::rcc is ntrcc

nt_add_resources(sources icons.qrc)         # or qt_add_resources(sources icons.qrc)
nt_add_resources(app images PREFIX /images FILES open.png save.png)
```

The compiled format is Nt's own, so `.rcc` files from Qt's rcc cannot be loaded. See "The Nt Resource System" in the documentation.

## ntuic: MIT uic replacement

Qt's uic is not used. `ntuic` (`tools/ntuic`) compiles a Qt Widgets Designer form (`.ui`) to a header with the class `Ui::<FormClass>`, whose `setupUi()` builds the widgets, layouts, actions, button groups, buddies, tab order and connections, and whose `retranslateUi()` sets the translatable strings (through `QCoreApplication::translate()` with the form class as context). Promoted widgets include their header. The options are `-o FILE`, `--include HEADER`, `--postfix TEXT`, `--tr FUNCTION`, `--no-autoconnection` and `-g cpp`.

```cmake
nt_wrap_ui(ui_headers settings.ui)          # or qt_wrap_ui(); makes ui_settings.h in the binary directory
add_executable(app main.cpp ${ui_headers})

nt_enable_autouic(app)                      # CMAKE_AUTOUIC works too: Qt6::uic is ntuic
```

`tests/test_uic.cpp` checks that `setupUi()` builds the same widget tree as `QUiLoader` for the forms in `tests/ui/`. `ntuic` is built for the build machine only: a cross build has no `ntuic` yet.

## NDoc: MIT documentation generator

Qt's qdoc is not used. `ndoc` (`tools/ndoc`) is a small MIT tool that generates Qt-style reference pages from `/*! */` comments written next to the code, in headers or source files:

```cpp
/*!
    Returns \c true if the timer is running; otherwise returns \c false.

    \sa start(), stop()
*/
bool QTimer::isActive() const { return m_id != 0; }
```

```sh
cmake --build build --target docs      # writes build/doc/html
```

The documentation is published at <https://open-nt.org/>: the latest release at the root, each release under `/<version>/`, and `main` under `/dev/` on every push.

The class pages of the widgets show how each widget is drawn, in its states, in the light color scheme. The pictures in `doc/images/widgets` come from the real widgets: `render_widgets doc/images`, from [nt6-examples](https://github.com/open-nt/nt6-examples), renders them with `QWidget::render()` on the offscreen platform (no display needed), so run it again after changing how a widget or the style draws, and commit the result; `render_material doc/images` writes those of the Material 3 Expressive page to `doc/images/material3`, and `render_charts doc/images` and `painting --write doc/images` do the same for the charts and the painter pictures. The `docs` target fails on any broken link or bad parameter name. `coverage.txt` in the output lists public API that has no documentation yet. See [tools/ndoc/README.md](tools/ndoc/README.md) for the comment syntax. Write documentation from Nt's behaviour: Qt's documentation text is not MIT licensed, so it must not be copied or reworded.

## Build

```sh
cmake -S . -B build && cmake --build build && ctest --test-dir build
```

Requires C++17; Linux is the main platform (Windows builds with MinGW-w64, the web with Emscripten). Link with the modules you use, such as `Nt::Core`, `Nt::Network`, `Nt::HttpServer` or `Nt::WebSockets` (or the `Qt6::` aliases, `Qt6::Core`, `Qt6::Network`, `Qt6::HttpServer`, `Qt6::WebSockets`).

### Android

A project written for Qt 6 builds for Android against Nt with its `CMakeLists.txt` unchanged, into an APK that installs with `adb install`. The port is at an early stage: it has run on the x86-64 emulator with Android 15 and on one `arm64-v8a` phone with Android 14.

It needs the Android NDK (tested with r25 and r30; API 26 or newer), the SDK's build tools and a platform, and a JDK for the on-screen keyboard. Build and install Nt, once for each ABI (a cross build builds `ntmoc` and `ntrcc` for the build machine by itself, and downloads FreeType; `-DNT_FREETYPE_SOURCE_DIR` names a copy instead):

```sh
cmake -S . -B build-android -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
    -DCMAKE_INSTALL_PREFIX=$HOME/nt-android
cmake --build build-android
cmake --install build-android
```

Then build the application with the toolchain file that Nt installed:

```sh
export ANDROID_SDK_ROOT=$HOME/Android/Sdk
cmake -S . -B build -G Ninja -DANDROID_NDK=$ANDROID_NDK \
    -DCMAKE_TOOLCHAIN_FILE=$HOME/nt-android/lib/cmake/Nt6/nt-android.toolchain.cmake
cmake --build build        # build/<target>.apk, signed with the debug key
adb install build/<target>.apk
```

- **Works:** Nt Widgets and Nt GUI (raster, OpenGL ES with `QOpenGLWindow` and `QOpenGLWidget`, and `QVulkanWindow`), Nt Quick (drawn with OpenGL ES, the frame put together on the GPU), multi-touch (`QTouchEvent`), the on-screen keyboard (for widgets and Qt Quick text inputs), the system clipboard (plain text), rotation and returning from the background, going on without a window while one of the application's foreground services runs after Android destroys the activity (the next activity takes the running application over), the system's dark theme (`QStyleHints::colorScheme()`) and display size, followed as they change, and calls into Java with `QJniObject`, `QJniEnvironment` and `QNativeInterface::QAndroidApplication`. An application can bring its own activity, Java sources, services and prebuilt libraries, declare permissions and ask for them with `QCoreApplication::requestPermission()`, read its APK's assets as `assets:/<path>`, bundle Android libraries (AARs) and jars without Gradle, and be packaged as an App Bundle for Google Play (`<target>_aab`), signed with its own upload key (the `nt_android_add_apk()` options). Nt Multimedia has the cameras, Nt Positioning the system's position source, Nt TextToSpeech the system's speech engine and Nt Sensors the device's sensors. Programs without a GUI can run from `adb shell`.
- **No TLS yet:** the NDK has no OpenSSL, so the build described here has no `QSslSocket` or `https:`. Nt SQL has the `QSQLITE` driver on the SQLite amalgamation that comes with Nt (`third_party/sqlite`); there is no `QPSQL` driver.
- **Not yet:** gesture recognition (no `QPinchGesture` from touch), composing text and suggestions in the on-screen keyboard, and audio devices in Nt Multimedia. Nt Serial Port, Gamepad, Gltf, Barcode, Flags and the Wayland compositor are not built; other modules build, but only some have been run on Android.
- **Different from Qt:** a top-level window fills the screen (a dialog is a card over the dimmed window below), there are no title bars, and Vulkan windows draw behind the system bars (other windows, OpenGL ones too, stay inside them). `QSharedMemory` is not built and `QThread::terminate()` only warns.

The guide [Nt on Android](https://open-nt.github.io/Nt6/nt-android.html) has the details. CI (`android.yml`) builds Nt and an application for `arm64-v8a` and `x86_64`.

### Windows

Nt Core, Network, WebSockets, GUI, Widgets, Svg, Svg Widgets, Xml, Concurrent and Test cross build for 64-bit Windows with MinGW-w64, and Nt GUI has a `windows` platform (Win32 windows and their states, per-monitor DPI, mouse, keyboard, clipboard, notification area icons, dark mode) with the Fluent style, `windows11`, as its default style. The port is at its first stage: it has been run on Windows and under Wine, there is no MSVC build, installation or CI for it yet, and Mica, motion, OpenGL/Vulkan, TLS and `QProcess` are not there. The pages [Nt on Windows](https://open-nt.github.io/Nt6/nt-windows.html) and [Fluent (windows11)](https://open-nt.github.io/Nt6/nt-fluent.html) say what works and show the widgets.

```sh
sudo apt install g++-mingw-w64-x86-64-posix
cmake -S Nt -B build-windows -DCMAKE_TOOLCHAIN_FILE=$PWD/Nt/cmake/nt-mingw-w64.toolchain.cmake
cmake --build build-windows
```

`tests/windows` has the test programs to run on Windows or under Wine.

### macOS

Nt Core, Network, GUI, Widgets, Concurrent, Xml, Svg, Svg Widgets and Test build natively on macOS with Apple clang, and Nt GUI has a `cocoa` platform (AppKit windows, Retina scale, mouse, scrolling, keyboard, clipboard, dark mode and the accent color). `ntmacdeployqt` copies Nt's libraries into an application bundle and makes a `.dmg` installer, signed and notarized if you have an Apple Developer ID. The port is at its first stage: widgets use Fusion on macOS, and there is no native menu bar for `QMenuBar`, no OpenGL or Metal windows and no input methods yet. CI (`macos.yml`) builds Nt on a GitHub macOS runner, runs the tests, opens a window, and builds and checks a `.dmg`. The pages [Nt on macOS](https://open-nt.github.io/Nt6/nt-macos.html) and [ntmacdeployqt](https://open-nt.github.io/Nt6/ntmacdeployqt.html) have the details.

```sh
xcode-select --install   # and CMake and Ninja
cmake -S Nt -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos
```

### Zephyr (embedded, headless)

Nt Core and Nt Network cross build as a [Zephyr](https://zephyrproject.org) module for boards in the class of the NXP i.MX RT1170. Set `CONFIG_NT=y` (and `CONFIG_NT_NETWORK=y`) in `prj.conf`, link the application with `Nt::Core` and `Nt::Network`, and build with west; [`zephyr/hello`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/hello) in nt6-examples is a complete application; the examples repository is not a west workspace, so name a checkout of Nt as a module:

```sh
west build -b mimxrt1170_evk/mimxrt1176/cm7 zephyr/hello -- -DNT_ROOT=/path/to/Nt
```

[`zephyr/qemu`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/qemu) is a self-checking application that runs without hardware, with `west build -b mps2/an385 zephyr/qemu -t run -- -DNT_ROOT=/path/to/Nt`. It also serves a web page of its results with Nt HTTP Server (`CONFIG_NT_HTTPSERVER`), which QEMU can forward to your browser; the guide shows how.

With `CONFIG_NT_MULTIMEDIA=y` (and `CONFIG_I2S`, `CONFIG_AUDIO_CODEC`, `CONFIG_I2C`) the application can link `Nt::Multimedia` for audio: `QAudioSink`, `QAudioSource`, `QSoundEffect`, `QMediaDevices` and `QAudioHeadset`, on the I2S controller and codec of the board (SAI1 and the WM8962 on the MIMXRT1170-EVKB). [`zephyr/headset`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/headset) sets up a headset microphone for its impedance, prints its level and button, and plays it back on the headphones:

```sh
west build -b mimxrt1170_evk/mimxrt1176/cm7 zephyr/headset -- -DNT_ROOT=/path/to/Nt -DCONFIG_APP_MIC_IMPEDANCE=150
```

With `CONFIG_NT_GUI=y` (and `CONFIG_DISPLAY`, `CONFIG_INPUT`), `Nt::Gui` and `Nt::Widgets` draw on the display that the devicetree chooses as `zephyr,display`, with touches, keys and a mouse from Zephyr's input subsystem; dialogs sit over the window that fills the screen, as on Android. [`tests/zephyr/gui`](tests/zephyr/gui) checks it in QEMU, and [`tests/zephyr/gui_demo`](tests/zephyr/gui_demo) builds for the MIMXRT1170-EVKB with its MIPI panel (`--shield rk055hdmipi4ma0`); see [Nt on Zephyr](https://open-nt.github.io/Nt6/nt-zephyr.html).

With `CONFIG_NT_TLS=y`, Nt Network has `QSslSocket` and `https:` on Zephyr's Mbed TLS, and with `CONFIG_NT_DTLS=y` also `QDtls` and `QDtlsClientVerifier`, DTLS 1.2 over `QUdpSocket`. [`tests/zephyr/dtls`](tests/zephyr/dtls) runs a DTLS server and client against each other in QEMU and builds for the i.MX RT1170 EVK (not yet run on the board).

With `CONFIG_NT_SENSORS=y` (and `CONFIG_SENSOR`), `Nt::Sensors` reads the sensors that devicetree aliases such as `accel0` or `ambient-temp0` name; [`zephyr/sensors`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/sensors) lists and reads them. The MIMXRT1170-EVKB itself has no such sensor, so add one on its Arduino header or I2C bus.

With `CONFIG_NT_DEVICE=y`, `QWatchdog` resets the board when the event loop hangs and `QFirmwareUpdate` writes a signed image for MCUboot, which boots it on trial until it confirms itself; [`zephyr/update`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/update) downloads newer firmware over HTTP.

With `CONFIG_NT_STORAGE=y`, LittleFS is mounted on the board's `storage_partition` at `/lfs`, which is `QDir::homePath()`: `QFile`, `QSaveFile` and `QStandardPaths` work there, and `QSettings` keeps its files across reboots.

With `CONFIG_NT_MQTT=y` (and `CONFIG_NT_NETWORK`), `Nt::Mqtt` publishes to and subscribes at an MQTT broker over TCP or TLS; [`zephyr/mqtt`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/mqtt) sends the board's uptime and prints the commands it receives.

With `CONFIG_NT_SERIALPORT=y` (and `CONFIG_SERIAL`), `Nt::SerialPort` reads and writes the board's UARTs, named by their devicetree node label (`lpuart2`); [`zephyr/serial`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/serial) runs LPUART2 of the EVKB in loopback mode.

With `CONFIG_NT_SERIALBUS=y` (and `CONFIG_CAN`), `Nt::SerialBus` sends and receives CAN and CAN FD frames on the board's controller (FlexCAN3 on the EVKB); [`zephyr/can`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/can) runs it in loopback mode.

With `CONFIG_NT_GPIO=y`, `Nt::Gpio` drives the board's pins: [`zephyr/gpio`](https://github.com/open-nt/nt6-examples/tree/main/zephyr/gpio) blinks `led0` and lights `led1` while `sw0` is held.

The port is at an early stage: it runs under QEMU and on the MIMXRT1170-EVKB. The guide [Nt on Zephyr](https://open-nt.github.io/Nt6/nt-zephyr.html) lists what is left out and what differs.

## Packages

Install instructions for every system below are in the [Installing Nt](https://open-nt.github.io/Nt6/install.html) guide. CPack builds the native packages on the distribution they are for, in CI and locally:

| Distribution | Packages | Workflow |
|---|---|---|
| Ubuntu 22.04, 24.04, 26.04 | `libnt6-dev_<version>-1~ubuntu<release>_<arch>.deb`, `nt6-tools_...deb` (amd64 and arm64) | `ubuntu-22.04.yml`, `ubuntu-24.04.yml`, `ubuntu-26.04.yml` |
| Enterprise Linux 9 and 10 (RHEL, Rocky, Alma) | `nt6-devel-<version>-1.el<N>.<arch>.rpm`, `nt6-tools-...rpm` (x86_64 and aarch64) | `el9.yml`, `el10.yml` |
| Arch Linux | `nt6-<version>-1-x86_64.pkg.tar.zst` | `arch.yml` |
| Any Linux with snapd (amd64 and arm64) | `open-nt6_<version>_amd64.snap`, `open-nt6_<version>_arm64.snap` (`snap install open-nt6`, from the [Snap Store](https://snapcraft.io/open-nt6)) | `snap.yml` |

`libnt6-dev` / `nt6-devel` holds the headers (in `/usr/include/nt6`, so Nt can sit next to Qt), the static libraries and the CMake package; `nt6-tools` holds `ntmoc`, `ntrcc`, `ntuic`, `ndoc`, `ntpaths` and the other tools that were built (`ntprotobufgen`, `ntgrpcgen`, `ntrepc`, `ntgltfview`, `ntcast`, `ntdisplayemu`, the installer tools `ntbinarycreator`, `ntarchivegen` and `ntinstallerbase`, ...); `nt6-linguist` holds `ntlinguist`, `ntlupdate`, `ntlrelease` and `ntlconvert`, `nt6-designer` holds `ntdesigner` and the `Nt::Designer` library, `nt6-tsnplanner` holds `nttsnplanner`, the TSN Planner, and `nt6-markdown` holds `ntmarkdown`, the Markdown Viewer, each with its desktop entry and icon. Arch has one package with everything. In a project:

```cmake
find_package(Nt6 6 REQUIRED)
target_link_libraries(app PRIVATE Nt6::Network)   # Nt::Network works too
nt_enable_automoc(app)
```

To build the packages yourself:

```sh
packaging/build-packages.sh              # every distribution above, in Docker containers
packaging/build-packages.sh el9 arch     # some of them
packaging/build.sh                       # this machine only, no container
```

Both write to `dist/`. Or run CPack directly: `cmake -S . -B build && cmake --build build && cpack --config build/CPackConfig.cmake` picks `.deb`, `.rpm` or pacman from `/etc/os-release`; use `-G DEB`, `-G RPM` or `-G External` (pacman, through `cmake/NtPacman.cmake`) to choose.

The snap is on the Snap Store as [`open-nt6`](https://snapcraft.io/open-nt6). Final releases are on the `stable` channel (`sudo snap install open-nt6`); a pre-release such as `6.3.0-rc.1` goes to `candidate` (`--channel=candidate`). The tools are `open-nt6.ntmoc` and `open-nt6.ndoc`, and the headers, libraries and CMake package are in `/snap/open-nt6/current/usr` (pass `-DCMAKE_PREFIX_PATH=/snap/open-nt6/current/usr` to CMake).

The snap has its own target, `cmake --build build --target snap`, which runs `snapcraft pack` (in LXD or Multipass) and writes `open-nt6_<version>_<arch>.snap` to the build directory. Pass more options with `-DNT_SNAPCRAFT_ARGS="..."`. In CI each architecture is built natively, the arm64 snap on GitHub's hosted `ubuntu-24.04-arm` runner. On a machine without a container runtime, such as a Jetson running Ubuntu 24.04, pass `-DNT_SNAPCRAFT_ARGS=--destructive-mode`.

### Release provenance

Pushing a `v*` tag runs `slsa.yml`: it builds the packages for all six systems and the snap, generates [SLSA](https://slsa.dev) level 3 provenance with the [SLSA GitHub generator](https://github.com/slsa-framework/slsa-github-generator), attaches the packages and `multiple.intoto.jsonl` to the GitHub release, describes the release if it has no description yet (`packaging/release-notes.sh`), and publishes the snap to the Snap Store (the `candidate` channel for a pre-release version such as `6.3.0-rc.1`, otherwise `stable`; this needs the `SNAPCRAFT_STORE_CREDENTIALS` secret, see `snap.yml`). Check a download with [slsa-verifier](https://github.com/slsa-framework/slsa-verifier):

```sh
slsa-verifier verify-artifact libnt6-dev_6.2.3-1.ubuntu24.04_amd64.deb \
    --provenance-path multiple.intoto.jsonl --source-uri github.com/open-nt/Nt6 --source-tag v6.2.3
```
