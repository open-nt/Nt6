# MIT License - see LICENSE
#
# Cross build for 64-bit Windows with MinGW-w64, from Linux:
#
#   cmake -S . -B build-windows -DCMAKE_TOOLCHAIN_FILE=cmake/nt-mingw-w64.toolchain.cmake
#
# The compiler must use POSIX threads (the -posix variant of the Debian and Ubuntu packages, package
# g++-mingw-w64-x86-64-posix). NT_MINGW_ROOT, a variable or environment variable, names the prefix that holds
# bin/x86_64-w64-mingw32-g++-posix when it is not /usr, such as packages unpacked without being installed.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT NT_MINGW_ROOT)
    if(DEFINED ENV{NT_MINGW_ROOT})
        set(NT_MINGW_ROOT "$ENV{NT_MINGW_ROOT}")
    else()
        set(NT_MINGW_ROOT /usr)
    endif()
endif()
# try_compile() projects read this file again.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES NT_MINGW_ROOT)

set(_nt_triplet x86_64-w64-mingw32)
set(CMAKE_C_COMPILER "${NT_MINGW_ROOT}/bin/${_nt_triplet}-gcc-posix")
set(CMAKE_CXX_COMPILER "${NT_MINGW_ROOT}/bin/${_nt_triplet}-g++-posix")
set(CMAKE_RC_COMPILER "${NT_MINGW_ROOT}/bin/${_nt_triplet}-windres")
# windres runs a C preprocessor that it looks for on the PATH, and so finds the build machine's compiler when the
# toolchain is not installed under /usr.
set(CMAKE_RC_FLAGS_INIT
    "--preprocessor=${CMAKE_C_COMPILER} --preprocessor-arg=-E --preprocessor-arg=-xc-header --preprocessor-arg=-DRC_INVOKED")

# What the caller names is kept: the prefix of an installed Nt, for an application that is built against it.
list(APPEND CMAKE_FIND_ROOT_PATH "${NT_MINGW_ROOT}/${_nt_triplet}")
list(REMOVE_DUPLICATES CMAKE_FIND_ROOT_PATH)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Programs that need no DLL of the toolchain beside them.
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")

find_program(NT_WINE wine)
if(NT_WINE)
    set(CMAKE_CROSSCOMPILING_EMULATOR "${NT_WINE}")
endif()
