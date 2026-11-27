#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace jtop::core {

struct DiskVolume {
  std::string mount_point;
  std::uint64_t total_bytes = 0;
  std::uint64_t free_bytes = 0;

  [[nodiscard]] std::uint64_t used_bytes() const noexcept {
    return total_bytes > free_bytes ? total_bytes - free_bytes : 0;
  }

  [[nodiscard]] double used_percent() const noexcept {
    if (total_bytes == 0) {
      return 0.0;
    }
    return 100.0 * static_cast<double>(used_bytes()) / static_cast<double>(total_bytes);
  }
};

struct SystemSnapshot {
  double cpu_percent = 0.0;
  std::uint32_t cpu_cores = 1;

  std::uint64_t ram_total_bytes = 0;
  std::uint64_t ram_used_bytes = 0;
  double ram_percent = 0.0;

  bool gpu_available = false;
  std::string gpu_name;
  double gpu_percent = 0.0;
  std::uint64_t vram_used_bytes = 0;
  std::uint64_t vram_total_bytes = 0;
  double vram_percent = 0.0;

  double disk_read_bytes_per_sec = 0.0;
  double disk_write_bytes_per_sec = 0.0;
  std::vector<DiskVolume> volumes;

  double net_rx_bytes_per_sec = 0.0;
  double net_tx_bytes_per_sec = 0.0;

  std::uint64_t uptime_seconds = 0;
};

/// Collects global CPU, RAM, Disk I/O, Network throughput, and uptime on Windows.
class SystemMetricsCollector {
 public:
  SystemMetricsCollector();
  ~SystemMetricsCollector();

  SystemMetricsCollector(const SystemMetricsCollector&) = delete;
  SystemMetricsCollector& operator=(const SystemMetricsCollector&) = delete;

  /// Samples current system metrics and computes deltas since the previous call.
  SystemSnapshot sample();

 private:
  double sample_cpu_percent();
  void sample_disk_io(double& read_bps, double& write_bps);
  void sample_network(double& rx_bps, double& tx_bps);
  void sample_gpu(SystemSnapshot& snap);

  // CPU delta state
  std::uint64_t prev_idle_time_ = 0;
  std::uint64_t prev_kernel_time_ = 0;
  std::uint64_t prev_user_time_ = 0;
  bool has_prev_cpu_ = false;

  // PDH handles for PhysicalDisk I/O and GPU Engine utilization
  void* pdh_query_ = nullptr;
  void* pdh_disk_read_ = nullptr;
  void* pdh_disk_write_ = nullptr;
  void* pdh_gpu_util_ = nullptr;
  bool pdh_initialized_ = false;

  // DXGI adapter for VRAM and GPU name
  void* dxgi_adapter_ = nullptr;
  std::string gpu_name_;
  std::uint64_t gpu_dedicated_vram_ = 0;

  // Network delta state
  std::uint64_t prev_net_rx_ = 0;
  std::uint64_t prev_net_tx_ = 0;
  std::chrono::steady_clock::time_point prev_net_time_{};
  bool has_prev_net_ = false;
};

}  // namespace jtop::core
