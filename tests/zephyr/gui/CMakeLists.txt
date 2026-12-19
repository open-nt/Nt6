# MIT License - see LICENSE
#
# Nt GUI on Zephyr, on an emulated board: a self-checking application that shows widgets on a display held in RAM
# (src/ram_display.c), touches, types and clicks on them through the input subsystem, and reads back what the display
# got. It prints "Nt GUI on Zephyr: PASS" when every check passes. See run.sh for the board and the emulator:
#
#   west build -b mps3/corstone300/an547 tests/zephyr/gui -d build-gui
#   tests/zephyr/gui/run.sh build-gui
#
# With --extra-conf keyboard.conf it builds src/keyboard.cpp instead, the test of Nt Virtual Keyboard.
cmake_minimum_required(VERSION 3.20)

# The checkout of Nt that this file is in is the Zephyr module, unless NT_ROOT names another.
get_filename_component(_nt_default_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(NT_ROOT "${_nt_default_root}" CACHE PATH "A checkout of Nt, used as a Zephyr module")
list(APPEND ZEPHYR_EXTRA_MODULES ${NT_ROOT})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(nt_zephyr_gui_test LANGUAGES C CXX)

target_sources(app PRIVATE src/ram_display.c)
target_link_libraries(app PRIVATE Nt::Widgets)
if(CONFIG_NT_VIRTUALKEYBOARD)
    # keyboard.conf: the keyboard test, which reaches the keys of the panel through its private headers.
    target_sources(app PRIVATE src/keyboard.cpp)
    target_include_directories(app PRIVATE ${NT_ROOT}/src/virtualkeyboard ${NT_ROOT}/src/gui)
    target_link_libraries(app PRIVATE Nt::VirtualKeyboard)
else()
    target_sources(app PRIVATE src/main.cpp)
endif()
