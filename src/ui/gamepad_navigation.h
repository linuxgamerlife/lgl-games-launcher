#pragma once

#include "platform/controller.h"

#include <gtkmm/widget.h>

#include <functional>
#include <vector>

namespace gameslauncher {

class LibraryView;

struct FocusRect {
  double x;
  double y;
  double width;
  double height;
};

[[nodiscard]] int nearest_focus(const std::vector<FocusRect>& rectangles, int current,
                                 ControllerAction direction);
[[nodiscard]] unsigned int grid_navigation_target(
    unsigned int current, unsigned int item_count, unsigned int columns,
    ControllerAction direction);

class GamepadNavigation {
public:
  GamepadNavigation(Gtk::Widget& root, LibraryView& library);
  ~GamepadNavigation();
  void handle(ControllerAction action);

private:
  void move(ControllerAction direction);
  bool collect(GtkWidget* widget, std::vector<GtkWidget*>& widgets) const;
  bool activate(GtkWidget* widget);
  void activate_popup(GtkWidget* opener,
                      const std::function<void()>& activation);
  void focus_open_popup(GtkWidget* surface, GtkWidget* opener) const;
  [[nodiscard]] GtkWidget* active_surface() const;
  [[nodiscard]] GtkWidget* open_popover(GtkWidget* surface) const;
  [[nodiscard]] GtkWidget* focus_scope(GtkWidget* focused) const;

  Gtk::Widget& m_root;
  LibraryView& m_library;
  GWeakRef m_popup_opener;
};

} // namespace gameslauncher
