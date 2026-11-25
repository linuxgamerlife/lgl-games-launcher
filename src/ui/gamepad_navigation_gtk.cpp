#include "ui/gamepad_navigation.h"

#include "ui/library_view.h"

#include <adwaita.h>
#include <gtk/gtk.h>

namespace gameslauncher {
namespace {

bool is_semantic_control(GtkWidget* widget) {
  return GTK_IS_CHECK_BUTTON(widget) || GTK_IS_SWITCH(widget) ||
         GTK_IS_TOGGLE_BUTTON(widget) || GTK_IS_MENU_BUTTON(widget) ||
         GTK_IS_DROP_DOWN(widget) || GTK_IS_BUTTON(widget) ||
         ADW_IS_ACTION_ROW(widget) || ADW_IS_SWITCH_ROW(widget);
}

bool collect_candidates(GtkWidget* widget, std::vector<GtkWidget*>& widgets) {
  if (!gtk_widget_get_mapped(widget) || !gtk_widget_get_sensitive(widget)) {
    return false;
  }
  if (is_semantic_control(widget)) {
    if (gtk_widget_get_focusable(widget)) {
      widgets.push_back(widget);
      return true;
    }
    return false;
  }

  bool has_actionable_child = false;
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    has_actionable_child =
        collect_candidates(child, widgets) || has_actionable_child;
  }
  if (!has_actionable_child && gtk_widget_get_focusable(widget)) {
    widgets.push_back(widget);
    return true;
  }
  return has_actionable_child;
}

GtkWidget* semantic_control(GtkWidget* widget) {
  for (GtkWidget* current = widget; current != nullptr;
       current = gtk_widget_get_parent(current)) {
    if (is_semantic_control(current)) {
      return current;
    }
  }
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (is_semantic_control(child)) {
      return child;
    }
    GtkWidget* descendant = semantic_control(child);
    if (descendant != child || is_semantic_control(descendant)) {
      return descendant;
    }
  }
  std::vector<GtkWidget*> descendants;
  collect_candidates(widget, descendants);
  return descendants.size() == 1 ? descendants.front() : widget;
}

struct PopupFocusRequest {
  GWeakRef surface;
  GWeakRef opener;
  bool had_opener = false;
  unsigned int attempts = 0;
};

GtkWidget* mapped_popover(GtkWidget* widget) {
  if (widget == nullptr) {
    return nullptr;
  }
  if (GTK_IS_POPOVER(widget) && gtk_widget_get_mapped(widget)) {
    return widget;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = mapped_popover(child)) {
      return found;
    }
  }
  return nullptr;
}

gboolean focus_popup_when_mapped(gpointer data) {
  auto* request = static_cast<PopupFocusRequest*>(data);
  auto* surface =
      GTK_WIDGET(g_weak_ref_get(&request->surface));
  auto* opener = GTK_WIDGET(g_weak_ref_get(&request->opener));
  if (surface == nullptr ||
      (request->had_opener &&
       (opener == nullptr || !gtk_widget_get_mapped(opener)))) {
    if (surface != nullptr) {
      g_object_unref(surface);
    }
    if (opener != nullptr) {
      g_object_unref(opener);
    }
    return G_SOURCE_REMOVE;
  }
  if (opener != nullptr) {
    g_object_unref(opener);
  }
  GtkWidget* popover = mapped_popover(surface);
  if (popover != nullptr) {
    GtkRoot* root = gtk_widget_get_root(popover);
    GtkWidget* focused = root != nullptr ? gtk_root_get_focus(root) : nullptr;
    if (focused == nullptr || !gtk_widget_is_ancestor(focused, popover)) {
      std::vector<GtkWidget*> widgets;
      collect_candidates(popover, widgets);
      if (!widgets.empty()) {
        gtk_widget_grab_focus(widgets.front());
      }
    }
    g_object_unref(surface);
    return G_SOURCE_REMOVE;
  }
  g_object_unref(surface);
  ++request->attempts;
  return request->attempts < 20 ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

void free_popup_focus_request(gpointer data) {
  auto* request = static_cast<PopupFocusRequest*>(data);
  g_weak_ref_clear(&request->surface);
  g_weak_ref_clear(&request->opener);
  delete request;
}

} // namespace

GamepadNavigation::GamepadNavigation(Gtk::Widget& root, LibraryView& library)
    : m_root(root), m_library(library) {
  g_weak_ref_init(&m_popup_opener, nullptr);
}

GamepadNavigation::~GamepadNavigation() {
  g_weak_ref_clear(&m_popup_opener);
}

bool GamepadNavigation::collect(GtkWidget* widget,
                                std::vector<GtkWidget*>& widgets) const {
  return collect_candidates(widget, widgets);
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

void GamepadNavigation::focus_open_popup(GtkWidget* surface,
                                         GtkWidget* opener) const {
  auto* request = new PopupFocusRequest;
  g_weak_ref_init(&request->surface, surface);
  g_weak_ref_init(&request->opener, opener);
  request->had_opener = opener != nullptr;
  g_timeout_add_full(G_PRIORITY_DEFAULT, 10, focus_popup_when_mapped, request,
                     free_popup_focus_request);
}

void GamepadNavigation::activate_popup(
    GtkWidget* opener, const std::function<void()>& activation) {
  g_weak_ref_set(&m_popup_opener, opener);
  GtkWidget* surface = active_surface();
  activation();
  focus_open_popup(surface, opener);
}

bool GamepadNavigation::activate(GtkWidget* widget) {
  const bool switch_state =
      GTK_IS_SWITCH(widget) && gtk_switch_get_active(GTK_SWITCH(widget));
  const bool check_state = GTK_IS_CHECK_BUTTON(widget) &&
                           gtk_check_button_get_active(GTK_CHECK_BUTTON(widget));
  const bool toggle_state = GTK_IS_TOGGLE_BUTTON(widget) &&
                            gtk_toggle_button_get_active(
                                GTK_TOGGLE_BUTTON(widget));
  const bool switch_row_state =
      ADW_IS_SWITCH_ROW(widget) &&
      adw_switch_row_get_active(ADW_SWITCH_ROW(widget));
  bool button_clicked = false;
  gulong clicked_handler = 0;
  if (GTK_IS_BUTTON(widget) && !GTK_IS_TOGGLE_BUTTON(widget)) {
    clicked_handler = g_signal_connect(
        widget, "clicked",
        G_CALLBACK(+[](GtkButton*, gpointer data) {
          *static_cast<bool*>(data) = true;
        }),
        &button_clicked);
  }
  bool activated = gtk_widget_activate(widget);
  if (clicked_handler != 0) {
    g_signal_handler_disconnect(widget, clicked_handler);
  }
  if (GTK_IS_SWITCH(widget) &&
      gtk_switch_get_active(GTK_SWITCH(widget)) == switch_state) {
    gtk_switch_set_active(GTK_SWITCH(widget),
                          !switch_state);
    activated = true;
  } else if (GTK_IS_CHECK_BUTTON(widget) &&
             gtk_check_button_get_active(GTK_CHECK_BUTTON(widget)) ==
                 check_state) {
    gtk_check_button_set_active(
        GTK_CHECK_BUTTON(widget), !check_state);
    activated = true;
  } else if (GTK_IS_TOGGLE_BUTTON(widget) &&
             gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget)) ==
                 toggle_state) {
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(widget), !toggle_state);
    activated = true;
  } else if (ADW_IS_SWITCH_ROW(widget) &&
             adw_switch_row_get_active(ADW_SWITCH_ROW(widget)) ==
                 switch_row_state) {
    adw_switch_row_set_active(ADW_SWITCH_ROW(widget), !switch_row_state);
    activated = true;
  } else if (!activated && GTK_IS_MENU_BUTTON(widget)) {
    gtk_menu_button_popup(GTK_MENU_BUTTON(widget));
    activated = true;
  } else if (GTK_IS_BUTTON(widget) && !GTK_IS_TOGGLE_BUTTON(widget) &&
             !button_clicked) {
    g_signal_emit_by_name(widget, "clicked");
    activated = true;
  }
  return activated;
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
          focused = semantic_control(focused);
          if (GTK_IS_MENU_BUTTON(focused) || GTK_IS_DROP_DOWN(focused)) {
            activate_popup(focused, [this, focused] { activate(focused); });
          } else {
            activate(focused);
          }
        }
      }
      break;
    }
    case ControllerAction::Back: {
      GtkWidget* surface = active_surface();
      if (GtkWidget* popover = open_popover(surface)) {
        gtk_popover_popdown(GTK_POPOVER(popover));
        auto* opener = GTK_WIDGET(g_weak_ref_get(&m_popup_opener));
        if (opener != nullptr) {
          if (gtk_widget_get_mapped(opener)) {
            gtk_widget_grab_focus(opener);
          }
          g_object_unref(opener);
        }
        g_weak_ref_set(&m_popup_opener, nullptr);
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
    case ControllerAction::Menu: {
      GtkRoot* root = gtk_widget_get_root(m_root.gobj());
      activate_popup(
          root != nullptr ? gtk_root_get_focus(root) : nullptr,
          [this] {
            gtk_widget_activate_action(m_root.gobj(), "win.menu", nullptr);
          });
      break;
    }
    case ControllerAction::Count:
      break;
  }
}

} // namespace gameslauncher
