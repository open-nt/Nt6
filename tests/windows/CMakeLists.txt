# MIT License - see LICENSE
#
# Tests of the Windows port, a project of their own as check.sh does not build for Windows. From Linux:
#
#   cmake -S tests/windows -B build-windows-tests -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/nt-mingw-w64.toolchain.cmake
#   cmake --build build-windows-tests
#   cd build-windows-tests && wine ./nt_windows_core_tests.exe && wine ./nt_windows_network_tests.exe && \
#       wine ./nt_windows_gui_tests.exe
#
# The GUI test needs a display. Text needs a font in C:\windows\Fonts, which a new Wine prefix may not have.

cmake_minimum_required(VERSION 3.16)
project(nt_windows_tests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(../.. nt)

add_executable(nt_windows_core_tests core.cpp)
target_link_libraries(nt_windows_core_tests PRIVATE Nt::Core ws2_32)

add_executable(nt_windows_gui_tests gui.cpp)
target_link_libraries(nt_windows_gui_tests PRIVATE Nt::Widgets)

add_executable(nt_windows_network_tests network.cpp)
target_link_libraries(nt_windows_network_tests PRIVATE Nt::Network Nt::WebSockets)
