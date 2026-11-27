#pragma once

#include <cstddef>
#include <vector>

#include <ftxui/dom/elements.hpp>

#include "core/process_list.hpp"
#include "core/system_metrics.hpp"

namespace jtop::ui {

struct DashboardViewState {
  jtop::core::SystemSnapshot system;
  std::vector<jtop::core::ProcessInfo> processes;
  jtop::core::ProcessSortBy sort_by = jtop::core::ProcessSortBy::Cpu;
  bool sort_desc = true;
  std::size_t selected_index = 0;
  bool paused = false;
  int interval_ms = 1000;
};

/// Renders the full jtop TUI layout for the current dashboard state.
ftxui::Element render_dashboard(const DashboardViewState& state);

}  // namespace jtop::ui
