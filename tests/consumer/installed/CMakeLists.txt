# A project that finds an installed itchl3 with find_package, built and run by CI's package job
# against a temporary prefix (D024).
cmake_minimum_required(VERSION 3.28)
project(itchl3_installed_consumer LANGUAGES CXX)

find_package(itchl3 1.0 CONFIG REQUIRED)

add_executable(installed_consumer main.cpp)
target_link_libraries(installed_consumer PRIVATE itchl3::study)
target_compile_options(installed_consumer PRIVATE -Wall -Wextra -Wpedantic -Werror)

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
