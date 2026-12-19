# MIT License - see LICENSE
#
# qul_add_target() compiles the QML of an application to C++ with ntqmltocpp and adds the result to a target, as
# the function of the same name does in Qt for MCUs:
#
#   qul_add_target(<target> [<source>...]
#                  [QML_PROJECT <file.qmlproject>] [QML_FILES <file.qml>...]
#                  [INTERFACE_FILES <file.h>...] [IMAGE_FILES <name>...]
#                  [IMPORT_PATHS <dir>...] [FONT_FILES <file.ttf>...]
#                  [DEFAULT_FONT_FAMILY <family>] [DEFAULT_FONT_SIZE <pixels>]
#                  [GENERATE_ENTRYPOINT [<component>]])
#
# The target is created as an executable unless it exists already. It links with Nt::QuickUltralite, which brings the
# platform of the build. GENERATE_ENTRYPOINT writes main() for the component, by default the base
# name of the project's main file or of the first QML file, as Qt for MCUs' generated entry point does.
#
# Text is baked from the fonts of FONT_FILES and of the project's FontFiles, and text that names no family takes the
# first of them. Without these or DEFAULT_FONT_FAMILY, a build in Nt's source tree bakes it from the Noto Sans of
# third_party/noto-sans, the font that Nt GUI embeds on Zephyr, so that the glyphs are the same on every build machine;
# elsewhere it comes from the fonts of the build machine.
#
# A native build runs the ntqmltocpp it builds. A cross build, such as a Zephyr application, runs the one that
# NT_QMLTOCPP names, or the one in NT_HOST_TOOLS_DIR, or one on the PATH.

set(NT_QMLTOCPP "" CACHE FILEPATH "ntqmltocpp for the build machine, for a cross build")
get_filename_component(_NT_QUL_NOTO_SANS "${CMAKE_CURRENT_LIST_DIR}/../third_party/noto-sans/NotoSans-Regular.ttf"
    ABSOLUTE)
if(NOT EXISTS "${_NT_QUL_NOTO_SANS}")
    set(_NT_QUL_NOTO_SANS "")
endif()

function(_nt_qmltocpp_command out)
    if(TARGET ntqmltocpp)
        set(${out} $<TARGET_FILE:ntqmltocpp> PARENT_SCOPE)
        return()
    endif()
    if(NT_QMLTOCPP)
        set(${out} ${NT_QMLTOCPP} PARENT_SCOPE)
        return()
    endif()
    find_program(_nt_qmltocpp_path ntqmltocpp PATHS "${NT_HOST_TOOLS_DIR}" "${NT_HOST_TOOLS_DIR}/bin"
        NO_CMAKE_FIND_ROOT_PATH)
    if(NOT _nt_qmltocpp_path)
        message(FATAL_ERROR "qul_add_target needs ntqmltocpp for the build machine: build Nt natively and set "
            "NT_QMLTOCPP to its ntqmltocpp, or put it on the PATH")
    endif()
    set(${out} ${_nt_qmltocpp_path} PARENT_SCOPE)
endfunction()

function(qul_add_target target)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "QML_PROJECT;DEFAULT_FONT_FAMILY;DEFAULT_FONT_SIZE"
        "QML_FILES;INTERFACE_FILES;IMAGE_FILES;IMPORT_PATHS;FONT_FILES;GENERATE_ENTRYPOINT")
    # GENERATE_ENTRYPOINT may stand alone or name the component.
    set(_entry "")
    set(_want_entry FALSE)
    if("GENERATE_ENTRYPOINT" IN_LIST ARGN)
        set(_want_entry TRUE)
        list(LENGTH ARG_GENERATE_ENTRYPOINT _n)
        if(_n GREATER 0)
            list(GET ARG_GENERATE_ENTRYPOINT 0 _entry)
        endif()
    endif()
    if(NOT ARG_QML_PROJECT AND NOT ARG_QML_FILES)
        message(FATAL_ERROR "qul_add_target(${target}) needs QML_PROJECT or QML_FILES")
    endif()
    if(NOT TARGET ${target})
        add_executable(${target} ${ARG_UNPARSED_ARGUMENTS})
    elseif(ARG_UNPARSED_ARGUMENTS)
        target_sources(${target} PRIVATE ${ARG_UNPARSED_ARGUMENTS})
    endif()

    set(_out ${CMAKE_CURRENT_BINARY_DIR}/${target}_qul)
    set(_inputs)
    set(_depends)
    set(_args -o ${_out})
    if(ARG_QML_PROJECT)
        get_filename_component(_project ${ARG_QML_PROJECT} ABSOLUTE)
        list(APPEND _inputs ${_project})
        get_filename_component(_project_dir ${_project} DIRECTORY)
        file(GLOB_RECURSE _project_files CONFIGURE_DEPENDS
            ${_project_dir}/*.qml ${_project_dir}/*.png ${_project_dir}/*.jpg ${_project_dir}/*.h
            ${_project_dir}/*.ttf ${_project_dir}/*.otf)
        list(APPEND _depends ${_project} ${_project_files})
        if(_want_entry AND NOT _entry)
            # The main file of the project names the component.
            file(STRINGS ${_project} _main REGEX "mainFile")
            if(_main MATCHES "mainFile[ \t]*:[ \t]*\"([^\"]+)\"")
                get_filename_component(_entry ${CMAKE_MATCH_1} NAME_WE)
            endif()
        endif()
    endif()
    foreach(_qml IN LISTS ARG_QML_FILES)
        get_filename_component(_qml ${_qml} ABSOLUTE)
        list(APPEND _inputs ${_qml})
        list(APPEND _depends ${_qml})
        if(_want_entry AND NOT _entry)
            get_filename_component(_entry ${_qml} NAME_WE)
        endif()
    endforeach()
    foreach(_h IN LISTS ARG_INTERFACE_FILES)
        get_filename_component(_h ${_h} ABSOLUTE)
        list(APPEND _args --interface ${_h})
        list(APPEND _depends ${_h})
        get_filename_component(_h_dir ${_h} DIRECTORY)
        target_include_directories(${target} PRIVATE ${_h_dir})
    endforeach()
    foreach(_image IN LISTS ARG_IMAGE_FILES)
        list(APPEND _args --image ${_image})
    endforeach()
    foreach(_dir IN LISTS ARG_IMPORT_PATHS)
        get_filename_component(_dir ${_dir} ABSOLUTE)
        list(APPEND _args -I ${_dir})
        file(GLOB _dir_files CONFIGURE_DEPENDS ${_dir}/*.qml ${_dir}/*.png ${_dir}/*.jpg)
        list(APPEND _depends ${_dir_files})
    endforeach()
    foreach(_font IN LISTS ARG_FONT_FILES)
        get_filename_component(_font ${_font} ABSOLUTE)
        list(APPEND _args --font-file ${_font})
        list(APPEND _depends ${_font})
    endforeach()
    if(_NT_QUL_NOTO_SANS)
        # Used only when neither the fonts nor the default family are given.
        list(APPEND _args --default-font-file ${_NT_QUL_NOTO_SANS})
        list(APPEND _depends ${_NT_QUL_NOTO_SANS})
    endif()
    if(ARG_DEFAULT_FONT_FAMILY)
        list(APPEND _args --default-font-family ${ARG_DEFAULT_FONT_FAMILY})
    endif()
    if(ARG_DEFAULT_FONT_SIZE)
        list(APPEND _args --default-font-size ${ARG_DEFAULT_FONT_SIZE})
    endif()
    if(_want_entry)
        if(NOT _entry)
            message(FATAL_ERROR "qul_add_target(${target}): name the component of GENERATE_ENTRYPOINT")
        endif()
        list(APPEND _args --entrypoint ${_entry})
    endif()

    _nt_qmltocpp_command(_tool)
    set(_tool_depends ${_tool})
    if(TARGET ntqmltocpp)
        set(_tool_depends ntqmltocpp)
    endif()
    # The compiler writes one source that includes every class it made, so the build needs no list of them.
    add_custom_command(
        OUTPUT ${_out}/qul_generated.cpp
        COMMAND ${_tool} ${_args} ${_inputs}
        DEPENDS ${_depends} ${_tool_depends}
        COMMENT "Compiling the QML of ${target}"
        VERBATIM)
    add_custom_target(${target}_qmltocpp DEPENDS ${_out}/qul_generated.cpp)
    add_dependencies(${target} ${target}_qmltocpp)
    target_sources(${target} PRIVATE ${_out}/qul_generated.cpp)
    target_include_directories(${target} PRIVATE ${_out})
    target_link_libraries(${target} PRIVATE Nt::QuickUltralite)
endfunction()
