#pragma once

#include <gtk/gtk.h>

#include <cstdio>
#include <string>

namespace gameslauncher {

// Opt-in controller navigation diagnostics. Disabled unless the environment
// sets LGL_CONTROLLER_DEBUG=1 when the process starts.
struct NavigationDebugConfig {
  bool enabled = false;
  // Empty writes to stderr. Otherwise lines are appended to this file, which
  // is created with mode 0600.
  std::string path;
};

[[nodiscard]] NavigationDebugConfig navigation_debug_config_from_environment();

// One-line widget summary: GType name, CSS classes, label and state flags.
[[nodiscard]] std::string describe_widget(GtkWidget* widget);

// One-line geometry summary, used for candidate and previous positions.
[[nodiscard]] std::string describe_rect(double x, double y, double width,
                                        double height);

// Single writer for the debug channel. Every line is prefixed with [lgl-nav]
// and flushed immediately so a live session can be tailed.
class NavigationDebugLog {
public:
  NavigationDebugLog() = default;
  explicit NavigationDebugLog(const NavigationDebugConfig& config);
  ~NavigationDebugLog();

  NavigationDebugLog(const NavigationDebugLog&) = delete;
  NavigationDebugLog& operator=(const NavigationDebugLog&) = delete;

  [[nodiscard]] bool enabled() const { return m_enabled; }
  // Returns false and writes nothing while diagnostics are disabled.
  bool write(const std::string& line) const;

private:
  bool m_enabled = false;
  std::FILE* m_file = nullptr;
};

} // namespace gameslauncher
