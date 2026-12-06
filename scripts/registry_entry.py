#!/usr/bin/env python3
"""Prints the pj-plugin-registry record for a release, from manifest.json and the release's .sha256 files.

Usage: scripts/registry_entry.py <dir with the .zip.sha256 files> [--tag v0.1.0]

Paste the output into the `extensions` array of PlotJuggler/pj-plugin-registry's registry.json (sorted by id,
then version) and open a PR there. Contributed extensions carry "(Contributed)" in the name and the "community"
tag, as segger-rtt-streamer does.
"""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REPO = "https://github.com/CSS-Electronics/plotjuggler-cansub"


def main() -> int:
    args = sys.argv[1:]
    if not args:
        print(__doc__, file=sys.stderr)
        return 2
    sums_dir = Path(args[0])
    manifest = json.loads((ROOT / "data_stream_cansub" / "manifest.json").read_text(encoding="utf-8"))
    tag = args[args.index("--tag") + 1] if "--tag" in args else f"v{manifest['version']}"

    platforms = {}
    prefix = f"{manifest['id']}-{manifest['version']}-"
    for sha_file in sorted(sums_dir.glob(f"{prefix}*.zip.sha256")):
        digest, zip_name = sha_file.read_text(encoding="ascii").split()
        platform = zip_name[len(prefix):-len(".zip")]
        platforms[platform] = {
            "url": f"{REPO}/releases/download/{tag}/{zip_name}",
            "checksum": f"sha256:{digest}",
        }
    if not platforms:
        print(f"no {prefix}*.zip.sha256 in {sums_dir}", file=sys.stderr)
        return 1

    entry = dict(manifest)
    entry["name"] = f"{manifest['name']} (Contributed)"
    entry["tags"] = list(dict.fromkeys(manifest["tags"] + ["community"]))
    entry["platforms"] = platforms
    print(json.dumps(entry, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
