#include "core/process_list.hpp"

#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cctype>
#include <format>

namespace jtop::core {

namespace {

std::string to_lower_ascii(std::string_view s) {
  std::string out(s);
  for (char& ch : out) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return out;
}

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

bool iequals_less(const std::string& a, const std::string& b) {
  const std::size_t len = std::min(a.size(), b.size());
  for (std::size_t i = 0; i < len; ++i) {
    const auto ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
    const auto cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
    if (ca != cb) {
      return ca < cb;
    }
  }
  return a.size() < b.size();
}

}  // namespace

ProcessListCollector::ProcessListCollector() {
  SYSTEM_INFO sys_info{};
  GetSystemInfo(&sys_info);
  cpu_cores_ = std::max<std::uint32_t>(1, sys_info.dwNumberOfProcessors);
}

std::vector<ProcessInfo> ProcessListCollector::sample() {
  std::vector<ProcessInfo> result;

  HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE) {
    return result;
  }

  const auto now = std::chrono::steady_clock::now();
  const double elapsed_sec =
      has_prev_ ? std::chrono::duration<double>(now - prev_time_).count() : 0.0;

  std::unordered_map<std::uint32_t, PrevSample> next_samples;

  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  if (Process32FirstW(snapshot, &entry)) {
    do {
      const std::uint32_t pid = entry.th32ProcessID;
      if (pid == 0) {
        continue;  // Skip System Idle Process
      }

      ProcessInfo info;
      info.pid = pid;
      info.name = wide_to_utf8(entry.szExeFile);
      info.threads = entry.cntThreads;

      HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
      if (!proc) {
        proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
      }

      if (proc) {
        PROCESS_MEMORY_COUNTERS_EX pmc{};
        if (GetProcessMemoryInfo(proc, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
          info.memory_bytes = pmc.WorkingSetSize;
        }

        PrevSample curr_sample{};
        FILETIME create_ft{}, exit_ft{}, kernel_ft{}, user_ft{};
        if (GetProcessTimes(proc, &create_ft, &exit_ft, &kernel_ft, &user_ft)) {
          curr_sample.cpu_time_100ns = filetime_to_u64(kernel_ft) + filetime_to_u64(user_ft);
        }

        IO_COUNTERS io{};
        if (GetProcessIoCounters(proc, &io)) {
          curr_sample.io_bytes = io.ReadTransferCount + io.WriteTransferCount;
          curr_sample.has_io = true;
        }

        if (has_prev_ && elapsed_sec > 0.0) {
          if (auto it = prev_samples_.find(pid); it != prev_samples_.end()) {
            const auto& prev = it->second;
            if (curr_sample.cpu_time_100ns >= prev.cpu_time_100ns) {
              // 100ns ticks -> seconds = * 1e-7
              const double cpu_sec =
                  static_cast<double>(curr_sample.cpu_time_100ns - prev.cpu_time_100ns) * 1e-7;
              info.cpu_percent = std::clamp(
                  100.0 * cpu_sec / (elapsed_sec * static_cast<double>(cpu_cores_)), 0.0, 100.0);
            }
            if (curr_sample.has_io && prev.has_io && curr_sample.io_bytes >= prev.io_bytes) {
              info.disk_io_bytes_per_sec =
                  static_cast<double>(curr_sample.io_bytes - prev.io_bytes) / elapsed_sec;
            }
          }
        }

        next_samples.emplace(pid, curr_sample);
        CloseHandle(proc);
      }

      result.push_back(std::move(info));
    } while (Process32NextW(snapshot, &entry));
  }

  CloseHandle(snapshot);

  prev_samples_ = std::move(next_samples);
  prev_time_ = now;
  has_prev_ = true;

  return result;
}

void sort_processes(std::vector<ProcessInfo>& processes, ProcessSortBy sort_by, bool descending) {
  std::sort(processes.begin(), processes.end(), [&](const ProcessInfo& a, const ProcessInfo& b) {
    bool less = false;
    switch (sort_by) {
      case ProcessSortBy::Cpu:
        less = a.cpu_percent < b.cpu_percent;
        break;
      case ProcessSortBy::Memory:
        less = a.memory_bytes < b.memory_bytes;
        break;
      case ProcessSortBy::DiskIo:
        less = a.disk_io_bytes_per_sec < b.disk_io_bytes_per_sec;
        break;
      case ProcessSortBy::Pid:
        less = a.pid < b.pid;
        break;
      case ProcessSortBy::Name:
        less = iequals_less(a.name, b.name);
        break;
    }
    if (descending) {
      // Tie-break by PID ascending for stable visual order
      if (less) {
        return false;
      }
      // Check if equal
      bool greater = false;
      switch (sort_by) {
        case ProcessSortBy::Cpu:
          greater = b.cpu_percent < a.cpu_percent;
          break;
        case ProcessSortBy::Memory:
          greater = b.memory_bytes < a.memory_bytes;
          break;
        case ProcessSortBy::DiskIo:
          greater = b.disk_io_bytes_per_sec < a.disk_io_bytes_per_sec;
          break;
        case ProcessSortBy::Pid:
          greater = b.pid < a.pid;
          break;
        case ProcessSortBy::Name:
          greater = iequals_less(b.name, a.name);
          break;
      }
      return greater ? true : (a.pid < b.pid);
    }
    return less;
  });
}

std::vector<ProcessInfo> filter_processes(const std::vector<ProcessInfo>& processes, const std::string& query) {
  if (query.empty()) {
    return processes;
  }
  const std::string needle = to_lower_ascii(query);
  std::vector<ProcessInfo> out;
  out.reserve(processes.size());
  for (const auto& proc : processes) {
    const std::string name_lower = to_lower_ascii(proc.name);
    const std::string pid_str = std::to_string(proc.pid);
    if (name_lower.find(needle) != std::string::npos || pid_str.find(needle) != std::string::npos) {
      out.push_back(proc);
    }
  }
  return out;
}

KillResult terminate_process(std::uint32_t pid, const std::string& name) {
  HANDLE proc = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
  if (!proc) {
    const DWORD err = GetLastError();
    if (err == ERROR_ACCESS_DENIED) {
      return {false, std::format("Access denied terminating {} (PID {}). Try running as Administrator.", name, pid)};
    }
    if (err == ERROR_INVALID_PARAMETER) {
      return {false, std::format("Process {} (PID {}) no longer exists.", name, pid)};
    }
    return {false, std::format("Failed to open {} (PID {}): error {}", name, pid, err)};
  }

  const BOOL ok = TerminateProcess(proc, 1);
  const DWORD err = ok ? 0 : GetLastError();
  CloseHandle(proc);

  if (!ok) {
    return {false, std::format("Failed to terminate {} (PID {}): error {}", name, pid, err)};
  }
  return {true, std::format("Terminated {} (PID {}).", name, pid)};
}

}  // namespace jtop::core
