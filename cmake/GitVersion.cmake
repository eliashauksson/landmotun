# Run as a script (cmake -P) on every build. Writes OUTPUT from INPUT with the
# current git description. Falls back to "unknown" without git, outside a
# repository, or before the first commit.
#
# Inputs: GIT_EXECUTABLE, SOURCE_DIR, INPUT, OUTPUT, LM_VERSION

set(LM_GIT_DESCRIBE "unknown")

if(GIT_EXECUTABLE)
    # --always: abbreviated hash when there is no tag.
    # --dirty:  appends "-dirty" when tracked files have uncommitted changes.
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --always --dirty --abbrev=12
        WORKING_DIRECTORY "${SOURCE_DIR}"
        RESULT_VARIABLE git_result
        OUTPUT_VARIABLE git_output
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(git_result EQUAL 0 AND NOT git_output STREQUAL "")
        set(LM_GIT_DESCRIBE "${git_output}")
    endif()
endif()

configure_file("${INPUT}" "${OUTPUT}" @ONLY)
