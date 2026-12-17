# =============================================================================
# driftsim: electron drift in the AlphaChamber (anode + two grids)
#           with Garfield++ and a COMSOL field map.
#
# Layout
#   main.cpp          entry point, one executable "driftsim" with several modes
#   plotGas.cpp       ROOT macro: show a gas table (copied into the build folder)
#   include/          headers of the framework (namespace driftsim)
#   src/              implementation; built as static library "driftsim_core"
#   config/           run configuration (ROOT TEnv format), see chamber.cfg
#   comsol_data/      COMSOL exports: mesh, materials, potentials   (input)
#   gas_data/         Magboltz gas tables (*.gas), SRIM tables       (input)
#
# Build
#   source /home/chris/garfield/garfield-install/share/Garfield/setupGarfield.sh
#   cmake --preset default && cmake --build --preset default
#   ../build/comsol_sim/driftsim check   # lists which input files are still missing
#   (the build folder must be outside comsol_sim/, see the check below)
# =============================================================================
cmake_minimum_required(VERSION 3.16)

# --- build folder must be OUTSIDE the source tree ----------------------------
# The build is machine-specific (absolute paths, rpaths, compiled binaries).
# Keeping it out of comsol_sim/ means copying or cloning the project to another
# system never carries a stale build along. Default location (CMakePresets.json):
#   <parent of comsol_sim>/build/comsol_sim
file(RELATIVE_PATH _bin_rel "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
if(_bin_rel STREQUAL "" OR NOT _bin_rel MATCHES "^\\.\\./")
  message(FATAL_ERROR
    "Build folder ${CMAKE_CURRENT_BINARY_DIR} is inside the source tree.\n"
    "Build outside comsol_sim/ instead, e.g. from comsol_sim/:\n"
    "  cmake --preset default            (-> ../build/comsol_sim)\n"
    "  or: cmake -S . -B ../build/comsol_sim\n"
    "Then delete the CMakeCache.txt and CMakeFiles/ that this attempt created in "
    "${CMAKE_CURRENT_BINARY_DIR}.")
endif()

project(driftsim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# --- Garfield++ (pulls in ROOT and OpenMP through its CMake config) ----------
# setupGarfield.sh exports GARFIELD_INSTALL; fall back to the known location.
if(DEFINED ENV{GARFIELD_INSTALL})
  set(_garfield_default "$ENV{GARFIELD_INSTALL}")
else()
  set(_garfield_default "/home/chris/garfield/garfield-install")
endif()
set(GARFIELD_INSTALL "${_garfield_default}" CACHE PATH "Garfield++ install prefix")
find_package(Garfield REQUIRED HINTS "${GARFIELD_INSTALL}")
message(STATUS "Using Garfield from: ${Garfield_DIR}")

# Relative paths in the config file (comsol_data/..., gas_data/...) are resolved
# against this directory, so the program can run from any working directory.
set(DRIFTSIM_PROJECT_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH
    "Base directory for relative input paths in the config")

# --- framework library -------------------------------------------------------
add_library(driftsim_core STATIC
  src/Config.cc
  src/Chamber.cc
  src/CreateGasFile.cc
  src/Sources.cc
  src/Transport.cc
  src/Classify.cc
  src/Output.cc
  src/Plotting.cc
)
target_include_directories(driftsim_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(driftsim_core PUBLIC Garfield::Garfield)
target_compile_definitions(driftsim_core PUBLIC
  DRIFTSIM_PROJECT_DIR="${DRIFTSIM_PROJECT_DIR}")
target_compile_options(driftsim_core PRIVATE -Wall -Wextra)

# --- executable --------------------------------------------------------------
add_executable(driftsim main.cpp)
target_link_libraries(driftsim PRIVATE driftsim_core)
target_compile_options(driftsim PRIVATE -Wall -Wextra)
# Write the rpath as DT_RPATH so the transitive Garfield/ROOT libraries
# (Heed, Magboltz, libCore, ...) resolve without LD_LIBRARY_PATH.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(driftsim PRIVATE "LINKER:--disable-new-dtags")
endif()

# --- ROOT macros -------------------------------------------------------------
# Copy the macros next to the executable so they can be run from the build
# folder (root -l plotGas.cpp). @ONLY replaces just @DRIFTSIM_PROJECT_DIR@, which
# the macro uses to find config/ and gas_data/. configure_file re-copies
# automatically when the source macro changes.
configure_file(plotGas.cpp ${CMAKE_CURRENT_BINARY_DIR}/plotGas.cpp @ONLY)
