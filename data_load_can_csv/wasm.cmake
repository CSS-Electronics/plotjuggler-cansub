# WebAssembly build of this plugin, included by PlotJuggler's browser build (cmake/PjWasmPlugin.cmake).
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/PjWasmPlugin.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../common/can_dbc/wasm.cmake")
pj_wasm_common_library(utf8_path)

pj_wasm_official_plugin(pj_wasm_can_csv_source
  SOURCES can_csv_source.cpp can_csv_dialog.cpp can_csv_parser.cpp
  MANIFEST can_csv_manifest.hpp=kCanCsvManifest
  UI can_csv_dialog.ui=kCanCsvDialogUi
  DATA_SOURCE CanCsvSource DIALOG CanCsvDialog
  LINKS pj_can_dbc pj_utf8_path nlohmann_json::nlohmann_json)
