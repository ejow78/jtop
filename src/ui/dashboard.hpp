#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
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

  std::string filter_query;
  bool filter_mode = false;

  bool confirm_kill_open = false;
  std::uint32_t kill_target_pid = 0;
  std::string kill_target_name;

  std::string status_message;
  bool status_is_error = false;
};

/// Renders the full jtop TUI layout for the current dashboard state.
ftxui::Element render_dashboard(const DashboardViewState& state);

}  // namespace jtop::ui
