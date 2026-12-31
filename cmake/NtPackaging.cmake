# MIT License - see LICENSE
#
# CPack configuration: .deb for Debian and Ubuntu, .rpm for Enterprise Linux and
# Fedora, and .pkg.tar.zst for Arch Linux.
#
#   cmake -S . -B build
#   cmake --build build
#   cpack --config build/CPackConfig.cmake            # format chosen from /etc/os-release
#   cpack --config build/CPackConfig.cmake -G DEB     # or RPM, or External (pacman)
#
#   cpack --config build/CPackConfig.cmake -G IFW     # a graphical installer, made by Nt Installer
#
# Packages are built on the distribution they are for, so that dependencies and
# the C++ runtime match. packaging/build-packages.sh does that in containers.

# What this machine is: Ubuntu 24.04 gives NT_OS_ID=ubuntu, NT_OS_VERSION_ID=24.04.
set(NT_OS_ID "")
set(NT_OS_ID_LIKE "")
set(NT_OS_VERSION_ID "")
if(EXISTS /etc/os-release)
    file(STRINGS /etc/os-release os_release)
    foreach(line IN LISTS os_release)
        if(line MATCHES "^ID=\"?([^\"]*)\"?$")
            set(NT_OS_ID "${CMAKE_MATCH_1}")
        elseif(line MATCHES "^ID_LIKE=\"?([^\"]*)\"?$")
            set(NT_OS_ID_LIKE "${CMAKE_MATCH_1}")
        elseif(line MATCHES "^VERSION_ID=\"?([^\"]*)\"?$")
            set(NT_OS_VERSION_ID "${CMAKE_MATCH_1}")
        endif()
    endforeach()
endif()
set(distro_names "${NT_OS_ID} ${NT_OS_ID_LIKE}")

if(NOT CPACK_GENERATOR)
    if(distro_names MATCHES "debian|ubuntu")
        set(CPACK_GENERATOR DEB)
    elseif(distro_names MATCHES "rhel|fedora|centos|rocky|almalinux")
        set(CPACK_GENERATOR RPM)
    elseif(distro_names MATCHES "arch")
        set(CPACK_GENERATOR External)
    else()
        set(CPACK_GENERATOR TGZ)
    endif()
endif()

# Packages install under /usr, whatever prefix a plain "cmake --install" would use.
if(NOT CPACK_PACKAGING_INSTALL_PREFIX)
    if(CMAKE_INSTALL_PREFIX STREQUAL "/usr/local")
        set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
    else()
        set(CPACK_PACKAGING_INSTALL_PREFIX ${CMAKE_INSTALL_PREFIX})
    endif()
endif()

set(CPACK_PACKAGE_NAME nt6)
# The VERSION file may carry a pre-release suffix (6.0.0-rc1). Each package format
# spells it its own way, so the release sorts before 6.0.0: dpkg and rpm use a tilde,
# and pacman, which forbids hyphens in pkgver, an underscore.
set(CPACK_PACKAGE_VERSION ${NT_VERSION})
# Only the first hyphen after MAJOR.MINOR.PATCH becomes a tilde (6.0.0-rc.4 -> 6.0.0~rc.4):
# dpkg would read the hyphen as the start of the Debian revision and sort the pre-release
# above 6.0.0. Git tags, release and asset names keep the SemVer spelling.
string(REGEX REPLACE "^([0-9]+\\.[0-9]+\\.[0-9]+)-" "\\1~" CPACK_DEBIAN_PACKAGE_VERSION "${NT_VERSION}")
string(REPLACE "-" "~" CPACK_RPM_PACKAGE_VERSION "${NT_VERSION}")
string(REPLACE "-" "_" CPACK_NT_PACMAN_VERSION "${NT_VERSION}")
set(CPACK_PACKAGE_VENDOR "Nt contributors")
set(CPACK_PACKAGE_CONTACT "Nt contributors <noreply@github.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/open-nt/Nt6")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "MIT-licensed clean-room implementation of the Qt 6 API")
set(CPACK_PACKAGE_DESCRIPTION
    "Nt is a small, MIT-licensed, clean-room implementation of the Qt 6 API, built module by module. It is not affiliated with The Qt Company.")
set(CPACK_RESOURCE_FILE_LICENSE ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE)
set(CPACK_STRIP_FILES ON)
# Each library and each tool is a component (see NtInstall.cmake). The packages of the distributions are made of
# groups of them, one package for each group: Development (libnt6-dev, nt6-devel), Tools (nt6-tools), Linguist
# (nt6-linguist: ntlupdate, ntlrelease, ntlconvert and the window ntlinguist), Designer (nt6-designer: ntdesigner and the NtDesigner
# library), TsnPlanner (nt6-tsnplanner: the window nttsnplanner) and Markdown (nt6-markdown: the window ntmarkdown). The
# installer shows them one by one.
include(CPackComponent)
set(CPACK_COMPONENTS_GROUPING ONE_PER_GROUP)
cpack_add_component_group(Development DISPLAY_NAME "Libraries" EXPANDED
    DESCRIPTION "The Nt libraries, each with its headers and its part of the CMake package.")
cpack_add_component_group(Tools DISPLAY_NAME "Tools" EXPANDED
    DESCRIPTION "The programs of Nt.")
cpack_add_component_group(Linguist DISPLAY_NAME "Nt Linguist"
    DESCRIPTION "ntlupdate, ntlrelease and ntlconvert, the tools that translate an application, and ntlinguist, the translator's window.")
cpack_add_component_group(Designer DISPLAY_NAME "Nt Designer"
    DESCRIPTION "ntdesigner, the form editor for Qt Widgets Designer forms, and the NtDesigner library.")
cpack_add_component_group(TsnPlanner DISPLAY_NAME "Nt TSN Planner"
    DESCRIPTION "nttsnplanner, the window that plans the gate schedule, traffic classes and streams of a TSN interface.")
cpack_add_component_group(Markdown DISPLAY_NAME "Nt Markdown Viewer"
    DESCRIPTION "ntmarkdown, the window that shows Markdown documents in tabs, with Mermaid diagrams, and edits them.")
cpack_add_component(Base GROUP Development REQUIRED DISPLAY_NAME "CMake package"
    DESCRIPTION "find_package(Nt6) and the CMake functions of Nt (qt_add_executable(), moc and rcc).")
foreach(_nt_component IN LISTS NT_LIBRARY_COMPONENTS)
    string(REGEX REPLACE "^Nt" "" _nt_module "${_nt_component}")
    if(_nt_component STREQUAL "NtCore")
        set(_nt_required REQUIRED)
    else()
        set(_nt_required)
    endif()
    set(_nt_group Development)
    if(_nt_component STREQUAL "NtDesigner")
        set(_nt_group Designer)
    endif()
    cpack_add_component(${_nt_component} GROUP ${_nt_group} ${_nt_required} DISPLAY_NAME "Nt ${_nt_module}"
        DEPENDS Base ${NT_COMPONENT_DEPENDS_${_nt_component}})
endforeach()
foreach(_nt_component IN LISTS NT_TOOL_COMPONENTS)
    # A project that finds Nt runs ntmoc and ntrcc.
    if(_nt_component MATCHES "^Tool_(ntmoc|ntrcc)$")
        set(_nt_required REQUIRED)
    else()
        set(_nt_required)
    endif()
    set(_nt_group Tools)
    if(_nt_component MATCHES "^Tool_ntl(update|release|convert|inguist)$")
        set(_nt_group Linguist)
    elseif(_nt_component STREQUAL "Tool_ntdesigner")
        set(_nt_group Designer)
    elseif(_nt_component STREQUAL "Tool_nttsnplanner")
        set(_nt_group TsnPlanner)
    elseif(_nt_component STREQUAL "Tool_ntmarkdown")
        set(_nt_group Markdown)
    endif()
    cpack_add_component(${_nt_component} GROUP ${_nt_group} ${_nt_required} DISPLAY_NAME "${_nt_component}")
endforeach()
set(CPACK_COMPONENTS_ALL Base ${NT_LIBRARY_COMPONENTS} ${NT_TOOL_COMPONENTS})
# Nt Material Symbols is a package of its own: its icons are Google's, under Apache 2.0, and nothing else holds them.
if(TARGET NtMaterialSymbols)
    list(APPEND CPACK_COMPONENTS_ALL MaterialSymbols)
    cpack_add_component(MaterialSymbols DISPLAY_NAME "Nt Material Symbols")
endif()
# So is Nt Brand Icons: the logos of Simple Icons are CC0, and the logos themselves are trademarks of their owners.
if(TARGET NtBrandIcons)
    list(APPEND CPACK_COMPONENTS_ALL BrandIcons)
    cpack_add_component(BrandIcons DISPLAY_NAME "Nt Brand Icons")
endif()
# And Nt Font Awesome: the fonts are Font Awesome Free (SIL OFL 1.1, icons CC BY 4.0).
if(TARGET NtFontAwesome)
    list(APPEND CPACK_COMPONENTS_ALL FontAwesome)
    cpack_add_component(FontAwesome DISPLAY_NAME "Nt Font Awesome")
endif()
# And Nt Icon Packs: fonts of Lucide (ISC), Material Design Icons (Apache-2.0), Phosphor and Tabler (MIT) and Codicons (CC-BY-4.0).
if(TARGET NtIconPacks)
    list(APPEND CPACK_COMPONENTS_ALL IconPacks)
    cpack_add_component(IconPacks DISPLAY_NAME "Nt Icon Packs")
endif()

# Debian and Ubuntu: libnt6-dev, nt6-tools, nt6-linguist, nt6-designer, nt6-tsnplanner and the icon packages.
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_RELEASE "1")
if(NT_OS_ID STREQUAL "ubuntu")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1~ubuntu${NT_OS_VERSION_ID}")
elseif(NT_OS_ID STREQUAL "debian")
    set(CPACK_DEBIAN_PACKAGE_RELEASE "1~deb${NT_OS_VERSION_ID}")
endif()
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_NAME libnt6-dev)
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_DEPENDS "libc6-dev, libssl-dev, libxcb1-dev, libfreetype-dev, libfontconfig-dev, libharfbuzz-dev, zlib1g-dev, libzstd-dev, libsqlite3-dev, libjpeg-dev, libvulkan-dev")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_RECOMMENDS "cmake, g++ | clang")
set(CPACK_DEBIAN_DEVELOPMENT_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION_SUMMARY} (development files)")
set(CPACK_DEBIAN_TOOLS_PACKAGE_NAME nt6-tools)
set(CPACK_DEBIAN_TOOLS_PACKAGE_SECTION devel)
set(CPACK_DEBIAN_TOOLS_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_TOOLS_DESCRIPTION "ntmoc, ntrcc, ntuic, ntsb and ntpaths, moc, rcc, uic, qsb and qtpaths replacements, and ndoc, a documentation generator, for Nt")

set(CPACK_DEBIAN_LINGUIST_PACKAGE_NAME nt6-linguist)
set(CPACK_DEBIAN_LINGUIST_PACKAGE_SECTION devel)
set(CPACK_DEBIAN_LINGUIST_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_LINGUIST_PACKAGE_RECOMMENDS "libnt6-dev")
set(CPACK_DEBIAN_LINGUIST_DESCRIPTION
    "Nt Linguist: ntlupdate, ntlrelease and ntlconvert, lupdate, lrelease and lconvert replacements for Nt, and ntlinguist, the translator's window")

set(CPACK_DEBIAN_DESIGNER_PACKAGE_NAME nt6-designer)
set(CPACK_DEBIAN_DESIGNER_PACKAGE_SECTION devel)
set(CPACK_DEBIAN_DESIGNER_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_DESIGNER_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_DESIGNER_DESCRIPTION
    "Nt Designer: ntdesigner, a form editor for Qt Widgets Designer forms (.ui files), and the NtDesigner library")

# The planner is a program for network engineers, not for developers: it needs none of the development files.
set(CPACK_DEBIAN_TSNPLANNER_PACKAGE_NAME nt6-tsnplanner)
set(CPACK_DEBIAN_TSNPLANNER_PACKAGE_SECTION net)
set(CPACK_DEBIAN_TSNPLANNER_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_TSNPLANNER_PACKAGE_SUGGESTS "iproute2, ethtool, linuxptp")
set(CPACK_DEBIAN_TSNPLANNER_DESCRIPTION
    "Nt TSN Planner: nttsnplanner, a window that plans the gate schedule (IEEE 802.1Qbv), traffic classes and streams of a time-sensitive network interface, with a guide to TSN, and writes the taprio and ethtool commands of Linux")

# The viewer is for anyone who reads Markdown, not only for developers: it needs none of the development files.
set(CPACK_DEBIAN_MARKDOWN_PACKAGE_NAME nt6-markdown)
set(CPACK_DEBIAN_MARKDOWN_PACKAGE_SECTION text)
set(CPACK_DEBIAN_MARKDOWN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_MARKDOWN_DESCRIPTION
    "Nt Markdown Viewer: ntmarkdown, a window that shows Markdown documents in tabs, with GitHub's tables and task lists and Mermaid diagrams (flowcharts, sequence, class, state and ER diagrams, Gantt and pie charts) drawn in place, and edits their source")

set(CPACK_DEBIAN_MATERIALSYMBOLS_PACKAGE_NAME nt6-material-symbols)
set(CPACK_DEBIAN_MATERIALSYMBOLS_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_MATERIALSYMBOLS_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_MATERIALSYMBOLS_DESCRIPTION
    "Nt Material Symbols: Google's Material Symbols icons for Nt (icons under Apache-2.0, not MIT)")

set(CPACK_DEBIAN_BRANDICONS_PACKAGE_NAME nt6-brand-icons)
set(CPACK_DEBIAN_BRANDICONS_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_BRANDICONS_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_BRANDICONS_DESCRIPTION
    "Nt Brand Icons: logos of social networks, operating systems and Linux distributions for Nt (Simple Icons, CC0; trademarks of their owners)")

set(CPACK_DEBIAN_FONTAWESOME_PACKAGE_NAME nt6-fontawesome)
set(CPACK_DEBIAN_FONTAWESOME_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_FONTAWESOME_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_FONTAWESOME_DESCRIPTION
    "Nt Font Awesome: the Font Awesome Free icon fonts for Nt (SIL OFL 1.1 and CC BY 4.0, not MIT)")

set(CPACK_DEBIAN_ICONPACKS_PACKAGE_NAME nt6-icon-packs)
set(CPACK_DEBIAN_ICONPACKS_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_ICONPACKS_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_ICONPACKS_DESCRIPTION
    "Nt Icon Packs: Lucide, Material Design, Phosphor, Tabler, Codicons, Eva, Simple Line and Bootstrap icon fonts for Nt (ISC, Apache-2.0, MIT and CC-BY-4.0, not MIT only)")

# Enterprise Linux and Fedora: nt6-devel, nt6-tools, nt6-linguist, nt6-designer, nt6-tsnplanner, nt6-markdown and the
# icon packages.
set(CPACK_RPM_COMPONENT_INSTALL ON)
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
# CPack has no license for each component, so the tag says it by the name of the package, which the spec has set before
# it: nt6-material-symbols holds Google's icons under Apache 2.0, and every other package is MIT. (Single quotes only:
# CPack does not escape double quotes in the values that it writes to its configuration.)
set(CPACK_RPM_PACKAGE_LICENSE
    "%{lua: if rpm.expand('%{name}') == 'nt6-material-symbols' then print('MIT AND Apache-2.0') elseif rpm.expand('%{name}') == 'nt6-brand-icons' then print('MIT AND CC0-1.0') elseif rpm.expand('%{name}') == 'nt6-fontawesome' then print('MIT AND OFL-1.1 AND CC-BY-4.0') elseif rpm.expand('%{name}') == 'nt6-icon-packs' then print('MIT AND ISC AND Apache-2.0 AND CC-BY-4.0') else print('MIT') end}")
set(CPACK_RPM_PACKAGE_RELEASE "1")
set(CPACK_RPM_PACKAGE_RELEASE_DIST ON)
set(CPACK_RPM_PACKAGE_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
set(CPACK_RPM_DEVELOPMENT_PACKAGE_NAME nt6-devel)
set(CPACK_RPM_DEVELOPMENT_PACKAGE_GROUP "Development/Libraries")
set(CPACK_RPM_DEVELOPMENT_PACKAGE_REQUIRES "glibc-devel, openssl-devel, libxcb-devel, freetype-devel, fontconfig-devel, harfbuzz-devel, zlib-devel, libzstd-devel, sqlite-devel, libjpeg-turbo-devel, vulkan-headers")
set(CPACK_RPM_DEVELOPMENT_PACKAGE_SUMMARY "${CPACK_PACKAGE_DESCRIPTION_SUMMARY} (development files)")
set(CPACK_RPM_TOOLS_PACKAGE_NAME nt6-tools)
set(CPACK_RPM_TOOLS_PACKAGE_GROUP "Development/Tools")
set(CPACK_RPM_TOOLS_PACKAGE_SUMMARY "ntmoc, ntrcc, ntuic, ntsb, ntpaths and ndoc for Nt")
set(CPACK_RPM_LINGUIST_PACKAGE_NAME nt6-linguist)
set(CPACK_RPM_LINGUIST_PACKAGE_GROUP "Development/Tools")
set(CPACK_RPM_LINGUIST_PACKAGE_SUMMARY "ntlupdate, ntlrelease, ntlconvert and ntlinguist for Nt")
set(CPACK_RPM_DESIGNER_PACKAGE_NAME nt6-designer)
set(CPACK_RPM_DESIGNER_PACKAGE_GROUP "Development/Tools")
set(CPACK_RPM_DESIGNER_PACKAGE_SUMMARY "ntdesigner, a form editor for Qt Widgets Designer forms, for Nt")
set(CPACK_RPM_DESIGNER_PACKAGE_REQUIRES "nt6-devel = ${CPACK_RPM_PACKAGE_VERSION}")
set(CPACK_RPM_TSNPLANNER_PACKAGE_NAME nt6-tsnplanner)
set(CPACK_RPM_TSNPLANNER_PACKAGE_GROUP "Applications/Internet")
set(CPACK_RPM_TSNPLANNER_PACKAGE_SUMMARY "nttsnplanner, a planner for the gate schedules and streams of TSN interfaces, for Nt")
set(CPACK_RPM_MARKDOWN_PACKAGE_NAME nt6-markdown)
set(CPACK_RPM_MARKDOWN_PACKAGE_GROUP "Applications/Text")
set(CPACK_RPM_MARKDOWN_PACKAGE_SUMMARY "ntmarkdown, a Markdown viewer and editor with Mermaid diagrams, for Nt")
set(CPACK_RPM_MATERIALSYMBOLS_PACKAGE_NAME nt6-material-symbols)
set(CPACK_RPM_MATERIALSYMBOLS_PACKAGE_GROUP "Development/Libraries")
set(CPACK_RPM_MATERIALSYMBOLS_PACKAGE_SUMMARY "Material Symbols icons for Nt (icons under Apache-2.0, not MIT)")
set(CPACK_RPM_MATERIALSYMBOLS_PACKAGE_REQUIRES "nt6-devel = ${CPACK_RPM_PACKAGE_VERSION}")
set(CPACK_RPM_BRANDICONS_PACKAGE_NAME nt6-brand-icons)
set(CPACK_RPM_BRANDICONS_PACKAGE_GROUP "Development/Libraries")
set(CPACK_RPM_BRANDICONS_PACKAGE_SUMMARY "Brand logos for Nt (Simple Icons, CC0; trademarks of their owners)")
set(CPACK_RPM_BRANDICONS_PACKAGE_REQUIRES "nt6-devel = ${CPACK_RPM_PACKAGE_VERSION}")
set(CPACK_RPM_FONTAWESOME_PACKAGE_NAME nt6-fontawesome)
set(CPACK_RPM_FONTAWESOME_PACKAGE_GROUP "Development/Libraries")
set(CPACK_RPM_FONTAWESOME_PACKAGE_SUMMARY "Font Awesome Free fonts for Nt (SIL OFL 1.1 and CC BY 4.0, not MIT)")
set(CPACK_RPM_FONTAWESOME_PACKAGE_REQUIRES "nt6-devel = ${CPACK_RPM_PACKAGE_VERSION}")
set(CPACK_RPM_ICONPACKS_PACKAGE_NAME nt6-icon-packs)
set(CPACK_RPM_ICONPACKS_PACKAGE_GROUP "Development/Libraries")
set(CPACK_RPM_ICONPACKS_PACKAGE_SUMMARY "Lucide, Material Design Icons, Phosphor, Tabler and Codicons fonts for Nt (ISC, Apache-2.0, MIT, CC-BY-4.0)")
set(CPACK_RPM_ICONPACKS_PACKAGE_REQUIRES "nt6-devel = ${CPACK_RPM_PACKAGE_VERSION}")
# Directories that belong to the system or to other packages.
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/cmake
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/doc
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/applications
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/icons
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps)

# Arch Linux: CPack has no pacman generator, so the External generator calls
# NtPacman.cmake, which writes nt6-<version>-<release>-<arch>.pkg.tar.zst.
set(CPACK_EXTERNAL_ENABLE_STAGING ON)
set(CPACK_EXTERNAL_PACKAGE_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtPacman.cmake)
set(CPACK_EXTERNAL_REQUESTED_VERSIONS 1.0)
set(CPACK_NT_PACMAN_RELEASE 1)
set(CPACK_NT_PACMAN_DEPENDS "gcc-libs;glibc;openssl;libxcb;freetype2;fontconfig;harfbuzz;zlib;zstd;libjpeg-turbo;vulkan-headers")
set(CPACK_NT_PACMAN_OPTDEPENDS "cmake: build projects that use Nt")
set(CPACK_NT_PACMAN_ARCH ${CMAKE_SYSTEM_PROCESSOR})

# The installer: CPack's IFW generator writes the configuration and the packages of the Qt Installer Framework,
# and Nt's own tools make the installer from them (ntbinarycreator, with ntinstallerbase as its program). It
# installs for one user, under the home directory, with no root rights; "cmake --build build --target installer"
# makes it.
if(TARGET ntbinarycreator AND TARGET ntinstallerbase)
    set(CPACK_IFW_BINARYCREATOR_EXECUTABLE ${CMAKE_CURRENT_BINARY_DIR}/ntbinarycreator)
    set(CPACK_IFW_INSTALLERBASE_EXECUTABLE ${CMAKE_CURRENT_BINARY_DIR}/ntinstallerbase)
    # The tools are not built when CMake configures, so they cannot be asked: this is the version of the
    # framework whose files they read.
    set(CPACK_IFW_FRAMEWORK_VERSION_FORCED 4.6.1)
    set(CPACK_IFW_PACKAGE_NAME "Nt")
    set(CPACK_IFW_PACKAGE_TITLE "Nt ${NT_VERSION} Setup")
    set(CPACK_IFW_PACKAGE_PUBLISHER "${CPACK_PACKAGE_VENDOR}")
    set(CPACK_IFW_PRODUCT_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
    set(CPACK_IFW_PACKAGE_LOGO ${CMAKE_CURRENT_SOURCE_DIR}/assets/nt-logo.png)
    set(CPACK_IFW_PACKAGE_WINDOW_ICON ${CMAKE_CURRENT_SOURCE_DIR}/assets/nt-logo.png)
    set(CPACK_IFW_TARGET_DIRECTORY "@HomeDir@/Nt/${NT_VERSION}")
    set(CPACK_IFW_PACKAGE_MAINTENANCE_TOOL_NAME "maintenancetool")
    set(CPACK_IFW_PACKAGE_WIZARD_DEFAULT_WIDTH 800)
    set(CPACK_IFW_PACKAGE_WIZARD_DEFAULT_HEIGHT 560)
    include(CPackIFW)
    cpack_ifw_configure_component_group(Development SORTING_PRIORITY 90
        LICENSES "MIT License" ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE)
    # The CMake package goes with every library, and is not shown.
    cpack_ifw_configure_component(Base VIRTUAL FORCED_INSTALLATION)

    # In the installer the libraries are sorted into kinds, as Qt's installer sorts its own; a library that is
    # in none of them is under Additional Libraries. Each tool goes with the library it serves and is not shown.
    set(_nt_kinds Essentials Tools Graphics Icons Connectivity Multimedia Location Embedded Simulation Installer Additional)
    set(_nt_kind_Essentials_name "Essentials")
    set(_nt_kind_Essentials Core Gui Widgets Network Concurrent TaskTree Sql Xml StateMachine Scxml UiTools Test QuickTest)
    # The programs with a window or a workflow of their own: Nt Designer (shown by its library, NtDesigner),
    # Nt Linguist, which has no library: ntlupdate stands for it, and the other two tools go with it; its window,
    # ntlinguist, is shown beside it; the TSN Planner, nttsnplanner; and the Markdown Viewer, ntmarkdown.
    set(_nt_kind_Tools_name "Tools")
    set(_nt_kind_Tools Designer Tool_ntlupdate Tool_ntlinguist Tool_nttsnplanner Tool_ntmarkdown)
    set(_nt_kind_Graphics_name "Graphics and Charts")
    set(_nt_kind_Graphics Svg SvgWidgets Pdf PdfWidgets OpenGL OpenGLWidgets Charts PrintSupport Qml Quick QuickWidgets LabsPlatform Quick3D Gltf Barcode)
    set(_nt_kind_Icons_name "Icons")
    set(_nt_kind_Icons Icons Flags MaterialSymbols BrandIcons FontAwesome IconPacks)
    set(_nt_kind_Connectivity_name "Connectivity")
    set(_nt_kind_Connectivity DBus Bluetooth HttpServer WebSockets NetworkAuth WebChannel WebChannelQuick Coap Yang Netconf Restconf Mqtt Protobuf ProtobufWellKnownTypes Grpc RemoteObjects SerialPort SerialBus Cast ZeroConf)
    set(_nt_kind_Multimedia_name "Multimedia")
    set(_nt_kind_Multimedia Multimedia MultimediaWidgets TextToSpeech FM FMQml Gamepad Feedback)
    set(_nt_kind_Location_name "Location and Sensors")
    set(_nt_kind_Location Positioning Location LocationWidgets Sensors)
    set(_nt_kind_Embedded_name "Embedded and Devices")
    set(_nt_kind_Embedded Gpio Device Tsn WaylandCompositor)
    set(_nt_kind_Simulation_name "Simulation")
    set(_nt_kind_Simulation Twin Comms TwinNetwork)
    set(_nt_kind_Installer_name "Installer Framework")
    set(_nt_kind_Installer Installer InstallerGui)
    set(_nt_kind_Additional_name "Additional Libraries")
    set(_nt_kind_Additional)
    set(_nt_tool_ntmoc NtCore)
    set(_nt_tool_ntrcc NtCore)
    set(_nt_tool_ndoc NtCore)
    set(_nt_tool_ntpaths NtCore)
    set(_nt_tool_ntuic NtCore)
    set(_nt_tool_ntdesigner NtDesigner)
    set(_nt_tool_ntlrelease Tool_ntlupdate)
    set(_nt_tool_ntlconvert Tool_ntlupdate)
    set(_nt_tool_ntprotobufgen NtProtobuf)
    set(_nt_tool_ntgrpcgen NtGrpc)
    set(_nt_tool_ntrepc NtRemoteObjects)
    set(_nt_tool_ntinstallerbase NtInstaller)
    set(_nt_tool_ntbinarycreator NtInstaller)
    set(_nt_tool_ntarchivegen NtInstaller)
    set(_nt_tool_ntgltfview NtGltf)
    set(_nt_tool_ntsb NtGui)
    # ntcast (a test card) and ntdisplayemu (an emulator for testing) stay out of the installer.
    set(_nt_ifw_components Base)
    set(_nt_icon_components MaterialSymbols BrandIcons FontAwesome IconPacks)
    set(_nt_ifw_settings "")
    foreach(_nt_component IN LISTS NT_LIBRARY_COMPONENTS _nt_icon_components)
        if(NOT _nt_component IN_LIST CPACK_COMPONENTS_ALL)
            continue()
        endif()
        string(REGEX REPLACE "^Nt" "" _nt_module "${_nt_component}")
        set(_nt_kind Additional)
        foreach(_nt_candidate IN LISTS _nt_kinds)
            if(_nt_module IN_LIST _nt_kind_${_nt_candidate})
                set(_nt_kind ${_nt_candidate})
            endif()
        endforeach()
        list(APPEND _nt_kind_${_nt_kind}_members ${_nt_component})
        set(_nt_kind_of_${_nt_component} ${_nt_kind})
        list(APPEND _nt_ifw_components ${_nt_component})
    endforeach()
    if("Tool_ntlupdate" IN_LIST NT_TOOL_COMPONENTS)
        list(APPEND _nt_kind_Tools_members Tool_ntlupdate)
        set(_nt_kind_of_Tool_ntlupdate Tools)
        list(APPEND _nt_ifw_components Tool_ntlupdate)
        # Selected: qt_add_translations() needs it.
        cpack_ifw_configure_component(Tool_ntlupdate DEFAULT TRUE DISPLAY_NAME "Nt Linguist"
            DESCRIPTION "The translation tools: ntlupdate collects the texts of the sources into TS files, ntlrelease compiles them into .qm files and ntlconvert converts them (XLIFF, PO, phrase books).")
    endif()
    # ntlinguist, the translator's window, is an option of its own beside them.
    if("Tool_ntlinguist" IN_LIST NT_TOOL_COMPONENTS)
        list(APPEND _nt_kind_Tools_members Tool_ntlinguist)
        set(_nt_kind_of_Tool_ntlinguist Tools)
        list(APPEND _nt_ifw_components Tool_ntlinguist)
        cpack_ifw_configure_component(Tool_ntlinguist DEFAULT TRUE DISPLAY_NAME "Nt Linguist window (ntlinguist)"
            DESCRIPTION "ntlinguist, the translator's window: it opens TS files side by side, edits, checks and finishes their translations, with guesses from the other messages, as Qt Linguist does.")
    endif()
    # nttsnplanner, the TSN Planner, is a program of its own: it needs no library to be selected.
    if("Tool_nttsnplanner" IN_LIST NT_TOOL_COMPONENTS)
        list(APPEND _nt_kind_Tools_members Tool_nttsnplanner)
        set(_nt_kind_of_Tool_nttsnplanner Tools)
        list(APPEND _nt_ifw_components Tool_nttsnplanner)
        cpack_ifw_configure_component(Tool_nttsnplanner DEFAULT TRUE DISPLAY_NAME "Nt TSN Planner (nttsnplanner)"
            DESCRIPTION "nttsnplanner plans the gate schedule (IEEE 802.1Qbv), traffic classes and streams of a time-sensitive network interface, checks them, teaches TSN in its guide and writes the taprio and ethtool commands of Linux.")
    endif()
    # ntmarkdown, the Markdown Viewer, is a program of its own too.
    if("Tool_ntmarkdown" IN_LIST NT_TOOL_COMPONENTS)
        list(APPEND _nt_kind_Tools_members Tool_ntmarkdown)
        set(_nt_kind_of_Tool_ntmarkdown Tools)
        list(APPEND _nt_ifw_components Tool_ntmarkdown)
        cpack_ifw_configure_component(Tool_ntmarkdown DEFAULT TRUE DISPLAY_NAME "Nt Markdown Viewer (ntmarkdown)"
            DESCRIPTION "ntmarkdown shows Markdown documents in tabs, with GitHub's tables and task lists and Mermaid diagrams (flowcharts, sequence, class, state and ER diagrams, Gantt and pie charts) drawn in place, in light or dark, and edits their source.")
    endif()
    set(_nt_kind_priority 100)
    foreach(_nt_kind IN LISTS _nt_kinds)
        if(NOT _nt_kind_${_nt_kind}_members)
            continue()
        endif()
        string(TOUPPER "Kind${_nt_kind}" _nt_group)
        string(APPEND _nt_ifw_settings
            "set(CPACK_COMPONENT_GROUP_${_nt_group}_DISPLAY_NAME \"${_nt_kind_${_nt_kind}_name}\")\n"
            "set(CPACK_COMPONENT_GROUP_${_nt_group}_PARENT_GROUP \"Development\")\n"
            "set(CPACK_IFW_COMPONENT_GROUP_${_nt_group}_SORTING_PRIORITY \"${_nt_kind_priority}\")\n")
        math(EXPR _nt_kind_priority "${_nt_kind_priority} - 1")
        # Within a kind, in the order of the list above.
        set(_nt_priority 100)
        foreach(_nt_module IN LISTS _nt_kind_${_nt_kind})
            foreach(_nt_component Nt${_nt_module} ${_nt_module})
                if(_nt_component IN_LIST _nt_kind_${_nt_kind}_members)
                    string(TOUPPER "${_nt_component}" _nt_upper)
                    string(APPEND _nt_ifw_settings
                        "set(CPACK_IFW_COMPONENT_${_nt_upper}_SORTING_PRIORITY \"${_nt_priority}\")\n")
                    math(EXPR _nt_priority "${_nt_priority} - 1")
                endif()
            endforeach()
        endforeach()
        foreach(_nt_component IN LISTS _nt_kind_${_nt_kind}_members)
            string(TOUPPER "${_nt_component}" _nt_upper)
            string(APPEND _nt_ifw_settings "set(CPACK_COMPONENT_${_nt_upper}_GROUP \"Kind${_nt_kind}\")\n")
        endforeach()
    endforeach()
    foreach(_nt_component IN LISTS NT_LIBRARY_COMPONENTS)
        string(REGEX REPLACE "^Nt" "" _nt_module "${_nt_component}")
        if(_nt_component STREQUAL "NtCore")
            set(_nt_options FORCED_INSTALLATION)
        elseif(_nt_module IN_LIST _nt_kind_Essentials)
            set(_nt_options DEFAULT TRUE)
        else()
            set(_nt_options DEFAULT FALSE)
        endif()
        set(_nt_text "The Nt ${_nt_module} library: the classes of Qt ${_nt_module}, their headers and Nt6::${_nt_module}.")
        if(_nt_module STREQUAL "Designer")
            set(_nt_text "Nt Designer, the form editor for Qt Widgets Designer forms (.ui files), and the NtDesigner library and the interfaces of the custom widget plugins under it.")
        endif()
        set(_nt_tools)
        foreach(_nt_tool IN LISTS NT_TOOL_COMPONENTS)
            string(REGEX REPLACE "^Tool_" "" _nt_tool "${_nt_tool}")
            if(_nt_tool_${_nt_tool} STREQUAL _nt_component)
                list(APPEND _nt_tools ${_nt_tool})
            endif()
        endforeach()
        if(_nt_tools)
            list(JOIN _nt_tools ", " _nt_tool_names)
            string(APPEND _nt_text " With ${_nt_tool_names}.")
        endif()
        cpack_ifw_configure_component(${_nt_component} ${_nt_options}
            DISPLAY_NAME "Nt ${_nt_module}" DESCRIPTION "${_nt_text}")
    endforeach()
    foreach(_nt_component IN LISTS NT_TOOL_COMPONENTS)
        string(REGEX REPLACE "^Tool_" "" _nt_tool "${_nt_component}")
        if(NOT _nt_tool_${_nt_tool} OR NOT _nt_tool_${_nt_tool} IN_LIST _nt_ifw_components)
            continue()
        endif()
        cpack_ifw_configure_component(${_nt_component} VIRTUAL DISPLAY_NAME "${_nt_tool}")
        list(APPEND _nt_ifw_components ${_nt_component})
        string(TOUPPER "${_nt_tool_${_nt_tool}}" _nt_upper)
        string(TOUPPER "${_nt_component}" _nt_tool_upper)
        string(APPEND _nt_ifw_settings
            "list(APPEND CPACK_COMPONENT_${_nt_upper}_DEPENDS \"${_nt_component}\")\n"
            "set(CPACK_COMPONENT_${_nt_tool_upper}_GROUP \"Kind${_nt_kind_of_${_nt_tool_${_nt_tool}}}\")\n")
    endforeach()
    # The icon libraries hold the work of others: each shows its license.
    cpack_ifw_configure_component(MaterialSymbols DEFAULT FALSE DISPLAY_NAME "Nt Material Symbols"
        DESCRIPTION "Google's Material Symbols as a library of icons (Apache License 2.0)."
        LICENSES "Apache License 2.0 (Material Symbols)" ${CMAKE_CURRENT_SOURCE_DIR}/third_party/material-symbols/LICENSE)
    cpack_ifw_configure_component(BrandIcons DEFAULT FALSE DISPLAY_NAME "Nt Brand Icons"
        DESCRIPTION "The logos of Simple Icons as a library and a font (CC0; the logos are trademarks of their owners)."
        LICENSES "CC0 1.0 (Simple Icons)" ${CMAKE_CURRENT_SOURCE_DIR}/third_party/simple-icons/LICENSE)
    cpack_ifw_configure_component(FontAwesome DEFAULT FALSE DISPLAY_NAME "Nt Font Awesome"
        DESCRIPTION "Font Awesome Free as a library of icons (fonts SIL OFL 1.1, icons CC BY 4.0)."
        LICENSES "Font Awesome Free License" ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fontawesome-free/LICENSE)
    cpack_ifw_configure_component(IconPacks DEFAULT FALSE DISPLAY_NAME "Nt Icon Packs"
        DESCRIPTION "Lucide, Material Design Icons, Phosphor, Tabler and more icon fonts, each under its own license."
        LICENSES "Licenses of the icon packs" ${CMAKE_CURRENT_SOURCE_DIR}/third_party/icon-packs/README.md)
    foreach(_nt_component IN LISTS _nt_icon_components)
        string(TOUPPER "${_nt_component}" _nt_upper)
        # Only for the installer, where they are in a group: CPack's IFW generator crashes on a component outside
        # any group that depends on one in a group, which is what these are for the other generators.
        if(_nt_component MATCHES "^(MaterialSymbols|BrandIcons)$")
            string(APPEND _nt_ifw_settings "set(CPACK_COMPONENT_${_nt_upper}_DEPENDS Base NtCore NtGui NtSvg)\n")
        else()
            string(APPEND _nt_ifw_settings "set(CPACK_COMPONENT_${_nt_upper}_DEPENDS Base NtCore NtGui)\n")
        endif()
    endforeach()
    list(JOIN _nt_ifw_components ";" _nt_ifw_list)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/NtCPackProject.cmake
"# Generated by cmake/NtPackaging.cmake: what CPack reads for each generator.
if(CPACK_GENERATOR STREQUAL \"IFW\")
    # One package for each component, in the tree of kinds, and not one for each group.
    set(CPACK_COMPONENTS_GROUPING IGNORE)
    # bin, lib and include right in the folder the user chooses, not under usr.
    set(CPACK_PACKAGING_INSTALL_PREFIX \"/\")
    set(CPACK_COMPONENT_GROUP_DEVELOPMENT_DISPLAY_NAME \"Nt ${NT_VERSION}\")
    set(CPACK_COMPONENTS_ALL \"${_nt_ifw_list}\")
${_nt_ifw_settings}endif()
")
    set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_CURRENT_BINARY_DIR}/NtCPackProject.cmake)
    add_custom_target(installer
        COMMAND ${CMAKE_CPACK_COMMAND} -G IFW --config ${CMAKE_CURRENT_BINARY_DIR}/CPackConfig.cmake
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
        COMMENT "Making the Nt installer with CPack"
        VERBATIM USES_TERMINAL)
endif()

include(CPack)
