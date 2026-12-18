# Run at every build (cmake -P) by the build_info target: records the commit, whether the tree is
# clean and whether the commit contains the tags protocol-freeze, protocol-v2, protocol-v3 and
# protocol-v4, for the guard of PROTOCOL.md 1.4, the held-out files of versions 2 and 3 and the
# evaluation days of version 4 (PROTOCOL.md version 2, section 1.4; version 3, section 1.4;
# version 4, section 1.2).
# A tree without git metadata (an archive copy) records an unknown commit that lacks the tag.
# Inputs: SOURCE_DIR, OUTPUT.
find_package(Git QUIET)
set(commit "unknown")
set(clean "false")
set(frozen "false")
set(v2_frozen "false")
set(v3_frozen "false")
set(v4_frozen "false")
if(GIT_FOUND AND EXISTS "${SOURCE_DIR}/.git")
  execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD WORKING_DIRECTORY "${SOURCE_DIR}"
                  OUTPUT_VARIABLE out RESULT_VARIABLE rc OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(rc EQUAL 0)
    set(commit "${out}")
  endif()
  execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain WORKING_DIRECTORY "${SOURCE_DIR}"
                  OUTPUT_VARIABLE out RESULT_VARIABLE rc ERROR_QUIET)
  if(rc EQUAL 0 AND out STREQUAL "")
    set(clean "true")
  endif()
  execute_process(COMMAND "${GIT_EXECUTABLE}" merge-base --is-ancestor protocol-freeze HEAD
                  WORKING_DIRECTORY "${SOURCE_DIR}" RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  if(rc EQUAL 0)
    set(frozen "true")
  endif()
  execute_process(COMMAND "${GIT_EXECUTABLE}" merge-base --is-ancestor protocol-v2 HEAD
                  WORKING_DIRECTORY "${SOURCE_DIR}" RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  if(rc EQUAL 0)
    set(v2_frozen "true")
  endif()
  execute_process(COMMAND "${GIT_EXECUTABLE}" merge-base --is-ancestor protocol-v3 HEAD
                  WORKING_DIRECTORY "${SOURCE_DIR}" RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  if(rc EQUAL 0)
    set(v3_frozen "true")
  endif()
  execute_process(COMMAND "${GIT_EXECUTABLE}" merge-base --is-ancestor protocol-v4 HEAD
                  WORKING_DIRECTORY "${SOURCE_DIR}" RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
  if(rc EQUAL 0)
    set(v4_frozen "true")
  endif()
endif()
set(content "#include \"itchl3/build_info.hpp\"

namespace itchl3 {

const BuildInfo kBuildInfo{\"${commit}\", ${clean}, ${frozen}, ${v2_frozen}, ${v3_frozen}, ${v4_frozen}};

}  // namespace itchl3
")
if(EXISTS "${OUTPUT}")
  file(READ "${OUTPUT}" old)
endif()
if(NOT old STREQUAL content)
  file(WRITE "${OUTPUT}" "${content}")
endif()
