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

unsigned int grid_navigation_target(unsigned int current, unsigned int item_count,
                                    unsigned int columns,
                                    ControllerAction direction) {
  if (item_count == 0) {
    return 0;
  }
  current = std::min(current, item_count - 1);
  columns = std::max(1U, columns);
  const unsigned int column = current % columns;
  switch (direction) {
    case ControllerAction::Left:
      return column > 0 ? current - 1 : current;
    case ControllerAction::Right:
      return column + 1 < columns && current + 1 < item_count ? current + 1
                                                              : current;
    case ControllerAction::Up:
      return current >= columns ? current - columns : current;
    case ControllerAction::Down:
      if (current + columns < item_count) {
        return current + columns;
      }
      if (current / columns < (item_count - 1) / columns) {
        return item_count - 1;
      }
      return current;
    default:
      return current;
  }
}

} // namespace gameslauncher
