#pragma once

// Per-channel DBC and protocol, plus a preview of the file: frames and message ids per channel, start time and
// duration. Adapted from pj-official-plugins' data_load_candump dialog.

#include <map>
#include <pj_can_dbc/j1939.hpp>
#include <pj_plugins/sdk/dialog_plugin_typed.hpp>
#include <string>
#include <vector>

namespace can_csv {

class CanCsvDialog : public PJ::DialogPluginTyped {
 public:
  /// Runs the bounded prescan that fills the summary and the channel table.
  void setFilePath(const std::string& filepath);

  const std::string& filePath() const {
    return filepath_;
  }
  /// Channel key ("ch1") -> DBC files: resolved paths to open (relative entries already joined to the data file's
  /// folder); the saved config stores the portable form instead.
  const std::map<std::string, std::vector<std::string>>& channelDbcs() const {
    return channel_dbcs_;
  }
  /// Channels whose frames are J1939 or NMEA 2000; a channel missing here is raw CAN.
  const std::map<std::string, pj_can_dbc::CanProtocol>& channelProtocols() const {
    return channel_protocols_;
  }
  bool rawUnassigned() const {
    return raw_unassigned_;
  }

  std::string manifest() const override;
  std::string ui_content() const override;
  std::string widget_data() override;
  std::string saveConfig() const override;
  bool loadConfig(std::string_view config_json) override;
  /// Like loadConfig() but defers the prescan to the next widget_data(), for a headless restore where nobody reads
  /// the preview.
  bool loadConfigDeferringScan(std::string_view config_json);
  bool onFileSelected(std::string_view widget_name, std::string_view path) override;
  bool onClicked(std::string_view widget_name) override;
  bool onToggled(std::string_view widget_name, bool checked) override;
  bool onIndexChanged(std::string_view widget_name, int index) override;
  bool onSelectionChanged(std::string_view widget_name, const std::vector<std::string>& selected) override;
  void onAccepted(std::string_view /*json*/) override {}
  void onRejected() override {}

  /// Exposed for tests: "ch" followed by a bus number.
  static bool isValidChannelKey(std::string_view key);

 private:
  void scanFile();
  bool applyConfigJson(std::string_view config_json, bool scan_now);
  std::string currentChannel() const;
  pj_can_dbc::CanProtocol protocolOf(const std::string& channel) const;

  std::string filepath_;
  std::string summary_;
  std::vector<std::string> channel_names_;              // channel per table row, in bus order
  std::vector<std::vector<std::string>> channel_rows_;  // table rows, parallel to channel_names_
  bool needs_scan_ = false;
  int selected_channel_index_ = 0;
  std::map<std::string, std::vector<std::string>> channel_dbcs_;
  std::map<std::string, pj_can_dbc::CanProtocol> channel_protocols_;
  bool raw_unassigned_ = true;
};

}  // namespace can_csv
