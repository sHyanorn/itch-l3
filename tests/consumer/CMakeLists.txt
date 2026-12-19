# A project that uses itchl3 as a subdirectory, built and run by the test consumer_add_subdirectory.
cmake_minimum_required(VERSION 3.28)
project(itchl3_consumer LANGUAGES C CXX)

add_subdirectory(${ITCHL3_DIR} itchl3)
foreach(t itchl3_tests itchl3_micro fuzz_stream fuzz_book fuzz_corpus)
  if(TARGET ${t})
    message(FATAL_ERROR "${t} is built for a project that only adds itchl3")
  endif()
endforeach()

# The book alone, as a program that reads the feed would use it.
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE itchl3::book)
# The executable's internal library, whose run log must lie in itchl3's tree.
add_executable(run_log_check run_log_check.cpp)
target_link_libraries(run_log_check PRIVATE itchl3_tool)
target_compile_definitions(run_log_check PRIVATE ITCHL3_DIR="${ITCHL3_DIR}")

enable_testing()
add_test(NAME consumer COMMAND consumer)
add_test(NAME run_log_check COMMAND run_log_check)
