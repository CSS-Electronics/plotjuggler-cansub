#!/usr/bin/env python3
"""Packages the built plugins in the layout the PlotJuggler Marketplace installs, and writes their SHA-256.

    <plugin id>-<version>-<platform>.zip
      <plugin id>/
        <plugin binary>
        manifest.json
        LICENSE

Usage: scripts/package.py <build dir> <output dir> <platform> [plugin id]
  platform:  a registry key (linux-x86_64, linux-arm64, macos-arm64, windows-x86_64, windows-arm64)
  plugin id: cansub-stream or raw-can-csv-loader; without it, both
"""

import hashlib
import sys
import zipfile
from pathlib import Path

from plugins import PLUGINS, ROOT, binary_name, manifest, source_dir

PLATFORMS = ("linux-x86_64", "linux-arm64", "macos-arm64", "windows-x86_64", "windows-arm64")


def package(plugin_id: str, build_dir: Path, out_dir: Path, platform: str) -> None:
    name = binary_name(plugin_id, platform)
    found = sorted(build_dir.rglob(name))
    if not found:
        raise SystemExit(f"{name} not found under {build_dir}")

    out_dir.mkdir(parents=True, exist_ok=True)
    zip_path = out_dir / f"{plugin_id}-{manifest(plugin_id)['version']}-{platform}.zip"
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(found[0], f"{plugin_id}/{name}")
        z.write(source_dir(plugin_id) / "manifest.json", f"{plugin_id}/manifest.json")
        z.write(ROOT / "LICENSE", f"{plugin_id}/LICENSE")

    digest = hashlib.sha256(zip_path.read_bytes()).hexdigest()
    zip_path.with_name(zip_path.name + ".sha256").write_text(f"{digest}  {zip_path.name}\n", encoding="ascii")
    print(zip_path)
    print(f"sha256:{digest}")


def main() -> int:
    args = sys.argv[1:]
    if len(args) not in (3, 4) or args[2] not in PLATFORMS or (len(args) == 4 and args[3] not in PLUGINS):
        print(__doc__, file=sys.stderr)
        return 2
    for plugin_id in args[3:] or PLUGINS:
        package(plugin_id, Path(args[0]), Path(args[1]), args[2])
    return 0


if __name__ == "__main__":
    sys.exit(main())
