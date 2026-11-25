#pragma once

#include "platform/controller.h"

#include <gtkmm/widget.h>

#include <vector>

namespace gameslauncher {

struct FocusRect {
  double x;
  double y;
  double width;
  double height;
};

[[nodiscard]] int nearest_focus(const std::vector<FocusRect>& rectangles, int current,
                                ControllerAction direction);

class GamepadNavigation {
public:
  explicit GamepadNavigation(Gtk::Widget& root);
  void handle(ControllerAction action);

private:
  void move(ControllerAction direction);
  void collect(GtkWidget* widget, std::vector<GtkWidget*>& widgets) const;

  Gtk::Widget& m_root;
};

} // namespace gameslauncher
