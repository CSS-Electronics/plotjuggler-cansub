// Layout folders that move or get copied: the DBC saved beside the data must be the one that decodes after the
// move/copy (scenarios shared with pj-official-plugins' loaders, source_import_harness.hpp).
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>

#include "can_csv_dialog.hpp"
#include "source_import_harness.hpp"

namespace {

namespace fs = std::filesystem;
using nlohmann::json;
using pj_can_dbc::testing::generic;

class CanCsvLayoutPaths : public pj_can_dbc::testing::LayoutPathsFixture {
 protected:
  const pj_can_dbc::testing::LayoutPathsSpec& spec() const override {
    static const pj_can_dbc::testing::LayoutPathsSpec kSpec{
        CAN_CSV_SOURCE_PLUGIN_PATH,
        "capture.csv",
        "CAN/ch1/",
        8,
        [](const fs::path& data) {
          std::ofstream(data) << "TimestampEpoch;BusChannel;ID;IDE;DataBytes\n"
                              << "1788804336.0;1;100;0;E803000000000000\n";
        },
        [](const fs::path& data, const json& dict_entries, const json& extra) {
          json cfg = extra;
          cfg["filepath"] = generic(data);
          cfg["channel_dbcs"] = json::object({{"ch1", dict_entries}});
          return cfg.dump();
        },
        [](const json& saved) { return saved["channel_dbcs"]["ch1"]; }};
    return kSpec;
  }
};

TEST_F(CanCsvLayoutPaths, SaveConfigStoresDbcBesideDataRelative) {
  checkSaveStoresRelative<can_csv::CanCsvDialog>();
}

TEST_F(CanCsvLayoutPaths, MovedLayoutDecodesWithDbcBesideNewData) {
  checkMovedLayoutDecodesBesideNewData();
}

TEST_F(CanCsvLayoutPaths, CopiedLayoutUsesTheCopysDbc) {
  checkCopiedLayoutUsesTheCopysDbc();
}

TEST_F(CanCsvLayoutPaths, NonAsciiFolderImports) {
  checkNonAsciiFolderImports();
}

TEST_F(CanCsvLayoutPaths, MissingDbcReportsNotFound) {
  checkMissingDbcReportsNotFoundWarning();
}

}  // namespace
