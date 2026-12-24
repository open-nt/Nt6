# MIT License - see LICENSE
#
# Building applications for Android, the way a Qt 6 project does.
#
#   qt_add_executable(<name> [WIN32|MACOSX_BUNDLE] [MANUAL_FINALIZATION] <sources>...)
#   qt_standard_project_setup()
#   qt_finalize_target(<name>)
#   nt_android_add_apk(<target> [PACKAGE <id>] [LABEL <text>] [VERSION_CODE <n>] [VERSION_NAME <text>]
#                      [KEYSTORE <file> [KEY_ALIAS <alias>]] [ACTIVITY <class>] [PERMISSIONS <name>...]
#                      [JAVA_SOURCES <file>...] [MANIFEST_APPLICATION <file>] [ICON <png>]
#                      [RESOURCES <dir>] [EXTRA_LIBS <so>...] [ASSETS <dir>]
#                      [AARS <aar>...] [JARS <jar>...] [MANIFEST_REMOVE <name>...])
#
# ACTIVITY names the activity to launch instead of org.nt.NtActivity; it must extend org.nt.NtActivity, so the
# window, input and keyboard still work. JAVA_SOURCES are compiled with NtActivity, against android.jar and the
# AARS and JARS, and go into the APK's dex files. PERMISSIONS are added as <uses-permission> (a
# name without a dot gets "android.permission." in front). MANIFEST_APPLICATION is a file whose XML is put inside
# <application>, after the activity: services, receivers, providers and meta-data.
# RESOURCES is an Android res/ directory (mipmap-*/, drawable-*/, values/, ...) compiled into the APK with aapt2. If
# it has mipmap*/ic_launcher.* the application's icon is @mipmap/ic_launcher (an adaptive icon, with a monochrome
# layer for themed icons, if mipmap-anydpi-v26/ic_launcher.xml says so), and @mipmap/ic_launcher_round its round
# icon if present. It replaces ICON: give one or the other.
#
# On Android qt_add_executable() makes a shared library, which android.app.NativeActivity loads and which defines
# main(), and an <name>.apk next to it (the target <name>_apk, part of "all"), at the end of the directory unless the
# project calls nt_android_add_apk() or qt_finalize_target() for it before. The package is signed with the debug
# key of the Android SDK (~/.android/debug.keystore, created when missing), so that `adb install` takes it. Elsewhere
# it is add_executable(). The Android SDK is found from ANDROID_SDK_ROOT, ANDROID_HOME or the directory above the
# NDK. ICON is a PNG for the launcher, best 512 pixels square; without it Android shows its default icon. Except in
# a Debug build, the application's library is stripped of its debugging information in the APK (not in the build).
#
# EXTRA_LIBS are prebuilt shared libraries that the application links to, put into the APK's lib/<abi>/ beside it,
# as Qt's QT_ANDROID_EXTRA_LIBS target property does (which is read too), each under its SONAME, the name the loader
# looks for. ASSETS is a directory whose files become the
# APK's assets, stored uncompressed, which the application reads as "assets:/<path>" with QFile; without it the
# assets/ directory of the target's QT_ANDROID_PACKAGE_SOURCE_DIR is taken, as Qt does.
#
# AARS are Android libraries and JARS plain Java libraries the application's Java uses, bundled with it: their
# classes go into the APK's dex files, an AAR's resources are linked with the application's (each library's R class
# is made for it), its jni/<abi>/ libraries go in with EXTRA_LIBS and its assets with ASSETS, and its manifest is
# merged into the application's: permissions, <queries> and the components and meta-data of <application>.
# Nothing is downloaded: the project fetches a library and the ones it depends on itself (Gradle is not used), so
# list every one. MANIFEST_REMOVE names (android:name) components, permissions or meta-data that a library declares
# and the application leaves out, wherever they are in the merged manifest.
#
# The target <target>_aab, built only when asked for (cmake --build . --target <target>_aab), makes <target>.aab, the
# Android App Bundle that Google Play takes, of the same application. KEYSTORE with KEY_ALIAS signs the APK and the
# bundle with that key of the keystore, the application's upload key for Google Play, instead of the debug key; its
# passwords are read when packaging from the environment variables NT_ANDROID_KEYSTORE_PASSWORD and, if the key has
# a password of its own, NT_ANDROID_KEY_PASSWORD, so they are kept out of the build files and the command lines.

include(${CMAKE_CURRENT_LIST_DIR}/NtAndroidApk.cmake OPTIONAL)

set(NT_ANDROID_TARGET_SDK "" CACHE STRING "targetSdkVersion of the applications; the newest platform of the SDK when empty")

function(nt_android_add_apk target)
    cmake_parse_arguments(ARG "" "PACKAGE;LABEL;VERSION_CODE;VERSION_NAME;KEYSTORE;KEY_ALIAS;ACTIVITY;MANIFEST_APPLICATION;ICON;RESOURCES;ASSETS"
        "PERMISSIONS;JAVA_SOURCES;EXTRA_LIBS;AARS;JARS;MANIFEST_REMOVE" ${ARGN})
    if(NOT ANDROID)
        message(FATAL_ERROR "nt_android_add_apk() needs the Android toolchain")
    endif()
    if(NOT ARG_PACKAGE)
        string(REGEX REPLACE "[^A-Za-z0-9_]" "_" _id "${target}")
        set(ARG_PACKAGE "org.nt.${_id}")
    endif()
    if(NOT ARG_LABEL)
        set(ARG_LABEL "${target}")
    endif()
    if(NOT ARG_VERSION_CODE)
        set(ARG_VERSION_CODE 1)
    endif()
    if(NOT ARG_VERSION_NAME)
        set(ARG_VERSION_NAME "1.0")
    endif()

    # The SDK: ANDROID_SDK_ROOT, ANDROID_HOME, or the directory that holds ndk/.
    set(_sdk "$ENV{ANDROID_SDK_ROOT}")
    if(NOT _sdk)
        set(_sdk "$ENV{ANDROID_HOME}")
    endif()
    if(NOT _sdk AND CMAKE_ANDROID_NDK)
        get_filename_component(_sdk "${CMAKE_ANDROID_NDK}/../.." ABSOLUTE)
    endif()
    file(GLOB _build_tools LIST_DIRECTORIES true "${_sdk}/build-tools/*")
    list(SORT _build_tools COMPARE NATURAL)
    list(REVERSE _build_tools)
    list(GET _build_tools 0 _tools)
    file(GLOB _platforms LIST_DIRECTORIES true "${_sdk}/platforms/android-*")
    list(SORT _platforms COMPARE NATURAL)
    list(REVERSE _platforms)
    list(GET _platforms 0 _platform)
    if(NOT _tools OR NOT _platform)
        message(WARNING "nt_android_add_apk(${target}): no Android SDK with build-tools and a platform in '${_sdk}'; "
            "set ANDROID_SDK_ROOT. No APK will be made.")
        return()
    endif()
    string(REGEX REPLACE ".*android-" "" _platform_level "${_platform}")
    set(_target_sdk "${NT_ANDROID_TARGET_SDK}")
    if(NOT _target_sdk)
        set(_target_sdk "${_platform_level}")
    endif()
    if(ARG_KEY_ALIAS AND NOT ARG_KEYSTORE)
        message(FATAL_ERROR "nt_android_add_apk(${target}): KEY_ALIAS names a key of KEYSTORE, which is not given")
    endif()
    if(ARG_KEYSTORE)
        get_filename_component(_keystore "${ARG_KEYSTORE}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    else()
        set(_keystore "$ENV{HOME}/.android/debug.keystore")
    endif()

    get_target_property(_output ${target} OUTPUT_NAME)
    if(NOT _output)
        set(_output "${target}")
    endif()
    set(_apk "${CMAKE_CURRENT_BINARY_DIR}/${target}.apk")

    # What the application adds, handed to the packaging script in a file rather than on the command line, so lists
    # and paths need no escaping.
    set(_java_sources)
    foreach(_source IN LISTS ARG_JAVA_SOURCES)
        get_filename_component(_source "${_source}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND _java_sources "${_source}")
    endforeach()
    set(_permissions)
    foreach(_permission IN LISTS ARG_PERMISSIONS)
        if(NOT _permission MATCHES "\\.")
            set(_permission "android.permission.${_permission}")
        endif()
        list(APPEND _permissions "${_permission}")
    endforeach()
    set(_manifest_application "")
    if(ARG_MANIFEST_APPLICATION)
        get_filename_component(_manifest_application "${ARG_MANIFEST_APPLICATION}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    set(_resources "")
    set(_resource_files)
    if(ARG_RESOURCES)
        if(ARG_ICON)
            message(FATAL_ERROR "nt_android_add_apk(${target}): give ICON or RESOURCES, not both")
        endif()
        get_filename_component(_resources "${ARG_RESOURCES}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        if(NOT IS_DIRECTORY "${_resources}")
            message(FATAL_ERROR "nt_android_add_apk(${target}): RESOURCES ${_resources} is not a directory")
        endif()
        file(GLOB_RECURSE _resource_files CONFIGURE_DEPENDS "${_resources}/*")
    endif()
    get_target_property(_qt_extra_libs ${target} QT_ANDROID_EXTRA_LIBS)
    set(_extra_libs)
    foreach(_library IN LISTS ARG_EXTRA_LIBS _qt_extra_libs)
        if(_library)
            get_filename_component(_library "${_library}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
            list(APPEND _extra_libs "${_library}")
        endif()
    endforeach()
    list(REMOVE_DUPLICATES _extra_libs)
    set(_assets "")
    if(ARG_ASSETS)
        get_filename_component(_assets "${ARG_ASSETS}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    else()
        get_target_property(_package_source ${target} QT_ANDROID_PACKAGE_SOURCE_DIR)
        if(_package_source AND IS_DIRECTORY "${_package_source}/assets")
            set(_assets "${_package_source}/assets")
        endif()
    endif()
    set(_asset_files)
    if(_assets)
        file(GLOB_RECURSE _asset_files "${_assets}/*")
    endif()
    # Android libraries and plain jars the application's Java uses: bundled, their manifests merged into the
    # application's.
    set(_aars)
    foreach(_aar IN LISTS ARG_AARS)
        get_filename_component(_aar "${_aar}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND _aars "${_aar}")
    endforeach()
    set(_jars)
    foreach(_jar IN LISTS ARG_JARS)
        get_filename_component(_jar "${_jar}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND _jars "${_jar}")
    endforeach()
    set(_app_config "${CMAKE_CURRENT_BINARY_DIR}/${target}_apk.cmake")
    file(GENERATE OUTPUT "${_app_config}" CONTENT
"set(NT_APP_ACTIVITY [==[${ARG_ACTIVITY}]==])
set(NT_APP_PERMISSIONS [==[${_permissions}]==])
set(NT_APP_JAVA_SOURCES [==[${_java_sources}]==])
set(NT_APP_MANIFEST_APPLICATION [==[${_manifest_application}]==])
set(NT_APP_RESOURCES [==[${_resources}]==])
set(NT_APP_EXTRA_LIBS [==[${_extra_libs}]==])
set(NT_APP_ASSETS [==[${_assets}]==])
set(NT_APP_AARS [==[${_aars}]==])
set(NT_APP_JARS [==[${_jars}]==])
set(NT_APP_MANIFEST_REMOVE [==[${ARG_MANIFEST_REMOVE}]==])
")
    set(_icon "")
    if(ARG_ICON)
        get_filename_component(_icon "${ARG_ICON}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    set(_package_args
        "-DNT_LIBRARY=$<TARGET_FILE:${target}>"
        "-DNT_LIBRARY_NAME=${_output}"
        "-DNT_ABI=${ANDROID_ABI}"
        "-DNT_PACKAGE=${ARG_PACKAGE}"
        "-DNT_LABEL=${ARG_LABEL}"
        "-DNT_VERSION_CODE=${ARG_VERSION_CODE}"
        "-DNT_VERSION_NAME=${ARG_VERSION_NAME}"
        "-DNT_MIN_SDK=${ANDROID_PLATFORM_LEVEL}"
        "-DNT_TARGET_SDK=${_target_sdk}"
        "-DNT_BUILD_TOOLS=${_tools}"
        "-DNT_ANDROID_JAR=${_platform}/android.jar"
        "-DNT_KEYSTORE=${_keystore}"
        "-DNT_ACTIVITY_SOURCE=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/android/NtActivity.java"
        "-DNT_MANIFEST_MERGE=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/android/NtManifestMerge.java"
        "-DNT_APP_CONFIG=${_app_config}"
        "-DNT_ICON=${_icon}"
        "-DNT_STRIP=$<$<NOT:$<CONFIG:Debug>>:${CMAKE_STRIP}>"
        "-DNT_READELF=${CMAKE_READELF}"
        "-DNT_KEY_ALIAS=${ARG_KEY_ALIAS}"
        "-DNT_BUNDLE_TOOL=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/android/NtBundle.java")
    add_custom_target(${target}_apk ALL
        COMMAND ${CMAKE_COMMAND} "-DNT_APK=${_apk}" "-DNT_WORK=${CMAKE_CURRENT_BINARY_DIR}/${target}_apk.dir"
            ${_package_args} -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/NtAndroidApk.cmake"
        DEPENDS ${target} ${_java_sources} ${_manifest_application} ${_icon} ${_resource_files} ${_extra_libs} ${_asset_files}
            ${_aars} ${_jars}
        COMMENT "Packaging ${target}.apk"
        VERBATIM)
    # The bundle for Google Play, made on request: the same packaging, in a directory of its own.
    add_custom_target(${target}_aab
        COMMAND ${CMAKE_COMMAND} "-DNT_APK=${_apk}" "-DNT_AAB=${CMAKE_CURRENT_BINARY_DIR}/${target}.aab"
            "-DNT_WORK=${CMAKE_CURRENT_BINARY_DIR}/${target}_aab.dir" ${_package_args}
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/NtAndroidApk.cmake"
        DEPENDS ${target} ${_java_sources} ${_manifest_application} ${_icon} ${_resource_files} ${_extra_libs} ${_asset_files}
            ${_aars} ${_jars}
        COMMENT "Packaging ${target}.aab"
        VERBATIM)
endfunction()

# Qt's names, so that a Qt 6 project builds unchanged.
if(NOT COMMAND qt_add_executable)
    function(qt_add_executable target)
        cmake_parse_arguments(ARG "WIN32;MACOSX_BUNDLE;MANUAL_FINALIZATION" "" "" ${ARGN})
        set(_sources ${ARG_UNPARSED_ARGUMENTS})
        if(ANDROID)
            add_library(${target} SHARED ${_sources})
            # main() is called by the glue of Nt GUI, so nothing may hide it or the activity's entry point.
            set_target_properties(${target} PROPERTIES
                CXX_VISIBILITY_PRESET default
                POSITION_INDEPENDENT_CODE ON)
            # Nt is linked in statically: its calls to itself are bound inside the library, not made through the
            # procedure linkage table as if another library could replace them, which costs a jump for each one
            # (the raster engine calls its helpers for every pixel).
            target_link_options(${target} PRIVATE "-Wl,-Bsymbolic-functions")
        else()
            set(_flags)
            if(ARG_WIN32)
                list(APPEND _flags WIN32)
            endif()
            if(ARG_MACOSX_BUNDLE)
                list(APPEND _flags MACOSX_BUNDLE)
            endif()
            add_executable(${target} ${_flags} ${_sources})
        endif()
        if(COMMAND nt_enable_automoc)
            nt_enable_automoc(${target})
        endif()
        if(COMMAND nt_enable_autorcc)
            nt_enable_autorcc(${target})
        endif()
        # As Qt does, the APK is made at the end of the directory, so that it sees the target properties set after
        # this call (QT_ANDROID_EXTRA_LIBS, QT_ANDROID_PACKAGE_SOURCE_DIR), unless the project made it itself.
        if(ANDROID AND NOT ARG_MANUAL_FINALIZATION)
            if(CMAKE_VERSION VERSION_LESS 3.19)
                nt_android_add_apk(${target})
            else()
                # A deferred call expands its arguments when it runs, after this function's variables are gone:
                # the name goes in now.
                cmake_language(EVAL CODE "cmake_language(DEFER CALL qt_finalize_target [[${target}]])")
            endif()
        endif()
    endfunction()
endif()

if(NOT COMMAND qt6_add_executable)
    function(qt6_add_executable)
        qt_add_executable(${ARGV})
    endfunction()
endif()

if(NOT COMMAND qt_standard_project_setup)
    # The languages of qt_add_translations() (NtLinguist.cmake): I18N_TRANSLATED_LANGUAGES sets
    # QT_I18N_TRANSLATED_LANGUAGES, and the source strings are in I18N_SOURCE_LANGUAGE, by default English.
    macro(qt_standard_project_setup)
        set(CMAKE_AUTOMOC ON)
        set(CMAKE_AUTORCC ON)
        set(CMAKE_INCLUDE_CURRENT_DIR ON)
        cmake_parse_arguments(_nt_setup "" "REQUIRES;SUPPORTS_UP_TO;I18N_SOURCE_LANGUAGE" "I18N_TRANSLATED_LANGUAGES"
            ${ARGN})
        if(_nt_setup_I18N_SOURCE_LANGUAGE)
            set(QT_I18N_SOURCE_LANGUAGE "${_nt_setup_I18N_SOURCE_LANGUAGE}")
        elseif(NOT DEFINED QT_I18N_SOURCE_LANGUAGE)
            set(QT_I18N_SOURCE_LANGUAGE en)
        endif()
        if(_nt_setup_I18N_TRANSLATED_LANGUAGES)
            set(QT_I18N_TRANSLATED_LANGUAGES ${_nt_setup_I18N_TRANSLATED_LANGUAGES})
        endif()
    endmacro()
endif()

if(NOT COMMAND qt_finalize_target)
    function(qt_finalize_target target)
        if(ANDROID AND TARGET ${target} AND NOT TARGET ${target}_apk)
            nt_android_add_apk(${target})
        endif()
    endfunction()
endif()
if(NOT COMMAND qt6_finalize_target)
    function(qt6_finalize_target)
        qt_finalize_target(${ARGV})
    endfunction()
endif()
