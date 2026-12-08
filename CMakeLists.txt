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

# ---------------------------------------------------------------------------
# Runtime library (linked into every compiled C Xi program)
# ---------------------------------------------------------------------------
set(CXI_RUNTIME_SOURCES
  runtime/cxi_runtime.cpp
  std/core/core.cpp
  std/core/core_ext.cpp
  std/term/term.cpp
  std/math/math.cpp
  std/math/math_ext.cpp
  std/text/text.cpp
  std/text/text_ext.cpp
  std/array/array.cpp
  std/collections/collections.cpp
  std/file/file.cpp
  std/file/file_ext.cpp
  std/time/time.cpp
  std/time/time_ext.cpp
  std/random/random.cpp
  std/random/random_ext.cpp
  std/system/system.cpp
  std/system/system_ext.cpp
  std/json/json.cpp
  std/network/network.cpp
  std/thread/thread.cpp
)

# Optional GUI backend. Linux: X11 + Cairo. macOS: a Cocoa window + a Cairo-compatible layer on CoreGraphics/CoreText
# (std/gui/cairo_cg.*), which needs no third-party libraries. Without them a stub with clear errors is built.
find_package(PkgConfig QUIET)
set(CXI_HAS_GUI OFF)
set(CXI_GUI_COCOA OFF)
option(CXI_GUI "Build the GUI backend" ON)
if(APPLE AND CXI_GUI)
  set(CXI_HAS_GUI ON)
  set(CXI_GUI_COCOA ON)
elseif(PkgConfig_FOUND AND CXI_GUI)
  pkg_check_modules(CXI_CAIRO QUIET cairo)
  pkg_check_modules(CXI_X11 QUIET x11)
  if(CXI_CAIRO_FOUND AND CXI_X11_FOUND)
    set(CXI_HAS_GUI ON)
  endif()
endif()
if(CXI_HAS_GUI AND CXI_GUI_COCOA)
  message(STATUS "C Xi: GUI enabled (Cocoa window, CoreGraphics drawing)")
  enable_language(OBJCXX)
  list(APPEND CXI_RUNTIME_SOURCES std/gui/gui.cpp std/gui/cairo_cg.cpp std/gui/gui_cocoa.mm)
elseif(CXI_HAS_GUI)
  message(STATUS "C Xi: GUI enabled (X11 + Cairo)")
  list(APPEND CXI_RUNTIME_SOURCES std/gui/gui.cpp)
else()
  message(STATUS "C Xi: GUI disabled (install libx11-dev libcairo2-dev to enable it)")
  list(APPEND CXI_RUNTIME_SOURCES std/gui/gui_stub.cpp)
endif()
list(APPEND CXI_RUNTIME_SOURCES std/3d/3d.cpp std/audio/audio.cpp std/game2d/game2d.cpp std/keyboards/keyboards.cpp std/core/assets.cpp std/image/image.cpp)
# generated one-line functions (tools/gen_inline.py) and the hand-written "more" files of the modules
file(GLOB CXI_GEN_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/std/*/*_gen.cpp)
list(APPEND CXI_RUNTIME_SOURCES ${CXI_GEN_SOURCES} std/math/math_more.cpp)

add_library(cxi_runtime STATIC ${CXI_RUNTIME_SOURCES})
target_include_directories(cxi_runtime PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(CXI_HAS_GUI AND CXI_GUI_COCOA)
  target_compile_definitions(cxi_runtime PRIVATE CXI_GUI_COCOA=1)
  set(CXI_GUI_FLAGS "-framework Cocoa -framework ApplicationServices -framework CoreFoundation")
elseif(CXI_HAS_GUI)
  target_include_directories(cxi_runtime PRIVATE ${CXI_CAIRO_INCLUDE_DIRS} ${CXI_X11_INCLUDE_DIRS})
  string(JOIN " " CXI_GUI_FLAGS ${CXI_CAIRO_LDFLAGS} ${CXI_X11_LDFLAGS})
else()
  set(CXI_GUI_FLAGS "")
endif()
file(WRITE ${CMAKE_BINARY_DIR}/cxi_link_flags.txt "${CXI_GUI_FLAGS}\n")
target_compile_options(cxi_runtime PRIVATE -O2 -fno-rtti)
if(APPLE)
  set_target_properties(cxi_runtime PROPERTIES OSX_ARCHITECTURES x86_64)
endif()

set(CXI_RUNTIME_OBJECT ${CMAKE_BINARY_DIR}/libcxi_runtime.a)
add_custom_target(cxi_runtime_copy ALL
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:cxi_runtime> ${CXI_RUNTIME_OBJECT}
  DEPENDS cxi_runtime
  COMMENT "Copying C Xi runtime library")
add_dependencies(cxi cxi_runtime_copy)
# The compiler remembers where the runtime was built, so it also works when moved or run through a symlink.
target_compile_definitions(cxi PRIVATE CXI_BUILD_RUNTIME="${CXI_RUNTIME_OBJECT}" CXI_SOURCE_LIBS="${CMAKE_CURRENT_SOURCE_DIR}/libs")

# ---------------------------------------------------------------------------
# Installation
# ---------------------------------------------------------------------------
install(TARGETS cxi RUNTIME DESTINATION bin)
install(FILES ${CXI_RUNTIME_OBJECT} ${CMAKE_BINARY_DIR}/cxi_link_flags.txt DESTINATION lib/cxi)
install(DIRECTORY std/ DESTINATION share/cxi/std)
install(DIRECTORY examples/ DESTINATION share/cxi/examples)
install(DIRECTORY libs/ DESTINATION share/cxi/libs)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
enable_testing()
add_test(NAME smoke COMMAND ${CMAKE_BINARY_DIR}/cxi version)
