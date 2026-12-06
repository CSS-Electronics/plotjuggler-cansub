#!/usr/bin/env bash
# Builds the plugin and its tests: Conan dependencies, CMake configure, build, ctest.
#   ./build.sh                       Release build in build/Release
#   PJ_PLUGINS_DIR=/path ./build.sh  build against a local pj-official-plugins checkout
# Needs conan 2, cmake, ninja and a C++20 compiler (on Windows: run from a VS x64 developer shell).
# plotjuggler_sdk must be in the Conan cache: scripts/ensure_sdk.sh builds it from its git tag.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="$ROOT/build"

"$ROOT/scripts/ensure_sdk.sh"

conan install "$ROOT" --output-folder="$BUILD_DIR" --build=missing \
  -s build_type="$BUILD_TYPE" -s compiler.cppstd=20 -s:b compiler.cppstd=20 \
  -c tools.cmake.cmaketoolchain:generator=Ninja

EXTRA=()
if [[ -n "${PJ_PLUGINS_DIR:-}" ]]; then
  EXTRA+=("-DFETCHCONTENT_SOURCE_DIR_PJ_OFFICIAL_PLUGINS=$PJ_PLUGINS_DIR")
fi

cmake -S "$ROOT" -B "$BUILD_DIR/$BUILD_TYPE" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$BUILD_DIR/conan_toolchain.cmake" \
  -DCMAKE_PREFIX_PATH="$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
  ${EXTRA[@]+"${EXTRA[@]}"}
cmake --build "$BUILD_DIR/$BUILD_TYPE" --parallel
ctest --test-dir "$BUILD_DIR/$BUILD_TYPE" --output-on-failure --timeout 120
