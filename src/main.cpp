#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>

#include "core/system_metrics.hpp"
#include "ui/dashboard.hpp"

int main() {
  using namespace ftxui;

  jtop::core::SystemMetricsCollector collector;
  jtop::core::SystemSnapshot snapshot = collector.sample();
  std::mutex snapshot_mutex;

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
        auto next = collector.sample();
        {
          std::lock_guard lock(snapshot_mutex);
          snapshot = std::move(next);
        }
        screen.PostEvent(Event::Custom);
      }
    }
  });

  auto renderer = Renderer([&] {
    jtop::core::SystemSnapshot copy;
    {
      std::lock_guard lock(snapshot_mutex);
      copy = snapshot;
    }
    return jtop::ui::render_dashboard(copy, paused.load(), interval_ms.load());
  });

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
      const int cur = interval_ms.load();
      interval_ms.store(std::min(5000, cur + 250));
      screen.PostEvent(Event::Custom);
      return true;
    }
    if (event == Event::Character('-')) {
      const int cur = interval_ms.load();
      interval_ms.store(std::max(250, cur - 250));
      screen.PostEvent(Event::Custom);
      return true;
    }
    return false;
  });

  screen.Loop(app);
  sampler.request_stop();
  return 0;
}
