# MIT License - see LICENSE
#
# Run with cmake -P by the targets of nt_add_lupdate() (NtLinguist.cmake): turns the description of a translation
# project, written at generation time with the sources and include directories of its targets, into the JSON project
# file that ntlupdate -project reads.
#
#   cmake -DIN_FILE=<project.cmake> -DOUT_FILE=<project.json> -P NtLinguistProject.cmake
#
# IN_FILE sets nt_project_file, nt_includes, nt_sources, nt_translations and nt_subprojects (a count), then for each
# subproject <i> from 0: nt_sub<i>_project_file, nt_sub<i>_dir, nt_sub<i>_includes and nt_sub<i>_sources. Relative
# paths of a subproject are relative to its nt_sub<i>_dir; empty entries are dropped.

if(NOT IN_FILE OR NOT OUT_FILE)
    message(FATAL_ERROR "NtLinguistProject.cmake needs IN_FILE and OUT_FILE")
endif()
include("${IN_FILE}")

function(_nt_json_string out text)
    string(REPLACE "\\" "\\\\" text "${text}")
    string(REPLACE "\"" "\\\"" text "${text}")
    set(${out} "\"${text}\"" PARENT_SCOPE)
endfunction()

# A JSON array of the paths in `paths`, absolute against `base`.
function(_nt_json_paths out base)
    set(items)
    foreach(path IN LISTS ARGN)
        if(path STREQUAL "")
            continue()
        endif()
        if(base AND NOT IS_ABSOLUTE "${path}")
            set(path "${base}/${path}")
        endif()
        _nt_json_string(item "${path}")
        list(APPEND items "${item}")
    endforeach()
    list(REMOVE_DUPLICATES items)
    list(JOIN items ", " joined)
    set(${out} "[ ${joined} ]" PARENT_SCOPE)
endfunction()

_nt_json_string(project "${nt_project_file}")
_nt_json_paths(includes "" ${nt_includes})
_nt_json_paths(sources "" ${nt_sources})
_nt_json_paths(translations "" ${nt_translations})
set(json "{\n  \"projectFile\": ${project},\n  \"includePaths\": ${includes},\n  \"sources\": ${sources},\n")
string(APPEND json "  \"translations\": ${translations}")
if(nt_subprojects GREATER 0)
    string(APPEND json ",\n  \"subProjects\": [\n")
    math(EXPR last "${nt_subprojects} - 1")
    foreach(i RANGE ${last})
        _nt_json_string(project "${nt_sub${i}_project_file}")
        _nt_json_paths(includes "${nt_sub${i}_dir}" ${nt_sub${i}_includes})
        _nt_json_paths(sources "${nt_sub${i}_dir}" ${nt_sub${i}_sources})
        string(APPEND json "    {\n      \"projectFile\": ${project},\n      \"includePaths\": ${includes},\n")
        string(APPEND json "      \"sources\": ${sources}\n    }")
        if(i LESS last)
            string(APPEND json ",")
        endif()
        string(APPEND json "\n")
    endforeach()
    string(APPEND json "  ]")
endif()
string(APPEND json "\n}\n")
file(WRITE "${OUT_FILE}" "${json}")
