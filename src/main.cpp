#include <ftxui/component/component.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

int main() {
  using namespace ftxui;

  auto screen = ScreenInteractive::Fullscreen();

  auto renderer = Renderer([&] {
    return vbox({
               hbox({
                   text(" jtop ") | bold | color(Color::Cyan),
                   text("v0.1.0 — Windows Process & System Monitor") | dim,
               }),
               separator(),
               text("Presiona 'q' para salir...") | center | flex,
           }) |
           border;
  });

  auto component = CatchEvent(renderer, [&](Event event) {
    if (event == Event::Character('q') || event == Event::Escape) {
      screen.Exit();
      return true;
    }
    return false;
  });

  screen.Loop(component);
  return 0;
}
