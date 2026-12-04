# Run at every build (cmake -P) by the build_info target: records the commit, whether the tree is
# clean and whether the commit contains the tags protocol-freeze and protocol-v2, for the guard of
# PROTOCOL.md 1.4 and the held-out files of version 2 (PROTOCOL.md version 2, section 1.4).
# A tree without git metadata (an archive copy) records an unknown commit that lacks the tag.
# Inputs: SOURCE_DIR, OUTPUT.
find_package(Git QUIET)
set(commit "unknown")
set(clean "false")
set(frozen "false")
set(v2_frozen "false")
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
endif()
set(content "#include \"itchl3/build_info.hpp\"

namespace itchl3 {

const BuildInfo kBuildInfo{\"${commit}\", ${clean}, ${frozen}, ${v2_frozen}};

}  // namespace itchl3
")
if(EXISTS "${OUTPUT}")
  file(READ "${OUTPUT}" old)
endif()
if(NOT old STREQUAL content)
  file(WRITE "${OUTPUT}" "${content}")
endif()
