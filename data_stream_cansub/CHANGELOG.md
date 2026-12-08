# Changelog — data_stream_cansub

One entry per released version (newest first).

## [0.1.2] - 2026-12-08

### Changed

- Built against upstream pj-official-plugins (`4ba2e3b`, which merged the websocket custom root CA option in #442)
  instead of a fork. No change in behavior.

## [0.1.1] - 2026-12-07

### Changed

- Unknown configuration keys are refused with an error that lists the valid ones, and the plugin description lists
  the stream config keys (for AI agents that configure the stream via MCP).

## [0.1.0] - 2026-12-06

### Added

- Initial release: live CAN streaming from a CSS Electronics CANsub, with bit-rate selection and optional DBC decoding.
