#include "ui/gamepad_navigation.h"

#include <algorithm>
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

int grid_navigation_target(unsigned int current, unsigned int item_count,
                           unsigned int columns, unsigned int column,
                           ControllerAction direction) {
  if (item_count == 0) {
    return -1;
  }
  current = std::min(current, item_count - 1);
  columns = std::max(1U, columns);
  column = std::min(column, columns - 1);
  const unsigned int row = current / columns;
  const unsigned int last_row = (item_count - 1) / columns;
  switch (direction) {
    case ControllerAction::Left:
      return column > 0 ? static_cast<int>(current - 1) : -1;
    case ControllerAction::Right:
      return column + 1 < columns && current + 1 < item_count
                 ? static_cast<int>(current + 1)
                 : -1;
    case ControllerAction::Up:
      if (row == 0) {
        return -1;
      }
      return static_cast<int>(std::min((row - 1) * columns + column,
                                       item_count - 1));
    case ControllerAction::Down:
      if (row >= last_row) {
        return -1;
      }
      // An incomplete last row clamps to its final tile instead of leaving a
      // hole in the column.
      return static_cast<int>(std::min((row + 1) * columns + column,
                                       item_count - 1));
    default:
      return static_cast<int>(current);
  }
}

const char* action_name(ControllerAction action) {
  switch (action) {
    case ControllerAction::Up:
      return "up";
    case ControllerAction::Down:
      return "down";
    case ControllerAction::Left:
      return "left";
    case ControllerAction::Right:
      return "right";
    case ControllerAction::Activate:
      return "activate";
    case ControllerAction::Back:
      return "back";
    case ControllerAction::Secondary:
      return "secondary";
    case ControllerAction::Search:
      return "search";
    case ControllerAction::Previous:
      return "previous";
    case ControllerAction::Next:
      return "next";
    case ControllerAction::PageUp:
      return "page-up";
    case ControllerAction::PageDown:
      return "page-down";
    case ControllerAction::Filters:
      return "filters";
    case ControllerAction::Home:
      return "home";
    case ControllerAction::Details:
      return "details";
    case ControllerAction::Menu:
      return "menu";
    default:
      return "count";
  }
}

const char* scope_name(NavigationScope scope) {
  switch (scope) {
    case NavigationScope::None:
      return "none";
    case NavigationScope::Header:
      return "header";
    case NavigationScope::Filters:
      return "filters";
    case NavigationScope::Grid:
      return "grid";
    case NavigationScope::Details:
      return "details";
    case NavigationScope::Popup:
      return "popup";
    case NavigationScope::Modal:
      return "modal";
  }
  return "none";
}

const char* input_mode_name(InputMode mode) {
  return mode == InputMode::Controller ? "controller" : "pointer";
}

const char* nav_result_name(NavResult result) {
  switch (result) {
    case NavResult::Unhandled:
      return "unhandled";
    case NavResult::Handled:
      return "handled";
    case NavResult::Boundary:
      return "boundary";
  }
  return "unhandled";
}

const char* nav_transition_name(NavTransition transition) {
  switch (transition) {
    case NavTransition::None:
      return "none";
    case NavTransition::HeaderToGrid:
      return "header-to-grid";
    case NavTransition::FiltersToGrid:
      return "filters-to-grid";
    case NavTransition::FiltersToHeader:
      return "filters-to-header";
    case NavTransition::GridToFilters:
      return "grid-to-filters";
    case NavTransition::DetailsToLibrary:
      return "details-to-library";
    case NavTransition::ReturnToPrevious:
      return "return-to-previous";
    case NavTransition::ClosePopup:
      return "close-popup";
    case NavTransition::CloseModal:
      return "close-modal";
  }
  return "none";
}

} // namespace gameslauncher
