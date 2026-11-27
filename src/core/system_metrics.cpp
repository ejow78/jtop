#include "core/system_metrics.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <dxgi1_4.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <array>
#include <unordered_map>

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
      PDH_HCOUNTER gpu_counter = nullptr;
      if (PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &gpu_counter) == ERROR_SUCCESS) {
        pdh_gpu_util_ = gpu_counter;
      }
      PdhCollectQueryData(query);
      pdh_query_ = query;
      pdh_disk_read_ = read_counter;
      pdh_disk_write_ = write_counter;
      pdh_initialized_ = true;
    } else {
      PdhCloseQuery(query);
    }
  }

  // Pick the hardware DXGI adapter with the largest dedicated VRAM.
  IDXGIFactory4* factory = nullptr;
  if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory4), reinterpret_cast<void**>(&factory))) && factory) {
    IDXGIAdapter1* best_adapter = nullptr;
    std::uint64_t best_vram = 0;
    std::string best_name;

    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
      DXGI_ADAPTER_DESC1 desc{};
      if (SUCCEEDED(adapter->GetDesc1(&desc)) && (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0) {
        const std::uint64_t vram = static_cast<std::uint64_t>(desc.DedicatedVideoMemory);
        if (!best_adapter || vram > best_vram) {
          if (best_adapter) {
            best_adapter->Release();
          }
          best_adapter = adapter;
          best_vram = vram;
          best_name = wide_to_utf8(desc.Description);
          continue;
        }
      }
      adapter->Release();
    }

    if (best_adapter) {
      IDXGIAdapter3* adapter3 = nullptr;
      if (SUCCEEDED(best_adapter->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&adapter3))) &&
          adapter3) {
        dxgi_adapter_ = adapter3;
        gpu_name_ = std::move(best_name);
        gpu_dedicated_vram_ = best_vram;
      }
      best_adapter->Release();
    }
    factory->Release();
  }
}

SystemMetricsCollector::~SystemMetricsCollector() {
  if (dxgi_adapter_ != nullptr) {
    static_cast<IDXGIAdapter3*>(dxgi_adapter_)->Release();
    dxgi_adapter_ = nullptr;
  }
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
  sample_gpu(snap);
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

void SystemMetricsCollector::sample_gpu(SystemSnapshot& snap) {
  if (dxgi_adapter_ == nullptr && pdh_gpu_util_ == nullptr) {
    return;
  }

  snap.gpu_available = true;
  snap.gpu_name = gpu_name_.empty() ? "GPU" : gpu_name_;

  if (dxgi_adapter_ != nullptr) {
    DXGI_QUERY_VIDEO_MEMORY_INFO mem_info{};
    auto* adapter3 = static_cast<IDXGIAdapter3*>(dxgi_adapter_);
    if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &mem_info))) {
      snap.vram_used_bytes = mem_info.CurrentUsage;
      snap.vram_total_bytes = gpu_dedicated_vram_ > 0 ? gpu_dedicated_vram_ : mem_info.Budget;
      if (snap.vram_total_bytes > 0) {
        snap.vram_percent = std::clamp(
            100.0 * static_cast<double>(snap.vram_used_bytes) / static_cast<double>(snap.vram_total_bytes),
            0.0,
            100.0);
      }
    }
  }

  if (pdh_gpu_util_ != nullptr) {
    auto counter = static_cast<PDH_HCOUNTER>(pdh_gpu_util_);
    DWORD buf_size = 0;
    DWORD item_count = 0;
    const PDH_STATUS status = PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &buf_size, &item_count, nullptr);
    if (status == static_cast<PDH_STATUS>(PDH_MORE_DATA) && buf_size > 0) {
      std::vector<std::uint8_t> buffer(buf_size);
      auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
      if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &buf_size, &item_count, items) == ERROR_SUCCESS) {
        std::unordered_map<std::wstring, double> by_engine;
        for (DWORD i = 0; i < item_count; ++i) {
          if (items[i].FmtValue.CStatus != ERROR_SUCCESS || !items[i].szName) {
            continue;
          }
          const std::wstring name(items[i].szName);
          const auto pos = name.rfind(L"engtype_");
          const std::wstring key = (pos != std::wstring::npos) ? name.substr(pos) : L"default";
          by_engine[key] += std::max(0.0, items[i].FmtValue.doubleValue);
        }
        double max_util = 0.0;
        for (const auto& [_, util] : by_engine) {
          max_util = std::max(max_util, util);
        }
        snap.gpu_percent = std::clamp(max_util, 0.0, 100.0);
      }
    }
  }
}

}  // namespace jtop::core
