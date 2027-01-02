# SPDX-License-Identifier: LGPL-2.1-or-later
# The library for direct mesh editing. The core uses it. You can also build only this folder for its tests: see docs/BUILD.md.
cmake_minimum_required(VERSION 3.20)
project(occumesh CXX)
if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 20)
endif()
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_library(mesh_core STATIC
    src/basic.cpp
    src/select.cpp
    src/tools.cpp
    src/more.cpp src/build.cpp
)
target_include_directories(mesh_core PUBLIC src)
target_compile_options(mesh_core PRIVATE -Wall -Wextra -Wno-misleading-indentation)
add_executable(mesh_tests EXCLUDE_FROM_ALL tests/mesh_tests.cpp)
target_link_libraries(mesh_tests mesh_core)
