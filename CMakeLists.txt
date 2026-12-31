cmake_minimum_required(VERSION 3.16)
# The version lives in the VERSION file at the root of the repository.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION NT_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION)
string(STRIP "${NT_VERSION}" NT_VERSION)
# project() takes only numeric versions: 6.0.0-rc1 is 6.0.0 with the suffix -rc1.
if(NOT NT_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-[0-9A-Za-z.]+)?$")
    message(FATAL_ERROR "VERSION '${NT_VERSION}' must be <major>.<minor>.<patch>[-<suffix>]")
endif()
set(NT_VERSION_NUMBER ${CMAKE_MATCH_1})
set(NT_VERSION_SUFFIX "${CMAKE_MATCH_2}")
project(Nt VERSION ${NT_VERSION_NUMBER} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# NT_ZEPHYR builds the headless subset for the Zephyr RTOS: Nt Core and Nt Network only, without the
# classes that need processes, shared libraries or a desktop. The Zephyr module in zephyr/ turns it
# on; see doc/zephyr.h.
option(NT_ZEPHYR "Build Nt Core and Nt Network for the Zephyr RTOS" OFF)
if(NT_ZEPHYR)
    set(_nt_hosted OFF)
else()
    set(_nt_hosted ON)
endif()

# Android (NDK toolchain file, ANDROID is set) builds the headless libraries: Nt Core, Network, Comms, Sql, Xml and the
# other modules that need no windowing system, D-Bus or serial devices. See doc/android.h.
if(ANDROID)
    set(NT_ANDROID ON)
else()
    set(NT_ANDROID OFF)
endif()

# WebAssembly (Emscripten's toolchain file, EMSCRIPTEN is set) builds Nt Core and Nt GUI, with the wasm platform that
# draws the windows into a canvas of the page. See doc/wasm.h.
if(EMSCRIPTEN)
    set(NT_WASM ON)
else()
    set(NT_WASM OFF)
endif()

# macOS builds Nt Core, Network, GUI with the cocoa platform, Widgets and the libraries they need, and the tools that
# make app bundles and .dmg disk images. See doc/macos.h.
if(APPLE AND NOT IOS)
    set(NT_MACOS ON)
else()
    set(NT_MACOS OFF)
endif()

if(NT_WASM OR NT_MACOS)
    option(NT_BUILD_TESTS "Build tests" OFF)
else()
    option(NT_BUILD_TESTS "Build tests" ${_nt_hosted})
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtCompilerOptions.cmake)

# Nt Quick Ultralite: the Qt Quick Ultralite API of Qt for MCUs. ntqmltocpp compiles QML to C++ classes that run on
# this runtime, which needs only the C++ library: no Nt Core, no threads and no JavaScript engine. A Zephyr application
# can build it alone, with CONFIG_NT_QUL and without CONFIG_NT. See doc/quickultralite.h.
if(NT_ZEPHYR)
    # Kconfig decides, on every configuration.
    if(CONFIG_NT_QUL)
        set(NT_BUILD_QUICKULTRALITE ON)
    else()
        set(NT_BUILD_QUICKULTRALITE OFF)
    endif()
else()
    option(NT_BUILD_QUICKULTRALITE "Build Nt Quick Ultralite, the Qt for MCUs API" ON)
endif()
if(NT_BUILD_QUICKULTRALITE)
    add_library(NtQuickUltralite STATIC
        src/qul/qulanimation.cpp
        src/qul/qulbinding.cpp
        src/qul/qulengine.cpp
        src/qul/qulgenerated.cpp
        src/qul/qulitems.cpp
        src/qul/qulsoftwareengine.cpp
    )
    add_library(Nt::QuickUltralite ALIAS NtQuickUltralite)
    target_include_directories(NtQuickUltralite
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtQuickUltralite>
            $<INSTALL_INTERFACE:include/nt6/QtQuickUltralite>
    )
    nt_set_compile_options(NtQuickUltralite)
    if(NT_ZEPHYR)
        target_link_libraries(NtQuickUltralite PUBLIC zephyr_interface)
        add_dependencies(NtQuickUltralite zephyr_generated_headers)
        # The platform: the display of the devicetree's zephyr,display, and touch from its input device.
        add_library(NtQuickUltraliteZephyr STATIC src/qul/platforms/zephyr/qulzephyr.cpp)
        # The input subsystem's callback is registered from C, without Nt's C++ warning flags.
        add_library(NtQuickUltraliteZephyrInput STATIC src/qul/platforms/zephyr/qulzephyrinput.c)
        target_link_libraries(NtQuickUltraliteZephyrInput PRIVATE zephyr_interface)
        add_dependencies(NtQuickUltraliteZephyrInput zephyr_generated_headers)
        # kernel comes after the platform on the link line, so that the kernel objects it alone uses (k_msgq) are
        # linked.
        target_link_libraries(NtQuickUltraliteZephyr PUBLIC NtQuickUltralite NtQuickUltraliteZephyrInput kernel)
        nt_set_compile_options(NtQuickUltraliteZephyr)
        # The devicetree and kernel macros pass empty variadic arguments, which -Wpedantic warns about while
        # preprocessing, where #pragma GCC diagnostic has no effect.
        target_compile_options(NtQuickUltraliteZephyr PRIVATE -Wno-pedantic)
        add_library(Nt::QuickUltralitePlatform ALIAS NtQuickUltraliteZephyr)
    else()
        # The headless platform draws into memory, for tests and for screenshots of an application on the host.
        add_library(NtQuickUltraliteHeadless STATIC src/qul/platforms/headless/qulheadless.cpp)
        target_link_libraries(NtQuickUltraliteHeadless PUBLIC NtQuickUltralite)
        nt_set_compile_options(NtQuickUltraliteHeadless)
        add_library(Nt::QuickUltralitePlatform ALIAS NtQuickUltraliteHeadless)
    endif()
    # The runtime calls the platform, and the platform the runtime: each static library lists the other, so that a
    # program links with Nt::QuickUltralite alone.
    target_link_libraries(NtQuickUltralite INTERFACE Nt::QuickUltralitePlatform)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtQul.cmake)
endif()
# Zephyr builds only Nt Quick Ultralite when CONFIG_NT_QUL is set and CONFIG_NT is not.
if(NT_ZEPHYR AND NOT CONFIG_NT)
    return()
endif()

if(NOT NT_ZEPHYR)
    find_package(Threads REQUIRED)
endif()

# Vulkan in Nt GUI (QVulkanInstance, QVulkanFunctions, QVulkanWindow) needs only the Vulkan headers to build; the
# loader library is opened at run time. QT_FEATURE_vulkan in qconfig.h tells programs whether the classes are there.
option(NT_USE_VULKAN "Build Vulkan support of Nt GUI (QVulkanInstance, QVulkanWindow)" ON)
set(NT_HAVE_VULKAN OFF)
if(NT_USE_VULKAN AND NOT NT_ZEPHYR AND NOT NT_WASM)
    find_path(NT_VULKAN_INCLUDE_DIR vulkan/vulkan.h)
    if(NT_VULKAN_INCLUDE_DIR)
        set(NT_HAVE_VULKAN ON)
    else()
        message(WARNING "The Vulkan headers (vulkan/vulkan.h) were not found: building Nt GUI without Vulkan")
    endif()
endif()
if(NT_HAVE_VULKAN)
    set(NT_FEATURE_VULKAN 1)
else()
    set(NT_FEATURE_VULKAN -1)
endif()

# The version macros come from the VERSION file.
configure_file(cmake/qconfig.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/QtCore/qconfig.h @ONLY)

add_library(NtCore
    src/dispatcher.cpp
    src/qabstractanimation.cpp
    src/qabstracteventdispatcher.cpp
    src/qabstractitemmodel.cpp
    src/qabstractproxymodel.cpp
    src/qanimationgroup.cpp
    src/qbitarray.cpp
    src/qbuffer.cpp
    src/qbytearray.cpp
    src/qcborarray.cpp
    src/qcborcommon.cpp
    src/qcbormap.cpp
    src/qcborstreamreader.cpp
    src/qcborstreamwriter.cpp
    src/qcborvalue.cpp
    src/qcalendar.cpp
    src/qchar.cpp
    src/qchronotimer.cpp
    src/qcollator.cpp
    src/qcommandlineparser.cpp
    src/qconcatenatetablesproxymodel.cpp
    src/qcoreapplication.cpp
    src/qcoreevent.cpp
    src/qcryptographichash.cpp
    src/qdatastream.cpp
    src/qdatetime.cpp
    src/qdebug.cpp
    src/qdir.cpp
    src/qdiriterator.cpp
    src/qdirlisting.cpp
    src/qeasingcurve.cpp
    src/qeventloop.cpp
    src/qexception.cpp
    src/qfile.cpp
    src/qfileinfo.cpp
    src/qfileselector.cpp
    src/qfloat16.cpp
    src/qfutureinterface.cpp
    src/qfuturewatcher.cpp
    src/qhashseed.cpp
    src/qidentityproxymodel.cpp
    src/qiodevice.cpp
    src/qitemselectionmodel.cpp
    src/qjsonarray.cpp
    src/qjsondocument.cpp
    src/qjsonobject.cpp
    src/qjsonobjectiterator.cpp
    src/qjsonparser.cpp
    src/qjsonvalue.cpp
    src/qjsonwriter.cpp
    src/qlibraryinfo.cpp
    src/qlocale.cpp
    src/qlockfile.cpp
    src/qlogging.cpp
    src/qmimebuiltin.cpp
    src/qmimedatabase.cpp
    src/qmimetype.cpp
    src/qloggingcategory.cpp
    src/qmetacontainer.cpp
    src/qmetaobject.cpp
    src/qmetatype.cpp
    src/qmetatype_convert.cpp
    src/qmetatype_streams.cpp
    src/qmimedata.cpp
    src/qnativeipckey.cpp
    src/qobject.cpp
    src/qobjectcleanuphandler.cpp
    src/qparallelanimationgroup.cpp
    src/qpauseanimation.cpp
    src/qpermissions.cpp
    src/qproperty.cpp
    src/qpropertyanimation.cpp
    src/qrandom.cpp
    src/qrangemodel.cpp
    src/qregularexpression.cpp
    src/qresource.cpp
    src/qrunnable.cpp
    src/qsavefile.cpp
    src/qsequentialanimationgroup.cpp
    src/qsettings.cpp
    src/qsettings_ini.cpp
    src/qsignalmapper.cpp
    src/qsocketnotifier.cpp
    src/qsortfilterproxymodel.cpp
    src/qstandardpaths.cpp
    src/qstring.cpp
    src/qstringconverter.cpp
    src/qstringlistmodel.cpp
    src/qsysinfo.cpp
    src/qtemporaryfile.cpp
    src/qtenvironmentvariables.cpp
    src/qtextboundaryfinder.cpp
    src/qtextstream.cpp
    src/qthread.cpp
    src/qthreadpool.cpp
    src/qthreadstorage.cpp
    src/qtimeline.cpp
    src/qtimer.cpp
    src/qtimezone.cpp
    src/qtranslator.cpp
    src/qtransposeproxymodel.cpp
    src/qurl.cpp
    src/quuid.cpp
    src/qvariant.cpp
    src/qvariantanimation.cpp
    src/qvariantiterable.cpp
    src/qversionnumber.cpp
    src/qxmlstream.cpp
    src/threaddata.cpp
)
# Zephyr has no processes, shared libraries, named shared memory, file change notification or statvfs().
if(NOT NT_ZEPHYR)
    # On Windows QLibrary loads with LoadLibrary().
    target_sources(NtCore PRIVATE src/qlibrary.cpp src/qpluginloader.cpp)
endif()
# QFileSystemWatcher polls on the web and on Windows, which have no inotify.
if(NOT NT_ZEPHYR)
    target_sources(NtCore PRIVATE src/qfilesystemwatcher.cpp)
endif()
if(NOT NT_ZEPHYR AND NOT WIN32)
    target_sources(NtCore PRIVATE
        src/qprocess.cpp
        src/qstorageinfo.cpp
        src/qsystemsemaphore.cpp)
    # Android and the web have no POSIX shared memory (shm_open); QSharedMemory is left out as on Zephyr.
    if(NT_ANDROID OR NT_WASM)
        target_compile_definitions(NtCore PUBLIC QT_NO_SHAREDMEMORY)
    else()
        target_sources(NtCore PRIVATE src/qsharedmemory.cpp)
    endif()
endif()
add_library(Nt::Core ALIAS NtCore)
add_library(Qt6::Core ALIAS NtCore)

target_include_directories(NtCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtCore>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/generated>
        $<INSTALL_INTERFACE:include/nt6>
        $<INSTALL_INTERFACE:include/nt6/QtCore>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
if(NT_ZEPHYR)
    # The kernel's include directories, definitions and compiler flags come from zephyr_interface.
    target_link_libraries(NtCore PUBLIC zephyr_interface)
    add_dependencies(NtCore zephyr_generated_headers)
    # The C++ library of the Zephyr SDK has no std::mutex or std::condition_variable. This header
    # supplies them, for Nt and for the code that includes its headers.
    target_sources(NtCore PRIVATE
        src/zephyr/ntposix_zephyr.cpp
        src/zephyr/qstdthreads_zephyr.cpp)
    target_compile_options(NtCore PUBLIC
        "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/include/QtCore/qstdthreads_zephyr_p.h>")
    target_compile_definitions(NtCore PUBLIC
        QT_NO_FILESYSTEMWATCHER QT_NO_LIBRARY QT_NO_PROCESS QT_NO_SHAREDMEMORY QT_NO_STORAGEINFO
        QT_NO_SYSTEMSEMAPHORE)
    # The build is strict C++17, which hides the POSIX declarations of the C library unless asked for,
    # and Zephyr lacks some of them altogether (see src/zephyr/ntposix_zephyr_p.h).
    set(NT_ZEPHYR_PRIVATE_OPTIONS
        -D_GNU_SOURCE "SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/src/zephyr/ntposix_zephyr_p.h")
    target_compile_options(NtCore PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    if(CONFIG_NT_STORAGE)
        # The default configuration of LittleFS is a macro of designated initializers, which C++17 only has as an
        # extension that -Wpedantic reports.
        set(_nt_storage_zephyr src/zephyr/qstorage_zephyr.cpp)
        target_sources(NtCore PRIVATE ${_nt_storage_zephyr})
        set_source_files_properties(${_nt_storage_zephyr} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
        # The headers of LittleFS come with the interface target of Zephyr's littlefs module.
        target_link_libraries(NtCore PRIVATE LITTLEFS)
        # Nothing calls the function that SYS_INIT runs, so the linker is told to keep it.
        target_link_options(NtCore INTERFACE -Wl,--undefined=nt_storage_mount)
    endif()
elseif(WIN32)
    target_link_libraries(NtCore PUBLIC Threads::Threads)
    # The first stage of the port: no processes, file change notification, named shared memory, semaphores or volume
    # information yet. See doc/windows.h.
    target_sources(NtCore PRIVATE
        src/windows/ntposix_windows.cpp
        src/windows/qlocale_windows.cpp
        src/windows/qwindowspaths.cpp
        src/windows/qwindowswait.cpp)
    target_compile_definitions(NtCore
        PUBLIC QT_NO_PROCESS QT_NO_SHAREDMEMORY QT_NO_STORAGEINFO QT_NO_SYSTEMSEMAPHORE
        # <windows.h> must not take the names min and max.
        PUBLIC NOMINMAX
        PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00 _FILE_OFFSET_BITS=64)
    target_link_libraries(NtCore PRIVATE bcrypt user32 shell32 ole32 ws2_32)
    if(MINGW)
        # printf() as C has it ("%zu"), not as the old C runtime of Windows has it.
        target_compile_definitions(NtCore PUBLIC __USE_MINGW_ANSI_STDIO=1)
    endif()
    # Every program gets the application manifest: UTF-8 as the code page of the C runtime, which the file functions
    # of Nt Core rely on, and per-monitor DPI awareness.
    enable_language(RC)
    target_sources(NtCore INTERFACE
        "$<BUILD_INTERFACE:$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:${CMAKE_CURRENT_SOURCE_DIR}/cmake/windows/nt.rc>>")
else()
    target_link_libraries(NtCore PUBLIC Threads::Threads)
    # A program of the web runs its event loop with Asyncify: exec() and the other waits of Nt Core give the browser its
    # turn with emscripten_sleep(), so that main() and app.exec() work as on the other systems.
    if(NT_WASM)
        target_link_options(NtCore INTERFACE "SHELL:-s ASYNCIFY=1" "SHELL:-s ASYNCIFY_STACK_SIZE=131072"
                                             "SHELL:-s ALLOW_MEMORY_GROWTH=1" "SHELL:-s STACK_SIZE=1048576")
    endif()
    # QJniObject, QJniEnvironment and QNativeInterface::QAndroidApplication.
    if(NT_ANDROID)
        target_sources(NtCore PRIVATE src/android/qcontent_android.cpp src/android/qjni_android.cpp
                                     src/android/qpermissions_android.cpp)
        # log: Nt Core writes its messages to logcat, so programs without Nt GUI need it too.
        target_link_libraries(NtCore PRIVATE android log)
    endif()
    if(NT_MACOS)
        # The paths of the executable and its app bundle. The header names the stat fields and limits of Linux as
        # macOS spells them.
        target_sources(NtCore PRIVATE src/macos/qmacospaths.cpp)
        target_compile_options(NtCore PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/src/macos/ntposix_macos_p.h>")
    endif()
    # QLibrary loads with dlopen(). QSharedMemory and QSystemSemaphore use POSIX shared memory and named
    # semaphores, which older C libraries keep in librt.
    target_link_libraries(NtCore PRIVATE ${CMAKE_DL_LIBS})
    find_library(NT_RT_LIBRARY rt)
    if(NT_RT_LIBRARY)
        target_link_libraries(NtCore PRIVATE ${NT_RT_LIBRARY})
    endif()
endif()

# Compressed resources (see ntrcc) need zlib or Zstandard, each used when it is found. Without
# them, resources compressed with that algorithm cannot be read and ntrcc cannot write them.
option(NT_USE_ZLIB "Read and write zlib-compressed resources with the system zlib" ${_nt_hosted})
option(NT_USE_ZSTD "Read and write Zstandard-compressed resources with the system libzstd" ${_nt_hosted})
# A cross build must not pick up the build machine's libzstd.
if(CMAKE_CROSSCOMPILING)
    set(NT_USE_ZSTD OFF)
endif()
set(NT_HAVE_ZLIB OFF)
set(NT_ZLIB_IS_BUNDLED OFF) # its objects are in NtCore, and an application needs no zlib of its own
set(NT_HAVE_ZSTD OFF)
set(_nt_zlib ZLIB::ZLIB)
if(NT_USE_ZLIB AND NT_WASM)
    # The zlib port of Emscripten, which its compiler fetches and builds the first time it is asked for.
    # GLOBAL, as a static NtCore names it to the programs that link it, which may be in another directory.
    add_library(ZLIB::ZLIB INTERFACE IMPORTED GLOBAL)
    target_compile_options(ZLIB::ZLIB INTERFACE "SHELL:-s USE_ZLIB=1")
    target_link_options(ZLIB::ZLIB INTERFACE "SHELL:-s USE_ZLIB=1")
    set(NT_HAVE_ZLIB ON)
elseif(NT_USE_ZLIB)
    find_package(ZLIB QUIET)
    if(ZLIB_FOUND)
        set(NT_HAVE_ZLIB ON)
    elseif(WIN32)
        # A MinGW toolchain has no zlib, and without it there are no PNG images, no qCompress() and no compressed
        # resources. Built from source like FreeType, and its objects go into NtCore, so that a program links
        # nothing more. NT_ZLIB_SOURCE_DIR names an unpacked release; without it the release is downloaded.
        set(NT_ZLIB_SOURCE_DIR "" CACHE PATH "zlib source to build for Windows; downloaded when empty")
        include(FetchContent)
        if(NT_ZLIB_SOURCE_DIR)
            set(nt_zlib_SOURCE_DIR "${NT_ZLIB_SOURCE_DIR}")
        else()
            FetchContent_Declare(nt_zlib
                URL https://zlib.net/fossils/zlib-1.3.1.tar.gz
                URL_HASH SHA256=9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
                SOURCE_SUBDIR nt-no-cmake) # only the sources are wanted, not the project of zlib
            FetchContent_MakeAvailable(nt_zlib)
        endif()
        enable_language(C)
        set(_nt_zlib_sources adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil)
        list(TRANSFORM _nt_zlib_sources PREPEND "${nt_zlib_SOURCE_DIR}/")
        list(TRANSFORM _nt_zlib_sources APPEND ".c")
        add_library(nt_zlib OBJECT ${_nt_zlib_sources})
        target_include_directories(nt_zlib PRIVATE "${nt_zlib_SOURCE_DIR}")
        target_sources(NtCore PRIVATE $<TARGET_OBJECTS:nt_zlib>)
        # The headers, for the libraries of Nt that call zlib themselves. Not part of what Nt exports.
        add_library(nt_zlib_headers INTERFACE)
        target_include_directories(nt_zlib_headers SYSTEM INTERFACE "$<BUILD_INTERFACE:${nt_zlib_SOURCE_DIR}>")
        add_library(ZLIB::ZLIB ALIAS nt_zlib_headers)
        set(_nt_zlib "$<BUILD_INTERFACE:nt_zlib_headers>")
        set(NT_ZLIB_IS_BUNDLED ON)
        set(NT_HAVE_ZLIB ON)
    else()
        message(WARNING "zlib was not found: building Nt without zlib-compressed resources")
    endif()
endif()
if(NT_USE_ZSTD)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(NT_ZSTD QUIET libzstd)
    endif()
    if(NT_ZSTD_FOUND)
        set(NT_HAVE_ZSTD ON)
    else()
        message(WARNING "libzstd was not found: building Nt without Zstandard-compressed resources")
    endif()
endif()
# Links <target> with the compression libraries that were found.
function(nt_link_compression target)
    if(NT_HAVE_ZLIB)
        target_compile_definitions(${target} PRIVATE NT_HAVE_ZLIB)
        target_link_libraries(${target} PRIVATE ${_nt_zlib})
    endif()
    if(NT_HAVE_ZSTD)
        target_compile_definitions(${target} PRIVATE NT_HAVE_ZSTD)
        target_include_directories(${target} SYSTEM PRIVATE ${NT_ZSTD_INCLUDE_DIRS})
        if(NT_MACOS)
            # Homebrew's libraries are not where the linker looks, and the directory would not reach the programs
            # that link a static NtCore: they get the full path.
            target_link_libraries(${target} PRIVATE ${NT_ZSTD_LINK_LIBRARIES})
        else()
            target_link_directories(${target} PRIVATE ${NT_ZSTD_LIBRARY_DIRS})
            target_link_libraries(${target} PRIVATE ${NT_ZSTD_LIBRARIES})
        endif()
    endif()
endfunction()
nt_link_compression(NtCore)
if(NT_WASM AND NT_HAVE_ZLIB)
    target_link_options(NtCore INTERFACE "SHELL:-s USE_ZLIB=1") # the programs link the port
endif()

nt_set_compile_options(NtCore)

add_library(NtNetwork
    src/network/qabstractnetworkcache.cpp
    src/network/qabstractsocket.cpp
    src/network/qauthenticator.cpp
    src/network/qdnslookup.cpp
    src/network/qhostaddress.cpp
    src/network/qhostinfo.cpp
    src/network/qhpack.cpp
    src/network/qhstspolicy.cpp
    src/network/qhttp1configuration.cpp
    src/network/qhttp2configuration.cpp
    src/network/qhttp2connection.cpp
    src/network/qhttpheaders.cpp
    src/network/qhttpmultipart.cpp
    src/network/qnetworkaccessmanager.cpp
    src/network/qnetworkcookie.cpp
    src/network/qnetworkcookiejar.cpp
    src/network/qnetworkdiskcache.cpp
    src/network/qnetworkinformation.cpp
    src/network/qnetworkinterface.cpp
    src/network/qnetworkproxy.cpp
    src/network/qpassworddigestor.cpp
    src/network/qtcpserver.cpp
    src/network/qudpsocket.cpp
)
add_library(Nt::Network ALIAS NtNetwork)
add_library(Qt6::Network ALIAS NtNetwork)
target_include_directories(NtNetwork
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtNetwork>
        $<INSTALL_INTERFACE:include/nt6/QtNetwork>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/network
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtNetwork PUBLIC NtCore)
if(NT_ZEPHYR)
    # Without CONFIG_NT_NETWORK the network stack's headers are missing: build it only if something links it.
    if(NOT CONFIG_NT_NETWORK)
        set_target_properties(NtNetwork PROPERTIES EXCLUDE_FROM_ALL ON)
    endif()
    target_compile_options(NtNetwork PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    target_sources(NtNetwork PRIVATE src/zephyr/qnetworkinterface_zephyr.cpp)
    target_compile_definitions(NtNetwork PUBLIC QT_NO_LOCALSERVER QT_NO_LOCALSOCKET)
else()
    # Zephyr has no Unix domain sockets.
    target_sources(NtNetwork PRIVATE
        src/network/qlocalserver.cpp
        src/network/qlocalsocket.cpp)
endif()

# TLS uses the system's OpenSSL, or Mbed TLS on Zephyr (CONFIG_NT_TLS). Without either, QSslSocket and https:
# are absent. The two libraries sit behind src/network/qtlsbackend_p.h.
option(NT_USE_OPENSSL "Build TLS support with the system OpenSSL" ${_nt_hosted})
# The Android NDK has no OpenSSL. NT_ANDROID_OPENSSL_ROOT names a build of it for Android, laid out as KDAB's
# android_openssl (<root>/ssl_3/include, <root>/ssl_3/<ABI>/libssl.a and libcrypto.a), which is linked
# statically. It is not part of Nt; see doc/android.h. Without it Nt for Android has no TLS.
set(NT_ANDROID_OPENSSL_ROOT "" CACHE PATH "OpenSSL for Android, in the layout of KDAB's android_openssl")
if(ANDROID AND NT_USE_OPENSSL AND NT_ANDROID_OPENSSL_ROOT)
    set(OPENSSL_USE_STATIC_LIBS ON)
    set(OPENSSL_INCLUDE_DIR "${NT_ANDROID_OPENSSL_ROOT}/ssl_3/include" CACHE PATH "OpenSSL headers" FORCE)
    set(OPENSSL_SSL_LIBRARY "${NT_ANDROID_OPENSSL_ROOT}/ssl_3/${ANDROID_ABI}/libssl.a" CACHE FILEPATH "libssl" FORCE)
    set(OPENSSL_CRYPTO_LIBRARY "${NT_ANDROID_OPENSSL_ROOT}/ssl_3/${ANDROID_ABI}/libcrypto.a" CACHE FILEPATH
        "libcrypto" FORCE)
endif()
set(NT_HAVE_OPENSSL OFF)
if(NT_USE_OPENSSL)
    if(ANDROID)
        # FindOpenSSL asks pkg-config for a static OpenSSL's dependencies; the build machine's openssl.pc would add
        # its own libraries (jitterentropy, zstd) to an Android link, so pkg-config sees none during the lookup.
        set(_nt_pkg_config_libdir "$ENV{PKG_CONFIG_LIBDIR}")
        set(_nt_pkg_config_path "$ENV{PKG_CONFIG_PATH}")
        set(ENV{PKG_CONFIG_LIBDIR} "${CMAKE_CURRENT_BINARY_DIR}/no-pkgconfig")
        set(ENV{PKG_CONFIG_PATH} "")
    endif()
    find_package(OpenSSL 1.1.1 QUIET)
    if(ANDROID)
        set(ENV{PKG_CONFIG_LIBDIR} "${_nt_pkg_config_libdir}")
        set(ENV{PKG_CONFIG_PATH} "${_nt_pkg_config_path}")
    endif()
    if(OPENSSL_FOUND)
        set(NT_HAVE_OPENSSL ON)
    else()
        message(WARNING "OpenSSL 1.1.1 or newer was not found: building Nt Network without TLS")
    endif()
endif()
# NT_USE_MBEDTLS builds the Mbed TLS backend of Zephyr on the host, against an Mbed TLS 4 that CMake finds
# (MbedTLS_DIR), so that the TLS and DTLS tests can run on it. It is for testing that backend; OpenSSL, when it is
# found, is then used by the tests only, to make their certificates.
option(NT_USE_MBEDTLS "Build TLS with Mbed TLS 4 instead of OpenSSL, to test the backend of Zephyr on the host" OFF)
set(NT_HAVE_MBEDTLS OFF)
set(NT_MBEDTLS_DTLS OFF)
if(NT_ZEPHYR AND CONFIG_NT_TLS)
    set(NT_HAVE_MBEDTLS ON)
    if(CONFIG_NT_DTLS)
        set(NT_MBEDTLS_DTLS ON)
    endif()
elseif(NT_USE_MBEDTLS AND NOT NT_ZEPHYR)
    find_package(MbedTLS 4 CONFIG REQUIRED)
    set(NT_HAVE_MBEDTLS ON)
    set(NT_MBEDTLS_DTLS ON)
endif()
set(NT_HAVE_TLS OFF)
if(NT_HAVE_OPENSSL OR NT_HAVE_MBEDTLS)
    set(NT_HAVE_TLS ON)
    target_sources(NtNetwork PRIVATE
        src/network/qssl.cpp
        src/network/qsslserver.cpp
        src/network/qsslsocket.cpp)
    if(NT_HAVE_MBEDTLS)
        target_sources(NtNetwork PRIVATE src/network/qtlsbackend_mbedtls.cpp)
        if(NT_ZEPHYR)
            # The interface library of Zephyr's Mbed TLS module.
            target_link_libraries(NtNetwork PRIVATE mbedTLS)
        else()
            target_link_libraries(NtNetwork PRIVATE MbedTLS::mbedtls)
        endif()
    else()
        target_sources(NtNetwork PRIVATE src/network/qtlsbackend_openssl.cpp)
        target_link_libraries(NtNetwork PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    endif()
    # QDtls: always with OpenSSL; with Mbed TLS where it is asked for (CONFIG_NT_DTLS on Zephyr, doc/zephyr.h).
    if(NOT NT_HAVE_MBEDTLS OR NT_MBEDTLS_DTLS)
        target_sources(NtNetwork PRIVATE src/network/qdtls.cpp)
    else()
        target_compile_definitions(NtNetwork PUBLIC QT_NO_DTLS)
    endif()
else()
    target_compile_definitions(NtNetwork PUBLIC QT_NO_SSL QT_NO_DTLS)
endif()
if(WIN32)
    # Winsock, and the list of network adapters.
    target_link_libraries(NtNetwork PRIVATE ws2_32 iphlpapi)
    target_compile_definitions(NtNetwork PRIVATE _WIN32_WINNT=0x0A00)
endif()
nt_set_compile_options(NtNetwork)

# Nt GPIO: GPIO lines, PWM, ADC, DAC, I2C and SPI. On Linux through the GPIO character device, sysfs
# and /dev/i2c-N and /dev/spidevB.C; on Zephyr, when CONFIG_NT_GPIO is set, through its drivers.
if(NOT WIN32 AND NOT NT_MACOS AND (NOT NT_ZEPHYR OR CONFIG_NT_GPIO))
add_library(NtGpio
    src/gpio/qgpioline.cpp
    src/gpio/qperipheral.cpp
    src/gpio/qpwmchannel.cpp
    src/gpio/qanaloginput.cpp
    src/gpio/qanalogoutput.cpp
    src/gpio/qcharacterdisplay.cpp
    src/gpio/qi2cdevice.cpp
    src/gpio/qspidevice.cpp
    src/gpio/qssd1322display.cpp)
add_library(Nt::Gpio ALIAS NtGpio)
target_include_directories(NtGpio
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtGpio>
        $<INSTALL_INTERFACE:include/nt6/QtGpio>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gpio
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtGpio PUBLIC NtCore)
if(NT_ZEPHYR)
    target_compile_options(NtGpio PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    set(_nt_gpio_zephyr_backend src/zephyr/qgpiobackend_zephyr.cpp)
    target_sources(NtGpio PRIVATE
        ${_nt_gpio_zephyr_backend}
        src/zephyr/qperipheralbackend_zephyr.cpp)
    # The table of devicetree names expands the devicetree's macros with empty variadic arguments, which
    # -Wpedantic reports thousands of times while preprocessing (no #pragma reaches that stage).
    set_source_files_properties(${_nt_gpio_zephyr_backend} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
    # Each peripheral class works when its Zephyr driver class is configured, and fails open()
    # with UnsupportedOperationError when it is not.
    foreach(peripheral PWM ADC DAC I2C SPI ADC_CONFIGURABLE_INPUTS)
        if(CONFIG_${peripheral})
            target_compile_definitions(NtGpio PRIVATE NT_HAVE_${peripheral}=1)
        else()
            target_compile_definitions(NtGpio PRIVATE NT_HAVE_${peripheral}=0)
        endif()
    endforeach()
else()
    target_sources(NtGpio PRIVATE
        src/gpio/qgpiobackend_linux.cpp
        src/gpio/qhwemulator.cpp
        src/gpio/qperipheralbackend_linux.cpp)
    # NT_GPIO_EMULATOR sends the lines and buses to an emulator such as ntdisplayemu.
    target_compile_definitions(NtGpio PRIVATE NT_HAVE_HW_EMULATOR)
endif()
nt_set_compile_options(NtGpio)
endif() # NOT WIN32 AND NOT NT_MACOS AND (NOT NT_ZEPHYR OR CONFIG_NT_GPIO)

# Nt SerialPort: POSIX terminals on Linux, and the UART drivers of Zephyr when CONFIG_NT_SERIALPORT asks.
if(NOT NT_ANDROID AND (NOT NT_ZEPHYR OR CONFIG_NT_SERIALPORT))
add_library(NtSerialPort
    src/serialport/qserialport.cpp
    src/serialport/qserialportinfo.cpp
)
add_library(Nt::SerialPort ALIAS NtSerialPort)
add_library(Qt6::SerialPort ALIAS NtSerialPort)
target_include_directories(NtSerialPort
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtSerialPort>
        $<INSTALL_INTERFACE:include/nt6/QtSerialPort>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/serialport
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtSerialPort PUBLIC NtCore)
if(NT_ZEPHYR)
    target_compile_options(NtSerialPort PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    set(_nt_serialport_zephyr_backend src/zephyr/qserialportengine_zephyr.cpp)
    target_sources(NtSerialPort PRIVATE ${_nt_serialport_zephyr_backend})
    # The table of node labels expands the devicetree's macros with empty variadic arguments, which -Wpedantic reports.
    set_source_files_properties(${_nt_serialport_zephyr_backend} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
else()
    target_sources(NtSerialPort PRIVATE
        src/serialport/qserialportbaud_linux.cpp
        src/serialport/qserialportengine_unix.cpp
        src/serialport/qserialportinfo_linux.cpp)
endif()
nt_set_compile_options(NtSerialPort)
endif() # NOT NT_ANDROID AND (NOT NT_ZEPHYR OR CONFIG_NT_SERIALPORT)

# The other modules need a hosted system. This block ends after Nt Test.
if(NOT NT_ZEPHYR)


add_library(NtSql
    src/sql/qsqldatabase.cpp
    src/sql/qsqldriver.cpp
    src/sql/qsqldriverplugin.cpp
    src/sql/qsqlerror.cpp
    src/sql/qsqlfield.cpp
    src/sql/qsqlquery.cpp
    src/sql/qsqlquerymodel.cpp
    src/sql/qsqlrecord.cpp
    src/sql/qsqlrelationaltablemodel.cpp
    src/sql/qsqlresult.cpp
    src/sql/qsqltablemodel.cpp
)
add_library(Nt::Sql ALIAS NtSql)
add_library(Qt6::Sql ALIAS NtSql)
target_include_directories(NtSql
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtSql>
        $<INSTALL_INTERFACE:include/nt6/QtSql>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/sql
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtSql PUBLIC NtCore)
# The QSQLITE driver uses the system's SQLite, or the SQLite that is bundled in third_party/sqlite (public domain), or
# SQLite3 Multiple Ciphers (third_party/sqlite3mc, MIT), the same SQLite with encryption of the database file.
# The bundled one is used for Android, whose NDK has none, when NT_BUNDLED_SQLITE is ON, and, if it is AUTO (the
# default), when the system has none.
option(NT_USE_SQLITE "Build the QSQLITE driver of Nt SQL" ON)
set(NT_BUNDLED_SQLITE AUTO CACHE STRING "Compile the bundled SQLite into Nt SQL: ON, OFF, or AUTO (when the system has none)")
set_property(CACHE NT_BUNDLED_SQLITE PROPERTY STRINGS AUTO ON OFF)
# The cipher build is a bundled build: it replaces the plain amalgamation, and is used even if the system has SQLite.
# NT_BUNDLED_SQLITE=OFF means the system's SQLite and so no cipher.
option(NT_SQLITE_CIPHER "QSQLITE with SQLite3 Multiple Ciphers (passphrase, SQLCipher 4 compatible), bundled" ON)
set(NT_HAVE_SQLITE OFF)
set(NT_SQLITE_IS_BUNDLED OFF)
set(NT_SQLITE_HAS_CIPHER OFF)
if(NT_USE_SQLITE AND NT_SQLITE_CIPHER AND NOT NT_BUNDLED_SQLITE STREQUAL "OFF")
    set(NT_SQLITE_HAS_CIPHER ON)
endif()
if(NT_USE_SQLITE)
    if(NT_SQLITE_HAS_CIPHER OR NT_BUNDLED_SQLITE STREQUAL "ON" OR (ANDROID AND NOT NT_BUNDLED_SQLITE STREQUAL "OFF"))
        set(NT_SQLITE_IS_BUNDLED ON)
    else()
        find_package(SQLite3 QUIET)
        if(SQLite3_FOUND)
            set(NT_HAVE_SQLITE ON)
        elseif(NOT NT_BUNDLED_SQLITE STREQUAL "OFF")
            set(NT_SQLITE_IS_BUNDLED ON)
        else()
            message(WARNING "SQLite 3 was not found: building Nt SQL without the QSQLITE driver")
        endif()
    endif()
endif()
# The driver is listed once, whichever SQLite it is built with.
set(NT_SQLITE_DRIVER src/sql/qsqlitedriver.cpp)
if(NT_SQLITE_IS_BUNDLED)
    set(NT_HAVE_SQLITE ON)
    enable_language(C)
    if(NT_SQLITE_HAS_CIPHER)
        set(NT_SQLITE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite3mc)
        set(NT_SQLITE_SOURCE ${NT_SQLITE_DIR}/sqlite3mc_amalgamation.c)
        message(STATUS "Nt SQL: QSQLITE uses SQLite3 Multiple Ciphers (third_party/sqlite3mc), passphrase supported")
    else()
        set(NT_SQLITE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite)
        set(NT_SQLITE_SOURCE ${NT_SQLITE_DIR}/sqlite3.c)
        message(STATUS "Nt SQL: QSQLITE uses the bundled SQLite (third_party/sqlite)")
    endif()
    # An object library of its own, so that the C code does not get the C++ warning options of Nt.
    add_library(NtSqliteBundled OBJECT ${NT_SQLITE_SOURCE})
    set_target_properties(NtSqliteBundled PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
    # The hardening and sanitizers still apply (not the warnings): this object goes into libNtSql.a, and a
    # program that links it is CET-marked only if every object it links is. GCC on Ubuntu enables
    # -fcf-protection by default; on AlmaLinux and Arch only these flags add it.
    target_compile_options(NtSqliteBundled PRIVATE ${_nt_hardening_flags} ${_nt_sanitize_flags})
    # R*Tree: the spatial index GeoPackage files use (gpkg_rtree_index), as the system SQLite of the Linux
    # distributions has it.
    target_compile_definitions(NtSqliteBundled PRIVATE
        SQLITE_THREADSAFE=2 SQLITE_ENABLE_COLUMN_METADATA SQLITE_OMIT_LOAD_EXTENSION SQLITE_ENABLE_RTREE)
    if(NT_SQLITE_HAS_CIPHER)
        # The SQLCipher 4 compatible scheme, so that the files open with the standard sqlcipher tools.
        target_compile_definitions(NtSqliteBundled PRIVATE CODEC_TYPE=CODEC_TYPE_SQLCIPHER)
    endif()
    target_include_directories(NtSqliteBundled PUBLIC ${NT_SQLITE_DIR})
    target_sources(NtSql PRIVATE ${NT_SQLITE_DRIVER} $<TARGET_OBJECTS:NtSqliteBundled>)
    target_compile_definitions(NtSql PRIVATE NT_HAVE_SQLITE NT_SQLITE_COLUMN_METADATA)
    target_include_directories(NtSql PRIVATE ${NT_SQLITE_DIR})
    if(NT_SQLITE_HAS_CIPHER)
        target_compile_definitions(NtSql PRIVATE NT_SQLITE_CIPHER)
    endif()
    if(UNIX AND NOT ANDROID)
        target_link_libraries(NtSql PRIVATE ${CMAKE_DL_LIBS} m)
    endif()
elseif(NT_HAVE_SQLITE)
    target_sources(NtSql PRIVATE ${NT_SQLITE_DRIVER})
    target_compile_definitions(NtSql PRIVATE NT_HAVE_SQLITE)
    target_link_libraries(NtSql PRIVATE SQLite::SQLite3)
    # The table that a column of a query comes from is only known to an SQLite that was built to tell.
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_LIBRARIES SQLite::SQLite3)
    check_cxx_source_compiles("#include <sqlite3.h>
int main() { return sqlite3_column_table_name(nullptr, 0) != nullptr; }" NT_SQLITE_COLUMN_METADATA)
    unset(CMAKE_REQUIRED_LIBRARIES)
    if(NT_SQLITE_COLUMN_METADATA)
        target_compile_definitions(NtSql PRIVATE NT_SQLITE_COLUMN_METADATA)
    endif()
endif()
# The QPSQL driver of Nt SQL, on libpq. It is built when libpq is found.
option(NT_USE_PSQL "Build the QPSQL driver of Nt SQL, if libpq is found" ON)
set(NT_HAVE_PSQL OFF)
if(NT_USE_PSQL AND NOT ANDROID)
    find_package(PostgreSQL QUIET)
    if(PostgreSQL_FOUND)
        set(NT_HAVE_PSQL ON)
        target_sources(NtSql PRIVATE src/sql/qpsqldriver.cpp)
        target_compile_definitions(NtSql PRIVATE NT_HAVE_PSQL)
        target_link_libraries(NtSql PRIVATE PostgreSQL::PostgreSQL)
        message(STATUS "Nt SQL: QPSQL driver on libpq ${PostgreSQL_VERSION_STRING}")
    else()
        message(STATUS "Nt SQL: libpq not found, building without the QPSQL driver")
    endif()
endif()
nt_set_compile_options(NtSql)

add_library(NtDBus
    src/dbus/qdbusabstractadaptor.cpp
    src/dbus/qdbusabstractinterface.cpp
    src/dbus/qdbusargument.cpp
    src/dbus/qdbusconnection.cpp
    src/dbus/qdbusconnectioninterface.cpp
    src/dbus/qdbuscontext.cpp
    src/dbus/qdbuserror.cpp
    src/dbus/qdbusextratypes.cpp
    src/dbus/qdbusinterface.cpp
    src/dbus/qdbusmessage.cpp
    src/dbus/qdbusmetatype.cpp
    src/dbus/qdbusobjects.cpp
    src/dbus/qdbuspendingcall.cpp
    src/dbus/qdbusserver.cpp
    src/dbus/qdbusservicewatcher.cpp
    src/dbus/qdbustransport_unix.cpp
    src/dbus/qdbusunixfiledescriptor.cpp
    src/dbus/qdbusutil.cpp
    src/dbus/qdbusvirtualobject.cpp
)
add_library(Nt::DBus ALIAS NtDBus)
add_library(Qt6::DBus ALIAS NtDBus)
target_include_directories(NtDBus
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtDBus>
        $<INSTALL_INTERFACE:include/nt6/QtDBus>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/dbus
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtDBus PUBLIC NtCore)
nt_set_compile_options(NtDBus)

# Nt Bluetooth (the API of Qt Bluetooth). Bluetooth Low Energy in the central role: BlueZ over Nt D-Bus on Linux,
# android.bluetooth through NtActivity on Android. On Linux also Bluetooth Classic (device and service discovery,
# RFCOMM and L2CAP sockets and servers, the local adapter) and the Low Energy peripheral role, through BlueZ and the
# kernel's own sockets (AF_BLUETOOTH), so it needs neither libbluetooth nor its headers. Elsewhere the classes report
# that the platform is not supported.
add_library(NtBluetooth
    src/bluetooth/qbluetooth.cpp
    src/bluetooth/qbluetoothaddress.cpp
    src/bluetooth/qbluetoothdevicediscoveryagent.cpp
    src/bluetooth/qbluetoothdeviceinfo.cpp
    src/bluetooth/qbluetoothhostinfo.cpp
    src/bluetooth/qbluetoothserviceinfo.cpp
    src/bluetooth/qbluetoothuuid.cpp
    src/bluetooth/qlowenergyadvertisingdata.cpp
    src/bluetooth/qlowenergyadvertisingparameters.cpp
    src/bluetooth/qlowenergycharacteristic.cpp
    src/bluetooth/qlowenergycharacteristicdata.cpp
    src/bluetooth/qlowenergyconnectionparameters.cpp
    src/bluetooth/qlowenergycontroller.cpp
    src/bluetooth/qlowenergydescriptordata.cpp
    src/bluetooth/qlowenergyservice.cpp
    src/bluetooth/qlowenergyservicedata.cpp
)
add_library(Nt::Bluetooth ALIAS NtBluetooth)
add_library(Qt6::Bluetooth ALIAS NtBluetooth)
target_include_directories(NtBluetooth
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtBluetooth>
        $<INSTALL_INTERFACE:include/nt6/QtBluetooth>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/bluetooth
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtBluetooth PUBLIC NtCore NtNetwork)
if(NT_ANDROID)
    target_sources(NtBluetooth PRIVATE
        src/bluetooth/qbluetoothbackend_android.cpp
        src/bluetooth/qbluetoothsocket_android.cpp)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(NtBluetooth PRIVATE
        src/bluetooth/qbluetoothbackend_bluez.cpp
        src/bluetooth/qbluetoothlocaldevice.cpp
        src/bluetooth/qbluetoothsdp.cpp
        src/bluetooth/qbluetoothserver.cpp
        src/bluetooth/qbluetoothservicediscoveryagent.cpp
        src/bluetooth/qbluetoothserviceinfo_bluez.cpp
        src/bluetooth/qbluetoothsocket.cpp
        src/bluetooth/qbluez.cpp
        src/bluetooth/qlowenergyperipheral_bluez.cpp)
    target_link_libraries(NtBluetooth PRIVATE NtDBus)
else()
    target_sources(NtBluetooth PRIVATE
        src/bluetooth/qbluetoothbackend_null.cpp
        src/bluetooth/qbluetoothsocket_null.cpp)
endif()
if(NT_ANDROID OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The rest of Bluetooth Classic and the local adapter: Linux only.
    target_sources(NtBluetooth PRIVATE src/bluetooth/qbluetoothclassic_null.cpp)
endif()
nt_set_compile_options(NtBluetooth)

endif() # NOT NT_ZEPHYR

# WebSockets and the HTTP server need nothing but Nt Network, so Zephyr builds them when CONFIG_NT_HTTPSERVER asks.
if(NOT NT_ZEPHYR OR CONFIG_NT_HTTPSERVER)

add_library(NtWebSockets
    src/websockets/qmaskgenerator.cpp
    src/websockets/qwebsocket.cpp
    src/websockets/qwebsocketcorsauthenticator.cpp
    src/websockets/qwebsockethandshake.cpp
    src/websockets/qwebsockethandshakeoptions.cpp
    src/websockets/qwebsocketprotocol.cpp
    src/websockets/qwebsocketserver.cpp
)
add_library(Nt::WebSockets ALIAS NtWebSockets)
add_library(Qt6::WebSockets ALIAS NtWebSockets)
target_include_directories(NtWebSockets
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtWebSockets>
        $<INSTALL_INTERFACE:include/nt6/QtWebSockets>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/websockets
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtWebSockets PUBLIC NtNetwork)
nt_set_compile_options(NtWebSockets)

add_library(NtHttpServer
    src/httpserver/qabstracthttpserver.cpp
    src/httpserver/qhttpserver.cpp
    src/httpserver/qhttpserverrequest.cpp
    src/httpserver/qhttpserverresponder.cpp
    src/httpserver/qhttpserverresponse.cpp
    src/httpserver/qhttpserverstream.cpp
    src/httpserver/qhttpserverwebsocketupgraderesponse.cpp
)
add_library(Nt::HttpServer ALIAS NtHttpServer)
add_library(Qt6::HttpServer ALIAS NtHttpServer)
target_include_directories(NtHttpServer
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtHttpServer>
        $<INSTALL_INTERFACE:include/nt6/QtHttpServer>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/httpserver
        ${CMAKE_CURRENT_SOURCE_DIR}/src/websockets
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtHttpServer PUBLIC NtNetwork NtWebSockets)
nt_set_compile_options(NtHttpServer)

endif() # NOT NT_ZEPHYR OR CONFIG_NT_HTTPSERVER

# Nt Network Authorization: OAuth 2.0 on Nt Network.
if(NOT NT_ZEPHYR)
add_library(NtNetworkAuth
    src/networkauth/qabstractoauth.cpp
    src/networkauth/qabstractoauth2.cpp
    src/networkauth/qoauth2authorizationcodeflow.cpp
    src/networkauth/qoauth2deviceauthorizationflow.cpp
    src/networkauth/qoauthreplyhandlers.cpp
)
add_library(Nt::NetworkAuth ALIAS NtNetworkAuth)
add_library(Qt6::NetworkAuth ALIAS NtNetworkAuth)
target_include_directories(NtNetworkAuth
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtNetworkAuth>
        $<INSTALL_INTERFACE:include/nt6/QtNetworkAuth>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/networkauth
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtNetworkAuth PUBLIC NtNetwork)
nt_set_compile_options(NtNetworkAuth)

# Nt WebChannel: QObjects published to JavaScript clients, and their client, qwebchannel.js, as a resource.
add_library(NtWebChannel src/webchannel/qwebchannel.cpp)
add_library(Nt::WebChannel ALIAS NtWebChannel)
add_library(Qt6::WebChannel ALIAS NtWebChannel)
target_include_directories(NtWebChannel
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtWebChannel>
        $<INSTALL_INTERFACE:include/nt6/QtWebChannel>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/webchannel
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtWebChannel PUBLIC NtCore)
nt_set_compile_options(NtWebChannel)

# Nt CoAP: a client of the Constrained Application Protocol (RFC 7252) on Nt Network.
add_library(NtCoap
    src/coap/qcoapclient.cpp
    src/coap/qcoapmessage.cpp
    src/coap/qcoapprotocol.cpp
)
add_library(Nt::Coap ALIAS NtCoap)
add_library(Qt6::Coap ALIAS NtCoap)
target_include_directories(NtCoap
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtCoap>
        $<INSTALL_INTERFACE:include/nt6/QtCoap>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/coap
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtCoap PUBLIC NtNetwork)
nt_set_compile_options(NtCoap)

# Nt Yang (Nt only): YANG modules (RFC 7950), and the data that they describe in JSON and XML.
add_library(NtYang
    src/yang/qyangcontext.cpp
    src/yang/qyangdata.cpp
    src/yang/qyangnode.cpp
    src/yang/qyangparser.cpp
    src/yang/qyangschema.cpp
)
add_library(Nt::Yang ALIAS NtYang)
target_include_directories(NtYang
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtYang>
        $<INSTALL_INTERFACE:include/nt6/QtYang>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/yang
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtYang PUBLIC NtCore)
nt_set_compile_options(NtYang)

# Nt Netconf (Nt only): a client of NETCONF (RFC 6241) over the ssh program or TLS.
add_library(NtNetconf
    src/netconf/qnetconfclient.cpp
    src/netconf/qnetconfprotocol.cpp
    src/netconf/qnetconfreply.cpp
    src/netconf/qnetconfschemaloader.cpp
)
add_library(Nt::Netconf ALIAS NtNetconf)
target_include_directories(NtNetconf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtNetconf>
        $<INSTALL_INTERFACE:include/nt6/QtNetconf>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/netconf
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtNetconf PUBLIC NtNetwork NtYang)
nt_set_compile_options(NtNetconf)

# Nt Restconf (Nt only): a client of RESTCONF (RFC 8040), which configures network devices that have YANG models.
add_library(NtRestconf
    src/restconf/qrestconfclient.cpp
    src/restconf/qrestconfeventstream.cpp
    src/restconf/qrestconfprotocol.cpp
    src/restconf/qrestconfreply.cpp
    src/restconf/qrestconfrequest.cpp
    src/restconf/qrestconfyangpatch.cpp
)
add_library(Nt::Restconf ALIAS NtRestconf)
target_include_directories(NtRestconf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtRestconf>
        $<INSTALL_INTERFACE:include/nt6/QtRestconf>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/restconf
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtRestconf PUBLIC NtNetwork NtYang)
nt_set_compile_options(NtRestconf)
endif() # NOT NT_ZEPHYR

# Nt Feedback: the haptics of Qt Feedback (a Qt 5 module). Android drives the vibrator of the device through JNI; the
# other platforms have no actuators yet.
if(NOT NT_ZEPHYR AND NOT EMSCRIPTEN)
add_library(NtFeedback
    src/feedback/qfeedbackactuator.cpp
    src/feedback/qfeedbackeffect.cpp)
add_library(Nt::Feedback ALIAS NtFeedback)
add_library(Qt6::Feedback ALIAS NtFeedback)
target_include_directories(NtFeedback
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtFeedback>
        $<INSTALL_INTERFACE:include/nt6/QtFeedback>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/feedback
        ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(NtFeedback PUBLIC NtCore)
if(NT_ANDROID)
    target_sources(NtFeedback PRIVATE src/feedback/qfeedbackbackend_android.cpp)
else()
    target_sources(NtFeedback PRIVATE src/feedback/qfeedbackbackend_null.cpp)
endif()
nt_set_compile_options(NtFeedback)
endif()

# Nt Device (Nt only): QWatchdog and QFirmwareUpdate. Linux and Android use /dev/watchdog and a file or partition;
# Zephyr (CONFIG_NT_DEVICE) its watchdog drivers and MCUboot.
if((NT_ZEPHYR AND CONFIG_NT_DEVICE) OR (NOT NT_ZEPHYR AND (CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NT_ANDROID)))
add_library(NtDevice
    src/device/qdevice.cpp
    src/device/qfirmwareupdate.cpp
    src/device/qwatchdog.cpp)
add_library(Nt::Device ALIAS NtDevice)
target_include_directories(NtDevice
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtDevice>
        $<INSTALL_INTERFACE:include/nt6/QtDevice>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/device
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtDevice PUBLIC NtCore)
if(NT_ZEPHYR)
    target_compile_options(NtDevice PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    set(_nt_device_zephyr_backend src/zephyr/qdevicebackend_zephyr.cpp)
    target_sources(NtDevice PRIVATE ${_nt_device_zephyr_backend})
    # The devicetree's macros expand with empty variadic arguments, which -Wpedantic reports.
    set_source_files_properties(${_nt_device_zephyr_backend} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
else()
    target_sources(NtDevice PRIVATE src/device/qdevicebackend_linux.cpp)
endif()
nt_set_compile_options(NtDevice)
endif()

# Nt Tsn (Nt only): time-sensitive networking. QTsnClock (PTP clocks), QTsnCycleTimer, QTsnUdpSocket with launch
# times, the gate schedule, credit-based shapers and their JSON configuration. Linux installs it as tc qdiscs (taprio,
# mqprio, etf, cbs) over rtnetlink; Zephyr (CONFIG_NT_TSN) hands it to the Ethernet driver's Qbv, Qav and TXTIME
# offloads. The platform part is in src/tsn/*_linux.cpp and, for Zephyr, in src/zephyr.
if((NT_ZEPHYR AND CONFIG_NT_TSN) OR (NOT NT_ZEPHYR AND NOT NT_ANDROID AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
add_library(NtTsn
    src/tsn/qtsnclock.cpp
    src/tsn/qtsnconfiguration.cpp
    src/tsn/qtsnconfiguration_yang.cpp
    src/tsn/qtsncreditshaper.cpp
    src/tsn/qtsncycletimer.cpp
    src/tsn/qtsndiagnostics.cpp
    src/tsn/qtsndiagnosticsclient.cpp
    src/tsn/qtsndiagnosticsserver.cpp
    src/tsn/qtsninterface.cpp
    src/tsn/qtsnmonitor.cpp
    src/tsn/qtsnptpmanagement.cpp
    src/tsn/qtsnredundantudpsocket.cpp
    src/tsn/qtsnschedule.cpp
    src/tsn/qtsnsequencerecovery.cpp
    src/tsn/qtsnstatistics.cpp
    src/tsn/qtsnstream.cpp
    src/tsn/qtsnstreamfilter.cpp
    src/tsn/qtsntimesync.cpp
    src/tsn/qtsntrafficcontrol.cpp
    src/tsn/qtsnudpsocket.cpp
)
add_library(Nt::Tsn ALIAS NtTsn)
target_include_directories(NtTsn
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtTsn>
        $<INSTALL_INTERFACE:include/nt6/QtTsn>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/tsn
        ${CMAKE_CURRENT_SOURCE_DIR}/src/network
)
target_link_libraries(NtTsn PUBLIC NtCore NtNetwork)
if(NT_ZEPHYR)
    target_compile_options(NtTsn PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    target_include_directories(NtTsn PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/zephyr)
    set(_nt_tsn_zephyr_backend src/zephyr/qtsnplatform_zephyr.cpp)
    target_sources(NtTsn PRIVATE ${_nt_tsn_zephyr_backend})
    # Zephyr's headers use variadic macros with no arguments, which -Wpedantic reports.
    set_source_files_properties(${_nt_tsn_zephyr_backend} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
else()
    target_sources(NtTsn PRIVATE
        src/tsn/qtsnnetlink_linux.cpp
        src/tsn/qtsnplatform_linux.cpp
        src/tsn/qtsntimesync_linux.cpp)
endif()
nt_set_compile_options(NtTsn)
endif()

# Nt Mqtt: the MQTT 3.1, 3.1.1 and 5 client of Qt MQTT, on Nt Network. Zephyr builds it when CONFIG_NT_MQTT asks.
if(NOT NT_ZEPHYR OR CONFIG_NT_MQTT)
add_library(NtMqtt
    src/mqtt/qmqttclient.cpp
    src/mqtt/qmqttconnection.cpp
    src/mqtt/qmqttmessage.cpp
    src/mqtt/qmqttproperties.cpp
    src/mqtt/qmqttsubscription.cpp
    src/mqtt/qmqtttopicname.cpp)
add_library(Nt::Mqtt ALIAS NtMqtt)
add_library(Qt6::Mqtt ALIAS NtMqtt)
target_include_directories(NtMqtt
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtMqtt>
        $<INSTALL_INTERFACE:include/nt6/QtMqtt>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/mqtt
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtMqtt PUBLIC NtNetwork)
if(NT_ZEPHYR)
    target_compile_options(NtMqtt PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
endif()
nt_set_compile_options(NtMqtt)
endif() # NOT NT_ZEPHYR OR CONFIG_NT_MQTT

# Nt ZeroConf (the API of the QtZeroConf library): finds and publishes services on the local network with DNS-SD. The
# Avahi daemon does the work, over D-Bus, so it is built for Linux only.
if(NOT NT_ZEPHYR AND NOT NT_ANDROID AND NOT WIN32 AND NOT NT_WASM AND NOT NT_MACOS)
add_library(NtZeroConf
    src/zeroconf/qzeroconf.cpp
    src/zeroconf/qzeroconf_avahi.cpp)
add_library(Nt::ZeroConf ALIAS NtZeroConf)
target_include_directories(NtZeroConf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtZeroConf>
        $<INSTALL_INTERFACE:include/nt6/QtZeroConf>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/zeroconf
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtZeroConf PUBLIC NtNetwork PRIVATE NtDBus)
nt_set_compile_options(NtZeroConf)
endif()

# Nt Cast (Nt only): finds Cast devices on the network and plays media on them, on Nt Network. Cast devices take
# only TLS connections, so it is built only when Nt Network has TLS (NT_HAVE_TLS). Not on Zephyr.
if(NOT NT_ZEPHYR AND NT_HAVE_TLS)
add_library(NtCast
    src/cast/qcastdevice.cpp
    src/cast/qcastdiscovery.cpp
    src/cast/qcastmdns.cpp
    src/cast/qcastmedia.cpp
    src/cast/qcastmessage.cpp)
add_library(Nt::Cast ALIAS NtCast)
target_include_directories(NtCast
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtCast>
        $<INSTALL_INTERFACE:include/nt6/QtCast>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/cast
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtCast PUBLIC NtNetwork)
nt_set_compile_options(NtCast)
endif()

# Nt Installer: the engine of the Qt Installer Framework (see doc/internal/installer-framework-plan.md): the settings
# and packages of an installer, its operations with undo, installing and removing. The archives are tar and zip, with
# the compression libraries that are found; liblzma (tar.xz) is looked for here. Hosted platforms with processes only.
if(NOT NT_ZEPHYR AND NOT NT_WASM AND NOT NT_ANDROID AND NOT WIN32)
add_library(NtInstaller
    src/installer/archive.cpp
    src/installer/binarycontent.cpp
    src/installer/component.cpp
    src/installer/operation.cpp
    src/installer/operations.cpp
    src/installer/packageinfo.cpp
    src/installer/packagemanagercore.cpp
    src/installer/settings.cpp)
add_library(Nt::Installer ALIAS NtInstaller)
target_include_directories(NtInstaller
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtInstaller>
        $<INSTALL_INTERFACE:include/nt6/QtInstaller>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/installer
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtInstaller PUBLIC NtCore)
nt_link_compression(NtInstaller)
option(NT_USE_LZMA "Read and write tar.xz archives in Nt Installer with the system liblzma" ON)
set(NT_HAVE_LZMA OFF)
if(NT_USE_LZMA AND NOT CMAKE_CROSSCOMPILING)
    find_package(LibLZMA QUIET)
    if(LIBLZMA_FOUND)
        set(NT_HAVE_LZMA ON)
        target_compile_definitions(NtInstaller PRIVATE NT_HAVE_LZMA)
        target_include_directories(NtInstaller SYSTEM PRIVATE ${LIBLZMA_INCLUDE_DIRS})
        target_link_libraries(NtInstaller PRIVATE ${LIBLZMA_LIBRARIES})
    else()
        message(WARNING "liblzma was not found: building Nt Installer without tar.xz archives")
    endif()
endif()
nt_set_compile_options(NtInstaller)
endif()

# Nt SerialBus: CAN, the CAN frame processor and DBC files, and Modbus. CAN needs Nt Core only. Linux has SocketCAN,
# Zephyr (CONFIG_NT_SERIALBUS) its CAN drivers, and every platform the virtual bus inside the process.
if(NOT NT_ZEPHYR OR CONFIG_NT_SERIALBUS)
add_library(NtSerialBus
    src/serialbus/qcanbus.cpp
    src/serialbus/qcanbus_virtual.cpp
    src/serialbus/qcanbusdevice.cpp
    src/serialbus/qcanbusdeviceinfo.cpp
    src/serialbus/qcanbusframe.cpp
    src/serialbus/qcandbcfileparser.cpp
    src/serialbus/qcanframeprocessor.cpp
    src/serialbus/qcanmessagedescription.cpp
    src/serialbus/qcansignaldescription.cpp
    src/serialbus/qcanuniqueiddescription.cpp
    src/serialbus/qmodbusclient.cpp
    src/serialbus/qmodbusdataunit.cpp
    src/serialbus/qmodbusdevice.cpp
    src/serialbus/qmodbuspdu.cpp
    src/serialbus/qmodbusreply.cpp
    src/serialbus/qmodbusserver.cpp)
add_library(Nt::SerialBus ALIAS NtSerialBus)
add_library(Qt6::SerialBus ALIAS NtSerialBus)
target_include_directories(NtSerialBus
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtSerialBus>
        $<INSTALL_INTERFACE:include/nt6/QtSerialBus>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/serialbus
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtSerialBus PUBLIC NtCore)
# Modbus TCP needs Nt Network and Modbus RTU Nt SerialPort; a build without them (Android has no Nt SerialPort, Zephyr
# needs CONFIG_NT_NETWORK and CONFIG_NT_SERIALPORT) leaves those classes out.
if(TARGET NtNetwork AND (NOT NT_ZEPHYR OR CONFIG_NT_NETWORK))
    target_sources(NtSerialBus PRIVATE src/serialbus/qmodbustcpclient.cpp src/serialbus/qmodbustcpserver.cpp)
    target_link_libraries(NtSerialBus PUBLIC NtNetwork)
endif()
if(TARGET NtSerialPort)
    target_sources(NtSerialBus PRIVATE
        src/serialbus/qmodbusrtu.cpp
        src/serialbus/qmodbusrtuserialclient.cpp
        src/serialbus/qmodbusrtuserialserver.cpp)
    target_link_libraries(NtSerialBus PUBLIC NtSerialPort)
endif()
set(_nt_socketcan 0)
set(_nt_zephyrcan 0)
if(NT_ZEPHYR)
    target_compile_options(NtSerialBus PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    set(_nt_serialbus_zephyr_backend src/zephyr/qcanbus_zephyr.cpp)
    target_sources(NtSerialBus PRIVATE ${_nt_serialbus_zephyr_backend})
    # The table of controllers expands the devicetree's macros with empty variadic arguments, which -Wpedantic reports
    # while preprocessing (no #pragma reaches that stage).
    set_source_files_properties(${_nt_serialbus_zephyr_backend} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
    set(_nt_zephyrcan 1)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(NtSerialBus PRIVATE src/serialbus/qcanbus_socketcan.cpp)
    set(_nt_socketcan 1)
endif()
target_compile_definitions(NtSerialBus PRIVATE NT_SERIALBUS_SOCKETCAN=${_nt_socketcan} NT_SERIALBUS_ZEPHYR=${_nt_zephyrcan})
nt_set_compile_options(NtSerialBus)
endif() # NOT NT_ZEPHYR OR CONFIG_NT_SERIALBUS

# Nt Sensors: a subset of Qt Sensors. It needs Nt Core only. Linux reads the Industrial I/O devices of the kernel and the
# ACPI lid, Android the NDK's ASensorManager and Zephyr (CONFIG_NT_SENSORS) its sensor drivers; other platforms have no
# sensors yet.
if(NOT NT_ZEPHYR OR CONFIG_NT_SENSORS)
add_library(NtSensors
    src/sensors/qsensor.cpp
    src/sensors/qsensorderived.cpp
    src/sensors/qsensormanager.cpp
    src/sensors/qsensorreadings.cpp)
add_library(Nt::Sensors ALIAS NtSensors)
add_library(Qt6::Sensors ALIAS NtSensors)
target_include_directories(NtSensors
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtSensors>
        $<INSTALL_INTERFACE:include/nt6/QtSensors>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/sensors
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtSensors PUBLIC NtCore)
if(NT_ZEPHYR)
    target_compile_options(NtSensors PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    set(_nt_sensors_zephyr_backend src/zephyr/qsensorbackend_zephyr.cpp)
    target_sources(NtSensors PRIVATE ${_nt_sensors_zephyr_backend})
    # The table of devicetree aliases expands COND_CODE_1() with an empty branch, which -Wpedantic reports while
    # preprocessing (no #pragma reaches that stage).
    set_source_files_properties(${_nt_sensors_zephyr_backend} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
elseif(NT_ANDROID)
    target_sources(NtSensors PRIVATE src/sensors/qsensorbackend_android.cpp)
    target_link_libraries(NtSensors PRIVATE android)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(NtSensors PRIVATE src/sensors/qsensorbackend_iio.cpp)
else()
    target_sources(NtSensors PRIVATE src/sensors/qsensorbackend_null.cpp)
endif()
nt_set_compile_options(NtSensors)
endif() # NOT NT_ZEPHYR OR CONFIG_NT_SENSORS

# The audio part of Nt Multimedia, which needs Nt Core only. It is built with the rest of Nt Multimedia below on a
# hosted system, and on its own for Zephyr when CONFIG_NT_MULTIMEDIA is set, through the I2S and audio codec drivers.
set(NT_MULTIMEDIA_AUDIO_SOURCES
    src/multimedia/qaudiobuffer.cpp
    src/multimedia/qaudiodecoder.cpp
    src/multimedia/qaudiodevice.cpp
    src/multimedia/qaudioformat.cpp
    src/multimedia/qaudioheadset.cpp
    src/multimedia/qaudioinput.cpp
    src/multimedia/qaudiooutput.cpp
    src/multimedia/qaudiosink.cpp
    src/multimedia/qaudiosource.cpp
    src/multimedia/qaudiostream.cpp
    src/multimedia/qmediadevices.cpp
    src/multimedia/qmediaformat.cpp
    src/multimedia/qsoundeffect.cpp
    src/multimedia/qtaudio.cpp
    src/multimedia/qwavedecoder.cpp)
if(NT_ZEPHYR AND CONFIG_NT_MULTIMEDIA)
add_library(NtMultimedia ${NT_MULTIMEDIA_AUDIO_SOURCES} src/zephyr/qaudiobackend_zephyr.cpp)
add_library(Nt::Multimedia ALIAS NtMultimedia)
target_include_directories(NtMultimedia
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtMultimedia>
        $<INSTALL_INTERFACE:include/nt6/QtMultimedia>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/multimedia
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtMultimedia PUBLIC NtCore)
# Cameras and video need Nt GUI, which Zephyr does not have.
target_compile_definitions(NtMultimedia PUBLIC QT_NO_CAMERA)
target_compile_options(NtMultimedia PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
nt_set_compile_options(NtMultimedia)
endif() # NT_ZEPHYR AND CONFIG_NT_MULTIMEDIA

# Nt FM, the FM synthesiser of game sound effects: built on the hosted systems below, and for Zephyr when CONFIG_NT_FM
# is set. Its default sound output on Zephyr is the audio codec of Nt Multimedia, when CONFIG_NT_MULTIMEDIA is set too.
set(NT_FM_SOURCES
    src/fm/qfmbank.cpp
    src/fm/qfmdtmf.cpp
    src/fm/qfmengine.cpp
    src/fm/qfmmidi.cpp
    src/fm/qfmmusic.cpp
    src/fm/qfmopl.cpp
    src/fm/qfmpatch.cpp
    src/fm/qfmsynth.cpp)
# The output of platforms without a default one, where Engine::start() needs an AudioOutput of the application's.
set(NT_FM_NULL_OUTPUT src/fm/qfmoutput_null.cpp)
if(NT_ZEPHYR AND CONFIG_NT_FM)
add_library(NtFM ${NT_FM_SOURCES})
add_library(Nt::FM ALIAS NtFM)
target_include_directories(NtFM
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtFM>
        $<INSTALL_INTERFACE:include/nt6/QtFM>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/fm
)
target_link_libraries(NtFM PUBLIC NtCore)
if(CONFIG_NT_MULTIMEDIA)
    target_sources(NtFM PRIVATE src/zephyr/qfmoutput_zephyr.cpp)
    target_include_directories(NtFM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/multimedia ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(NtFM PRIVATE NtMultimedia)
else()
    target_sources(NtFM PRIVATE ${NT_FM_NULL_OUTPUT})
endif()
target_compile_options(NtFM PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
nt_set_compile_options(NtFM)
endif() # NT_ZEPHYR AND CONFIG_NT_FM

# The fonts of a Zephyr build are embedded into the program: the Noto Sans of third_party with CONFIG_NT_GUI_NOTO_SANS,
# and the files that CONFIG_NT_GUI_FONTS names, relative to the application. The font engine lists them as the fonts of
# the system (src/gui/platforms/zephyr/qzephyrfonts_p.h).
function(nt_zephyr_embed_fonts target)
    set(_fonts)
    if(CONFIG_NT_GUI_NOTO_SANS)
        list(APPEND _fonts ${CMAKE_CURRENT_SOURCE_DIR}/third_party/noto-sans/NotoSans-Regular.ttf)
    endif()
    if(CONFIG_NT_GUI_FONTS)
        separate_arguments(_extra UNIX_COMMAND "${CONFIG_NT_GUI_FONTS}")
        foreach(_font ${_extra})
            if(NOT IS_ABSOLUTE "${_font}")
                set(_font "${APPLICATION_SOURCE_DIR}/${_font}")
            endif()
            if(NOT EXISTS "${_font}")
                message(FATAL_ERROR "CONFIG_NT_GUI_FONTS names ${_font}, which does not exist")
            endif()
            list(APPEND _fonts "${_font}")
        endforeach()
    endif()
    set(_dir ${CMAKE_CURRENT_BINARY_DIR}/nt_zephyr_fonts)
    set(_code "// Generated by nt_zephyr_embed_fonts() in CMakeLists.txt.\n")
    string(APPEND _code "#include \"platforms/zephyr/qzephyrfonts_p.h\"\n\nnamespace {\n")
    set(_table "")
    set(_count 0)
    foreach(_font ${_fonts})
        generate_inc_file_for_target(${target} ${_font} ${_dir}/font${_count}.inc)
        get_filename_component(_name ${_font} NAME)
        string(APPEND _code "alignas(4) const unsigned char font${_count}[] = {\n#include \"font${_count}.inc\"\n};\n")
        string(APPEND _table "    {\"${_name}\", font${_count}, sizeof(font${_count})},\n")
        math(EXPR _count "${_count} + 1")
    endforeach()
    if(_count EQUAL 0)
        set(_table "    {nullptr, nullptr, 0},\n")
    endif()
    string(APPEND _code "} // namespace\n\nnamespace QtZephyrPrivate {\n\nconst EmbeddedFont embeddedFonts[] = {\n"
                        "${_table}};\nconst int embeddedFontCount = ${_count};\n\n} // namespace QtZephyrPrivate\n")
    file(CONFIGURE OUTPUT ${_dir}/nt_zephyr_fonts.cpp CONTENT "${_code}" @ONLY)
    target_sources(${target} PRIVATE ${_dir}/nt_zephyr_fonts.cpp)
    target_include_directories(${target} PRIVATE ${_dir})
endfunction()

# Nt GUI and Nt Widgets build on Zephyr with CONFIG_NT_GUI and CONFIG_NT_WIDGETS, drawing on the display that the
# devicetree chooses (the zephyr platform, src/gui/platforms/zephyr). See doc/zephyr.h.
if(NOT NT_ZEPHYR OR CONFIG_NT_GUI)

add_library(NtGui
    src/gui/platforms/offscreen/qoffscreenintegration.cpp
    src/gui/qaccessible.cpp
    src/gui/qaccessibleobject.cpp
    src/gui/qaction.cpp
    src/gui/qactiongroup.cpp
    src/gui/qbackingstore.cpp
    src/gui/qbitmap.cpp
    src/gui/qbrush.cpp
    src/gui/qcolor.cpp
    src/gui/qcursor.cpp
    src/gui/qegl.cpp
    src/gui/qevent.cpp
    src/gui/qfont.cpp
    src/gui/qfontinfo.cpp
    src/gui/qfontdatabase.cpp
    src/gui/qfontengine.cpp
    src/gui/qopentypekerning.cpp
    src/gui/qfontmetrics.cpp
    src/gui/qguiapplication.cpp
    src/gui/qclipboard.cpp
    src/gui/qabstractfileiconprovider.cpp
    src/gui/qinputdevice.cpp
    src/gui/qinputmethod.cpp
    src/gui/qstandarditemmodel.cpp
    src/gui/qdesktopservices.cpp
    src/gui/qvalidator.cpp
    src/gui/qdrag.cpp
    src/gui/qicon.cpp
    src/gui/qimage.cpp
    src/gui/qimagebmp.cpp
    src/gui/qimagegif.cpp
    src/gui/qimageicns.cpp
    src/gui/qimageico.cpp
    src/gui/qimageio.cpp
    src/gui/qimagejpeg.cpp
    src/gui/qimagepng.cpp
    src/gui/qimagepnm.cpp
    src/gui/qimagetga.cpp
    src/gui/qimagetiff.cpp
    src/gui/qimagewbmp.cpp
    src/gui/qimagewebp.cpp
    src/gui/qimagexbm.cpp
    src/gui/qimagexpm.cpp
    src/gui/qimagereader.cpp
    src/gui/qimagewriter.cpp
    src/gui/qkeysequence.cpp
    src/gui/qmatrix4x4.cpp
    src/gui/qmovie.cpp
    src/gui/qoffscreensurface.cpp
    src/gui/qopenglcontext.cpp
    src/gui/qopenglextrafunctions.cpp
    src/gui/qopenglfunctions.cpp
    src/gui/qpagedpaintdevice.cpp
    src/gui/qpagelayout.cpp
    src/gui/qpagesize.cpp
    src/gui/qpaintdevice.cpp
    src/gui/qpaintdevicewindow.cpp
    src/gui/qpaintengine.cpp
    src/gui/qpainter.cpp
    src/gui/qglass.cpp
    src/gui/qpainterpath.cpp
    src/gui/qpathclipper.cpp
    src/gui/qpdfengine.cpp
    src/gui/qpdfwriter.cpp
    src/gui/qpalette.cpp
    src/gui/qpen.cpp
    src/gui/qpixmap.cpp
    src/gui/qpixmapcache.cpp
    src/gui/qquaternion.cpp
    src/gui/qplatform.cpp
    src/gui/qpointingdevice.cpp
    src/gui/qplatforminputcontext.cpp
    src/gui/qrasterizer.cpp
    src/gui/qrasterpaintengine.cpp
    src/gui/qrasterwindow.cpp
    src/gui/qregion.cpp
    src/gui/qscreen.cpp
    src/gui/qshortcut.cpp
    src/gui/qstatictext.cpp
    src/gui/qstylehints.cpp
    src/gui/qsurface.cpp
    src/gui/qsurfaceformat.cpp
    src/gui/qsyntaxhighlighter.cpp
    src/gui/qtestsupport_gui.cpp
    src/gui/qtextcursor.cpp
    src/gui/qtextdocument.cpp
    src/gui/qtextdocumentediting.cpp
    src/gui/qtextdocumentfragment.cpp
    src/gui/qtextformat.cpp
    src/gui/qtextmarkdown.cpp
    src/gui/qmermaid.cpp
    src/gui/qdiagram.cpp
    src/gui/qmathtex.cpp
    src/gui/qsvgbob.cpp
    src/gui/qtextlayout.cpp
    src/gui/qtextshaping.cpp
    src/gui/qtextlayout_api.cpp
    src/gui/qtransform.cpp
    src/gui/qundogroup.cpp
    src/gui/qundostack.cpp
    src/gui/qvectornd.cpp
    src/gui/qvulkanfunctions.cpp
    src/gui/qvulkaninstance.cpp
    src/gui/qvulkanwindow.cpp
    src/gui/rhi/qrhi.cpp
    src/gui/rhi/qrhigles2.cpp
    src/gui/rhi/qrhinull.cpp
    src/gui/rhi/qrhivulkan.cpp
    src/gui/rhi/qshader.cpp
    src/gui/qwindow.cpp
    src/gui/qwindowsysteminterface.cpp
)
if(NT_ANDROID)
    # The platform of Android: an activity (NativeActivity, so no Java), its frame put together in software or, once
    # a window renders with OpenGL, on the GPU (qandroidcompositor.cpp), touch as the mouse, and the keys. See
    # doc/android.h.
    target_sources(NtGui PRIVATE
        src/gui/platforms/android/qandroidfiledialog.cpp
        src/gui/platforms/android/qandroidglue.cpp
        src/gui/platforms/android/qandroidintegration.cpp
        src/gui/platforms/android/qandroidcompositor.cpp)
    target_link_libraries(NtGui PRIVATE android log)
    # ANativeActivity_onCreate lives in a static library, which the linker would not otherwise pull in.
    target_link_options(NtGui INTERFACE "LINKER:--undefined=ANativeActivity_onCreate")
endif()
if(NT_WASM)
    # The platform of the web: the windows are drawn into a canvas of the page, with the mouse, touch and keyboard
    # events of the browser. See doc/wasm.h.
    target_sources(NtGui PRIVATE src/gui/platforms/wasm/qwasmintegration.cpp)
endif()
if(WIN32)
    # The platform of Windows: Win32 windows and software rendering into them. See doc/windows.h.
    target_sources(NtGui PRIVATE
        src/gui/platforms/windows/qwindowsbackingstore.cpp
        src/gui/platforms/windows/qwindowsclipboard.cpp
        src/gui/platforms/windows/qwindowsintegration.cpp
        src/gui/platforms/windows/qwindowswindow.cpp)
    target_compile_definitions(NtGui PRIVATE UNICODE _UNICODE _WIN32_WINNT=0x0A00)
    target_link_libraries(NtGui PRIVATE user32 gdi32 dwmapi shcore advapi32)
endif()
if(NT_MACOS)
    # The platform of macOS: AppKit windows, software rendering into the layers of their views, and the event loop
    # waiting in AppKit. Objective-C++ with ARC. See doc/macos.h.
    enable_language(OBJCXX)
    target_sources(NtGui PRIVATE
        src/gui/platforms/cocoa/qcocoaintegration.mm
        src/gui/platforms/cocoa/qcocoawindow.mm)
    target_compile_options(NtGui PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_COCOA)
    target_link_libraries(NtGui PRIVATE "-framework AppKit" "-framework QuartzCore" "-framework CoreGraphics"
                                        "-framework CoreFoundation")
endif()
if(NOT NT_ZEPHYR)
    # The OpenGLES2 backend of QRhi (qrhigles2.cpp) draws through QOpenGLContext; boards without OpenGL
    # leave it out.
    target_compile_definitions(NtGui PRIVATE NT_HAVE_RHI_GLES2)
endif()
if(NT_ZEPHYR)
    # The platform of Zephyr: the display that the devicetree chooses (zephyr,display), with touch, keys and a pointer
    # from the input subsystem. See doc/zephyr.h.
    set(_nt_gui_zephyr_platform src/gui/platforms/zephyr/qzephyrintegration.cpp)
    target_sources(NtGui PRIVATE ${_nt_gui_zephyr_platform})
    # DEVICE_DT_GET() expands with empty variadic arguments, which -Wpedantic reports while preprocessing.
    set_source_files_properties(${_nt_gui_zephyr_platform} PROPERTIES COMPILE_OPTIONS -Wno-pedantic)
    target_compile_options(NtGui PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
    target_compile_definitions(NtGui PRIVATE NT_HAVE_ZEPHYR_DISPLAY)
    nt_zephyr_embed_fonts(NtGui)
endif()
add_library(Nt::Gui ALIAS NtGui)
add_library(Qt6::Gui ALIAS NtGui)
target_include_directories(NtGui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtGui>
        $<INSTALL_INTERFACE:include/nt6/QtGui>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui/rhi
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtGui PUBLIC NtCore)
if(NOT WIN32 AND NOT NT_WASM AND NOT NT_MACOS AND NOT NT_ZEPHYR)
    # The XDG desktop portal, and the AT-SPI2 bridge of accessibility, which are reached over D-Bus.
    target_sources(NtGui PRIVATE src/gui/qdesktopportal.cpp src/gui/qaccessiblebridge_atspi.cpp)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_ATSPI)
    target_link_libraries(NtGui PRIVATE NtDBus)
endif()
# As Qt does, so that <QtTest> brings in the GUI test functions for a target that links Nt GUI.
target_compile_definitions(NtGui PUBLIC QT_GUI_LIB)
if(NT_HAVE_VULKAN AND NOT NT_ANDROID)
    # Programs include <vulkan/vulkan.h> through the Nt headers; the library itself is loaded at run time. On Android
    # the headers are in the sysroot of the NDK, which must not be added as an include directory.
    target_include_directories(NtGui SYSTEM PUBLIC ${NT_VULKAN_INCLUDE_DIR})
endif()

# Text is rasterized with FreeType and the fonts are found with fontconfig. Without them the
# library still builds, but fonts have fixed metrics and draw nothing.
option(NT_USE_FREETYPE "Build text support of Nt GUI with FreeType and fontconfig" ON)
set(NT_HAVE_FREETYPE OFF)
if(NT_USE_FREETYPE AND NT_WASM)
    # The web has no font files: FreeType is the port of Emscripten, and the fonts of third_party/noto-sans are
    # embedded into each program, at /fonts in its file system.
    target_compile_options(NtGui PRIVATE "SHELL:-s USE_FREETYPE=1")
    target_link_options(NtGui INTERFACE "SHELL:-s USE_FREETYPE=1")
    foreach(_nt_font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSansMono-Regular.ttf)
        target_link_options(NtGui INTERFACE
            "SHELL:--embed-file ${CMAKE_CURRENT_SOURCE_DIR}/third_party/noto-sans/${_nt_font}@/fonts/${_nt_font}")
    endforeach()
    set(NT_HAVE_FREETYPE ON)
    set(NT_FT_WASM ON)
elseif(NT_USE_FREETYPE AND (NT_ANDROID OR WIN32 OR NT_MACOS OR NT_ZEPHYR))
    # Windows has no FreeType or fontconfig of its own either; the fonts are the files in its font folders. Neither has
    # macOS, where a FreeType built here also keeps app bundles free of libraries from Homebrew.
    # Android has no FreeType for NDK code, and no fontconfig: FreeType is built from source, and the fonts are the
    # files in /system/fonts. NT_FREETYPE_SOURCE_DIR names a checkout or an unpacked release; without it the
    # release is downloaded.
    set(NT_FREETYPE_SOURCE_DIR "" CACHE PATH
        "FreeType source to build for Android, macOS and Windows; downloaded when empty")
    if(NT_MACOS)
        # A zlib that FreeType finds on its own could be Homebrew's; FreeType's own copy reads compressed fonts.
        set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
    endif()
    include(FetchContent)
    set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    if(NT_FREETYPE_SOURCE_DIR)
        FetchContent_Declare(nt_freetype SOURCE_DIR "${NT_FREETYPE_SOURCE_DIR}")
    else()
        # The second address, FreeType's own mirror on SourceForge, is tried only when savannah fails; the hash
        # pins the same file from either.
        FetchContent_Declare(nt_freetype
            URL https://download.savannah.gnu.org/releases/freetype/freetype-2.13.3.tar.xz
                https://downloads.sourceforge.net/project/freetype/freetype2/2.13.3/freetype-2.13.3.tar.xz
            URL_HASH SHA256=0550350666d427c74daeb85d5ac7bb353acba5f76956395995311a9c6f063289)
    endif()
    if(NT_ZEPHYR)
        # Zephyr reads fonts from memory only (see nt_zephyr_embed_fonts), so zlib is not needed.
        set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
    endif()
    FetchContent_MakeAvailable(nt_freetype)
    if(NT_ZEPHYR)
        # The C library and the compiler flags of the board come with zephyr_interface.
        target_link_libraries(freetype PRIVATE zephyr_interface)
    else()
        set_target_properties(freetype PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif()
    set(NT_HAVE_FREETYPE ON)
    set(NT_FT_ANDROID ON)
elseif(NT_USE_FREETYPE AND NOT CMAKE_CROSSCOMPILING)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(NT_FT QUIET freetype2 fontconfig)
    endif()
    if(NT_FT_FOUND)
        set(NT_HAVE_FREETYPE ON)
    else()
        message(WARNING "FreeType and fontconfig were not found: building Nt GUI without text rendering")
    endif()
endif()
if(NT_HAVE_FREETYPE)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_FREETYPE)
    if(NT_FT_ANDROID)
        target_link_libraries(NtGui PRIVATE freetype)
    elseif(NT_FT_WASM)
        # The flags above bring the port in.
    else()
        target_include_directories(NtGui SYSTEM PRIVATE ${NT_FT_INCLUDE_DIRS})
        target_link_directories(NtGui PRIVATE ${NT_FT_LIBRARY_DIRS})
        target_link_libraries(NtGui PRIVATE ${NT_FT_LIBRARIES})
    endif()
endif()

# Complex scripts (Arabic, the Indic scripts, Thai and others) are shaped with HarfBuzz where it is found next to
# FreeType. Without it, text is still put in bidirectional order and Arabic takes its presentation forms, but marks
# are not placed and Indic conjuncts are not formed.
option(NT_USE_HARFBUZZ "Shape complex scripts in Nt GUI with HarfBuzz" ON)
set(NT_HAVE_HARFBUZZ OFF)
if(NT_USE_HARFBUZZ AND NT_FT_FOUND)
    pkg_check_modules(NT_HB QUIET harfbuzz)
    if(NT_HB_FOUND)
        set(NT_HAVE_HARFBUZZ ON)
        target_compile_definitions(NtGui PRIVATE NT_HAVE_HARFBUZZ)
        target_include_directories(NtGui SYSTEM PRIVATE ${NT_HB_INCLUDE_DIRS})
        target_link_directories(NtGui PRIVATE ${NT_HB_LIBRARY_DIRS})
        target_link_libraries(NtGui PRIVATE ${NT_HB_LIBRARIES})
    else()
        message(STATUS "HarfBuzz was not found: complex scripts are drawn without shaping")
    endif()
endif()

# JPEG files are read and written with libjpeg. PNG and BMP need nothing but zlib, which is optional too.
option(NT_USE_JPEG "Read and write JPEG images in Nt GUI with libjpeg" ON)
option(NT_JPEG_STATIC "Link libjpeg.a into Nt GUI's programs instead of libjpeg.so" OFF)
set(NT_HAVE_JPEG OFF)
if(NT_USE_JPEG AND NOT CMAKE_CROSSCOMPILING)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(NT_JPEG QUIET libjpeg)
    endif()
    if(NT_JPEG_FOUND)
        set(NT_HAVE_JPEG ON)
    else()
        message(WARNING "libjpeg was not found: building Nt GUI without JPEG images")
    endif()
endif()
if(WIN32 AND NT_USE_JPEG AND NOT NT_HAVE_JPEG)
    # Windows has no libjpeg, but it has the Windows Imaging Component, which reads and writes JPEG.
    target_sources(NtGui PRIVATE src/gui/qimagejpeg_wic.cpp)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_WIC_JPEG)
    target_link_libraries(NtGui PRIVATE windowscodecs ole32 oleaut32 uuid)
endif()
if(NT_HAVE_JPEG)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_JPEG)
    target_include_directories(NtGui SYSTEM PRIVATE ${NT_JPEG_INCLUDE_DIRS})
    if(NT_MACOS) # as for libzstd: the full path of Homebrew's library
        target_link_libraries(NtGui PRIVATE ${NT_JPEG_LINK_LIBRARIES})
    elseif(NT_JPEG_STATIC)
        # The archive, by its full path: programs then need no libjpeg.so, whose name differs between
        # distributions (libjpeg.so.8 on Debian, Ubuntu and Arch, libjpeg.so.62 on Fedora and RHEL).
        find_library(NT_JPEG_STATIC_LIBRARY NAMES libjpeg.a HINTS ${NT_JPEG_LIBRARY_DIRS})
        if(NOT NT_JPEG_STATIC_LIBRARY)
            message(FATAL_ERROR "NT_JPEG_STATIC is on, but there is no libjpeg.a (install the libjpeg development package)")
        endif()
        target_link_libraries(NtGui PRIVATE ${NT_JPEG_STATIC_LIBRARY})
    else()
        target_link_directories(NtGui PRIVATE ${NT_JPEG_LIBRARY_DIRS})
        target_link_libraries(NtGui PRIVATE ${NT_JPEG_LIBRARIES})
    endif()
endif()
if(NT_HAVE_ZLIB)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_ZLIB)
    target_link_libraries(NtGui PRIVATE ${_nt_zlib})
endif()

# WebP images are read and written with libwebp, loaded when first needed (dlopen), so programs do not link it: only
# its headers are needed to build.
option(NT_USE_WEBP "Read and write WebP images in Nt GUI with the system's libwebp, loaded at run time" ON)
set(NT_HAVE_WEBP OFF)
if(NT_USE_WEBP AND NOT WIN32 AND NOT NT_ANDROID AND NOT NT_WASM AND NOT NT_ZEPHYR)
    find_path(NT_WEBP_INCLUDE_DIR NAMES webp/decode.h webp/demux.h webp/encode.h)
    if(NT_WEBP_INCLUDE_DIR AND EXISTS "${NT_WEBP_INCLUDE_DIR}/webp/demux.h")
        set(NT_HAVE_WEBP ON)
        target_compile_definitions(NtGui PRIVATE NT_HAVE_WEBP)
        target_include_directories(NtGui SYSTEM PRIVATE ${NT_WEBP_INCLUDE_DIR})
        target_link_libraries(NtGui PRIVATE ${CMAKE_DL_LIBS})
    else()
        message(STATUS "The libwebp headers were not found: building Nt GUI without WebP images")
    endif()
endif()

# The ssd1322 platform shows the windows on an SSD1322 OLED panel over SPI, through Nt GPIO. It
# needs no library of its own, only the SPI and GPIO devices of Linux at run time.
option(NT_USE_SSD1322 "Build the ssd1322 platform of Nt GUI (an SPI OLED panel)" ON)
set(NT_HAVE_SSD1322 OFF)
if(NT_USE_SSD1322 AND TARGET NtGpio AND NOT NT_ANDROID AND NOT NT_WASM AND NOT NT_ZEPHYR)
    set(NT_HAVE_SSD1322 ON)
    target_sources(NtGui PRIVATE src/gui/platforms/ssd1322/qssd1322integration.cpp)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_SSD1322)
    target_link_libraries(NtGui PRIVATE NtGpio)
endif()

# The platforms that own a whole screen without a window system, as on embedded Linux: linuxfb draws into the
# framebuffer device (or a DRM/KMS display), eglfs shows OpenGL and the windows on a DRM/KMS display. Both read the
# keyboards, mice and touch screens of evdev. They use the kernel's own interfaces and need no library to build;
# eglfs loads libgbm and libEGL at run time for OpenGL.
option(NT_USE_LINUXFB "Build the linuxfb platform of Nt GUI (the Linux framebuffer)" ON)
option(NT_USE_EGLFS "Build the eglfs platform of Nt GUI (OpenGL on a DRM/KMS display)" ON)
set(NT_HAVE_LINUXFB OFF)
set(NT_HAVE_EGLFS OFF)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT NT_ANDROID AND NOT NT_WASM)
    if(NT_USE_LINUXFB)
        set(NT_HAVE_LINUXFB ON)
    endif()
    if(NT_USE_EGLFS)
        set(NT_HAVE_EGLFS ON)
    endif()
endif()
if(NT_HAVE_LINUXFB OR NT_HAVE_EGLFS)
    target_sources(NtGui PRIVATE
        src/gui/platforms/evdev/qevdevinput.cpp
        src/gui/platforms/fb/qfbintegration.cpp
        src/gui/platforms/fb/qfbtty.cpp
        src/gui/platforms/kms/qkmsdevice.cpp)
endif()
if(NT_HAVE_LINUXFB)
    target_sources(NtGui PRIVATE src/gui/platforms/linuxfb/qlinuxfbintegration.cpp)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_LINUXFB)
endif()
if(NT_HAVE_EGLFS)
    target_sources(NtGui PRIVATE src/gui/platforms/eglfs/qeglfsintegration.cpp)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_EGLFS)
endif()

# The wayland platform is a client of a Wayland compositor. It speaks the protocol itself and draws in shared memory,
# so it needs neither libwayland nor xkbcommon to build or to run.
option(NT_USE_WAYLAND_CLIENT "Build the wayland platform of Nt GUI (a Wayland client)" ON)
set(NT_HAVE_WAYLAND_CLIENT OFF)
if(NT_USE_WAYLAND_CLIENT AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT NT_ANDROID AND NOT NT_WASM)
    set(NT_HAVE_WAYLAND_CLIENT ON)
    target_sources(NtGui PRIVATE
        src/gui/platforms/wayland/qwaylandclientintegration.cpp
        src/gui/platforms/wayland/qwaylandclientwire.cpp)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_WAYLAND_CLIENT)
endif()
# The Linux key codes and the US layout, which evdev and Wayland keys share.
if(NT_HAVE_LINUXFB OR NT_HAVE_EGLFS OR NT_HAVE_WAYLAND_CLIENT)
    target_sources(NtGui PRIVATE src/gui/platforms/evdev/qevdevkeymap.cpp)
endif()

# The xcb platform talks to an X server (or XWayland); it is built when XCB is found.
option(NT_USE_XCB "Build the xcb platform of Nt GUI" ON)
set(NT_HAVE_XCB OFF)
if(NT_USE_XCB AND NOT CMAKE_CROSSCOMPILING AND NOT NT_MACOS)
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(NT_XCB QUIET xcb)
    endif()
    if(NT_XCB_FOUND)
        set(NT_HAVE_XCB ON)
    else()
        message(WARNING "XCB was not found: building Nt GUI without the xcb platform")
    endif()
endif()
if(NT_HAVE_XCB)
    target_sources(NtGui PRIVATE
        src/gui/platforms/xcb/qxcbclipboard.cpp
        src/gui/platforms/xcb/qxcbconnection.cpp
        src/gui/platforms/xcb/qxcbintegration.cpp
        src/gui/platforms/xcb/qxcbwindow.cpp)
    target_compile_definitions(NtGui PRIVATE NT_HAVE_XCB)
    target_include_directories(NtGui SYSTEM PRIVATE ${NT_XCB_INCLUDE_DIRS})
    target_link_directories(NtGui PRIVATE ${NT_XCB_LIBRARY_DIRS})
    target_link_libraries(NtGui PRIVATE ${NT_XCB_LIBRARIES})
    # MIT-SHM: the X server copies a window's pixels out of shared memory instead of receiving them through the
    # socket. Optional; without xcb-shm the xcb platform sends them with PutImage.
    pkg_check_modules(NT_XCB_SHM QUIET xcb-shm)
    if(NT_XCB_SHM_FOUND)
        target_compile_definitions(NtGui PRIVATE NT_HAVE_XCB_SHM)
        target_include_directories(NtGui SYSTEM PRIVATE ${NT_XCB_SHM_INCLUDE_DIRS})
        target_link_directories(NtGui PRIVATE ${NT_XCB_SHM_LIBRARY_DIRS})
        target_link_libraries(NtGui PRIVATE ${NT_XCB_SHM_LIBRARIES})
    endif()
endif()
nt_set_compile_options(NtGui)

endif() # NOT NT_ZEPHYR OR CONFIG_NT_GUI

if(NOT NT_ZEPHYR OR CONFIG_NT_WIDGETS)

add_library(NtWidgets
    src/widgets/qaccessiblewidget.cpp
    src/widgets/qaccessiblewidgets.cpp
    src/widgets/qabstractbutton.cpp
    src/widgets/qabstractitemdelegate.cpp
    src/widgets/qabstractitemview.cpp
    src/widgets/qabstractscrollarea.cpp
    src/widgets/qabstractslider.cpp
    src/widgets/qabstractspinbox.cpp
    src/widgets/qapplication.cpp
    src/widgets/qboxlayout.cpp
    src/widgets/qcalendarwidget.cpp
    src/widgets/qbuttongroup.cpp
    src/widgets/qcheckbox.cpp
    src/widgets/qcolordialog.cpp
    src/widgets/qcommandlinkbutton.cpp
    src/widgets/qcommonstyle.cpp
    src/widgets/qcompleter.cpp
    src/widgets/qdatawidgetmapper.cpp
    src/widgets/qdatetimeedit.cpp
    src/widgets/qcombobox.cpp
    src/widgets/qdial.cpp
    src/widgets/qdialog.cpp
    src/widgets/qdialogbuttonbox.cpp
    src/widgets/qdockwidget.cpp
    src/widgets/qerrormessage.cpp
    src/widgets/qfiledialog.cpp
    src/widgets/qfocusframe.cpp
    src/widgets/qfontdialog.cpp
    src/widgets/qfontcombobox.cpp
    src/widgets/qformlayout.cpp
    src/widgets/qframe.cpp
    src/widgets/qfusionstyle.cpp
    src/widgets/qmaterialcolor.cpp
    src/widgets/qmaterialstyle.cpp
    src/widgets/qfluentstyle.cpp
    src/widgets/qglassstyle.cpp
    src/widgets/qglasstheme.cpp
    src/widgets/qfluenttheme.cpp
    src/widgets/qntadwaitastyle.cpp
    src/widgets/qntadwaitatheme.cpp
    src/widgets/qgraphicsitem.cpp
    src/widgets/qgraphicsitems.cpp
    src/widgets/qgraphicsscene.cpp
    src/widgets/qgraphicsanchorlayout.cpp
    src/widgets/qgesture.cpp
    src/widgets/qgraphicseffect.cpp
    src/widgets/qgraphicsproxywidget.cpp
    src/widgets/qgraphicswidget.cpp
    src/widgets/qgraphicsitemanimation.cpp
    src/widgets/qdrawutil.cpp
    src/widgets/qcolumnview.cpp
    src/widgets/qitemeditorfactory.cpp
    src/widgets/qwhatsthis.cpp
    src/widgets/qgraphicsgridlayout.cpp
    src/widgets/qgraphicstransform.cpp
    src/widgets/qfileiconprovider.cpp
    src/widgets/qfilesystemmodel.cpp
    src/widgets/qgraphicssceneevent.cpp
    src/widgets/qgraphicsview.cpp
    src/widgets/qgridlayout.cpp
    src/widgets/qgroupbox.cpp
    src/widgets/qheaderview.cpp
    src/widgets/qinputdialog.cpp
    src/widgets/qitemdelegate.cpp
    src/widgets/qkeysequenceedit.cpp
    src/widgets/qlabel.cpp
    src/widgets/qlayout.cpp
    src/widgets/qlayoutitem.cpp
    src/widgets/qlcdnumber.cpp
    src/widgets/qlineedit.cpp
    src/widgets/qlistview.cpp
    src/widgets/qlistwidget.cpp
    src/widgets/qmainwindow.cpp
    src/widgets/qmdiarea.cpp
    src/widgets/qmdisubwindow.cpp
    src/widgets/qmenu.cpp
    src/widgets/qmenubar.cpp
    src/widgets/qmessagebox.cpp
    src/widgets/qprogressbar.cpp
    src/widgets/qprogressdialog.cpp
    src/widgets/qplaintextedit.cpp
    src/widgets/qproxystyle.cpp
    src/widgets/qplaintextdocumentlayout.cpp
    src/widgets/qpushbutton.cpp
    src/widgets/qradiobutton.cpp
    src/widgets/qrubberband.cpp
    src/widgets/qscrollarea.cpp
    src/widgets/qscrollbar.cpp
    src/widgets/qscroller.cpp
    src/widgets/qsizepolicy.cpp
    src/widgets/qsplashscreen.cpp
    src/widgets/qsizegrip.cpp
    src/widgets/qslider.cpp
    src/widgets/qspinbox.cpp
    src/widgets/qsplitter.cpp
    src/widgets/qstackedlayout.cpp
    src/widgets/qstackedwidget.cpp
    src/widgets/qstatusbar.cpp
    src/widgets/qstyle.cpp
    src/widgets/qstylesheet.cpp
    src/widgets/qstyleditemdelegate.cpp
    src/widgets/qcolormap.cpp
    src/widgets/qstylefactory.cpp
    src/widgets/qstyleplugin.cpp
    src/widgets/qstyleoption.cpp
    src/widgets/qstylepainter.cpp
    src/widgets/qtabbar.cpp
    src/widgets/qtableview.cpp
    src/widgets/qtablewidget.cpp
    src/widgets/qtextedit.cpp
    src/widgets/qtextbrowser.cpp
    src/widgets/qtoolbar.cpp
    src/widgets/qtoolbox.cpp
    src/widgets/qtoolbutton.cpp
    src/widgets/qtabwidget.cpp
    src/widgets/qtooltip.cpp
    src/widgets/qtreeview.cpp
    src/widgets/qtreewidget.cpp
    src/widgets/qundoview.cpp
    src/widgets/qwidget.cpp
    src/widgets/qwidgetaction.cpp
    src/widgets/qwidgetextras.cpp
    src/widgets/qwidgetwindow.cpp
    src/widgets/qwindowcontainer.cpp
    src/widgets/qwizard.cpp
)
add_library(Nt::Widgets ALIAS NtWidgets)
add_library(Qt6::Widgets ALIAS NtWidgets)
target_include_directories(NtWidgets
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtWidgets>
        $<INSTALL_INTERFACE:include/nt6/QtWidgets>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/widgets
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtWidgets PUBLIC NtGui)
if(WIN32)
    target_sources(NtWidgets PRIVATE src/windows/qsystemtrayicon_windows.cpp)
    # Shell_NotifyIcon() and the hidden window of the tray icon.
    target_link_libraries(NtWidgets PRIVATE user32 gdi32 shell32)
elseif(NT_MACOS)
    target_sources(NtWidgets PRIVATE src/macos/qsystemtrayicon_macos.cpp)
elseif(NT_ZEPHYR)
    target_sources(NtWidgets PRIVATE src/zephyr/qsystemtrayicon_zephyr.cpp)
    target_compile_options(NtWidgets PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
else()
    target_sources(NtWidgets PRIVATE src/widgets/qsystemtrayicon.cpp)
    target_link_libraries(NtWidgets PRIVATE NtDBus)
endif()
target_compile_definitions(NtWidgets PUBLIC QT_WIDGETS_LIB)
nt_set_compile_options(NtWidgets)

endif() # NOT NT_ZEPHYR OR CONFIG_NT_WIDGETS

# Nt Virtual Keyboard: Qt Virtual Keyboard's C++ classes and an on-screen keyboard, with input methods for Korean and
# the keys of Arabic, Hebrew, Greek and Russian, for touch screens on embedded Linux and on Zephyr. QT_IM_MODULE=
# qtvirtualkeyboard picks it; linking it is enough. See doc/virtualkeyboard.h.
if(NOT NT_ZEPHYR OR CONFIG_NT_VIRTUALKEYBOARD)
add_library(NtVirtualKeyboard
    src/virtualkeyboard/qvirtualkeyboardabstractinputmethod.cpp
    src/virtualkeyboard/qvirtualkeyboardinputcontext.cpp
    src/virtualkeyboard/qvirtualkeyboardinputengine.cpp
    src/virtualkeyboard/qvirtualkeyboardinputmethods.cpp
    src/virtualkeyboard/qvirtualkeyboardlayouts.cpp
    src/virtualkeyboard/qvirtualkeyboardpanel.cpp
    src/virtualkeyboard/qvirtualkeyboardplatforminputcontext.cpp
    src/virtualkeyboard/qvirtualkeyboardselectionlistmodel.cpp
)
add_library(Nt::VirtualKeyboard ALIAS NtVirtualKeyboard)
add_library(Qt6::VirtualKeyboard ALIAS NtVirtualKeyboard)
target_include_directories(NtVirtualKeyboard
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtVirtualKeyboard>
        $<INSTALL_INTERFACE:include/nt6/QtVirtualKeyboard>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/virtualkeyboard
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
)
target_link_libraries(NtVirtualKeyboard PUBLIC NtGui)
if(NT_ZEPHYR)
    target_compile_options(NtVirtualKeyboard PRIVATE ${NT_ZEPHYR_PRIVATE_OPTIONS})
endif()
target_compile_definitions(NtVirtualKeyboard PUBLIC QT_VIRTUALKEYBOARD_LIB)
# The input method registers itself from a file that nothing else refers to: keep it in a static link.
if(NOT BUILD_SHARED_LIBS)
    if(MSVC)
        target_link_options(NtVirtualKeyboard INTERFACE "LINKER:/INCLUDE:nt_virtualkeyboard_register")
    elseif(APPLE)
        target_link_options(NtVirtualKeyboard INTERFACE "LINKER:-u,_nt_virtualkeyboard_register")
    else()
        target_link_options(NtVirtualKeyboard INTERFACE "LINKER:--undefined=nt_virtualkeyboard_register")
    endif()
endif()
nt_set_compile_options(NtVirtualKeyboard)
endif() # NOT NT_ZEPHYR OR CONFIG_NT_VIRTUALKEYBOARD

if(NOT NT_ZEPHYR)

# Nt Installer GUI: the wizard of an installer and of its maintenance tool, on Nt Installer and Nt Widgets.
if(TARGET NtInstaller AND TARGET NtWidgets)
add_library(NtInstallerGui
    src/installergui/packagemanagergui.cpp)
add_library(Nt::InstallerGui ALIAS NtInstallerGui)
target_include_directories(NtInstallerGui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtInstallerGui>
        $<INSTALL_INTERFACE:include/nt6/QtInstallerGui>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/installer
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtInstallerGui PUBLIC NtInstaller NtWidgets)
nt_set_compile_options(NtInstallerGui)
endif()

add_library(NtSvg
    src/svg/qsvgdocument.cpp
    src/svg/qsvggenerator.cpp
    src/svg/qsvgiconrenderer.cpp
    src/svg/qsvgrenderer.cpp
    src/svg/qsvgxml.cpp
)
add_library(Nt::Svg ALIAS NtSvg)
add_library(Qt6::Svg ALIAS NtSvg)
target_include_directories(NtSvg
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtSvg>
        $<INSTALL_INTERFACE:include/nt6/QtSvg>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/svg
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui/rhi
)
target_link_libraries(NtSvg PUBLIC NtGui)
nt_set_compile_options(NtSvg)
# QIcon draws SVG files through Nt SVG: keep the file that installs the renderer in a static link, where nothing
# else refers to it.
if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
    target_link_options(NtSvg INTERFACE "LINKER:--undefined=nt_svg_icon_renderer")
endif()

add_library(NtSvgWidgets
    src/svgwidgets/qgraphicssvgitem.cpp
    src/svgwidgets/qsvgwidget.cpp
)
add_library(Nt::SvgWidgets ALIAS NtSvgWidgets)
add_library(Qt6::SvgWidgets ALIAS NtSvgWidgets)
target_include_directories(NtSvgWidgets
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtSvgWidgets>
        $<INSTALL_INTERFACE:include/nt6/QtSvgWidgets>
)
target_link_libraries(NtSvgWidgets PUBLIC NtSvg NtWidgets)
nt_set_compile_options(NtSvgWidgets)

# Nt PDF: reads PDF documents and renders their pages with the rasterizer of Nt GUI, through its private headers.
# Embedded fonts are read with FreeType, like the fonts of Nt GUI, and Flate streams with zlib.
add_library(NtPdf
    src/pdf/qpdfbookmarkmodel.cpp
    src/pdf/qpdfdocument.cpp
    src/pdf/qpdfencodings.cpp
    src/pdf/qpdffilters.cpp
    src/pdf/qpdffont.cpp
    src/pdf/qpdflink.cpp
    src/pdf/qpdflinkmodel.cpp
    src/pdf/qpdfobject.cpp
    src/pdf/qpdfpagenavigator.cpp
    src/pdf/qpdfpagerenderer.cpp
    src/pdf/qpdfrender.cpp
    src/pdf/qpdfsearchmodel.cpp
)
add_library(Nt::Pdf ALIAS NtPdf)
add_library(Qt6::Pdf ALIAS NtPdf)
target_include_directories(NtPdf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtPdf>
        $<INSTALL_INTERFACE:include/nt6/QtPdf>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/pdf
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
)
target_link_libraries(NtPdf PUBLIC NtGui)
nt_link_compression(NtPdf)
if(NT_HAVE_FREETYPE)
    target_compile_definitions(NtPdf PRIVATE NT_HAVE_FREETYPE)
    if(NT_FT_ANDROID)
        target_link_libraries(NtPdf PRIVATE freetype)
    else()
        target_include_directories(NtPdf SYSTEM PRIVATE ${NT_FT_INCLUDE_DIRS})
        target_link_directories(NtPdf PRIVATE ${NT_FT_LIBRARY_DIRS})
        target_link_libraries(NtPdf PRIVATE ${NT_FT_LIBRARIES})
    endif()
endif()
nt_set_compile_options(NtPdf)

add_library(NtPdfWidgets
    src/pdfwidgets/qpdfpageselector.cpp
    src/pdfwidgets/qpdfview.cpp
)
add_library(Nt::PdfWidgets ALIAS NtPdfWidgets)
add_library(Qt6::PdfWidgets ALIAS NtPdfWidgets)
target_include_directories(NtPdfWidgets
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtPdfWidgets>
        $<INSTALL_INTERFACE:include/nt6/QtPdfWidgets>
)
target_link_libraries(NtPdfWidgets PUBLIC NtPdf NtWidgets)
nt_set_compile_options(NtPdfWidgets)

# The .ui tree, read by Nt UI Tools and by ntuic.
set(NT_UI_DOM_SOURCES src/uitools/ui_dom.cpp)

# Nt UI Tools: QUiLoader builds the widgets of a Qt Widgets Designer form (.ui) while the program runs.
add_library(NtUiTools
    src/uitools/quiloader.cpp
    ${NT_UI_DOM_SOURCES}
    src/uitools/uibuilder.cpp
    src/uitools/uiplugins.cpp
)
add_library(Nt::UiTools ALIAS NtUiTools)
add_library(Qt6::UiTools ALIAS NtUiTools)
target_include_directories(NtUiTools
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtUiTools>
        $<INSTALL_INTERFACE:include/nt6/QtUiTools>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtUiPlugin>
        $<INSTALL_INTERFACE:include/nt6/QtUiPlugin>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/uitools
)
target_link_libraries(NtUiTools PUBLIC NtWidgets)
nt_set_compile_options(NtUiTools)

# Qt6::UiPlugin: the interfaces of custom widget plugins of Designer (QtUiPlugin), for a plugin project to link with.
add_library(NtUiPlugin INTERFACE)
add_library(Nt::UiPlugin ALIAS NtUiPlugin)
add_library(Qt6::UiPlugin ALIAS NtUiPlugin)
target_include_directories(NtUiPlugin
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtUiPlugin>
        $<INSTALL_INTERFACE:include/nt6/QtUiPlugin>
)
target_link_libraries(NtUiPlugin INTERFACE NtWidgets)

# Nt Designer: the form editor of Qt Widgets Designer, as a library (the form window, the property sheet, the widget box,
# the object inspector and the property editor) and the program ntdesigner around it.
add_library(NtDesigner
    src/designer/qdesignerformwindowinterface.cpp
    src/designer/formwindow.cpp
    src/designer/formlayout.cpp
    src/designer/formedit.cpp
    src/designer/propertysheet.cpp
    src/designer/widgetbox.cpp
    src/designer/objectinspector.cpp
    src/designer/propertyeditor.cpp
    src/designer/signalsloteditor.cpp
    src/designer/actioneditor.cpp
    src/designer/pluginmanager.cpp
    src/designer/qdesignerformeditorinterface.cpp
    src/designer/qrcfile.cpp
    src/designer/resourcebrowser.cpp
)
add_library(Nt::Designer ALIAS NtDesigner)
add_library(Qt6::Designer ALIAS NtDesigner)
target_include_directories(NtDesigner
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtDesigner>
        $<INSTALL_INTERFACE:include/nt6/QtDesigner>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/designer
        ${CMAKE_CURRENT_SOURCE_DIR}/src/uitools
)
target_link_libraries(NtDesigner PUBLIC NtWidgets NtUiTools NtIcons PRIVATE NtSvg)
nt_set_compile_options(NtDesigner)

# The Nt logo (assets/nt-logo.svg) compiled into a desktop tool at :/nt/logo/nt-logo.svg, for its about box, and the
# tool's window icon (tools/common/ntapplogo.h): its own icon from assets/tool-icons/<icon>.svg when ICON names one,
# drawn like the logo, or else the logo.
function(nt_add_tool_logo target)
    cmake_parse_arguments(_nt_logo "" "ICON" "" ${ARGN})
    nt_add_resources(${target} ntapplogo_${target} PREFIX /nt/logo
        BASE ${CMAKE_CURRENT_SOURCE_DIR}/assets FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/nt-logo.svg)
    if(_nt_logo_ICON)
        nt_add_resources(${target} ntappicon_${target} PREFIX /nt/logo
            BASE ${CMAKE_CURRENT_SOURCE_DIR}/assets/tool-icons
            FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/tool-icons/${_nt_logo_ICON}.svg)
        target_compile_definitions(${target} PRIVATE NT_APP_ICON=":/nt/logo/${_nt_logo_ICON}.svg")
    endif()
endfunction()

# ntdesigner: the form editor, a main window of form windows around NtDesigner. Its window is tested too.
set(NT_DESIGNER_APP_SOURCES tools/ntdesigner/mainwindow.cpp tools/ntdesigner/templates.cpp
    tools/ntdesigner/ntwidgets.cpp)
add_executable(ntdesigner
    tools/ntdesigner/main.cpp
    ${NT_DESIGNER_APP_SOURCES}
)
target_include_directories(ntdesigner PRIVATE src/designer src/uitools tools/ntdesigner tools/common)
target_compile_definitions(ntdesigner PRIVATE NT_VERSION_STRING="${NT_VERSION}")
target_link_libraries(ntdesigner PRIVATE NtDesigner NtSvg)
nt_set_compile_options(ntdesigner)

# Nt Print Support: QPrinter paints PDF with the engine of QPdfWriter, through the private headers of Nt GUI, and
# hands it to CUPS through its command line tools on Unix. Other platforms have no printers yet.
if(NOT NT_ANDROID)
add_library(NtPrintSupport
    src/printsupport/qabstractprintdialog.cpp
    src/printsupport/qpagesetupdialog.cpp
    src/printsupport/qprintbackend.cpp
    src/printsupport/qprintdialog.cpp
    src/printsupport/qprinter.cpp
    src/printsupport/qprinterinfo.cpp
    src/printsupport/qprintpreviewdialog.cpp
    src/printsupport/qprintpreviewwidget.cpp
)
if(UNIX AND NOT APPLE AND NOT NT_WASM)
    target_sources(NtPrintSupport PRIVATE src/printsupport/qprintbackend_cups.cpp)
else()
    target_sources(NtPrintSupport PRIVATE src/printsupport/qprintbackend_none.cpp)
endif()
add_library(Nt::PrintSupport ALIAS NtPrintSupport)
add_library(Qt6::PrintSupport ALIAS NtPrintSupport)
target_include_directories(NtPrintSupport
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtPrintSupport>
        $<INSTALL_INTERFACE:include/nt6/QtPrintSupport>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/printsupport
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
)
target_link_libraries(NtPrintSupport PUBLIC NtWidgets)
target_compile_definitions(NtPrintSupport PUBLIC QT_PRINTSUPPORT_LIB)
nt_set_compile_options(NtPrintSupport)
endif() # NOT NT_ANDROID

# Nt Charts draws its shapes with the rasterizer of Nt GUI, through its private header.
add_library(NtCharts
    src/charts/qabstractaxis.cpp
    src/charts/qabstractbarseries.cpp
    src/charts/qabstractseries.cpp
    src/charts/qareaseries.cpp
    src/charts/qbarcategoryaxis.cpp
    src/charts/qbarset.cpp
    src/charts/qchart.cpp
    src/charts/qchartengine.cpp
    src/charts/qchartview.cpp
    src/charts/qdatetimeaxis.cpp
    src/charts/qlegend.cpp
    src/charts/qpieseries.cpp
    src/charts/qvalueaxis.cpp
    src/charts/qxyseries.cpp
)
add_library(Nt::Charts ALIAS NtCharts)
add_library(Qt6::Charts ALIAS NtCharts)
target_include_directories(NtCharts
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtCharts>
        $<INSTALL_INTERFACE:include/nt6/QtCharts>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/charts
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui/rhi
)
target_link_libraries(NtCharts PUBLIC NtWidgets)
nt_set_compile_options(NtCharts)

# Nt OpenGL: QOpenGLWindow, QOpenGLPaintDevice and its paint engine, framebuffer objects, buffers and vertex arrays. The engine flattens and
# strokes paths with the rasterizer of Nt GUI, through its private headers. OpenGL itself is loaded at run time.
add_library(NtOpenGL
    src/opengl/qopenglbuffer.cpp
    src/opengl/qopenglframebufferobject.cpp
    src/opengl/qopenglhelpers.cpp
    src/opengl/qopenglpaintdevice.cpp
    src/opengl/qopenglpaintengine.cpp
    src/opengl/qopenglshaderprogram.cpp
    src/opengl/qopenglvertexarrayobject.cpp
    src/opengl/qopenglwindow.cpp
)
add_library(Nt::OpenGL ALIAS NtOpenGL)
add_library(Qt6::OpenGL ALIAS NtOpenGL)
target_include_directories(NtOpenGL
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtOpenGL>
        $<INSTALL_INTERFACE:include/nt6/QtOpenGL>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/opengl
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui/rhi
)
target_link_libraries(NtOpenGL PUBLIC NtGui)
nt_set_compile_options(NtOpenGL)

# Nt OpenGL Widgets: QOpenGLWidget, which renders into a framebuffer object and puts each frame on the widget.
add_library(NtOpenGLWidgets
    src/openglwidgets/qopenglwidget.cpp
)
add_library(Nt::OpenGLWidgets ALIAS NtOpenGLWidgets)
add_library(Qt6::OpenGLWidgets ALIAS NtOpenGLWidgets)
target_include_directories(NtOpenGLWidgets
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtOpenGLWidgets>
        $<INSTALL_INTERFACE:include/nt6/QtOpenGLWidgets>
)
target_link_libraries(NtOpenGLWidgets PUBLIC NtOpenGL NtWidgets)
nt_set_compile_options(NtOpenGLWidgets)

# Nt Wayland Compositor: a Wayland display server with the API of Qt Wayland Compositor. It speaks the protocol
# itself over Unix sockets, so it needs no libwayland; xkbcommon, when found, builds the keymaps that clients get.
option(NT_USE_WAYLAND "Build Nt Wayland Compositor (Linux)" ON)
set(NT_HAVE_WAYLAND OFF)
if(NT_USE_WAYLAND AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(NT_HAVE_WAYLAND ON)
endif()
if(NT_HAVE_WAYLAND)
    add_library(NtWaylandCompositor
        src/waylandcompositor/qwaylandclient.cpp
        src/waylandcompositor/qwaylandcompositor.cpp
        src/waylandcompositor/qwaylandcompositorextension.cpp
        src/waylandcompositor/qwaylandoutput.cpp
        src/waylandcompositor/qwaylandprotocol.cpp
        src/waylandcompositor/qwaylandseat.cpp
        src/waylandcompositor/qwaylandsurface.cpp
        src/waylandcompositor/qwaylandwire.cpp
        src/waylandcompositor/qwaylandxdgshell.cpp
    )
    add_library(Nt::WaylandCompositor ALIAS NtWaylandCompositor)
    add_library(Qt6::WaylandCompositor ALIAS NtWaylandCompositor)
    target_include_directories(NtWaylandCompositor
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtWaylandCompositor>
            $<INSTALL_INTERFACE:include/nt6/QtWaylandCompositor>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/waylandcompositor
    )
    target_link_libraries(NtWaylandCompositor PUBLIC NtGui)
    option(NT_USE_XKBCOMMON "Build the keymaps of Nt Wayland Compositor with xkbcommon" ON)
    set(NT_HAVE_XKBCOMMON OFF)
    if(NT_USE_XKBCOMMON)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(NT_XKB QUIET xkbcommon)
        endif()
        if(NT_XKB_FOUND)
            set(NT_HAVE_XKBCOMMON ON)
        else()
            message(STATUS "xkbcommon was not found: Nt Wayland Compositor sends clients no keymap")
        endif()
    endif()
    if(NT_HAVE_XKBCOMMON)
        target_compile_definitions(NtWaylandCompositor PRIVATE NT_HAVE_XKBCOMMON)
        target_include_directories(NtWaylandCompositor PRIVATE ${NT_XKB_INCLUDE_DIRS})
        target_link_libraries(NtWaylandCompositor PRIVATE ${NT_XKB_LIBRARIES})
    endif()
    nt_set_compile_options(NtWaylandCompositor)
endif()

# Nt Qml: the JavaScript engine and, later, the QML engine. The interpreter reports script errors as C++
# exceptions internally, which never leave the library.
add_library(NtQml
    src/qml/qjsbuiltins.cpp
    src/qml/qjsdate.cpp
    src/qml/qjsengine.cpp
    src/qml/qjsinterp.cpp
    src/qml/qjsparser.cpp
    src/qml/qjsprimitivevalue.cpp
    src/qml/qjsqobject.cpp
    src/qml/qjsruntime.cpp
    src/qml/qjsstring.cpp
    src/qml/qjsvalue.cpp
    src/qml/qqmlcomponent.cpp
    src/qml/qqmlcoretypes.cpp
    src/qml/qqmlcreator.cpp
    src/qml/qqmlengine.cpp
    src/qml/qqmlexpression.cpp
    src/qml/qqmlimageproviderbase.cpp
    src/qml/qqmllist.cpp
    src/qml/qqmlnetwork.cpp
    src/qml/qqmlproperty.cpp
    src/qml/qqmlpropertymap.cpp
    src/qml/qqmlscriptstring.cpp
    src/qml/qqmltypes.cpp
    src/qml/qqmlworkerscript.cpp
    src/qml/qqmlxmllistmodel.cpp
)
add_library(Nt::Qml ALIAS NtQml)
add_library(Qt6::Qml ALIAS NtQml)
add_library(Qt6::QmlCore ALIAS NtQml)
add_library(Qt6::QmlWorkerScript ALIAS NtQml)
add_library(Qt6::QmlXmlListModel ALIAS NtQml)
add_library(Qt6::QmlNetwork ALIAS NtQml)
target_include_directories(NtQml
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtQml>
        $<INSTALL_INTERFACE:include/nt6/QtQml>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
)
target_link_libraries(NtQml PUBLIC NtCore NtNetwork)
nt_set_compile_options(NtQml)

# Nt WebChannel Quick: the QtWebChannel QML module.
if(TARGET NtWebChannel)
    add_library(NtWebChannelQuick src/webchannelquick/qqmlwebchannel.cpp)
    add_library(Nt::WebChannelQuick ALIAS NtWebChannelQuick)
    add_library(Qt6::WebChannelQuick ALIAS NtWebChannelQuick)
    target_include_directories(NtWebChannelQuick
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtWebChannelQuick>
            $<INSTALL_INTERFACE:include/nt6/QtWebChannelQuick>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/webchannelquick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
    )
    target_link_libraries(NtWebChannelQuick PUBLIC NtWebChannel NtQml)
    nt_set_compile_options(NtWebChannelQuick)
    # The module registers itself with every QML engine: keep the file that does it in a static link.
    if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
        target_link_options(NtWebChannelQuick INTERFACE "LINKER:--undefined=nt_webchannel_qml_types")
    endif()
endif()

# Nt Quick: QQuickItem, QQuickWindow and QQuickView, a scene graph drawn with OpenGL or in software, and the
# QtQuick QML module (Item, Rectangle, Text, Image, MouseArea, positioners, states and animations).
add_library(NtQuick
    src/quick/qqmldelegatechooser.cpp
    src/quick/qqmlmodels.cpp
    src/quick/qquickaccessible.cpp
    src/quick/qquickanchors.cpp
    src/quick/qquickanimatedimage.cpp
    src/quick/qquickanimation.cpp
    src/quick/qquickborderimage.cpp
    src/quick/qquickbuttons.cpp
    src/quick/qquickcalendar.cpp
    src/quick/qquickcanvas.cpp
    src/quick/qquickcontainer.cpp
    src/quick/qquickcontrol.cpp
    src/quick/qquickcontrolsmodule.cpp
    src/quick/qquickdialogs.cpp
    src/quick/qquickdialogsmodule.cpp
    src/quick/qquickdelegates.cpp
    src/quick/qquickflickable.cpp
    src/quick/qquickflipable.cpp
    src/quick/qquickheaderview.cpp
    src/quick/qquickgraphs.cpp
    src/quick/qquickgraphsview.cpp
    src/quick/qquickimage.cpp
    src/quick/qquickimageprovider.cpp
    src/quick/qquickitem.cpp
    src/quick/qquickitemgrabresult.cpp
    src/quick/qquickitemview.cpp
    src/quick/qquickkeys.cpp
    src/quick/qquicklayouts.cpp
    src/quick/qquicklayoutsmodule.cpp
    src/quick/qquicklistmodel.cpp
    src/quick/qquickmenu.cpp
    src/quick/qquickmetrics.cpp
    src/quick/qquickmousearea.cpp
    src/quick/qquickpainteditem.cpp
    src/quick/qquickpath.cpp
    src/quick/qquickpathview.cpp
    src/quick/qquickpointerhandler.cpp
    src/quick/qquickpointerhandlers.cpp
    src/quick/qquickpopup.cpp
    src/quick/qquickpositioners.cpp
    src/quick/qquickrangecontrols.cpp
    src/quick/qquickrectangle.cpp
    src/quick/qquickrepeater.cpp
    src/quick/qquickscrollbar.cpp
    src/quick/qquickshapes.cpp
    src/quick/qquickshapesmodule.cpp
    src/quick/qquickshortcut.cpp
    src/quick/qquickstate.cpp
    src/quick/qquickstyle.cpp
    src/quick/qquickswipedelegate.cpp
    src/quick/qquicktableview.cpp
    src/quick/qquicktableviewdelegate.cpp
    src/quick/qquicktext.cpp
    src/quick/qquicktextedit.cpp
    src/quick/qquicktextarea.cpp
    src/quick/qquicktimeline.cpp
    src/quick/qquicktransform.cpp
    src/quick/qquicktreeview.cpp
    src/quick/qquickeffects.cpp
    src/quick/qquickitemlayer.cpp
    src/quick/qquickparticlepainters.cpp
    src/quick/qquickparticles.cpp
    src/quick/qquicksprite.cpp
    src/quick/qquicktypes.cpp
    src/quick/qquickvaluetypes.cpp
    src/quick/qquickview.cpp
    src/quick/qquickwindow.cpp
    src/quick/qquickwindowmodule.cpp
    src/quick/qsgnode.cpp
    src/quick/qsgrenderer.cpp
    src/quick/qsgrhirenderer.cpp
)
add_library(Nt::Quick ALIAS NtQuick)
add_library(Qt6::Quick ALIAS NtQuick)
add_library(Qt6::QuickLayouts ALIAS NtQuick)
add_library(Qt6::QuickShapes ALIAS NtQuick)
add_library(Qt6::QuickControls2 ALIAS NtQuick)
add_library(Qt6::QmlModels ALIAS NtQuick)
add_library(Qt6::QuickDialogs2 ALIAS NtQuick)
add_library(Qt6::QuickTimeline ALIAS NtQuick)
add_library(Qt6::QuickEffects ALIAS NtQuick)
add_library(Qt6::QuickParticles ALIAS NtQuick)
# Qt Graphs, its 2D part; Nt Charts, whose class names Qt Graphs shares, stays a library of its own.
add_library(Qt6::Graphs ALIAS NtQuick)
target_include_directories(NtQuick
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtQuick>
        $<INSTALL_INTERFACE:include/nt6/QtQuick>
        # QQuickStyle, of the Qt Quick Controls 2 module, whose types are part of Nt Quick.
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtQuickControls2>
        $<INSTALL_INTERFACE:include/nt6/QtQuickControls2>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/quick
        ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gui
        ${CMAKE_CURRENT_SOURCE_DIR}/src/opengl
)
target_link_libraries(NtQuick PUBLIC NtGui NtQml PRIVATE NtOpenGL)
nt_set_compile_options(NtQuick)
# The QtQuick module registers itself with every QML engine: keep the file that does it in a static link, where
# nothing else refers to it.
if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
    target_link_options(NtQuick INTERFACE "LINKER:--undefined=nt_quick_qml_types"
                                          "LINKER:--undefined=nt_quick_layouts_qml_types"
                                          "LINKER:--undefined=nt_quick_controls_qml_types"
                                          "LINKER:--undefined=nt_quick_dialogs_qml_types"
                                          "LINKER:--undefined=nt_quick_timeline_qml_types"
                                          "LINKER:--undefined=nt_quick_effects_qml_types"
                                          "LINKER:--undefined=nt_quick_particles_qml_types"
                                          "LINKER:--undefined=nt_quick_graphs_qml_types"
                                          "LINKER:--undefined=nt_quick_shapes_qml_types")
endif()

# The QML compiler of Nt Quick Ultralite. It reads QML with the parser of Nt Qml, and bakes fonts and images with Nt GUI.
# A cross build, such as one for Zephyr, runs the one of a native build (NT_QMLTOCPP, see cmake/NtQul.cmake).
if(NOT CMAKE_CROSSCOMPILING AND TARGET NtGui AND NT_BUILD_QUICKULTRALITE)
    add_executable(ntqmltocpp tools/ntqmltocpp/main.cpp)
    target_include_directories(ntqmltocpp PRIVATE src/qml src/gui)
    target_link_libraries(ntqmltocpp PRIVATE NtQml NtGui NtQuickUltralite)
    nt_set_compile_options(ntqmltocpp)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # GCC 15 under the sanitizers reports -Wmaybe-uninitialized inside libstdc++'s <regex> (std::function in
        # _NFA::_M_insert_repeat), a false positive in the standard library that -Werror would turn into an error.
        target_compile_options(ntqmltocpp PRIVATE -Wno-maybe-uninitialized)
    endif()
    add_executable(Nt::qmltocpp ALIAS ntqmltocpp)
endif()

# Nt FM: an FM synthesiser for game sound effects. The default sound output on Linux loads ALSA at run time,
# so the module needs no audio headers to build.
add_library(NtFM ${NT_FM_SOURCES})
add_library(Nt::FM ALIAS NtFM)
target_include_directories(NtFM
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtFM>
        $<INSTALL_INTERFACE:include/nt6/QtFM>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/fm
)
target_link_libraries(NtFM PUBLIC NtCore)
# VGZ music is gzipped VGM.
if(NT_HAVE_ZLIB)
    target_compile_definitions(NtFM PRIVATE NT_HAVE_ZLIB)
    target_link_libraries(NtFM PRIVATE ${_nt_zlib})
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(NtFM PRIVATE src/fm/qfmoutput_alsa.cpp)
else()
    target_sources(NtFM PRIVATE ${NT_FM_NULL_OUTPUT})
endif()
nt_set_compile_options(NtFM)

# Nt FM QML types: FmSound, FmMusic and the rest, through Nt Qml.
add_library(NtFMQml src/fmqml/qfmqml.cpp)
add_library(Nt::FMQml ALIAS NtFMQml)
target_include_directories(NtFMQml
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtFMQml>
        $<INSTALL_INTERFACE:include/nt6/QtFMQml>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/fm
)
target_link_libraries(NtFMQml PUBLIC NtFM NtQml)
nt_set_compile_options(NtFMQml)

if(NOT NT_ANDROID)
# Nt Gamepad: the API of Qt Gamepad from Qt 5, on evdev. Key navigation sends key events through Nt GUI.
add_library(NtGamepad
    src/gamepad/qgamepad.cpp
    src/gamepad/qgamepadkeynavigation.cpp
    src/gamepad/qgamepadmanager.cpp
    src/gamepad/qgamepadmapping.cpp
    src/gamepad/qgamepadbackend_linux.cpp
)
add_library(Nt::Gamepad ALIAS NtGamepad)
target_include_directories(NtGamepad
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtGamepad>
        $<INSTALL_INTERFACE:include/nt6/QtGamepad>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gamepad
)
target_link_libraries(NtGamepad PUBLIC NtCore PRIVATE NtGui)
nt_set_compile_options(NtGamepad)

# Nt glTF: loads glTF 2.0 scenes (.gltf and .glb) into decoded meshes, materials, cameras and lights.
add_library(NtGltf src/gltf/qgltfdocument.cpp)
add_library(Nt::Gltf ALIAS NtGltf)
target_include_directories(NtGltf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtGltf>
        $<INSTALL_INTERFACE:include/nt6/QtGltf>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/gltf
)
target_link_libraries(NtGltf PUBLIC NtCore NtGui)
nt_set_compile_options(NtGltf)

# Nt Quick 3D: the QtQuick3D QML module (View3D, Node, Model, cameras, lights, materials and textures) and
# QtQuick3D.AssetUtils (RuntimeLoader, which shows glTF files through Nt glTF), drawn by a software renderer of its own
# (src/quick3d/qquick3drenderer_p.h).
add_library(NtQuick3D
    src/quick3d/qquick3dgeometry.cpp
    src/quick3d/qquick3dmaterial.cpp
    src/quick3d/qquick3dmeshes.cpp
    src/quick3d/qquick3dmodule.cpp
    src/quick3d/qquick3dnode.cpp
    src/quick3d/qquick3dobject.cpp
    src/quick3d/qquick3drenderer.cpp
    src/quick3d/qquick3dviewport.cpp)
add_library(Nt::Quick3D ALIAS NtQuick3D)
add_library(Qt6::Quick3D ALIAS NtQuick3D)
add_library(Qt6::Quick3DAssetUtils ALIAS NtQuick3D)
target_include_directories(NtQuick3D
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtQuick3D>
        $<INSTALL_INTERFACE:include/nt6/QtQuick3D>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/quick3d
        ${CMAKE_CURRENT_SOURCE_DIR}/src/quick
        ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
)
target_link_libraries(NtQuick3D PUBLIC NtQuick PRIVATE NtGltf)
nt_set_compile_options(NtQuick3D)
# The QtQuick3D module registers itself with every QML engine: keep the file that does it in a static link.
if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
    target_link_options(NtQuick3D INTERFACE "LINKER:--undefined=nt_quick3d_qml_types")
endif()

# Nt Barcode: encodes QR Code, Data Matrix, Aztec and linear barcodes as images, SVG or painter output.
add_library(NtBarcode
    src/barcode/qbarcode.cpp
    src/barcode/qbarcode_aztec.cpp
    src/barcode/qbarcode_datamatrix.cpp
    src/barcode/qbarcode_linear.cpp
    src/barcode/qbarcode_qr.cpp
)
add_library(Nt::Barcode ALIAS NtBarcode)
target_include_directories(NtBarcode
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtBarcode>
        $<INSTALL_INTERFACE:include/nt6/QtBarcode>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/barcode
)
target_link_libraries(NtBarcode PUBLIC NtCore NtGui)
nt_set_compile_options(NtBarcode)

endif() # NOT NT_ANDROID

# Nt Positioning: the core of Qt Positioning (coordinates, shapes, position sources, NMEA 0183). It depends only on
# Nt Core.
add_library(NtPositioning
    src/positioning/qgeoaddress.cpp
    src/positioning/qgeocircle.cpp
    src/positioning/qgeocoordinate.cpp
    src/positioning/qgeopath.cpp
    src/positioning/qgeopositioninfo.cpp
    src/positioning/qgeopositioninfosource.cpp
    src/positioning/qgeorectangle.cpp
    src/positioning/qgeosatelliteinfosource.cpp
    src/positioning/qgeoshape.cpp
    src/positioning/qnmeapositioninfosource.cpp
    src/positioning/qnmeasatelliteinfosource.cpp
)
add_library(Nt::Positioning ALIAS NtPositioning)
target_include_directories(NtPositioning
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtPositioning>
        $<INSTALL_INTERFACE:include/nt6/QtPositioning>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/positioning
)
target_link_libraries(NtPositioning PUBLIC NtCore)
if(NT_ANDROID)
    target_sources(NtPositioning PRIVATE src/positioning/qgeopositioninfosource_android.cpp)
endif()
nt_set_compile_options(NtPositioning)

# Nt Location: geocoding and routing with the API of Qt Location, and the built-in "osm" provider (Nominatim and
# OSRM) over Nt Network. Nt Location Widgets adds QGeoMapWidget, which draws tiled maps in Widgets applications.
if(TARGET NtPositioning AND TARGET NtNetwork)
    add_library(NtLocation
        src/location/qgeomanagers.cpp
        src/location/qgeoosm.cpp
        src/location/qgeoreply.cpp
        src/location/qgeoroute.cpp
        src/location/qgeoserviceprovider.cpp
        src/location/qgeotilefetcher.cpp
    )
    add_library(Nt::Location ALIAS NtLocation)
    add_library(Qt6::Location ALIAS NtLocation)
    target_include_directories(NtLocation
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtLocation>
            $<INSTALL_INTERFACE:include/nt6/QtLocation>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/location
    )
    target_link_libraries(NtLocation PUBLIC NtPositioning NtNetwork)
    nt_set_compile_options(NtLocation)

    if(TARGET NtWidgets)
        add_library(NtLocationWidgets
            src/locationwidgets/qgeomapwidget.cpp
        )
        add_library(Nt::LocationWidgets ALIAS NtLocationWidgets)
        target_include_directories(NtLocationWidgets
            PUBLIC
                $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtLocationWidgets>
                $<INSTALL_INTERFACE:include/nt6/QtLocationWidgets>
            PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}/src/location
        )
        target_link_libraries(NtLocationWidgets PUBLIC NtLocation NtWidgets)
        nt_set_compile_options(NtLocationWidgets)
    endif()
endif()

# Nt Positioning Quick, Nt Location Quick and Nt Sensors Quick: the QtPositioning, QtLocation and QtSensors QML
# modules, which register themselves with every QML engine. A target that links Nt Positioning, Nt Location or Nt
# Sensors and Nt Qml or Nt Quick gets them (see the end of this file), as an application written for Qt does.
if(TARGET NtPositioning AND TARGET NtQml)
    add_library(NtPositioningQuick
        src/positioningquick/qdeclarativepositioning.cpp
        src/positioningquick/qgeovaluetypes.cpp
        src/positioningquick/qpositioningquickmodule.cpp
    )
    add_library(Nt::PositioningQuick ALIAS NtPositioningQuick)
    add_library(Qt6::PositioningQuick ALIAS NtPositioningQuick)
    target_include_directories(NtPositioningQuick
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/positioningquick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
    )
    target_link_libraries(NtPositioningQuick PUBLIC NtPositioning NtQml)
    # The NMEA sources of PositionSource and SatelliteSource read from sockets and serial ports too.
    if(TARGET NtNetwork)
        target_link_libraries(NtPositioningQuick PRIVATE NtNetwork)
        target_compile_definitions(NtPositioningQuick PRIVATE NT_POSITIONINGQUICK_HAVE_NETWORK)
    endif()
    if(TARGET NtSerialPort)
        target_link_libraries(NtPositioningQuick PRIVATE NtSerialPort)
        target_compile_definitions(NtPositioningQuick PRIVATE NT_POSITIONINGQUICK_HAVE_SERIALPORT)
    endif()
    nt_set_compile_options(NtPositioningQuick)
    if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
        target_link_options(NtPositioningQuick INTERFACE "LINKER:--undefined=nt_positioning_qml_types")
    endif()
endif()
if(TARGET NtLocation AND TARGET NtPositioningQuick AND TARGET NtQuick)
    add_library(NtLocationQuick
        src/locationquick/qdeclarativelocation.cpp
        src/locationquick/qlocationquickmodule.cpp
    )
    add_library(Nt::LocationQuick ALIAS NtLocationQuick)
    target_include_directories(NtLocationQuick
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/locationquick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/location
            ${CMAKE_CURRENT_SOURCE_DIR}/src/positioningquick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
    )
    target_link_libraries(NtLocationQuick PUBLIC NtLocation NtPositioningQuick NtQuick)
    nt_set_compile_options(NtLocationQuick)
    if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
        target_link_options(NtLocationQuick INTERFACE "LINKER:--undefined=nt_location_qml_types")
    endif()
endif()
if(TARGET NtSensors AND TARGET NtQml)
    add_library(NtSensorsQuick
        src/sensorsquick/qsensorsquickmodule.cpp
    )
    add_library(Nt::SensorsQuick ALIAS NtSensorsQuick)
    add_library(Qt6::SensorsQuick ALIAS NtSensorsQuick)
    target_include_directories(NtSensorsQuick
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/sensorsquick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
    )
    target_link_libraries(NtSensorsQuick PUBLIC NtSensors NtQml)
    nt_set_compile_options(NtSensorsQuick)
    if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
        target_link_options(NtSensorsQuick INTERFACE "LINKER:--undefined=nt_sensors_qml_types")
    endif()
endif()

# Nt TextToSpeech: Qt TextToSpeech, with the engine of Android (android.speech.tts), and on Linux speech-dispatcher
# (spoken to over its socket, no libspeechd) and Piper (run as a process). QSpeechToText (Nt's own) hears speech
# with Android's recognizer, and on Linux with whisper.cpp when whisper.h is found (NT_STT_WHISPER).
add_library(NtTextToSpeech
    src/texttospeech/qtexttospeech.cpp
    src/texttospeech/qvoice.cpp
    src/texttospeech/qspeechtotext.cpp
)
add_library(Nt::TextToSpeech ALIAS NtTextToSpeech)
target_include_directories(NtTextToSpeech
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtTextToSpeech>
        $<INSTALL_INTERFACE:include/nt6/QtTextToSpeech>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/texttospeech
)
target_link_libraries(NtTextToSpeech PUBLIC NtCore)
if(NT_ANDROID)
    target_sources(NtTextToSpeech PRIVATE src/texttospeech/qtexttospeech_android.cpp
        src/texttospeech/qspeechtotext_android.cpp)
elseif(UNIX AND NOT APPLE)
    target_sources(NtTextToSpeech PRIVATE src/texttospeech/qtexttospeech_speechd.cpp
        src/texttospeech/qtexttospeech_piper.cpp src/texttospeech/qtexttospeech_flite.cpp
        src/texttospeech/qtexttospeechsentences.cpp)
    # Flite is loaded with dlopen when the engine is made; nothing of it is needed to build.
    target_compile_definitions(NtTextToSpeech PRIVATE NT_TTS_SPEECHD NT_TTS_PIPER NT_TTS_FLITE)
    target_link_libraries(NtTextToSpeech PRIVATE NtNetwork ${CMAKE_DL_LIBS})
    # whisper.cpp is loaded with dlopen too; only its header (MIT, from the system) is needed, for the types.
    option(NT_STT_WHISPER "Build the whisper engine of QSpeechToText when whisper.h is found" ON)
    if(NT_STT_WHISPER)
        find_path(NT_WHISPER_INCLUDE_DIR whisper.h)
        if(NT_WHISPER_INCLUDE_DIR)
            set(_nt_whisper_source src/texttospeech/qspeechtotext_whisper.cpp)
            target_sources(NtTextToSpeech PRIVATE ${_nt_whisper_source})
            # A system include for this file only: the rest of the library never sees that folder.
            set_property(SOURCE ${_nt_whisper_source} APPEND PROPERTY COMPILE_OPTIONS
                "-isystem" "${NT_WHISPER_INCLUDE_DIR}")
            target_compile_definitions(NtTextToSpeech PRIVATE NT_STT_WHISPER)
            message(STATUS "Nt TextToSpeech: the whisper engine of QSpeechToText, with ${NT_WHISPER_INCLUDE_DIR}/whisper.h")
        endif()
    endif()
endif()
nt_set_compile_options(NtTextToSpeech)

# Nt Protobuf: a subset of Qt Protobuf. The message classes are generated from .proto files by ntprotobufgen (with
# qt_add_protobuf()); the library has the base class of the messages and the binary and JSON serializers.
add_library(NtProtobuf
    src/protobuf/qprotobufjsonserializer.cpp
    src/protobuf/qprotobufmessage.cpp
    src/protobuf/qprotobufrepeatediterator.cpp
    src/protobuf/qprotobufserializer.cpp)
add_library(Nt::Protobuf ALIAS NtProtobuf)
add_library(Qt6::Protobuf ALIAS NtProtobuf)
target_include_directories(NtProtobuf
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtProtobuf>
        $<INSTALL_INTERFACE:include/nt6/QtProtobuf>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtProtobuf PUBLIC NtCore)
nt_set_compile_options(NtProtobuf)

# Nt GRPC: the client of Qt GRPC, over the HTTP/2 connection of Nt Network (src/network/qhttp2connection_p.h).
# The client classes are generated from the services of .proto files by ntgrpcgen (with qt_add_grpc()).
if(NOT NT_ZEPHYR)
add_library(NtGrpc
    src/grpc/qabstractgrpcchannel.cpp
    src/grpc/qgrpcclientbase.cpp
    src/grpc/qgrpchttp2channel.cpp
    src/grpc/qgrpcoperation.cpp
    src/grpc/qgrpcoperationcontext.cpp
    src/grpc/qgrpcoptions.cpp
    src/grpc/qgrpcstatus.cpp)
add_library(Nt::Grpc ALIAS NtGrpc)
add_library(Qt6::Grpc ALIAS NtGrpc)
target_include_directories(NtGrpc
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtGrpc>
        $<INSTALL_INTERFACE:include/nt6/QtGrpc>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/network
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtGrpc PUBLIC NtNetwork NtProtobuf)
nt_set_compile_options(NtGrpc)
endif()

# Nt Remote Objects: QRemoteObjectNode, QRemoteObjectHost and the replicas of Qt Remote Objects, over TCP, local
# sockets or any QIODevice, with a protocol of Nt's own (src/remoteobjects/qremoteobjectnode_p.h). Replica and source
# classes are generated from .rep files by ntrepc (with qt_add_repc_replicas() and friends). Not on Zephyr.
if(NOT NT_ZEPHYR)
add_library(NtRemoteObjects
    src/remoteobjects/qremoteobjectnode.cpp
    src/remoteobjects/qremoteobjectprotocol.cpp
    src/remoteobjects/qremoteobjectreplica.cpp)
add_library(Nt::RemoteObjects ALIAS NtRemoteObjects)
add_library(Qt6::RemoteObjects ALIAS NtRemoteObjects)
target_include_directories(NtRemoteObjects
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtRemoteObjects>
        $<INSTALL_INTERFACE:include/nt6/QtRemoteObjects>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/remoteobjects
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtRemoteObjects PUBLIC NtNetwork)
nt_set_compile_options(NtRemoteObjects)
endif()

# Nt Twin: the world model of a digital twin (geodetic positions, local frames, map projections). It
# depends only on Nt Core and Nt Positioning, so it runs headless.
add_library(NtTwin
    src/twin/qtwinatmosphere.cpp
    src/twin/qtwinclock.cpp
    src/twin/qtwindeadreckoning.cpp
    src/twin/qtwindis.cpp
    src/twin/qtwinentity.cpp
    src/twin/qtwingeodesy.cpp
    src/twin/qtwingnss.cpp
    src/twin/qtwinkinetic.cpp
    src/twin/qtwinphysics.cpp
)
add_library(Nt::Twin ALIAS NtTwin)
target_include_directories(NtTwin
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtTwin>
        $<INSTALL_INTERFACE:include/nt6/QtTwin>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/twin
)
target_link_libraries(NtTwin PUBLIC NtCore NtPositioning)
nt_set_compile_options(NtTwin)

# Nt Comms: multiplayer sessions on the local network (multicast discovery, a reliable channel over UDP,
# heartbeats, host migration) and text chat in Cursor on Target GeoChat form. It depends only on Nt Core and
# Nt Network and knows nothing about twins.
add_library(NtComms
    src/comms/qcommschat.cpp
    src/comms/qcommsprotocol.cpp
    src/comms/qcommsreliable.cpp
    src/comms/qcommssession.cpp
    src/comms/qcommssessionbrowser.cpp
)
add_library(Nt::Comms ALIAS NtComms)
target_include_directories(NtComms
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtComms>
        $<INSTALL_INTERFACE:include/nt6/QtComms>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/comms
)
target_link_libraries(NtComms PUBLIC NtCore NtNetwork)
nt_set_compile_options(NtComms)


# Nt Twin Network: shares Nt Twin entities between the peers of an Nt Comms session as DIS 7 Entity State PDUs,
# with the host's model admission checks. It joins the two so that Nt Twin itself needs no network.
add_library(NtTwinNetwork src/twinnetwork/qtwinreplicator.cpp)
add_library(Nt::TwinNetwork ALIAS NtTwinNetwork)
target_include_directories(NtTwinNetwork
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtTwinNetwork>
        $<INSTALL_INTERFACE:include/nt6/QtTwinNetwork>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/twinnetwork
)
target_link_libraries(NtTwinNetwork PUBLIC NtTwin NtComms)
nt_set_compile_options(NtTwinNetwork)

# Nt Multimedia: the audio and camera parts of Qt Multimedia. Linux uses ALSA, loaded at run time, so the
# library builds without its headers, and Video4Linux2 for cameras; Android has cameras through the NDK's Camera2
# API and no audio devices yet; other platforms have no devices yet.
add_library(NtMultimedia
    ${NT_MULTIMEDIA_AUDIO_SOURCES}
    src/multimedia/qcamera.cpp
    src/multimedia/qcameradevice.cpp
    src/multimedia/qimagecapture.cpp
    src/multimedia/qmediacapturesession.cpp
    src/multimedia/qmediametadata.cpp
    src/multimedia/qmediaplayer.cpp
    src/multimedia/qmediarecorder.cpp
    src/multimedia/qvideoframe.cpp
    src/multimedia/qvideoframeformat.cpp
    src/multimedia/qvideosink.cpp
)
add_library(Nt::Multimedia ALIAS NtMultimedia)
add_library(Qt6::Multimedia ALIAS NtMultimedia)
target_include_directories(NtMultimedia
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtMultimedia>
        $<INSTALL_INTERFACE:include/nt6/QtMultimedia>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/multimedia
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(NtMultimedia PUBLIC NtCore NtGui)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT NT_ANDROID)
    target_sources(NtMultimedia PRIVATE src/multimedia/qaudiobackend_alsa.cpp src/multimedia/qvideobackend_v4l2.cpp)
else()
    target_sources(NtMultimedia PRIVATE src/multimedia/qaudiobackend_null.cpp)
    if(NT_ANDROID)
        target_sources(NtMultimedia PRIVATE src/multimedia/qvideobackend_android.cpp)
        target_link_libraries(NtMultimedia PRIVATE camera2ndk mediandk android)
    else()
        target_sources(NtMultimedia PRIVATE src/multimedia/qvideobackend_null.cpp)
    endif()
endif()
# QMediaPlayer plays video and compressed audio through FFmpeg when it is there (AUTO), linked dynamically so the
# LGPL libraries stay apart from Nt. Without it QMediaPlayer plays WAV files only. A cross build and Android do not
# pick up the build machine's FFmpeg unless asked with ON.
set(NT_MULTIMEDIA_FFMPEG AUTO CACHE STRING "Play video and compressed audio in QMediaPlayer with the system FFmpeg (AUTO, ON or OFF)")
set_property(CACHE NT_MULTIMEDIA_FFMPEG PROPERTY STRINGS AUTO ON OFF)
set(NT_HAVE_FFMPEG OFF)
if(NT_MULTIMEDIA_FFMPEG STREQUAL "ON" OR (NT_MULTIMEDIA_FFMPEG STREQUAL "AUTO" AND NOT NT_ANDROID AND NOT CMAKE_CROSSCOMPILING))
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(NT_FFMPEG QUIET libavformat libavcodec libavutil libswscale libswresample)
    endif()
    if(NT_FFMPEG_FOUND)
        set(NT_HAVE_FFMPEG ON)
    elseif(NT_MULTIMEDIA_FFMPEG STREQUAL "ON")
        message(FATAL_ERROR "NT_MULTIMEDIA_FFMPEG is ON but libavformat, libavcodec, libavutil, libswscale and libswresample were not found")
    else()
        message(STATUS "FFmpeg was not found: QMediaPlayer plays WAV files only")
    endif()
endif()
if(NT_HAVE_FFMPEG)
    target_sources(NtMultimedia PRIVATE src/multimedia/qmediaplayer_ffmpeg.cpp)
    target_compile_definitions(NtMultimedia PRIVATE NT_HAVE_FFMPEG)
    target_include_directories(NtMultimedia SYSTEM PRIVATE ${NT_FFMPEG_INCLUDE_DIRS})
    target_link_directories(NtMultimedia PRIVATE ${NT_FFMPEG_LIBRARY_DIRS})
    # Plain library names, as for libzstd and libjpeg: they reach an application linking the static Nt Multimedia
    # through the exported link interface.
    target_link_libraries(NtMultimedia PRIVATE ${NT_FFMPEG_LIBRARIES})
endif()
nt_set_compile_options(NtMultimedia)

# Nt Multimedia Widgets: QVideoWidget, which draws video frames with QPainter.
add_library(NtMultimediaWidgets
    src/multimediawidgets/qgraphicsvideoitem.cpp
    src/multimediawidgets/qvideowidget.cpp
)
add_library(Nt::MultimediaWidgets ALIAS NtMultimediaWidgets)
add_library(Qt6::MultimediaWidgets ALIAS NtMultimediaWidgets)
target_include_directories(NtMultimediaWidgets
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtMultimediaWidgets>
        $<INSTALL_INTERFACE:include/nt6/QtMultimediaWidgets>
)
target_link_libraries(NtMultimediaWidgets PUBLIC NtMultimedia NtWidgets)
nt_set_compile_options(NtMultimediaWidgets)

# Nt Multimedia Quick: the QtMultimedia QML module (MediaPlayer, VideoOutput, CaptureSession, Camera and the rest),
# which registers itself with every QML engine. A target that links Nt Multimedia and Nt Quick gets it (see the end
# of this file), as an application written for Qt does when it links Qt6::Multimedia and Qt6::Quick.
if(TARGET NtQuick AND TARGET NtMultimedia)
    add_library(NtMultimediaQuick
        src/multimediaquick/qmultimediaquickmodule.cpp
        src/multimediaquick/qquickmultimedia.cpp
        src/multimediaquick/qquickvideooutput.cpp
    )
    add_library(Nt::MultimediaQuick ALIAS NtMultimediaQuick)
    add_library(Qt6::MultimediaQuick ALIAS NtMultimediaQuick)
    target_include_directories(NtMultimediaQuick
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/multimediaquick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/quick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
    )
    target_link_libraries(NtMultimediaQuick PUBLIC NtMultimedia NtQuick)
    nt_set_compile_options(NtMultimediaQuick)
    if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
        target_link_options(NtMultimediaQuick INTERFACE "LINKER:--undefined=nt_multimedia_qml_types")
    endif()
endif()

add_library(NtConcurrent
    src/concurrent/qtconcurrentthreadengine.cpp
)
add_library(Nt::Concurrent ALIAS NtConcurrent)
add_library(Qt6::Concurrent ALIAS NtConcurrent)
target_include_directories(NtConcurrent
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtConcurrent>
        $<INSTALL_INTERFACE:include/nt6/QtConcurrent>
)
target_link_libraries(NtConcurrent PUBLIC NtCore)
nt_set_compile_options(NtConcurrent)

# Nt TaskTree: recipes of asynchronous tasks (processes, requests, thread functions, timeouts) and the trees that run
# them.
if(TARGET NtNetwork AND NOT NT_ZEPHYR)
    add_library(NtTaskTree
        src/tasktree/qbarriertask.cpp
        src/tasktree/qconditional.cpp
        src/tasktree/qnetworkwrappertask.cpp
        src/tasktree/qprocesstask.cpp
        src/tasktree/qtasktree.cpp
        src/tasktree/qtasktreerunner.cpp
        src/tasktree/qtcpsocketwrappertask.cpp
        src/tasktree/qthreadfunctiontask.cpp
    )
    add_library(Nt::TaskTree ALIAS NtTaskTree)
    add_library(Qt6::TaskTree ALIAS NtTaskTree)
    target_include_directories(NtTaskTree
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtTaskTree>
            $<INSTALL_INTERFACE:include/nt6/QtTaskTree>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/tasktree
    )
    target_link_libraries(NtTaskTree PUBLIC NtNetwork NtConcurrent)
    nt_set_compile_options(NtTaskTree)
endif()

add_library(NtXml
    src/xml/qdom.cpp
    src/xml/qdom_p.cpp
    src/xml/qdomparser.cpp
)
add_library(Nt::Xml ALIAS NtXml)
add_library(Qt6::Xml ALIAS NtXml)
target_include_directories(NtXml
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtXml>
        $<INSTALL_INTERFACE:include/nt6/QtXml>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/xml
)
target_link_libraries(NtXml PUBLIC NtCore)
nt_set_compile_options(NtXml)

# Nt State Machine: QStateMachine and its states and transitions, run with the algorithm of the W3C SCXML
# recommendation (src/statemachine/qstatemachine_p.h). It depends only on Nt Core.
add_library(NtStateMachine
    src/statemachine/qabstractstate.cpp
    src/statemachine/qabstracttransition.cpp
    src/statemachine/qeventtransition.cpp
    src/statemachine/qfinalstate.cpp
    src/statemachine/qhistorystate.cpp
    src/statemachine/qsignaltransition.cpp
    src/statemachine/qstate.cpp
    src/statemachine/qstatemachine.cpp
)
add_library(Nt::StateMachine ALIAS NtStateMachine)
add_library(Qt6::StateMachine ALIAS NtStateMachine)
target_include_directories(NtStateMachine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtStateMachine>
        $<INSTALL_INTERFACE:include/nt6/QtStateMachine>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/statemachine
)
target_link_libraries(NtStateMachine PUBLIC NtCore)
nt_set_compile_options(NtStateMachine)

# Nt SCXML: QScxmlStateMachine, which reads W3C SCXML documents at run time into a tree of Nt State Machine states
# and runs it with QStateMachine (src/scxml/qscxmlstatemachine_p.h). The ECMAScript data model uses the JavaScript
# engine of Nt Qml.
add_library(NtScxml
    src/scxml/qscxmldatamodel.cpp
    src/scxml/qscxmlecmascriptdatamodel.cpp
    src/scxml/qscxmlerror.cpp
    src/scxml/qscxmlevent.cpp
    src/scxml/qscxmlstatemachine.cpp
)
add_library(Nt::Scxml ALIAS NtScxml)
add_library(Qt6::Scxml ALIAS NtScxml)
target_include_directories(NtScxml
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtScxml>
        $<INSTALL_INTERFACE:include/nt6/QtScxml>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/scxml
        ${CMAKE_CURRENT_SOURCE_DIR}/src/statemachine
)
target_link_libraries(NtScxml PUBLIC NtStateMachine PRIVATE NtQml)
nt_set_compile_options(NtScxml)

add_library(NtTest
    src/test/qsignalspy.cpp
    src/test/qtestcase.cpp
    src/test/qtesteventloop.cpp
    src/test/qtestlog.cpp
    src/test/qtesttostring.cpp
)
add_library(Nt::Test ALIAS NtTest)
add_library(Qt6::Test ALIAS NtTest)
target_include_directories(NtTest
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtTest>
        $<INSTALL_INTERFACE:include/nt6/QtTest>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/test
)
target_link_libraries(NtTest PUBLIC NtCore)
nt_set_compile_options(NtTest)

# Nt Quick Test: QML tests (TestCase, SignalSpy, QUICK_TEST_MAIN). TestCase and SignalSpy are written in QML and
# compiled in as resources.
if(TARGET NtQuick)
    add_library(NtQuickTest src/quicktest/quicktest.cpp)
    add_library(Nt::QuickTest ALIAS NtQuickTest)
    add_library(Qt6::QuickTest ALIAS NtQuickTest)
    target_include_directories(NtQuickTest
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtQuickTest>
            $<INSTALL_INTERFACE:include/nt6/QtQuickTest>
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/quicktest
            ${CMAKE_CURRENT_SOURCE_DIR}/src/quick
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
            ${CMAKE_CURRENT_SOURCE_DIR}/src/test
    )
    target_link_libraries(NtQuickTest PUBLIC NtQuick NtTest)
    nt_set_compile_options(NtQuickTest)
endif()

# Nt Quick Widgets: QQuickWidget, a Qt Quick scene among widgets.
if(TARGET NtQuick AND TARGET NtWidgets)
    add_library(NtQuickWidgets src/quickwidgets/qquickwidget.cpp)
    add_library(Nt::QuickWidgets ALIAS NtQuickWidgets)
    add_library(Qt6::QuickWidgets ALIAS NtQuickWidgets)
    target_include_directories(NtQuickWidgets
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtQuickWidgets>
            $<INSTALL_INTERFACE:include/nt6/QtQuickWidgets>
    )
    target_link_libraries(NtQuickWidgets PUBLIC NtQuick NtWidgets)
    nt_set_compile_options(NtQuickWidgets)
endif()

# Nt Labs Platform: the Qt.labs.platform QML module, menus, a system tray icon and dialogs shown by Nt Widgets.
if(TARGET NtQuick AND TARGET NtWidgets)
    add_library(NtLabsPlatform
        src/labsplatform/qquicklabsplatformdialogs.cpp
        src/labsplatform/qquicklabsplatformmenu.cpp
    )
    add_library(Nt::LabsPlatform ALIAS NtLabsPlatform)
    add_library(Qt6::LabsPlatform ALIAS NtLabsPlatform)
    target_include_directories(NtLabsPlatform
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src/labsplatform
            ${CMAKE_CURRENT_SOURCE_DIR}/src/qml
    )
    target_link_libraries(NtLabsPlatform PUBLIC NtQuick NtWidgets)
    nt_set_compile_options(NtLabsPlatform)
    # The module registers itself with every QML engine: keep the file that does it in a static link.
    if(NOT BUILD_SHARED_LIBS AND NOT MSVC AND NOT APPLE)
        target_link_options(NtLabsPlatform INTERFACE "LINKER:--undefined=nt_labs_platform_qml_types")
    endif()
endif()

endif() # NOT NT_ZEPHYR

# Moc replacement and its CMake helpers. A cross build runs the tools on the build machine, so it
# uses ntmoc and ntrcc built for that (see cmake/NtHostTools.cmake).
if(CMAKE_CROSSCOMPILING)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtHostTools.cmake)
else()
    add_executable(ntmoc tools/ntmoc/main.cpp)
    target_compile_definitions(ntmoc PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    nt_set_compile_options(ntmoc)
endif()
add_executable(Nt::moc ALIAS ntmoc)
add_executable(Qt6::moc ALIAS ntmoc)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtMoc.cmake)
nt_moc_library(NtCore include/QtCore)
if(NOT NT_HAVE_TLS)
    set(NT_MOC_DEFINES -DQT_NO_SSL)
endif()
nt_moc_library(NtNetwork include/QtNetwork)
set(NT_MOC_DEFINES)
if(NOT NT_ZEPHYR OR CONFIG_NT_GPIO)
if(TARGET NtGpio)
nt_moc_library(NtGpio include/QtGpio)
endif()
endif()
if(NOT NT_ANDROID AND (NOT NT_ZEPHYR OR CONFIG_NT_SERIALPORT))
nt_moc_library(NtSerialPort include/QtSerialPort)
endif()
if(NOT NT_ZEPHYR)
nt_moc_library(NtSql include/QtSql)
nt_moc_library(NtDBus include/QtDBus)
nt_moc_library(NtBluetooth include/QtBluetooth src/bluetooth)
endif() # NOT NT_ZEPHYR
if(NOT NT_ZEPHYR OR CONFIG_NT_SENSORS)
nt_moc_library(NtSensors include/QtSensors)
endif()
if(NOT NT_ZEPHYR OR CONFIG_NT_SERIALBUS)
nt_moc_library(NtSerialBus include/QtSerialBus)
endif()
if(TARGET NtDevice)
nt_moc_library(NtDevice include/QtDevice)
endif()
if(TARGET NtFeedback)
nt_moc_library(NtFeedback include/QtFeedback)
endif()
if(TARGET NtTsn)
nt_moc_library(NtTsn include/QtTsn)
endif()
if(NOT NT_ZEPHYR OR CONFIG_NT_MQTT)
if(NOT NT_HAVE_TLS)
    set(NT_MOC_DEFINES -DQT_NO_SSL)
endif()
nt_moc_library(NtMqtt include/QtMqtt)
set(NT_MOC_DEFINES)
endif()
if(TARGET NtGrpc)
if(NOT NT_HAVE_TLS)
    set(NT_MOC_DEFINES -DQT_NO_SSL)
endif()
nt_moc_library(NtGrpc include/QtGrpc)
set(NT_MOC_DEFINES)
endif()
if(TARGET NtCast)
nt_moc_library(NtCast include/QtCast)
endif()
if(TARGET NtZeroConf)
nt_moc_library(NtZeroConf include/QtZeroConf src/zeroconf)
endif()
if(TARGET NtInstaller)
set(NT_MOC_HEADER_GLOB "*.h")
nt_moc_library(NtInstaller include/QtInstaller)
if(TARGET NtInstallerGui)
    nt_moc_library(NtInstallerGui include/QtInstallerGui)
endif()
set(NT_MOC_HEADER_GLOB)
endif()
if(NOT NT_ZEPHYR OR CONFIG_NT_FM)
nt_moc_library(NtFM include/QtFM)
endif()
if(NT_ZEPHYR AND CONFIG_NT_MULTIMEDIA)
set(NT_MOC_DEFINES -DQT_NO_CAMERA)
nt_moc_library(NtMultimedia include/QtMultimedia)
set(NT_MOC_DEFINES)
endif()
if(NOT NT_ZEPHYR OR CONFIG_NT_HTTPSERVER)
if(NOT NT_HAVE_TLS)
    set(NT_MOC_DEFINES -DQT_NO_SSL)
endif()
nt_moc_library(NtWebSockets include/QtWebSockets)
set(NT_MOC_DEFINES)
nt_moc_library(NtHttpServer include/QtHttpServer)
endif() # NOT NT_ZEPHYR OR CONFIG_NT_HTTPSERVER
if(NOT NT_ZEPHYR)
nt_moc_library(NtNetworkAuth include/QtNetworkAuth)
endif()
if(NOT NT_ZEPHYR OR CONFIG_NT_GUI)
if(WIN32 OR NT_WASM OR NT_MACOS OR NT_ZEPHYR)
    nt_moc_library(NtGui include/QtGui) # src/gui/qpa only declares the desktop portal as a QObject
else()
    nt_moc_library(NtGui include/QtGui src/gui/qpa)
endif()
endif()
if(NOT NT_ZEPHYR OR CONFIG_NT_WIDGETS)
nt_moc_library(NtWidgets include/QtWidgets)
endif()
if(NOT NT_ZEPHYR OR CONFIG_NT_VIRTUALKEYBOARD)
nt_moc_library(NtVirtualKeyboard include/QtVirtualKeyboard)
endif()
if(NOT NT_ZEPHYR)
nt_moc_library(NtSvg include/QtSvg)
nt_moc_library(NtSvgWidgets include/QtSvgWidgets)
nt_moc_library(NtPdf include/QtPdf)
nt_moc_library(NtPdfWidgets include/QtPdfWidgets)

nt_moc_library(NtUiTools include/QtUiTools)
nt_moc_library(NtDesigner include/QtDesigner)
nt_enable_automoc(NtDesigner)
# On the case-insensitive file system of macOS the automoc targets of NtDesigner and ntdesigner would have the same
# name; ntdesigner is not built there (see the end of this file).
if(NOT NT_MACOS)
    nt_enable_automoc(ntdesigner)
endif()

# The widgets of Nt's other modules go into the widget box when this build has the module
foreach(_nt_dw SVG:NtSvgWidgets CHARTS:NtCharts MULTIMEDIA:NtMultimediaWidgets LOCATION:NtLocationWidgets
        OPENGL:NtOpenGLWidgets)
    string(REPLACE ":" ";" _nt_dw_parts "${_nt_dw}")
    list(GET _nt_dw_parts 0 _nt_dw_name)
    list(GET _nt_dw_parts 1 _nt_dw_target)
    # The Windows port has no Nt Network, which the location and multimedia widgets need.
    if(TARGET ${_nt_dw_target} AND NOT (WIN32 AND _nt_dw_name MATCHES "^(LOCATION|MULTIMEDIA)$"))
        target_link_libraries(ntdesigner PRIVATE ${_nt_dw_target})
        target_compile_definitions(ntdesigner PRIVATE NT_DESIGNER_${_nt_dw_name})
    endif()
endforeach()
if(TARGET NtLocation)
    nt_moc_library(NtLocation include/QtLocation)
endif()
if(TARGET NtLocationWidgets)
    nt_moc_library(NtLocationWidgets include/QtLocationWidgets)
endif()
if(TARGET NtPositioningQuick)
    nt_moc_library(NtPositioningQuick src/positioningquick)
endif()
if(TARGET NtLocationQuick)
    nt_moc_library(NtLocationQuick src/locationquick)
endif()
if(TARGET NtSensorsQuick)
    nt_moc_library(NtSensorsQuick src/sensorsquick)
endif()
if(TARGET NtPrintSupport)
    nt_moc_library(NtPrintSupport include/QtPrintSupport)
endif()
nt_moc_library(NtCharts include/QtCharts)
nt_moc_library(NtQml include/QtQml src/qml)
if(TARGET NtWebChannel)
    nt_moc_library(NtWebChannel include/QtWebChannel)
endif()
if(TARGET NtCoap)
    nt_moc_library(NtCoap include/QtCoap)
endif()
if(TARGET NtRestconf)
    if(NOT NT_HAVE_TLS)
        set(NT_MOC_DEFINES -DQT_NO_SSL)
    endif()
    nt_moc_library(NtRestconf include/QtRestconf)
    nt_moc_library(NtNetconf include/QtNetconf)
    set(NT_MOC_DEFINES)
endif()
if(TARGET NtTaskTree)
    if(NOT NT_HAVE_TLS)
        set(NT_MOC_DEFINES -DQT_NO_SSL)
    endif()
    nt_moc_library(NtTaskTree include/QtTaskTree)
    set(NT_MOC_DEFINES)
endif()
if(TARGET NtWebChannelQuick)
    nt_moc_library(NtWebChannelQuick include/QtWebChannelQuick src/webchannelquick)
endif()
if(TARGET NtRemoteObjects)
    nt_moc_library(NtRemoteObjects include/QtRemoteObjects src/remoteobjects)
endif()
if(TARGET NtStateMachine)
    nt_moc_library(NtStateMachine include/QtStateMachine)
    nt_moc_library(NtScxml include/QtScxml src/scxml)
endif()
nt_moc_library(NtQuick include/QtQuick src/quick)
if(TARGET NtQuick3D)
    nt_moc_library(NtQuick3D include/QtQuick3D src/quick3d)
endif()
nt_moc_library(NtFMQml include/QtFMQml)
if(NOT NT_ANDROID)
nt_moc_library(NtGamepad include/QtGamepad)
endif()
nt_moc_library(NtPositioning include/QtPositioning)
nt_moc_library(NtTextToSpeech include/QtTextToSpeech)
nt_moc_library(NtTwin include/QtTwin)
nt_moc_library(NtComms include/QtComms)
nt_moc_library(NtTwinNetwork include/QtTwinNetwork)
nt_moc_library(NtMultimedia include/QtMultimedia)
nt_moc_library(NtMultimediaWidgets include/QtMultimediaWidgets)
if(TARGET NtMultimediaQuick)
    nt_moc_library(NtMultimediaQuick src/multimediaquick)
endif()
nt_moc_library(NtOpenGL include/QtOpenGL)
nt_moc_library(NtOpenGLWidgets include/QtOpenGLWidgets)
if(NT_HAVE_WAYLAND)
nt_moc_library(NtWaylandCompositor include/QtWaylandCompositor)
endif()
endif() # NOT NT_ZEPHYR

# Resource compiler and its CMake helpers.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(ntrcc tools/ntrcc/main.cpp)
    target_compile_definitions(ntrcc PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    nt_link_compression(ntrcc)
    nt_set_compile_options(ntrcc)
endif()
add_executable(Nt::rcc ALIAS ntrcc)
add_executable(Qt6::rcc ALIAS ntrcc)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtRcc.cmake)
if(TARGET NtQuick)
    # The user interfaces of QtQuick.Dialogs, QML documents built from Nt Quick Controls.
    set(_nt_quick_dialogs MessageDialogImpl ColorDialogImpl FontDialogImpl FileDialogImpl FolderDialogImpl)
    list(TRANSFORM _nt_quick_dialogs PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/src/quick/dialogs/)
    list(TRANSFORM _nt_quick_dialogs APPEND .qml)
    nt_add_resources(NtQuick ntquickdialogs PREFIX /nt/quickdialogs BASE ${CMAKE_CURRENT_SOURCE_DIR}/src/quick/dialogs
        FILES ${_nt_quick_dialogs})
endif()
if(TARGET NtQuickWidgets)
    nt_moc_library(NtQuickWidgets include/QtQuickWidgets src/quickwidgets)
endif()
if(TARGET NtLabsPlatform)
    nt_moc_library(NtLabsPlatform src/labsplatform)
endif()
if(TARGET NtQuickTest)
    nt_moc_library(NtQuickTest include/QtQuickTest src/quicktest)
    nt_add_resources(NtQuickTest ntquicktest PREFIX /nt/quicktest BASE ${CMAKE_CURRENT_SOURCE_DIR}/src/quicktest
        FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/quicktest/TestCase.qml ${CMAKE_CURRENT_SOURCE_DIR}/src/quicktest/SignalSpy.qml)
endif()
if(TARGET NtWebChannel)
    # qwebchannel.js, at the path where Qt serves it.
    nt_add_resources(NtWebChannel ntwebchannel PREFIX /qtwebchannel BASE ${CMAKE_CURRENT_SOURCE_DIR}/src/webchannel
        FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/webchannel/qwebchannel.js)
endif()

# User interface compiler and its CMake helpers. It reads the .ui tree of Nt UI Tools and needs Nt Core only.
if(NOT CMAKE_CROSSCOMPILING AND NOT NT_ZEPHYR)
    add_executable(ntuic tools/ntuic/main.cpp ${NT_UI_DOM_SOURCES})
    target_include_directories(ntuic PRIVATE src/uitools)
    target_compile_definitions(ntuic PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    target_link_libraries(ntuic PRIVATE NtCore)
    nt_set_compile_options(ntuic)
    add_executable(Nt::uic ALIAS ntuic)
    add_executable(Qt6::uic ALIAS ntuic)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtUic.cmake)
endif()

# Nt Linguist: ntlrelease and ntlupdate (later ntlconvert and ntlinguist) on a private library of the TS and .qm formats
# and of the C++ and .ui extractors.
# See doc/internal/linguist-plan.md.
if(NOT CMAKE_CROSSCOMPILING AND NOT NT_ZEPHYR)
    add_library(NtLinguistPrivate STATIC
        tools/linguist/shared/cpp.cpp
        tools/linguist/shared/formnames.cpp
        tools/linguist/shared/js.cpp
        tools/linguist/shared/locales.cpp
        tools/linguist/shared/plurals.cpp
        tools/linguist/shared/po.cpp
        tools/linguist/shared/qph.cpp
        tools/linguist/shared/qm.cpp
        tools/linguist/shared/trfunctions.cpp
        tools/linguist/shared/ts.cpp
        tools/linguist/shared/tswriter.cpp
        tools/linguist/shared/ui.cpp
        tools/linguist/shared/xliff.cpp
    )
    target_include_directories(NtLinguistPrivate PUBLIC tools/linguist/shared)
    target_link_libraries(NtLinguistPrivate PUBLIC NtCore)
    nt_set_compile_options(NtLinguistPrivate)
    add_executable(ntlrelease tools/ntlrelease/main.cpp)
    target_compile_definitions(ntlrelease PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    target_link_libraries(ntlrelease PRIVATE NtLinguistPrivate)
    nt_set_compile_options(ntlrelease)
    add_executable(ntlupdate tools/ntlupdate/main.cpp)
    target_compile_definitions(ntlupdate PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    target_link_libraries(ntlupdate PRIVATE NtLinguistPrivate)
    nt_set_compile_options(ntlupdate)
    add_executable(ntlconvert tools/ntlconvert/main.cpp)
    target_compile_definitions(ntlconvert PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    target_link_libraries(ntlconvert PRIVATE NtLinguistPrivate)
    nt_set_compile_options(ntlconvert)
    add_executable(Nt::lrelease ALIAS ntlrelease)
    add_executable(Qt6::lrelease ALIAS ntlrelease)
    add_executable(Nt::lupdate ALIAS ntlupdate)
    add_executable(Qt6::lupdate ALIAS ntlupdate)
    add_executable(Nt::lconvert ALIAS ntlconvert)
    add_executable(Qt6::lconvert ALIAS ntlconvert)
    # ntlinguist: the translator's window, Qt Linguist's counterpart (Widgets). Its window is tested too.
    if(TARGET NtWidgets AND NOT NT_ZEPHYR)
        set(NT_LINGUIST_APP_SOURCES tools/ntlinguist/batchtranslationdialog.cpp tools/ntlinguist/datamodel.cpp
            tools/ntlinguist/finddialog.cpp tools/ntlinguist/formpreviewview.cpp tools/ntlinguist/mainwindow.cpp tools/ntlinguist/messageeditor.cpp
            tools/ntlinguist/messagemodel.cpp
            tools/ntlinguist/phrasebook.cpp tools/ntlinguist/phrasebookbox.cpp tools/ntlinguist/printout.cpp
            tools/ntlinguist/sourcecodeview.cpp tools/ntlinguist/statisticsdialog.cpp tools/ntlinguist/translationsettingsdialog.cpp
            tools/ntlinguist/validator.cpp)
        add_executable(ntlinguist tools/ntlinguist/main.cpp ${NT_LINGUIST_APP_SOURCES})
        target_include_directories(ntlinguist PRIVATE tools/ntlinguist tools/common)
        nt_add_tool_logo(ntlinguist ICON ntlinguist)
        target_compile_definitions(ntlinguist PRIVATE NT_VERSION_STRING="${NT_VERSION}")
        target_link_libraries(ntlinguist PRIVATE NtLinguistPrivate NtWidgets NtPrintSupport NtUiTools NtIcons NtSvg)
        # The tool bar icons, drawn by assets/linguist-icons/make_icons.py in the style of Nt Designer's.
        file(GLOB _nt_linguist_icons CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/linguist-icons/*.svg)
        nt_add_resources(ntlinguist ntlinguisticons PREFIX /nt/linguist-icons
            BASE ${CMAKE_CURRENT_SOURCE_DIR}/assets/linguist-icons FILES ${_nt_linguist_icons})
        nt_set_compile_options(ntlinguist)
        nt_enable_automoc(ntlinguist)

        add_executable(nt_linguist_app_tests tests/test_linguist_app.cpp ${NT_LINGUIST_APP_SOURCES})
        target_include_directories(nt_linguist_app_tests PRIVATE tools/ntlinguist tools/common)
        nt_add_tool_logo(nt_linguist_app_tests ICON ntlinguist)
        target_compile_definitions(nt_linguist_app_tests PRIVATE NT_VERSION_STRING="${NT_VERSION}")
        target_link_libraries(nt_linguist_app_tests PRIVATE NtLinguistPrivate NtWidgets NtPrintSupport NtUiTools NtIcons NtSvg)
        nt_add_resources(nt_linguist_app_tests ntlinguisticons PREFIX /nt/linguist-icons
            BASE ${CMAKE_CURRENT_SOURCE_DIR}/assets/linguist-icons FILES ${_nt_linguist_icons})
        add_test(NAME nt_linguist_app_tests COMMAND nt_linguist_app_tests)
        set_tests_properties(nt_linguist_app_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_linguist_app_tests)
        nt_enable_automoc(nt_linguist_app_tests)
    endif()
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtLinguist.cmake)
endif()

# nttsnplanner: plans the gate schedule and streams of a TSN interface and saves the JSON of QTsnConfiguration (Nt
# Widgets and Nt Tsn, so Linux only). Its window is tested on the offscreen platform.
if(TARGET NtWidgets AND TARGET NtTsn AND NOT NT_ZEPHYR)
    set(NT_TSNPLANNER_APP_SOURCES tools/nttsnplanner/mainwindow.cpp tools/nttsnplanner/planner.cpp
        tools/nttsnplanner/scheduleview.cpp tools/nttsnplanner/guidewindow.cpp tools/nttsnplanner/diagnosticspanel.cpp)
    # The TSN guide (Help > TSN Guide), compiled in.
    file(GLOB _nt_tsnplanner_guide CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/nttsnplanner/guide/*.html)
    add_executable(nttsnplanner tools/nttsnplanner/main.cpp ${NT_TSNPLANNER_APP_SOURCES})
    target_include_directories(nttsnplanner PRIVATE tools/nttsnplanner tools/common)
    target_compile_definitions(nttsnplanner PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    target_link_libraries(nttsnplanner PRIVATE NtWidgets NtTsn NtSvg)
    nt_add_tool_logo(nttsnplanner ICON nttsnplanner)
    nt_add_resources(nttsnplanner nttsnplannerguide PREFIX /nttsnplanner/guide
        BASE ${CMAKE_CURRENT_SOURCE_DIR}/tools/nttsnplanner/guide FILES ${_nt_tsnplanner_guide})
    nt_set_compile_options(nttsnplanner)
    nt_enable_automoc(nttsnplanner)
    if(NT_BUILD_TESTS)
        add_executable(nt_tsnplanner_app_tests tests/test_tsnplanner_app.cpp ${NT_TSNPLANNER_APP_SOURCES})
        target_include_directories(nt_tsnplanner_app_tests PRIVATE tools/nttsnplanner tests/data)
        # The C++ header the planner wrote for the test's plan, compiled into the test and compared with what it writes now.
        target_compile_definitions(nt_tsnplanner_app_tests
            PRIVATE NT_TSNPLANNER_RICH_PLAN="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/tsnplanner_rich_plan.inc")
        target_link_libraries(nt_tsnplanner_app_tests PRIVATE NtWidgets NtTsn)
        nt_add_resources(nt_tsnplanner_app_tests nttsnplannerguidetests PREFIX /nttsnplanner/guide
            BASE ${CMAKE_CURRENT_SOURCE_DIR}/tools/nttsnplanner/guide FILES ${_nt_tsnplanner_guide})
        add_test(NAME nt_tsnplanner_app_tests COMMAND nt_tsnplanner_app_tests)
        set_tests_properties(nt_tsnplanner_app_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_tsnplanner_app_tests)
        nt_enable_automoc(nt_tsnplanner_app_tests)
    endif()
endif()

# ntmarkdown: the Markdown Viewer, a tab for each Markdown document (QTextBrowser, with Mermaid diagrams) and the files
# of the last session opened again. Its guide, which shows what it draws, is compiled in. Its window is tested too.
if(TARGET NtWidgets AND TARGET NtSvg AND NOT NT_ZEPHYR)
    set(NT_MARKDOWN_APP_SOURCES tools/ntmarkdown/mainwindow.cpp)
    add_executable(ntmarkdown tools/ntmarkdown/main.cpp ${NT_MARKDOWN_APP_SOURCES})
    target_include_directories(ntmarkdown PRIVATE tools/ntmarkdown tools/common)
    target_compile_definitions(ntmarkdown PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    target_link_libraries(ntmarkdown PRIVATE NtWidgets NtSvg)
    nt_add_tool_logo(ntmarkdown ICON ntmarkdown)
    nt_add_resources(ntmarkdown ntmarkdownguide PREFIX /ntmarkdown/guide
        BASE ${CMAKE_CURRENT_SOURCE_DIR}/tools/ntmarkdown/guide FILES ${CMAKE_CURRENT_SOURCE_DIR}/tools/ntmarkdown/guide/guide.md)
    nt_set_compile_options(ntmarkdown)
    nt_enable_automoc(ntmarkdown)
    if(NT_BUILD_TESTS)
        add_executable(nt_markdown_app_tests tests/test_markdown_app.cpp ${NT_MARKDOWN_APP_SOURCES})
        target_include_directories(nt_markdown_app_tests PRIVATE tools/ntmarkdown)
        target_link_libraries(nt_markdown_app_tests PRIVATE NtWidgets)
        nt_add_resources(nt_markdown_app_tests ntmarkdownguidetests PREFIX /ntmarkdown/guide
            BASE ${CMAKE_CURRENT_SOURCE_DIR}/tools/ntmarkdown/guide FILES ${CMAKE_CURRENT_SOURCE_DIR}/tools/ntmarkdown/guide/guide.md)
        add_test(NAME nt_markdown_app_tests COMMAND nt_markdown_app_tests)
        set_tests_properties(nt_markdown_app_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_markdown_app_tests)
        nt_enable_automoc(nt_markdown_app_tests)
    endif()
endif()

# Nt Material Symbols: Google's icons, which are NOT MIT licensed (Apache 2.0, see third_party/material-symbols), in a
# library of their own that nothing else in Nt links with. It is installed as a component of its own.
option(NT_BUILD_MATERIAL_SYMBOLS "Build Nt Material Symbols, the library with Google's Apache 2.0 icons" ON)
if(NT_BUILD_MATERIAL_SYMBOLS AND NOT NT_ZEPHYR AND TARGET NtSvg)
    add_library(NtMaterialSymbols src/materialsymbols/qmaterialsymbols.cpp)
    add_library(Nt::MaterialSymbols ALIAS NtMaterialSymbols)
    target_include_directories(NtMaterialSymbols
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtMaterialSymbols>
            $<INSTALL_INTERFACE:include/nt6/QtMaterialSymbols>
    )
    # PUBLIC, for the link option of Nt SVG that keeps its renderer for QIcon in a static link.
    target_link_libraries(NtMaterialSymbols PUBLIC NtGui NtSvg)
    nt_set_compile_options(NtMaterialSymbols)
    file(GLOB _nt_symbol_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/material-symbols/icons/*.svg)
    nt_add_resources(NtMaterialSymbols ntmaterialsymbols PREFIX /nt/material-symbols
        BASE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/material-symbols/icons FILES ${_nt_symbol_files})
endif()

# Nt Icons: the icon font of Nt (MIT), drawn for Nt in the look of the GNOME symbolic icons. Four fonts (regular, light, thin and
# solid) and their code points are compiled in as resources. Built with tools/nticons/build.py.
if(NOT NT_ZEPHYR AND TARGET NtGui)
    add_library(NtIcons src/icons/qiconfont.cpp)
    add_library(Nt::Icons ALIAS NtIcons)
    target_include_directories(NtIcons
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtIcons>
            $<INSTALL_INTERFACE:include/nt6/QtIcons>
    )
    target_link_libraries(NtIcons PUBLIC NtCore NtGui)
    nt_set_compile_options(NtIcons)
    nt_add_resources(NtIcons nticons PREFIX /nt/icons BASE ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons
        FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/NtIcons.ttf ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/NtIcons-Light.ttf
              ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/NtIcons-Solid.ttf ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/NtIcons-Thin.ttf
              ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/codepoints.json
              ${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/aliases.json)
endif()

# The widget box icons, drawn by assets/designer-icons/make_icons.py, are compiled in and drawn with Nt SVG.
if(TARGET NtDesigner)
file(GLOB _nt_designer_icons CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/designer-icons/*.svg)
nt_add_resources(NtDesigner ntdesignericons PREFIX /nt/designer-icons
    BASE ${CMAKE_CURRENT_SOURCE_DIR}/assets/designer-icons FILES ${_nt_designer_icons})
nt_add_tool_logo(ntdesigner ICON ntdesigner)
endif()

# Nt Brand Icons: logos of social networks, operating systems and Linux distributions from Simple Icons (CC0, the logos are
# trademarks of their owners, see third_party/simple-icons), in a library of its own that nothing else in Nt links with. It
# is installed as a component of its own.
option(NT_BUILD_BRAND_ICONS "Build Nt Brand Icons, the library with the Simple Icons logos" ON)
if(NT_BUILD_BRAND_ICONS AND NOT NT_ZEPHYR AND TARGET NtSvg)
    add_library(NtBrandIcons src/brandicons/qbrandicons.cpp)
    add_library(Nt::BrandIcons ALIAS NtBrandIcons)
    target_include_directories(NtBrandIcons
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtBrandIcons>
            $<INSTALL_INTERFACE:include/nt6/QtBrandIcons>
    )
    # PUBLIC, for the link option of Nt SVG that keeps its renderer for QIcon in a static link.
    target_link_libraries(NtBrandIcons PUBLIC NtGui NtSvg)
    nt_set_compile_options(NtBrandIcons)
    file(GLOB _nt_brand_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons/icons/*.svg)
    nt_add_resources(NtBrandIcons ntbrandicons PREFIX /nt/brand-icons
        BASE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons
        FILES ${_nt_brand_files} ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons/brands.json
              ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons/font/NtBrands.ttf
              ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons/font/codepoints.json
              ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons/font/aliases.json)
endif()

# Nt Font Awesome: the Font Awesome Free fonts, which are NOT MIT licensed (SIL OFL 1.1 for the fonts, CC BY 4.0 for the icons,
# see third_party/fontawesome-free), in a library of its own that nothing else in Nt links with. It is installed as a
# component of its own.
option(NT_BUILD_FONTAWESOME "Build Nt Font Awesome, the library with the Font Awesome Free fonts" ON)
if(NT_BUILD_FONTAWESOME AND NOT NT_ZEPHYR AND TARGET NtGui)
    add_library(NtFontAwesome src/fontawesome/qfontawesome.cpp)
    add_library(Nt::FontAwesome ALIAS NtFontAwesome)
    target_include_directories(NtFontAwesome
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtFontAwesome>
            $<INSTALL_INTERFACE:include/nt6/QtFontAwesome>
    )
    target_link_libraries(NtFontAwesome PUBLIC NtCore NtGui)
    nt_set_compile_options(NtFontAwesome)
    set(_nt_fa ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fontawesome-free)
    nt_add_resources(NtFontAwesome ntfontawesome PREFIX /nt/fontawesome BASE ${_nt_fa}
        FILES ${_nt_fa}/names.json ${_nt_fa}/fonts/FontAwesome7Free-Solid-900.otf
              ${_nt_fa}/fonts/FontAwesome7Free-Regular-400.otf ${_nt_fa}/fonts/FontAwesome7Brands-Regular-400.otf)
endif()

# Nt Icon Packs: icon fonts of Lucide, Material Design Icons, Phosphor, Tabler, Codicons, Eva, Simple Line and Bootstrap, which are NOT
# MIT licensed (ISC, Apache-2.0, MIT and CC-BY-4.0, see third_party/icon-packs), in a library of its own that nothing else in Nt links with. It
# is installed as a component of its own. NT_ICON_PACKS names the projects (folders of third_party/icon-packs) to compile in.
option(NT_BUILD_ICON_PACKS "Build Nt Icon Packs, the library with the Lucide, Material Design, Phosphor, Tabler and Codicons fonts" ON)
set(NT_ICON_PACKS "" CACHE STRING
    "The projects of third_party/icon-packs that Nt Icon Packs holds (empty: all of them)")
if(NT_BUILD_ICON_PACKS AND NOT NT_ZEPHYR AND TARGET NtGui)
    add_library(NtIconPacks src/iconpacks/qiconpacks.cpp)
    add_library(Nt::IconPacks ALIAS NtIconPacks)
    target_include_directories(NtIconPacks
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtIconPacks>
            $<INSTALL_INTERFACE:include/nt6/QtIconPacks>
    )
    target_link_libraries(NtIconPacks PUBLIC NtCore NtGui)
    nt_set_compile_options(NtIconPacks)
    set(_nt_packs ${CMAKE_CURRENT_SOURCE_DIR}/third_party/icon-packs)
    set(_nt_pack_files ${_nt_packs}/packs.json)
    set(_nt_pack_sources ${NT_ICON_PACKS})
    if(NOT _nt_pack_sources)  # all the projects: a folder of third_party/icon-packs each
        file(GLOB _nt_pack_dirs LIST_DIRECTORIES true CONFIGURE_DEPENDS RELATIVE ${_nt_packs} ${_nt_packs}/*)
        foreach(_nt_pack_dir IN LISTS _nt_pack_dirs)
            if(IS_DIRECTORY ${_nt_packs}/${_nt_pack_dir})
                list(APPEND _nt_pack_sources ${_nt_pack_dir})
            endif()
        endforeach()
    endif()
    foreach(_nt_pack_source IN LISTS _nt_pack_sources)
        file(GLOB _nt_pack_more CONFIGURE_DEPENDS ${_nt_packs}/${_nt_pack_source}/*.ttf ${_nt_packs}/${_nt_pack_source}/*.json)
        list(APPEND _nt_pack_files ${_nt_pack_more})
    endforeach()
    nt_add_resources(NtIconPacks nticonpacks PREFIX /nt/icon-packs BASE ${_nt_packs} FILES ${_nt_pack_files})
endif()

# Nt Flags: national flags drawn from shapes as images, SVG or painter output. The flags whose emblem cannot be
# constructed are public-domain SVG files from Wikimedia Commons (third_party/flag-emblems), compiled in as resources
# and drawn with Nt SVG.
if(NOT NT_ZEPHYR AND TARGET NtSvg)
    add_library(NtFlags
        src/flags/qcountryflag.cpp
    )
    add_library(Nt::Flags ALIAS NtFlags)
    target_include_directories(NtFlags
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtFlags>
            $<INSTALL_INTERFACE:include/nt6/QtFlags>
    )
    # PUBLIC, for the link option of Nt SVG that keeps its renderer in a static link.
    target_link_libraries(NtFlags PUBLIC NtCore NtGui NtSvg)
    nt_set_compile_options(NtFlags)
    file(GLOB _nt_flag_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/flag-emblems/svg/*.svg)
    nt_add_resources(NtFlags ntflags PREFIX /nt/flags
        BASE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/flag-emblems/svg FILES ${_nt_flag_files})
endif()

# ntprotobufgen: .proto files to the C++ classes of Nt Protobuf, and its CMake helpers (qt_add_protobuf()).
if(NOT NT_ZEPHYR AND NOT CMAKE_CROSSCOMPILING)
    add_executable(ntprotobufgen tools/ntprotobufgen/main.cpp)
    target_compile_definitions(ntprotobufgen PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    nt_set_compile_options(ntprotobufgen)
    add_executable(Nt::protobufgen ALIAS ntprotobufgen)
    add_executable(Qt6::qtprotobufgen ALIAS ntprotobufgen)
    # ntgrpcgen: the services of .proto files to the client classes of Nt GRPC (qt_add_grpc()), from the same code.
    add_executable(ntgrpcgen tools/ntgrpcgen/main.cpp)
    target_compile_definitions(ntgrpcgen PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    nt_set_compile_options(ntgrpcgen)
    add_executable(Nt::grpcgen ALIAS ntgrpcgen)
    add_executable(Qt6::qtgrpcgen ALIAS ntgrpcgen)
endif()
# ntrepc: .rep files to the source and replica classes of Nt Remote Objects (qt_add_repc_replicas() and friends).
if(NOT NT_ZEPHYR AND NOT CMAKE_CROSSCOMPILING)
    add_executable(ntrepc tools/ntrepc/main.cpp)
    target_compile_definitions(ntrepc PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    nt_set_compile_options(ntrepc)
    add_executable(Nt::repc ALIAS ntrepc)
    add_executable(Qt6::repc ALIAS ntrepc)
endif()
if(TARGET ntrepc AND TARGET NtRemoteObjects)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtRemoteObjects.cmake)
endif()
if(TARGET ntprotobufgen) # built here, or a host tool of a cross build (cmake/NtHostTools.cmake)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtProtobuf.cmake)
endif()
if(TARGET ntgrpcgen)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtGrpc.cmake)
endif()

# Nt Protobuf Well-Known Types: the classes of google/protobuf/*.proto, generated by ntprotobufgen from the definitions
# built into it (tools/ntprotobufgen/wellknown.h), with QtProtobuf::Any and the special JSON forms written by hand.
if(TARGET ntprotobufgen AND TARGET NtProtobuf)
    set(_nt_wkt_dir ${CMAKE_CURRENT_BINARY_DIR}/generated/QtProtobufWellKnownTypes)
    set(_nt_wkt_names any api duration empty field_mask source_context struct timestamp type wrappers)
    set(_nt_wkt_sources)
    set(_nt_wkt_headers)
    foreach(name IN LISTS _nt_wkt_names)
        list(APPEND _nt_wkt_headers ${_nt_wkt_dir}/${name}.qpb.h)
        list(APPEND _nt_wkt_sources ${_nt_wkt_dir}/${name}.qpb.cpp)
        add_custom_command(
            OUTPUT ${_nt_wkt_dir}/${name}.qpb.h ${_nt_wkt_dir}/${name}.qpb.cpp
            COMMAND ntprotobufgen --well-known-types --output-dir ${_nt_wkt_dir} google/protobuf/${name}.proto
            DEPENDS ntprotobufgen ${CMAKE_CURRENT_SOURCE_DIR}/tools/ntprotobufgen/wellknown.h
            COMMENT "ntprotobufgen google/protobuf/${name}.proto"
            VERBATIM)
    endforeach()
    add_library(NtProtobufWellKnownTypes
        src/protobufwellknowntypes/qprotobufanysupport.cpp
        src/protobufwellknowntypes/qprotobufwellknowntypes.cpp
        ${_nt_wkt_sources} ${_nt_wkt_headers})
    add_library(Nt::ProtobufWellKnownTypes ALIAS NtProtobufWellKnownTypes)
    add_library(Qt6::ProtobufWellKnownTypes ALIAS NtProtobufWellKnownTypes)
    target_include_directories(NtProtobufWellKnownTypes
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include/QtProtobufWellKnownTypes>
            $<BUILD_INTERFACE:${_nt_wkt_dir}>
            $<INSTALL_INTERFACE:include/nt6/QtProtobufWellKnownTypes>)
    target_link_libraries(NtProtobufWellKnownTypes PUBLIC NtProtobuf)
    nt_set_compile_options(NtProtobufWellKnownTypes)
endif()

# ntsb: GLSL (through glslc) or SPIR-V to the .nsb files that QShader reads.
if(NOT NT_ZEPHYR AND NOT CMAKE_CROSSCOMPILING)
    add_executable(ntsb tools/ntsb/main.cpp)
    target_link_libraries(ntsb PRIVATE Nt::Gui)
    nt_set_compile_options(ntsb)
endif()

# ntmacdeployqt: copies the libraries that an app bundle needs into it, signs it and makes a .dmg disk image of it, as
# Qt's macdeployqt does. See doc/macos.h.
if(NT_MACOS)
    add_executable(ntmacdeployqt tools/ntmacdeployqt/main.cpp)
    target_compile_definitions(ntmacdeployqt PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    target_link_libraries(ntmacdeployqt PRIVATE Nt::Core)
    nt_set_compile_options(ntmacdeployqt)
    add_executable(Nt::macdeployqt ALIAS ntmacdeployqt)
endif()

# The Windows port is at its first stage: only these libraries are ported. The others stay out of the default build,
# so that building everything works. See doc/windows.h.
if(WIN32)
    set(_nt_windows_targets NtCore NtGui NtWidgets NtConcurrent NtXml NtSvg NtSvgWidgets NtTest NtNetwork
        NtWebSockets)
    get_property(_nt_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_nt_target IN LISTS _nt_all_targets)
        get_target_property(_nt_type ${_nt_target} TYPE)
        if(_nt_type MATCHES "LIBRARY$|^EXECUTABLE$" AND NOT _nt_type STREQUAL "INTERFACE_LIBRARY"
           AND NOT _nt_target IN_LIST _nt_windows_targets)
            set_target_properties(${_nt_target} PROPERTIES EXCLUDE_FROM_ALL TRUE)
        endif()
    endforeach()
endif()

# The WebAssembly port builds Nt Core and Nt GUI; the other libraries stay out of the default build. See doc/wasm.h.
if(NT_WASM)
    set(_nt_wasm_targets NtCore NtGui)
    get_property(_nt_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_nt_target IN LISTS _nt_all_targets)
        get_target_property(_nt_type ${_nt_target} TYPE)
        if(_nt_type MATCHES "LIBRARY$|^EXECUTABLE$" AND NOT _nt_type STREQUAL "INTERFACE_LIBRARY"
           AND NOT _nt_target IN_LIST _nt_wasm_targets)
            set_target_properties(${_nt_target} PROPERTIES EXCLUDE_FROM_ALL TRUE)
        endif()
    endforeach()
endif()

# The macOS port is at its first stage too: these libraries and tools are ported, and the others stay out of the
# default build and the installation. The tests are the project in tests/macos. See doc/macos.h.
if(NT_MACOS)
    set(_nt_macos_targets NtCore NtNetwork NtGui NtWidgets NtConcurrent NtXml NtSvg NtSvgWidgets NtTest
                          ntmoc ntrcc ntuic ntmacdeployqt)
    get_property(_nt_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(_nt_target IN LISTS _nt_all_targets)
        get_target_property(_nt_type ${_nt_target} TYPE)
        if(_nt_type MATCHES "LIBRARY$|^EXECUTABLE$" AND NOT _nt_type STREQUAL "INTERFACE_LIBRARY"
           AND NOT _nt_target IN_LIST _nt_macos_targets)
            set_target_properties(${_nt_target} PROPERTIES EXCLUDE_FROM_ALL TRUE)
        endif()
    endforeach()
    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        include(GNUInstallDirs)
        include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtInstall.cmake)
    endif()
    return()
endif()

# The rest is the documentation, the packages and the tests, none of which is cross built. A cross build for Android
# or for Windows installs the libraries and the CMake package, so that applications can be built against them.
if(CMAKE_CROSSCOMPILING)
    if((NT_ANDROID OR WIN32) AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        include(GNUInstallDirs)
        include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtInstall.cmake)
    endif()
    return()
endif()

# Documentation generator; build the docs with the `docs` target.
add_executable(ndoc tools/ndoc/main.cpp)
add_executable(Nt::ndoc ALIAS ndoc)
target_compile_definitions(ndoc PRIVATE NT_VERSION_STRING="${NT_VERSION}")
nt_set_compile_options(ndoc)
# ntpaths: where the installation keeps its files, as Qt's qtpaths reports them, and --describe for editors.
include(GNUInstallDirs)
add_executable(ntpaths tools/ntpaths/main.cpp)
target_compile_definitions(ntpaths PRIVATE NT_VERSION_STRING="${NT_VERSION}"
    NT_CMAKE_DIR="${CMAKE_INSTALL_LIBDIR}/cmake/Nt6")
target_link_libraries(ntpaths PRIVATE Nt::Core)
nt_set_compile_options(ntpaths)
add_executable(Nt::paths ALIAS ntpaths)
# ntgltfview: shows a glTF 2.0 scene with hardware ray tracing in a QVulkanWindow (in a main window with menus and an
# animations sidebar, or alone for --snapshot), to check what Nt glTF loaded. The
# SPIR-V shaders are checked in (tools/ntgltfview/shaders/compile.sh rebuilds them with glslc).
if(NT_HAVE_VULKAN)
    nt_add_resources(ntgltfview_resources tools/ntgltfview/shaders/ntgltfview.qrc)
    add_executable(ntgltfview tools/ntgltfview/main.cpp tools/ntgltfview/dlss.cpp ${ntgltfview_resources})
    target_link_libraries(ntgltfview PRIVATE Nt::Gltf Nt::Gui Nt::Widgets Nt::Gamepad Nt::Svg)
    target_include_directories(ntgltfview PRIVATE tools/common)
    nt_add_tool_logo(ntgltfview)
    nt_set_compile_options(ntgltfview)
    # DLSS Super Resolution is opt-in: NVIDIA's SDK is proprietary (its licence applies, and its libraries must not be
    # redistributed), so Nt neither bundles nor finds it. Pass a checkout of github.com/NVIDIA/DLSS to build it in.
    set(NT_DLSS_SDK_DIR "" CACHE PATH "A checkout of NVIDIA's DLSS SDK, to build ntgltfview with DLSS Super Resolution")
    set(_nt_dlss_library_dir "")
    if(NT_DLSS_SDK_DIR AND EXISTS "${NT_DLSS_SDK_DIR}/include/nvsdk_ngx_helpers_vk.h"
       AND EXISTS "${NT_DLSS_SDK_DIR}/lib/Linux_x86_64/libnvsdk_ngx.a")
        set(_nt_dlss_library_dir "${NT_DLSS_SDK_DIR}/lib/Linux_x86_64/rel")
        target_compile_definitions(ntgltfview PRIVATE NT_HAVE_DLSS)
        target_include_directories(ntgltfview SYSTEM PRIVATE "${NT_DLSS_SDK_DIR}/include")
        target_link_libraries(ntgltfview PRIVATE "${NT_DLSS_SDK_DIR}/lib/Linux_x86_64/libnvsdk_ngx.a" ${CMAKE_DL_LIBS})
        message(STATUS "ntgltfview: DLSS Super Resolution from ${NT_DLSS_SDK_DIR}")
    elseif(NT_DLSS_SDK_DIR)
        message(WARNING "NT_DLSS_SDK_DIR=${NT_DLSS_SDK_DIR} lacks include/nvsdk_ngx_helpers_vk.h or lib/Linux_x86_64/libnvsdk_ngx.a")
    endif()
    target_compile_definitions(ntgltfview PRIVATE NT_DLSS_LIBRARY_DIR="${_nt_dlss_library_dir}")
endif()

# The tools of Nt Installer, named after those of the Qt Installer Framework: ntinstallerbase is the program that every
# installer and maintenance tool is, ntbinarycreator puts the data of an installer behind a copy of it, and
# ntarchivegen packs an archive.
if(TARGET NtInstaller AND NOT CMAKE_CROSSCOMPILING)
    add_executable(ntinstallerbase tools/ntinstallerbase/main.cpp)
    target_link_libraries(ntinstallerbase PRIVATE Nt::Installer)
    if(TARGET NtInstallerGui)
        # with the wizard, which is shown when no command is given
        target_link_libraries(ntinstallerbase PRIVATE Nt::InstallerGui)
        target_compile_definitions(ntinstallerbase PRIVATE NT_INSTALLER_GUI)
    endif()
    target_compile_definitions(ntinstallerbase PRIVATE NT_VERSION_STRING="${NT_VERSION}")
    nt_set_compile_options(ntinstallerbase)
    add_executable(ntbinarycreator tools/ntbinarycreator/main.cpp)
    target_include_directories(ntbinarycreator PRIVATE src/installer)
    target_link_libraries(ntbinarycreator PRIVATE Nt::Installer)
    nt_set_compile_options(ntbinarycreator)
    add_dependencies(ntbinarycreator ntinstallerbase)
    add_executable(ntarchivegen tools/ntarchivegen/main.cpp)
    target_include_directories(ntarchivegen PRIVATE src/installer)
    target_link_libraries(ntarchivegen PRIVATE Nt::Installer)
    nt_set_compile_options(ntarchivegen)
endif()

# ntcast: tries Cast devices from the command line with Nt Cast: lists them, shows their status, plays a URL, and puts
# SMPTE colour bars on a screen (served from the computer it runs on) as a quick test.
if(TARGET NtCast AND TARGET NtGui)
    add_executable(ntcast tools/ntcast/main.cpp)
    target_link_libraries(ntcast PRIVATE Nt::Cast Nt::Gui)
    nt_set_compile_options(ntcast)
endif()

# ntdisplayemu: SSD1322 and HD44780 displays, switches and LEDs in a window, which Nt GPIO programs started with
# NT_GPIO_EMULATOR=ntdisplayemu talk to instead of the hardware. The bench is a library of its own for the tests.
if(TARGET NtWidgets AND TARGET NtNetwork AND TARGET NtGpio AND NOT NT_ZEPHYR)
    add_library(ntdisplayemu_bench STATIC tools/ntdisplayemu/bench.cpp)
    target_include_directories(ntdisplayemu_bench PUBLIC tools/ntdisplayemu PRIVATE src/gpio)
    target_link_libraries(ntdisplayemu_bench PUBLIC Nt::Gui Nt::Network)
    nt_set_compile_options(ntdisplayemu_bench)
    add_executable(ntdisplayemu tools/ntdisplayemu/main.cpp)
    target_link_libraries(ntdisplayemu PRIVATE ntdisplayemu_bench Nt::Widgets)
    nt_set_compile_options(ntdisplayemu)
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtDoc.cmake)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    nt_add_docs(docs CONFIG ${CMAKE_CURRENT_SOURCE_DIR}/doc/ndoc.conf STRICT REQUIRE_COMPLETE)

    # The README badge is published next to the documentation.
    add_custom_target(badge
        COMMAND ${CMAKE_COMMAND}
            -DVERSION_FILE=${CMAKE_CURRENT_SOURCE_DIR}/VERSION
            -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/doc/html/badges
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtBadge.cmake
        COMMENT "Writing version badge"
        VERBATIM)
    add_dependencies(docs badge)
endif()

# QLibraryInfo::path() reports the directories of the installation.
include(GNUInstallDirs)
set(NT_LIBRARYINFO_SOURCE src/qlibraryinfo)
set_source_files_properties(${NT_LIBRARYINFO_SOURCE}.cpp PROPERTIES COMPILE_DEFINITIONS
    "NT_INSTALL_PREFIX=\"${CMAKE_INSTALL_PREFIX}\";NT_INSTALL_LIBDIR=\"${CMAKE_INSTALL_LIBDIR}\";NT_INSTALL_BINDIR=\"${CMAKE_INSTALL_BINDIR}\";NT_INSTALL_LIBEXECDIR=\"${CMAKE_INSTALL_LIBEXECDIR}\";NT_INSTALL_INCLUDEDIR=\"${CMAKE_INSTALL_INCLUDEDIR}\";NT_INSTALL_DATADIR=\"${CMAKE_INSTALL_DATADIR}\";NT_INSTALL_SYSCONFDIR=\"${CMAKE_INSTALL_SYSCONFDIR}\"")

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtInstall.cmake)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtPackaging.cmake)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtSnap.cmake)
endif()

if(NT_BUILD_TESTS)
    enable_testing()
    if(TARGET ntlrelease)
        add_executable(nt_linguist_tests tests/test_linguist.cpp)
        target_compile_definitions(nt_linguist_tests PRIVATE
            NT_LINGUIST_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/linguist" NT_LRELEASE="$<TARGET_FILE:ntlrelease>")
        target_link_libraries(nt_linguist_tests PRIVATE NtLinguistPrivate)
        add_dependencies(nt_linguist_tests ntlrelease ntlupdate)
        add_test(NAME nt_linguist_tests COMMAND nt_linguist_tests)
        nt_set_compile_options(nt_linguist_tests)
        # Against Qt's own lrelease, when it is installed: every case, with the summary it prints.
        add_test(NAME nt_lrelease_compare_tests
            COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/linguist/compare_lrelease.sh $<TARGET_FILE:ntlrelease>)
        set_tests_properties(nt_lrelease_compare_tests PROPERTIES SKIP_RETURN_CODE 77)
        # ntlupdate on two rounds of a source tree, against what Qt's lupdate wrote (and lupdate itself, if installed).
        add_test(NAME nt_lupdate_tests
            COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/linguist/lupdate/compare.sh $<TARGET_FILE:ntlupdate>)
        # The same on JavaScript and QML files, with probes on each point of their syntax and meta comments.
        add_test(NAME nt_lupdate_qml_tests
            COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/linguist/lupdate-qml/compare.sh $<TARGET_FILE:ntlupdate>)
        # ntlconvert's formats, filters and merging, against what Qt's lconvert wrote (and lconvert itself, if installed).
        add_test(NAME nt_lconvert_tests
            COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/linguist/lconvert/compare.sh $<TARGET_FILE:ntlconvert>)
        # qt_add_translations() and friends in a project built against Nt installed in a temporary prefix (and
        # against Qt, when its LinguistTools package is there). Not with sanitizers: the project is built without them.
        if(NOT NT_SANITIZE)
            add_test(NAME nt_linguist_cmake_tests
                COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/linguist/cmake/run.sh ${CMAKE_CURRENT_BINARY_DIR})
            set_tests_properties(nt_linguist_cmake_tests PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
        endif()
    endif()

    add_executable(nt_ntpaths_tests tests/test_ntpaths.cpp)
    target_compile_definitions(nt_ntpaths_tests PRIVATE NT_NTPATHS="$<TARGET_FILE:ntpaths>"
        NT_VERSION_STRING="${NT_VERSION}" NT_CMAKE_DIR="${CMAKE_INSTALL_LIBDIR}/cmake/Nt6")
    target_link_libraries(nt_ntpaths_tests PRIVATE Nt::Core)
    add_dependencies(nt_ntpaths_tests ntpaths)
    add_test(NAME nt_ntpaths_tests COMMAND nt_ntpaths_tests)
    nt_set_compile_options(nt_ntpaths_tests)

    add_executable(nt_tests tests/test_main.cpp)
    target_link_libraries(nt_tests PRIVATE Nt::Core)
    add_test(NAME nt_tests COMMAND nt_tests)

    add_executable(nt_core_tests tests/test_core.cpp)
    target_link_libraries(nt_core_tests PRIVATE Nt::Core)
    add_test(NAME nt_core_tests COMMAND nt_core_tests)

    foreach(suite animation cbor coreapi coremore datetime filesystem globals mime models storage streams text types xmlstream)
        add_executable(nt_${suite}_tests tests/test_${suite}.cpp)
        target_link_libraries(nt_${suite}_tests PRIVATE Nt::Core)
        add_test(NAME nt_${suite}_tests COMMAND nt_${suite}_tests)
    endforeach()

    add_executable(nt_core_value_tests tests/test_core_values.cpp)
    target_link_libraries(nt_core_value_tests PRIVATE Nt::Core)
    target_compile_definitions(nt_core_value_tests PRIVATE NT_EXPECTED_VERSION="${PROJECT_VERSION}")
    add_test(NAME nt_core_value_tests COMMAND nt_core_value_tests)

    add_executable(nt_json_tests tests/test_json.cpp)
    target_link_libraries(nt_json_tests PRIVATE Nt::Core)
    nt_set_compile_options(nt_json_tests)
    add_test(NAME nt_json_tests COMMAND nt_json_tests)

    add_executable(nt_transitive_include_tests tests/test_transitive_includes.cpp)
    target_link_libraries(nt_transitive_include_tests PRIVATE Nt::Core)
    nt_set_compile_options(nt_transitive_include_tests)
    add_test(NAME nt_transitive_include_tests COMMAND nt_transitive_include_tests)

    if(NT_HAVE_OPENSSL)
        add_executable(nt_ssl_tests tests/test_ssl.cpp)
        target_include_directories(nt_ssl_tests PRIVATE tests)
        target_link_libraries(nt_ssl_tests PRIVATE Nt::Network OpenSSL::SSL OpenSSL::Crypto)
        add_test(NAME nt_ssl_tests COMMAND nt_ssl_tests)
        nt_set_compile_options(nt_ssl_tests)

        # QDtls; includes src/network/qdtls_p.h.
        add_executable(nt_dtls_tests tests/test_dtls.cpp)
        target_include_directories(nt_dtls_tests PRIVATE tests src/network)
        target_link_libraries(nt_dtls_tests PRIVATE Nt::Network OpenSSL::SSL OpenSSL::Crypto)
        add_test(NAME nt_dtls_tests COMMAND nt_dtls_tests)
        nt_set_compile_options(nt_dtls_tests)
    endif()

    add_executable(nt_network_tests tests/test_network.cpp)
    target_link_libraries(nt_network_tests PRIVATE Nt::Network)
    add_test(NAME nt_network_tests COMMAND nt_network_tests)

    # Cookies, the HTTP cache, proxies, multipart uploads and DNS lookups, against local servers.
    add_executable(nt_network_depth_tests tests/test_network_depth.cpp)
    target_include_directories(nt_network_depth_tests PRIVATE tests)
    target_link_libraries(nt_network_depth_tests PRIVATE Nt::Network)
    if(NT_HAVE_OPENSSL)
        target_link_libraries(nt_network_depth_tests PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    endif()
    add_test(NAME nt_network_depth_tests COMMAND nt_network_depth_tests)
    nt_set_compile_options(nt_network_depth_tests)

    # HTTP/2: HPACK, the connection of src/network (whose private headers the test includes) and
    # QNetworkAccessManager over it.
    add_executable(nt_http2_tests tests/test_http2.cpp)
    target_include_directories(nt_http2_tests PRIVATE tests src/network)
    target_link_libraries(nt_http2_tests PRIVATE Nt::Network)
    if(NT_HAVE_OPENSSL)
        target_link_libraries(nt_http2_tests PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    endif()
    add_test(NAME nt_http2_tests COMMAND nt_http2_tests)
    nt_set_compile_options(nt_http2_tests)

    # QNetworkInformation: the state worked out from routing tables (src/network, private), and the live backend.
    add_executable(nt_networkinformation_tests tests/test_networkinformation.cpp)
    target_include_directories(nt_networkinformation_tests PRIVATE src/network)
    target_link_libraries(nt_networkinformation_tests PRIVATE Nt::Network)
    add_test(NAME nt_networkinformation_tests COMMAND nt_networkinformation_tests)
    nt_set_compile_options(nt_networkinformation_tests)

    add_executable(nt_sql_tests tests/test_sql.cpp)
    target_link_libraries(nt_sql_tests PRIVATE Nt::Sql)
    add_test(NAME nt_sql_tests COMMAND nt_sql_tests)
    nt_set_compile_options(nt_sql_tests)

    # Small pieces of the Qt 6 API in Core, Network and SQL, with a static SQL driver plugin (tests/plugins).
    nt_wrap_cpp(sql_driver_plugin_moc tests/plugins/sqldriverplugin.h)
    add_library(nt_test_sqldriverplugin STATIC ${sql_driver_plugin_moc})
    target_link_libraries(nt_test_sqldriverplugin PRIVATE Nt::Sql)
    target_include_directories(nt_test_sqldriverplugin PRIVATE tests/plugins)
    target_compile_definitions(nt_test_sqldriverplugin PRIVATE QT_STATICPLUGIN)
    add_executable(nt_small_gaps_tests tests/test_small_gaps.cpp)
    target_include_directories(nt_small_gaps_tests PRIVATE tests/plugins)
    target_link_libraries(nt_small_gaps_tests PRIVATE Nt::Network Nt::Sql nt_test_sqldriverplugin)
    add_test(NAME nt_small_gaps_tests COMMAND nt_small_gaps_tests)
    nt_set_compile_options(nt_small_gaps_tests)

    # Runs against the server of the environment variable NT_TEST_PSQL (a libpq connection string), else it skips.
    add_executable(nt_sql_psql_tests tests/test_sql_psql.cpp)
    target_link_libraries(nt_sql_psql_tests PRIVATE Nt::Sql)
    add_test(NAME nt_sql_psql_tests COMMAND nt_sql_psql_tests)
    nt_set_compile_options(nt_sql_psql_tests)

    # The tests reach the private headers to check what a pseudo terminal hides.
    add_executable(nt_serialport_tests tests/test_serialport.cpp)
    target_include_directories(nt_serialport_tests PRIVATE src/serialport)
    target_link_libraries(nt_serialport_tests PRIVATE Nt::SerialPort)
    add_test(NAME nt_serialport_tests COMMAND nt_serialport_tests)
    nt_set_compile_options(nt_serialport_tests)

    # The GPIO tests replace the platform backend with one of their own.
    add_executable(nt_gpio_tests tests/test_gpio.cpp)
    target_include_directories(nt_gpio_tests PRIVATE src/gpio)
    target_link_libraries(nt_gpio_tests PRIVATE Nt::Gpio)
    add_test(NAME nt_gpio_tests COMMAND nt_gpio_tests)
    nt_set_compile_options(nt_gpio_tests)
    # The PWM, ADC, DAC, I2C and SPI tests replace their backends too, and point sysfs at a tree of their own.
    add_executable(nt_peripheral_tests tests/test_peripherals.cpp)
    target_include_directories(nt_peripheral_tests PRIVATE src/gpio)
    target_link_libraries(nt_peripheral_tests PRIVATE Nt::Gpio)
    add_test(NAME nt_peripheral_tests COMMAND nt_peripheral_tests)
    nt_set_compile_options(nt_peripheral_tests)
    # Nt GPIO talking to the ntdisplayemu bench through NT_GPIO_EMULATOR, with the bench in a thread of the test.
    if(TARGET ntdisplayemu_bench)
        add_executable(nt_hwemulator_tests tests/test_hwemulator.cpp)
        target_include_directories(nt_hwemulator_tests PRIVATE src/gpio)
        target_link_libraries(nt_hwemulator_tests PRIVATE ntdisplayemu_bench Nt::Gpio)
        add_test(NAME nt_hwemulator_tests COMMAND nt_hwemulator_tests)
        nt_set_compile_options(nt_hwemulator_tests)
    endif()
    if(NT_BUILD_QUICKULTRALITE)
        add_executable(nt_qul_tests tests/test_qul.cpp)
        target_link_libraries(nt_qul_tests PRIVATE Nt::QuickUltralite)
        add_test(NAME nt_qul_tests COMMAND nt_qul_tests)
        nt_set_compile_options(nt_qul_tests)
        if(TARGET ntqmltocpp)
            # The end to end test: ntqmltocpp compiles the QML, and the program runs it on the headless platform.
            qul_add_target(nt_qul_app_tests tests/test_qul_app.cpp
                QML_FILES tests/qul/app/AppScreen.qml
                INTERFACE_FILES tests/qul/app/counter.h)
            add_test(NAME nt_qul_app_tests COMMAND nt_qul_app_tests)
            nt_set_compile_options(nt_qul_app_tests)
        endif()
    endif()
    # The HD44780 and SSD1322 drivers against fake I2C, SPI and GPIO backends.
    add_executable(nt_display_tests tests/test_displays.cpp)
    target_include_directories(nt_display_tests PRIVATE src/gpio)
    target_link_libraries(nt_display_tests PRIVATE Nt::Gpio)
    add_test(NAME nt_display_tests COMMAND nt_display_tests)
    nt_set_compile_options(nt_display_tests)

    # The QProcess tests start a helper program built next to them.
    add_executable(nt_process_helper tests/process_helper.cpp)
    nt_set_compile_options(nt_process_helper)
    add_executable(nt_process_tests tests/test_process.cpp)
    target_include_directories(nt_process_tests PRIVATE src)
    target_link_libraries(nt_process_tests PRIVATE Nt::Core)
    target_compile_definitions(nt_process_tests PRIVATE NT_PROCESS_HELPER="$<TARGET_FILE:nt_process_helper>")
    add_dependencies(nt_process_tests nt_process_helper)
    add_test(NAME nt_process_tests COMMAND nt_process_tests)
    nt_set_compile_options(nt_process_tests)

    add_executable(nt_dirlock_tests tests/test_dirlock.cpp)
    target_link_libraries(nt_dirlock_tests PRIVATE Nt::Core)
    add_test(NAME nt_dirlock_tests COMMAND nt_dirlock_tests)
    nt_set_compile_options(nt_dirlock_tests)

    add_executable(nt_filesystemwatcher_tests tests/test_filesystemwatcher.cpp)
    target_link_libraries(nt_filesystemwatcher_tests PRIVATE Nt::Core)
    add_test(NAME nt_filesystemwatcher_tests COMMAND nt_filesystemwatcher_tests)
    nt_set_compile_options(nt_filesystemwatcher_tests)

    add_executable(nt_settings_tests tests/test_settings.cpp)
    target_link_libraries(nt_settings_tests PRIVATE Nt::Core)
    add_test(NAME nt_settings_tests COMMAND nt_settings_tests)
    nt_set_compile_options(nt_settings_tests)

    add_test(NAME ndoc_tests
             COMMAND ${CMAKE_COMMAND}
                 -DNDOC=$<TARGET_FILE:ndoc>
                 -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/tests/ndoc
                 -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/ndoc_tests
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/ndoc/check.cmake)

    add_test(NAME badge_tests
             COMMAND ${CMAKE_COMMAND}
                 -DBADGE_SCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtBadge.cmake
                 -DVERSION_FILE=${CMAKE_CURRENT_SOURCE_DIR}/VERSION
                 -DOUTPUT_DIR=${CMAKE_CURRENT_BINARY_DIR}/badge_tests
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/badge/check.cmake)

    set(NT_MOC_DEFINES -DNT_MOC_TEST_DEFINE)
    nt_wrap_cpp(moc_test_sources tests/moc_classes.h tests/moc_preprocessor.h)
    set(NT_MOC_DEFINES)
    add_executable(nt_moc_tests tests/test_moc.cpp ${moc_test_sources})
    target_include_directories(nt_moc_tests PRIVATE tests)
    target_compile_definitions(nt_moc_tests PRIVATE NT_MOC_TEST_DEFINE)
    target_link_libraries(nt_moc_tests PRIVATE Nt::Core)
    add_test(NAME nt_moc_tests COMMAND nt_moc_tests)

    add_executable(nt_test_tests tests/test_qtest.cpp)
    target_link_libraries(nt_test_tests PRIVATE Nt::Test)
    nt_enable_automoc(nt_test_tests)
    add_test(NAME nt_test_tests COMMAND nt_test_tests)

    # Resources compiled with ntrcc in each of the ways the CMake helpers offer: from a .qrc file,
    # from a list of files, with AUTORCC, and as a binary .rcc file read at run time.
    nt_add_resources(resource_test_sources tests/resources/test.qrc)
    add_executable(nt_resource_tests tests/test_resources.cpp tests/resources/autorcc.qrc ${resource_test_sources})
    nt_add_resources(nt_resource_tests listed PREFIX /listed BASE tests/resources FILES
                     tests/resources/hello.txt tests/resources/icons/open.svg)
    nt_enable_autorcc(nt_resource_tests)
    nt_add_binary_resources(nt_resource_tests_rcc tests/resources/binary.qrc
                            DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/resource_tests.rcc)
    add_dependencies(nt_resource_tests nt_resource_tests_rcc)
    target_include_directories(nt_resource_tests PRIVATE src)
    target_link_libraries(nt_resource_tests PRIVATE Nt::Core)
    target_compile_definitions(nt_resource_tests PRIVATE
        NT_RESOURCE_RCC="${CMAKE_CURRENT_BINARY_DIR}/resource_tests.rcc"
        NT_RCC="$<TARGET_FILE:ntrcc>"
        NT_RESOURCE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/resources")
    add_test(NAME nt_resource_tests COMMAND nt_resource_tests)

    # QLibrary, QSharedMemory and QSystemSemaphore. The library that the QLibrary tests load is built next to
    # the test.
    add_library(nt_test_plugin MODULE tests/test_library_plugin.cpp)
    set_target_properties(nt_test_plugin PROPERTIES PREFIX "lib" SUFFIX ".so"
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test_plugins)
    add_executable(nt_ipc_tests tests/test_ipc.cpp)
    target_link_libraries(nt_ipc_tests PRIVATE Nt::Core)
    target_compile_definitions(nt_ipc_tests PRIVATE NT_TEST_PLUGIN_DIR="${CMAKE_CURRENT_BINARY_DIR}/test_plugins")
    add_dependencies(nt_ipc_tests nt_test_plugin)
    add_test(NAME nt_ipc_tests COMMAND nt_ipc_tests)

    # QPluginLoader: a plugin built as a module next to the library above, and a static plugin. Nt Core is a
    # static library here, so the module does not link it: the test exports its symbols, and the module uses the
    # test's copy. A second copy in the module would initialize the test's meta-objects again on loading.
    nt_wrap_cpp(echo_plugin_moc tests/plugins/echoplugin.h)
    add_library(nt_test_echoplugin MODULE ${echo_plugin_moc})
    target_include_directories(nt_test_echoplugin PRIVATE tests/plugins
        $<TARGET_PROPERTY:NtCore,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(nt_test_echoplugin PRIVATE $<TARGET_PROPERTY:NtCore,INTERFACE_COMPILE_DEFINITIONS>)
    set_target_properties(nt_test_echoplugin PROPERTIES PREFIX "lib" SUFFIX ".so"
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test_plugins)
    nt_wrap_cpp(static_plugin_moc tests/plugins/staticplugin.h)
    add_library(nt_test_staticplugin STATIC ${static_plugin_moc})
    target_link_libraries(nt_test_staticplugin PRIVATE Nt::Core)
    target_include_directories(nt_test_staticplugin PRIVATE tests/plugins)
    target_compile_definitions(nt_test_staticplugin PRIVATE QT_STATICPLUGIN)
    add_executable(nt_plugin_tests tests/test_plugins.cpp)
    target_link_libraries(nt_plugin_tests PRIVATE Nt::Core nt_test_staticplugin)
    set_target_properties(nt_plugin_tests PROPERTIES ENABLE_EXPORTS ON)
    target_compile_definitions(nt_plugin_tests PRIVATE NT_TEST_PLUGIN_DIR="${CMAKE_CURRENT_BINARY_DIR}/test_plugins")
    add_dependencies(nt_plugin_tests nt_test_echoplugin nt_test_plugin)
    add_test(NAME nt_plugin_tests COMMAND nt_plugin_tests)
    nt_set_compile_options(nt_plugin_tests)

    # QRangeModel over the gadget, object and tree row types in tests/rangemodel_types.h.
    nt_wrap_cpp(rangemodel_test_sources tests/rangemodel_types.h)
    add_executable(nt_rangemodel_tests tests/test_rangemodel.cpp ${rangemodel_test_sources})
    target_link_libraries(nt_rangemodel_tests PRIVATE Nt::Core Nt::Test)
    add_test(NAME nt_rangemodel_tests COMMAND nt_rangemodel_tests)
    nt_set_compile_options(nt_rangemodel_tests)

    # Bindable properties, with a QObject whose Q_PROPERTYs have BINDABLE functions in tests/property_classes.h.
    nt_wrap_cpp(property_test_sources tests/property_classes.h)
    add_executable(nt_property_tests tests/test_property.cpp ${property_test_sources})
    target_link_libraries(nt_property_tests PRIVATE Nt::Core)
    add_test(NAME nt_property_tests COMMAND nt_property_tests)
    nt_set_compile_options(nt_property_tests)
    if(NT_HAVE_ZLIB)
        target_compile_definitions(nt_resource_tests PRIVATE NT_HAVE_ZLIB)
    endif()
    if(NT_HAVE_ZSTD)
        target_compile_definitions(nt_resource_tests PRIVATE NT_HAVE_ZSTD)
    endif()
    nt_set_compile_options(nt_resource_tests)

    add_executable(nt_logging_tests tests/test_logging.cpp tests/test_logging_nooutput.cpp)
    target_link_libraries(nt_logging_tests PRIVATE Nt::Core)
    add_test(NAME nt_logging_tests COMMAND nt_logging_tests)
    nt_set_compile_options(nt_logging_tests)

    add_executable(nt_thread_tests tests/test_threads.cpp)
    target_link_libraries(nt_thread_tests PRIVATE Nt::Core)
    add_test(NAME nt_thread_tests COMMAND nt_thread_tests)
    nt_set_compile_options(nt_thread_tests)

    add_executable(nt_core_utils_tests tests/test_core_utils.cpp)
    target_link_libraries(nt_core_utils_tests PRIVATE Nt::Core)
    add_test(NAME nt_core_utils_tests COMMAND nt_core_utils_tests)
    nt_set_compile_options(nt_core_utils_tests)
    add_executable(nt_future_tests tests/test_futures.cpp)
    target_link_libraries(nt_future_tests PRIVATE Nt::Core)
    add_test(NAME nt_future_tests COMMAND nt_future_tests)
    nt_set_compile_options(nt_future_tests)

    add_executable(nt_eventdispatcher_tests tests/test_eventdispatcher.cpp)
    target_link_libraries(nt_eventdispatcher_tests PRIVATE Nt::Core)
    add_test(NAME nt_eventdispatcher_tests COMMAND nt_eventdispatcher_tests)
    nt_set_compile_options(nt_eventdispatcher_tests)

    add_executable(nt_concurrent_tests tests/test_concurrent.cpp)
    target_link_libraries(nt_concurrent_tests PRIVATE Nt::Concurrent)
    add_test(NAME nt_concurrent_tests COMMAND nt_concurrent_tests)
    nt_set_compile_options(nt_concurrent_tests)

    add_executable(nt_dom_tests tests/test_dom.cpp)
    target_link_libraries(nt_dom_tests PRIVATE Nt::Xml)
    add_test(NAME nt_dom_tests COMMAND nt_dom_tests)
    nt_set_compile_options(nt_dom_tests)

    nt_wrap_cpp(meta_test_sources tests/meta_classes.h)
    add_executable(nt_meta_tests tests/test_meta.cpp ${meta_test_sources})
    target_include_directories(nt_meta_tests PRIVATE tests)
    target_link_libraries(nt_meta_tests PRIVATE Nt::Core)
    add_test(NAME nt_meta_tests COMMAND nt_meta_tests)
    nt_enable_automoc(nt_meta_tests)
    target_compile_definitions(nt_meta_tests PRIVATE NT_META_FEATURE)
    nt_set_compile_options(nt_meta_tests)

    # The D-Bus tests start a private bus with dbus-daemon, and skip those tests without it.
    find_program(NT_DBUS_DAEMON_EXECUTABLE dbus-daemon)
    find_program(NT_DBUS_SEND_EXECUTABLE dbus-send)
    nt_wrap_cpp(dbus_test_sources tests/dbus_classes.h)
    add_executable(nt_dbus_tests tests/test_dbus.cpp ${dbus_test_sources})
    target_include_directories(nt_dbus_tests PRIVATE tests src/dbus)
    target_link_libraries(nt_dbus_tests PRIVATE Nt::DBus Nt::Test)
    if(NT_DBUS_DAEMON_EXECUTABLE)
        target_compile_definitions(nt_dbus_tests PRIVATE NT_DBUS_DAEMON="${NT_DBUS_DAEMON_EXECUTABLE}")
    endif()
    if(NT_DBUS_SEND_EXECUTABLE)
        target_compile_definitions(nt_dbus_tests PRIVATE NT_DBUS_SEND="${NT_DBUS_SEND_EXECUTABLE}")
    endif()
    add_test(NAME nt_dbus_tests COMMAND nt_dbus_tests)
    nt_set_compile_options(nt_dbus_tests)

    # Nt Bluetooth against a fake BlueZ on a private bus (skipped without dbus-daemon).
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT NT_ANDROID)
        add_executable(nt_bluetooth_tests tests/test_bluetooth.cpp)
        target_link_libraries(nt_bluetooth_tests PRIVATE Nt::Bluetooth Nt::DBus Nt::Test)
        if(NT_DBUS_DAEMON_EXECUTABLE)
            target_compile_definitions(nt_bluetooth_tests PRIVATE NT_DBUS_DAEMON="${NT_DBUS_DAEMON_EXECUTABLE}")
        endif()
        add_test(NAME nt_bluetooth_tests COMMAND nt_bluetooth_tests)
        nt_set_compile_options(nt_bluetooth_tests)
    endif()

    # Nt Wayland Compositor against libwayland-client, with the xdg-shell client code that wayland-scanner
    # generates from wayland-protocols. Skipped when any of the three is missing.
    if(NT_HAVE_WAYLAND)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(NT_WL_CLIENT QUIET wayland-client)
            pkg_check_modules(NT_WL_PROTOCOLS QUIET wayland-protocols)
            pkg_check_modules(NT_WL_SCANNER QUIET wayland-scanner)
        endif()
        if(NT_WL_CLIENT_FOUND AND NT_WL_PROTOCOLS_FOUND AND NT_WL_SCANNER_FOUND)
            pkg_get_variable(NT_WL_PROTOCOLS_DIR wayland-protocols pkgdatadir)
            pkg_get_variable(NT_WL_SCANNER_EXECUTABLE wayland-scanner wayland_scanner)
            enable_language(C) # the generated protocol code is C
            set(_nt_xdg_xml ${NT_WL_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml)
            set(_nt_xdg_dir ${CMAKE_CURRENT_BINARY_DIR}/generated/wayland-test)
            file(MAKE_DIRECTORY ${_nt_xdg_dir})
            add_custom_command(
                OUTPUT ${_nt_xdg_dir}/xdg-shell-client-protocol.h ${_nt_xdg_dir}/xdg-shell-protocol.c
                COMMAND ${NT_WL_SCANNER_EXECUTABLE} client-header ${_nt_xdg_xml} ${_nt_xdg_dir}/xdg-shell-client-protocol.h
                COMMAND ${NT_WL_SCANNER_EXECUTABLE} private-code ${_nt_xdg_xml} ${_nt_xdg_dir}/xdg-shell-protocol.c
                DEPENDS ${_nt_xdg_xml}
                COMMENT "Generating the xdg-shell client code for the Wayland tests")
            # The generated C code in a library of its own, so that the C++ warning flags do not reach it.
            add_library(nt_xdg_shell_client STATIC ${_nt_xdg_dir}/xdg-shell-protocol.c)
            target_include_directories(nt_xdg_shell_client PUBLIC ${_nt_xdg_dir} ${NT_WL_CLIENT_INCLUDE_DIRS})
            target_link_libraries(nt_xdg_shell_client PUBLIC ${NT_WL_CLIENT_LIBRARIES})
            add_executable(nt_waylandcompositor_tests tests/test_waylandcompositor.cpp)
            target_link_libraries(nt_waylandcompositor_tests PRIVATE Nt::WaylandCompositor Nt::Test nt_xdg_shell_client)
            nt_enable_automoc(nt_waylandcompositor_tests)
            add_test(NAME nt_waylandcompositor_tests COMMAND nt_waylandcompositor_tests)
            set_tests_properties(nt_waylandcompositor_tests PROPERTIES TIMEOUT 120)
            nt_set_compile_options(nt_waylandcompositor_tests)
        else()
            message(STATUS "wayland-client, wayland-protocols or wayland-scanner not found: skipping the Wayland compositor tests")
        endif()
    endif()

    add_executable(nt_websockets_tests tests/test_websockets.cpp)
    target_link_libraries(nt_websockets_tests PRIVATE Nt::WebSockets)
    add_test(NAME nt_websockets_tests COMMAND nt_websockets_tests)
    nt_set_compile_options(nt_websockets_tests)

    add_executable(nt_httpserver_tests tests/test_httpserver.cpp)
    target_link_libraries(nt_httpserver_tests PRIVATE Nt::HttpServer)
    add_test(NAME nt_httpserver_tests COMMAND nt_httpserver_tests)
    nt_set_compile_options(nt_httpserver_tests)

    add_executable(nt_networkauth_tests tests/test_networkauth.cpp)
    target_link_libraries(nt_networkauth_tests PRIVATE Nt::NetworkAuth)
    add_test(NAME nt_networkauth_tests COMMAND nt_networkauth_tests)
    nt_set_compile_options(nt_networkauth_tests)

    # The TLS tests make their certificates with OpenSSL (tests/test_certificates.h).
    foreach(tls_test nt_websockets_tests nt_httpserver_tests)
        if(NT_HAVE_OPENSSL)
            target_include_directories(${tls_test} PRIVATE tests)
            target_link_libraries(${tls_test} PRIVATE OpenSSL::SSL OpenSSL::Crypto)
            target_compile_definitions(${tls_test} PRIVATE NT_TEST_TLS)
        endif()
    endforeach()

    add_executable(nt_variant_tests tests/test_variant.cpp)
    target_link_libraries(nt_variant_tests PRIVATE Nt::Core)
    add_test(NAME nt_variant_tests COMMAND nt_variant_tests)
    nt_set_compile_options(nt_variant_tests)

    # The GUI tests run on the offscreen platform, so they need no display. They reach the private
    # platform headers to play the window system.
    add_executable(nt_gui_tests tests/test_gui.cpp)
    target_include_directories(nt_gui_tests PRIVATE src/gui)
    target_link_libraries(nt_gui_tests PRIVATE Nt::Gui)
    if(NT_HAVE_ZLIB)
        target_compile_definitions(nt_gui_tests PRIVATE NT_HAVE_ZLIB)
    endif()
    if(NT_HAVE_JPEG)
        target_compile_definitions(nt_gui_tests PRIVATE NT_HAVE_JPEG)
    endif()
    add_test(NAME nt_gui_tests COMMAND nt_gui_tests)
    set_tests_properties(nt_gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    # The image file formats: each codec against files made by an independent encoder, and QImageReader/Writer.
    add_executable(nt_imageformats_tests
        tests/test_imageformats.cpp
        tests/imageformats/test_gif_ico.cpp
        tests/imageformats/test_simple.cpp
        tests/imageformats/test_tiff_icns.cpp
    )
    target_include_directories(nt_imageformats_tests PRIVATE src/gui tests/imageformats)
    target_link_libraries(nt_imageformats_tests PRIVATE Nt::Widgets)
    foreach(feature ZLIB JPEG WEBP)
        if(NT_HAVE_${feature})
            target_compile_definitions(nt_imageformats_tests PRIVATE NT_HAVE_${feature})
        endif()
    endforeach()
    add_test(NAME nt_imageformats_tests COMMAND nt_imageformats_tests)
    set_tests_properties(nt_imageformats_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_imageformats_tests)
    nt_set_compile_options(nt_gui_tests)

    # The ssd1322 platform, with the SPI and GPIO backends of Nt GPIO replaced by fakes.
    if(NT_HAVE_SSD1322)
        add_executable(nt_gui_ssd1322_tests tests/test_gui_ssd1322.cpp)
        target_include_directories(nt_gui_ssd1322_tests PRIVATE src/gui src/gpio)
        target_link_libraries(nt_gui_ssd1322_tests PRIVATE Nt::Gui Nt::Gpio)
        add_test(NAME nt_gui_ssd1322_tests COMMAND nt_gui_ssd1322_tests)
        nt_set_compile_options(nt_gui_ssd1322_tests)
    endif()

    # The linuxfb platform on a file in place of the framebuffer, with pipes in place of the input devices; and the
    # keymap, device options, pixel formats and KMS configuration that linuxfb and eglfs share.
    if(NT_HAVE_LINUXFB)
        add_executable(nt_gui_linuxfb_tests tests/test_gui_linuxfb.cpp)
        target_include_directories(nt_gui_linuxfb_tests PRIVATE src/gui)
        target_link_libraries(nt_gui_linuxfb_tests PRIVATE Nt::Gui)
        add_test(NAME nt_gui_linuxfb_tests COMMAND nt_gui_linuxfb_tests)
        nt_set_compile_options(nt_gui_linuxfb_tests)
    endif()

    # The wayland platform against Nt Wayland Compositor: the test is the compositor and runs itself again as the
    # client, so no display server is needed.
    if(NT_HAVE_WAYLAND_CLIENT AND NT_HAVE_WAYLAND)
        add_executable(nt_gui_wayland_tests tests/test_gui_wayland.cpp)
        target_link_libraries(nt_gui_wayland_tests PRIVATE Nt::Gui Nt::WaylandCompositor)
        add_test(NAME nt_gui_wayland_tests COMMAND nt_gui_wayland_tests)
        set_tests_properties(nt_gui_wayland_tests PROPERTIES TIMEOUT 120)
        nt_set_compile_options(nt_gui_wayland_tests)
    endif()

    # The widget tests run on the offscreen platform too, and play the window system with the private headers.
    # QSyntaxHighlighter, the block states and data it keeps, and QPlainTextEdit drawing its formats.
    add_executable(nt_syntaxhighlighter_tests tests/test_syntaxhighlighter.cpp)
    target_link_libraries(nt_syntaxhighlighter_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_syntaxhighlighter_tests COMMAND nt_syntaxhighlighter_tests)
    set_tests_properties(nt_syntaxhighlighter_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_syntaxhighlighter_tests)

    # Accessibility of the widgets, with an update handler in place of a platform bridge.
    add_executable(nt_accessibility_tests tests/test_accessibility.cpp)
    target_link_libraries(nt_accessibility_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_accessibility_tests COMMAND nt_accessibility_tests)
    set_tests_properties(nt_accessibility_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_accessibility_tests)
    if(TARGET NtDBus AND NOT WIN32 AND NOT NT_MACOS AND NOT NT_ANDROID AND NOT NT_WASM)
        # The AT-SPI2 bridge, on a private bus with stand-ins for the launcher and the registry of the desktop.
        add_executable(nt_accessibility_atspi_tests tests/test_accessibility_atspi.cpp)
        target_link_libraries(nt_accessibility_atspi_tests PRIVATE Nt::Widgets Nt::DBus Nt::Test)
        nt_enable_automoc(nt_accessibility_atspi_tests)
        if(NT_DBUS_DAEMON_EXECUTABLE)
            target_compile_definitions(nt_accessibility_atspi_tests
                                       PRIVATE NT_DBUS_DAEMON="${NT_DBUS_DAEMON_EXECUTABLE}")
        endif()
        add_test(NAME nt_accessibility_atspi_tests COMMAND nt_accessibility_atspi_tests)
        set_tests_properties(nt_accessibility_atspi_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_accessibility_atspi_tests)
    endif()

    add_executable(nt_widgets_tests tests/test_widgets.cpp)
    target_include_directories(nt_widgets_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_tests COMMAND nt_widgets_tests)
    set_tests_properties(nt_widgets_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_tests)

    # The mouse, keyboard and wheel functions of Nt Test (QTest::mouseClick() and friends) driving widgets on the
    # offscreen platform, through the public API only.
    # Graphics View: items, scene and view on the offscreen platform.
    add_executable(nt_graphicsview_tests tests/test_graphicsview.cpp)
    target_include_directories(nt_graphicsview_tests PRIVATE src/gui)
    target_link_libraries(nt_graphicsview_tests PRIVATE Nt::Test Nt::Widgets)
    nt_enable_automoc(nt_graphicsview_tests)
    add_test(NAME nt_graphicsview_tests COMMAND nt_graphicsview_tests)
    set_tests_properties(nt_graphicsview_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_graphicsview_tests)

    # The Nt GUI functions added for gva-widgets: fonts, scaled images, text outlines, the image reader, shortcuts.
    # More of Nt Widgets: the file system model, graphics layouts and transforms, and the smaller classes.
    add_executable(nt_widgets_more_tests tests/test_widgets_more.cpp)
    target_include_directories(nt_widgets_more_tests PRIVATE src/gui)
    target_link_libraries(nt_widgets_more_tests PRIVATE Nt::Widgets Nt::DBus Nt::Test)
    add_test(NAME nt_widgets_more_tests COMMAND nt_widgets_more_tests)
    set_tests_properties(nt_widgets_more_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_more_tests)
    nt_enable_automoc(nt_widgets_more_tests)

    # The NtAdwaita style: its colors and their contrast, the palette, densities and type.
    add_executable(nt_ntadwaita_tests tests/test_ntadwaita.cpp)
    target_include_directories(nt_ntadwaita_tests PRIVATE src/widgets src/gui)
    target_link_libraries(nt_ntadwaita_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_ntadwaita_tests COMMAND nt_ntadwaita_tests)
    set_tests_properties(nt_ntadwaita_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_ntadwaita_tests)

add_executable(nt_glassstyle_tests tests/test_glassstyle.cpp)
target_include_directories(nt_glassstyle_tests PRIVATE src/widgets src/gui)
target_link_libraries(nt_glassstyle_tests PRIVATE Nt::Widgets)
add_test(NAME nt_glassstyle_tests COMMAND nt_glassstyle_tests)
set_tests_properties(nt_glassstyle_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
nt_set_compile_options(nt_glassstyle_tests)

    # The Fluent style (windows11): its colors and their contrast, the palette, sizes, and the controls it draws.
    add_executable(nt_fluent_tests tests/test_fluent.cpp)
    target_include_directories(nt_fluent_tests PRIVATE src/widgets src/gui)
    target_link_libraries(nt_fluent_tests PRIVATE Nt::Widgets Nt::Test)
    add_test(NAME nt_fluent_tests COMMAND nt_fluent_tests)
    set_tests_properties(nt_fluent_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_fluent_tests)

    # The zephyr platform's pixel formats, composing, touches and keys, which need no Zephyr.
    add_executable(nt_zephyr_display_tests tests/test_zephyr_display.cpp)
    target_include_directories(nt_zephyr_display_tests PRIVATE src/gui)
    target_link_libraries(nt_zephyr_display_tests PRIVATE Nt::Gui)
    add_test(NAME nt_zephyr_display_tests COMMAND nt_zephyr_display_tests)
    nt_set_compile_options(nt_zephyr_display_tests)

    # QMaterialStyle: the HCT color space, the color roles, sizes and drawing.
    add_executable(nt_material_tests tests/test_material.cpp)
    target_include_directories(nt_material_tests PRIVATE src/widgets src/gui)
    target_link_libraries(nt_material_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_material_tests COMMAND nt_material_tests)
    set_tests_properties(nt_material_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    # The same, at a device pixel ratio of 2, for what a phone's screen shows differently.
    add_test(NAME nt_material_hidpi_tests COMMAND nt_material_tests hidpi)
    set_tests_properties(nt_material_hidpi_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=2")
    nt_set_compile_options(nt_material_tests)

    if(TARGET NtIcons)
        add_executable(nt_icons_tests tests/test_icons.cpp)
        target_link_libraries(nt_icons_tests PRIVATE Nt::Icons)
        add_test(NAME nt_icons_tests COMMAND nt_icons_tests)
        set_tests_properties(nt_icons_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_icons_tests)
    endif()
    if(TARGET NtFontAwesome)
        add_executable(nt_fontawesome_tests tests/test_fontawesome.cpp)
        target_link_libraries(nt_fontawesome_tests PRIVATE Nt::FontAwesome)
        add_test(NAME nt_fontawesome_tests COMMAND nt_fontawesome_tests)
        set_tests_properties(nt_fontawesome_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_fontawesome_tests)
    endif()
    if(TARGET NtIconPacks)
        add_executable(nt_iconpacks_tests tests/test_iconpacks.cpp)
        target_link_libraries(nt_iconpacks_tests PRIVATE Nt::IconPacks)
        add_test(NAME nt_iconpacks_tests COMMAND nt_iconpacks_tests)
        set_tests_properties(nt_iconpacks_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_iconpacks_tests)
    endif()
    if(TARGET NtBrandIcons)
        add_executable(nt_brandicons_tests tests/test_brandicons.cpp)
        target_link_libraries(nt_brandicons_tests PRIVATE Nt::BrandIcons)
        add_test(NAME nt_brandicons_tests COMMAND nt_brandicons_tests)
        set_tests_properties(nt_brandicons_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_brandicons_tests)
    endif()

    # Touch input: QTouchEvent sequences for windows and widgets, and the first finger as the mouse.
    if(TARGET NtMaterialSymbols)
        add_executable(nt_materialsymbols_tests tests/test_materialsymbols.cpp)
        target_link_libraries(nt_materialsymbols_tests PRIVATE Nt::MaterialSymbols)
        add_test(NAME nt_materialsymbols_tests COMMAND nt_materialsymbols_tests)
        set_tests_properties(nt_materialsymbols_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_materialsymbols_tests)
    endif()

    add_executable(nt_touch_tests tests/test_touch.cpp)
    target_include_directories(nt_touch_tests PRIVATE src/gui)
    target_link_libraries(nt_touch_tests PRIVATE Nt::Widgets Nt::Test)
    add_test(NAME nt_touch_tests COMMAND nt_touch_tests)
    set_tests_properties(nt_touch_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_touch_tests)

    # The Qt APIs that the ldm programs needed: widgets, item views, icons, context menus, keys and more.
    # A custom widget plugin of Designer, built as a module. The programs that load it export their symbols (the
    # libraries are static), as for the plugin test above.
    nt_wrap_cpp(designer_plugin_moc tests/plugins/designerplugin.h)
    add_library(nt_test_designerplugin MODULE ${designer_plugin_moc})
    target_include_directories(nt_test_designerplugin PRIVATE tests/plugins ${CMAKE_CURRENT_SOURCE_DIR}/include
        $<TARGET_PROPERTY:NtCore,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(nt_test_designerplugin PRIVATE $<TARGET_PROPERTY:NtCore,INTERFACE_COMPILE_DEFINITIONS>)
    set_target_properties(nt_test_designerplugin PROPERTIES PREFIX "lib" SUFFIX ".so"
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test_designer_plugins)

    add_executable(nt_uitools_tests tests/test_uitools.cpp)
    target_include_directories(nt_uitools_tests PRIVATE src/uitools)
    target_compile_definitions(nt_uitools_tests PRIVATE NT_UI_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/ui")
    target_link_libraries(nt_uitools_tests PRIVATE Nt::UiTools)
    set_target_properties(nt_uitools_tests PROPERTIES ENABLE_EXPORTS ON)
    target_compile_definitions(nt_uitools_tests PRIVATE
        NT_TEST_DESIGNER_PLUGIN_DIR="${CMAKE_CURRENT_BINARY_DIR}/test_designer_plugins")
    add_dependencies(nt_uitools_tests nt_test_designerplugin)
    add_test(NAME nt_uitools_tests COMMAND nt_uitools_tests)
    set_tests_properties(nt_uitools_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_uitools_tests)
    nt_enable_automoc(nt_uitools_tests)

    add_executable(nt_designer_tests tests/test_designer.cpp)
    target_include_directories(nt_designer_tests PRIVATE src/designer src/uitools)
    target_compile_definitions(nt_designer_tests PRIVATE NT_UI_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/ui")
    target_link_libraries(nt_designer_tests PRIVATE Nt::Designer Nt::Test)
    set_target_properties(nt_designer_tests PROPERTIES ENABLE_EXPORTS ON)
    target_compile_definitions(nt_designer_tests PRIVATE
        NT_TEST_DESIGNER_PLUGIN_DIR="${CMAKE_CURRENT_BINARY_DIR}/test_designer_plugins")
    add_dependencies(nt_designer_tests nt_test_designerplugin)
    add_test(NAME nt_designer_tests COMMAND nt_designer_tests)
    set_tests_properties(nt_designer_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_designer_tests)

    add_executable(nt_designer_app_tests tests/test_designer_app.cpp ${NT_DESIGNER_APP_SOURCES})
    target_include_directories(nt_designer_app_tests PRIVATE src/designer src/uitools tools/ntdesigner)
    target_link_libraries(nt_designer_app_tests PRIVATE Nt::Designer)
    target_compile_definitions(nt_designer_app_tests PRIVATE NT_FONT_FILE="${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/NtIcons.ttf")
    add_test(NAME nt_designer_app_tests COMMAND nt_designer_app_tests)
    set_tests_properties(nt_designer_app_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_designer_app_tests)
    nt_enable_automoc(nt_designer_app_tests)

    if(TARGET ntuic)
        nt_wrap_ui(NT_UIC_TEST_HEADERS tests/ui/dialog.ui tests/ui/mainwindow.ui)
        add_executable(nt_uic_tests tests/test_uic.cpp ${NT_UIC_TEST_HEADERS})
        target_include_directories(nt_uic_tests PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" tests/ui)
        target_compile_definitions(nt_uic_tests PRIVATE NT_UI_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/ui")
        target_link_libraries(nt_uic_tests PRIVATE Nt::UiTools)
        add_test(NAME nt_uic_tests COMMAND nt_uic_tests)
        set_tests_properties(nt_uic_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_uic_tests)
    endif()
    add_executable(nt_widgets_properties_tests tests/test_widgets_properties.cpp)
    target_link_libraries(nt_widgets_properties_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_properties_tests COMMAND nt_widgets_properties_tests)
    set_tests_properties(nt_widgets_properties_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_properties_tests)
    nt_enable_automoc(nt_widgets_properties_tests)
    add_executable(nt_ldm_gaps_tests tests/test_ldm_gaps.cpp)
    target_include_directories(nt_ldm_gaps_tests PRIVATE src/gui)
    target_link_libraries(nt_ldm_gaps_tests PRIVATE Nt::Widgets Nt::Network Nt::Svg Nt::Test Nt::WebSockets)
    add_test(NAME nt_ldm_gaps_tests COMMAND nt_ldm_gaps_tests)
    set_tests_properties(nt_ldm_gaps_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_ldm_gaps_tests)
    nt_enable_automoc(nt_ldm_gaps_tests)

    # QPageSize, QPageLayout and QPdfWriter; the PDF is rendered with poppler's pdftoppm where it is installed.
    add_executable(nt_pdfwriter_tests tests/test_pdfwriter.cpp)
    target_link_libraries(nt_pdfwriter_tests PRIVATE Nt::Gui)
    if(NT_HAVE_ZLIB)
        target_compile_definitions(nt_pdfwriter_tests PRIVATE NT_HAVE_ZLIB)
        target_link_libraries(nt_pdfwriter_tests PRIVATE ZLIB::ZLIB)
    endif()
    add_test(NAME nt_pdfwriter_tests COMMAND nt_pdfwriter_tests)
    set_tests_properties(nt_pdfwriter_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_pdfwriter_tests)

    add_executable(nt_gui_additions_tests tests/test_gui_additions.cpp)
    target_include_directories(nt_gui_additions_tests PRIVATE src/gui)
    target_link_libraries(nt_gui_additions_tests PRIVATE Nt::Test Nt::Gui)
    nt_enable_automoc(nt_gui_additions_tests)
    add_test(NAME nt_gui_additions_tests COMMAND nt_gui_additions_tests)
    set_tests_properties(nt_gui_additions_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_gui_additions_tests)

    add_executable(nt_gui_depth_tests tests/test_gui_depth.cpp)
    target_include_directories(nt_gui_depth_tests PRIVATE src/gui)
    target_link_libraries(nt_gui_depth_tests PRIVATE Nt::Test Nt::Gui)
    nt_enable_automoc(nt_gui_depth_tests)
    add_test(NAME nt_gui_depth_tests COMMAND nt_gui_depth_tests)
    set_tests_properties(nt_gui_depth_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_gui_depth_tests)

    add_executable(nt_textshaping_tests tests/test_textshaping.cpp)
    target_include_directories(nt_textshaping_tests PRIVATE src/gui)
    target_link_libraries(nt_textshaping_tests PRIVATE Nt::Test Nt::Gui)
    nt_enable_automoc(nt_textshaping_tests)
    add_test(NAME nt_textshaping_tests COMMAND nt_textshaping_tests)
    set_tests_properties(nt_textshaping_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_textshaping_tests)

    add_executable(nt_test_widgets_tests tests/test_qtest_widgets.cpp)
    target_link_libraries(nt_test_widgets_tests PRIVATE Nt::Test Nt::Widgets)
    nt_enable_automoc(nt_test_widgets_tests)
    add_test(NAME nt_test_widgets_tests COMMAND nt_test_widgets_tests)
    set_tests_properties(nt_test_widgets_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_test_widgets_tests)

    # The controls (radio buttons, line edits, sliders, spin boxes, combo boxes, tabs) on the offscreen platform.
    add_executable(nt_widgets_itemviews_tests tests/test_widgets_itemviews.cpp)
    target_include_directories(nt_widgets_itemviews_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_itemviews_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_itemviews_tests COMMAND nt_widgets_itemviews_tests)
    set_tests_properties(nt_widgets_itemviews_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_itemviews_tests)

    # The rich text classes of Nt GUI: formats, QTextLayout and QTextDocument with its HTML.
    add_executable(nt_richtext_tests tests/test_richtext.cpp)
    target_link_libraries(nt_richtext_tests PRIVATE Nt::Gui)
    nt_add_resources(nt_richtext_tests richtextimages PREFIX /images BASE tests/resources FILES
                     tests/resources/red-4x3.png)
    add_test(NAME nt_richtext_tests COMMAND nt_richtext_tests)
    set_tests_properties(nt_richtext_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_richtext_tests)

    # Editing rich text: QTextCursor on a document, fragments, lists, table cells, undo and redo, find().
    add_executable(nt_richtext_editing_tests tests/test_richtext_editing.cpp)
    target_link_libraries(nt_richtext_editing_tests PRIVATE Nt::Gui Nt::Test)
    add_test(NAME nt_richtext_editing_tests COMMAND nt_richtext_editing_tests)
    set_tests_properties(nt_richtext_editing_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_richtext_editing_tests)

    # Markdown in QTextDocument: code languages, references, and the Mermaid diagrams it draws.
    add_executable(nt_markdown_tests tests/test_markdown.cpp)
    target_include_directories(nt_markdown_tests PRIVATE src/gui)
    target_link_libraries(nt_markdown_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_markdown_tests COMMAND nt_markdown_tests)
    set_tests_properties(nt_markdown_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_markdown_tests)

    # Rich text in the widgets: QLabel, QTextEdit and the links of QTextBrowser.
    add_executable(nt_widgets_richtext_tests tests/test_widgets_richtext.cpp)
    target_include_directories(nt_widgets_richtext_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_richtext_tests PRIVATE Nt::Widgets)
    nt_add_resources(nt_widgets_richtext_tests richtextimages PREFIX /images BASE tests/resources FILES
                     tests/resources/red-4x3.png)
    add_test(NAME nt_widgets_richtext_tests COMMAND nt_widgets_richtext_tests)
    set_tests_properties(nt_widgets_richtext_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_richtext_tests)

    add_executable(nt_widgets_controls_tests tests/test_widgets_controls.cpp)
    target_include_directories(nt_widgets_controls_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_controls_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_controls_tests COMMAND nt_widgets_controls_tests)
    set_tests_properties(nt_widgets_controls_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_controls_tests)

    # The main window, tool bars, dock widgets and size grips on the offscreen platform.
    add_executable(nt_widgets_mainwindow_tests tests/test_widgets_mainwindow.cpp)
    target_include_directories(nt_widgets_mainwindow_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_mainwindow_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_mainwindow_tests COMMAND nt_widgets_mainwindow_tests)
    set_tests_properties(nt_widgets_mainwindow_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_mainwindow_tests)

    # Child windows and QWidget::createWindowContainer() on the offscreen platform.
    add_executable(nt_window_container_tests tests/test_window_container.cpp)
    target_include_directories(nt_window_container_tests PRIVATE src/gui)
    target_link_libraries(nt_window_container_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_window_container_tests COMMAND nt_window_container_tests)
    set_tests_properties(nt_window_container_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_window_container_tests)

    # Windows with a parent, modality and dialogs on the offscreen platform.
    add_executable(nt_widgets_dialogs_tests tests/test_widgets_dialogs.cpp)
    target_include_directories(nt_widgets_dialogs_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_dialogs_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_dialogs_tests COMMAND nt_widgets_dialogs_tests)
    set_tests_properties(nt_widgets_dialogs_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_dialogs_tests)

    # The base classes of the input widgets and button groups on the offscreen platform.
    add_executable(nt_widgets_input_tests tests/test_widgets_input.cpp)
    target_include_directories(nt_widgets_input_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_input_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_input_tests COMMAND nt_widgets_input_tests)
    set_tests_properties(nt_widgets_input_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_input_tests)

    # Nt Virtual Keyboard: its input context, its Korean composer and its keys, pressed by touch, on the offscreen
    # platform.
    if(TARGET NtVirtualKeyboard)
        add_executable(nt_virtualkeyboard_tests tests/test_virtualkeyboard.cpp)
        target_include_directories(nt_virtualkeyboard_tests PRIVATE src/gui src/widgets src/virtualkeyboard)
        target_link_libraries(nt_virtualkeyboard_tests PRIVATE Nt::Widgets Nt::VirtualKeyboard)
        add_test(NAME nt_virtualkeyboard_tests COMMAND nt_virtualkeyboard_tests)
        set_tests_properties(nt_virtualkeyboard_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_virtualkeyboard_tests)
    endif()

    # Frames, scroll bars, scroll areas and tables on the offscreen platform.
    add_executable(nt_widgets_scroll_tests tests/test_widgets_scroll.cpp)
    target_include_directories(nt_widgets_scroll_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_scroll_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_scroll_tests COMMAND nt_widgets_scroll_tests)
    set_tests_properties(nt_widgets_scroll_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_scroll_tests)

    add_executable(nt_widgets_menu_tests tests/test_widgets_menu.cpp)
    target_include_directories(nt_widgets_menu_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_widgets_menu_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_widgets_menu_tests COMMAND nt_widgets_menu_tests)
    set_tests_properties(nt_widgets_menu_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_widgets_menu_tests)

    # Drawing at a device pixel ratio of 2, on the offscreen platform.
    add_executable(nt_gui_scale_tests tests/test_gui_scale.cpp)
    target_include_directories(nt_gui_scale_tests PRIVATE src/gui src/widgets)
    target_link_libraries(nt_gui_scale_tests PRIVATE Nt::Widgets)
    add_test(NAME nt_gui_scale_tests COMMAND nt_gui_scale_tests)
    set_tests_properties(nt_gui_scale_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_gui_scale_tests)

    # 3D math: QVector2D/3D/4D, QQuaternion and QMatrix4x4.
    add_executable(nt_math3d_tests tests/test_math3d.cpp)
    target_link_libraries(nt_math3d_tests PRIVATE Nt::Gui)
    add_test(NAME nt_math3d_tests COMMAND nt_math3d_tests)
    nt_set_compile_options(nt_math3d_tests)

    # Vector drawing: QTransform, QPainterPath, gradients, pens, and QPainter drawing them, through pixels.
    add_executable(nt_painter_tests tests/test_painter.cpp)
    target_link_libraries(nt_painter_tests PRIVATE Nt::Svg)
    add_test(NAME nt_painter_tests COMMAND nt_painter_tests)
    set_tests_properties(nt_painter_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_painter_tests)

    # Nt OpenGL: contexts, framebuffer objects, QPainter through OpenGL against the raster engine, and QOpenGLWindow,
    # on the offscreen platform. The tests report a skip where there is no OpenGL.
    add_executable(nt_opengl_tests tests/test_opengl.cpp)
    target_link_libraries(nt_opengl_tests PRIVATE Nt::OpenGL)
    add_test(NAME nt_opengl_tests COMMAND nt_opengl_tests)
    set_tests_properties(nt_opengl_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_opengl_tests)

    # Nt OpenGL Widgets: QOpenGLWidget on the offscreen platform, skipped where there is no OpenGL.
    add_executable(nt_openglwidgets_tests tests/test_openglwidgets.cpp)
    target_link_libraries(nt_openglwidgets_tests PRIVATE Nt::OpenGLWidgets)
    add_test(NAME nt_openglwidgets_tests COMMAND nt_openglwidgets_tests)
    set_tests_properties(nt_openglwidgets_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_openglwidgets_tests)

    # QRhi and QShader in Nt GUI: the shader container, the checks that all backends share, and the Null backend.
    add_executable(nt_rhi_tests tests/test_rhi.cpp)
    target_link_libraries(nt_rhi_tests PRIVATE Nt::Gui)
    add_test(NAME nt_rhi_tests COMMAND nt_rhi_tests)
    set_tests_properties(nt_rhi_tests PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;NT_NTSB=$<TARGET_FILE:ntsb>;NT_SHADER_DIR=${CMAKE_CURRENT_SOURCE_DIR}/tests/vulkan/shaders")
    nt_set_compile_options(nt_rhi_tests)

    # The OpenGLES2 backend of QRhi and its swap chain, on OpenGL ES and desktop OpenGL through EGL (Mesa's llvmpipe, in
    # software, works); what it does to GLSL is checked without OpenGL, and the rest is skipped where there is none.
    add_executable(nt_rhi_gles2_tests tests/test_rhi_gles2.cpp)
    target_include_directories(nt_rhi_gles2_tests PRIVATE src/gui/rhi)
    target_link_libraries(nt_rhi_gles2_tests PRIVATE Nt::Gui)
    add_test(NAME nt_rhi_gles2_tests COMMAND nt_rhi_gles2_tests)
    set_tests_properties(nt_rhi_gles2_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_rhi_gles2_tests)

    # Vulkan in Nt GUI: the instance and its functions, a device, QVulkanWindow without a surface, and a triangle
    # traced with VK_KHR_ray_tracing_pipeline into an image, headless, on the offscreen platform. The tests report a skip
    # where there is no Vulkan loader, and the ray tracing part where no device traces rays (Mesa's lavapipe does).
    if(NT_HAVE_VULKAN)
        add_executable(nt_vulkan_tests tests/test_vulkan.cpp)
        nt_add_resources(nt_vulkan_tests shaders PREFIX /shaders BASE tests/vulkan/shaders FILES
            tests/vulkan/shaders/rtriangle.rgen.spv
            tests/vulkan/shaders/rtriangle.rmiss.spv
            tests/vulkan/shaders/rtriangle.rchit.spv)
        target_link_libraries(nt_vulkan_tests PRIVATE Nt::Gui)
        add_test(NAME nt_vulkan_tests COMMAND nt_vulkan_tests)
        set_tests_properties(nt_vulkan_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_vulkan_tests)
    endif()

    # The Vulkan backend of QRhi, on the first Vulkan device (Mesa's lavapipe, in software, works); skipped without one.
    if(NT_HAVE_VULKAN)
        add_executable(nt_rhi_vulkan_tests tests/test_rhi_vulkan.cpp)
        nt_add_resources(nt_rhi_vulkan_tests rhishaders PREFIX /shaders BASE tests/vulkan/shaders FILES
            tests/vulkan/shaders/rhi_tri.vert.spv
            tests/vulkan/shaders/rhi_tri.frag.spv
            tests/vulkan/shaders/rhi_fill.comp.spv)
        target_link_libraries(nt_rhi_vulkan_tests PRIVATE Nt::Gui)
        add_test(NAME nt_rhi_vulkan_tests COMMAND nt_rhi_vulkan_tests)
        set_tests_properties(nt_rhi_vulkan_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_rhi_vulkan_tests)
    endif()

    # The module headers include those of the modules they build on.
    add_executable(nt_umbrella_headers_tests tests/test_umbrella_headers.cpp)
    target_link_libraries(nt_umbrella_headers_tests PRIVATE Nt::SvgWidgets Nt::Network)
    add_test(NAME nt_umbrella_headers_tests COMMAND nt_umbrella_headers_tests)
    nt_set_compile_options(nt_umbrella_headers_tests)

    # Nt SVG: the reader, the rasterizer, the generator and the widget, on the offscreen platform.
    add_executable(nt_svg_tests tests/test_svg.cpp)
    target_include_directories(nt_svg_tests PRIVATE src/svg src/gui)
    target_link_libraries(nt_svg_tests PRIVATE Nt::SvgWidgets)
    add_test(NAME nt_svg_tests COMMAND nt_svg_tests)
    set_tests_properties(nt_svg_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_svg_tests)

    # Nt PDF: the lexer, filters and ciphers, documents written by the test and by QPdfWriter, the models and QPdfView.
    add_executable(nt_pdf_tests tests/test_pdf.cpp)
    target_include_directories(nt_pdf_tests PRIVATE src/pdf src/gui)
    target_link_libraries(nt_pdf_tests PRIVATE Nt::PdfWidgets)
    if(NT_HAVE_ZLIB)
        target_compile_definitions(nt_pdf_tests PRIVATE NT_HAVE_ZLIB)
        target_link_libraries(nt_pdf_tests PRIVATE ZLIB::ZLIB)
    endif()
    if(NT_HAVE_FREETYPE)
        target_compile_definitions(nt_pdf_tests PRIVATE NT_HAVE_FREETYPE)
    endif()
    add_test(NAME nt_pdf_tests COMMAND nt_pdf_tests)
    set_tests_properties(nt_pdf_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_pdf_tests)

    # Nt Print Support: QPrinter to PDF, preview pages, and CUPS through stand-ins for lpstat, lpoptions and lp.
    if(TARGET NtPrintSupport)
        add_executable(nt_printsupport_tests tests/test_printsupport.cpp)
        target_include_directories(nt_printsupport_tests PRIVATE src/printsupport src/gui)
        target_link_libraries(nt_printsupport_tests PRIVATE Nt::PrintSupport)
        add_test(NAME nt_printsupport_tests COMMAND nt_printsupport_tests)
        set_tests_properties(nt_printsupport_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_printsupport_tests)
    endif()

    # Nt Charts: the model, axes and ticks, drawing through pixels, the mouse and zooming, offscreen.
    add_executable(nt_charts_tests tests/test_charts.cpp)
    target_include_directories(nt_charts_tests PRIVATE src/charts src/gui)
    target_link_libraries(nt_charts_tests PRIVATE Nt::Charts)
    add_test(NAME nt_charts_tests COMMAND nt_charts_tests)
    set_tests_properties(nt_charts_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_charts_tests)

    # Nt Qml: the JavaScript language, its library, QJSValue and QObjects in scripts.
    add_executable(nt_jsengine_tests tests/test_jsengine.cpp tests/jsengine_classes.h)
    target_link_libraries(nt_jsengine_tests PRIVATE Nt::Qml)
    nt_enable_automoc(nt_jsengine_tests)
    add_test(NAME nt_jsengine_tests COMMAND nt_jsengine_tests)
    nt_set_compile_options(nt_jsengine_tests)

    # Nt Remote Objects: replicas generated by ntrepc from tests/remoteobjects/lamp.rep, dynamic replicas, the
    # registry, TCP, local sockets and devices of the test's own.
    if(TARGET NtRemoteObjects AND TARGET ntrepc)
        add_executable(nt_remoteobjects_tests tests/test_remoteobjects.cpp tests/remoteobjects_classes.h)
        nt_add_repc_merged(nt_remoteobjects_tests tests/remoteobjects/lamp.rep)
        target_link_libraries(nt_remoteobjects_tests PRIVATE Nt::RemoteObjects)
        nt_enable_automoc(nt_remoteobjects_tests)
        add_test(NAME nt_remoteobjects_tests COMMAND nt_remoteobjects_tests)
        nt_set_compile_options(nt_remoteobjects_tests)
    endif()

    # Nt State Machine: states, transitions, history, errors, properties and animations.
    if(TARGET NtStateMachine)
        add_executable(nt_statemachine_tests tests/test_statemachine.cpp tests/statemachine_classes.h)
        target_link_libraries(nt_statemachine_tests PRIVATE Nt::StateMachine)
        nt_enable_automoc(nt_statemachine_tests)
        add_test(NAME nt_statemachine_tests COMMAND nt_statemachine_tests)
        nt_set_compile_options(nt_statemachine_tests)

        # Nt SCXML: documents read at run time, with the null and ECMAScript data models.
        add_executable(nt_scxml_tests tests/test_scxml.cpp tests/statemachine_classes.h)
        target_link_libraries(nt_scxml_tests PRIVATE Nt::Scxml)
        nt_enable_automoc(nt_scxml_tests)
        add_test(NAME nt_scxml_tests COMMAND nt_scxml_tests)
        nt_set_compile_options(nt_scxml_tests)
    endif()

    # The QML engine: documents, bindings, components, modules and the QtQml types.
    add_executable(nt_qml_tests tests/test_qml.cpp tests/qml_classes.h)
    target_link_libraries(nt_qml_tests PRIVATE Nt::Qml)
    nt_enable_automoc(nt_qml_tests)
    add_test(NAME nt_qml_tests COMMAND nt_qml_tests)
    nt_set_compile_options(nt_qml_tests)

    # The QML classes for C++: QQmlPropertyMap, QQmlListReference, QQmlExpression, QQmlScriptString and
    # QJSPrimitiveValue.
    add_executable(nt_qml_cpp_tests tests/test_qml_cpp.cpp tests/qml_cpp_classes.h)
    target_link_libraries(nt_qml_cpp_tests PRIVATE Nt::Qml)
    nt_enable_automoc(nt_qml_cpp_tests)
    add_test(NAME nt_qml_cpp_tests COMMAND nt_qml_cpp_tests)
    nt_set_compile_options(nt_qml_cpp_tests)

    # Qml Network: XMLHttpRequest against a server on 127.0.0.1, the network access manager factory and
    # NetworkInformation.
    add_executable(nt_qmlnetwork_tests tests/test_qml_network.cpp)
    target_link_libraries(nt_qmlnetwork_tests PRIVATE Nt::Qml)
    add_test(NAME nt_qmlnetwork_tests COMMAND nt_qmlnetwork_tests)
    nt_set_compile_options(nt_qmlnetwork_tests)

    # Nt WebChannel: the protocol with a client in C++, qwebchannel.js in QJSEngine, and the QtWebChannel module.
    if(TARGET NtWebChannelQuick)
        add_executable(nt_webchannel_tests tests/test_webchannel.cpp)
        target_link_libraries(nt_webchannel_tests PRIVATE Nt::WebChannelQuick)
        nt_enable_automoc(nt_webchannel_tests)
        add_test(NAME nt_webchannel_tests COMMAND nt_webchannel_tests)
        nt_set_compile_options(nt_webchannel_tests)
    endif()

    # Nt CoAP: the wire format, and the client against a CoAP server written in the test, on 127.0.0.1.
    if(TARGET NtCoap)
        add_executable(nt_coap_tests tests/test_coap.cpp)
        target_link_libraries(nt_coap_tests PRIVATE Nt::Coap)
        target_include_directories(nt_coap_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/coap)
        add_test(NAME nt_coap_tests COMMAND nt_coap_tests)
        nt_set_compile_options(nt_coap_tests)
    endif()

    # Nt Yang: parsing, checking and converting. Nt Restconf and Nt Netconf: the clients against servers written in the
    # tests, on 127.0.0.1; nt_netconf_tests also stands in for ssh.
    if(TARGET NtRestconf)
        add_executable(nt_yang_tests tests/test_yang.cpp)
        target_link_libraries(nt_yang_tests PRIVATE Nt::Yang)
        target_compile_definitions(nt_yang_tests
            PRIVATE NT_YANG_MODULES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/third_party/yang")
        add_executable(nt_restconf_tests tests/test_restconf.cpp)
        target_link_libraries(nt_restconf_tests PRIVATE Nt::Restconf)
        target_include_directories(nt_restconf_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/restconf)
        add_executable(nt_netconf_tests tests/test_netconf.cpp)
        target_link_libraries(nt_netconf_tests PRIVATE Nt::Netconf)
        target_include_directories(nt_netconf_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/netconf)
        foreach(test nt_yang_tests nt_restconf_tests nt_netconf_tests)
            nt_set_compile_options(${test})
        endforeach()
        add_test(NAME nt_restconf_tests COMMAND nt_restconf_tests)
        add_test(NAME nt_netconf_tests COMMAND nt_netconf_tests)
        # Loading every module of third_party/yang is slow with sanitizers, so it runs in parts.
        add_test(NAME nt_yang_tests COMMAND nt_yang_tests basic)
        foreach(part RANGE 3)
            add_test(NAME nt_yang_tests_modules_${part} COMMAND nt_yang_tests modules ${part} 4)
        endforeach()
        foreach(test nt_restconf_tests nt_netconf_tests)
            if(NT_HAVE_OPENSSL) # for the certificates of tests/test_certificates.h
                target_include_directories(${test} PRIVATE tests)
                target_link_libraries(${test} PRIVATE OpenSSL::SSL OpenSSL::Crypto)
                target_compile_definitions(${test} PRIVATE NT_TEST_TLS)
            endif()
        endforeach()
    endif()

    # Nt TaskTree: recipes, policies, loops, conditions, storages, the ready-made tasks and the runners.
    if(TARGET NtTaskTree)
        add_executable(nt_tasktree_tests tests/test_tasktree.cpp)
        target_link_libraries(nt_tasktree_tests PRIVATE Nt::TaskTree)
        add_test(NAME nt_tasktree_tests COMMAND nt_tasktree_tests)
        nt_set_compile_options(nt_tasktree_tests)
        nt_enable_automoc(nt_tasktree_tests)
    endif()

    # Nt FM: patches, the synthesiser rendered offline, the real-time command path and a fake output.
    add_executable(nt_fm_tests tests/test_fm.cpp)
    target_include_directories(nt_fm_tests PRIVATE src/fm)
    target_link_libraries(nt_fm_tests PRIVATE Nt::FM)
    if(NT_HAVE_ZLIB)
        target_compile_definitions(nt_fm_tests PRIVATE NT_HAVE_ZLIB)
        target_link_libraries(nt_fm_tests PRIVATE ZLIB::ZLIB)
    endif()
    add_test(NAME nt_fm_tests COMMAND nt_fm_tests)

    # Nt Quick: items, the QtQuick types, input and drawing, on the offscreen platform.
    # Accessibility of Quick items and controls, with an update handler in place of a platform bridge.
    add_executable(nt_accessibility_quick_tests tests/test_accessibility_quick.cpp)
    target_link_libraries(nt_accessibility_quick_tests PRIVATE Nt::Quick)
    add_test(NAME nt_accessibility_quick_tests COMMAND nt_accessibility_quick_tests)
    set_tests_properties(nt_accessibility_quick_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_accessibility_quick_tests)

    add_executable(nt_quick_tests tests/test_quick.cpp)
    target_link_libraries(nt_quick_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_tests COMMAND nt_quick_tests)
    nt_set_compile_options(nt_quick_tests)

    # RotationAnimation, SmoothedAnimation, SpringAnimation, FrameAnimation, FontMetrics, TextMetrics, FontLoader and
    # SystemPalette.
    add_executable(nt_quick_small_tests tests/test_quick_small.cpp)
    target_link_libraries(nt_quick_small_tests PRIVATE Nt::Quick Nt::Test)
    target_compile_definitions(nt_quick_small_tests PRIVATE NT_TEST_FONT="${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/NtIcons.ttf")
    add_test(NAME nt_quick_small_tests COMMAND nt_quick_small_tests)
    nt_set_compile_options(nt_quick_small_tests)

    # Nt Quick on the GPU: QRhi on OpenGL ES or OpenGL, with Mesa in CI; skipped where there is no OpenGL.
    add_executable(nt_quick_rhi_tests tests/test_quick_rhi.cpp)
    target_include_directories(nt_quick_rhi_tests PRIVATE src/quick src/qml src/gui)
    target_link_libraries(nt_quick_rhi_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_rhi_tests COMMAND nt_quick_rhi_tests)
    set_tests_properties(nt_quick_rhi_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_quick_rhi_tests)

    # Qt Quick Layouts.
    add_executable(nt_quick_layouts_tests tests/test_quick_layouts.cpp)
    target_link_libraries(nt_quick_layouts_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_layouts_tests COMMAND nt_quick_layouts_tests)
    nt_set_compile_options(nt_quick_layouts_tests)

    # Flickable, ListView, GridView and ListModel.
    add_executable(nt_quick_views_tests tests/test_quick_views.cpp)
    target_include_directories(nt_quick_views_tests PRIVATE src/gui src/quick)
    target_link_libraries(nt_quick_views_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_views_tests COMMAND nt_quick_views_tests)
    nt_set_compile_options(nt_quick_views_tests)

    # The pointer handlers of QtQuick: TapHandler, DragHandler, HoverHandler, WheelHandler, PinchHandler.
    add_executable(nt_quick_handlers_tests tests/test_quick_handlers.cpp)
    target_link_libraries(nt_quick_handlers_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_handlers_tests COMMAND nt_quick_handlers_tests)
    nt_set_compile_options(nt_quick_handlers_tests)

    # BorderImage, AnimatedImage, PathView, Shortcut, Flipable and Item.transform.
    add_executable(nt_quick_types2_tests tests/test_quick_types2.cpp)
    target_link_libraries(nt_quick_types2_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_types2_tests COMMAND nt_quick_types2_tests)
    nt_set_compile_options(nt_quick_types2_tests)
    # TableView, TreeView, the header views and the table and tree delegates.
    add_executable(nt_quick_tableview_tests tests/test_quick_tableview.cpp)
    target_link_libraries(nt_quick_tableview_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_tableview_tests COMMAND nt_quick_tableview_tests)
    nt_set_compile_options(nt_quick_tableview_tests)

    # Image providers, item grabbing and QQuickStyle.
    add_executable(nt_quick_images_tests tests/test_quick_images.cpp)
    target_link_libraries(nt_quick_images_tests PRIVATE Nt::Quick)
    target_include_directories(nt_quick_images_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/quick)
    add_test(NAME nt_quick_images_tests COMMAND nt_quick_images_tests)
    nt_set_compile_options(nt_quick_images_tests)

    # Qt Quick 3D: the renderer, the QtQuick3D types, picking and RuntimeLoader.
    if(TARGET NtQuick3D)
        nt_wrap_cpp(quick3d_test_sources tests/quick3d_classes.h)
        add_executable(nt_quick3d_tests tests/test_quick3d.cpp ${quick3d_test_sources})
        target_link_libraries(nt_quick3d_tests PRIVATE Nt::Quick3D)
        target_include_directories(nt_quick3d_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/quick3d
            ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        add_test(NAME nt_quick3d_tests COMMAND nt_quick3d_tests)
        nt_set_compile_options(nt_quick3d_tests)
    endif()

    # Nt Quick Test: the QML tests of tests/quicktest, run by quick_test_main().
    if(TARGET NtQuickTest)
        add_executable(nt_quicktest_tests tests/test_quicktest.cpp)
        target_link_libraries(nt_quicktest_tests PRIVATE Nt::QuickTest)
        target_compile_definitions(nt_quicktest_tests PRIVATE
            NT_QUICK_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/quicktest")
        add_test(NAME nt_quicktest_tests COMMAND nt_quicktest_tests)
        nt_set_compile_options(nt_quicktest_tests)
    endif()

    # Nt Quick Widgets: a document in a QQuickWidget, painted and given clicks and keys.
    if(TARGET NtQuickWidgets)
        add_executable(nt_quickwidgets_tests tests/test_quickwidgets.cpp)
        target_link_libraries(nt_quickwidgets_tests PRIVATE Nt::QuickWidgets)
        add_test(NAME nt_quickwidgets_tests COMMAND nt_quickwidgets_tests)
        nt_set_compile_options(nt_quickwidgets_tests)
    endif()

    # TextEdit: rich and plain text to edit, its keys and mouse, and TextDocument.
    add_executable(nt_quick_textedit_tests tests/test_quick_textedit.cpp)
    target_link_libraries(nt_quick_textedit_tests PRIVATE Nt::Quick Nt::Test)
    add_test(NAME nt_quick_textedit_tests COMMAND nt_quick_textedit_tests)
    set_tests_properties(nt_quick_textedit_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_quick_textedit_tests)

    # Qt Quick Controls, driven by mouse and keys on the offscreen platform.
    add_executable(nt_quick_controls_tests tests/test_quick_controls.cpp)
    target_link_libraries(nt_quick_controls_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_controls_tests COMMAND nt_quick_controls_tests)
    nt_set_compile_options(nt_quick_controls_tests)

    # TextArea, SwipeDelegate, the calendar types and DelegateChooser.
    add_executable(nt_quick_controls3_tests tests/test_quick_controls3.cpp)
    target_link_libraries(nt_quick_controls3_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_controls3_tests COMMAND nt_quick_controls3_tests)
    nt_set_compile_options(nt_quick_controls3_tests)

    # QtQuick.Dialogs, answered through their user interfaces.
    add_executable(nt_quick_dialogs_tests tests/test_quick_dialogs.cpp)
    target_link_libraries(nt_quick_dialogs_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_dialogs_tests COMMAND nt_quick_dialogs_tests)
    nt_set_compile_options(nt_quick_dialogs_tests)

    # QtQuick.Timeline: keyframes and TimelineAnimation.
    add_executable(nt_quick_timeline_tests tests/test_quick_timeline.cpp)
    target_link_libraries(nt_quick_timeline_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_timeline_tests COMMAND nt_quick_timeline_tests)
    nt_set_compile_options(nt_quick_timeline_tests)

    # QtQuick.Effects: MultiEffect and RectangularShadow, read back from the pixels they paint; Qt.vector2d().
    add_executable(nt_quick_effects_tests tests/test_quick_effects.cpp)
    target_link_libraries(nt_quick_effects_tests PRIVATE Nt::Quick)
    target_include_directories(nt_quick_effects_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/quick
                                                              ${CMAKE_CURRENT_SOURCE_DIR}/src/qml)
    add_test(NAME nt_quick_effects_tests COMMAND nt_quick_effects_tests)
    nt_set_compile_options(nt_quick_effects_tests)

    # QtGraphs, the 2D part: series, axes and themes, and the pixels that GraphsView paints.
    add_executable(nt_quick_graphs_tests tests/test_quick_graphs.cpp)
    target_link_libraries(nt_quick_graphs_tests PRIVATE Nt::Quick)
    target_include_directories(nt_quick_graphs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/quick
                                                             ${CMAKE_CURRENT_SOURCE_DIR}/src/qml)
    add_test(NAME nt_quick_graphs_tests COMMAND nt_quick_graphs_tests)
    nt_set_compile_options(nt_quick_graphs_tests)
    if(TARGET NtLabsPlatform)
        # Qt.labs.platform: menus, groups, the tray icon and the dialogs, shown by Nt Widgets.
        add_executable(nt_labs_platform_tests tests/test_labs_platform.cpp)
        target_link_libraries(nt_labs_platform_tests PRIVATE Nt::LabsPlatform)
        target_include_directories(nt_labs_platform_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/labsplatform
                                                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/qml)
        add_test(NAME nt_labs_platform_tests COMMAND nt_labs_platform_tests)
        nt_set_compile_options(nt_labs_platform_tests)
    endif()
    add_executable(nt_quick_particles_tests tests/test_quick_particles.cpp)
    target_link_libraries(nt_quick_particles_tests PRIVATE Nt::Quick)
    target_include_directories(nt_quick_particles_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/quick
                                                              ${CMAKE_CURRENT_SOURCE_DIR}/src/qml)
    add_test(NAME nt_quick_particles_tests COMMAND nt_quick_particles_tests)
    nt_set_compile_options(nt_quick_particles_tests)

    add_executable(nt_quick_controls2_tests tests/test_quick_controls2.cpp)
    target_link_libraries(nt_quick_controls2_tests PRIVATE Nt::Quick)
    target_include_directories(nt_quick_controls2_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/quick)
    add_test(NAME nt_quick_controls2_tests COMMAND nt_quick_controls2_tests)
    nt_set_compile_options(nt_quick_controls2_tests)

    # Path, Qt Quick Shapes and Canvas, drawn on the offscreen platform.
    add_executable(nt_quick_shapes_tests tests/test_quick_shapes.cpp)
    target_link_libraries(nt_quick_shapes_tests PRIVATE Nt::Quick)
    add_test(NAME nt_quick_shapes_tests COMMAND nt_quick_shapes_tests)
    nt_set_compile_options(nt_quick_shapes_tests)

    # The QML types of Nt FM, through documents run offline.
    add_executable(nt_fmqml_tests tests/test_fmqml.cpp)
    target_link_libraries(nt_fmqml_tests PRIVATE Nt::FMQml)
    add_test(NAME nt_fmqml_tests COMMAND nt_fmqml_tests)
    nt_set_compile_options(nt_fmqml_tests)

    # Nt Multimedia against a fake audio backend: streams, sound effects, the media player and WAV decoding.
    add_executable(nt_multimedia_tests tests/test_multimedia.cpp)
    target_include_directories(nt_multimedia_tests PRIVATE src/multimedia)
    target_link_libraries(nt_multimedia_tests PRIVATE Nt::Multimedia)
    if(NT_HAVE_FFMPEG) # the FFmpeg player tests run only then, on a clip made with the ffmpeg program
        target_compile_definitions(nt_multimedia_tests PRIVATE NT_HAVE_FFMPEG)
    endif()
    add_test(NAME nt_multimedia_tests COMMAND nt_multimedia_tests)
    nt_set_compile_options(nt_multimedia_tests)
    # Cameras, video frames, image capture, recording and decoding, against fake backends.
    add_executable(nt_multimedia_capture_tests tests/test_multimedia_capture.cpp)
    target_include_directories(nt_multimedia_capture_tests PRIVATE src/multimedia)
    target_link_libraries(nt_multimedia_capture_tests PRIVATE Nt::Multimedia)
    add_test(NAME nt_multimedia_capture_tests COMMAND nt_multimedia_capture_tests)
    nt_set_compile_options(nt_multimedia_capture_tests)
    # The QtMultimedia QML module on the offscreen platform, against fake backends. It links Nt Multimedia and
    # Nt Quick only, as an application written for Qt does: the module comes with them.
    if(TARGET NtMultimediaQuick)
        add_executable(nt_multimedia_quick_tests tests/test_multimedia_quick.cpp)
        target_include_directories(nt_multimedia_quick_tests PRIVATE src/multimedia)
        target_link_libraries(nt_multimedia_quick_tests PRIVATE Nt::Multimedia Nt::Quick)
        add_test(NAME nt_multimedia_quick_tests COMMAND nt_multimedia_quick_tests)
        nt_set_compile_options(nt_multimedia_quick_tests)
    endif()
    # QVideoWidget on the offscreen platform.
    add_executable(nt_multimediawidgets_tests tests/test_multimediawidgets.cpp)
    target_link_libraries(nt_multimediawidgets_tests PRIVATE Nt::MultimediaWidgets)
    if(NT_HAVE_FFMPEG)
        target_compile_definitions(nt_multimediawidgets_tests PRIVATE NT_HAVE_FFMPEG)
    endif()
    add_test(NAME nt_multimediawidgets_tests COMMAND nt_multimediawidgets_tests)
    set_tests_properties(nt_multimediawidgets_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_multimediawidgets_tests)

    # The gamepad tests replace the evdev platform with one of their own, and send key events to an
    # offscreen window.
    add_executable(nt_gamepad_tests tests/test_gamepad.cpp)
    target_include_directories(nt_gamepad_tests PRIVATE src/gamepad)
    target_link_libraries(nt_gamepad_tests PRIVATE Nt::Gamepad Nt::Gui)
    add_test(NAME nt_gamepad_tests COMMAND nt_gamepad_tests)
    set_tests_properties(nt_gamepad_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_gamepad_tests)

    # Nt glTF: documents built in memory (JSON with data URIs, GLB, external buffers in a temporary directory).
    add_executable(nt_gltf_tests tests/test_gltf.cpp)
    target_link_libraries(nt_gltf_tests PRIVATE Nt::Gltf)
    add_test(NAME nt_gltf_tests COMMAND nt_gltf_tests)
    set_tests_properties(nt_gltf_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_gltf_tests)

    # Nt Barcode: QR Codes read back by a small decoder in the test, linear symbols checked bar by bar.
    add_executable(nt_barcode_tests tests/test_barcode.cpp)
    target_link_libraries(nt_barcode_tests PRIVATE Nt::Barcode)
    target_compile_definitions(nt_barcode_tests PRIVATE NT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME nt_barcode_tests COMMAND nt_barcode_tests)
    set_tests_properties(nt_barcode_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    nt_set_compile_options(nt_barcode_tests)

    # Nt Flags: colours sampled from the drawn flags, lookups, and the images of the guide.
    if(TARGET NtFlags)
        add_executable(nt_flags_tests tests/test_flags.cpp)
        target_link_libraries(nt_flags_tests PRIVATE Nt::Flags)
        target_compile_definitions(nt_flags_tests PRIVATE NT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        add_test(NAME nt_flags_tests COMMAND nt_flags_tests)
        set_tests_properties(nt_flags_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_flags_tests)
    endif()

    # Nt Protobuf: messages generated by ntprotobufgen from the .proto files in tests/protobuf, written and read in the
    # binary format and JSON, and checked against protoc when it is installed.
    nt_add_protobuf(nt_protobuf_test_messages
        PROTO_FILES tests/protobuf/nttest/everything.proto tests/protobuf/nttest/legacy.proto
            tests/protobuf/nttest/common.proto tests/protobuf/nttest/wellknown.proto
        PROTO_INCLUDES tests/protobuf
        OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/protobuf-test)
    nt_set_compile_options(nt_protobuf_test_messages)
    add_executable(nt_protobuf_tests tests/test_protobuf.cpp)
    target_link_libraries(nt_protobuf_tests PRIVATE nt_protobuf_test_messages)
    find_program(NT_PROTOC protoc)
    if(NT_PROTOC)
        target_compile_definitions(nt_protobuf_tests PRIVATE NT_PROTOC="${NT_PROTOC}"
            NT_PROTO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/protobuf")
    endif()
    add_test(NAME nt_protobuf_tests COMMAND nt_protobuf_tests)
    nt_set_compile_options(nt_protobuf_tests)

    # Nt GRPC: the messages and the client of tests/grpc/nttest/greeter.proto, generated by ntprotobufgen and
    # ntgrpcgen, against a server of the test's own on the HTTP/2 connection of src/network.
    if(TARGET NtGrpc)
        nt_add_protobuf(nt_grpc_test_client
            PROTO_FILES tests/grpc/nttest/greeter.proto
            PROTO_INCLUDES tests/grpc
            OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/grpc-test)
        nt_add_grpc(nt_grpc_test_client CLIENT
            PROTO_FILES tests/grpc/nttest/greeter.proto
            PROTO_INCLUDES tests/grpc
            OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/grpc-test)
        nt_set_compile_options(nt_grpc_test_client)
        add_executable(nt_grpc_tests tests/test_grpc.cpp)
        target_include_directories(nt_grpc_tests PRIVATE tests src/network)
        target_link_libraries(nt_grpc_tests PRIVATE nt_grpc_test_client)
        if(NT_HAVE_OPENSSL)
            target_link_libraries(nt_grpc_tests PRIVATE OpenSSL::SSL OpenSSL::Crypto)
        endif()
        add_test(NAME nt_grpc_tests COMMAND nt_grpc_tests)
        nt_set_compile_options(nt_grpc_tests)
    endif()

    # Nt SerialBus: frames, the virtual bus between devices, and SocketCAN on vcan0: that of the machine if it has one,
    # and one in a network namespace of the test's own (tests/serialbus_vcan.sh) where the machine allows it.
    add_executable(nt_serialbus_tests tests/test_serialbus.cpp)
    target_link_libraries(nt_serialbus_tests PRIVATE Nt::SerialBus)
    add_test(NAME nt_serialbus_tests COMMAND nt_serialbus_tests)
    add_test(NAME nt_serialbus_vcan_tests COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/tests/serialbus_vcan.sh
                                                  $<TARGET_FILE:nt_serialbus_tests>)
    nt_set_compile_options(nt_serialbus_tests)
    # The CAN frame processor and DBC files, and Modbus over TCP on the loopback and over RTU on pseudo-terminals.
    add_executable(nt_canframeprocessor_tests tests/test_canframeprocessor.cpp)
    target_link_libraries(nt_canframeprocessor_tests PRIVATE Nt::SerialBus)
    add_test(NAME nt_canframeprocessor_tests COMMAND nt_canframeprocessor_tests)
    nt_set_compile_options(nt_canframeprocessor_tests)
    add_executable(nt_modbus_tests tests/test_modbus.cpp)
    target_link_libraries(nt_modbus_tests PRIVATE Nt::SerialBus)
    add_test(NAME nt_modbus_tests COMMAND nt_modbus_tests)
    nt_set_compile_options(nt_modbus_tests)

    # Nt Device: QWatchdog and QFirmwareUpdate against fake backends, and an image written to a file.
    if(TARGET NtDevice)
        add_executable(nt_device_tests tests/test_device.cpp)
        target_include_directories(nt_device_tests PRIVATE src/device)
        target_link_libraries(nt_device_tests PRIVATE Nt::Device)
        add_test(NAME nt_device_tests COMMAND nt_device_tests)
        nt_set_compile_options(nt_device_tests)
    endif()

    # Nt Feedback: QFeedbackHapticsEffect, QFeedbackActuator and theme effects against a fake backend.
    if(TARGET NtFeedback)
        add_executable(nt_feedback_tests tests/test_feedback.cpp)
        target_include_directories(nt_feedback_tests PRIVATE src/feedback)
        target_link_libraries(nt_feedback_tests PRIVATE Nt::Feedback)
        add_test(NAME nt_feedback_tests COMMAND nt_feedback_tests)
        nt_set_compile_options(nt_feedback_tests)
    endif()

    # Nt Mqtt: topics, the bytes of the packets, a broker inside the test, and mosquitto when it is installed.
    add_executable(nt_mqtt_tests tests/test_mqtt.cpp)
    target_link_libraries(nt_mqtt_tests PRIVATE Nt::Mqtt)
    add_test(NAME nt_mqtt_tests COMMAND nt_mqtt_tests)
    nt_set_compile_options(nt_mqtt_tests)

    # Nt Installer: archives, the data behind an installer, operations, and whole installations made with
    # ntbinarycreator and run from the command line, below a temporary directory.
    if(TARGET ntbinarycreator)
        add_executable(nt_installer_tests tests/test_installer.cpp)
        target_include_directories(nt_installer_tests PRIVATE src/installer)
        target_link_libraries(nt_installer_tests PRIVATE Nt::Installer)
        add_dependencies(nt_installer_tests ntbinarycreator ntinstallerbase)
        add_test(NAME nt_installer_tests COMMAND nt_installer_tests)
        set_tests_properties(nt_installer_tests PROPERTIES ENVIRONMENT
            "NT_NTBINARYCREATOR=$<TARGET_FILE:ntbinarycreator>;NT_NTINSTALLERBASE=$<TARGET_FILE:ntinstallerbase>")
        nt_set_compile_options(nt_installer_tests)
    endif()

    # Nt Installer GUI: the wizard installs and removes a product on the offscreen platform.
    if(TARGET ntbinarycreator AND TARGET NtInstallerGui)
        add_executable(nt_installer_gui_tests tests/test_installer_gui.cpp)
        target_link_libraries(nt_installer_gui_tests PRIVATE Nt::InstallerGui)
        add_dependencies(nt_installer_gui_tests ntbinarycreator ntinstallerbase)
        add_test(NAME nt_installer_gui_tests COMMAND nt_installer_gui_tests)
        set_tests_properties(nt_installer_gui_tests PROPERTIES ENVIRONMENT
            "QT_QPA_PLATFORM=offscreen;NT_NTBINARYCREATOR=$<TARGET_FILE:ntbinarycreator>;NT_NTINSTALLERBASE=$<TARGET_FILE:ntinstallerbase>")
        nt_set_compile_options(nt_installer_gui_tests)
    endif()

    # ntcast's test card and the server that hands it out, with no device.
    if(TARGET ntcast)
        add_executable(nt_ntcast_tests tests/test_ntcast.cpp)
        target_include_directories(nt_ntcast_tests PRIVATE tools/ntcast)
        target_link_libraries(nt_ntcast_tests PRIVATE Nt::Gui Nt::Network)
        add_test(NAME nt_ntcast_tests COMMAND nt_ntcast_tests)
        set_tests_properties(nt_ntcast_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_ntcast_tests)
    endif()
    # Nt ZeroConf against a fake Avahi daemon on a private bus, which dbus-daemon runs; skipped without it.
    if(TARGET NtZeroConf)
        add_executable(nt_zeroconf_tests tests/test_zeroconf.cpp)
        target_link_libraries(nt_zeroconf_tests PRIVATE Nt::ZeroConf Nt::DBus Nt::Test)
        if(NT_DBUS_DAEMON_EXECUTABLE)
            target_compile_definitions(nt_zeroconf_tests PRIVATE NT_DBUS_DAEMON="${NT_DBUS_DAEMON_EXECUTABLE}")
        endif()
        add_test(NAME nt_zeroconf_tests COMMAND nt_zeroconf_tests)
        nt_set_compile_options(nt_zeroconf_tests)
    endif()

    # Nt Bluetooth: the value classes; classic sockets on socket pairs, SDP records and the profile that registers a
    # service; and classic discovery, the local device and the Low Energy peripheral role against a stand-in for BlueZ
    # on a private bus, which dbus-daemon runs (skipped without it). No test needs a Bluetooth radio.
    if(TARGET NtBluetooth)
        add_executable(nt_bluetooth_types_tests tests/test_bluetooth_types.cpp)
        target_link_libraries(nt_bluetooth_types_tests PRIVATE Nt::Bluetooth Nt::Test)
        add_test(NAME nt_bluetooth_types_tests COMMAND nt_bluetooth_types_tests)
        nt_set_compile_options(nt_bluetooth_types_tests)
    endif()
    if(TARGET NtBluetooth AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT NT_ANDROID)
        foreach(_nt_bt_name classic bluez)
            add_executable(nt_bluetooth_${_nt_bt_name}_tests tests/test_bluetooth_${_nt_bt_name}.cpp)
            target_include_directories(nt_bluetooth_${_nt_bt_name}_tests PRIVATE src/bluetooth src)
            target_link_libraries(nt_bluetooth_${_nt_bt_name}_tests PRIVATE Nt::Bluetooth Nt::DBus Nt::Test)
            if(NT_DBUS_DAEMON_EXECUTABLE)
                target_compile_definitions(nt_bluetooth_${_nt_bt_name}_tests
                    PRIVATE NT_DBUS_DAEMON="${NT_DBUS_DAEMON_EXECUTABLE}")
            endif()
            add_test(NAME nt_bluetooth_${_nt_bt_name}_tests COMMAND nt_bluetooth_${_nt_bt_name}_tests)
            nt_set_compile_options(nt_bluetooth_${_nt_bt_name}_tests)
        endforeach()
    endif()

    # Nt Cast: the bytes of messages and mDNS packets, and Discovery, Device and MediaController against a fake
    # responder and a fake device inside the test.
    if(TARGET NtCast AND NT_HAVE_OPENSSL)
        add_executable(nt_cast_tests tests/test_cast.cpp)
        target_include_directories(nt_cast_tests PRIVATE tests src/cast)
        target_link_libraries(nt_cast_tests PRIVATE Nt::Cast OpenSSL::SSL OpenSSL::Crypto)
        add_test(NAME nt_cast_tests COMMAND nt_cast_tests)
        nt_set_compile_options(nt_cast_tests)
    endif()

    # Nt Sensors: QSensor against a fake backend, and the Industrial I/O backend on a sysfs tree written by the test.
    add_executable(nt_sensors_tests tests/test_sensors.cpp)
    target_include_directories(nt_sensors_tests PRIVATE src/sensors)
    target_link_libraries(nt_sensors_tests PRIVATE Nt::Sensors)
    add_test(NAME nt_sensors_tests COMMAND nt_sensors_tests)
    nt_set_compile_options(nt_sensors_tests)

    # Nt Positioning: coordinates and shapes against known values, and NMEA logs read from a QBuffer.
    add_executable(nt_positioning_tests tests/test_positioning.cpp)
    target_link_libraries(nt_positioning_tests PRIVATE Nt::Positioning)
    add_test(NAME nt_positioning_tests COMMAND nt_positioning_tests)
    nt_set_compile_options(nt_positioning_tests)

    # Nt Location: the routing value classes, polyline decoding, a provider of the application's own, and the
    # OpenStreetMap provider against a mock Nominatim and OSRM; QGeoMapWidget with offline, cached and served tiles.
    if(TARGET NtLocationWidgets)
        add_executable(nt_location_tests tests/test_location.cpp)
        target_include_directories(nt_location_tests PRIVATE src/location)
        target_link_libraries(nt_location_tests PRIVATE Nt::LocationWidgets)
        add_test(NAME nt_location_tests COMMAND nt_location_tests)
        set_tests_properties(nt_location_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_location_tests)
    endif()

    # The QtPositioning and QtSensors QML modules: PositionSource against a source of the test's own and an NMEA log,
    # SatelliteSource, the value types from scripts, and the sensors against a fake backend. The test links Nt
    # Positioning, Nt Sensors and Nt Quick only: the QML modules come with them.
    if(TARGET NtPositioningQuick AND TARGET NtSensorsQuick AND TARGET NtQuick)
        add_executable(nt_positioning_quick_tests tests/test_positioning_quick.cpp)
        target_include_directories(nt_positioning_quick_tests PRIVATE src/sensors)
        target_link_libraries(nt_positioning_quick_tests PRIVATE Nt::Positioning Nt::Sensors Nt::Quick)
        add_test(NAME nt_positioning_quick_tests COMMAND nt_positioning_quick_tests)
        set_tests_properties(nt_positioning_quick_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_positioning_quick_tests)
    endif()

    # The QtLocation QML module on the offscreen platform: Map with tiles from an offline directory and from a tile
    # server played by the test, the map items, MapView's panning and zooming, and GeocodeModel and RouteModel
    # against a provider of the test's own.
    if(TARGET NtLocationQuick)
        add_executable(nt_location_quick_tests tests/test_location_quick.cpp)
        target_link_libraries(nt_location_quick_tests PRIVATE Nt::Location Nt::Quick)
        add_test(NAME nt_location_quick_tests COMMAND nt_location_quick_tests)
        set_tests_properties(nt_location_quick_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        nt_set_compile_options(nt_location_quick_tests)
    endif()

    # Nt TextToSpeech: QVoice, and QTextToSpeech with the speechd engine against a speech-dispatcher played by the
    # test on a socket of its own (queue, words, pause and resume, voices, settings, a lost daemon).
    if(UNIX AND NOT APPLE AND NOT NT_ANDROID)
        add_executable(nt_texttospeech_tests tests/test_texttospeech.cpp)
        target_link_libraries(nt_texttospeech_tests PRIVATE Nt::TextToSpeech Nt::Network)
        add_test(NAME nt_texttospeech_tests COMMAND nt_texttospeech_tests)
        nt_set_compile_options(nt_texttospeech_tests)
        # QSpeechToText: the states and errors, and the whisper engine on a sentence spoken by espeak-ng or Piper
        # (skipped when whisper.cpp, a model or a voice is missing).
        add_executable(nt_speechtotext_tests tests/test_speechtotext.cpp)
        target_link_libraries(nt_speechtotext_tests PRIVATE Nt::TextToSpeech Nt::Test)
        add_test(NAME nt_speechtotext_tests COMMAND nt_speechtotext_tests)
        nt_set_compile_options(nt_speechtotext_tests)
    endif()

    # Nt Twin: geodesy checked against reference values from PROJ and by round trips.
    add_executable(nt_twin_tests tests/test_twin.cpp)
    target_link_libraries(nt_twin_tests PRIVATE Nt::Twin)
    add_test(NAME nt_twin_tests COMMAND nt_twin_tests)
    nt_set_compile_options(nt_twin_tests)

    # Nt Comms: sessions, the reliable channel and chat on the loopback interface; a child process hosts and
    # is killed to test host migration.
    add_executable(nt_comms_tests tests/test_comms.cpp)
    target_link_libraries(nt_comms_tests PRIVATE Nt::Comms)
    target_include_directories(nt_comms_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/comms)
    add_test(NAME nt_comms_tests COMMAND nt_comms_tests)
    nt_set_compile_options(nt_comms_tests)

    # Nt Tsn: schedule and shaper arithmetic, the JSON configuration, the rtnetlink messages, clocks, the cycle timer,
    # the ring buffer across threads and launch-time datagrams on the loopback interface.
    if(TARGET NtTsn)
        add_executable(nt_tsn_tests tests/test_tsn.cpp)
        target_link_libraries(nt_tsn_tests PRIVATE Nt::Tsn)
        target_include_directories(nt_tsn_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/tsn)
        add_test(NAME nt_tsn_tests COMMAND nt_tsn_tests)
        nt_set_compile_options(nt_tsn_tests)
    endif()

    # Nt Twin Network: entities shared between sessions on the loopback interface, model admission, heartbeats,
    # staleness and host migration.
    add_executable(nt_twinnetwork_tests tests/test_twinnetwork.cpp)
    target_link_libraries(nt_twinnetwork_tests PRIVATE Nt::TwinNetwork)
    add_test(NAME nt_twinnetwork_tests COMMAND nt_twinnetwork_tests)
    nt_set_compile_options(nt_twinnetwork_tests)
    nt_set_compile_options(nt_fm_tests)

    # The xcb tests need an X server (or XWayland); they report a skip without one.
    if(NT_HAVE_XCB)
        add_executable(nt_gui_xcb_tests tests/test_gui_xcb.cpp)
        target_include_directories(nt_gui_xcb_tests SYSTEM PRIVATE ${NT_XCB_INCLUDE_DIRS})
        target_include_directories(nt_gui_xcb_tests PRIVATE src/gui tests)
        target_link_directories(nt_gui_xcb_tests PRIVATE ${NT_XCB_LIBRARY_DIRS})
        target_link_libraries(nt_gui_xcb_tests PRIVATE Nt::Gui ${NT_XCB_LIBRARIES})
        add_test(NAME nt_gui_xcb_tests COMMAND nt_gui_xcb_tests)
        nt_set_compile_options(nt_gui_xcb_tests)

        add_executable(nt_gui_xcb_scale_tests tests/test_gui_xcb_scale.cpp)
        target_include_directories(nt_gui_xcb_scale_tests SYSTEM PRIVATE ${NT_XCB_INCLUDE_DIRS})
        target_include_directories(nt_gui_xcb_scale_tests PRIVATE src/gui tests)
        target_link_directories(nt_gui_xcb_scale_tests PRIVATE ${NT_XCB_LIBRARY_DIRS})
        target_link_libraries(nt_gui_xcb_scale_tests PRIVATE Nt::Gui ${NT_XCB_LIBRARIES})
        add_test(NAME nt_gui_xcb_scale_tests COMMAND nt_gui_xcb_scale_tests)
        nt_set_compile_options(nt_gui_xcb_scale_tests)

        add_executable(nt_widgets_xcb_tests tests/test_widgets_xcb.cpp)
        target_include_directories(nt_widgets_xcb_tests SYSTEM PRIVATE ${NT_XCB_INCLUDE_DIRS})
        target_include_directories(nt_widgets_xcb_tests PRIVATE src/gui tests)
        target_link_directories(nt_widgets_xcb_tests PRIVATE ${NT_XCB_LIBRARY_DIRS})
        target_link_libraries(nt_widgets_xcb_tests PRIVATE Nt::Widgets ${NT_XCB_LIBRARIES})
        add_test(NAME nt_widgets_xcb_tests COMMAND nt_widgets_xcb_tests)
        nt_set_compile_options(nt_widgets_xcb_tests)
    endif()

    nt_set_compile_options(nt_tests nt_core_tests nt_core_value_tests nt_network_tests nt_moc_tests nt_ipc_tests
                           nt_test_tests)
    foreach(suite animation cbor coreapi coremore datetime filesystem globals mime models storage streams text types xmlstream)
        nt_set_compile_options(nt_${suite}_tests)
    endforeach()
endif()

# A target that links Nt Positioning, Nt Location, Nt Sensors or Nt Multimedia and Nt Qml or Nt Quick gets the QML
# module of each, as an application written for Qt does when it links Qt6::Positioning and Qt6::Quick. Only in the
# build tree, and after cmake/NtInstall.cmake has read the libraries' links: Nt6Config.cmake does the same for an
# installed Nt.
set(_nt_links "$<TARGET_PROPERTY:LINK_LIBRARIES>")
set(_nt_qml "$<OR:$<IN_LIST:NtQuick,${_nt_links}>,$<IN_LIST:Nt::Quick,${_nt_links}>,$<IN_LIST:Qt6::Quick,${_nt_links}>,$<IN_LIST:Qt6::QuickControls2,${_nt_links}>,$<IN_LIST:NtQml,${_nt_links}>,$<IN_LIST:Nt::Qml,${_nt_links}>,$<IN_LIST:Qt6::Qml,${_nt_links}>>")
set(_nt_quick "$<OR:$<IN_LIST:NtQuick,${_nt_links}>,$<IN_LIST:Nt::Quick,${_nt_links}>,$<IN_LIST:Qt6::Quick,${_nt_links}>,$<IN_LIST:Qt6::QuickControls2,${_nt_links}>>")
foreach(_nt_pair Positioning:PositioningQuick:qml Location:LocationQuick:quick Sensors:SensorsQuick:qml
                 Multimedia:MultimediaQuick:quick)
    string(REPLACE ":" ";" _nt_pair "${_nt_pair}")
    list(GET _nt_pair 0 _nt_base)
    list(GET _nt_pair 1 _nt_module)
    list(GET _nt_pair 2 _nt_needs)
    if(TARGET Nt${_nt_module})
        set(_nt_other "$<NOT:$<STREQUAL:$<TARGET_PROPERTY:NAME>,Nt${_nt_module}>>")
        set(_nt_with "${_nt_${_nt_needs}}")
        set_property(TARGET Nt${_nt_base} APPEND PROPERTY INTERFACE_LINK_LIBRARIES
                     "$<BUILD_INTERFACE:$<$<AND:${_nt_with},${_nt_other}>:Nt${_nt_module}>>")
    endif()
endforeach()
