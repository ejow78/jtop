#include "ui/dashboard.hpp"

#include <algorithm>
#include <format>

#include <ftxui/screen/terminal.hpp>

#include "core/format.hpp"

namespace jtop::ui {

namespace {

ftxui::Color usage_color(double percent) {
  if (percent >= 85.0) {
    return ftxui::Color::Red;
  }
  if (percent >= 60.0) {
    return ftxui::Color::Yellow;
  }
  return ftxui::Color::Green;
}

ftxui::Element render_meter_row(const std::string& label, double percent, const std::string& detail) {
  using namespace ftxui;
  const float ratio = static_cast<float>(std::clamp(percent, 0.0, 100.0) / 100.0);
  return hbox({
      text(label) | bold | size(WIDTH, EQUAL, 6),
      gauge(ratio) | color(usage_color(percent)) | flex,
      text(std::format(" {:5.1f}% ", percent)) | bold,
      text(detail) | dim,
  });
}

ftxui::Element render_col_header(const std::string& title,
                                 jtop::core::ProcessSortBy col,
                                 jtop::core::ProcessSortBy active,
                                 bool desc,
                                 int width,
                                 bool flex_col = false) {
  using namespace ftxui;
  std::string label = title;
  if (col == active) {
    label += desc ? " ▼" : " ▲";
  }
  auto elem = text(label) | bold;
  if (col == active) {
    elem = elem | color(Color::Cyan);
  } else {
    elem = elem | dim;
  }
  if (flex_col) {
    return elem | flex;
  }
  return elem | size(WIDTH, EQUAL, width);
}

}  // namespace

ftxui::Element render_dashboard(const DashboardViewState& state) {
  using namespace ftxui;
  const auto& snap = state.system;

  // Header
  auto status_badge = state.paused
                          ? text(" PAUSED ") | bold | bgcolor(Color::Yellow) | color(Color::Black)
                          : text(" LIVE ") | bold | bgcolor(Color::Green) | color(Color::Black);

  auto header = hbox({
      text(" jtop ") | bold | color(Color::Cyan),
      text("v0.2.0 ") | dim,
      status_badge,
      filler(),
      text(std::format("Cores: {}  ", snap.cpu_cores)),
      text(std::format("Uptime: {}  ", core::format_uptime(snap.uptime_seconds))),
      text(std::format("Refresh: {}ms ", state.interval_ms)) | dim,
  });

  // Left panel: CPU & Memory
  auto cpu_ram_panel = vbox({
      text(" Compute & Memory ") | bold | color(Color::Cyan),
      separator(),
      render_meter_row("CPU", snap.cpu_percent, std::format("({} logical cores)", snap.cpu_cores)),
      render_meter_row(
          "RAM",
          snap.ram_percent,
          std::format("{} / {}", core::format_bytes(snap.ram_used_bytes), core::format_bytes(snap.ram_total_bytes))),
  }) | border | flex;

  // Right panel: Disk I/O & Network
  Elements disk_lines;
  disk_lines.push_back(hbox({
      text("Disk I/O  ") | bold,
      text("R: ") | dim,
      text(core::format_rate(snap.disk_read_bytes_per_sec)) | color(Color::Green) | size(WIDTH, EQUAL, 12),
      text("W: ") | dim,
      text(core::format_rate(snap.disk_write_bytes_per_sec)) | color(Color::Magenta),
  }));

  disk_lines.push_back(hbox({
      text("Network   ") | bold,
      text("RX: ") | dim,
      text(core::format_rate(snap.net_rx_bytes_per_sec)) | color(Color::Cyan) | size(WIDTH, EQUAL, 11),
      text("TX: ") | dim,
      text(core::format_rate(snap.net_tx_bytes_per_sec)) | color(Color::Yellow),
  }));

  if (!snap.volumes.empty()) {
    disk_lines.push_back(separator());
    for (const auto& vol : snap.volumes) {
      disk_lines.push_back(render_meter_row(
          vol.mount_point,
          vol.used_percent(),
          std::format("{} / {}", core::format_bytes(vol.used_bytes()), core::format_bytes(vol.total_bytes))));
    }
  }

  auto io_net_panel = vbox({
      text(" Disk & Network ") | bold | color(Color::Cyan),
      separator(),
      vbox(std::move(disk_lines)),
  }) | border | flex;

  // Process table
  using core::ProcessSortBy;
  auto table_header = hbox({
      render_col_header("PID", ProcessSortBy::Pid, state.sort_by, state.sort_desc, 8),
      render_col_header("NAME", ProcessSortBy::Name, state.sort_by, state.sort_desc, 0, true),
      render_col_header("CPU %", ProcessSortBy::Cpu, state.sort_by, state.sort_desc, 9),
      render_col_header("MEM", ProcessSortBy::Memory, state.sort_by, state.sort_desc, 12),
      render_col_header("DISK I/O", ProcessSortBy::DiskIo, state.sort_by, state.sort_desc, 13),
      text("THR") | bold | dim | size(WIDTH, EQUAL, 6),
  });

  const int term_rows = Terminal::Size().dimy;
  const int overhead_rows = 12 + static_cast<int>(snap.volumes.size());
  const std::size_t visible_rows = static_cast<std::size_t>(std::max(5, term_rows - overhead_rows));

  const std::size_t total_procs = state.processes.size();
  const std::size_t selected = total_procs > 0 ? std::min(state.selected_index, total_procs - 1) : 0;

  std::size_t start_idx = 0;
  if (selected >= visible_rows) {
    start_idx = selected - visible_rows + 1;
  }
  const std::size_t end_idx = std::min(total_procs, start_idx + visible_rows);

  Elements rows;
  rows.reserve(end_idx - start_idx);
  for (std::size_t i = start_idx; i < end_idx; ++i) {
    const auto& proc = state.processes[i];
    auto cpu_elem = text(std::format("{:6.1f}%", proc.cpu_percent)) | size(WIDTH, EQUAL, 9);
    if (proc.cpu_percent >= 50.0) {
      cpu_elem = cpu_elem | color(Color::Red);
    } else if (proc.cpu_percent >= 15.0) {
      cpu_elem = cpu_elem | color(Color::Yellow);
    }

    auto row = hbox({
        text(std::format("{:<7}", proc.pid)) | size(WIDTH, EQUAL, 8),
        text(proc.name) | flex,
        cpu_elem,
        text(core::format_bytes(proc.memory_bytes)) | size(WIDTH, EQUAL, 12),
        text(core::format_rate(proc.disk_io_bytes_per_sec)) | size(WIDTH, EQUAL, 13),
        text(std::format("{:>4}", proc.threads)) | size(WIDTH, EQUAL, 6),
    });

    if (i == selected) {
      row = row | bgcolor(Color::Blue) | color(Color::White) | bold;
    }
    rows.push_back(row);
  }

  if (rows.empty()) {
    rows.push_back(text("No processes found.") | dim | center);
  }

  auto process_panel = vbox({
      hbox({
          text(std::format(" Processes ({}) ", total_procs)) | bold | color(Color::Cyan),
          filler(),
          text(total_procs > 0 ? std::format(" {}/{} ", selected + 1, total_procs) : "") | dim,
      }),
      separator(),
      table_header,
      separator(),
      vbox(std::move(rows)) | flex,
  }) | border | flex;

  // Footer
  auto footer = hbox({
      text(" [↑/↓] ") | bold, text("Select  ") | dim,
      text(" [c/m/d/p/n] ") | bold, text("Sort  ") | dim,
      text(" [r] ") | bold, text("Reverse  ") | dim,
      text(" [Space] ") | bold, text("Pause  ") | dim,
      text(" [+/-] ") | bold, text("Interval  ") | dim,
      text(" [q] ") | bold, text("Quit") | dim,
  });

  return vbox({
      header,
      hbox({cpu_ram_panel, io_net_panel}),
      process_panel,
      footer,
  });
}

}  // namespace jtop::ui
