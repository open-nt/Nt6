# MIT License - see LICENSE
#
# A Qt for MCUs application on Zephyr: its QML is compiled to C++ by ntqmltocpp on the host and runs on Nt Quick
# Ultralite. Build it for the MIMXRT1170-EVKB with the RK055HDMIPI4MA0 display:
#
#   west build -b mimxrt1170_evk@B/mimxrt1176/cm7 tests/qul/zephyr -- -DSHIELD=rk055hdmipi4ma0 \
#       -DZEPHYR_EXTRA_MODULES=$PWD -DNT_QMLTOCPP=<native build>/ntqmltocpp
#
# or for native_sim/native/64, where it draws on a dummy display and prints PASS when the scene has run:
#
#   west build -b native_sim/native/64 tests/qul/zephyr -t run -- -DZEPHYR_EXTRA_MODULES=$PWD \
#       -DNT_QMLTOCPP=<native build>/ntqmltocpp
cmake_minimum_required(VERSION 3.20)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(nt_qul_zephyr LANGUAGES C CXX)

if(CONFIG_BOARD_NATIVE_SIM)
    # The test drives the scene and checks it, then exits.
    target_sources(app PRIVATE main_native.cpp)
    qul_add_target(app QML_FILES main.qml)
else()
    qul_add_target(app QML_FILES main.qml GENERATE_ENTRYPOINT)
endif()
