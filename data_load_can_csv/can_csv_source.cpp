#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <pj_base/sdk/data_source_patterns.hpp>
#include <pj_can_dbc/can_decoder.hpp>
#include <pj_can_dbc/can_topic.hpp>
#include <pj_can_dbc/fast_packet.hpp>
#include <pj_can_dbc/signal_row.hpp>
#include <pj_utf8_path/utf8_path.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <vector>

#include "can_csv_dialog.hpp"
#include "can_csv_manifest.hpp"
#include "can_csv_parser.hpp"

namespace {

/// Decode and topic state of one bus channel. Topics are keyed by (id << 1) | extended.
struct ChannelTopics {
  std::string key;                            // "ch1"
  pj_can_dbc::CanDecoder* decoder = nullptr;  // nullptr if the channel has no DBC
  std::unordered_map<std::uint64_t, PJ::sdk::TopicHandle> decoded;
  std::unordered_map<std::uint64_t, PJ::sdk::TopicHandle> raw;
  pj_can_dbc::FastPacketAssembler fast_packets;  // NMEA 2000 channels only
};

std::uint64_t frameKey(std::uint32_t can_id, bool extended) {
  return (static_cast<std::uint64_t>(can_id) << 1) | (extended ? 1U : 0U);
}

/// Frames are decoded per bus channel with its DBC, one topic per (channel, message); frames without a match
/// optionally become one raw topic per (channel, id) with byte0..N fields. Topic names match the CANsub stream's.
class CanCsvSource : public PJ::FileSourceBase {
 public:
  uint64_t extraCapabilities() const override {
    return PJ::kCapabilityDirectIngest | PJ::kCapabilityHasDialog;
  }

  PJ_borrowed_dialog_t getDialog() override {
    return PJ::borrowDialog(dialog_);
  }

  std::string saveConfig() const override {
    return dialog_.saveConfig();
  }

  PJ::Status loadConfig(std::string_view config_json) override {
    if (!dialog_.loadConfigDeferringScan(config_json)) {
      return PJ::unexpected(std::string("invalid config JSON"));
    }
    return PJ::okStatus();
  }

  PJ::Status importData() override {
    const std::string& filepath = dialog_.filePath();
    if (filepath.empty()) {
      return PJ::unexpected(std::string("no filepath configured"));
    }
    std::ifstream file(PJ::utf8_path::pathFromUtf8(filepath));
    if (!file.is_open()) {
      return PJ::unexpected(std::string("cannot open file: ") + filepath);
    }
    std::string line;
    std::getline(file, line);
    const auto columns = can_csv::parseHeader(line);
    if (!columns) {
      return PJ::unexpected(
          std::string("not a CANedge / CANsub CSV: the first line must name the columns TimestampEpoch, BusChannel, "
                      "ID and DataBytes. Open other CSV files with the CSV Loader"));
    }

    std::error_code ec;
    const std::uintmax_t file_size = std::filesystem::file_size(PJ::utf8_path::pathFromUtf8(filepath), ec);
    const std::uint64_t total_bytes = ec ? 0 : static_cast<std::uint64_t>(file_size);
    (void)runtimeHost().progressStart("Importing CAN CSV", total_bytes, true);

    std::unordered_map<std::string, pj_can_dbc::CanDecoder> decoders;
    for (const auto& [channel, paths] : dialog_.channelDbcs()) {
      auto& decoder = decoders[channel];
      for (const auto& path : paths) {
        if (auto status = decoder.loadDbcFile(path); !status) {
          runtimeHost().reportMessage(PJ::DataSourceMessageLevel::kWarning, status.error());
        }
      }
    }
    for (auto& [channel, decoder] : decoders) {
      if (const auto it = dialog_.channelProtocols().find(channel); it != dialog_.channelProtocols().end()) {
        decoder.setProtocol(it->second);
      }
    }
    if (decoders.empty()) {
      runtimeHost().reportMessage(
          PJ::DataSourceMessageLevel::kWarning, "no DBC assigned to any channel; frames are shown as raw bytes");
    }

    // Names for the raw-bytes topics' fields (CAN FD payloads are up to 64 bytes).
    std::array<std::string, 64> byte_field_names;
    for (std::size_t i = 0; i < byte_field_names.size(); ++i) {
      byte_field_names[i] = "byte" + std::to_string(i);
    }

    std::unordered_map<std::uint16_t, ChannelTopics> topics_by_bus;
    std::uint16_t last_bus = 0;
    ChannelTopics* current = nullptr;
    std::size_t decoded_topic_count = 0;
    pj_can_dbc::SignalRowBuilder decoded_row_builder;
    std::vector<PJ::sdk::NamedFieldValue> row_fields;

    std::uint64_t seen = 0;
    std::uint64_t line_no = 1;
    std::uint64_t bytes_read = line.size() + 1;
    std::uint64_t decoded_frames = 0;
    std::uint64_t fast_packet_messages = 0;
    std::uint64_t unmatched = 0;
    std::uint64_t undecodable = 0;
    std::uint64_t no_dbc = 0;
    std::uint64_t rtr = 0;
    std::uint64_t malformed = 0;
    std::vector<std::uint64_t> first_malformed_lines;
    const bool raw_unassigned = dialog_.rawUnassigned();

    can_csv::Frame frame;
    constexpr std::uint64_t kCancelPollMask = 4095;
    bool cancelled = false;
    while (std::getline(file, line)) {
      ++line_no;
      bytes_read += line.size() + 1;
      if (line.empty() || line == "\r") {
        continue;
      }
      if ((++seen & kCancelPollMask) == 0) {
        if (runtimeHost().isStopRequested() ||
            (total_bytes > 0 && !runtimeHost().progressUpdate(std::min<std::uint64_t>(bytes_read, total_bytes)))) {
          cancelled = true;
          break;
        }
      }

      const auto kind = can_csv::parseRow(line, *columns, frame);
      if (kind == can_csv::RowKind::kMalformed) {
        ++malformed;
        if (first_malformed_lines.size() < 3) {
          first_malformed_lines.push_back(line_no);
        }
        continue;
      }
      if (kind == can_csv::RowKind::kRtr) {
        ++rtr;
        continue;
      }

      // A file typically holds long runs of one channel.
      if (current == nullptr || frame.bus != last_bus) {
        last_bus = frame.bus;
        auto [it, inserted] = topics_by_bus.try_emplace(last_bus);
        current = &it->second;
        if (inserted) {
          current->key = can_csv::channelKey(last_bus);
          const auto decoder_it = decoders.find(current->key);
          current->decoder = decoder_it != decoders.end() ? &decoder_it->second : nullptr;
        }
      }
      const std::uint64_t key = frameKey(frame.id, frame.extended);
      // J1939 / NMEA 2000: an extended frame finds its message by PGN, and its topic also names the source.
      const bool by_pgn = current->decoder != nullptr &&
                          current->decoder->protocol() != pj_can_dbc::CanProtocol::kRaw && frame.extended;

      pj_can_dbc::DecodeResult result = pj_can_dbc::DecodeResult::kNoMatch;
      std::vector<pj_can_dbc::DecodedSignal> signals;
      std::int64_t record_ns = frame.timestamp_ns;
      bool fast_packet = false;
      if (current->decoder != nullptr) {
        fast_packet = current->decoder->isFastPacket(frame.id, frame.extended);
        if (fast_packet) {
          // One frame of an NMEA 2000 fast packet: decode once the message is complete, at its first frame's time.
          const auto message = current->fast_packets.add(frame.id, frame.data, frame.timestamp_ns);
          if (!message) {
            continue;
          }
          record_ns = message->timestamp_ns;
          signals =
              current->decoder->decode(frame.id, frame.extended, message->payload, result, /*variable_length=*/true);
        } else {
          signals = current->decoder->decode(frame.id, frame.extended, frame.data, result);
        }
      }

      if (result == pj_can_dbc::DecodeResult::kDecoded && !signals.empty()) {
        ++decoded_frames;
        fast_packet_messages += fast_packet ? 1 : 0;
        const std::uint64_t decoded_key = by_pgn ? frameKey(pj_can_dbc::withoutPriority(frame.id), true) : key;
        auto it = current->decoded.find(decoded_key);
        if (it == current->decoded.end()) {
          const std::string message_name = current->decoder->messageName(frame.id, frame.extended);
          const std::string topic_name = by_pgn ? pj_can_dbc::pgnTopicName(current->key, message_name, frame.id)
                                                : pj_can_dbc::canTopicName(current->key, message_name, frame.id);
          auto topic = writeHost().ensureTopic(topic_name);
          if (!topic) {
            continue;
          }
          it = current->decoded.emplace(decoded_key, *topic).first;
          ++decoded_topic_count;
        }
        (void)writeHost().appendRecord(it->second, PJ::Timestamp{record_ns}, decoded_row_builder.build(signals));
        continue;
      }

      if (current->decoder == nullptr) {
        ++no_dbc;
      } else if (result == pj_can_dbc::DecodeResult::kUndecodable) {
        ++undecodable;
      } else {
        ++unmatched;
      }
      if (!raw_unassigned || fast_packet) {
        continue;  // a fast packet's frames are no message on their own: not shown as raw bytes
      }
      auto it = current->raw.find(key);
      if (it == current->raw.end()) {
        auto topic = writeHost().ensureTopic(pj_can_dbc::canTopicName(current->key, std::string(), frame.id));
        if (!topic) {
          continue;
        }
        it = current->raw.emplace(key, *topic).first;
      }
      row_fields.clear();
      for (std::size_t i = 0; i < frame.data.size(); ++i) {
        row_fields.push_back({.name = byte_field_names[i], .value = static_cast<std::int64_t>(frame.data[i])});
      }
      (void)writeHost().appendRecord(
          it->second, PJ::Timestamp{frame.timestamp_ns},
          PJ::Span<const PJ::sdk::NamedFieldValue>(row_fields.data(), row_fields.size()));
    }

    if (cancelled || runtimeHost().isStopRequested()) {
      return PJ::unexpected(std::string("import cancelled"));
    }
    (void)runtimeHost().progressUpdate(total_bytes);

    std::string summary = "Decoded " + std::to_string(decoded_frames) + " CAN frame(s) into " +
                          std::to_string(decoded_topic_count) + " message topic(s)";
    if (fast_packet_messages > 0) {
      summary += " (" + std::to_string(fast_packet_messages) +
                 " of them NMEA 2000 fast-packet messages, each reassembled from several frames)";
    }
    std::uint64_t dropped_fast_packet_frames = 0;
    for (const auto& [bus, topics] : topics_by_bus) {
      dropped_fast_packet_frames += topics.fast_packets.droppedFrames() + topics.fast_packets.pendingFrames();
    }
    if (dropped_fast_packet_frames > 0) {
      summary += "; " + std::to_string(dropped_fast_packet_frames) +
                 " NMEA 2000 fast-packet frame(s) dropped (missing, out-of-order or incomplete message)";
    }
    if (no_dbc > 0) {
      summary += "; " + std::to_string(no_dbc) + " frame(s) on channels with no DBC";
    }
    if (unmatched > 0) {
      summary += "; " + std::to_string(unmatched) + " frame(s) had no DBC match";
    }
    if (undecodable > 0) {
      summary += "; " + std::to_string(undecodable) +
                 " matched frame(s) could not be decoded (frame shorter than its message)";
    }
    if (rtr > 0) {
      summary += "; " + std::to_string(rtr) + " remote frame(s) (no data, not decoded)";
    }
    if (malformed > 0) {
      summary += "; " + std::to_string(malformed) + " malformed row(s) (first lines: ";
      for (std::size_t i = 0; i < first_malformed_lines.size(); ++i) {
        summary += (i > 0 ? ", " : "") + std::to_string(first_malformed_lines[i]);
      }
      summary += ")";
    }
    runtimeHost().reportMessage(PJ::DataSourceMessageLevel::kInfo, summary);
    return PJ::okStatus();
  }

 private:
  can_csv::CanCsvDialog dialog_;
};

}  // namespace

// Namespaced dialog class: the static (WASM) build needs an unqualified getter name.
PJ_DIALOG_PLUGIN_NAMED(can_csv::CanCsvDialog, CanCsvDialog, nullptr)
PJ_DATA_SOURCE_PLUGIN(CanCsvSource, kCanCsvManifest)
