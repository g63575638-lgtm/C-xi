cmake_minimum_required(VERSION 3.16)
project(CXi LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---------------------------------------------------------------------------
# Compiler
# ---------------------------------------------------------------------------
file(GLOB_RECURSE CXI_COMPILER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/compiler/*.cpp)

add_executable(cxi ${CXI_COMPILER_SOURCES})
target_include_directories(cxi PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cxi PRIVATE -Wall -Wextra)
# Bake the build-tree runtime path in so the freshly built cxi finds it no
# matter which working directory it is invoked from.
target_compile_definitions(cxi PRIVATE
  CXI_DEFAULT_RUNTIME_PATH="${CMAKE_BINARY_DIR}/libcxi_runtime.a")

# ---------------------------------------------------------------------------
# Runtime library (linked into every compiled C Xi program)
# ---------------------------------------------------------------------------
set(CXI_RUNTIME_SOURCES
  runtime/cxi_runtime.cpp
  std/core/core.cpp
  std/math/math.cpp
  std/text/text.cpp
  std/array/array.cpp
  std/file/file.cpp
  std/time/time.cpp
  std/random/random.cpp
  std/system/system.cpp
)

add_library(cxi_runtime STATIC ${CXI_RUNTIME_SOURCES})
target_include_directories(cxi_runtime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cxi_runtime PRIVATE -O2 -fno-rtti)
# Generated programs are always x86-64; on Apple Silicon the runtime library
# must be built for the x86-64 slice too (run through Rosetta 2).
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
  target_compile_options(cxi_runtime PRIVATE -arch x86_64)
endif()

set(CXI_RUNTIME_OBJECT ${CMAKE_BINARY_DIR}/libcxi_runtime.a)
add_custom_target(cxi_runtime_copy ALL
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:cxi_runtime> ${CXI_RUNTIME_OBJECT}
  DEPENDS cxi_runtime
  COMMENT "Copying C Xi runtime library")
add_dependencies(cxi cxi_runtime_copy)

# ---------------------------------------------------------------------------
# Installation
# ---------------------------------------------------------------------------
install(TARGETS cxi RUNTIME DESTINATION bin)
install(FILES ${CXI_RUNTIME_OBJECT} DESTINATION lib/cxi)
install(DIRECTORY std/ DESTINATION share/cxi/std)
install(DIRECTORY examples/ DESTINATION share/cxi/examples)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
enable_testing()
add_test(NAME smoke COMMAND ${CMAKE_BINARY_DIR}/cxi version)
