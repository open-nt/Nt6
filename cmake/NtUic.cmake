# MIT License - see LICENSE
#
# Uic support for Nt: replaces Qt's uic with ntuic, which compiles a Qt Widgets Designer form (.ui) to a C++ header.
#
#   nt_wrap_ui(<outvar> <ui file>...)    explicit form, like qt_wrap_ui(): ui_<name>.h in the binary directory
#   nt_enable_autouic(<target>...)       CMake AUTOUIC driven by ntuic: a source that includes "ui_<name>.h" gets it
#                                        made from <name>.ui, found next to the source or in AUTOUIC_SEARCH_PATHS

if(NOT TARGET ntuic)
    message(FATAL_ERROR "NtUic.cmake needs the ntuic target")
endif()

function(nt_wrap_ui outvar)
    set(generated)
    foreach(ui IN LISTS ARGN)
        get_filename_component(abs "${ui}" ABSOLUTE)
        get_filename_component(name "${ui}" NAME_WE)
        set(out "${CMAKE_CURRENT_BINARY_DIR}/ui_${name}.h")
        add_custom_command(
            OUTPUT "${out}"
            COMMAND ntuic ${NT_UIC_OPTIONS} -o "${out}" "${abs}"
            DEPENDS "${abs}" ntuic
            COMMENT "ntuic ${ui}"
            VERBATIM)
        set_source_files_properties("${out}" PROPERTIES SKIP_AUTOUIC ON GENERATED ON)
        list(APPEND generated "${out}")
    endforeach()
    set(${outvar} "${generated}" PARENT_SCOPE)
endfunction()

function(nt_enable_autouic)
    foreach(target IN LISTS ARGN)
        set_target_properties(${target} PROPERTIES
            AUTOUIC ON
            AUTOUIC_EXECUTABLE "$<TARGET_FILE:ntuic>"
            AUTOGEN_TARGET_DEPENDS ntuic)
    endforeach()
endfunction()

if(NOT COMMAND qt_wrap_ui)
    function(qt_wrap_ui)
        nt_wrap_ui(${ARGV})
        set(${ARGV0} ${${ARGV0}} PARENT_SCOPE)
    endfunction()
endif()
if(NOT COMMAND qt6_wrap_ui)
    function(qt6_wrap_ui)
        nt_wrap_ui(${ARGV})
        set(${ARGV0} ${${ARGV0}} PARENT_SCOPE)
    endfunction()
endif()
