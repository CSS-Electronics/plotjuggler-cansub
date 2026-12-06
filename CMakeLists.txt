cmake_minimum_required(VERSION 3.22)

# CANsub stream plugin for PlotJuggler 4, built out of tree against plotjuggler_sdk (Conan). The shared
# helpers it uses (common/websocket, common/can_dbc, common/utf8_path, common/test_support) and the build helpers in cmake/
# come from PlotJuggler/pj-official-plugins at a pinned commit; nothing else of that tree is built.
project(plotjuggler_cansub LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The same warning flags as pj-official-plugins.
if(MSVC)
  set(PJ_WARNING_FLAGS /W4 /WX /permissive-)
else()
  set(PJ_WARNING_FLAGS
    -Wall -Wextra -Werror -Wshadow -Wnon-virtual-dtor -Wold-style-cast
    -Wcast-qual -Wconversion -Woverloaded-virtual -Wpedantic
  )
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    list(APPEND PJ_WARNING_FLAGS -Wno-error=stringop-overflow -Wno-error=array-bounds)
  endif()
endif()

find_package(GTest REQUIRED)
find_package(plotjuggler_sdk CONFIG REQUIRED COMPONENTS base plugin_sdk plugin_host)

set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/bin)
enable_testing()
option(BUILD_TESTING "Build the testing tree" ON)

# pj-official-plugins pin (cmake/pj_official_plugins.cmake). Override with
# -DFETCHCONTENT_SOURCE_DIR_PJ_OFFICIAL_PLUGINS=<local checkout> to build against a local tree.
include(cmake/pj_official_plugins.cmake)

add_subdirectory(${PJ_PLUGINS_DIR}/common/utf8_path ${CMAKE_BINARY_DIR}/pj/utf8_path)
add_subdirectory(${PJ_PLUGINS_DIR}/common/websocket ${CMAKE_BINARY_DIR}/pj/websocket)
add_subdirectory(${PJ_PLUGINS_DIR}/common/can_dbc ${CMAKE_BINARY_DIR}/pj/can_dbc)
add_subdirectory(${PJ_PLUGINS_DIR}/common/test_support ${CMAKE_BINARY_DIR}/pj/test_support)

add_subdirectory(data_stream_cansub)
add_subdirectory(data_load_can_csv)
