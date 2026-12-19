# MIT License - see LICENSE
#
# Generates the source and replica classes of Nt Remote Objects from .rep files with ntrepc.
#
#   nt_add_repc_sources(<target> <file.rep>...)    rep_<name>_source.h: <Class>Source, <Class>SimpleSource
#   nt_add_repc_replicas(<target> <file.rep>...)   rep_<name>_replica.h: <Class>Replica
#   nt_add_repc_merged(<target> <file.rep>...)     rep_<name>_merged.h: both
#   qt_add_repc_sources(), qt_add_repc_replicas(), qt_add_repc_merged() and their qt6_ forms are the same, under the
#   names of Qt.
#
# The headers are written to the current binary directory, which is added to the target's include directories, and
# run through ntmoc. The target is linked with Nt::RemoteObjects.

if(NOT TARGET ntrepc)
    message(FATAL_ERROR "NtRemoteObjects.cmake needs the ntrepc target")
endif()

function(_nt_add_repc target kind)
    if(NOT TARGET ${target})
        message(FATAL_ERROR "nt_add_repc_${kind}s(${target}): no such target")
    endif()
    set(headers)
    foreach(rep IN LISTS ARGN)
        get_filename_component(abs "${rep}" ABSOLUTE)
        get_filename_component(name "${rep}" NAME_WE)
        set(header "${CMAKE_CURRENT_BINARY_DIR}/rep_${name}_${kind}.h")
        add_custom_command(
            OUTPUT "${header}"
            COMMAND ntrepc -o ${kind} "${abs}" "${header}"
            DEPENDS "${abs}" ntrepc
            COMMENT "ntrepc ${rep} (${kind})"
            VERBATIM)
        set_source_files_properties("${header}" PROPERTIES SKIP_AUTOMOC ON GENERATED ON)
        list(APPEND headers "${header}")
    endforeach()
    nt_wrap_cpp(mocs ${headers})
    target_sources(${target} PRIVATE ${headers} ${mocs})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    if(TARGET Nt::RemoteObjects)
        target_link_libraries(${target} PRIVATE Nt::RemoteObjects)
    elseif(TARGET Nt6::RemoteObjects)
        target_link_libraries(${target} PRIVATE Nt6::RemoteObjects)
    endif()
endfunction()

function(nt_add_repc_sources target)
    _nt_add_repc(${target} source ${ARGN})
endfunction()

function(nt_add_repc_replicas target)
    _nt_add_repc(${target} replica ${ARGN})
endfunction()

function(nt_add_repc_merged target)
    _nt_add_repc(${target} merged ${ARGN})
endfunction()

if(NOT COMMAND qt_add_repc_sources)
    function(qt_add_repc_sources)
        nt_add_repc_sources(${ARGV})
    endfunction()
    function(qt_add_repc_replicas)
        nt_add_repc_replicas(${ARGV})
    endfunction()
    function(qt_add_repc_merged)
        nt_add_repc_merged(${ARGV})
    endfunction()
endif()
if(NOT COMMAND qt6_add_repc_sources)
    function(qt6_add_repc_sources)
        nt_add_repc_sources(${ARGV})
    endfunction()
    function(qt6_add_repc_replicas)
        nt_add_repc_replicas(${ARGV})
    endfunction()
    function(qt6_add_repc_merged)
        nt_add_repc_merged(${ARGV})
    endfunction()
endif()
