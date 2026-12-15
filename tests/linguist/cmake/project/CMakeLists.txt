# MIT License - see LICENSE
#
# A project that translates itself with the commands of Qt's LinguistTools, built by run.sh against Nt (NT_TEST_PACKAGE
# Nt6) and, when it is installed, against Qt (Qt6), whose results are compared.
cmake_minimum_required(VERSION 3.19)
project(i18ndemo LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(${NT_TEST_PACKAGE} REQUIRED COMPONENTS Core LinguistTools)
qt_standard_project_setup(I18N_TRANSLATED_LANGUAGES de fr_CA)

add_library(helper STATIC lib/helper.cxx lib/excluded.cxx)
target_link_libraries(helper PRIVATE ${NT_TEST_PACKAGE}::Core)
set_target_properties(helper PROPERTIES QT_EXCLUDE_SOURCES_FROM_TRANSLATION "lib/excluded*")
add_executable(app main.cxx)
target_link_libraries(app PRIVATE ${NT_TEST_PACKAGE}::Core helper)
# Not translated: the collection leaves it out.
add_executable(tool extra/tool.cxx)
target_link_libraries(tool PRIVATE ${NT_TEST_PACKAGE}::Core)
set_target_properties(tool PROPERTIES QT_EXCLUDE_FROM_TRANSLATION ON)

# The project's languages, from every target but tool, embedded in app under :/i18n.
qt_add_translations(TARGETS app TS_FILES_OUTPUT_VARIABLE ts_files)
# A second set, of app's own sources only, with the .qm files in a directory of their own and not embedded.
qt_add_lupdate(SOURCE_TARGETS app TS_FILES extra/app_ja.ts)
qt_add_lrelease(TS_FILES extra/app_ja.ts QM_OUTPUT_DIRECTORY ja QM_FILES_OUTPUT_VARIABLE ja_qm)

# The commands of Qt 5: a .qm file of a TS file, and a TS file kept up to date by the build itself.
qt_add_translation(legacy_qm extra/app_ja.ts)
qt_create_translation(legacy_qm extra/legacy.cxx extra/legacy_sv.ts)
add_custom_target(legacy ALL DEPENDS ${legacy_qm})

set(vars)
foreach(file IN LISTS ts_files ja_qm legacy_qm)
    file(RELATIVE_PATH relative "${CMAKE_BINARY_DIR}/.." "${file}")
    list(APPEND vars "${relative}")
endforeach()
string(REPLACE ";" "\n" vars "${vars}")
file(WRITE "${CMAKE_BINARY_DIR}/vars.txt" "${vars}\n")
