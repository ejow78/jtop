#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>

#include "core/process_list.hpp"
#include "core/system_metrics.hpp"
#include "ui/dashboard.hpp"

int main() {
  using namespace ftxui;
  using jtop::core::ProcessSortBy;

  jtop::core::SystemMetricsCollector sys_collector;
  jtop::core::ProcessListCollector proc_collector;

  jtop::ui::DashboardViewState state;
  state.system = sys_collector.sample();
  state.processes = proc_collector.sample();
  jtop::core::sort_processes(state.processes, state.sort_by, state.sort_desc);

  std::mutex state_mutex;
  std::atomic<bool> paused{false};
  std::atomic<int> interval_ms{1000};

  auto screen = ScreenInteractive::Fullscreen();

  std::jthread sampler([&](std::stop_token stop_token) {
    while (!stop_token.stop_requested()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(interval_ms.load()));
      if (stop_token.stop_requested()) {
        break;
      }
      if (!paused.load()) {
        auto next_sys = sys_collector.sample();
        auto next_procs = proc_collector.sample();
        {
          std::lock_guard lock(state_mutex);
          state.system = std::move(next_sys);
          jtop::core::sort_processes(next_procs, state.sort_by, state.sort_desc);
          state.processes = std::move(next_procs);
          if (!state.processes.empty() && state.selected_index >= state.processes.size()) {
            state.selected_index = state.processes.size() - 1;
          }
        }
        screen.PostEvent(Event::Custom);
      }
    }
  });

  auto renderer = Renderer([&] {
    jtop::ui::DashboardViewState copy;
    {
      std::lock_guard lock(state_mutex);
      copy = state;
    }
    copy.paused = paused.load();
    copy.interval_ms = interval_ms.load();
    return jtop::ui::render_dashboard(copy);
  });

  auto apply_sort = [&](ProcessSortBy col) {
    std::lock_guard lock(state_mutex);
    if (state.sort_by == col) {
      state.sort_desc = !state.sort_desc;
    } else {
      state.sort_by = col;
      state.sort_desc = (col != ProcessSortBy::Name && col != ProcessSortBy::Pid);
    }
    jtop::core::sort_processes(state.processes, state.sort_by, state.sort_desc);
    state.selected_index = 0;
  };

  auto app = CatchEvent(renderer, [&](Event event) {
    if (event == Event::Character('q') || event == Event::Escape) {
      screen.Exit();
      return true;
    }
    if (event == Event::Character(' ')) {
      paused.store(!paused.load());
      screen.PostEvent(Event::Custom);
      return true;
    }
    if (event == Event::Character('+') || event == Event::Character('=')) {
      interval_ms.store(std::min(5000, interval_ms.load() + 250));
      screen.PostEvent(Event::Custom);
      return true;
    }
    if (event == Event::Character('-')) {
      interval_ms.store(std::max(250, interval_ms.load() - 250));
      screen.PostEvent(Event::Custom);
      return true;
    }

    // Navigation
    if (event == Event::ArrowUp || event == Event::Character('k')) {
      std::lock_guard lock(state_mutex);
      if (state.selected_index > 0) {
        --state.selected_index;
      }
      return true;
    }
    if (event == Event::ArrowDown || event == Event::Character('j')) {
      std::lock_guard lock(state_mutex);
      if (!state.processes.empty() && state.selected_index + 1 < state.processes.size()) {
        ++state.selected_index;
      }
      return true;
    }
    if (event == Event::PageUp) {
      std::lock_guard lock(state_mutex);
      state.selected_index = state.selected_index > 10 ? state.selected_index - 10 : 0;
      return true;
    }
    if (event == Event::PageDown) {
      std::lock_guard lock(state_mutex);
      if (!state.processes.empty()) {
        state.selected_index = std::min(state.processes.size() - 1, state.selected_index + 10);
      }
      return true;
    }
    if (event == Event::Home) {
      std::lock_guard lock(state_mutex);
      state.selected_index = 0;
      return true;
    }
    if (event == Event::End) {
      std::lock_guard lock(state_mutex);
      if (!state.processes.empty()) {
        state.selected_index = state.processes.size() - 1;
      }
      return true;
    }

    // Sorting
    if (event == Event::Character('c')) {
      apply_sort(ProcessSortBy::Cpu);
      return true;
    }
    if (event == Event::Character('m')) {
      apply_sort(ProcessSortBy::Memory);
      return true;
    }
    if (event == Event::Character('d')) {
      apply_sort(ProcessSortBy::DiskIo);
      return true;
    }
    if (event == Event::Character('p')) {
      apply_sort(ProcessSortBy::Pid);
      return true;
    }
    if (event == Event::Character('n')) {
      apply_sort(ProcessSortBy::Name);
      return true;
    }
    if (event == Event::Character('r')) {
      std::lock_guard lock(state_mutex);
      state.sort_desc = !state.sort_desc;
      jtop::core::sort_processes(state.processes, state.sort_by, state.sort_desc);
      return true;
    }

    return false;
  });

  screen.Loop(app);
  sampler.request_stop();
  return 0;
}
