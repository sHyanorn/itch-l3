# A project that uses itchl3 as a subdirectory, built and run by the test consumer_add_subdirectory.
cmake_minimum_required(VERSION 3.28)
project(itchl3_consumer LANGUAGES C CXX)

add_subdirectory(${ITCHL3_DIR} itchl3)
foreach(t itchl3_tests itchl3_micro fuzz_stream fuzz_book fuzz_corpus)
  if(TARGET ${t})
    message(FATAL_ERROR "${t} is built for a project that only adds itchl3")
  endif()
endforeach()

add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE itchl3::core)
target_compile_definitions(consumer PRIVATE ITCHL3_DIR="${ITCHL3_DIR}")
