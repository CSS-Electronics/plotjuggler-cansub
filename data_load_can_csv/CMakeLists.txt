find_package(nlohmann_json REQUIRED)

include(${PJ_PLUGINS_DIR}/cmake/EmbedUi.cmake)
include(${PJ_PLUGINS_DIR}/cmake/EmbedManifest.cmake)

add_library(can_csv_parser STATIC can_csv_parser.cpp)
set_target_properties(can_csv_parser PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(can_csv_parser PUBLIC cxx_std_20)
target_compile_options(can_csv_parser PRIVATE ${PJ_WARNING_FLAGS})
target_include_directories(can_csv_parser PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(can_csv_source_plugin SHARED can_csv_source.cpp can_csv_dialog.cpp)
target_compile_features(can_csv_source_plugin PRIVATE cxx_std_20)
target_compile_options(can_csv_source_plugin PRIVATE ${PJ_WARNING_FLAGS})
target_link_libraries(can_csv_source_plugin PRIVATE
  plotjuggler_sdk::plugin_sdk nlohmann_json::nlohmann_json can_csv_parser pj_can_dbc pj_utf8_path
)

pj_embed_ui(can_csv_source_plugin
  UI_FILE  ${CMAKE_CURRENT_SOURCE_DIR}/can_csv_dialog.ui
  HEADER   ${CMAKE_CURRENT_BINARY_DIR}/generated/can_csv_dialog_ui.hpp
  VAR_NAME kCanCsvDialogUi
)

pj_embed_manifest(can_csv_source_plugin
  HEADER   ${CMAKE_CURRENT_BINARY_DIR}/generated/can_csv_manifest.hpp
  VAR_NAME kCanCsvManifest
)

pj_emit_plugin_manifest(can_csv_source_plugin
  FAMILY        data_source
  MANIFEST_FILE ${CMAKE_CURRENT_SOURCE_DIR}/manifest.json
)

add_executable(can_csv_source_test
  tests/can_csv_parser_test.cpp
  tests/can_csv_import_test.cpp
  tests/can_csv_layout_paths_test.cpp
  can_csv_dialog.cpp
)
target_compile_features(can_csv_source_test PRIVATE cxx_std_20)
target_compile_options(can_csv_source_test PRIVATE ${PJ_WARNING_FLAGS})
target_compile_definitions(can_csv_source_test PRIVATE
  CAN_CSV_SOURCE_PLUGIN_PATH="$<TARGET_FILE:can_csv_source_plugin>"
  CAN_CSV_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
target_include_directories(can_csv_source_test PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR}/generated
  ${PJ_PLUGINS_DIR}/common/can_dbc/tests
)
target_link_libraries(can_csv_source_test PRIVATE
  plotjuggler_sdk::plugin_sdk plotjuggler_sdk::plugin_host nlohmann_json::nlohmann_json can_csv_parser pj_can_dbc
  pj_utf8_path GTest::gtest_main
)
add_dependencies(can_csv_source_test can_csv_source_plugin)
add_test(NAME can_csv_source_test COMMAND can_csv_source_test)

include(${PJ_PLUGINS_DIR}/cmake/HardenPluginExports.cmake)
pj_harden_plugin_exports(can_csv_source_plugin
  REQUIRED_EXPORTS PJ_get_data_source_vtable PJ_get_dialog_vtable)
