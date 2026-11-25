#include "platform/status_notifier.h"
#include "ui/window.h"

#include <adwaita.h>
#include <giomm/application.h>
#include <glibmm/main.h>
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
  gameslauncher::StatusNotifier notifier;
  sigc::connection tray_grace;
  bool tray_held = false;
  bool start_in_tray_pending = false;
  bool quitting = false;

  void present() {
    start_in_tray_pending = false;
    tray_grace.disconnect();
    if (!window) {
      window = std::make_unique<gameslauncher::Window>(
          application, [this] { return notifier.available(); });
    }
    window->present();
  }

  void hold_for_tray() {
    if (!tray_held) {
      application->hold();
      tray_held = true;
    }
  }

  void release_tray_hold() {
    if (tray_held) {
      application->release();
      tray_held = false;
    }
  }

  void quit() {
    quitting = true;
    tray_grace.disconnect();
    if (window) {
      window->set_visible(false);
    }
    notifier.stop();
    release_tray_hold();
    application->quit();
  }
};

int on_command_line(GApplication*, GApplicationCommandLine* command_line,
                    gpointer user_data) {
  auto* state = static_cast<ApplicationState*>(user_data);
  int argc = 0;
  gchar** argv = g_application_command_line_get_arguments(command_line, &argc);
  bool start_in_tray = false;
  for (int i = 1; i < argc; ++i) {
    if (g_str_equal(argv[i], "--start-in-tray")) {
      start_in_tray = true;
    } else {
      g_application_command_line_printerr(command_line, "Unknown option: %s\n", argv[i]);
      g_strfreev(argv);
      return 2;
    }
  }
  g_strfreev(argv);

  if (start_in_tray) {
    if (state->window || state->start_in_tray_pending || state->notifier.available()) {
      return 0;
    }
    state->start_in_tray_pending = true;
    state->hold_for_tray();
    state->notifier.start();
    state->tray_grace = Glib::signal_timeout().connect(
        [state] {
          if (state->start_in_tray_pending && !state->notifier.available()) {
            state->start_in_tray_pending = false;
            state->notifier.stop();
            state->release_tray_hold();
          }
          return false;
        },
        3000);
    return 0;
  }

  state->present();
  state->notifier.start();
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
  state.notifier.set_activate_callback([&state] { state.present(); });
  state.notifier.set_availability_callback([&state](bool available) {
    if (available) {
      state.hold_for_tray();
      state.start_in_tray_pending = false;
      state.tray_grace.disconnect();
    } else {
      if (!state.quitting && state.window && !state.window->get_visible()) {
        state.window.reset();
      }
      state.release_tray_hold();
    }
  });

  state.application->signal_startup().connect([&state] {
    state.application->add_action("quit", [&state] { state.quit(); });
    state.application->set_accel_for_action("app.quit", "<Control>q");
  });
  state.application->signal_activate().connect([&state] { state.present(); });
  g_signal_connect(state.application->gobj(), "command-line",
                   G_CALLBACK(on_command_line), &state);

  const int status = state.application->run(argc, argv);
  state.tray_grace.disconnect();
  state.notifier.stop();
  state.release_tray_hold();
  state.window.reset();
  return status;
}
