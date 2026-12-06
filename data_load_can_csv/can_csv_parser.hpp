#pragma once

// Raw CAN CSV as written by the CANedge (mdf2csv) and the CANsub (webCAN, python-can-cansub): a header row naming
// the columns, then one frame per row:
//   TimestampEpoch;BusChannel;ID;IDE;DLC;DataLength;Dir;EDL;BRS;ESI;RTR;DataBytes
//   1788804336.940616;1;110;0;8;8;0;0;0;0;0;01005C15DA12B97C
// Columns are found by name, so their order and extra columns do not matter. ID and DataBytes are hex.

#include <cstdint>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace can_csv {

/// Column indices of a header; -1 = not present.
struct Columns {
  char delimiter = ';';
  std::size_t count = 0;
  int timestamp = -1;  ///< TimestampEpoch: seconds since the Unix epoch
  int bus = -1;        ///< BusChannel
  int id = -1;         ///< ID
  int ide = -1;        ///< IDE (1 = 29-bit id); without it, an id above 0x7FF is extended
  int edl = -1;        ///< EDL (1 = CAN FD)
  int rtr = -1;        ///< RTR
  int data = -1;       ///< DataBytes
};

/// More columns than this are not a CANedge/CANsub CSV.
constexpr std::size_t kMaxColumns = 64;

/// The columns of a header line, or nullopt if it lacks TimestampEpoch, BusChannel, ID or DataBytes. The delimiter
/// is ';' or ','.
std::optional<Columns> parseHeader(std::string_view line);

enum class RowKind {
  kData,       ///< a data frame (classic CAN or CAN FD)
  kRtr,        ///< a remote frame: no payload to decode
  kMalformed,  ///< a row that does not parse
};

struct Frame {
  RowKind kind = RowKind::kMalformed;
  std::int64_t timestamp_ns = 0;
  std::uint16_t bus = 0;
  std::uint32_t id = 0;
  bool extended = false;
  bool fd = false;
  std::vector<std::uint8_t> data;
};

/// Parses one row into `out`, reusing its payload buffer, and returns out.kind.
RowKind parseRow(std::string_view line, const Columns& columns, Frame& out);

/// Topic segment and config key of a bus channel: "ch1", as the CANsub stream and the MF4 loader name it.
std::string channelKey(std::uint16_t bus);

struct ChannelStats {
  std::uint16_t bus = 0;
  std::uint64_t frames = 0;
  std::size_t distinct_ids = 0;
};

struct PrescanResult {
  std::optional<Columns> columns;  ///< nullopt: the first line is not a CANedge/CANsub CSV header
  std::uint64_t rows_scanned = 0;
  bool truncated = false;  ///< `max_rows` was reached before the end of the file
  std::uint64_t malformed = 0;
  std::uint64_t rtr = 0;
  std::uint64_t fd = 0;
  std::vector<ChannelStats> channels;  ///< ordered by bus channel
  std::optional<std::int64_t> first_timestamp_ns;
  std::optional<std::int64_t> last_timestamp_ns;  ///< of the rows scanned
};

/// Rows the dialog preview reads.
constexpr std::uint64_t kScanCap = 200000;

/// Reads the header and up to `max_rows` rows.
PrescanResult prescan(std::istream& stream, std::uint64_t max_rows);

}  // namespace can_csv
