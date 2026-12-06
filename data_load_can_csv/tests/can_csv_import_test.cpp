// Drives the BUILT plugin like the host does (source_import_harness.hpp) on tests/data/frames.csv: two standard
// frames of Engine and an unmatched frame on ch1, two J1939 frames of PGN 0xFEF1 from source addresses 0x00 and
// 0x17 on ch1, a 16-byte CAN FD frame and a remote frame on ch2, and one malformed row.
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>

#include "can_csv_dialog.hpp"
#include "source_import_harness.hpp"

namespace {

using nlohmann::json;
using pj_can_dbc::testing::runImport;

const std::string kData = std::string(CAN_CSV_TEST_DATA_DIR) + "/frames.csv";
const std::string kDbc = std::string(CAN_CSV_TEST_DATA_DIR) + "/test.dbc";

std::string config(const json& protocols = json::object(), bool raw = true) {
  json cfg;
  cfg["filepath"] = kData;
  cfg["channel_dbcs"] = {{"ch1", {kDbc}}, {"ch2", {kDbc}}};
  cfg["channel_protocols"] = protocols;
  cfg["raw_unassigned"] = raw;
  return cfg.dump();
}

TEST(CanCsvImport, DecodesPerChannelWithJ1939ByPgn) {
  const auto result = runImport(CAN_CSV_SOURCE_PLUGIN_PATH, config({{"ch1", "j1939"}}));
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.rows.at("CAN/ch1/Engine"), 2U);
  EXPECT_EQ(result.timestamps.at("CAN/ch1/Engine").front(), 1'788'804'336'000'100'000LL);
  EXPECT_EQ(result.rows.at("CAN/ch1/Wheel/0x00"), 1U);
  EXPECT_EQ(result.rows.at("CAN/ch1/Wheel/0x17"), 1U);
  EXPECT_EQ(result.rows.at("CAN/ch2/FdMessage"), 1U);
  EXPECT_EQ(result.rows.at("CAN/ch1/0x123"), 1U);
  EXPECT_TRUE(result.hasMessage(PJ_DATA_SOURCE_MESSAGE_INFO, "Decoded 5 CAN frame(s) into 4 message topic(s)"));
  EXPECT_TRUE(result.hasMessage(PJ_DATA_SOURCE_MESSAGE_INFO, "1 remote frame(s)"));
  EXPECT_TRUE(result.hasMessage(PJ_DATA_SOURCE_MESSAGE_INFO, "1 malformed row(s) (first lines: 9)"));
}

TEST(CanCsvImport, RawCanMatchesTheExactId) {
  const auto result = runImport(CAN_CSV_SOURCE_PLUGIN_PATH, config());
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.rows.at("CAN/ch1/Wheel"), 1U);  // 0x18FEF100 only
  EXPECT_EQ(result.rows.at("CAN/ch1/0x18FEF117"), 1U);
}

TEST(CanCsvImport, WithoutRawTopics) {
  const auto result = runImport(CAN_CSV_SOURCE_PLUGIN_PATH, config({}, false));
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_FALSE(result.hasTopic("CAN/ch1/0x123"));
  EXPECT_TRUE(result.hasTopic("CAN/ch1/Engine"));
}

TEST(CanCsvImport, NoDbcGivesRawBytes) {
  json cfg;
  cfg["filepath"] = kData;
  const auto result = runImport(CAN_CSV_SOURCE_PLUGIN_PATH, cfg.dump());
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.rows.at("CAN/ch1/0x100"), 2U);
  EXPECT_EQ(result.rows.at("CAN/ch2/0x200"), 1U);
  EXPECT_TRUE(result.hasMessage(PJ_DATA_SOURCE_MESSAGE_WARNING, "no DBC assigned"));
}

TEST(CanCsvImport, RejectsOtherCsv) {
  const auto dir = std::filesystem::temp_directory_path() / "can_csv_import_test";
  std::filesystem::create_directories(dir);
  const auto path = dir / "other.csv";
  std::ofstream(path) << "time,speed\n1,2\n";
  json cfg;
  cfg["filepath"] = pj_can_dbc::testing::generic(path);
  const auto result = runImport(CAN_CSV_SOURCE_PLUGIN_PATH, cfg.dump());
  EXPECT_FALSE(result.ok);
  EXPECT_NE(result.error.find("not a CANedge / CANsub CSV"), std::string::npos) << result.error;
}

TEST(CanCsvDialog, PreviewListsChannelsAndKeepsSettings) {
  can_csv::CanCsvDialog dialog;
  ASSERT_TRUE(dialog.loadConfig(config({{"ch1", "j1939"}, {"bad key", "j1939"}})));
  const auto data = json::parse(dialog.widget_data());
  const std::string text = data.dump();
  EXPECT_NE(text.find("ch1"), std::string::npos);
  EXPECT_NE(text.find("ch2"), std::string::npos);
  EXPECT_NE(text.find("1 remote frame(s)"), std::string::npos);
  EXPECT_EQ(dialog.channelProtocols().size(), 1U);
  const auto saved = json::parse(dialog.saveConfig());
  EXPECT_EQ(saved["channel_protocols"], json({{"ch1", "j1939"}}));
  EXPECT_TRUE(can_csv::CanCsvDialog::isValidChannelKey("ch12"));
  EXPECT_FALSE(can_csv::CanCsvDialog::isValidChannelKey("can0"));
}

}  // namespace
