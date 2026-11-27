#include "core/system_metrics.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>

#include <algorithm>
#include <array>

namespace jtop::core {

namespace {

std::uint64_t filetime_to_u64(const FILETIME& ft) noexcept {
  ULARGE_INTEGER uli;
  uli.LowPart = ft.dwLowDateTime;
  uli.HighPart = ft.dwHighDateTime;
  return uli.QuadPart;
}

std::string wide_to_utf8(const wchar_t* wstr) {
  if (!wstr || *wstr == L'\0') {
    return {};
  }
  const int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
  if (needed <= 1) {
    return {};
  }
  std::string out(static_cast<std::size_t>(needed - 1), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), needed, nullptr, nullptr);
  return out;
}

std::vector<DiskVolume> query_fixed_volumes() {
  std::vector<DiskVolume> volumes;
  std::array<wchar_t, 512> buffer{};
  const DWORD len = GetLogicalDriveStringsW(static_cast<DWORD>(buffer.size()), buffer.data());
  if (len == 0 || len >= buffer.size()) {
    return volumes;
  }

  const wchar_t* drive = buffer.data();
  while (*drive != L'\0') {
    if (GetDriveTypeW(drive) == DRIVE_FIXED) {
      ULARGE_INTEGER free_available{};
      ULARGE_INTEGER total_bytes{};
      ULARGE_INTEGER total_free{};
      if (GetDiskFreeSpaceExW(drive, &free_available, &total_bytes, &total_free)) {
        DiskVolume vol;
        vol.mount_point = wide_to_utf8(drive);
        vol.total_bytes = total_bytes.QuadPart;
        vol.free_bytes = total_free.QuadPart;
        volumes.push_back(std::move(vol));
      }
    }
    drive += wcslen(drive) + 1;
  }
  return volumes;
}

}  // namespace

SystemMetricsCollector::SystemMetricsCollector() {
  PDH_HQUERY query = nullptr;
  if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS) {
    PDH_HCOUNTER read_counter = nullptr;
    PDH_HCOUNTER write_counter = nullptr;
    // Use English counters so it works regardless of Windows display language.
    const auto s1 = PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec", 0, &read_counter);
    const auto s2 = PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec", 0, &write_counter);
    if (s1 == ERROR_SUCCESS && s2 == ERROR_SUCCESS) {
      PdhCollectQueryData(query);
      pdh_query_ = query;
      pdh_disk_read_ = read_counter;
      pdh_disk_write_ = write_counter;
      pdh_initialized_ = true;
    } else {
      PdhCloseQuery(query);
    }
  }
}

SystemMetricsCollector::~SystemMetricsCollector() {
  if (pdh_query_ != nullptr) {
    PdhCloseQuery(static_cast<PDH_HQUERY>(pdh_query_));
    pdh_query_ = nullptr;
  }
}

SystemSnapshot SystemMetricsCollector::sample() {
  SystemSnapshot snap;

  SYSTEM_INFO sys_info{};
  GetSystemInfo(&sys_info);
  snap.cpu_cores = std::max<std::uint32_t>(1, sys_info.dwNumberOfProcessors);
  snap.cpu_percent = sample_cpu_percent();

  MEMORYSTATUSEX mem{};
  mem.dwLength = sizeof(mem);
  if (GlobalMemoryStatusEx(&mem)) {
    snap.ram_total_bytes = mem.ullTotalPhys;
    snap.ram_used_bytes = mem.ullTotalPhys - mem.ullAvailPhys;
    if (snap.ram_total_bytes > 0) {
      snap.ram_percent = 100.0 * static_cast<double>(snap.ram_used_bytes) /
                         static_cast<double>(snap.ram_total_bytes);
    }
  }

  sample_disk_io(snap.disk_read_bytes_per_sec, snap.disk_write_bytes_per_sec);
  snap.volumes = query_fixed_volumes();
  sample_network(snap.net_rx_bytes_per_sec, snap.net_tx_bytes_per_sec);
  snap.uptime_seconds = GetTickCount64() / 1000;

  return snap;
}

double SystemMetricsCollector::sample_cpu_percent() {
  FILETIME idle_ft{}, kernel_ft{}, user_ft{};
  if (!GetSystemTimes(&idle_ft, &kernel_ft, &user_ft)) {
    return 0.0;
  }

  const std::uint64_t idle = filetime_to_u64(idle_ft);
  const std::uint64_t kernel = filetime_to_u64(kernel_ft);
  const std::uint64_t user = filetime_to_u64(user_ft);

  if (!has_prev_cpu_) {
    prev_idle_time_ = idle;
    prev_kernel_time_ = kernel;
    prev_user_time_ = user;
    has_prev_cpu_ = true;
    return 0.0;
  }

  const std::uint64_t d_idle = idle - prev_idle_time_;
  const std::uint64_t d_kernel = kernel - prev_kernel_time_;
  const std::uint64_t d_user = user - prev_user_time_;

  prev_idle_time_ = idle;
  prev_kernel_time_ = kernel;
  prev_user_time_ = user;

  // On Windows, kernel time includes idle time.
  const std::uint64_t total = d_kernel + d_user;
  if (total == 0 || d_idle > total) {
    return 0.0;
  }
  const double active = static_cast<double>(total - d_idle);
  return std::clamp(100.0 * active / static_cast<double>(total), 0.0, 100.0);
}

void SystemMetricsCollector::sample_disk_io(double& read_bps, double& write_bps) {
  read_bps = 0.0;
  write_bps = 0.0;
  if (!pdh_initialized_) {
    return;
  }

  auto query = static_cast<PDH_HQUERY>(pdh_query_);
  if (PdhCollectQueryData(query) != ERROR_SUCCESS) {
    return;
  }

  PDH_FMT_COUNTERVALUE val{};
  if (PdhGetFormattedCounterValue(static_cast<PDH_HCOUNTER>(pdh_disk_read_), PDH_FMT_DOUBLE, nullptr, &val) ==
      ERROR_SUCCESS) {
    read_bps = std::max(0.0, val.doubleValue);
  }
  if (PdhGetFormattedCounterValue(static_cast<PDH_HCOUNTER>(pdh_disk_write_), PDH_FMT_DOUBLE, nullptr, &val) ==
      ERROR_SUCCESS) {
    write_bps = std::max(0.0, val.doubleValue);
  }
}

void SystemMetricsCollector::sample_network(double& rx_bps, double& tx_bps) {
  rx_bps = 0.0;
  tx_bps = 0.0;

  PMIB_IF_TABLE2 table = nullptr;
  if (GetIfTable2(&table) != NO_ERROR || table == nullptr) {
    return;
  }

  std::uint64_t total_rx = 0;
  std::uint64_t total_tx = 0;
  for (ULONG i = 0; i < table->NumEntries; ++i) {
    const MIB_IF_ROW2& row = table->Table[i];
    if (row.OperStatus != IfOperStatusUp) {
      continue;
    }
    if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.Type == IF_TYPE_TUNNEL) {
      continue;
    }
    if (!row.InterfaceAndOperStatusFlags.HardwareInterface) {
      continue;
    }
    total_rx += row.InOctets;
    total_tx += row.OutOctets;
  }
  FreeMibTable(table);

  const auto now = std::chrono::steady_clock::now();
  if (!has_prev_net_) {
    prev_net_rx_ = total_rx;
    prev_net_tx_ = total_tx;
    prev_net_time_ = now;
    has_prev_net_ = true;
    return;
  }

  const double elapsed = std::chrono::duration<double>(now - prev_net_time_).count();
  if (elapsed > 0.0) {
    if (total_rx >= prev_net_rx_) {
      rx_bps = static_cast<double>(total_rx - prev_net_rx_) / elapsed;
    }
    if (total_tx >= prev_net_tx_) {
      tx_bps = static_cast<double>(total_tx - prev_net_tx_) / elapsed;
    }
  }

  prev_net_rx_ = total_rx;
  prev_net_tx_ = total_tx;
  prev_net_time_ = now;
}

}  // namespace jtop::core
