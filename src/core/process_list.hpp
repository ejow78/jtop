#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace jtop::core {

enum class ProcessSortBy {
  Cpu,
  Memory,
  DiskIo,
  Pid,
  Name,
};

struct ProcessInfo {
  std::uint32_t pid = 0;
  std::string name;
  std::uint32_t threads = 0;
  double cpu_percent = 0.0;
  std::uint64_t memory_bytes = 0;
  double disk_io_bytes_per_sec = 0.0;
};

struct KillResult {
  bool success = false;
  std::string message;
};

/// Collects running Windows processes with per-PID CPU %, RAM, and Disk I/O deltas.
class ProcessListCollector {
 public:
  ProcessListCollector();

  /// Enumerates active processes and computes CPU % and Disk I/O deltas.
  std::vector<ProcessInfo> sample();

 private:
  struct PrevSample {
    std::uint64_t cpu_time_100ns = 0;
    std::uint64_t io_bytes = 0;
    bool has_io = false;
  };

  std::uint32_t cpu_cores_ = 1;
  std::unordered_map<std::uint32_t, PrevSample> prev_samples_;
  std::chrono::steady_clock::time_point prev_time_{};
  bool has_prev_ = false;
};

/// Sorts a process list in-place by the specified column and direction.
void sort_processes(std::vector<ProcessInfo>& processes, ProcessSortBy sort_by, bool descending);

/// Returns a filtered copy of processes matching query (case-insensitive name or PID substring).
std::vector<ProcessInfo> filter_processes(const std::vector<ProcessInfo>& processes, const std::string& query);

/// Attempts to terminate a process by PID, returning a user-friendly status message.
KillResult terminate_process(std::uint32_t pid, const std::string& name);

}  // namespace jtop::core
