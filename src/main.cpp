#include "ui/window.h"

#include <adwaita.h>
#include <glibmm/miscutils.h>
#include <gtk/gtk.h>
#include <gtkmm/application.h>
#include <gtkmm/window.h>

#include <memory>

#ifdef __GLIBC__
#include <malloc.h>
#endif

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

  auto application =
      Gtk::Application::create("com.linuxgamerlife.lgl-games-launcher");
  std::unique_ptr<gameslauncher::Window> window;

  application->signal_startup().connect([&] {
    application->add_action("quit", [&] {
      if (window) {
        window->set_visible(false);
      }
      application->quit();
    });
    application->set_accel_for_action("app.quit", "<Control>q");
  });

  application->signal_activate().connect([&] {
    if (!window) {
      window = std::make_unique<gameslauncher::Window>(application);
    }
    window->present();
  });

  const int status = application->run(argc, argv);
  window.reset();
  return status;
}
