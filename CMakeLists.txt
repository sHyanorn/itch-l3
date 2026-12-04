cmake_minimum_required(VERSION 3.28)
project(itchl3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
set(BUILD_SHARED_LIBS OFF)

option(ITCHL3_BUILD_TESTS "Build the unit tests" ON)
option(ITCHL3_BUILD_BENCHMARKS "Build the microbenchmarks" ON)
option(ITCHL3_WERROR "Treat compiler warnings as errors" ON)
option(ITCHL3_DECODE_PACKED "Read fields through packed structs instead of memcpy (D005)" OFF)
option(ITCHL3_LIBFUZZER "Build the fuzz target with libFuzzer (Clang only)" OFF)

include(cmake/Dependencies.cmake)

add_library(itchl3_warnings INTERFACE)
target_compile_options(itchl3_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion
                                                   $<$<BOOL:${ITCHL3_WERROR}>:-Werror>)

# The commit, a clean tree and the tag protocol-freeze, recorded at every build for the guard.
set(ITCHL3_BUILD_INFO ${CMAKE_BINARY_DIR}/generated/build_info.cpp)
add_custom_target(itchl3_build_info
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DOUTPUT=${ITCHL3_BUILD_INFO}
          -P ${CMAKE_SOURCE_DIR}/cmake/BuildInfo.cmake
  BYPRODUCTS ${ITCHL3_BUILD_INFO}
  VERBATIM)

string(TOUPPER "${CMAKE_BUILD_TYPE}" ITCHL3_BUILD_TYPE_UPPER)
string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${ITCHL3_BUILD_TYPE_UPPER}}" ITCHL3_CXX_FLAGS)
add_library(itchl3_core
  src/app.cpp
  src/bench.cpp
  src/check.cpp
  src/completeness.cpp
  src/dump.cpp
  src/guard.cpp
  src/handler.cpp
  src/gzip_reader.cpp
  src/json.cpp
  src/messages.cpp
  src/sha256.cpp
  src/timer.cpp
  ${ITCHL3_BUILD_INFO}
)
add_dependencies(itchl3_core itchl3_build_info)
target_include_directories(itchl3_core PUBLIC include)
target_link_libraries(itchl3_core PUBLIC ${ITCHL3_ZLIB_TARGET} PRIVATE itchl3_warnings)
target_compile_definitions(itchl3_core
  PUBLIC $<$<BOOL:${ITCHL3_DECODE_PACKED}>:ITCHL3_DECODE_PACKED>
  PRIVATE ITCHL3_RUN_LOG="${CMAKE_SOURCE_DIR}/bench-results/final/runs.jsonl"
          # The build type and its compiler flags, recorded in every benchmark result (6.1).
          ITCHL3_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
          ITCHL3_CXX_FLAGS="${ITCHL3_CXX_FLAGS}")

add_executable(itchl3 src/main.cpp)
target_link_libraries(itchl3 PRIVATE itchl3_core itchl3_warnings)

# Fuzz target over framer and decoder: libFuzzer under Clang, else a replay driver run as a test.
if(ITCHL3_LIBFUZZER)
  add_executable(fuzz_stream fuzz/fuzz_stream.cpp)
  target_compile_options(fuzz_stream PRIVATE -fsanitize=fuzzer)
  target_link_options(fuzz_stream PRIVATE -fsanitize=fuzzer)
else()
  add_executable(fuzz_stream fuzz/fuzz_stream.cpp fuzz/replay_main.cpp)
endif()
target_link_libraries(fuzz_stream PRIVATE itchl3_core itchl3_warnings)

if(ITCHL3_BUILD_TESTS)
  enable_testing()
  add_executable(itchl3_tests
    tests/alloc_counter.cpp
    tests/test_alloc_counter.cpp
    tests/test_bench.cpp
    tests/test_book.cpp
    tests/test_check.cpp
    tests/test_distance.cpp
    tests/test_dump.cpp
    tests/test_endian.cpp
    tests/test_framing.cpp
    tests/test_guard.cpp
    tests/test_histogram.cpp
    tests/test_json.cpp
    tests/test_messages.cpp
    tests/test_orders.cpp
    tests/test_property.cpp
    tests/test_sha256.cpp
  )
  target_link_libraries(itchl3_tests PRIVATE itchl3_core itchl3_warnings GTest::gtest_main)
  # Count calls to the C allocation functions as well (tests/alloc_counter.cpp).
  target_link_options(itchl3_tests PRIVATE
    -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc,--wrap=posix_memalign)
  include(GoogleTest)
  gtest_discover_tests(itchl3_tests DISCOVERY_MODE PRE_TEST)
  if(NOT ITCHL3_LIBFUZZER)
    add_test(NAME fuzz_stream_replay COMMAND fuzz_stream 20000)
  endif()
endif()

if(ITCHL3_BUILD_BENCHMARKS)
  add_executable(itchl3_micro bench/micro.cpp)
  target_link_libraries(itchl3_micro PRIVATE itchl3_core itchl3_warnings benchmark::benchmark)
  add_executable(machine_check bench/machine_check.cpp)
  target_link_libraries(machine_check PRIVATE itchl3_core itchl3_warnings)
  add_executable(itchl3_distance bench/distance.cpp)
  target_link_libraries(itchl3_distance PRIVATE itchl3_core itchl3_warnings)
endif()
