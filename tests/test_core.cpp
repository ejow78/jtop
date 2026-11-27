#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "core/format.hpp"
#include "core/process_list.hpp"

namespace {

int g_failures = 0;

void expect_eq(const std::string& actual, const std::string& expected, const char* expr) {
  if (actual != expected) {
    std::cerr << "[FAIL] " << expr << ": expected \"" << expected << "\", got \"" << actual << "\"\n";
    ++g_failures;
  }
}

void expect_true(bool cond, const char* expr) {
  if (!cond) {
    std::cerr << "[FAIL] " << expr << " was false\n";
    ++g_failures;
  }
}

void test_formatters() {
  using jtop::core::format_bytes;
  using jtop::core::format_rate;
  using jtop::core::format_uptime;

  expect_eq(format_bytes(0), "0 B", "format_bytes(0)");
  expect_eq(format_bytes(512), "512 B", "format_bytes(512)");
  expect_eq(format_bytes(1024), "1.00 KiB", "format_bytes(1024)");
  expect_eq(format_bytes(1024ULL * 1024 * 1024 * 2), "2.00 GiB", "format_bytes(2 GiB)");

  expect_eq(format_rate(0.0), "0 B/s", "format_rate(0)");
  expect_eq(format_rate(-5.0), "0 B/s", "format_rate(-5)");
  expect_eq(format_rate(1024.0 * 150.0), "150.0 KB/s", "format_rate(150 KB/s)");

  expect_eq(format_uptime(0), "00:00:00", "format_uptime(0)");
  expect_eq(format_uptime(3661), "01:01:01", "format_uptime(3661)");
  expect_eq(format_uptime(90061), "1d 01:01:01", "format_uptime(90061)");
}

void test_sort_and_filter() {
  using jtop::core::ProcessInfo;
  using jtop::core::ProcessSortBy;
  using jtop::core::filter_processes;
  using jtop::core::sort_processes;

  std::vector<ProcessInfo> procs = {
      {.pid = 300, .name = "chrome.exe", .threads = 12, .cpu_percent = 12.5, .memory_bytes = 500, .disk_io_bytes_per_sec = 10.0},
      {.pid = 100, .name = "Code.exe", .threads = 8, .cpu_percent = 35.0, .memory_bytes = 900, .disk_io_bytes_per_sec = 50.0},
      {.pid = 200, .name = "explorer.exe", .threads = 20, .cpu_percent = 2.0, .memory_bytes = 200, .disk_io_bytes_per_sec = 5.0},
  };

  sort_processes(procs, ProcessSortBy::Cpu, true);
  expect_true(procs[0].pid == 100 && procs[1].pid == 300 && procs[2].pid == 200, "sort by CPU desc");

  sort_processes(procs, ProcessSortBy::Memory, false);
  expect_true(procs[0].pid == 200 && procs[1].pid == 300 && procs[2].pid == 100, "sort by Memory asc");

  sort_processes(procs, ProcessSortBy::Name, false);
  expect_true(procs[0].name == "chrome.exe" && procs[1].name == "Code.exe" && procs[2].name == "explorer.exe",
              "sort by Name case-insensitive asc");

  sort_processes(procs, ProcessSortBy::DiskIo, true);
  expect_true(procs[0].pid == 100 && procs[2].pid == 200, "sort by DiskIo desc");

  const auto by_name = filter_processes(procs, "CODE");
  expect_true(by_name.size() == 1 && by_name[0].pid == 100, "filter case-insensitive by name");

  const auto by_pid = filter_processes(procs, "200");
  expect_true(by_pid.size() == 1 && by_pid[0].name == "explorer.exe", "filter by PID substring");

  const auto all = filter_processes(procs, "");
  expect_true(all.size() == 3, "empty filter returns all");
}

}  // namespace

int main() {
  test_formatters();
  test_sort_and_filter();

  if (g_failures > 0) {
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return EXIT_FAILURE;
  }
  std::cout << "All jtop core tests passed.\n";
  return EXIT_SUCCESS;
}
