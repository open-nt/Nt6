# MIT License - see LICENSE
#
# Translation support for Nt, the CMake commands of Qt's LinguistTools on ntlupdate, ntlrelease and ntlconvert:
#
#   nt_add_translations([target] [TARGETS <target>...] [SOURCE_TARGETS <target>...] [TS_FILE_BASE <name>]
#                       [TS_FILES <file.ts>...] [PLURALS_TS_FILE <file.ts>] [NO_GENERATE_PLURALS_TS_FILE]
#                       [RESOURCE_PREFIX <prefix>] [OUTPUT_TARGETS <var>] [TS_FILES_OUTPUT_VARIABLE <var>]
#                       [TS_OUTPUT_DIRECTORY <dir>] [QM_FILES_OUTPUT_VARIABLE <var>] [QM_OUTPUT_DIRECTORY <dir>]
#                       [SOURCES <file>...] [INCLUDE_DIRECTORIES <dir>...] [LUPDATE_TARGET <name>]
#                       [LUPDATE_OPTIONS <option>...] [LRELEASE_TARGET <name>] [LRELEASE_OPTIONS <option>...]
#                       [MERGE_QT_TRANSLATIONS] [QT_TRANSLATION_CATALOGS <catalog>...] [IMMEDIATE_CALL])
#       Updates the TS files from the sources of SOURCE_TARGETS (by default every library and executable of the
#       project, collected when the project's top directory is done) with the update_translations target, makes a
#       .qm file of each with release_translations, and embeds them in each of TARGETS under :/i18n/ (or
#       RESOURCE_PREFIX), unless QM_FILES_OUTPUT_VARIABLE asks for the file names instead. Without TS_FILES the TS
#       files are <TS_FILE_BASE or PROJECT_NAME>_<language>.ts for each language of QT_I18N_TRANSLATED_LANGUAGES, in
#       TS_OUTPUT_DIRECTORY (by default the current source directory), and a TS file of the plural forms only is kept
#       for QT_I18N_SOURCE_LANGUAGE.
#
#   nt_add_lupdate(TS_FILES <file.ts>... [PLURALS_TS_FILE <file.ts>] [SOURCE_TARGETS <target>...]
#                  [SOURCES <file>...] [INCLUDE_DIRECTORIES <dir>...] [LUPDATE_TARGET <name>] [NO_GLOBAL_TARGET]
#                  [OPTIONS <option>...])
#       The target <PROJECT_NAME>_lupdate (then _lupdate1, _lupdate2, ...) that runs ntlupdate on a project file of
#       the targets' sources, part of update_translations (QT_GLOBAL_LUPDATE_TARGET).
#
#   nt_add_lrelease(TS_FILES <file.ts>... [LRELEASE_TARGET <name>] [EXCLUDE_FROM_ALL] [NO_GLOBAL_TARGET]
#                   [QM_OUTPUT_DIRECTORY <dir>] [QM_FILES_OUTPUT_VARIABLE <var>] [MERGE_QT_TRANSLATIONS]
#                   [QT_TRANSLATION_CATALOGS <catalog>...] [OPTIONS <option>...])
#       The target <PROJECT_NAME>_lrelease (then _lrelease1, ...) that makes <name>.qm of each <name>.ts in the
#       current binary directory (or QM_OUTPUT_DIRECTORY, or the OUTPUT_LOCATION property of the TS file), part of
#       release_translations (QT_GLOBAL_LRELEASE_TARGET) and of the default build.
#
#   nt_collect_translation_source_targets(<var> [DIRECTORY <dir>])
#       The libraries and executables defined so far in <dir> (the current source directory) and below it, but for
#       those with the target or directory property QT_EXCLUDE_FROM_TRANSLATION.
#
# The older forms with a target first (Qt 6.2) are taken too, as are qt_add_translation() and
# qt_create_translation() of Qt 5. The qt_ and qt6_ names are defined as the same commands unless Qt's own are there.
# qt_standard_project_setup() (NtAndroid.cmake) sets QT_I18N_TRANSLATED_LANGUAGES and QT_I18N_SOURCE_LANGUAGE.
#
# Nt has no translations of Qt's own catalogs (qtbase_de.qm and the others): MERGE_QT_TRANSLATIONS merges nothing.

if(NOT TARGET ntlupdate OR NOT TARGET ntlrelease OR NOT TARGET ntlconvert)
    message(FATAL_ERROR "NtLinguist.cmake needs the ntlupdate, ntlrelease and ntlconvert targets")
endif()

set(_NT_LINGUIST_DIR "${CMAKE_CURRENT_LIST_DIR}")

# The name of the next target of a kind: <project>_<kind>, then <project>_<kind>1, <project>_<kind>2, ...
function(_nt_linguist_target_name out kind)
    get_property(count GLOBAL PROPERTY _NT_LINGUIST_${PROJECT_NAME}_${kind})
    if(count STREQUAL "")
        set(name "${PROJECT_NAME}_${kind}")
        set(count 1)
    else()
        set(name "${PROJECT_NAME}_${kind}${count}")
        math(EXPR count "${count} + 1")
    endif()
    set_property(GLOBAL PROPERTY _NT_LINGUIST_${PROJECT_NAME}_${kind} ${count})
    set(${out} "${name}" PARENT_SCOPE)
endfunction()

# Makes `target` part of the global target `global`, created the first time.
function(_nt_linguist_global global target)
    if(NOT TARGET ${global})
        add_custom_target(${global})
    endif()
    add_dependencies(${global} ${target})
endfunction()

# The language of a TS file without one given: two letters after the last '_' of its name, or two and two
# ("app_de.ts", "app_fr_CA.ts"); none for other names.
function(_nt_linguist_language_from_name out file)
    get_filename_component(name "${file}" NAME_WE)
    set(language "")
    if(name MATCHES "_([a-zA-Z][a-zA-Z]_[a-zA-Z][a-zA-Z])$" OR name MATCHES "_([a-zA-Z][a-zA-Z])$")
        set(language "${CMAKE_MATCH_1}")
    endif()
    set(${out} "${language}" PARENT_SCOPE)
endfunction()

# Writes the TS file `file` that update_translations fills, if there is none yet: no messages, its language (that
# of its name unless given), and the language of the source strings if the project has one.
function(_nt_linguist_new_ts file language)
    if(EXISTS "${file}")
        return()
    endif()
    if(language STREQUAL "")
        _nt_linguist_language_from_name(language "${file}")
    endif()
    set(attributes "")
    if(NOT language STREQUAL "")
        string(APPEND attributes " language=\"${language}\"")
    endif()
    if(DEFINED QT_I18N_SOURCE_LANGUAGE AND NOT QT_I18N_SOURCE_LANGUAGE STREQUAL "")
        string(APPEND attributes " sourcelanguage=\"${QT_I18N_SOURCE_LANGUAGE}\"")
    endif()
    set(global update_translations)
    if(QT_GLOBAL_LUPDATE_TARGET)
        set(global "${QT_GLOBAL_LUPDATE_TARGET}")
    endif()
    get_filename_component(dir "${file}" DIRECTORY)
    file(MAKE_DIRECTORY "${dir}")
    file(WRITE "${file}" "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<!--\nRun the ${global} CMake target to populate "
                         "the source strings in this file.\n-->\n<!DOCTYPE TS>\n<TS version=\"2.1\"${attributes}/>\n")
endfunction()

# A shell glob ("3rdparty/*") as a regular expression for the whole of a path.
function(_nt_linguist_glob_regex out glob)
    string(REGEX REPLACE "([][.+^$(){}|\\\\])" "\\\\\\1" regex "${glob}")
    string(REPLACE "**" "@NT_ANY@" regex "${regex}")
    string(REPLACE "*" "[^/]*" regex "${regex}")
    string(REPLACE "@NT_ANY@" ".*" regex "${regex}")
    string(REPLACE "?" "[^/]" regex "${regex}")
    set(${out} "^${regex}$" PARENT_SCOPE)
endfunction()

function(nt_collect_translation_source_targets out)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "DIRECTORY" "")
    if(NOT arg_DIRECTORY)
        set(arg_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    get_filename_component(dir "${arg_DIRECTORY}" ABSOLUTE)
    set(found)
    set(pending "${dir}")
    while(pending)
        list(POP_FRONT pending dir)
        get_property(excluded DIRECTORY "${dir}" PROPERTY QT_EXCLUDE_FROM_TRANSLATION)
        if(excluded)
            continue()
        endif()
        get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
        foreach(target IN LISTS targets)
            get_target_property(type ${target} TYPE)
            if(NOT type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY)$")
                continue()
            endif()
            get_target_property(skip ${target} QT_EXCLUDE_FROM_TRANSLATION)
            if(NOT skip)
                list(APPEND found ${target})
            endif()
        endforeach()
        get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
        list(APPEND pending ${subdirs})
    endwhile()
    set(${out} "${found}" PARENT_SCOPE)
endfunction()

# Writes, at generation time, the description of the project of the lupdate target `name` that NtLinguistProject.cmake
# turns into JSON: the extra sources and include directories, the TS files, and for each source target its sources
# (those that are there before the build: generated ones are left out, as are those that match its
# QT_EXCLUDE_SOURCES_FROM_TRANSLATION) and include directories.
function(_nt_lupdate_write_project name in_file project_file sources includes translations)
    set(content "set(nt_project_file [==[${project_file}]==])\n")
    string(APPEND content "set(nt_includes [==[${includes}]==])\nset(nt_sources [==[${sources}]==])\n")
    string(APPEND content "set(nt_translations [==[${translations}]==])\n")
    set(i 0)
    foreach(target IN LISTS ARGN)
        if(NOT TARGET ${target})
            message(FATAL_ERROR "nt_add_lupdate: '${target}' is not a target")
        endif()
        get_target_property(target_sources ${target} SOURCES)
        get_target_property(source_dir ${target} SOURCE_DIR)
        get_target_property(binary_dir ${target} BINARY_DIR)
        get_target_property(patterns ${target} QT_EXCLUDE_SOURCES_FROM_TRANSLATION)
        set(regexes)
        if(patterns)
            foreach(pattern IN LISTS patterns)
                _nt_linguist_glob_regex(regex "${pattern}")
                list(APPEND regexes "${regex}")
            endforeach()
        endif()
        set(kept)
        if(target_sources)
            foreach(source IN LISTS target_sources)
                if(source MATCHES "^\\$<")
                    list(APPEND kept "${source}")
                    continue()
                endif()
                get_filename_component(abs "${source}" ABSOLUTE BASE_DIR "${source_dir}")
                get_source_file_property(generated "${abs}" TARGET_DIRECTORY ${target} GENERATED)
                if(generated)
                    continue()
                endif()
                file(RELATIVE_PATH relative "${source_dir}" "${abs}")
                set(skip FALSE)
                foreach(regex IN LISTS regexes)
                    if(relative MATCHES "${regex}" OR abs MATCHES "${regex}" OR source MATCHES "${regex}")
                        set(skip TRUE)
                        break()
                    endif()
                endforeach()
                if(NOT skip)
                    list(APPEND kept "${abs}")
                endif()
            endforeach()
        endif()
        set(target_includes)
        get_target_property(automoc ${target} AUTOMOC)
        get_target_property(autouic ${target} AUTOUIC)
        if(automoc OR autouic)
            list(APPEND target_includes "${binary_dir}/${target}_autogen/include")
        endif()
        list(APPEND target_includes "$<TARGET_PROPERTY:${target},INCLUDE_DIRECTORIES>")
        string(APPEND content "set(nt_sub${i}_project_file [==[${source_dir}/CMakeLists.txt]==])\n")
        string(APPEND content "set(nt_sub${i}_dir [==[${source_dir}]==])\n")
        string(APPEND content "set(nt_sub${i}_includes [==[${target_includes}]==])\n")
        string(APPEND content "set(nt_sub${i}_sources [==[${kept}]==])\n")
        math(EXPR i "${i} + 1")
    endforeach()
    string(APPEND content "set(nt_subprojects ${i})\n")
    file(GENERATE OUTPUT "${in_file}" CONTENT "${content}")
endfunction()

# The deferred part of nt_add_lupdate() when it collects the source targets itself: at the end of the project's top
# directory, when all of them are defined.
function(_nt_lupdate_deferred name)
    get_property(args GLOBAL PROPERTY _NT_LUPDATE_${name})
    list(POP_FRONT args directory in_file project_file sources includes translations)
    nt_collect_translation_source_targets(targets DIRECTORY "${directory}")
    string(REPLACE "@NT_SEMICOLON@" ";" sources "${sources}")
    string(REPLACE "@NT_SEMICOLON@" ";" includes "${includes}")
    string(REPLACE "@NT_SEMICOLON@" ";" translations "${translations}")
    _nt_lupdate_write_project(${name} "${in_file}" "${project_file}" "${sources}" "${includes}" "${translations}"
        ${targets})
endfunction()

function(nt_add_lupdate)
    set(options NO_GLOBAL_TARGET)
    set(single PLURALS_TS_FILE LUPDATE_TARGET)
    set(multi TS_FILES SOURCE_TARGETS SOURCES INCLUDE_DIRECTORIES OPTIONS)
    set(first "")
    if(ARGC GREATER 0 AND NOT ARGV0 IN_LIST options AND NOT ARGV0 IN_LIST single AND NOT ARGV0 IN_LIST multi)
        set(first "${ARGV0}") # the form of Qt 6.2: the target whose sources are read
        cmake_parse_arguments(PARSE_ARGV 1 arg "${options}" "${single}" "${multi}")
    else()
        cmake_parse_arguments(PARSE_ARGV 0 arg "${options}" "${single}" "${multi}")
    endif()
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "nt_add_lupdate: unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT arg_TS_FILES)
        message(FATAL_ERROR "nt_add_lupdate: TS_FILES is missing")
    endif()
    if(first)
        list(APPEND arg_SOURCE_TARGETS ${first})
    endif()
    if(arg_LUPDATE_TARGET)
        set(name "${arg_LUPDATE_TARGET}")
    else()
        _nt_linguist_target_name(name lupdate)
    endif()

    set(work "${CMAKE_CURRENT_BINARY_DIR}/.lupdate")
    set(translations)
    foreach(ts IN LISTS arg_TS_FILES)
        get_filename_component(abs "${ts}" ABSOLUTE)
        get_source_file_property(language "${abs}" _NT_TS_LANGUAGE)
        if(NOT language)
            set(language "")
        endif()
        _nt_linguist_new_ts("${abs}" "${language}")
        list(APPEND translations "${abs}")
    endforeach()
    # The TS file of the plural forms is updated as a whole in the build directory, then its plural messages are
    # copied back.
    set(before)
    set(after)
    if(arg_PLURALS_TS_FILE)
        get_filename_component(plurals "${arg_PLURALS_TS_FILE}" ABSOLUTE)
        get_filename_component(plurals_name "${plurals}" NAME)
        set(language "${QT_I18N_SOURCE_LANGUAGE}")
        _nt_linguist_new_ts("${plurals}" "${language}")
        list(APPEND translations "${work}/${plurals_name}")
        set(before COMMAND "${CMAKE_COMMAND}" -E copy "${plurals}" "${work}/${plurals_name}")
        set(after COMMAND ntlconvert -pluralonly -i "${work}/${plurals_name}" -o "${plurals}")
    endif()

    set(sources)
    foreach(source IN LISTS arg_SOURCES)
        get_filename_component(abs "${source}" ABSOLUTE)
        list(APPEND sources "${abs}")
    endforeach()
    set(includes)
    foreach(dir IN LISTS arg_INCLUDE_DIRECTORIES)
        get_filename_component(abs "${dir}" ABSOLUTE)
        list(APPEND includes "${abs}")
    endforeach()

    set(in_file "${work}/${name}_project.cmake")
    set(json "${work}/${name}_project.json")
    set(project_file "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt")
    add_custom_target(${name}
        COMMAND "${CMAKE_COMMAND}" -DIN_FILE=${in_file} -DOUT_FILE=${json}
                -P "${_NT_LINGUIST_DIR}/NtLinguistProject.cmake"
        ${before}
        COMMAND ntlupdate ${arg_OPTIONS} -project "${json}"
        ${after}
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
        COMMENT "Updating the translations of ${name}"
        VERBATIM)
    if(NOT arg_NO_GLOBAL_TARGET)
        set(global update_translations)
        if(QT_GLOBAL_LUPDATE_TARGET)
            set(global "${QT_GLOBAL_LUPDATE_TARGET}")
        endif()
        _nt_linguist_global(${global} ${name})
    endif()

    if(arg_SOURCE_TARGETS OR arg_SOURCES)
        _nt_lupdate_write_project(${name} "${in_file}" "${project_file}" "${sources}" "${includes}"
            "${translations}" ${arg_SOURCE_TARGETS})
    else()
        # The targets are collected when the project's top directory is done; the lists travel as one value.
        foreach(list IN ITEMS sources includes translations)
            string(REPLACE ";" "@NT_SEMICOLON@" ${list} "${${list}}")
        endforeach()
        set_property(GLOBAL PROPERTY _NT_LUPDATE_${name} "${PROJECT_SOURCE_DIR}" "${in_file}" "${project_file}"
            "${sources}" "${includes}" "${translations}")
        cmake_language(EVAL CODE
            "cmake_language(DEFER DIRECTORY [==[${PROJECT_SOURCE_DIR}]==] CALL _nt_lupdate_deferred [==[${name}]==])")
    endif()
endfunction()

# Qt's own translations are not part of Nt: MERGE_QT_TRANSLATIONS says so once, unless
# QT_NO_MISSING_CATALOG_LANGUAGE_WARNING is set.
function(_nt_linguist_no_qt_catalogs)
    if(QT_NO_MISSING_CATALOG_LANGUAGE_WARNING)
        return()
    endif()
    get_property(warned GLOBAL PROPERTY _NT_LINGUIST_NO_CATALOGS)
    if(NOT warned)
        set_property(GLOBAL PROPERTY _NT_LINGUIST_NO_CATALOGS TRUE)
        message(WARNING "MERGE_QT_TRANSLATIONS: Nt has no translations of Qt's catalogs; the .qm files hold the "
                        "project's own translations only.")
    endif()
endfunction()

function(nt_add_lrelease)
    set(options EXCLUDE_FROM_ALL NO_GLOBAL_TARGET NO_TARGET_DEPENDENCY MERGE_QT_TRANSLATIONS)
    set(single LRELEASE_TARGET QM_OUTPUT_DIRECTORY QM_FILES_OUTPUT_VARIABLE)
    set(multi TS_FILES QT_TRANSLATION_CATALOGS OPTIONS)
    set(first "")
    if(ARGC GREATER 0 AND NOT ARGV0 IN_LIST options AND NOT ARGV0 IN_LIST single AND NOT ARGV0 IN_LIST multi)
        set(first "${ARGV0}") # the form of Qt 6.2: the target that depends on the .qm files
        cmake_parse_arguments(PARSE_ARGV 1 arg "${options}" "${single}" "${multi}")
    else()
        cmake_parse_arguments(PARSE_ARGV 0 arg "${options}" "${single}" "${multi}")
    endif()
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "nt_add_lrelease: unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT arg_TS_FILES)
        message(FATAL_ERROR "nt_add_lrelease: TS_FILES is missing")
    endif()
    if(arg_MERGE_QT_TRANSLATIONS OR arg_QT_TRANSLATION_CATALOGS)
        _nt_linguist_no_qt_catalogs()
    endif()
    if(arg_LRELEASE_TARGET)
        set(name "${arg_LRELEASE_TARGET}")
    else()
        _nt_linguist_target_name(name lrelease)
    endif()
    set(qm_dir "${CMAKE_CURRENT_BINARY_DIR}")
    if(arg_QM_OUTPUT_DIRECTORY)
        get_filename_component(qm_dir "${arg_QM_OUTPUT_DIRECTORY}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    set(qm_files)
    foreach(ts IN LISTS arg_TS_FILES)
        get_filename_component(abs "${ts}" ABSOLUTE)
        get_source_file_property(location "${abs}" OUTPUT_LOCATION)
        set(dir "${qm_dir}")
        if(location)
            get_filename_component(dir "${location}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
        endif()
        get_filename_component(base "${abs}" NAME_WLE)
        set(qm "${dir}/${base}.qm")
        add_custom_command(
            OUTPUT "${qm}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${dir}"
            COMMAND ntlrelease "${abs}" -qm "${qm}" ${arg_OPTIONS}
            DEPENDS "${abs}" ntlrelease
            COMMENT "ntlrelease ${base}"
            VERBATIM)
        list(APPEND qm_files "${qm}")
    endforeach()
    if(arg_EXCLUDE_FROM_ALL)
        add_custom_target(${name} DEPENDS ${qm_files})
    else()
        add_custom_target(${name} ALL DEPENDS ${qm_files})
    endif()
    if(first AND NOT arg_NO_TARGET_DEPENDENCY)
        add_dependencies(${first} ${name})
    endif()
    if(NOT arg_NO_GLOBAL_TARGET)
        set(global release_translations)
        if(QT_GLOBAL_LRELEASE_TARGET)
            set(global "${QT_GLOBAL_LRELEASE_TARGET}")
        endif()
        _nt_linguist_global(${global} ${name})
    endif()
    if(arg_QM_FILES_OUTPUT_VARIABLE)
        set(${arg_QM_FILES_OUTPUT_VARIABLE} "${qm_files}" PARENT_SCOPE)
    endif()
endfunction()

function(nt_add_translations)
    set(options NO_GENERATE_PLURALS_TS_FILE MERGE_QT_TRANSLATIONS IMMEDIATE_CALL)
    set(single TS_FILE_BASE TS_FILE_DIR TS_OUTPUT_DIRECTORY PLURALS_TS_FILE RESOURCE_PREFIX OUTPUT_TARGETS
        TS_FILES_OUTPUT_VARIABLE QM_FILES_OUTPUT_VARIABLE QM_OUTPUT_DIRECTORY LUPDATE_TARGET LRELEASE_TARGET)
    set(multi TARGETS SOURCE_TARGETS TS_FILES SOURCES INCLUDE_DIRECTORIES LUPDATE_OPTIONS LRELEASE_OPTIONS
        QT_TRANSLATION_CATALOGS)
    set(targets)
    if(ARGC GREATER 0 AND NOT ARGV0 IN_LIST options AND NOT ARGV0 IN_LIST single AND NOT ARGV0 IN_LIST multi)
        set(targets "${ARGV0}")
        cmake_parse_arguments(PARSE_ARGV 1 arg "${options}" "${single}" "${multi}")
    else()
        cmake_parse_arguments(PARSE_ARGV 0 arg "${options}" "${single}" "${multi}")
    endif()
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "nt_add_translations: unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
    endif()
    list(APPEND targets ${arg_TARGETS})
    if(arg_OUTPUT_TARGETS AND NOT arg_IMMEDIATE_CALL AND NOT arg_SOURCE_TARGETS)
        message(FATAL_ERROR "nt_add_translations: OUTPUT_TARGETS needs IMMEDIATE_CALL or SOURCE_TARGETS")
    endif()

    set(source_language en)
    if(DEFINED QT_I18N_SOURCE_LANGUAGE AND NOT QT_I18N_SOURCE_LANGUAGE STREQUAL "")
        set(source_language "${QT_I18N_SOURCE_LANGUAGE}")
    endif()
    set(ts_files ${arg_TS_FILES})
    set(plurals "${arg_PLURALS_TS_FILE}")
    if(NOT ts_files)
        # The TS files of the project's languages: <base>_<language>.ts.
        if(NOT QT_I18N_TRANSLATED_LANGUAGES)
            message(FATAL_ERROR "nt_add_translations: give TS_FILES, or the languages with "
                                "qt_standard_project_setup(I18N_TRANSLATED_LANGUAGES ...)")
        endif()
        set(base "${PROJECT_NAME}")
        if(arg_TS_FILE_BASE)
            set(base "${arg_TS_FILE_BASE}")
        endif()
        set(dir "${CMAKE_CURRENT_SOURCE_DIR}")
        if(arg_TS_OUTPUT_DIRECTORY)
            set(dir "${arg_TS_OUTPUT_DIRECTORY}")
        elseif(arg_TS_FILE_DIR)
            set(dir "${arg_TS_FILE_DIR}")
        endif()
        get_filename_component(dir "${dir}" ABSOLUTE)
        foreach(language IN LISTS QT_I18N_TRANSLATED_LANGUAGES)
            set(ts "${dir}/${base}_${language}.ts")
            set_source_files_properties("${ts}" PROPERTIES _NT_TS_LANGUAGE "${language}")
            list(APPEND ts_files "${ts}")
        endforeach()
        if(NOT plurals AND NOT arg_NO_GENERATE_PLURALS_TS_FILE AND
           NOT source_language IN_LIST QT_I18N_TRANSLATED_LANGUAGES)
            set(plurals "${dir}/${base}_${source_language}.ts")
        endif()
    endif()
    if(arg_TS_FILES_OUTPUT_VARIABLE)
        # As Qt gives them: the TS file of the plural forms first.
        set(${arg_TS_FILES_OUTPUT_VARIABLE} ${plurals} ${ts_files} PARENT_SCOPE)
    endif()

    # The sources are read from SOURCE_TARGETS, or from the targets collected at the end of the project.
    set(lupdate_args TS_FILES ${ts_files})
    if(plurals)
        list(APPEND lupdate_args PLURALS_TS_FILE "${plurals}")
    endif()
    set(source_targets ${arg_SOURCE_TARGETS})
    if(NOT source_targets AND arg_IMMEDIATE_CALL)
        nt_collect_translation_source_targets(source_targets DIRECTORY "${PROJECT_SOURCE_DIR}")
    endif()
    if(source_targets)
        list(APPEND lupdate_args SOURCE_TARGETS ${source_targets})
    endif()
    if(arg_SOURCES)
        list(APPEND lupdate_args SOURCES ${arg_SOURCES})
    endif()
    if(arg_INCLUDE_DIRECTORIES)
        list(APPEND lupdate_args INCLUDE_DIRECTORIES ${arg_INCLUDE_DIRECTORIES})
    endif()
    if(arg_LUPDATE_TARGET)
        list(APPEND lupdate_args LUPDATE_TARGET ${arg_LUPDATE_TARGET})
    endif()
    if(arg_LUPDATE_OPTIONS)
        list(APPEND lupdate_args OPTIONS ${arg_LUPDATE_OPTIONS})
    endif()
    nt_add_lupdate(${lupdate_args})

    set(lrelease_args TS_FILES ${ts_files})
    if(plurals)
        list(APPEND lrelease_args "${plurals}")
    endif()
    list(APPEND lrelease_args QM_FILES_OUTPUT_VARIABLE qm_files)
    foreach(keyword IN ITEMS QM_OUTPUT_DIRECTORY LRELEASE_TARGET)
        if(arg_${keyword})
            list(APPEND lrelease_args ${keyword} "${arg_${keyword}}")
        endif()
    endforeach()
    if(arg_MERGE_QT_TRANSLATIONS)
        list(APPEND lrelease_args MERGE_QT_TRANSLATIONS)
    endif()
    if(arg_QT_TRANSLATION_CATALOGS)
        list(APPEND lrelease_args QT_TRANSLATION_CATALOGS ${arg_QT_TRANSLATION_CATALOGS})
    endif()
    if(arg_LRELEASE_OPTIONS)
        list(APPEND lrelease_args OPTIONS ${arg_LRELEASE_OPTIONS})
    endif()
    nt_add_lrelease(${lrelease_args})

    if(arg_OUTPUT_TARGETS)
        set(${arg_OUTPUT_TARGETS} "" PARENT_SCOPE)
    endif()
    if(arg_QM_FILES_OUTPUT_VARIABLE)
        set(${arg_QM_FILES_OUTPUT_VARIABLE} "${qm_files}" PARENT_SCOPE)
        return()
    endif()
    # Embedded in each target under the prefix, by their paths in the binary directory.
    set(prefix /i18n)
    if(arg_RESOURCE_PREFIX)
        set(prefix "${arg_RESOURCE_PREFIX}")
    endif()
    foreach(target IN LISTS targets)
        get_property(count GLOBAL PROPERTY _NT_LINGUIST_RESOURCES_${target})
        set(resource "${target}_translations${count}")
        if(count STREQUAL "")
            set(count 1)
        else()
            math(EXPR count "${count} + 1")
        endif()
        set_property(GLOBAL PROPERTY _NT_LINGUIST_RESOURCES_${target} ${count})
        nt_add_resources(${target} "${resource}" PREFIX "${prefix}" BASE "${CMAKE_CURRENT_BINARY_DIR}"
            FILES ${qm_files})
    endforeach()
endfunction()

# Qt 5: makes a .qm file of each TS file and adds the names to <var>.
function(nt_add_translation var)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "OPTIONS")
    set(qm_files)
    foreach(ts IN LISTS arg_UNPARSED_ARGUMENTS)
        get_filename_component(abs "${ts}" ABSOLUTE)
        get_source_file_property(location "${abs}" OUTPUT_LOCATION)
        set(dir "${CMAKE_CURRENT_BINARY_DIR}")
        if(location)
            get_filename_component(dir "${location}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
        endif()
        get_filename_component(base "${abs}" NAME_WLE)
        set(qm "${dir}/${base}.qm")
        add_custom_command(
            OUTPUT "${qm}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${dir}"
            COMMAND ntlrelease ${arg_OPTIONS} "${abs}" -qm "${qm}"
            DEPENDS "${abs}" ntlrelease
            COMMENT "ntlrelease ${base}"
            VERBATIM)
        list(APPEND qm_files "${qm}")
    endforeach()
    set(${var} ${${var}} ${qm_files} PARENT_SCOPE)
endfunction()

# Qt 5: updates each TS file from the sources and directories given beside them, then makes its .qm file; adds the
# names of the .qm files to <var>. The TS files are updated when the sources change.
function(nt_create_translation var)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "OPTIONS")
    set(ts_files)
    set(inputs)
    set(depends)
    foreach(item IN LISTS arg_UNPARSED_ARGUMENTS)
        get_filename_component(abs "${item}" ABSOLUTE)
        if(abs MATCHES "\\.ts$")
            list(APPEND ts_files "${abs}")
        else()
            list(APPEND inputs "${abs}")
            if(IS_DIRECTORY "${abs}")
                file(GLOB_RECURSE inside LIST_DIRECTORIES false "${abs}/*")
                list(APPEND depends ${inside})
            else()
                list(APPEND depends "${abs}")
            endif()
        endif()
    endforeach()
    if(NOT ts_files)
        return()
    endif()
    set(qm_files)
    foreach(ts IN LISTS ts_files)
        get_filename_component(base "${ts}" NAME_WLE)
        set(qm "${CMAKE_CURRENT_BINARY_DIR}/${base}.qm")
        add_custom_command(
            OUTPUT "${qm}"
            COMMAND ntlupdate ${arg_OPTIONS} ${inputs} -ts "${ts}"
            COMMAND ntlrelease "${ts}" -qm "${qm}"
            DEPENDS ${depends} ntlupdate ntlrelease
            COMMENT "ntlupdate and ntlrelease ${base}"
            VERBATIM)
        list(APPEND qm_files "${qm}")
    endforeach()
    set(${var} ${${var}} ${qm_files} PARENT_SCOPE)
endfunction()

# The names of Qt: macros, so that the output variables reach the caller.
foreach(_nt_command IN ITEMS add_translations add_lupdate add_lrelease collect_translation_source_targets
                             add_translation create_translation)
    foreach(_nt_prefix IN ITEMS qt qt6)
        if(NOT COMMAND ${_nt_prefix}_${_nt_command})
            cmake_language(EVAL CODE "macro(${_nt_prefix}_${_nt_command})\n    nt_${_nt_command}(\${ARGV})\nendmacro()")
        endif()
    endforeach()
endforeach()
unset(_nt_command)
unset(_nt_prefix)
