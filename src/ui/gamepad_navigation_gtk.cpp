#include "ui/gamepad_navigation.h"

#include "ui/library_view.h"

#include <gtk/gtk.h>

#include <algorithm>

namespace gameslauncher {

GamepadNavigation::GamepadNavigation(Gtk::Widget& root, LibraryView& library)
    : m_root(root), m_library(library) {}

void GamepadNavigation::collect(GtkWidget* widget,
                                std::vector<GtkWidget*>& widgets) const {
  if (gtk_widget_get_mapped(widget) && gtk_widget_get_sensitive(widget) &&
      gtk_widget_get_focusable(widget)) {
    widgets.push_back(widget);
  }
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    collect(child, widgets);
  }
}

GtkWidget* GamepadNavigation::active_surface() const {
  GtkRoot* root = gtk_widget_get_root(m_root.gobj());
  if (root != nullptr && GTK_IS_WINDOW(root)) {
    GtkApplication* application = gtk_window_get_application(GTK_WINDOW(root));
    if (application != nullptr) {
      GtkWindow* active = gtk_application_get_active_window(application);
      if (active != nullptr && gtk_widget_get_mapped(GTK_WIDGET(active))) {
        return GTK_WIDGET(active);
      }
    }
  }
  return GTK_WIDGET(root);
}

GtkWidget* GamepadNavigation::open_popover(GtkWidget* surface) const {
  if (surface == nullptr) {
    return nullptr;
  }
  if (GTK_IS_POPOVER(surface) && gtk_widget_get_mapped(surface)) {
    return surface;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(surface); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* popover = open_popover(child)) {
      return popover;
    }
  }
  return nullptr;
}

GtkWidget* GamepadNavigation::focus_scope(GtkWidget* focused) const {
  for (GtkWidget* widget = focused; widget != nullptr;
       widget = gtk_widget_get_parent(widget)) {
    if (gtk_widget_has_css_class(widget, "controller-scope")) {
      return widget;
    }
  }
  return nullptr;
}

void GamepadNavigation::move(ControllerAction direction) {
  GtkWidget* surface = active_surface();
  GtkWidget* scope = open_popover(surface);
  if (scope == nullptr) {
    GtkRoot* surface_root =
        surface != nullptr ? gtk_widget_get_root(surface) : nullptr;
    GtkWidget* surface_focus =
        surface_root != nullptr ? gtk_root_get_focus(surface_root) : nullptr;
    scope = focus_scope(surface_focus);
    if (scope == nullptr) {
      scope = surface;
    }
  }
  GtkRoot* root = scope != nullptr ? gtk_widget_get_root(scope) : nullptr;
  GtkWidget* focused = root != nullptr ? gtk_root_get_focus(root) : nullptr;

  if (scope == surface && m_library.controller_navigation_relevant(focused) &&
      m_library.move_controller(direction)) {
    return;
  }

  if (focused != nullptr && GTK_IS_RANGE(focused) &&
      (direction == ControllerAction::Left ||
       direction == ControllerAction::Right)) {
    GtkAdjustment* adjustment = gtk_range_get_adjustment(GTK_RANGE(focused));
    const double delta = gtk_adjustment_get_step_increment(adjustment);
    const double value = gtk_adjustment_get_value(adjustment) +
                         (direction == ControllerAction::Right ? delta : -delta);
    gtk_adjustment_set_value(adjustment, value);
    return;
  }

  std::vector<GtkWidget*> widgets;
  if (scope == nullptr) {
    return;
  }
  collect(scope, widgets);
  std::vector<FocusRect> rectangles;
  rectangles.reserve(widgets.size());
  int current = -1;
  for (std::size_t i = 0; i < widgets.size(); ++i) {
    graphene_rect_t bounds{};
    if (!gtk_widget_compute_bounds(widgets[i], scope, &bounds)) {
      graphene_rect_init(&bounds, 0, 0, 0, 0);
    }
    rectangles.push_back(
        {bounds.origin.x, bounds.origin.y, bounds.size.width, bounds.size.height});
    if (widgets[i] == focused) {
      current = static_cast<int>(i);
    }
  }
  const int next = nearest_focus(rectangles, current, direction);
  if (next >= 0) {
    gtk_widget_grab_focus(widgets[static_cast<std::size_t>(next)]);
  }
}

void GamepadNavigation::handle(ControllerAction action) {
  switch (action) {
    case ControllerAction::Up:
    case ControllerAction::Down:
    case ControllerAction::Left:
    case ControllerAction::Right:
      move(action);
      break;
    case ControllerAction::Activate: {
      GtkWidget* surface = active_surface();
      GtkWidget* popover = open_popover(surface);
      GtkRoot* root = surface != nullptr ? gtk_widget_get_root(surface) : nullptr;
      if (root != nullptr) {
        GtkWidget* focused = gtk_root_get_focus(root);
        if (popover == nullptr &&
            m_library.controller_navigation_relevant(focused) &&
            m_library.activate_controller()) {
          break;
        }
        if (focused != nullptr) {
          m_popup_opener = focused;
          if (GTK_IS_SWITCH(focused)) {
            gtk_switch_set_active(GTK_SWITCH(focused),
                                  !gtk_switch_get_active(GTK_SWITCH(focused)));
            break;
          }
          if (GTK_IS_CHECK_BUTTON(focused)) {
            gtk_check_button_set_active(
                GTK_CHECK_BUTTON(focused),
                !gtk_check_button_get_active(GTK_CHECK_BUTTON(focused)));
            break;
          }
          gtk_widget_activate(focused);
          if (GtkWidget* opened = open_popover(surface)) {
            GtkWidget* popup_focus = gtk_root_get_focus(root);
            if (popup_focus == nullptr ||
                !gtk_widget_is_ancestor(popup_focus, opened)) {
              std::vector<GtkWidget*> widgets;
              collect(opened, widgets);
              const auto first = std::find_if(
                  widgets.begin(), widgets.end(),
                  [opened](GtkWidget* widget) { return widget != opened; });
              if (first != widgets.end()) {
                gtk_widget_grab_focus(*first);
              }
            }
          }
        }
      }
      break;
    }
    case ControllerAction::Back: {
      GtkWidget* surface = active_surface();
      if (GtkWidget* popover = open_popover(surface)) {
        gtk_popover_popdown(GTK_POPOVER(popover));
        if (m_popup_opener != nullptr &&
            gtk_widget_get_mapped(m_popup_opener)) {
          gtk_widget_grab_focus(m_popup_opener);
        }
        m_popup_opener = nullptr;
        break;
      }
      if (surface != nullptr && GTK_IS_WINDOW(surface) &&
          surface != m_root.gobj() &&
          gtk_window_get_modal(GTK_WINDOW(surface))) {
        gtk_window_close(GTK_WINDOW(surface));
        break;
      }
      gtk_widget_activate_action(m_root.gobj(), "win.back", nullptr);
      break;
    }
    case ControllerAction::Previous:
      gtk_widget_activate_action(m_root.gobj(), "win.back", nullptr);
      break;
    case ControllerAction::Next:
      gtk_widget_activate_action(m_root.gobj(), "win.forward", nullptr);
      break;
    case ControllerAction::Menu:
      gtk_widget_activate_action(m_root.gobj(), "win.menu", nullptr);
      break;
    case ControllerAction::Count:
      break;
  }
}

} // namespace gameslauncher
