# MIT License - see LICENSE
#
# Tests of the macOS port, a project of their own as check.sh does not build for macOS. On a Mac:
#
#   cmake -S tests/macos -B build-macos-tests -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-macos-tests
#   build-macos-tests/nt_macos_core_tests && build-macos-tests/nt_macos_gui_tests
#
# nt_macos_app is a small app bundle: .github/workflows/macos.yml runs ntmacdeployqt on it to make a .dmg, and
# checks the disk image.

cmake_minimum_required(VERSION 3.21)
project(nt_macos_tests LANGUAGES C CXX OBJCXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(../.. nt)

add_executable(nt_macos_core_tests core.cpp)
target_link_libraries(nt_macos_core_tests PRIVATE Nt::Core Nt::Network)

add_executable(nt_macos_gui_tests gui.cpp)
target_link_libraries(nt_macos_gui_tests PRIVATE Nt::Widgets Nt::Test)

add_executable(nt_macos_app MACOSX_BUNDLE app.cpp)
set_target_properties(nt_macos_app PROPERTIES
    OUTPUT_NAME "Nt Hello"
    MACOSX_BUNDLE_BUNDLE_NAME "Nt Hello"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.opennt.hello"
    MACOSX_BUNDLE_BUNDLE_VERSION "1.0"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0")
target_link_libraries(nt_macos_app PRIVATE Nt::Widgets)
