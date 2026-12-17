#include "can_csv_dialog.hpp"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <pj_base/time_format.hpp>
#include <pj_can_dbc/dictionary_paths.hpp>
#include <pj_plugins/sdk/widget_data.hpp>
#include <pj_utf8_path/utf8_path.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "can_csv_parser.hpp"

// Generated at configure time.
#include "can_csv_dialog_ui.hpp"
#include "can_csv_manifest.hpp"

namespace can_csv {

namespace {

/// Per-channel protocol: {"ch1": "j1939"}; a channel without an entry is raw CAN.
constexpr char kProtocolsKey[] = "channel_protocols";
constexpr char kDbcsKey[] = "channel_dbcs";

/// comboProtocol items, in pj_can_dbc::CanProtocol order, and their config names.
struct ProtocolName {
  pj_can_dbc::CanProtocol protocol;
  const char* label;
  const char* config;
};
constexpr ProtocolName kProtocols[] = {
    {pj_can_dbc::CanProtocol::kRaw, "Raw CAN", "raw"},
    {pj_can_dbc::CanProtocol::kJ1939, "J1939", "j1939"},
    {pj_can_dbc::CanProtocol::kNmea2000, "NMEA 2000", "nmea2000"},
};

const ProtocolName& protocolName(pj_can_dbc::CanProtocol protocol) {
  for (const auto& name : kProtocols) {
    if (name.protocol == protocol) {
      return name;
    }
  }
  return kProtocols[0];
}

/// "," thousands separators (16000 -> "16,000"); no locale dependence.
std::string formatThousands(std::uint64_t value) {
  const std::string digits = std::to_string(value);
  std::string out;
  const std::size_t n = digits.size();
  for (std::size_t i = 0; i < n; ++i) {
    if (i > 0 && (n - i) % 3 == 0) {
      out += ',';
    }
    out += digits[i];
  }
  return out;
}

/// A non-negative nanosecond duration as "<seconds>.<decisecond> s".
std::string formatSecondsOneDecimal(std::int64_t duration_ns) {
  const std::uint64_t mag = duration_ns > 0 ? static_cast<std::uint64_t>(duration_ns) : 0;
  return formatThousands(mag / 1'000'000'000ULL) + "." + std::to_string((mag % 1'000'000'000ULL) / 100'000'000ULL) +
         " s";
}

/// UTC "YYYY-MM-DD HH:MM:SS".
std::string formatDateTime(std::int64_t ts_ns) {
  std::string iso = PJ::formatIso8601Utc(ts_ns);
  if (iso.size() > 10) {
    iso[10] = ' ';
  }
  return iso;
}

std::string basenameOf(const std::string& path) {
  const std::size_t pos = path.find_last_of("/\\");
  return pos == std::string::npos ? path : path.substr(pos + 1);
}

}  // namespace

void CanCsvDialog::setFilePath(const std::string& filepath) {
  filepath_ = filepath;
  scanFile();
  needs_scan_ = false;
}

std::string CanCsvDialog::manifest() const {
  return kCanCsvManifest;
}

std::string CanCsvDialog::ui_content() const {
  return kCanCsvDialogUi;
}

pj_can_dbc::CanProtocol CanCsvDialog::protocolOf(const std::string& channel) const {
  const auto it = channel_protocols_.find(channel);
  return it == channel_protocols_.end() ? pj_can_dbc::CanProtocol::kRaw : it->second;
}

std::string CanCsvDialog::currentChannel() const {
  if (selected_channel_index_ >= 0 && selected_channel_index_ < static_cast<int>(channel_names_.size())) {
    return channel_names_[static_cast<std::size_t>(selected_channel_index_)];
  }
  return {};
}

std::string CanCsvDialog::widget_data() {
  if (needs_scan_) {
    scanFile();
    needs_scan_ = false;
  }

  PJ::WidgetData wd;
  wd.setText("labelSummary", summary_);
  wd.setTableHeaders("tableChannels", {"Channel", "Frames", "Messages", "DBC", "Protocol"});
  constexpr std::size_t kDbcColumn = 3;
  auto rows = channel_rows_;
  std::vector<std::string> dbc_paths(rows.size());
  for (std::size_t row = 0; row < rows.size(); ++row) {
    if (const auto it = channel_dbcs_.find(channel_names_[row]); it != channel_dbcs_.end() && !it->second.empty()) {
      dbc_paths[row] = it->second.front();
    }
    rows[row][kDbcColumn] = dbc_paths[row].empty() ? "none" : basenameOf(dbc_paths[row]);
    rows[row][kDbcColumn + 1] = protocolName(protocolOf(channel_names_[row])).label;
  }
  wd.setTableRows("tableChannels", rows);
  for (std::size_t row = 0; row < dbc_paths.size(); ++row) {
    if (!dbc_paths[row].empty()) {
      wd.setCellTooltip("tableChannels", static_cast<int>(row), static_cast<int>(kDbcColumn), dbc_paths[row]);
    }
  }

  // The DBC buttons and the protocol act on the selected table row (the channel).
  if (!channel_names_.empty()) {
    wd.setSelectedRows("tableChannels", {selected_channel_index_});
  }
  wd.setFilePicker("buttonDbc", "Choose .dbc...", "*.dbc", "Select a DBC file");
  const std::string channel = currentChannel();
  wd.setEnabled("buttonDbc", !channel.empty());
  wd.setEnabled("buttonClearDbc", !channel.empty());
  std::vector<std::string> protocol_labels;
  for (const auto& name : kProtocols) {
    protocol_labels.emplace_back(name.label);
  }
  wd.setItems("comboProtocol", protocol_labels);
  wd.setCurrentIndex("comboProtocol", static_cast<int>(protocolOf(channel)));
  wd.setEnabled("comboProtocol", !channel.empty());
  wd.setChecked("checkRawUnassigned", raw_unassigned_);
  return wd.toJson();
}

std::string CanCsvDialog::saveConfig() const {
  nlohmann::json cfg;
  cfg["filepath"] = filepath_;
  nlohmann::json mapping = nlohmann::json::object();
  for (const auto& [channel, paths] : channel_dbcs_) {
    if (!paths.empty()) {
      mapping[channel] = pj_can_dbc::toConfigPaths(paths, filepath_);
    }
  }
  cfg[kDbcsKey] = mapping;
  if (const auto base = pj_can_dbc::auxBaseDirToSave(filepath_, !mapping.empty())) {
    cfg[pj_can_dbc::kAuxBaseDirKey] = *base;
  }
  if (!channel_protocols_.empty()) {
    nlohmann::json protocols = nlohmann::json::object();
    for (const auto& [channel, protocol] : channel_protocols_) {
      protocols[channel] = protocolName(protocol).config;
    }
    cfg[kProtocolsKey] = protocols;
  }
  cfg["raw_unassigned"] = raw_unassigned_;
  return cfg.dump();
}

bool CanCsvDialog::isValidChannelKey(std::string_view key) {
  if (key.size() < 3 || key.size() > 7 || key.substr(0, 2) != "ch") {
    return false;
  }
  for (const char c : key.substr(2)) {
    if (c < '0' || c > '9') {
      return false;
    }
  }
  return true;
}

bool CanCsvDialog::loadConfig(std::string_view config_json) {
  return applyConfigJson(config_json, /*scan_now=*/true);
}

bool CanCsvDialog::loadConfigDeferringScan(std::string_view config_json) {
  return applyConfigJson(config_json, /*scan_now=*/false);
}

bool CanCsvDialog::applyConfigJson(std::string_view config_json, bool scan_now) {
  const auto cfg = nlohmann::json::parse(config_json, nullptr, false);
  if (cfg.is_discarded()) {
    return false;
  }
  filepath_ = cfg.value("filepath", std::string{});
  const pj_can_dbc::AuxPathContext context{
      filepath_, cfg.value(pj_can_dbc::kSavedFilepathKey, std::string{}),
      cfg.value(pj_can_dbc::kAuxBaseDirKey, std::string{})};
  raw_unassigned_ = cfg.value("raw_unassigned", true);
  channel_dbcs_.clear();
  if (cfg.contains(kDbcsKey) && cfg[kDbcsKey].is_object()) {
    for (const auto& [key, value] : cfg[kDbcsKey].items()) {
      if (!isValidChannelKey(key) || !value.is_array()) {
        continue;  // hand-edited config: skip the bad entry, keep the rest
      }
      auto& paths = channel_dbcs_[key];
      for (const auto& entry : value) {
        if (entry.is_string()) {
          paths.push_back(entry.get<std::string>());
        }
      }
      paths = pj_can_dbc::resolveAuxPaths(paths, context);
    }
  }
  channel_protocols_.clear();
  if (cfg.contains(kProtocolsKey) && cfg[kProtocolsKey].is_object()) {
    for (const auto& [key, value] : cfg[kProtocolsKey].items()) {
      if (!isValidChannelKey(key) || !value.is_string()) {
        continue;
      }
      for (const auto& name : kProtocols) {
        if (value.get<std::string>() == name.config && name.protocol != pj_can_dbc::CanProtocol::kRaw) {
          channel_protocols_[key] = name.protocol;
        }
      }
    }
  }
  if (!filepath_.empty()) {
    if (scan_now) {
      scanFile();
      needs_scan_ = false;
    } else {
      needs_scan_ = true;
    }
  }
  return true;
}

bool CanCsvDialog::onFileSelected(std::string_view widget_name, std::string_view path) {
  if (widget_name != "buttonDbc") {
    return false;
  }
  const std::string channel = currentChannel();
  if (channel.empty()) {
    return false;
  }
  channel_dbcs_[channel] = {std::string(path)};
  return true;
}

bool CanCsvDialog::onClicked(std::string_view widget_name) {
  if (widget_name != "buttonClearDbc") {
    return false;
  }
  const std::string channel = currentChannel();
  if (channel.empty()) {
    return false;
  }
  channel_dbcs_.erase(channel);
  return true;
}

bool CanCsvDialog::onToggled(std::string_view widget_name, bool checked) {
  if (widget_name != "checkRawUnassigned") {
    return false;
  }
  raw_unassigned_ = checked;
  return true;
}

bool CanCsvDialog::onSelectionChanged(std::string_view widget_name, const std::vector<std::string>& selected) {
  if (widget_name != "tableChannels" || selected.empty()) {
    return false;
  }
  // The host reports each selected row by its first-column text: the channel key.
  for (std::size_t i = 0; i < channel_names_.size(); ++i) {
    if (channel_names_[i] == selected.front()) {
      selected_channel_index_ = static_cast<int>(i);
      return true;
    }
  }
  return false;
}

bool CanCsvDialog::onIndexChanged(std::string_view widget_name, int index) {
  if (widget_name != "comboProtocol") {
    return false;
  }
  const std::string channel = currentChannel();
  if (channel.empty() || index < 0 || index >= static_cast<int>(std::size(kProtocols))) {
    return false;
  }
  const auto protocol = kProtocols[static_cast<std::size_t>(index)].protocol;
  if (protocol == pj_can_dbc::CanProtocol::kRaw) {
    channel_protocols_.erase(channel);
  } else {
    channel_protocols_[channel] = protocol;
  }
  return true;
}

void CanCsvDialog::scanFile() {
  summary_.clear();
  channel_names_.clear();
  channel_rows_.clear();
  selected_channel_index_ = 0;
  if (filepath_.empty()) {
    return;
  }
  std::ifstream file(PJ::utf8_path::pathFromUtf8(filepath_));
  if (!file.is_open()) {
    summary_ = "Failed to open file.";
    return;
  }
  const PrescanResult scan = prescan(file, kScanCap);
  if (!scan.columns) {
    summary_ =
        "This is not a CANedge / CANsub CSV: the first line must name the columns TimestampEpoch, BusChannel, ID "
        "and DataBytes. Open other CSV files with the CSV Loader.";
    return;
  }

  std::uint64_t total_frames = 0;
  for (const auto& channel : scan.channels) {
    total_frames += channel.frames;
    channel_names_.push_back(channelKey(channel.bus));
    // The DBC and Protocol columns (3, 4) follow live edits, so widget_data() fills them per render.
    channel_rows_.push_back(
        {channelKey(channel.bus), formatThousands(channel.frames) + (scan.truncated ? "+" : ""),
         formatThousands(channel.distinct_ids), std::string{}, std::string{}});
  }

  std::vector<std::string> lines;
  lines.push_back(basenameOf(filepath_));
  std::string format_line = formatThousands(total_frames) + (scan.truncated ? "+" : "") + " frames";
  if (scan.first_timestamp_ns && scan.last_timestamp_ns && !scan.truncated) {
    format_line += " \xC2\xB7 " + formatSecondsOneDecimal(*scan.last_timestamp_ns - *scan.first_timestamp_ns);
  }
  lines.push_back(format_line);
  if (scan.first_timestamp_ns) {
    lines.push_back("Start: " + formatDateTime(*scan.first_timestamp_ns) + " UTC");
  }
  if (scan.fd > 0) {
    lines.push_back(formatThousands(scan.fd) + " CAN FD frame(s).");
  }
  if (scan.rtr > 0) {
    lines.push_back(formatThousands(scan.rtr) + " remote frame(s) (no data, not decoded).");
  }
  if (scan.malformed > 0) {
    lines.push_back(
        formatThousands(scan.malformed) + " of " + formatThousands(scan.rows_scanned) + " row(s) could not be parsed.");
  }
  if (scan.truncated) {
    lines.push_back("Preview limited to the first " + formatThousands(kScanCap) + " rows.");
  }
  for (std::size_t i = 0; i < lines.size(); ++i) {
    summary_ += (i > 0 ? "\n" : "") + lines[i];
  }
}

}  // namespace can_csv
