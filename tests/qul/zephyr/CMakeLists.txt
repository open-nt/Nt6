# MIT License - see LICENSE
#
# A Qt for MCUs application on Zephyr: its QML is compiled to C++ by ntqmltocpp on the host and runs on Nt Quick
# Ultralite. Build it for the MIMXRT1170-EVKB with the RK055HDMIPI4MA0 display:
#
#   west build -b mimxrt1170_evk@B/mimxrt1176/cm7 --shield rk055hdmipi4ma0 tests/qul/zephyr -d build-qul -- \
#       -DNT_QMLTOCPP=<native build>/ntqmltocpp
#
# or for the emulated Cortex-M55 board of QEMU, where it draws on the RAM display of the Nt GUI test
# (tests/zephyr/gui/src/ram_display.c), is touched through the input subsystem, checks what the display got, and
# prints "Nt Quick Ultralite on Zephyr: PASS":
#
#   west build -b mps3/corstone300/an547 tests/qul/zephyr -d build-qul -- -DNT_QMLTOCPP=<native build>/ntqmltocpp
#   tests/zephyr/gui/run.sh build-qul 120 "Nt Quick Ultralite on Zephyr"
cmake_minimum_required(VERSION 3.20)

# The checkout of Nt that this file is in is the Zephyr module, unless NT_ROOT names another.
get_filename_component(_nt_default_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(NT_ROOT "${_nt_default_root}" CACHE PATH "A checkout of Nt, used as a Zephyr module")
list(APPEND ZEPHYR_EXTRA_MODULES ${NT_ROOT})
# The binding of the RAM display (nt,ram-display), which the emulated board's overlay uses.
list(APPEND DTS_ROOT ${NT_ROOT}/tests/zephyr/gui)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(nt_qul_zephyr LANGUAGES C CXX)

if(CONFIG_BOARD_MPS3_CORSTONE300_AN547)
    # The test drives the scene, touches it and checks the pixels on the display.
    target_sources(app PRIVATE main_emulated.cpp ${NT_ROOT}/tests/zephyr/gui/src/ram_display.c)
    target_include_directories(app PRIVATE ${NT_ROOT}/tests/zephyr/gui/src)
    qul_add_target(app QML_FILES main.qml)
else()
    qul_add_target(app QML_FILES main.qml GENERATE_ENTRYPOINT)
endif()
