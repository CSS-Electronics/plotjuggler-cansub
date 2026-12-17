# Browser build with the CANsub plugin

The browser version of PlotJuggler with the CANsub stream built in, hosted at
<https://canlogger.csselectronics.com/tools/plotjuggler/>. It's needed until the official browser app
(app.plotjuggler.io) includes the CANsub plugin. This folder builds it from upstream sources with no forks:

- PlotJuggler at the commit in `pins.json`;
- pj-official-plugins at this repo's pin (`cmake/pj_official_plugins.cmake`), with this repo's `data_stream_cansub/`
  copied in;
- the C SDK at the plugin's pin (`data_stream_cansub/CMakeLists.txt`);
- a few edits to PlotJuggler's build files (`patch_plotjuggler()` in `build.py`): add the plugin to the list, fetch the
  SDK, add its licence notices.

## Rebuild

Do this after a plugin release, or to move to a newer PlotJuggler (update `pins.json`).

```bat
set PJW_PATH=<dir with cmake 3.x and ninja>
python web/build.py                       :: prepare, configure, build, package -> C:\tmp\pjw-cansub\deploy
python web/check.py                       :: app loads, crossOriginIsolated
python web/check.py --host 97622d1f-eth.local --replay-ip 192.168.111.21   :: live CAN through the plugin
python web/deploy.py tools/plotjuggler-test   :: staging upload, then check.py --url .../tools/plotjuggler-test/
python web/deploy.py --live               :: only after the checks and an OK
```

- `--from configure|build|package` reruns later steps only.
- Commit before the final build. The GPL source offer in `deploy/sources/` archives this repo at HEAD and links to it,
  so push that commit before deploying.

## Toolchain

- **Qt 6.12.0:** the `wasm_multithread` kit plus a host kit (`--qt`, default `C:/tmp/pjw-qt/6.12.0`). To recreate it:
  `aqt install-qt all_os wasm 6.12.0 wasm_multithread -m qtshadertools` and
  `aqt install-qt windows desktop 6.12.0 win64_msvc2022_64`, both with `--outputdir`.
- **Emscripten 5.0.5:** emsdk (`--emsdk`). Use the versions in PlotJuggler's `versions.env`.
- **CMake 3.x and Ninja:** CMake 4 rejects some fetched dependencies.
- The build leaves out Python, video and Scene2D (`-DPJ_WASM_WITH_*=OFF`). Neither the CANsub stream nor the CAN
  loaders need them.

## When this shrinks

- **pj-official-plugins#442** (websocket CA option) merges: re-pin `cmake/pj_official_plugins.cmake` to upstream. No
  change here.
- **data_stream_cansub joins pj-official-plugins** and **PlotJuggler lists it** in `cmake/PjWasmOfficialPlugins.cmake`:
  app.plotjuggler.io then has the CANsub stream, and this folder can be removed. `build.py` stops when the plugins tree
  already has `data_stream_cansub`.
- **PlotJuggler changes its build files:** an anchor in `patch_plotjuggler()` no longer matches, and the build stops
  and names it. Adjust the anchor.
