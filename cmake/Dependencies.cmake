# Every dependency is pinned by full commit hash (D018).
include(FetchContent)

if(ITCHL3_BUILD_TESTS)
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
  # With MSVC, the same C runtime library as the code it tests.
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_Declare(googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG 063de7e9578f82b369302001269680b4b1553359 # v1.18.0
    EXCLUDE_FROM_ALL SYSTEM)
  FetchContent_MakeAvailable(googletest)
endif()

if(ITCHL3_BUILD_BENCHMARKS)
  set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  set(BENCHMARK_ENABLE_WERROR OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(benchmark
    GIT_REPOSITORY https://github.com/google/benchmark.git
    GIT_TAG a6b4a9f00b36c19af9997d68a1cf6e0b5b3d032c # v1.10.0
    EXCLUDE_FROM_ALL SYSTEM)
  FetchContent_MakeAvailable(benchmark)
endif()

# The decompression library of D006: zlib-ng in zlib-compatible mode by default, zlib for the
# comparison of PROTOCOL.md 6.8. Linked statically (PROTOCOL.md 6.2).
set(ITCHL3_INFLATE_LIB "zlib-ng" CACHE STRING "zlib-ng or zlib")
set_property(CACHE ITCHL3_INFLATE_LIB PROPERTY STRINGS zlib-ng zlib)
if(ITCHL3_INFLATE_LIB STREQUAL "zlib-ng")
  set(ZLIB_COMPAT ON CACHE BOOL "" FORCE)
  set(ZLIB_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
  set(ZLIBNG_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
  set(WITH_GTEST OFF CACHE BOOL "" FORCE)
  set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
  FetchContent_Declare(zlib-ng
    GIT_REPOSITORY https://github.com/zlib-ng/zlib-ng.git
    GIT_TAG 12731092979c6d07f42da27da673a9f6c7b13586 # 2.3.3
    EXCLUDE_FROM_ALL SYSTEM)
  set(BUILD_TESTING_SAVED ${BUILD_TESTING})
  set(BUILD_TESTING OFF)
  FetchContent_MakeAvailable(zlib-ng)
  set(BUILD_TESTING ${BUILD_TESTING_SAVED})
  set(ITCHL3_ZLIB_TARGET zlib-ng)
elseif(ITCHL3_INFLATE_LIB STREQUAL "zlib")
  set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
  set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
  set(ZLIB_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(zlib
    GIT_REPOSITORY https://github.com/madler/zlib.git
    GIT_TAG 99623ef7097352da7993ba614161fd6a311e046e # v1.4
    EXCLUDE_FROM_ALL SYSTEM)
  FetchContent_MakeAvailable(zlib)
  set(ITCHL3_ZLIB_TARGET zlibstatic)
else()
  message(FATAL_ERROR "ITCHL3_INFLATE_LIB must be zlib-ng or zlib, not ${ITCHL3_INFLATE_LIB}")
endif()
