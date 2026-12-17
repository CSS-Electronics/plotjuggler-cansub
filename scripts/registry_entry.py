#!/usr/bin/env python3
"""Prints the pj-plugin-registry record for a release, from manifest.json and the release's .sha256 files.

Usage: scripts/registry_entry.py <dir with the .zip.sha256 files> <release tag>

Paste the output into the `extensions` array of PlotJuggler/pj-plugin-registry's registry.json (sorted by id,
then version) and open a PR there. Contributed extensions carry "(Contributed)" in the name and the "community"
tag, as segger-rtt-streamer does.
"""

import json
import sys
from pathlib import Path

from plugins import manifest, plugin_of_tag

REPO = "https://github.com/CSS-Electronics/plotjuggler-cansub"


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    sums_dir, tag = Path(sys.argv[1]), sys.argv[2]
    entry = manifest(plugin_of_tag(tag))

    platforms = {}
    prefix = f"{entry['id']}-{entry['version']}-"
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

    entry["name"] = f"{entry['name']} (Contributed)"
    entry["tags"] = list(dict.fromkeys(entry["tags"] + ["community"]))
    entry["platforms"] = platforms
    print(json.dumps(entry, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
