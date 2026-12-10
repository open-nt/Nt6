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
set(CPACK_COMPONENTS_ALL Development Tools)
# Nt Material Symbols is a package of its own: its icons are Google's, under Apache 2.0, and nothing else holds them.
if(TARGET NtMaterialSymbols)
    list(APPEND CPACK_COMPONENTS_ALL MaterialSymbols)
endif()
# So is Nt Brand Icons: the logos of Simple Icons are CC0, and the logos themselves are trademarks of their owners.
if(TARGET NtBrandIcons)
    list(APPEND CPACK_COMPONENTS_ALL BrandIcons)
endif()
# And Nt Font Awesome: the fonts are Font Awesome Free (SIL OFL 1.1, icons CC BY 4.0).
if(TARGET NtFontAwesome)
    list(APPEND CPACK_COMPONENTS_ALL FontAwesome)
endif()
# And Nt Icon Packs: fonts of Lucide (ISC), Material Design Icons (Apache-2.0), Phosphor and Tabler (MIT) and Codicons (CC-BY-4.0).
if(TARGET NtIconPacks)
    list(APPEND CPACK_COMPONENTS_ALL IconPacks)
endif()

# Debian and Ubuntu: libnt6-dev and nt6-tools.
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
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_DEPENDS "libc6-dev, libssl-dev, libxcb1-dev, libfreetype-dev, libfontconfig-dev, zlib1g-dev, libzstd-dev, libsqlite3-dev")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_RECOMMENDS "cmake, g++ | clang")
set(CPACK_DEBIAN_DEVELOPMENT_PACKAGE_DESCRIPTION "${CPACK_PACKAGE_DESCRIPTION_SUMMARY} (development files)")
set(CPACK_DEBIAN_TOOLS_PACKAGE_NAME nt6-tools)
set(CPACK_DEBIAN_TOOLS_PACKAGE_SECTION devel)
set(CPACK_DEBIAN_TOOLS_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_TOOLS_PACKAGE_DESCRIPTION "ntmoc, ntrcc, ntuic and ntpaths, moc, rcc, uic and qtpaths replacements, and ndoc, a documentation generator, for Nt")

set(CPACK_DEBIAN_MATERIALSYMBOLS_PACKAGE_NAME nt6-material-symbols)
set(CPACK_DEBIAN_MATERIALSYMBOLS_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_MATERIALSYMBOLS_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_MATERIALSYMBOLS_PACKAGE_DESCRIPTION
    "Nt Material Symbols: Google's Material Symbols icons for Nt (icons under Apache-2.0, not MIT)")

set(CPACK_DEBIAN_BRANDICONS_PACKAGE_NAME nt6-brand-icons)
set(CPACK_DEBIAN_BRANDICONS_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_BRANDICONS_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_BRANDICONS_PACKAGE_DESCRIPTION
    "Nt Brand Icons: logos of social networks, operating systems and Linux distributions for Nt (Simple Icons, CC0; trademarks of their owners)")

set(CPACK_DEBIAN_FONTAWESOME_PACKAGE_NAME nt6-fontawesome)
set(CPACK_DEBIAN_FONTAWESOME_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_FONTAWESOME_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_FONTAWESOME_PACKAGE_DESCRIPTION
    "Nt Font Awesome: the Font Awesome Free icon fonts for Nt (SIL OFL 1.1 and CC BY 4.0, not MIT)")

set(CPACK_DEBIAN_ICONPACKS_PACKAGE_NAME nt6-icon-packs)
set(CPACK_DEBIAN_ICONPACKS_PACKAGE_SECTION libdevel)
set(CPACK_DEBIAN_ICONPACKS_PACKAGE_DEPENDS
    "libnt6-dev (= ${CPACK_DEBIAN_PACKAGE_VERSION}-${CPACK_DEBIAN_PACKAGE_RELEASE})")
set(CPACK_DEBIAN_ICONPACKS_PACKAGE_DESCRIPTION
    "Nt Icon Packs: Lucide, Material Design, Phosphor, Tabler, Codicons, Eva, Simple Line and Bootstrap icon fonts for Nt (ISC, Apache-2.0, MIT and CC-BY-4.0, not MIT only)")

# Enterprise Linux and Fedora: nt6-devel, nt6-tools and nt6-material-symbols.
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
set(CPACK_RPM_DEVELOPMENT_PACKAGE_REQUIRES "glibc-devel, openssl-devel, libxcb-devel, freetype-devel, fontconfig-devel, zlib-devel, libzstd-devel, sqlite-devel")
set(CPACK_RPM_DEVELOPMENT_PACKAGE_SUMMARY "${CPACK_PACKAGE_DESCRIPTION_SUMMARY} (development files)")
set(CPACK_RPM_TOOLS_PACKAGE_NAME nt6-tools)
set(CPACK_RPM_TOOLS_PACKAGE_GROUP "Development/Tools")
set(CPACK_RPM_TOOLS_PACKAGE_SUMMARY "ntmoc, ntrcc, ntuic, ntpaths and ndoc for Nt")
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
    ${CPACK_PACKAGING_INSTALL_PREFIX}/${CMAKE_INSTALL_DATAROOTDIR}/doc)

# Arch Linux: CPack has no pacman generator, so the External generator calls
# NtPacman.cmake, which writes nt6-<version>-<release>-<arch>.pkg.tar.zst.
set(CPACK_EXTERNAL_ENABLE_STAGING ON)
set(CPACK_EXTERNAL_PACKAGE_SCRIPT ${CMAKE_CURRENT_SOURCE_DIR}/cmake/NtPacman.cmake)
set(CPACK_EXTERNAL_REQUESTED_VERSIONS 1.0)
set(CPACK_NT_PACMAN_RELEASE 1)
set(CPACK_NT_PACMAN_DEPENDS "gcc-libs;glibc;openssl;libxcb;freetype2;fontconfig;zlib;zstd")
set(CPACK_NT_PACMAN_OPTDEPENDS "cmake: build projects that use Nt")
set(CPACK_NT_PACMAN_ARCH ${CMAKE_SYSTEM_PROCESSOR})

include(CPack)
