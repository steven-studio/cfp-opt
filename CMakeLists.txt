cmake_minimum_required(VERSION 3.20)

# ---------------------------------------------------------------------------
# cfp-opt: Counterfactual Partitioning, operator-agnostic core.
#
# CFPCore is header-only (include/cfp/Core) and exports the target cfp::core.
#
#   cmake -G Ninja -S . -B build && ninja -C build && ctest --test-dir build
#
# A consumer finds it either from this build tree,
#   cmake ... -DCFPCore_DIR=<cfp-opt>/build
# or from an install,
#   cmake --install build --prefix <prefix>;  cmake ... -DCMAKE_PREFIX_PATH=<prefix>
# and then
#   find_package(CFPCore REQUIRED)
#   target_link_libraries(<target> PUBLIC cfp::core)
# ---------------------------------------------------------------------------

project(CFPCore VERSION 0.1.0 LANGUAGES CXX)

option(CFP_BUILD_TESTS "Build the compile and unit tests" ${PROJECT_IS_TOP_LEVEL})

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(cfp-core INTERFACE)
add_library(cfp::core ALIAS cfp-core)
set_target_properties(cfp-core PROPERTIES EXPORT_NAME core)
# C++17: the oldest standard of a consumer (gemm-opt-mlir builds as C++17).
target_compile_features(cfp-core INTERFACE cxx_std_17)
target_include_directories(cfp-core INTERFACE
  "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")

set(CFP_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/CFPCore")

# Install tree.
install(TARGETS cfp-core EXPORT CFPCoreTargets)
install(DIRECTORY include/cfp DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(EXPORT CFPCoreTargets NAMESPACE cfp:: DESTINATION "${CFP_CMAKE_DIR}")
configure_package_config_file(cmake/CFPCoreConfig.cmake.in
  "${PROJECT_BINARY_DIR}/CFPCoreConfig.cmake" INSTALL_DESTINATION "${CFP_CMAKE_DIR}")
write_basic_package_version_file("${PROJECT_BINARY_DIR}/CFPCoreConfigVersion.cmake"
  COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
install(FILES "${PROJECT_BINARY_DIR}/CFPCoreConfig.cmake"
  "${PROJECT_BINARY_DIR}/CFPCoreConfigVersion.cmake" DESTINATION "${CFP_CMAKE_DIR}")

# Build tree: CFPCore_DIR=<this build directory> works without installing.
export(EXPORT CFPCoreTargets NAMESPACE cfp:: FILE "${PROJECT_BINARY_DIR}/CFPCoreTargets.cmake")

if(CFP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(test)
endif()
