#include "ui/navigation_debug.h"

#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

namespace gameslauncher {
namespace {

std::string one_line(std::string text) {
  for (char& character : text) {
    if (character == '\n' || character == '\r') {
      character = ' ';
    }
  }
  return text;
}

std::string string_property(GtkWidget* widget, const char* name) {
  GParamSpec* spec = g_object_class_find_property(G_OBJECT_GET_CLASS(widget), name);
  if (spec == nullptr || spec->value_type != G_TYPE_STRING) {
    return {};
  }
  gchar* value = nullptr;
  g_object_get(widget, name, &value, nullptr);
  std::string text = value != nullptr ? value : "";
  g_free(value);
  return one_line(text);
}

std::string flag(bool value) { return value ? "1" : "0"; }

} // namespace

NavigationDebugConfig navigation_debug_config_from_environment() {
  NavigationDebugConfig config;
  const char* enabled = g_getenv("LGL_CONTROLLER_DEBUG");
  config.enabled = g_strcmp0(enabled, "1") == 0;
  if (config.enabled) {
    const char* path = g_getenv("LGL_CONTROLLER_LOG");
    if (path != nullptr) {
      config.path = path;
    }
  }
  return config;
}

std::string describe_widget(GtkWidget* widget) {
  if (widget == nullptr) {
    return "none";
  }
  std::string text = G_OBJECT_TYPE_NAME(widget);

  gchar** classes = gtk_widget_get_css_classes(widget);
  if (classes != nullptr && classes[0] != nullptr) {
    text += "[classes=";
    for (gchar** entry = classes; *entry != nullptr; ++entry) {
      if (entry != classes) {
        text += ',';
      }
      text += *entry;
    }
    text += ']';
  }
  g_strfreev(classes);

  // GTK 4 has no accessible-label getter, so describe the closest readable
  // label property and then the widget name.
  std::string label = string_property(widget, "label");
  if (label.empty()) {
    label = string_property(widget, "title");
  }
  if (!label.empty()) {
    text += "[label=\"" + label + "\"]";
  }
  const char* name = gtk_widget_get_name(widget);
  if (name != nullptr && *name != '\0') {
    text += std::string("[name=") + name + ']';
  }

  text += "[mapped=" + flag(gtk_widget_get_mapped(widget)) + ']';
  text += "[visible=" + flag(gtk_widget_get_visible(widget)) + ']';
  text += "[sensitive=" + flag(gtk_widget_get_sensitive(widget)) + ']';
  text += "[focusable=" + flag(gtk_widget_get_focusable(widget)) + ']';
  return text;
}

std::string describe_rect(double x, double y, double width, double height) {
  char buffer[96];
  std::snprintf(buffer, sizeof buffer, "(%.0f,%.0f,%.0f,%.0f)", x, y, width,
                height);
  return buffer;
}

NavigationDebugLog::NavigationDebugLog(const NavigationDebugConfig& config)
    : m_enabled(config.enabled) {
  if (!m_enabled || config.path.empty()) {
    return;
  }
  const int descriptor =
      ::open(config.path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
  if (descriptor < 0) {
    std::fprintf(stderr, "[lgl-nav] cannot open %s: %s\n", config.path.c_str(),
                 std::strerror(errno));
    return;
  }
  m_file = ::fdopen(descriptor, "a");
  if (m_file == nullptr) {
    std::fprintf(stderr, "[lgl-nav] cannot open %s: %s\n", config.path.c_str(),
                 std::strerror(errno));
    ::close(descriptor);
  }
}

NavigationDebugLog::~NavigationDebugLog() {
  if (m_file != nullptr) {
    std::fclose(m_file);
  }
}

bool NavigationDebugLog::write(const std::string& line) const {
  if (!m_enabled) {
    return false;
  }
  std::FILE* out = m_file != nullptr ? m_file : stderr;
  std::fprintf(out, "[lgl-nav] %s\n", line.c_str());
  std::fflush(out);
  return true;
}

} // namespace gameslauncher
