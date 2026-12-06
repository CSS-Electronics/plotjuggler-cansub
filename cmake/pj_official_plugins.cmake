# PlotJuggler/pj-official-plugins at a pinned commit: source of common/websocket, common/can_dbc,
# common/utf8_path, common/test_support and the build helpers in cmake/ (CPM, EmbedUi, EmbedManifest, HardenPluginExports).
# Sets PJ_PLUGINS_DIR.
#
# The pin needs common/websocket's ClientOptions::ca_pem (custom root CA for wss://). Until that is merged
# upstream, it points to the MatinF fork branch websocket-ca-option.
include_guard(GLOBAL)
include(FetchContent)

set(PJ_PLUGINS_REPOSITORY "https://github.com/MatinF/pj-official-plugins.git"
  CACHE STRING "pj-official-plugins git repository")
set(PJ_PLUGINS_COMMIT "9e32ee6c689b53563c505c1a1be8bdea839755b7"
  CACHE STRING "pj-official-plugins commit")

FetchContent_Declare(pj_official_plugins
  GIT_REPOSITORY ${PJ_PLUGINS_REPOSITORY}
  GIT_TAG ${PJ_PLUGINS_COMMIT}
  GIT_SHALLOW FALSE
  # Not added as a subdirectory: only the pieces above are used.
  SOURCE_SUBDIR do-not-add
)
FetchContent_MakeAvailable(pj_official_plugins)
set(PJ_PLUGINS_DIR ${pj_official_plugins_SOURCE_DIR})
