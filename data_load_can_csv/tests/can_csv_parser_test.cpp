#include "can_csv_parser.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <vector>

namespace {

using can_csv::Frame;
using can_csv::parseHeader;
using can_csv::parseRow;
using can_csv::RowKind;

constexpr char kHeader[] = "TimestampEpoch;BusChannel;ID;IDE;DLC;DataLength;Dir;EDL;BRS;ESI;RTR;DataBytes";

can_csv::Columns header() {
  const auto columns = parseHeader(kHeader);
  EXPECT_TRUE(columns.has_value());
  return columns.value_or(can_csv::Columns{});
}

TEST(CanCsvParser, HeaderFindsColumnsByName) {
  const auto columns = parseHeader(kHeader);
  ASSERT_TRUE(columns.has_value());
  EXPECT_EQ(columns->delimiter, ';');
  EXPECT_EQ(columns->count, 12U);
  EXPECT_EQ(columns->timestamp, 0);
  EXPECT_EQ(columns->bus, 1);
  EXPECT_EQ(columns->id, 2);
  EXPECT_EQ(columns->ide, 3);
  EXPECT_EQ(columns->edl, 7);
  EXPECT_EQ(columns->rtr, 10);
  EXPECT_EQ(columns->data, 11);
}

TEST(CanCsvParser, HeaderAcceptsCommaBomAndOtherOrder) {
  const auto columns = parseHeader("\xEF\xBB\xBF" "DataBytes,ID,BusChannel,TimestampEpoch\r");
  ASSERT_TRUE(columns.has_value());
  EXPECT_EQ(columns->delimiter, ',');
  EXPECT_EQ(columns->data, 0);
  EXPECT_EQ(columns->timestamp, 3);
  EXPECT_EQ(columns->ide, -1);
}

TEST(CanCsvParser, HeaderRejectsOtherCsv) {
  EXPECT_FALSE(parseHeader("time,speed,rpm").has_value());
  EXPECT_FALSE(parseHeader("TimestampEpoch;BusChannel;ID").has_value());  // no DataBytes
  EXPECT_FALSE(parseHeader("").has_value());
}

TEST(CanCsvParser, StandardFrameWithExactTimestamp) {
  Frame frame;
  ASSERT_EQ(parseRow("1788804336.940616;1;110;0;8;8;0;0;0;0;0;01005C15DA12B97C", header(), frame), RowKind::kData);
  EXPECT_EQ(frame.timestamp_ns, 1'788'804'336'940'616'000LL);
  EXPECT_EQ(frame.bus, 1);
  EXPECT_EQ(frame.id, 0x110U);
  EXPECT_FALSE(frame.extended);
  EXPECT_FALSE(frame.fd);
  EXPECT_EQ(frame.data, (std::vector<std::uint8_t>{0x01, 0x00, 0x5C, 0x15, 0xDA, 0x12, 0xB9, 0x7C}));
}

TEST(CanCsvParser, ExtendedFdAndEmptyFrames) {
  Frame frame;
  ASSERT_EQ(parseRow("1.5;2;18FEF100;1;8;8;0;0;0;0;0;0A", header(), frame), RowKind::kData);
  EXPECT_TRUE(frame.extended);
  EXPECT_EQ(frame.id, 0x18FEF100U);
  EXPECT_EQ(frame.timestamp_ns, 1'500'000'000LL);

  const std::string payload(128, 'A');
  ASSERT_EQ(parseRow("2;1;200;0;15;64;0;1;1;0;0;" + payload, header(), frame), RowKind::kData);
  EXPECT_TRUE(frame.fd);
  EXPECT_EQ(frame.data.size(), 64U);

  ASSERT_EQ(parseRow("3;1;7FF;0;0;0;0;0;0;0;0;", header(), frame), RowKind::kData);
  EXPECT_TRUE(frame.data.empty());
}

TEST(CanCsvParser, RemoteFrame) {
  Frame frame;
  EXPECT_EQ(parseRow("3;1;7FF;0;0;0;0;0;0;0;1;", header(), frame), RowKind::kRtr);
}

TEST(CanCsvParser, WithoutIdeColumnALongIdIsExtended) {
  const auto columns = parseHeader("TimestampEpoch,BusChannel,ID,DataBytes");
  ASSERT_TRUE(columns.has_value());
  Frame frame;
  ASSERT_EQ(parseRow("1,1,7FF,00", *columns, frame), RowKind::kData);
  EXPECT_FALSE(frame.extended);
  ASSERT_EQ(parseRow("1,1,800,00", *columns, frame), RowKind::kData);
  EXPECT_TRUE(frame.extended);
}

TEST(CanCsvParser, MalformedRows) {
  Frame frame;
  const auto columns = header();
  EXPECT_EQ(parseRow("not;a;frame", columns, frame), RowKind::kMalformed);                         // column count
  EXPECT_EQ(parseRow("x;1;110;0;8;8;0;0;0;0;0;00", columns, frame), RowKind::kMalformed);         // timestamp
  EXPECT_EQ(parseRow("1;1;XYZ;0;8;8;0;0;0;0;0;00", columns, frame), RowKind::kMalformed);         // id
  EXPECT_EQ(parseRow("1;1;800;0;8;8;0;0;0;0;0;00", columns, frame), RowKind::kMalformed);         // 11-bit range
  EXPECT_EQ(parseRow("1;1;110;0;8;8;0;0;0;0;0;0", columns, frame), RowKind::kMalformed);          // odd hex
  EXPECT_EQ(parseRow("1;1;110;0;8;8;0;0;0;0;0;000102030405060708", columns, frame), RowKind::kMalformed);  // 9 B
  EXPECT_EQ(parseRow("1;1;110;2;8;8;0;0;0;0;0;00", columns, frame), RowKind::kMalformed);         // flag
}

TEST(CanCsvParser, PrescanCountsChannels) {
  std::istringstream stream(std::string(kHeader) +
                            "\n1;1;100;0;8;8;0;0;0;0;0;00\n2;1;100;0;8;8;0;0;0;0;0;00\n3;1;101;0;8;8;0;0;0;0;0;00\n"
                            "4;2;100;0;8;8;0;1;0;0;0;00\n5;2;7FF;0;0;0;0;0;0;0;1;\nbad\n");
  const auto scan = can_csv::prescan(stream, can_csv::kScanCap);
  ASSERT_TRUE(scan.columns.has_value());
  EXPECT_EQ(scan.rows_scanned, 6U);
  EXPECT_EQ(scan.malformed, 1U);
  EXPECT_EQ(scan.rtr, 1U);
  EXPECT_EQ(scan.fd, 1U);
  ASSERT_EQ(scan.channels.size(), 2U);
  EXPECT_EQ(scan.channels[0].bus, 1);
  EXPECT_EQ(scan.channels[0].frames, 3U);
  EXPECT_EQ(scan.channels[0].distinct_ids, 2U);
  EXPECT_EQ(scan.channels[1].frames, 2U);
  EXPECT_EQ(scan.first_timestamp_ns, 1'000'000'000LL);
  EXPECT_EQ(scan.last_timestamp_ns, 5'000'000'000LL);
}

TEST(CanCsvParser, PrescanStopsAtTheCap) {
  std::istringstream stream(std::string(kHeader) + "\n1;1;100;0;8;8;0;0;0;0;0;00\n2;1;100;0;8;8;0;0;0;0;0;00\n");
  const auto scan = can_csv::prescan(stream, 1);
  EXPECT_EQ(scan.rows_scanned, 1U);
  EXPECT_TRUE(scan.truncated);
}

}  // namespace
