cmake_minimum_required(VERSION 3.16)
project(asbpp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ASBPP_BUILD_TESTS   "Build the core unit tests"            ON)
option(ASBPP_BUILD_OPENMP  "Build the open.mp component adapter"  OFF)
option(ASBPP_BUILD_SAMP    "Build the legacy SA-MP plugin adapter" OFF)
set(ASBPP_OPENMP_SDK "" CACHE PATH "Path containing sdk.hpp / Server/ (open.mp SDK)")
set(ASBPP_SAMP_SDK   "" CACHE PATH "Path containing amx/amx.h (SA-MP plugin SDK)")

# --- Portable core: no server SDK, no platform code ------------------------
add_library(asbpp_core STATIC
  src/core/engine.cpp
  src/core/config.cpp
)
target_include_directories(asbpp_core PUBLIC include)
target_compile_options(asbpp_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow)

if(ASBPP_BUILD_TESTS)
  enable_testing()
  add_executable(asbpp_tests tests/main.cpp)
  target_link_libraries(asbpp_tests PRIVATE asbpp_core)
  add_test(NAME asbpp_core_tests COMMAND asbpp_tests)
endif()

# --- open.mp component ----------------------------------------------------
if(ASBPP_BUILD_OPENMP)
  if(NOT ASBPP_OPENMP_SDK)
    message(FATAL_ERROR "ASBPP_BUILD_OPENMP requires -DASBPP_OPENMP_SDK=<path>")
  endif()
  add_library(asbpp_openmp SHARED platforms/openmp/component.cpp)
  target_link_libraries(asbpp_openmp PRIVATE asbpp_core)
  target_include_directories(asbpp_openmp PRIVATE ${ASBPP_OPENMP_SDK}/include)
  # SDK dependencies; missing dirs are ignored so a partial checkout still fails loudly on include.
  foreach(dep lib/glm lib/robin-hood-hashing/src/include lib/span-lite/include
              lib/string-view-lite/include)
    if(EXISTS ${ASBPP_OPENMP_SDK}/${dep})
      target_include_directories(asbpp_openmp SYSTEM PRIVATE ${ASBPP_OPENMP_SDK}/${dep})
    endif()
  endforeach()
  set_target_properties(asbpp_openmp PROPERTIES
    PREFIX ""
    OUTPUT_NAME "ASBPP"
  )
endif()

# --- legacy SA-MP plugin --------------------------------------------------
if(ASBPP_BUILD_SAMP)
  if(NOT ASBPP_SAMP_SDK)
    message(FATAL_ERROR "ASBPP_BUILD_SAMP requires -DASBPP_SAMP_SDK=<path>")
  endif()
  add_library(asbpp_samp SHARED platforms/samp/plugin.cpp)
  target_link_libraries(asbpp_samp PRIVATE asbpp_core)
  target_include_directories(asbpp_samp PRIVATE ${ASBPP_SAMP_SDK})
  set_target_properties(asbpp_samp PROPERTIES
    PREFIX ""
    OUTPUT_NAME "ASBPP"
  )
endif()
