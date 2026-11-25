#include "core/autostart.h"
#include "ui/window.h"

#include <adwaita.h>
#include <giomm/application.h>
#include <glibmm/miscutils.h>
#include <gtk/gtk.h>
#include <gtkmm/application.h>
#include <gtkmm/window.h>

#include <memory>

#ifdef __GLIBC__
#include <malloc.h>
#endif

namespace {

struct ApplicationState {
  Glib::RefPtr<Gtk::Application> application;
  std::unique_ptr<gameslauncher::Window> window;
  bool minimize_on_map = false;

  void present() {
    if (!window) {
      window = std::make_unique<gameslauncher::Window>(application);
    }
    window->present();
  }

  void start_minimized() {
    if (window) {
      return;
    }
    window = std::make_unique<gameslauncher::Window>(application);
    minimize_on_map = true;
    g_signal_connect_after(
        window->gobj(), "map",
        G_CALLBACK(+[](GtkWidget* widget, gpointer data) {
          auto* state = static_cast<ApplicationState*>(data);
          if (state->minimize_on_map) {
            state->minimize_on_map = false;
            gtk_window_minimize(GTK_WINDOW(widget));
          }
        }),
        this);
    window->set_visible(true);
  }
};

int on_command_line(GApplication*, GApplicationCommandLine* command_line,
                    gpointer user_data) {
  auto* state = static_cast<ApplicationState*>(user_data);
  int argc = 0;
  gchar** argv = g_application_command_line_get_arguments(command_line, &argc);
  bool start_minimized = false;
  bool legacy_start = false;
  for (int i = 1; i < argc; ++i) {
    if (g_str_equal(argv[i], "--start-minimized")) {
      start_minimized = true;
    } else if (g_str_equal(argv[i], "--start-in-tray")) {
      start_minimized = true;
      legacy_start = true;
    } else {
      g_application_command_line_printerr(command_line, "Unknown option: %s\n", argv[i]);
      g_strfreev(argv);
      return 2;
    }
  }
  g_strfreev(argv);

  if (legacy_start) {
    std::string error;
    if (!gameslauncher::Autostart().migrate_legacy(&error) && !error.empty()) {
      g_warning("%s", error.c_str());
    }
  }
  if (start_minimized && !state->window) {
    state->start_minimized();
    return 0;
  }

  state->present();
  return 0;
}

} // namespace

int main(int argc, char* argv[]) {
#ifdef __GLIBC__
  // Cover art is decoded into buffers of several hundred KB. By default glibc
  // keeps raising its mmap threshold, so those buffers end up in the main heap
  // and freed memory is not returned to the OS, leaving the process hundreds of
  // MB larger than its live data. Pin the thresholds so a freed cover is
  // unmapped immediately.
  mallopt(M_MMAP_THRESHOLD, 128 * 1024);
  mallopt(M_TRIM_THRESHOLD, 128 * 1024);
#endif
  adw_init();
  Glib::set_application_name("LGL Games Launcher");
  if (GdkDisplay* display = gdk_display_get_default()) {
    gtk_icon_theme_add_resource_path(gtk_icon_theme_get_for_display(display),
                                     "/com/linuxgamerlife/gameslauncher/icons");
  }
  Gtk::Window::set_default_icon_name("lgl-games-launcher");

  ApplicationState state;
  state.application = Gtk::Application::create(
      "com.linuxgamerlife.lgl-games-launcher",
      Gio::Application::Flags::HANDLES_COMMAND_LINE);
  state.application->signal_startup().connect([&state] {
    state.application->add_action("quit", [&state] { state.application->quit(); });
    state.application->set_accel_for_action("app.quit", "<Control>q");
  });
  state.application->signal_activate().connect([&state] { state.present(); });
  g_signal_connect(state.application->gobj(), "command-line",
                   G_CALLBACK(on_command_line), &state);

  const int status = state.application->run(argc, argv);
  state.window.reset();
  return status;
}
