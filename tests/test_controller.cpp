#include "platform/controller.h"
#include "ui/gamepad_navigation.h"

#include <glib.h>

#include <array>
#include <vector>

namespace {

void test_dead_zone_and_mapping() {
  std::array<bool, 15> buttons{};
  auto state = gameslauncher::ControllerMapper::map(11999, -11999, buttons);
  g_assert_false(state.pressed[static_cast<std::size_t>(
      gameslauncher::ControllerAction::Right)]);
  g_assert_false(
      state.pressed[static_cast<std::size_t>(gameslauncher::ControllerAction::Up)]);

  state = gameslauncher::ControllerMapper::map(12001, 0, buttons);
  g_assert_true(state.pressed[static_cast<std::size_t>(
      gameslauncher::ControllerAction::Right)]);
  buttons[SDL_GAMEPAD_BUTTON_SOUTH] = true;
  state = gameslauncher::ControllerMapper::map(0, 0, buttons);
  g_assert_true(state.pressed[static_cast<std::size_t>(
      gameslauncher::ControllerAction::Activate)]);
}

void test_repeat_is_bounded() {
  gameslauncher::ControllerMapper mapper;
  gameslauncher::ControllerState state;
  state.pressed[static_cast<std::size_t>(gameslauncher::ControllerAction::Down)] = true;
  g_assert_cmpuint(mapper.update(state, 0).size(), ==, 1);
  g_assert_cmpuint(mapper.update(state, 349).size(), ==, 0);
  g_assert_cmpuint(mapper.update(state, 350).size(), ==, 1);
  g_assert_cmpuint(mapper.update(state, 459).size(), ==, 0);
  g_assert_cmpuint(mapper.update(state, 460).size(), ==, 1);
}

void test_focus_geometry() {
  const std::vector<gameslauncher::FocusRect> rectangles = {
      {0, 0, 10, 10}, {20, 0, 10, 10}, {0, 20, 10, 10}, {20, 20, 10, 10}};
  g_assert_cmpint(gameslauncher::nearest_focus(
                      rectangles, 0, gameslauncher::ControllerAction::Right),
                  ==, 1);
  g_assert_cmpint(gameslauncher::nearest_focus(
                      rectangles, 0, gameslauncher::ControllerAction::Down),
                  ==, 2);
  g_assert_cmpint(gameslauncher::nearest_focus(
                      rectangles, 3, gameslauncher::ControllerAction::Left),
                  ==, 2);
}

void test_grid_navigation() {
  using gameslauncher::ControllerAction;
  using gameslauncher::grid_navigation_target;

  g_assert_cmpuint(grid_navigation_target(5, 12, 4, ControllerAction::Left), ==,
                   4);
  g_assert_cmpuint(grid_navigation_target(5, 12, 4, ControllerAction::Right), ==,
                   6);
  g_assert_cmpuint(grid_navigation_target(5, 12, 4, ControllerAction::Up), ==,
                   1);
  g_assert_cmpuint(grid_navigation_target(5, 12, 4, ControllerAction::Down), ==,
                   9);

  for (const unsigned int columns : {2U, 3U, 5U, 12U}) {
    const unsigned int current = columns - 1;
    g_assert_cmpuint(
        grid_navigation_target(current, columns * 2 - 1, columns,
                               ControllerAction::Down),
        ==, columns * 2 - 2);
    g_assert_cmpuint(
        grid_navigation_target(columns, columns * 3, columns,
                               ControllerAction::Down),
        ==, columns * 2);
  }

  unsigned int current = 4;
  for (unsigned int repeat = 0; repeat < 100; ++repeat) {
    current =
        grid_navigation_target(current, 47, 5, ControllerAction::Down);
  }
  g_assert_cmpuint(current, ==, 46);
}

} // namespace

int main(int argc, char** argv) {
  g_test_init(&argc, &argv, nullptr);
  g_test_add_func("/controller/dead-zone", test_dead_zone_and_mapping);
  g_test_add_func("/controller/repeat", test_repeat_is_bounded);
  g_test_add_func("/controller/focus-geometry", test_focus_geometry);
  g_test_add_func("/controller/grid-navigation", test_grid_navigation);
  return g_test_run();
}
