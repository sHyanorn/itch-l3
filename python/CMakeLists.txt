# The Python package itchl3: the module _core over the book and the study, built by
# scikit-build-core from pyproject.toml.
cmake_minimum_required(VERSION 3.28)
project(itchl3_python LANGUAGES C CXX)

find_package(Python 3.12 REQUIRED
  COMPONENTS Interpreter Development.Module ${SKBUILD_SABI_COMPONENT})

# The repository below is not the top-level project here, so its tests, benchmarks, -Werror and
# install rules are off, and only the targets the module links are built. Its static libraries go
# into a shared module.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_subdirectory(.. itchl3 EXCLUDE_FROM_ALL)

# Pinned by full commit hash (D018).
include(FetchContent)
FetchContent_Declare(nanobind
  GIT_REPOSITORY https://github.com/wjakob/nanobind.git
  GIT_TAG 68480a9e6883bb1bf65e1925423321e2a89d07f9 # v3.1.0
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(nanobind)

# One module for CPython 3.12 and later. NOMINSIZE keeps -O2 on the loop that decodes, fills the
# columns and applies the book, which nanobind would otherwise compile for size.
nanobind_add_module(_core STABLE_ABI NB_STATIC NOMINSIZE NB_SUPPRESS_WARNINGS src/module.cpp)
target_link_libraries(_core PRIVATE itchl3::study itchl3_warnings)
# The module exports PyInit__core alone, so zlib-ng's zlib-named symbols stay inside it, apart from
# the interpreter's zlib.
if(APPLE)
  target_link_options(_core PRIVATE LINKER:-exported_symbol,_PyInit__core)
else()
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/_core.map "{ global: PyInit__core; local: *; };\n")
  target_link_options(_core PRIVATE LINKER:--version-script=${CMAKE_CURRENT_BINARY_DIR}/_core.map)
endif()
nanobind_add_stub(_core_stub MODULE _core OUTPUT _core.pyi MARKER_FILE py.typed
  PYTHON_PATH $<TARGET_FILE_DIR:_core> DEPENDS _core)

install(TARGETS _core LIBRARY DESTINATION itchl3)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/_core.pyi ${CMAKE_CURRENT_BINARY_DIR}/py.typed
  DESTINATION itchl3)
# The licences of the code the module holds besides this repository's: nanobind and the robin-map
# it bundles. zlib-ng's licence asks for no notice in a binary.
install(FILES ${nanobind_SOURCE_DIR}/LICENSE DESTINATION ${SKBUILD_METADATA_DIR}/licenses/nanobind)
install(FILES ${nanobind_SOURCE_DIR}/ext/robin_map/LICENSE
  DESTINATION ${SKBUILD_METADATA_DIR}/licenses/robin-map)
