# MIT License - see LICENSE
#
# Tests of the WebAssembly port, a project of their own as check.sh does not build for the web. With Emscripten:
#
#   emcmake cmake -S tests/wasm -B build-wasm-tests && cmake --build build-wasm-tests
#   node build-wasm-tests/nt_wasm_core_tests.js            prints "Nt wasm core: PASS"
#   python3 -m http.server -d build-wasm-tests              and open http://localhost:8000/nt_wasm_gui_tests.html,
#                                                           whose title becomes "Nt wasm: PASS"
#
# .github/workflows/wasm.yml runs both, the second in headless Chrome.

cmake_minimum_required(VERSION 3.16)
project(nt_wasm_tests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(../.. nt)

add_executable(nt_wasm_core_tests core.cpp)
target_link_libraries(nt_wasm_core_tests PRIVATE Nt::Core)
# Node runs it, and its exit code is the program's.
target_link_options(nt_wasm_core_tests PRIVATE "SHELL:-s EXIT_RUNTIME=1" "SHELL:-s ENVIRONMENT=node")

add_executable(nt_wasm_gui_tests gui.cpp)
target_link_libraries(nt_wasm_gui_tests PRIVATE Nt::Gui)
set_target_properties(nt_wasm_gui_tests PROPERTIES SUFFIX ".html")
target_link_options(nt_wasm_gui_tests PRIVATE "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
