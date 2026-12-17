# CANsub plugin for PlotJuggler

Streams live CAN from a [CSS Electronics CANsub](https://www.csselectronics.com/products/can-fd-usb-interface-ethernet-cansub-2)
into [PlotJuggler](https://github.com/PlotJuggler/PlotJuggler) 4 and decodes it to signals with a DBC (J1939 and NMEA 2000
by PGN). The plugin talks to the CANsub's WebSocket API directly, so it needs no driver and no bridge.

**Note:** See our article [PlotJuggler CAN bus plotting with the CANsub](https://www.csselectronics.com/pages/plotjuggler-can-bus-interface) and the [CANsub Intro](https://canlogger.csselectronics.com/cansub-intro/software-tools/plotjuggler/) (incl. ready-to-use builds)

[![Watch the PlotJuggler CANsub demo](docs/plotjuggler-cansub-intro-thumbnail.png)](https://canlogger.csselectronics.com/video/cansub/plotjuggler/261207-plotjuggler-cansub-intro.mp4)

## Install

Three options (details in the [CANsub Intro](https://canlogger.csselectronics.com/cansub-intro/software-tools/plotjuggler/#installation)):

- **Windows / Linux builds**: ready-to-use PlotJuggler with the plugin included: download, unzip and run.
- **Browser**: our [hosted PlotJuggler](https://canlogger.csselectronics.com/tools/plotjuggler/) with the plugin built in (Chrome/Edge).
- **Marketplace**: in PlotJuggler 4.2+, install **CANsub CAN interface (Contributed)** via File → Extensions Marketplace, restart.

Then, under Streaming, pick **CANsub CAN interface**, enter `[DEVICE-ID]-eth.local` (or `-usb.local`) and start.

## Features

- **Connect** by host name, verified against the CANsub's root CA; lost connections are re-established.
- **DBC decoding**: topics `CAN/ch{N}/{message}`; J1939 and NMEA 2000 (incl. fast packets) matched by PGN.
- **Raw frames**: IDs the DBC does not decode can be plotted as bytes, `CAN/ch{N}/0x{id}`.
- **Timestamps**: the CANsub's clock when set (e.g. PTP), so several CANsubs share a time base; else PC time.
- **Bit rate**: bit rate, CAN FD data bit rate, sample point and listen only, applied at once as in webCAN.
- **Channels**: one stream per channel; a second stream on a channel takes over (the first keeps its data).

## CSV loader

A second plugin, **CANedge / CANsub CSV Loader (Contributed)**, opens raw CAN CSV files from the CANedge and CANsub in
PlotJuggler 4.2.2+ with a DBC per channel: install it from the Marketplace, details in [its README](data_load_can_csv/README.md).

## How it is built

- The CANsub stream format (HDLC, CRC-32, CAN frames) is decoded by the `cansub_protocol` module of our [C SDK](https://github.com/CSS-Electronics/c-cpp-sdk-cansub), pinned by commit and compiled unmodified (`data_stream_cansub/cmake/cansub_protocol.cmake`).
- The WebSocket transport (`common/websocket`) and DBC decoder (`common/can_dbc`, shared with PlotJuggler's CAN loaders) come from [pj-official-plugins](https://github.com/PlotJuggler/pj-official-plugins) at a pinned commit (`cmake/pj_official_plugins.cmake`).
- Qt-free; builds against the PlotJuggler plugin SDK (`plotjuggler_sdk`, version in `SDK_VERSION`).

## Building

Needs Conan 2, CMake, Ninja and a C++20 compiler (Windows: a VS 2022 x64 developer shell).

```bash
./build.sh            # Conan deps, configure, build, tests (build/Release)
python3 scripts/package.py build dist linux-x86_64
```

`scripts/ensure_sdk.sh` builds `plotjuggler_sdk` from its git tag when it is not in the Conan cache. To build against a
local pj-official-plugins checkout: `PJ_PLUGINS_DIR=/path/to/pj-official-plugins ./build.sh`.

For a manual install, unzip a release ZIP into PlotJuggler's extensions folder
(Windows: `%APPDATA%\PlotJuggler\PlotJuggler4\extensions\`) and restart PlotJuggler.

## Releases

Push a tag matching the plugin's `manifest.json`: `v<version>` (stream) or `raw-can-csv-loader-v<version>` (CSV loader). CI publishes its ZIPs on the GitHub release and prints the record for a [pj-plugin-registry](https://github.com/PlotJuggler/pj-plugin-registry) PR (Marketplace).

## Licence

MIT (`LICENSE`). The C SDK's stream decoder is MIT; the two Zephyr sources it uses (`net_buf`, CRC-32) are Apache-2.0.
