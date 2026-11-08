cmake_minimum_required(VERSION 3.24)
project(gnss_spp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
FetchContent_Declare(
  Eigen3
  GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
  GIT_TAG 3.4.0
  GIT_SHALLOW TRUE)
set(EIGEN_BUILD_DOC OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING_SAVED ${BUILD_TESTING})
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(Eigen3)
set(BUILD_TESTING ${BUILD_TESTING_SAVED} CACHE BOOL "" FORCE)

FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.7.1
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(Catch2)

add_library(gnss_core
  src/common/version.cpp
  src/common/time.cpp
  src/orbit/orbit.cpp
  src/orbit/orbit_simd.cpp
  src/clock/clock.cpp
  src/rinex/rinex.cpp
  src/geo/geo.cpp
  src/corrections/corrections.cpp
  src/solver/solver.cpp
  src/export/export.cpp
  src/batch/runner.cpp)
target_include_directories(gnss_core PUBLIC src)
target_link_libraries(gnss_core PUBLIC Eigen3::Eigen)
target_compile_options(gnss_core PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wconversion>
  $<$<CXX_COMPILER_ID:MSVC>:/W4>)

# Optional AVX2 for the batch orbit code only (no runtime dispatch, so the default build stays portable).
option(GNSS_AVX2 "Compile the SIMD orbit batch with -mavx2 (x86-64 CPUs with AVX2 only)" OFF)
if(GNSS_AVX2)
  set_source_files_properties(src/orbit/orbit_simd.cpp PROPERTIES COMPILE_OPTIONS "-mavx2")
endif()

add_executable(bench_orbit bench/bench_orbit.cpp)
target_link_libraries(bench_orbit PRIVATE gnss_core)

add_executable(gnss_spp src/cli/main.cpp)
target_link_libraries(gnss_spp PRIVATE gnss_core)
target_compile_options(gnss_spp PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wconversion>)

enable_testing()
include(CTest)
add_executable(unit_tests
  tests/unit/test_version.cpp
  tests/unit/test_orbit.cpp
  tests/unit/test_rinex.cpp
  tests/unit/test_geo_corrections.cpp
  tests/unit/test_solver.cpp
  tests/unit/test_galileo.cpp
  tests/unit/test_export.cpp
  tests/unit/test_orbit_simd.cpp
  tests/unit/test_batch.cpp
  tests/oracle/test_f2_oracle.cpp)
target_include_directories(unit_tests PRIVATE tests/oracle)
target_link_libraries(unit_tests PRIVATE gnss_core Catch2::Catch2WithMain)
target_compile_definitions(unit_tests PRIVATE
  GNSS_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/tests/data"
  GNSS_FULL_DATA_DIR="${CMAKE_SOURCE_DIR}/data/BOR100POL_2026288"
  GNSS_TEST_TMP_DIR="${CMAKE_BINARY_DIR}/test_tmp")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test_tmp")
include(Catch)
catch_discover_tests(unit_tests)

# ---- E3: MPI batch (optional) ----
find_package(MPI COMPONENTS CXX)
if(MPI_CXX_FOUND)
  # The test uses 3 ranks; CI runners have fewer cores (OpenMPI refuses to start without this flag).
  if(NOT WIN32)
    set(GNSS_MPIEXEC_EXTRA --oversubscribe)
  endif()
  add_executable(gnss_batch src/batch/gnss_batch.cpp)
  target_link_libraries(gnss_batch PRIVATE gnss_core MPI::MPI_CXX)
  add_test(NAME mpi_batch_matches_serial
    COMMAND ${CMAKE_COMMAND}
      -DGNSS_SPP=$<TARGET_FILE:gnss_spp> -DGNSS_BATCH=$<TARGET_FILE:gnss_batch>
      -DMPIEXEC=${MPIEXEC_EXECUTABLE} -DMPIEXEC_EXTRA=${GNSS_MPIEXEC_EXTRA} -DDATA_DIR=${CMAKE_SOURCE_DIR}/tests/data
      -DWORK_DIR=${CMAKE_BINARY_DIR}/mpi_test -P ${CMAKE_SOURCE_DIR}/tests/mpi/check_batch.cmake)
  set_tests_properties(mpi_batch_matches_serial PROPERTIES TIMEOUT 300)
else()
  message(STATUS "MPI not found: gnss_batch and its test are not built")
endif()
