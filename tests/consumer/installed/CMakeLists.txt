# A project that finds an installed itchl3 with find_package, built and run by CI's package job
# against a temporary prefix (D024).
cmake_minimum_required(VERSION 3.28)
project(itchl3_installed_consumer LANGUAGES CXX)

# MSVC's warnings are not kept at zero (D046).
if(MSVC)
  set(warnings /W4)
else()
  set(warnings -Wall -Wextra -Wpedantic -Werror)
endif()

find_package(itchl3 2.0 CONFIG REQUIRED)

add_executable(installed_consumer main.cpp)
target_link_libraries(installed_consumer PRIVATE itchl3::study)
target_compile_options(installed_consumer PRIVATE ${warnings})

# Every installed header, each compiled on its own against the installed targets.
get_target_property(include_dir itchl3::book INTERFACE_INCLUDE_DIRECTORIES)
file(GLOB headers ${include_dir}/itchl3/*.hpp)
list(LENGTH headers count)
if(count EQUAL 0)
  message(FATAL_ERROR "no header under ${include_dir}/itchl3")
endif()
set(units)
foreach(header ${headers})
  get_filename_component(name ${header} NAME_WE)
  set(unit ${PROJECT_BINARY_DIR}/headers/${name}.cpp)
  file(WRITE ${unit} "#include \"itchl3/${name}.hpp\"\n")
  list(APPEND units ${unit})
endforeach()
add_library(installed_headers OBJECT ${units})
target_link_libraries(installed_headers PRIVATE itchl3::study)

# The C++ examples of README.md, each built on its own as readme_N, in their order; CI's package job
# runs them on examples/sample.itch.gz.
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/../../../README.md readme)
set(example 0)
while(TRUE)
  string(FIND "${readme}" "\n```cpp\n" begin)
  if(begin EQUAL -1)
    break()
  endif()
  math(EXPR begin "${begin} + 8")
  string(SUBSTRING "${readme}" ${begin} -1 readme)
  string(FIND "${readme}" "\n```\n" end)
  math(EXPR end "${end} + 1")
  string(SUBSTRING "${readme}" 0 ${end} code)
  string(SUBSTRING "${readme}" ${end} -1 readme)
  math(EXPR example "${example} + 1")
  file(WRITE ${PROJECT_BINARY_DIR}/readme/readme_${example}.cpp "${code}")
  add_executable(readme_${example} ${PROJECT_BINARY_DIR}/readme/readme_${example}.cpp)
  target_link_libraries(readme_${example} PRIVATE itchl3::study)
  target_compile_options(readme_${example} PRIVATE ${warnings})
endwhile()
if(NOT example EQUAL 2)
  message(FATAL_ERROR "README.md has ${example} C++ examples, expected 2")
endif()

# The example that README.md names, whose output on the sample day CI compares with best_quote.txt.
add_executable(best_quote ${CMAKE_CURRENT_SOURCE_DIR}/../../../examples/best_quote.cpp)
target_link_libraries(best_quote PRIVATE itchl3::book)
target_compile_options(best_quote PRIVATE ${warnings})
