# The Python package itchl3: the module _core over the book and the study, built by
# scikit-build-core from pyproject.toml.
cmake_minimum_required(VERSION 3.28)
project(itchl3_python LANGUAGES C CXX)

find_package(Python 3.10 REQUIRED
  COMPONENTS Interpreter Development.Module ${SKBUILD_SABI_COMPONENT})

# The repository below is not the top-level project here, so its tests, benchmarks, -Werror and
# install rules are off, and only the targets the module links are built. Its static libraries go
# into a shared module.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# With MSVC the module links the C and C++ runtime statically, so that the Windows wheel bundles no
# runtime DLL and needs none installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
add_subdirectory(.. itchl3 EXCLUDE_FROM_ALL)

# Pinned by full commit hash (D018).
include(FetchContent)
FetchContent_Declare(nanobind
  GIT_REPOSITORY https://github.com/wjakob/nanobind.git
  GIT_TAG 68480a9e6883bb1bf65e1925423321e2a89d07f9 # v3.1.0
  EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(nanobind)

# One module for CPython 3.12 and later on the stable ABI, and one for each of 3.10 and 3.11, where
# nanobind ignores STABLE_ABI. NOMINSIZE keeps nanobind from compiling for size the loop that decodes,
# fills the columns and applies the book, which takes a tenth less time of a large day with -O3 than
# with the -O2 of the rest (D077). MSVC has no level above its -O2.
nanobind_add_module(_core STABLE_ABI NB_STATIC NOMINSIZE NB_SUPPRESS_WARNINGS src/module.cpp)
if(NOT MSVC)
  target_compile_options(_core PRIVATE -O3)
endif()
target_link_libraries(_core PRIVATE itchl3::study itchl3_warnings)
# The module exports PyInit__core alone, so zlib-ng's zlib-named symbols stay inside it, apart from
# the interpreter's zlib. A Windows DLL exports only what is marked dllexport, PyInit__core and
# nanobind's two exception classes, and binds each import to the DLL it names.
if(APPLE)
  target_link_options(_core PRIVATE LINKER:-exported_symbol,_PyInit__core)
elseif(NOT WIN32)
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/_core.map "{ global: PyInit__core; local: *; };\n")
  target_link_options(_core PRIVATE LINKER:--version-script=${CMAKE_CURRENT_BINARY_DIR}/_core.map)
endif()
nanobind_add_stub(_core_stub MODULE _core OUTPUT _core.pyi MARKER_FILE py.typed
  PYTHON_PATH $<TARGET_FILE_DIR:_core> DEPENDS _core)

install(TARGETS _core LIBRARY DESTINATION itchl3)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/_core.pyi ${CMAKE_CURRENT_BINARY_DIR}/py.typed
  DESTINATION itchl3)
