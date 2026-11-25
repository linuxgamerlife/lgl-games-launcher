#include "ui/gamepad_navigation.h"

#include <gtk/gtk.h>

#include <cmath>
#include <limits>

namespace gameslauncher {
namespace {

double centre_x(const FocusRect& rectangle) { return rectangle.x + rectangle.width / 2.0; }
double centre_y(const FocusRect& rectangle) { return rectangle.y + rectangle.height / 2.0; }

} // namespace

int nearest_focus(const std::vector<FocusRect>& rectangles, int current,
                  ControllerAction direction) {
  if (rectangles.empty()) {
    return -1;
  }
  if (current < 0 || current >= static_cast<int>(rectangles.size())) {
    return 0;
  }
  const FocusRect& origin = rectangles[static_cast<std::size_t>(current)];
  int best = -1;
  double best_score = std::numeric_limits<double>::max();
  for (std::size_t i = 0; i < rectangles.size(); ++i) {
    if (static_cast<int>(i) == current) {
      continue;
    }
    const double dx = centre_x(rectangles[i]) - centre_x(origin);
    const double dy = centre_y(rectangles[i]) - centre_y(origin);
    const bool eligible =
        (direction == ControllerAction::Left && dx < 0) ||
        (direction == ControllerAction::Right && dx > 0) ||
        (direction == ControllerAction::Up && dy < 0) ||
        (direction == ControllerAction::Down && dy > 0);
    if (!eligible) {
      continue;
    }
    const bool horizontal = direction == ControllerAction::Left ||
                            direction == ControllerAction::Right;
    const double primary = std::abs(horizontal ? dx : dy);
    const double secondary = std::abs(horizontal ? dy : dx);
    const double score = primary + secondary * 2.0;
    if (score < best_score) {
      best = static_cast<int>(i);
      best_score = score;
    }
  }
  return best;
}

GamepadNavigation::GamepadNavigation(Gtk::Widget& root) : m_root(root) {}

void GamepadNavigation::collect(GtkWidget* widget, std::vector<GtkWidget*>& widgets) const {
  if (gtk_widget_get_mapped(widget) && gtk_widget_get_sensitive(widget) &&
      gtk_widget_get_focusable(widget)) {
    widgets.push_back(widget);
  }
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    collect(child, widgets);
  }
}

void GamepadNavigation::move(ControllerAction direction) {
  std::vector<GtkWidget*> widgets;
  collect(m_root.gobj(), widgets);
  std::vector<FocusRect> rectangles;
  rectangles.reserve(widgets.size());
  int current = -1;
  GtkRoot* root = gtk_widget_get_root(m_root.gobj());
  GtkWidget* focused = root != nullptr ? gtk_root_get_focus(root) : nullptr;
  for (std::size_t i = 0; i < widgets.size(); ++i) {
    graphene_rect_t bounds{};
    if (!gtk_widget_compute_bounds(widgets[i], m_root.gobj(), &bounds)) {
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
      GtkRoot* root = gtk_widget_get_root(m_root.gobj());
      if (root != nullptr) {
        if (GtkWidget* focused = gtk_root_get_focus(root)) {
          GtkWidget* ancestor = focused;
          while (ancestor != nullptr && !GTK_IS_GRID_VIEW(ancestor)) {
            ancestor = gtk_widget_get_parent(ancestor);
          }
          if (ancestor != nullptr) {
            GtkSelectionModel* model =
                gtk_grid_view_get_model(GTK_GRID_VIEW(ancestor));
            if (GTK_IS_SINGLE_SELECTION(model)) {
              const guint selected =
                  gtk_single_selection_get_selected(GTK_SINGLE_SELECTION(model));
              if (selected != GTK_INVALID_LIST_POSITION) {
                gtk_widget_activate_action(ancestor, "list.activate-item", "u",
                                           selected);
                break;
              }
            }
          }
          gtk_widget_activate(focused);
        }
      }
      break;
    }
    case ControllerAction::Back:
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
