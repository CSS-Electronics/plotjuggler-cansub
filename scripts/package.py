#!/usr/bin/env python3
"""Packages the built plugin in the layout the PlotJuggler Marketplace installs, and writes its SHA-256.

    cansub-stream-<version>-<platform>.zip
      cansub-stream/
        <plugin binary>
        manifest.json
        LICENSE

Usage: scripts/package.py <build dir> <output dir> <platform>
  platform: a registry key (linux-x86_64, linux-arm64, macos-arm64, windows-x86_64, windows-arm64)
"""

import hashlib
import json
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PLUGIN_DIR = ROOT / "data_stream_cansub"
BINARY = {"linux": "libcansub_source_plugin.so", "macos": "libcansub_source_plugin.dylib",
          "windows": "cansub_source_plugin.dll"}
PLATFORMS = ("linux-x86_64", "linux-arm64", "macos-arm64", "windows-x86_64", "windows-arm64")


def main() -> int:
    if len(sys.argv) != 4 or sys.argv[3] not in PLATFORMS:
        print(__doc__, file=sys.stderr)
        return 2
    build_dir, out_dir, platform = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
    manifest = json.loads((PLUGIN_DIR / "manifest.json").read_text(encoding="utf-8"))
    ext_id, version = manifest["id"], manifest["version"]

    name = BINARY[platform.split("-")[0]]
    found = sorted(build_dir.rglob(name))
    if not found:
        print(f"{name} not found under {build_dir}", file=sys.stderr)
        return 1

    out_dir.mkdir(parents=True, exist_ok=True)
    zip_path = out_dir / f"{ext_id}-{version}-{platform}.zip"
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(found[0], f"{ext_id}/{name}")
        z.write(PLUGIN_DIR / "manifest.json", f"{ext_id}/manifest.json")
        z.write(ROOT / "LICENSE", f"{ext_id}/LICENSE")

    digest = hashlib.sha256(zip_path.read_bytes()).hexdigest()
    zip_path.with_name(zip_path.name + ".sha256").write_text(f"{digest}  {zip_path.name}\n", encoding="ascii")
    print(zip_path)
    print(f"sha256:{digest}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
