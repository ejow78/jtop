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
  Elements header_items = {
      text(" jtop ") | bold | color(Color::Cyan),
  };
  if (state.paused) {
    header_items.push_back(text(" PAUSED ") | bold | bgcolor(Color::Yellow) | color(Color::Black));
  }
  header_items.push_back(filler());
  header_items.push_back(text(std::format("Cores: {}  ", snap.cpu_cores)));
  header_items.push_back(text(std::format("Uptime: {} ", core::format_uptime(snap.uptime_seconds))));

  auto header = hbox(std::move(header_items));

  // Left panel: CPU, Memory & GPU
  Elements compute_lines = {
      text(" Compute & Memory ") | bold | color(Color::Cyan),
      separator(),
      render_meter_row("CPU", snap.cpu_percent, std::format("({} logical cores)", snap.cpu_cores)),
      render_meter_row(
          "RAM",
          snap.ram_percent,
          std::format("{} / {}", core::format_bytes(snap.ram_used_bytes), core::format_bytes(snap.ram_total_bytes))),
  };
  if (snap.gpu_available) {
    compute_lines.push_back(render_meter_row("GPU", snap.gpu_percent, "(" + snap.gpu_name + ")"));
    compute_lines.push_back(render_meter_row(
        "VRAM",
        snap.vram_percent,
        std::format("{} / {}", core::format_bytes(snap.vram_used_bytes), core::format_bytes(snap.vram_total_bytes))));
  }
  auto cpu_ram_panel = vbox(std::move(compute_lines)) | border | flex;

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

  const bool show_filter_bar = state.filter_mode || !state.filter_query.empty();
  const int term_rows = Terminal::Size().dimy;
  const int top_rows = std::max(2 + (snap.gpu_available ? 2 : 0), 3 + static_cast<int>(snap.volumes.size()));
  // header(1) + top_panel_chrome(4) + proc_panel_chrome(6) + footer(1) + safety(1) = 13
  const int overhead_rows = 13 + top_rows + (show_filter_bar ? 2 : 0) +
                            (state.status_message.empty() ? 0 : 1);
  const std::size_t visible_rows = static_cast<std::size_t>(std::max(3, term_rows - overhead_rows));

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
      row = row | bgcolor(Color::Blue) | color(Color::White) | bold | focus;
    }
    rows.push_back(row);
  }

  if (rows.empty()) {
    rows.push_back(text(state.filter_query.empty() ? "No processes found." : "No matching processes.") | dim | center);
  }

  Elements proc_box_children;
  proc_box_children.push_back(hbox({
      text(std::format(" Processes ({}) ", total_procs)) | bold | color(Color::Cyan),
      filler(),
      text(total_procs > 0 ? std::format(" {}/{} ", selected + 1, total_procs) : "") | dim,
  }));
  proc_box_children.push_back(separator());

  if (show_filter_bar) {
    auto cursor = state.filter_mode ? text("_") | blink | bold | color(Color::Cyan) : text("");
    auto hint = state.filter_mode ? text("  [Enter] Apply  [Esc] Clear") | dim
                                  : text("  [/] Edit  [Esc] Clear") | dim;
    proc_box_children.push_back(hbox({
        text(" Filter: ") | bold | color(Color::Yellow),
        text(state.filter_query),
        cursor,
        filler(),
        hint,
    }));
    proc_box_children.push_back(separator());
  }

  proc_box_children.push_back(table_header);
  proc_box_children.push_back(separator());
  proc_box_children.push_back(vbox(std::move(rows)) | yframe | flex);

  auto process_panel = vbox(std::move(proc_box_children)) | border | flex;

  // Footer
  auto footer = hbox({
      text(" [↑/↓] ") | bold, text("Select  ") | dim,
      text(" [/] ") | bold, text("Filter  ") | dim,
      text(" [x/Del] ") | bold, text("Kill  ") | dim,
      text(" [c/m/d/p/n] ") | bold, text("Sort  ") | dim,
      text(" [r] ") | bold, text("Rev  ") | dim,
      text(" [Space] ") | bold, text("Pause  ") | dim,
      text(" [+/-] ") | bold, text("Rate  ") | dim,
      text(" [q] ") | bold, text("Quit") | dim,
  });

  Elements root_children = {
      header,
      hbox({cpu_ram_panel, io_net_panel}),
      process_panel,
  };

  if (!state.status_message.empty()) {
    auto msg_color = state.status_is_error ? Color::Red : Color::Green;
    root_children.push_back(text(" " + state.status_message) | bold | color(msg_color));
  }
  root_children.push_back(footer);

  auto base = vbox(std::move(root_children));

  if (!state.confirm_kill_open) {
    return base;
  }

  auto modal = vbox({
                   text(" Confirm Terminate ") | bold | color(Color::Red) | center,
                   separator(),
                   text(std::format(" Terminate \"{}\" (PID {})? ", state.kill_target_name, state.kill_target_pid)) |
                       center,
                   text(" Unsaved data in this process will be lost. ") | dim | center,
                   separator(),
                   hbox({
                       text(" [y / Enter] Terminate ") | bold | bgcolor(Color::Red) | color(Color::White),
                       text("   "),
                       text(" [n / Esc] Cancel ") | bold | bgcolor(Color::GrayDark) | color(Color::White),
                   }) | center,
               }) |
               border | clear_under | center;

  return dbox({base, modal});
}

}  // namespace jtop::ui
