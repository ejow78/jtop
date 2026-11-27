#include "ui/dashboard.hpp"

#include <algorithm>
#include <format>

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

}  // namespace

ftxui::Element render_dashboard(const jtop::core::SystemSnapshot& snap, bool paused, int interval_ms) {
  using namespace ftxui;

  // Header
  auto status_badge = paused ? text(" PAUSED ") | bold | bgcolor(Color::Yellow) | color(Color::Black)
                             : text(" LIVE ") | bold | bgcolor(Color::Green) | color(Color::Black);

  auto header = hbox({
      text(" jtop ") | bold | color(Color::Cyan),
      text("v0.1.0 ") | dim,
      status_badge,
      filler(),
      text(std::format("Cores: {}  ", snap.cpu_cores)),
      text(std::format("Uptime: {}  ", core::format_uptime(snap.uptime_seconds))),
      text(std::format("Refresh: {}ms ", interval_ms)) | dim,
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

  // Process table placeholder (Phase 2)
  auto process_panel = vbox({
      text(" Processes ") | bold | color(Color::Cyan),
      separator(),
      text("Process table coming in Phase 2...") | dim | center | flex,
  }) | border | flex;

  // Footer
  auto footer = hbox({
      text(" [Space] ") | bold, text("Pause/Resume  ") | dim,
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
