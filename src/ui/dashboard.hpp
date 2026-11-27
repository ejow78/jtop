#pragma once

#include <ftxui/dom/elements.hpp>

#include "core/system_metrics.hpp"

namespace jtop::ui {

/// Renders the full jtop TUI layout for a given system metrics snapshot.
ftxui::Element render_dashboard(const jtop::core::SystemSnapshot& snap, bool paused, int interval_ms);

}  // namespace jtop::ui
