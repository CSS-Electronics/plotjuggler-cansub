#!/usr/bin/env bash
# Puts plotjuggler_sdk/<SDK_VERSION> in the local Conan cache, built from its public git tag if missing
# (the same fallback pj-official-plugins' scripts/ensure_core.sh uses).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VERSION="$(tr -d '[:space:]' < "$ROOT/SDK_VERSION")"
REF="plotjuggler_sdk/$VERSION"
SETTINGS=(-s build_type="${BUILD_TYPE:-Release}" -s compiler.cppstd=20)

if conan list "$REF" 2>/dev/null | grep -q "$VERSION"; then
  echo "ensure_sdk: $REF already in the Conan cache"
  exit 0
fi

echo "ensure_sdk: building $REF from source (tag v$VERSION)"
TMP="$(mktemp -d)"
git clone --branch "v$VERSION" --depth 1 https://github.com/PlotJuggler/plotjuggler_sdk.git "$TMP"
conan create "$TMP" --version "$VERSION" "${SETTINGS[@]}" --build="plotjuggler_sdk/*" --build=missing
