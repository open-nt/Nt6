# MIT License - see LICENSE
#
# Nt widgets on a board's own display and touch screen: a few widgets that report on the console what was touched,
# for a first look at the display platform on hardware. On the i.MX RT1170 evaluation kit, with NXP's 720 x 1280 MIPI
# panel (RK055HDMIPI4MA0):
#
#   west build -b mimxrt1170_evk/mimxrt1176/cm7 --shield rk055hdmipi4ma0 tests/zephyr/gui_demo -d build-gui-demo
#   west flash -d build-gui-demo
cmake_minimum_required(VERSION 3.20)

# The checkout of Nt that this file is in is the Zephyr module, unless NT_ROOT names another.
get_filename_component(_nt_default_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(NT_ROOT "${_nt_default_root}" CACHE PATH "A checkout of Nt, used as a Zephyr module")
list(APPEND ZEPHYR_EXTRA_MODULES ${NT_ROOT})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(nt_zephyr_gui_demo LANGUAGES C CXX)

target_sources(app PRIVATE src/main.cpp)
target_link_libraries(app PRIVATE Nt::Widgets)
