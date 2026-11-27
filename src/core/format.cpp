#include "core/format.hpp"

#include <array>
#include <format>

namespace jtop::core {

namespace {

std::string format_scaled(double value, const std::array<const char*, 5>& units) {
  std::size_t unit_idx = 0;
  while (value >= 1024.0 && unit_idx + 1 < units.size()) {
    value /= 1024.0;
    ++unit_idx;
  }
  if (unit_idx == 0) {
    return std::format("{:.0f} {}", value, units[unit_idx]);
  }
  if (value >= 100.0) {
    return std::format("{:.1f} {}", value, units[unit_idx]);
  }
  return std::format("{:.2f} {}", value, units[unit_idx]);
}

}  // namespace

std::string format_bytes(std::uint64_t bytes) {
  static constexpr std::array<const char*, 5> kUnits = {"B", "KiB", "MiB", "GiB", "TiB"};
  return format_scaled(static_cast<double>(bytes), kUnits);
}

std::string format_rate(double bytes_per_sec) {
  if (bytes_per_sec <= 0.0) {
    return "0 B/s";
  }
  static constexpr std::array<const char*, 5> kUnits = {"B/s", "KB/s", "MB/s", "GB/s", "TB/s"};
  return format_scaled(bytes_per_sec, kUnits);
}

std::string format_uptime(std::uint64_t seconds) {
  const std::uint64_t days = seconds / 86400;
  const std::uint64_t hours = (seconds % 86400) / 3600;
  const std::uint64_t mins = (seconds % 3600) / 60;
  const std::uint64_t secs = seconds % 60;

  if (days > 0) {
    return std::format("{}d {:02}:{:02}:{:02}", days, hours, mins, secs);
  }
  return std::format("{:02}:{:02}:{:02}", hours, mins, secs);
}

}  // namespace jtop::core
