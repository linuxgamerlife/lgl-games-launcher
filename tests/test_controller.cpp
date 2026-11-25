#include "platform/controller.h"
#include "ui/gamepad_navigation.h"

#include <glib.h>

#include <array>
#include <algorithm>
#include <vector>

namespace {

void test_dead_zone_and_mapping() {
  std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
  auto state = gameslauncher::ControllerMapper::map(15999, -15999, buttons);
  g_assert_false(state.pressed[static_cast<std::size_t>(
      gameslauncher::ControllerAction::Right)]);
  g_assert_false(
      state.pressed[static_cast<std::size_t>(gameslauncher::ControllerAction::Up)]);

  state = gameslauncher::ControllerMapper::map(16001, 0, buttons);
  g_assert_true(state.pressed[static_cast<std::size_t>(
      gameslauncher::ControllerAction::Right)]);
  buttons[SDL_GAMEPAD_BUTTON_SOUTH] = true;
  state = gameslauncher::ControllerMapper::map(0, 0, buttons);
  g_assert_true(state.pressed[static_cast<std::size_t>(
      gameslauncher::ControllerAction::Activate)]);
}

bool has_action(const std::vector<gameslauncher::ControllerAction>& actions,
                gameslauncher::ControllerAction action) {
  return std::find(actions.begin(), actions.end(), action) != actions.end();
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

void test_queued_button_transition() {
  gameslauncher::ControllerMapper mapper;
  mapper.connect(1);
  mapper.button(1, SDL_GAMEPAD_BUTTON_SOUTH, true);
  g_assert_true(has_action(mapper.update(100),
                           gameslauncher::ControllerAction::Activate));
  mapper.button(1, SDL_GAMEPAD_BUTTON_SOUTH, false);
  g_assert_true(mapper.update(500).empty());
  mapper.button(1, SDL_GAMEPAD_BUTTON_SOUTH, true);
  g_assert_true(has_action(mapper.update(900),
                           gameslauncher::ControllerAction::Activate));
}

void test_dominant_axis_hysteresis() {
  gameslauncher::ControllerMapper mapper;
  mapper.connect(7);
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTX, 22000);
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, 18000);
  g_assert_true(has_action(mapper.update(0),
                           gameslauncher::ControllerAction::Right));
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, 28000);
  g_assert_true(mapper.update(100).empty());
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTX, 0);
  g_assert_true(has_action(mapper.update(200),
                           gameslauncher::ControllerAction::Down));
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, -22000);
  g_assert_true(has_action(mapper.update(250),
                           gameslauncher::ControllerAction::Up));
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, 8999);
  g_assert_true(mapper.update(300).empty());
}

void test_dpad_arbitrates_over_stick() {
  gameslauncher::ControllerMapper mapper;
  mapper.connect(2);
  mapper.axis(2, SDL_GAMEPAD_AXIS_LEFTX, 24000);
  g_assert_true(has_action(mapper.update(0),
                           gameslauncher::ControllerAction::Right));
  mapper.button(2, SDL_GAMEPAD_BUTTON_DPAD_UP, true);
  g_assert_true(has_action(mapper.update(10),
                           gameslauncher::ControllerAction::Up));
  mapper.button(2, SDL_GAMEPAD_BUTTON_DPAD_UP, false);
  g_assert_true(has_action(mapper.update(20),
                           gameslauncher::ControllerAction::Right));
}

void test_disconnect_and_reconnect_reset() {
  gameslauncher::ControllerMapper mapper;
  mapper.connect(3);
  mapper.button(3, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
  g_assert_true(has_action(mapper.update(0),
                           gameslauncher::ControllerAction::Down));
  mapper.disconnect(3);
  g_assert_true(mapper.update(10).empty());
  mapper.connect(3);
  mapper.button(3, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
  g_assert_true(has_action(mapper.update(20),
                           gameslauncher::ControllerAction::Down));
}

void test_repeat_resets_on_direction_change() {
  gameslauncher::ControllerMapper mapper;
  gameslauncher::ControllerState state;
  state.pressed[static_cast<std::size_t>(gameslauncher::ControllerAction::Down)] = true;
  g_assert_cmpuint(mapper.update(state, 0).size(), ==, 1);
  state.pressed.fill(false);
  state.pressed[static_cast<std::size_t>(gameslauncher::ControllerAction::Right)] = true;
  g_assert_true(has_action(mapper.update(state, 100),
                           gameslauncher::ControllerAction::Right));
  state.pressed.fill(false);
  g_assert_true(mapper.update(state, 110).empty());
  state.pressed[static_cast<std::size_t>(gameslauncher::ControllerAction::Down)] = true;
  g_assert_true(has_action(mapper.update(state, 120),
                           gameslauncher::ControllerAction::Down));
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
  g_test_add_func("/controller/queued-transition", test_queued_button_transition);
  g_test_add_func("/controller/dominant-axis", test_dominant_axis_hysteresis);
  g_test_add_func("/controller/dpad-arbitration", test_dpad_arbitrates_over_stick);
  g_test_add_func("/controller/reconnect", test_disconnect_and_reconnect_reset);
  g_test_add_func("/controller/repeat-reset", test_repeat_resets_on_direction_change);
  g_test_add_func("/controller/focus-geometry", test_focus_geometry);
  g_test_add_func("/controller/grid-navigation", test_grid_navigation);
  return g_test_run();
}
