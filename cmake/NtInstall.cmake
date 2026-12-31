# MIT License - see LICENSE
#
# Install rules and the CMake package (find_package(Nt6)).
#
# Headers go to <prefix>/include/nt6 so that Nt can sit next to a real Qt without
# clashing. Each library is a component of its own, Nt<Module> (NtCore, NtGui, ...): its library, its headers
# and Nt6<Module>Targets.cmake, which find_package(Nt6) reads if it is there. So is each tool, by its name
# (Tool_ntmoc, Tool_ntrcc, Tool_ndoc, ...). The Base component holds the rest of the CMake package. Grouped, they make
# the packages of the distributions (see NtPackaging.cmake):
#
#   Development  Base and the libraries: headers, static or shared libraries, CMake package
#   Tools        ntmoc, ntrcc, ntqmltocpp, ndoc, ntpaths, ntuic, ntlupdate, ntlrelease, ntlconvert, ntdisplayemu, ntcast, ntinstallerbase, ntbinarycreator, ntarchivegen, ntsb and, with Vulkan, ntgltfview
#
# and, apart from them, IconPacks (Nt Icon Packs: fonts of Lucide, Material Design Icons, Phosphor, Tabler and Codicons), FontAwesome (Nt Font Awesome: Font Awesome Free, SIL OFL and CC BY 4.0), BrandIcons (Nt Brand Icons: Simple Icons logos, CC0, trademarks of their owners; the copyright
# file says so) and MaterialSymbols: Nt Material Symbols, whose icons are Google's and licensed under Apache 2.0,
# not MIT. Everything of it, the CMake targets file and the license among it, is in that component alone, so that the
# others hold nothing under that license and work without it.
#
# The lists NT_LIBRARY_COMPONENTS and NT_TOOL_COMPONENTS name the components, and NT_COMPONENT_DEPENDS_<component>
# the libraries that a library needs, for the installer.

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(NT_INSTALL_INCLUDEDIR ${CMAKE_INSTALL_INCLUDEDIR}/nt6)
set(NT_INSTALL_CMAKEDIR ${CMAKE_INSTALL_LIBDIR}/cmake/Nt6)

if(WIN32)
    # The application manifest that every program gets, as in the build tree (see NtCore in CMakeLists.txt).
    install(FILES cmake/windows/nt.rc cmake/windows/nt.manifest
        DESTINATION ${NT_INSTALL_CMAKEDIR}/windows
        COMPONENT NtCore)
    target_sources(NtCore INTERFACE
        "$<INSTALL_INTERFACE:$<$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>:$<INSTALL_PREFIX>/${NT_INSTALL_CMAKEDIR}/windows/nt.rc>>")
endif()

set(NT_MODULES Core Network Gpio SerialPort Sql DBus Bluetooth HttpServer WebSockets NetworkAuth WebChannel WebChannelQuick Coap Yang Netconf Restconf Gui Widgets VirtualKeyboard Svg SvgWidgets Pdf PdfWidgets PrintSupport Charts OpenGL OpenGLWidgets Qml Quick FM FMQml Gamepad Gltf Quick3D Barcode Flags Icons Positioning PositioningQuick Location LocationWidgets LocationQuick TextToSpeech Sensors SensorsQuick Protobuf ProtobufWellKnownTypes Grpc RemoteObjects SerialBus Mqtt Cast ZeroConf Installer Device Feedback Twin Comms TwinNetwork Tsn Multimedia MultimediaWidgets MultimediaQuick Concurrent TaskTree Xml StateMachine Scxml UiTools Designer InstallerGui Test QuickTest QuickWidgets LabsPlatform WaylandCompositor QuickUltralite)
set(NT_INSTALL_MODULES)
foreach(module IN LISTS NT_MODULES)
    # A cross build for Android leaves out some modules (see doc/android.h), and macOS keeps the modules that are not
    # ported yet out of the default build (see doc/macos.h), as Windows does (see doc/windows.h).
    if(TARGET Nt${module})
        get_target_property(_nt_excluded Nt${module} EXCLUDE_FROM_ALL)
        if(_nt_excluded)
            continue()
        endif()
        list(APPEND NT_INSTALL_MODULES ${module})
    endif()
endforeach()

# What each library links of the others, and from that the order in which Nt6Config.cmake reads their files.
set(NT_LIBRARY_COMPONENTS)
foreach(module IN LISTS NT_INSTALL_MODULES)
    get_target_property(_nt_links Nt${module} LINK_LIBRARIES)
    get_target_property(_nt_interface Nt${module} INTERFACE_LINK_LIBRARIES)
    string(REGEX MATCHALL "Nt(::)?[A-Za-z0-9]+" _nt_names "${_nt_links};${_nt_interface}")
    set(NT_COMPONENT_DEPENDS_Nt${module})
    foreach(_nt_name IN LISTS _nt_names)
        string(REGEX REPLACE "^Nt(::)?" "" _nt_name "${_nt_name}")
        if(NOT _nt_name STREQUAL module AND _nt_name IN_LIST NT_INSTALL_MODULES)
            list(APPEND NT_COMPONENT_DEPENDS_Nt${module} Nt${_nt_name})
        endif()
    endforeach()
    list(REMOVE_DUPLICATES NT_COMPONENT_DEPENDS_Nt${module})
    list(APPEND NT_LIBRARY_COMPONENTS Nt${module})
endforeach()
set(NT_EXPORT_ORDER)
set(_nt_left ${NT_INSTALL_MODULES})
while(_nt_left)
    set(_nt_placed FALSE)
    foreach(module IN LISTS _nt_left)
        set(_nt_ready TRUE)
        foreach(_nt_dependency IN LISTS NT_COMPONENT_DEPENDS_Nt${module})
            string(REGEX REPLACE "^Nt" "" _nt_dependency "${_nt_dependency}")
            if(NOT _nt_dependency IN_LIST NT_EXPORT_ORDER)
                set(_nt_ready FALSE)
            endif()
        endforeach()
        if(_nt_ready)
            list(APPEND NT_EXPORT_ORDER ${module})
            list(REMOVE_ITEM _nt_left ${module})
            set(_nt_placed TRUE)
        endif()
    endforeach()
    if(NOT _nt_placed)
        message(FATAL_ERROR "The Nt libraries ${_nt_left} depend on each other in a circle")
    endif()
endwhile()

foreach(module IN LISTS NT_INSTALL_MODULES)
    set_target_properties(Nt${module} PROPERTIES EXPORT_NAME ${module})
    set(_nt_targets Nt${module})
    if(module STREQUAL "UiTools" AND TARGET NtUiPlugin)
        # Qt6::UiPlugin is exported with Nt UI Tools, whose component ships the headers.
        set_target_properties(NtUiPlugin PROPERTIES EXPORT_NAME UiPlugin)
        list(APPEND _nt_targets NtUiPlugin)
    endif()
    if(module STREQUAL "QuickUltralite" AND TARGET NtQuickUltraliteHeadless)
        # Nt Quick Ultralite and its platform link each other, so they are exported together.
        set_target_properties(NtQuickUltraliteHeadless PROPERTIES EXPORT_NAME QuickUltraliteHeadless)
        list(APPEND _nt_targets NtQuickUltraliteHeadless)
    endif()
    if(module STREQUAL "Gui" AND TARGET freetype)
        # Nt GUI for Android is built with a FreeType of its own, which the static library needs when it is linked.
        set_target_properties(freetype PROPERTIES EXPORT_NAME freetype)
        list(APPEND _nt_targets freetype)
    endif()
    install(TARGETS ${_nt_targets}
        EXPORT Nt6${module}Targets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT Nt${module}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT Nt${module})
    if(IS_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/Qt${module})
        install(DIRECTORY include/Qt${module}
            DESTINATION ${NT_INSTALL_INCLUDEDIR}
            COMPONENT Nt${module}
            PATTERN "*_p.h" EXCLUDE)
    endif()
    install(EXPORT Nt6${module}Targets
        NAMESPACE Nt6::
        DESTINATION ${NT_INSTALL_CMAKEDIR}
        COMPONENT Nt${module})
endforeach()

# QQuickStyle (QtQuickControls2) ships with Nt Quick, which has the controls.
if(TARGET NtQuick)
    install(DIRECTORY include/QtQuickControls2
        DESTINATION ${NT_INSTALL_INCLUDEDIR}
        COMPONENT NtQuick)
endif()

# The interfaces of the custom widget plugins of Designer (QtUiPlugin) ship with Nt UI Tools, which loads the plugins.
if(TARGET NtUiTools)
    install(DIRECTORY include/QtUiPlugin
        DESTINATION ${NT_INSTALL_INCLUDEDIR}
        COMPONENT NtUiTools)
endif()

# The tools, one component each; those that CMake code uses are exported, each in a file of its own.
set(NT_TOOL_COMPONENTS)
set(NT_TOOL_EXPORTS)
if(NOT CMAKE_CROSSCOMPILING)
    foreach(_nt_tool ntmoc ntrcc ndoc ntpaths ntprotobufgen ntgrpcgen ntrepc ntuic ntlupdate ntlrelease ntlconvert ntlinguist ntdesigner ntdisplayemu ntcast ntinstallerbase ntbinarycreator ntarchivegen ntgltfview ntsb nttsnplanner ntmarkdown ntmacdeployqt ntqmltocpp)
        if(NOT TARGET ${_nt_tool})
            continue()
        endif()
        get_target_property(_nt_excluded ${_nt_tool} EXCLUDE_FROM_ALL)
        if(_nt_excluded)
            continue()
        endif()
        # Tool_<name>: component names do not tell case apart, and ntcast is not NtCast.
        list(APPEND NT_TOOL_COMPONENTS Tool_${_nt_tool})
        if(_nt_tool MATCHES "^(ntmoc|ntrcc|ndoc|ntprotobufgen|ntgrpcgen|ntrepc|ntuic|ntlupdate|ntlrelease|ntlconvert|ntqmltocpp)$")
            string(REGEX REPLACE "^nt(.)" "\\1" _nt_export "${_nt_tool}")
            set_target_properties(${_nt_tool} PROPERTIES EXPORT_NAME ${_nt_export})
            install(TARGETS ${_nt_tool}
                EXPORT Nt6Tool${_nt_export}Targets
                RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT Tool_${_nt_tool})
            install(EXPORT Nt6Tool${_nt_export}Targets
                NAMESPACE Nt6::
                DESTINATION ${NT_INSTALL_CMAKEDIR}
                COMPONENT Tool_${_nt_tool})
            list(APPEND NT_TOOL_EXPORTS Tool${_nt_export})
        else()
            install(TARGETS ${_nt_tool} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT Tool_${_nt_tool})
        endif()
    endforeach()
endif()
# What Nt6Config.cmake reads: the tools, then the libraries in the order of their dependencies.
set(NT_EXPORT_PARTS ${NT_TOOL_EXPORTS} ${NT_EXPORT_ORDER})

# The headers of the well-known types are generated by ntprotobufgen.
if(TARGET NtProtobufWellKnownTypes AND NOT WIN32)
    install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/generated/QtProtobufWellKnownTypes/
        DESTINATION ${NT_INSTALL_INCLUDEDIR}/QtProtobufWellKnownTypes
        COMPONENT NtProtobufWellKnownTypes
        FILES_MATCHING PATTERN "*.qpb.h")
endif()

# qconfig.h is generated; qassoc_p.h is private, but qmap.h and qhash.h include it.
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/generated/QtCore/qconfig.h include/QtCore/qassoc_p.h
    DESTINATION ${NT_INSTALL_INCLUDEDIR}/QtCore
    COMPONENT NtCore)
# The code that ntprotobufgen writes includes qprotobufcodec_p.h, so a project that runs the generator against an
# installed Nt needs it, although it is private.
if(TARGET NtProtobuf)
    install(FILES include/QtProtobuf/qprotobufcodec_p.h
        DESTINATION ${NT_INSTALL_INCLUDEDIR}/QtProtobuf
        COMPONENT NtProtobuf)
endif()
# One icon of Nt Icons follows an ISC licensed one of Lucide: the notice goes with the headers.
install(FILES assets/icons/NOTICE.md
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-icons
    COMPONENT Base)

if(TARGET NtMaterialSymbols AND NOT WIN32)
    set_target_properties(NtMaterialSymbols PROPERTIES EXPORT_NAME MaterialSymbols)
    install(TARGETS NtMaterialSymbols
        EXPORT Nt6MaterialSymbolsTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT MaterialSymbols
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT MaterialSymbols)
    install(DIRECTORY include/QtMaterialSymbols
        DESTINATION ${NT_INSTALL_INCLUDEDIR}
        COMPONENT MaterialSymbols)
    install(EXPORT Nt6MaterialSymbolsTargets
        NAMESPACE Nt6::
        DESTINATION ${NT_INSTALL_CMAKEDIR}
        COMPONENT MaterialSymbols)
    # The copyright file that Debian wants says what is under which license, and holds the text of both.
    file(READ third_party/material-symbols/README.md _nt_symbols_readme)
    file(READ third_party/material-symbols/LICENSE _nt_symbols_apache)
    file(READ LICENSE _nt_symbols_mit)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/material-symbols.copyright
"Nt Material Symbols.

The icons (Material Symbols, by Google) are licensed under the Apache License, Version 2.0.
The code of the library is licensed under the MIT License, like the rest of Nt.

==== About the icons ====

${_nt_symbols_readme}
==== Apache License, Version 2.0 (the icons) ====

${_nt_symbols_apache}
==== MIT License (the code) ====

${_nt_symbols_mit}")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/material-symbols.copyright
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-material-symbols
        RENAME copyright
        COMPONENT MaterialSymbols)
    install(FILES third_party/material-symbols/LICENSE third_party/material-symbols/README.md
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-material-symbols
        COMPONENT MaterialSymbols)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/material-symbols/README.md)
endif()

if(TARGET NtBrandIcons AND NOT WIN32)
    set_target_properties(NtBrandIcons PROPERTIES EXPORT_NAME BrandIcons)
    install(TARGETS NtBrandIcons
        EXPORT Nt6BrandIconsTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT BrandIcons
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT BrandIcons)
    install(DIRECTORY include/QtBrandIcons
        DESTINATION ${NT_INSTALL_INCLUDEDIR}
        COMPONENT BrandIcons)
    install(EXPORT Nt6BrandIconsTargets
        NAMESPACE Nt6::
        DESTINATION ${NT_INSTALL_CMAKEDIR}
        COMPONENT BrandIcons)
    file(READ third_party/simple-icons/README.md _nt_brands_readme)
    file(READ third_party/simple-icons/DISCLAIMER.md _nt_brands_disclaimer)
    file(READ third_party/simple-icons/LICENSE _nt_brands_cc0)
    file(READ LICENSE _nt_brands_mit)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/brand-icons.copyright
"Nt Brand Icons.

The logos (Simple Icons) are dedicated to the public domain under CC0 1.0 Universal. The logos themselves are trademarks of
their owners. The code of the library is licensed under the MIT License, like the rest of Nt.

==== About the logos ====

${_nt_brands_readme}
==== Disclaimer of Simple Icons ====

${_nt_brands_disclaimer}
==== CC0 1.0 Universal (the logo files) ====

${_nt_brands_cc0}
==== MIT License (the code) ====

${_nt_brands_mit}")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/brand-icons.copyright
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-brand-icons
        RENAME copyright
        COMPONENT BrandIcons)
    install(FILES third_party/simple-icons/LICENSE third_party/simple-icons/README.md third_party/simple-icons/DISCLAIMER.md
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-brand-icons
        COMPONENT BrandIcons)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons/README.md)
endif()

if(TARGET NtFontAwesome AND NOT WIN32)
    set_target_properties(NtFontAwesome PROPERTIES EXPORT_NAME FontAwesome)
    install(TARGETS NtFontAwesome
        EXPORT Nt6FontAwesomeTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT FontAwesome
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT FontAwesome)
    install(DIRECTORY include/QtFontAwesome
        DESTINATION ${NT_INSTALL_INCLUDEDIR}
        COMPONENT FontAwesome)
    install(EXPORT Nt6FontAwesomeTargets
        NAMESPACE Nt6::
        DESTINATION ${NT_INSTALL_CMAKEDIR}
        COMPONENT FontAwesome)
    file(READ third_party/fontawesome-free/README.md _nt_fa_readme)
    file(READ third_party/fontawesome-free/LICENSE _nt_fa_license)
    file(READ LICENSE _nt_fa_mit)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/fontawesome.copyright
"Nt Font Awesome.

The fonts (Font Awesome Free, by Fonticons, Inc.) are licensed under the SIL Open Font License 1.1, and the icons in them
under Creative Commons Attribution 4.0. The code of the library is licensed under the MIT License, like the rest of Nt.

==== About the fonts ====

${_nt_fa_readme}
==== Font Awesome Free License (the fonts and icons) ====

${_nt_fa_license}
==== MIT License (the code) ====

${_nt_fa_mit}")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/fontawesome.copyright
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-fontawesome
        RENAME copyright
        COMPONENT FontAwesome)
    install(FILES third_party/fontawesome-free/LICENSE third_party/fontawesome-free/README.md
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-fontawesome
        COMPONENT FontAwesome)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fontawesome-free/README.md)
endif()

if(TARGET NtIconPacks AND NOT WIN32)
    set_target_properties(NtIconPacks PROPERTIES EXPORT_NAME IconPacks)
    install(TARGETS NtIconPacks
        EXPORT Nt6IconPacksTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT IconPacks
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT IconPacks)
    install(DIRECTORY include/QtIconPacks
        DESTINATION ${NT_INSTALL_INCLUDEDIR}
        COMPONENT IconPacks)
    install(EXPORT Nt6IconPacksTargets
        NAMESPACE Nt6::
        DESTINATION ${NT_INSTALL_CMAKEDIR}
        COMPONENT IconPacks)
    # The copyright file holds the license of every project that is compiled in, and that of the code.
    file(READ third_party/icon-packs/README.md _nt_packs_readme)
    file(READ LICENSE _nt_packs_mit)
    set(_nt_packs_licenses)
    foreach(_nt_pack_source IN LISTS _nt_pack_sources)
        foreach(_nt_pack_license LICENSE LICENSE-CODE)
            if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/third_party/icon-packs/${_nt_pack_source}/${_nt_pack_license})
                file(READ third_party/icon-packs/${_nt_pack_source}/${_nt_pack_license} _nt_pack_text)
                string(APPEND _nt_packs_licenses "==== ${_nt_pack_source}: ${_nt_pack_license} ====\n\n${_nt_pack_text}\n")
            endif()
        endforeach()
        install(DIRECTORY third_party/icon-packs/${_nt_pack_source}/
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-icon-packs/${_nt_pack_source}
            COMPONENT IconPacks
            FILES_MATCHING PATTERN "LICENSE*")
    endforeach()
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/icon-packs.copyright
"Nt Icon Packs.

The icon fonts are the work of other projects (Lucide, Material Design Icons, Phosphor, Tabler, Codicons), each under its
own license, which follow. The code of the library is licensed under the MIT License, like the rest of Nt.

==== About the fonts ====

${_nt_packs_readme}
${_nt_packs_licenses}
==== MIT License (the code) ====

${_nt_packs_mit}")
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/icon-packs.copyright
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-icon-packs
        RENAME copyright
        COMPONENT IconPacks)
    install(FILES third_party/icon-packs/README.md
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-icon-packs
        COMPONENT IconPacks)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/icon-packs/README.md)
endif()

configure_package_config_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Nt6Config.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/Nt6Config.cmake
    INSTALL_DESTINATION ${NT_INSTALL_CMAKEDIR})
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/Nt6ConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
if(NT_ANDROID)
    set(NT_HOST_TOOLS_DIR_FOR_TOOLCHAIN "${_nt_host_dir}")
    configure_file(${CMAKE_CURRENT_SOURCE_DIR}/cmake/nt-android.toolchain.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/nt-android.toolchain.cmake @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/nt-android.toolchain.cmake
        DESTINATION ${NT_INSTALL_CMAKEDIR} COMPONENT Base)
    install(FILES cmake/android/NtActivity.java cmake/android/NtManifestMerge.java cmake/android/NtBundle.java DESTINATION ${NT_INSTALL_CMAKEDIR}/android COMPONENT Base)
    # Qt 6 projects find Nt under Qt's own package name.
    configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Qt6Config.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/Qt6Config.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Qt6)
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/Qt6ConfigVersion.cmake
        VERSION 6.8.0
        COMPATIBILITY AnyNewerVersion)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/Qt6Config.cmake ${CMAKE_CURRENT_BINARY_DIR}/Qt6ConfigVersion.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Qt6
        COMPONENT Base)
endif()
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/Nt6Config.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/Nt6ConfigVersion.cmake
    cmake/NtMoc.cmake
    cmake/NtRcc.cmake
    cmake/NtUic.cmake
    cmake/NtQul.cmake
    cmake/NtProtobuf.cmake
    cmake/NtGrpc.cmake
    cmake/NtRemoteObjects.cmake
    cmake/NtLinguist.cmake
    cmake/NtLinguistProject.cmake
    cmake/NtDoc.cmake
    cmake/NtAndroid.cmake
    cmake/NtAndroidApk.cmake
    DESTINATION ${NT_INSTALL_CMAKEDIR}
    COMPONENT Base)

# Debian wants /usr/share/doc/<package>/copyright in every package.
install(FILES LICENSE
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/libnt6-dev
    RENAME copyright
    COMPONENT Base)
if(TARGET ntmoc AND NOT CMAKE_CROSSCOMPILING)
    install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-tools
        RENAME copyright
        COMPONENT Tool_ntmoc)
endif()
if(TARGET ntlupdate AND NOT CMAKE_CROSSCOMPILING)
    install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-linguist
        RENAME copyright
        COMPONENT Tool_ntlupdate)
endif()
if(TARGET ntdesigner AND NOT CMAKE_CROSSCOMPILING)
    install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-designer
        RENAME copyright
        COMPONENT Tool_ntdesigner)
endif()
if(TARGET nttsnplanner AND NOT CMAKE_CROSSCOMPILING)
    install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-tsnplanner
        RENAME copyright
        COMPONENT Tool_nttsnplanner)
endif()
if(TARGET ntmarkdown AND NOT CMAKE_CROSSCOMPILING)
    install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/doc/nt6-markdown
        RENAME copyright
        COMPONENT Tool_ntmarkdown)
endif()
# The desktop tools on the desktops of Linux and the BSDs: their desktop entries, which open their files, and their
# icons under the name of each entry (so that each package holds its own file): the tool's own icon from
# assets/tool-icons, drawn like the Nt logo, or the Nt logo itself.
if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT CMAKE_CROSSCOMPILING)
    foreach(_nt_tool ntlinguist ntdesigner ntgltfview nttsnplanner ntmarkdown)
        if(NOT TARGET ${_nt_tool})
            continue()
        endif()
        install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/tools/${_nt_tool}/org.open_nt.${_nt_tool}.desktop
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
            COMPONENT Tool_${_nt_tool})
        set(_nt_icon ${CMAKE_CURRENT_SOURCE_DIR}/assets/tool-icons/${_nt_tool}.svg)
        if(NOT EXISTS ${_nt_icon})
            set(_nt_icon ${CMAKE_CURRENT_SOURCE_DIR}/assets/nt-logo.svg)
        endif()
        install(FILES ${_nt_icon}
            DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps
            RENAME org.open_nt.${_nt_tool}.svg
            COMPONENT Tool_${_nt_tool})
        # A hicolor theme with an icon-theme.cache that predates these icons hides them from GTK, which trusts the
        # cache while the theme folder itself is unchanged: refresh it on a plain install into a live prefix. A
        # package (DESTDIR, or a staging prefix with no cache) leaves that to the package manager's triggers.
        install(CODE "
            set(_nt_hicolor \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor\")
            if(\"\$ENV{DESTDIR}\" STREQUAL \"\" AND EXISTS \"\${_nt_hicolor}/icon-theme.cache\")
                find_program(_nt_gtk_update_icon_cache NAMES gtk-update-icon-cache gtk4-update-icon-cache)
                if(_nt_gtk_update_icon_cache)
                    execute_process(COMMAND \${_nt_gtk_update_icon_cache} -q -t -f \${_nt_hicolor})
                endif()
            endif()"
            COMPONENT Tool_${_nt_tool})
    endforeach()
endif()

# "make uninstall" removes the files listed in install_manifest*.txt.
set(NT_UNINSTALL_KEEP_DIRS
    ${CMAKE_INSTALL_FULL_BINDIR}
    ${CMAKE_INSTALL_FULL_LIBDIR}
    ${CMAKE_INSTALL_FULL_INCLUDEDIR}
    ${CMAKE_INSTALL_FULL_DATAROOTDIR}
    ${CMAKE_INSTALL_FULL_DATAROOTDIR}/doc
    ${CMAKE_INSTALL_FULL_DATAROOTDIR}/applications
    ${CMAKE_INSTALL_FULL_DATAROOTDIR}/icons
    ${CMAKE_INSTALL_FULL_DATAROOTDIR}/icons/hicolor
    ${CMAKE_INSTALL_FULL_DATAROOTDIR}/icons/hicolor/scalable
    ${CMAKE_INSTALL_FULL_DATAROOTDIR}/icons/hicolor/scalable/apps
    ${CMAKE_INSTALL_FULL_LIBDIR}/cmake)
if(NOT TARGET uninstall)
    add_custom_target(uninstall
        COMMAND ${CMAKE_COMMAND}
            -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -DPREFIX=${CMAKE_INSTALL_PREFIX}
            "-DKEEP_DIRS=${NT_UNINSTALL_KEEP_DIRS}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtUninstall.cmake
        COMMENT "Removing installed files"
        VERBATIM)
endif()
