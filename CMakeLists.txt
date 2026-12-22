cmake_minimum_required(VERSION 3.28)
project(itchl3 VERSION 2.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)
set(BUILD_SHARED_LIBS OFF)

# Tests, benchmarks and -Werror only when itchl3 is the top-level project, not when another project
# adds it with add_subdirectory or FetchContent.
option(ITCHL3_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})
# On Windows, MSVC's warnings are not kept at zero and the benchmarks, which time with Linux's
# counters (PROTOCOL.md section 6), do not build: both are off there by default.
if(PROJECT_IS_TOP_LEVEL AND NOT WIN32)
  set(ITCHL3_TOP_LEVEL_NOT_WINDOWS ON)
else()
  set(ITCHL3_TOP_LEVEL_NOT_WINDOWS OFF)
endif()
option(ITCHL3_BUILD_BENCHMARKS "Build the microbenchmarks" ${ITCHL3_TOP_LEVEL_NOT_WINDOWS})
option(ITCHL3_WERROR "Treat compiler warnings as errors" ${ITCHL3_TOP_LEVEL_NOT_WINDOWS})
option(ITCHL3_INSTALL "Install the book and study libraries and the CMake package (D024)"
       ${PROJECT_IS_TOP_LEVEL})
option(ITCHL3_DECODE_PACKED "Read fields through packed structs instead of memcpy (D005)" OFF)
option(ITCHL3_LIBFUZZER "Build the fuzz target with libFuzzer (Clang only)" OFF)

include(cmake/Dependencies.cmake)
find_package(Threads REQUIRED)  # ThreadedGzipReader (D053)

add_library(itchl3_warnings INTERFACE)
if(MSVC)
  target_compile_options(itchl3_warnings INTERFACE /W4 $<$<BOOL:${ITCHL3_WERROR}>:/WX>)
else()
  target_compile_options(itchl3_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion
                                                   -Wsign-conversion -Wold-style-cast
                                                   -Wnull-dereference
                                                   $<$<BOOL:${ITCHL3_WERROR}>:-Werror>)
endif()

# The commit, a clean tree and the tags protocol-freeze and protocol-v2, recorded at every build
# for the guard.
set(ITCHL3_BUILD_INFO ${PROJECT_BINARY_DIR}/generated/build_info.cpp)
add_custom_target(itchl3_build_info
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DOUTPUT=${ITCHL3_BUILD_INFO}
          -P ${PROJECT_SOURCE_DIR}/cmake/BuildInfo.cmake
  BYPRODUCTS ${ITCHL3_BUILD_INFO}
  VERBATIM)

string(TOUPPER "${CMAKE_BUILD_TYPE}" ITCHL3_BUILD_TYPE_UPPER)
string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${ITCHL3_BUILD_TYPE_UPPER}}" ITCHL3_CXX_FLAGS)

# The book: messages, framing, gzip input, order pool and index, level structures and Book.
add_library(itchl3_book
  src/arena.cpp
  src/gzip_reader.cpp
  src/messages.cpp
  src/orders.cpp
  src/threaded_gzip_reader.cpp
)
add_library(itchl3::book ALIAS itchl3_book)
# The include directory and the warnings hold inside this build tree only; cmake/Install.cmake gives
# the installed targets their own include directory.
target_include_directories(itchl3_book PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>)
target_compile_features(itchl3_book PUBLIC cxx_std_20)
target_link_libraries(itchl3_book
  PUBLIC ${ITCHL3_ZLIB_TARGET} PRIVATE Threads::Threads $<BUILD_INTERFACE:itchl3_warnings>)
target_compile_definitions(itchl3_book
  PUBLIC $<$<BOOL:${ITCHL3_DECODE_PACKED}>:ITCHL3_DECODE_PACKED>)

# The study built on the book: checks C1 to C6, R-a's counters, digests, check, dump and JSON.
add_library(itchl3_study
  src/check.cpp
  src/completeness.cpp
  src/dump.cpp
  src/json.cpp
  src/study.cpp
)
add_library(itchl3::study ALIAS itchl3_study)
target_link_libraries(itchl3_study PUBLIC itchl3_book PRIVATE $<BUILD_INTERFACE:itchl3_warnings>)

# What the itchl3 executable adds: the command line, the benchmark, the guard and the run log. On
# Windows, src/windows.cpp hashes with the system's CNG and refuses the bench (D046).
if(WIN32)
  set(ITCHL3_TOOL_SYSTEM src/windows.cpp)
else()
  set(ITCHL3_TOOL_SYSTEM src/bench.cpp src/sha256.cpp src/timer.cpp)
endif()
add_library(itchl3_tool
  src/app.cpp
  src/guard.cpp
  ${ITCHL3_TOOL_SYSTEM}
  ${ITCHL3_BUILD_INFO}
)
add_dependencies(itchl3_tool itchl3_build_info)
target_link_libraries(itchl3_tool PUBLIC itchl3_study PRIVATE itchl3_warnings)
if(WIN32)
  target_link_libraries(itchl3_tool PRIVATE bcrypt)
endif()
target_compile_definitions(itchl3_tool
  PRIVATE ITCHL3_RUN_LOG="${PROJECT_SOURCE_DIR}/bench-results/final/runs.jsonl"
          ITCHL3_HELD_OUT_RUN_LOG="${PROJECT_SOURCE_DIR}/bench-results/held-out/runs.jsonl"
          ITCHL3_HELD_OUT_V3_RUN_LOG="${PROJECT_SOURCE_DIR}/bench-results/held-out-v3/runs.jsonl"
          # The build type and its compiler flags, recorded in every benchmark result (6.1).
          ITCHL3_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
          ITCHL3_CXX_FLAGS="${ITCHL3_CXX_FLAGS}")

add_executable(itchl3 src/main.cpp)
target_link_libraries(itchl3 PRIVATE itchl3_tool itchl3_warnings)
if(WIN32)
  # Its manifest makes UTF-8 the program's ANSI code page, so that it takes every path (D046).
  target_sources(itchl3 PRIVATE src/itchl3.manifest)
endif()

# Fuzz targets: fuzz_stream takes bytes as a stream, fuzz_book a valid session it generates from
# them. libFuzzer under Clang, else replay drivers run as tests; fuzz_corpus writes the seeds.
if(ITCHL3_LIBFUZZER)
  foreach(target fuzz_stream fuzz_book)
    add_executable(${target} fuzz/${target}.cpp)
    target_compile_options(${target} PRIVATE -fsanitize=fuzzer)
    target_link_options(${target} PRIVATE -fsanitize=fuzzer)
  endforeach()
elseif(ITCHL3_BUILD_TESTS)
  add_executable(fuzz_stream fuzz/fuzz_stream.cpp fuzz/replay_main.cpp)
  add_executable(fuzz_book fuzz/fuzz_book.cpp fuzz/replay_random.cpp)
endif()
if(ITCHL3_LIBFUZZER OR ITCHL3_BUILD_TESTS)
  add_executable(fuzz_corpus fuzz/make_corpus.cpp)
  foreach(target fuzz_stream fuzz_book fuzz_corpus)
    target_link_libraries(${target} PRIVATE itchl3_study itchl3_warnings)
  endforeach()
endif()

if(ITCHL3_BUILD_TESTS)
  enable_testing()
  add_executable(itchl3_tests
    tests/alloc_counter.cpp
    tests/test_alloc_counter.cpp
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
    tests/test_threaded_gzip.cpp
  )
  target_link_libraries(itchl3_tests PRIVATE itchl3_tool itchl3_warnings GTest::gtest_main)
  target_compile_definitions(itchl3_tests PRIVATE ITCHL3_FUZZ_DICT="${PROJECT_SOURCE_DIR}/fuzz/itch.dict")
  if(NOT WIN32)
    target_sources(itchl3_tests PRIVATE tests/test_bench.cpp)
    # Count calls to the C allocation functions as well (tests/alloc_counter.cpp); MSVC's linker
    # cannot.
    target_link_options(itchl3_tests PRIVATE
      -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc,--wrap=posix_memalign)
  endif()
  include(GoogleTest)
  gtest_discover_tests(itchl3_tests DISCOVERY_MODE PRE_TEST)
  if(NOT ITCHL3_LIBFUZZER)
    add_test(NAME fuzz_stream_replay COMMAND fuzz_stream 20000)
    add_test(NAME fuzz_book_replay COMMAND fuzz_book 1000)
  endif()
  add_test(NAME fuzz_corpus COMMAND fuzz_corpus ${PROJECT_BINARY_DIR}/fuzz-corpus)
  if(WIN32)
    # A user's program: windows.h before every installed header in one file, and names that
    # windows.h makes macros after them in another (D046).
    add_executable(windows_headers tests/windows_headers/main.cpp tests/windows_headers/first.cpp
                                   tests/windows_headers/get_message.cpp)
    target_link_libraries(windows_headers PRIVATE itchl3_study)
    add_test(NAME windows_headers COMMAND windows_headers)
  endif()
  # Another project adds this one with add_subdirectory, links itchl3::book and runs; the
  # dependency sources already fetched here are reused, so the test downloads nothing.
  add_test(NAME consumer_add_subdirectory
    COMMAND ${CMAKE_CTEST_COMMAND} -C $<CONFIG>
      --build-and-test ${PROJECT_SOURCE_DIR}/tests/consumer ${PROJECT_BINARY_DIR}/consumer
      --build-generator ${CMAKE_GENERATOR}
      --build-options -DITCHL3_DIR=${PROJECT_SOURCE_DIR}
                      -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER} -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
                      -DCMAKE_BUILD_TYPE=Release -DITCHL3_INFLATE_LIB=${ITCHL3_INFLATE_LIB}
                      -DFETCHCONTENT_SOURCE_DIR_ZLIB-NG=${zlib-ng_SOURCE_DIR}
                      -DFETCHCONTENT_SOURCE_DIR_ZLIB=${zlib_SOURCE_DIR}
      --test-command ${CMAKE_CTEST_COMMAND} -C $<CONFIG> --output-on-failure)
  set_tests_properties(consumer_add_subdirectory PROPERTIES
    ENVIRONMENT CMAKE_BUILD_PARALLEL_LEVEL=2 TIMEOUT 900)
endif()

if(ITCHL3_BUILD_BENCHMARKS)
  add_executable(itchl3_micro bench/micro.cpp)
  target_link_libraries(itchl3_micro PRIVATE itchl3_book itchl3_warnings benchmark::benchmark)
  add_executable(machine_check bench/machine_check.cpp)
  target_link_libraries(machine_check PRIVATE itchl3_tool itchl3_warnings)
  add_executable(itchl3_distance bench/distance.cpp)
  target_link_libraries(itchl3_distance PRIVATE itchl3_tool itchl3_warnings)
  add_executable(itchl3_ref_probe bench/ref_probe.cpp)
  target_link_libraries(itchl3_ref_probe PRIVATE itchl3_tool itchl3_warnings)
  target_compile_definitions(itchl3_ref_probe
    PRIVATE ITCHL3_RUN_LOG="${PROJECT_SOURCE_DIR}/bench-results/final/runs.jsonl")
endif()

if(ITCHL3_INSTALL)
  include(cmake/Install.cmake)
endif()
