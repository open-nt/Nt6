# MIT License - see LICENSE
#
# QDtls on Zephyr, on Mbed TLS (CONFIG_NT_DTLS), on an emulated board: a self-checking application that runs a DTLS
# server and client against each other over the loopback interface. It prints "Nt DTLS on Zephyr: PASS" when every
# check passes. See run.sh for the emulator:
#
#   west build -b mps2/an385 tests/zephyr/dtls -d build-dtls
#   tests/zephyr/dtls/run.sh build-dtls
cmake_minimum_required(VERSION 3.20)

# The checkout of Nt that this file is in is the Zephyr module, unless NT_ROOT names another.
get_filename_component(_nt_default_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(NT_ROOT "${_nt_default_root}" CACHE PATH "A checkout of Nt, used as a Zephyr module")
list(APPEND ZEPHYR_EXTRA_MODULES ${NT_ROOT})

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(nt_zephyr_dtls_test LANGUAGES CXX)

target_sources(app PRIVATE src/main.cpp)
target_link_libraries(app PRIVATE Nt::Core Nt::Network)
