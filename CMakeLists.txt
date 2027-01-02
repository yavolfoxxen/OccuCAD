# SPDX-License-Identifier: LGPL-2.1-or-later
cmake_minimum_required(VERSION 3.20)
project(occucad C CXX)
set(CMAKE_CXX_STANDARD 23)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(DEPS "${CMAKE_SOURCE_DIR}/.." CACHE PATH "Folder with src/ and build/")
set(OCCT_DIR "${DEPS}/build/occt-host-install" CACHE PATH "Installed OpenCASCADE")
file(GLOB GCS third_party/freecad/Mod/Sketcher/App/planegcs/*.cpp)
add_library(planegcs STATIC ${GCS})
target_include_directories(planegcs PUBLIC third_party/freecad/Mod/Sketcher/App/planegcs third_party/shims third_party/freecad)
target_include_directories(planegcs SYSTEM PUBLIC "${DEPS}/src/eigen" "${DEPS}/src/boost_inc")
target_compile_options(planegcs PRIVATE -w)
set_source_files_properties(third_party/freecad/Mod/Sketcher/App/planegcs/GCS.cpp PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/third_party/shims/small_qr.h")
target_compile_definitions(planegcs PUBLIC EIGEN_MPL2_ONLY)
find_package(OpenCASCADE REQUIRED CONFIG PATHS "${OCCT_DIR}/lib/cmake/opencascade" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_package(Threads REQUIRED)
add_subdirectory(mesh)   # The tools for points, edges and faces of a mesh
add_library(vrcad_core STATIC   # One file on each line. This prevents git conflicts.
    core/src/cage.cpp
    core/src/direct.cpp
    core/src/datum.cpp
    core/src/measures.cpp
    core/src/screw_joint.cpp core/src/extrude_end.cpp
    core/src/cmd_datum.cpp
    core/src/whole_shape.cpp
    core/src/gap.cpp
    core/src/gear.cpp
    core/src/bevel.cpp
    core/src/rack.cpp
    core/src/rims.cpp
    core/src/line_pattern.cpp
    core/src/two_radii.cpp
    core/src/twist.cpp
    core/src/gear_mate.cpp
    core/src/bolt.cpp
    core/src/expr.cpp
    core/src/sketch.cpp
    core/src/spline.cpp
    core/src/fit.cpp
    core/src/thin.cpp
    core/src/formats_cad.cpp
    core/src/formats_mesh.cpp
    core/src/svg.cpp
    core/src/kernel.cpp
    core/src/output.cpp
    core/src/painted.cpp
    core/src/pick.cpp
    core/src/place.cpp
    core/src/joints.cpp
    core/src/touch.cpp
    core/src/planes.cpp
    core/src/pins.cpp
    core/src/plate.cpp
    core/src/split.cpp
    core/src/hollow.cpp
    core/src/ball_shell.cpp
    core/src/inset.cpp
    core/src/thread_shell.cpp
    core/src/clips.cpp
    core/src/lid.cpp
    core/src/screw_post.cpp
    core/src/track.cpp
    core/src/scale.cpp
    core/src/loft.cpp
    core/src/taper.cpp
    core/src/refs.cpp
    core/src/pipe.cpp
    core/src/fill.cpp
    core/src/wrap.cpp
    core/src/hinge.cpp
    core/src/gridbox.cpp
    core/src/contact.cpp
    core/src/face_corners.cpp
    core/src/import_zero.cpp
    core/src/largest.cpp
    core/src/face_lines.cpp
    core/src/same_edges.cpp
    core/src/solid_delete.cpp
    core/src/model_lines.cpp
    core/src/along.cpp
    core/src/complete.cpp
    core/src/constrain_all.cpp
    core/src/sketch_touch.cpp
    core/src/free_pull.cpp
    core/src/print_sides.cpp
    core/src/middle.cpp
    core/src/face_copy.cpp
    core/src/sketch_split.cpp
    core/src/session.cpp
    core/src/session_util.cpp
    core/src/document.cpp
    core/src/evaluate.cpp
    core/src/own_copy.cpp
    core/src/keep_data.cpp
    core/src/screws.cpp
    core/src/inserted.cpp
    core/src/pictures.cpp
    core/src/state.cpp
    core/src/cmd_sketch.cpp
    core/src/cmd_feature.cpp
    core/src/cmd_table.cpp
)
target_include_directories(vrcad_core PUBLIC core/src)
target_include_directories(vrcad_core SYSTEM PUBLIC ${OpenCASCADE_INCLUDE_DIR} third_party/nlohmann third_party/earcut)
set(TK TKFillet TKOffset TKFeat TKBool TKBO TKMesh TKPrim TKShHealing TKTopAlgo TKGeomAlgo TKBRep TKGeomBase TKG3d TKG2d TKMath TKernel)
if(TARGET TKDESTEP)
  target_compile_definitions(vrcad_core PUBLIC VRCAD_STEP)
  list(PREPEND TK TKDESTEP TKXSBase TKDE)
endif()
if(TARGET TKDEIGES)
  target_compile_definitions(vrcad_core PUBLIC VRCAD_IGES)
  list(PREPEND TK TKDEIGES)
endif()
target_link_libraries(vrcad_core PUBLIC mesh_core planegcs -Wl,--start-group ${TK} -Wl,--end-group Threads::Threads)
target_compile_options(vrcad_core PRIVATE -Wall -Wextra)
option(VRCAD_TESTS "Build the tests" ON)
if(VRCAD_TESTS)
  add_executable(core_fuzz EXCLUDE_FROM_ALL core/tests/core_fuzz.cpp)
  target_link_libraries(core_fuzz vrcad_core)
  add_executable(sketch_fuzz EXCLUDE_FROM_ALL core/tests/sketch_fuzz.cpp)
  target_link_libraries(sketch_fuzz vrcad_core)
  add_executable(core_parts EXCLUDE_FROM_ALL core/tests/core_parts.cpp)
  target_link_libraries(core_parts vrcad_core)
  add_executable(core_mix EXCLUDE_FROM_ALL core/tests/core_mix.cpp)
  target_link_libraries(core_mix vrcad_core)
  add_executable(core_change EXCLUDE_FROM_ALL core/tests/core_change.cpp)
  target_link_libraries(core_change vrcad_core)
  add_executable(core_bench EXCLUDE_FROM_ALL core/tests/core_bench.cpp)
  target_link_libraries(core_bench vrcad_core)
  # One file for each subject. Thus a small change compiles only one of them. Do not use -O0 for these files: the linker then
  # takes slow inline functions from them into the solver.
  add_executable(core_tests core/tests/core_tests.cpp core/tests/sketch_tests.cpp core/tests/feature_tests.cpp core/tests/solid_tests.cpp
    core/tests/datum_tests.cpp core/tests/machine_tests.cpp core/tests/file_tests.cpp core/tests/document_tests.cpp)
  target_link_libraries(core_tests vrcad_core)
  if(ANDROID)  # A static program can run in qemu-aarch64-static on a PC.
    add_library(log STATIC core/tests/android_log_stub.c)
    target_link_options(core_tests PRIVATE -static -L${CMAKE_BINARY_DIR})
    add_dependencies(core_tests log)
  endif()
endif()
option(VRCAD_GODOT "Build the Godot library" ON)
if(VRCAD_GODOT)
  set(GODOTCPP_API_VERSION "4.8" CACHE STRING "")
  set(GODOTCPP_BUILD_PROFILE "${CMAKE_SOURCE_DIR}/gdext/build_profile.json" CACHE FILEPATH "")
  add_subdirectory("${DEPS}/src/godot-cpp" godot-cpp EXCLUDE_FROM_ALL)
  add_library(vrcad SHARED
    gdext/vrcad_node.cpp
    mesh/gdext/mesh_node.cpp
  )
  target_link_libraries(vrcad PRIVATE vrcad_core godot::cpp)
  target_link_options(vrcad PRIVATE -Wl,--gc-sections -Wl,--exclude-libs,ALL -Wl,-z,max-page-size=16384 -Wl,-s)
  if(ANDROID)
    set_target_properties(vrcad PROPERTIES OUTPUT_NAME vrcad.android.arm64 LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/app/bin)
  else()
    set_target_properties(vrcad PROPERTIES OUTPUT_NAME vrcad.linux.x86_64 LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/app/bin)
  endif()
endif()
