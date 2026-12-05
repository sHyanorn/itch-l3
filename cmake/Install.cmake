# What `cmake --install` puts under its prefix (D024): the static libraries of the book and the
# study, the headers they need, the static inflate library the book links, and the package files
# that find_package(itchl3 CONFIG) reads, with the targets itchl3::book and itchl3::study. The
# executable, its tool library, the tests and the benchmarks are not installed.
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(ITCHL3_PACKAGE_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/itchl3)

set_target_properties(itchl3_book PROPERTIES EXPORT_NAME book)
set_target_properties(itchl3_study PROPERTIES EXPORT_NAME study)
install(TARGETS itchl3_book itchl3_study
  EXPORT itchl3Targets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
# zlib-ng (or zlib) is built here and linked statically (D006); it goes in a directory of its own,
# so that it never replaces a libz.a already under the prefix. Its headers are not installed: no
# installed header includes them, and zlib would otherwise install its PUBLIC_HEADER files.
set_property(TARGET ${ITCHL3_ZLIB_TARGET} PROPERTY PUBLIC_HEADER "")
install(TARGETS ${ITCHL3_ZLIB_TARGET}
  EXPORT itchl3Targets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}/itchl3)

# The headers of the two libraries; those of the tool library (app, bench, build_info, guard,
# sha256, timer) stay out.
install(FILES
  include/itchl3/arena.hpp
  include/itchl3/book.hpp
  include/itchl3/check.hpp
  include/itchl3/completeness.hpp
  include/itchl3/distance.hpp
  include/itchl3/dump.hpp
  include/itchl3/endian.hpp
  include/itchl3/frame_reader.hpp
  include/itchl3/gzip_reader.hpp
  include/itchl3/histogram.hpp
  include/itchl3/json.hpp
  include/itchl3/levels.hpp
  include/itchl3/messages.hpp
  include/itchl3/orders.hpp
  include/itchl3/study.hpp
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/itchl3)

install(EXPORT itchl3Targets NAMESPACE itchl3:: DESTINATION ${ITCHL3_PACKAGE_DIR})
configure_package_config_file(cmake/itchl3Config.cmake.in
  ${PROJECT_BINARY_DIR}/package/itchl3Config.cmake
  INSTALL_DESTINATION ${ITCHL3_PACKAGE_DIR})
write_basic_package_version_file(${PROJECT_BINARY_DIR}/package/itchl3ConfigVersion.cmake
  COMPATIBILITY SameMajorVersion)
install(FILES ${PROJECT_BINARY_DIR}/package/itchl3Config.cmake
  ${PROJECT_BINARY_DIR}/package/itchl3ConfigVersion.cmake
  DESTINATION ${ITCHL3_PACKAGE_DIR})
