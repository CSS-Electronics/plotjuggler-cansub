#include "can_csv_parser.hpp"

#include <array>
#include <map>
#include <set>

namespace can_csv {

namespace {

constexpr std::uint32_t kMaxStandardId = 0x7FF;
constexpr std::uint32_t kMaxExtendedId = 0x1FFFFFFF;
constexpr std::size_t kMaxPayloadBytes = 64;

std::string_view trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
    text.remove_prefix(1);
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
    text.remove_suffix(1);
  }
  return text;
}

/// Splits `line` at `delimiter` into `fields`; false if it has more than kMaxColumns fields.
bool split(std::string_view line, char delimiter, std::array<std::string_view, kMaxColumns>& fields, std::size_t& n) {
  n = 0;
  while (true) {
    if (n == kMaxColumns) {
      return false;
    }
    const std::size_t pos = line.find(delimiter);
    fields[n++] = trim(line.substr(0, pos));
    if (pos == std::string_view::npos) {
      return true;
    }
    line.remove_prefix(pos + 1);
  }
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

bool parseHex(std::string_view text, std::uint32_t& out) {
  if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
    text.remove_prefix(2);
  }
  if (text.empty() || text.size() > 8) {
    return false;
  }
  std::uint32_t value = 0;
  for (const char c : text) {
    const int digit = hexValue(c);
    if (digit < 0) {
      return false;
    }
    value = (value << 4) | static_cast<std::uint32_t>(digit);
  }
  out = value;
  return true;
}

bool parseUnsigned(std::string_view text, std::uint64_t max, std::uint64_t& out) {
  if (text.empty() || text.size() > 19) {
    return false;
  }
  std::uint64_t value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') {
      return false;
    }
    value = value * 10 + static_cast<std::uint64_t>(c - '0');
  }
  if (value > max) {
    return false;
  }
  out = value;
  return true;
}

/// "0" / "1" (an empty field counts as 0).
bool parseFlag(std::string_view text, bool& out) {
  if (text.empty() || text == "0") {
    out = false;
    return true;
  }
  if (text == "1") {
    out = true;
    return true;
  }
  return false;
}

/// Decimal seconds ("1788804336.940616") to integer nanoseconds, without going through a double. Digits past the
/// ninth decimal are dropped.
bool parseTimestampNs(std::string_view text, std::int64_t& out) {
  const std::size_t dot = text.find('.');
  std::uint64_t seconds = 0;
  constexpr std::uint64_t kMaxSeconds = 9'000'000'000ULL;  // keeps seconds * 1e9 inside int64
  if (!parseUnsigned(text.substr(0, dot), kMaxSeconds, seconds)) {
    return false;
  }
  std::uint64_t fraction_ns = 0;
  if (dot != std::string_view::npos) {
    const std::string_view fraction = text.substr(dot + 1);
    if (fraction.empty()) {
      return false;
    }
    std::uint64_t scale = 100'000'000;
    for (const char c : fraction) {
      if (c < '0' || c > '9') {
        return false;
      }
      fraction_ns += static_cast<std::uint64_t>(c - '0') * scale;
      scale /= 10;
    }
  }
  out = static_cast<std::int64_t>(seconds * 1'000'000'000ULL + fraction_ns);
  return true;
}

bool parsePayload(std::string_view text, std::vector<std::uint8_t>& out) {
  out.clear();
  if (text.size() % 2 != 0 || text.size() / 2 > kMaxPayloadBytes) {
    return false;
  }
  for (std::size_t i = 0; i < text.size(); i += 2) {
    const int high = hexValue(text[i]);
    const int low = hexValue(text[i + 1]);
    if (high < 0 || low < 0) {
      return false;
    }
    out.push_back(static_cast<std::uint8_t>((high << 4) | low));
  }
  return true;
}

std::string_view field(const std::array<std::string_view, kMaxColumns>& fields, int index) {
  return index < 0 ? std::string_view{} : fields[static_cast<std::size_t>(index)];
}

}  // namespace

std::optional<Columns> parseHeader(std::string_view line) {
  if (line.size() >= 3 && line.substr(0, 3) == "\xEF\xBB\xBF") {
    line.remove_prefix(3);  // UTF-8 byte order mark
  }
  Columns columns;
  columns.delimiter = line.find(';') != std::string_view::npos ? ';' : ',';
  std::array<std::string_view, kMaxColumns> fields;
  std::size_t n = 0;
  if (!split(line, columns.delimiter, fields, n)) {
    return std::nullopt;
  }
  columns.count = n;
  for (std::size_t i = 0; i < n; ++i) {
    const int index = static_cast<int>(i);
    const std::string_view name = fields[i];
    if (name == "TimestampEpoch") {
      columns.timestamp = index;
    } else if (name == "BusChannel") {
      columns.bus = index;
    } else if (name == "ID") {
      columns.id = index;
    } else if (name == "IDE") {
      columns.ide = index;
    } else if (name == "EDL") {
      columns.edl = index;
    } else if (name == "RTR") {
      columns.rtr = index;
    } else if (name == "DataBytes") {
      columns.data = index;
    }
  }
  if (columns.timestamp < 0 || columns.bus < 0 || columns.id < 0 || columns.data < 0) {
    return std::nullopt;
  }
  return columns;
}

RowKind parseRow(std::string_view line, const Columns& columns, Frame& out) {
  out.kind = RowKind::kMalformed;
  std::array<std::string_view, kMaxColumns> fields;
  std::size_t n = 0;
  if (!split(line, columns.delimiter, fields, n) || n != columns.count) {
    return out.kind;
  }
  std::uint64_t bus = 0;
  bool ide = false;
  bool rtr = false;
  if (!parseTimestampNs(field(fields, columns.timestamp), out.timestamp_ns) ||
      !parseUnsigned(field(fields, columns.bus), 0xFFFF, bus) || !parseHex(field(fields, columns.id), out.id) ||
      !parseFlag(field(fields, columns.ide), ide) || !parseFlag(field(fields, columns.edl), out.fd) ||
      !parseFlag(field(fields, columns.rtr), rtr) || !parsePayload(field(fields, columns.data), out.data)) {
    return out.kind;
  }
  out.bus = static_cast<std::uint16_t>(bus);
  out.extended = columns.ide >= 0 ? ide : out.id > kMaxStandardId;
  if (out.id > (out.extended ? kMaxExtendedId : kMaxStandardId) || (!out.fd && out.data.size() > 8)) {
    return out.kind;
  }
  out.kind = rtr ? RowKind::kRtr : RowKind::kData;
  return out.kind;
}

std::string channelKey(std::uint16_t bus) {
  return "ch" + std::to_string(bus);
}

PrescanResult prescan(std::istream& stream, std::uint64_t max_rows) {
  PrescanResult result;
  std::string line;
  if (!std::getline(stream, line) || !(result.columns = parseHeader(line))) {
    return result;
  }
  std::map<std::uint16_t, std::pair<std::uint64_t, std::set<std::uint64_t>>> channels;
  Frame frame;
  while (std::getline(stream, line)) {
    if (trim(line).empty()) {
      continue;
    }
    if (result.rows_scanned == max_rows) {
      result.truncated = true;
      break;
    }
    ++result.rows_scanned;
    switch (parseRow(line, *result.columns, frame)) {
      case RowKind::kMalformed:
        ++result.malformed;
        continue;
      case RowKind::kRtr:
        ++result.rtr;
        break;
      case RowKind::kData:
        result.fd += frame.fd ? 1 : 0;
        break;
    }
    if (!result.first_timestamp_ns) {
      result.first_timestamp_ns = frame.timestamp_ns;
    }
    result.last_timestamp_ns = frame.timestamp_ns;
    auto& [frames, ids] = channels[frame.bus];
    ++frames;
    ids.insert((static_cast<std::uint64_t>(frame.id) << 1) | (frame.extended ? 1U : 0U));
  }
  for (const auto& [bus, stats] : channels) {
    result.channels.push_back({bus, stats.first, stats.second.size()});
  }
  return result;
}

}  // namespace can_csv
