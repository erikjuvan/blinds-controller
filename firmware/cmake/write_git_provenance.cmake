# Invoked on each build, including incremental builds and Git worktrees.
set(git_json "null")
if(GIT_EXECUTABLE AND EXISTS "${SOURCE_ROOT}/.git")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_ROOT}" rev-parse --verify HEAD
        RESULT_VARIABLE revision_result
        OUTPUT_VARIABLE revision
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    string(LENGTH "${revision}" revision_length)
    if(revision_result STREQUAL "0" AND revision MATCHES "^[0-9a-f]+$"
       AND (revision_length EQUAL 40 OR revision_length EQUAL 64))
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_ROOT}" status --porcelain=v1
                    --untracked-files=no --ignore-submodules=none
            RESULT_VARIABLE status_result
            OUTPUT_VARIABLE changes
            ERROR_QUIET
        )
        if(status_result STREQUAL "0")
            set(dirty false)
            if(NOT changes STREQUAL "")
                set(dirty true)
            endif()
            set(git_json "{\"commit\":\"${revision}\",\"dirty\":${dirty}}")
        endif()
    endif()
endif()

# configure_file only changes the generated source when the metadata changes.
string(REPLACE "\"" "\\\"" git_json_c "${git_json}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/git_provenance.c.in" "${OUTPUT_FILE}" @ONLY)
