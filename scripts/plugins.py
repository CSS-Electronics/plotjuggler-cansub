"""The plugins of this repository, each released on its own.

A release tag names its plugin: v<version> is the CANsub stream plugin, raw-can-csv-loader-v<version> the CSV loader.
"""

import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Plugin id (manifest.json) -> source folder, library name, release tag prefix.
# PlotJuggler lists the loaders of a file type by id and defaults to the first: raw-can-csv-loader stays behind the
# official csv-loader, so that other CSV files keep opening with that one.
PLUGINS = {
    "cansub-stream": ("data_stream_cansub", "cansub_source_plugin", "v"),
    "raw-can-csv-loader": ("data_load_can_csv", "can_csv_source_plugin", "raw-can-csv-loader-v"),
}


def source_dir(plugin_id: str) -> Path:
    return ROOT / PLUGINS[plugin_id][0]


def manifest(plugin_id: str) -> dict:
    data = json.loads((source_dir(plugin_id) / "manifest.json").read_text(encoding="utf-8"))
    if data["id"] != plugin_id:
        raise SystemExit(f"{source_dir(plugin_id)}/manifest.json has id {data['id']}, expected {plugin_id}")
    return data


def binary_name(plugin_id: str, platform: str) -> str:
    library = PLUGINS[plugin_id][1]
    return {"linux": f"lib{library}.so", "macos": f"lib{library}.dylib", "windows": f"{library}.dll"}[
        platform.split("-")[0]]


def release_tag(plugin_id: str) -> str:
    """The tag that releases the plugin at its manifest version."""
    return PLUGINS[plugin_id][2] + manifest(plugin_id)["version"]


def plugin_of_tag(tag: str) -> str:
    """The plugin a release tag names; its version must be the manifest's."""
    for plugin_id in PLUGINS:
        if tag == release_tag(plugin_id):
            return plugin_id
    expected = ", ".join(release_tag(plugin_id) for plugin_id in PLUGINS)
    raise SystemExit(f"tag {tag} matches no plugin at its manifest.json version (expected one of: {expected})")
