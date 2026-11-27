#pragma once

#include <cstdint>
#include <string>

namespace jtop::core {

/// Formats a byte count into a human-readable IEC string (e.g., "1.24 GiB").
std::string format_bytes(std::uint64_t bytes);

/// Formats a byte-per-second rate into a human-readable string (e.g., "12.4 MB/s").
std::string format_rate(double bytes_per_sec);

/// Formats an uptime duration in seconds (e.g., "2d 04:15:30" or "04:15:30").
std::string format_uptime(std::uint64_t seconds);

}  // namespace jtop::core
