#include "platform/controller.h"
#include "ui/gamepad_navigation.h"

#include <SDL3/SDL.h>
#include <glib.h>

#include <array>
#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

namespace {

using gameslauncher::Controller;
using gameslauncher::ControllerAction;
using gameslauncher::ControllerDiagnostics;
using gameslauncher::ControllerInputWatchdog;
using gameslauncher::ControllerMapper;
using gameslauncher::ControllerState;

std::size_t index(ControllerAction action) {
  return static_cast<std::size_t>(action);
}

bool has_action(const std::vector<ControllerAction>& actions,
                ControllerAction action) {
  return std::find(actions.begin(), actions.end(), action) != actions.end();
}

std::size_t pressed_count(const ControllerState& state) {
  return static_cast<std::size_t>(
      std::count(state.pressed.begin(), state.pressed.end(), true));
}

void test_dead_zone_and_mapping() {
  std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
  auto state = ControllerMapper::map(15999, -15999, buttons);
  g_assert_false(state.pressed[index(ControllerAction::Right)]);
  g_assert_false(state.pressed[index(ControllerAction::Up)]);

  state = ControllerMapper::map(16001, 0, buttons);
  g_assert_true(state.pressed[index(ControllerAction::Right)]);
  buttons[SDL_GAMEPAD_BUTTON_SOUTH] = true;
  state = ControllerMapper::map(0, 0, buttons);
  g_assert_true(state.pressed[index(ControllerAction::Activate)]);
}

void test_complete_button_mapping() {
  std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};

  const std::array<std::pair<SDL_GamepadButton, ControllerAction>, 10> bindings = {{
      {SDL_GAMEPAD_BUTTON_SOUTH, ControllerAction::Activate},
      {SDL_GAMEPAD_BUTTON_EAST, ControllerAction::Back},
      {SDL_GAMEPAD_BUTTON_WEST, ControllerAction::Secondary},
      {SDL_GAMEPAD_BUTTON_NORTH, ControllerAction::Search},
      {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, ControllerAction::Previous},
      {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, ControllerAction::Next},
      {SDL_GAMEPAD_BUTTON_BACK, ControllerAction::Filters},
      {SDL_GAMEPAD_BUTTON_START, ControllerAction::Menu},
      {SDL_GAMEPAD_BUTTON_LEFT_STICK, ControllerAction::Home},
      {SDL_GAMEPAD_BUTTON_RIGHT_STICK, ControllerAction::Details},
  }};
  for (const auto& [button, action] : bindings) {
    buttons.fill(false);
    buttons[button] = true;
    const ControllerState state = ControllerMapper::map(0, 0, buttons);
    g_assert_cmpuint(pressed_count(state), ==, 1);
    g_assert_true(state.pressed[index(action)]);
  }

  // Guide, touchpad, paddles and misc buttons deliberately have no action.
  const std::array<SDL_GamepadButton, 5> unmapped = {
      SDL_GAMEPAD_BUTTON_GUIDE, SDL_GAMEPAD_BUTTON_TOUCHPAD,
      SDL_GAMEPAD_BUTTON_MISC1, SDL_GAMEPAD_BUTTON_LEFT_PADDLE1,
      SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2};
  for (SDL_GamepadButton button : unmapped) {
    buttons.fill(false);
    buttons[button] = true;
    g_assert_cmpuint(pressed_count(ControllerMapper::map(0, 0, buttons)), ==, 0);
  }

  // The right stick never maps to an action.
  buttons.fill(false);
  g_assert_cmpuint(pressed_count(ControllerMapper::map(0, 0, buttons)), ==, 0);
}

void test_trigger_axes_have_press_and_release_thresholds() {
  std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
  ControllerState state = ControllerMapper::map(
      0, 0, buttons, ControllerMapper::kTriggerPressThreshold - 1,
      ControllerMapper::kTriggerPressThreshold - 1);
  g_assert_false(state.pressed[index(ControllerAction::PageUp)]);
  g_assert_false(state.pressed[index(ControllerAction::PageDown)]);

  state = ControllerMapper::map(0, 0, buttons,
                                ControllerMapper::kTriggerPressThreshold,
                                ControllerMapper::kTriggerPressThreshold);
  g_assert_true(state.pressed[index(ControllerAction::PageUp)]);
  g_assert_true(state.pressed[index(ControllerAction::PageDown)]);

  ControllerMapper mapper;
  mapper.connect(4);
  mapper.axis(4, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
              ControllerMapper::kTriggerPressThreshold);
  g_assert_true(has_action(mapper.update(0), ControllerAction::PageUp));
  // Above release: still pressed, but triggers never repeat.
  mapper.axis(4, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
              ControllerMapper::kTriggerReleaseThreshold + 1);
  g_assert_true(mapper.update(1000).empty());
  mapper.axis(4, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
              ControllerMapper::kTriggerReleaseThreshold - 1);
  g_assert_true(mapper.update(1100).empty());
  mapper.axis(4, SDL_GAMEPAD_AXIS_LEFT_TRIGGER,
              ControllerMapper::kTriggerPressThreshold);
  g_assert_true(has_action(mapper.update(1200), ControllerAction::PageUp));
}

void test_stick_clicks_and_right_stick() {
  ControllerMapper mapper;
  mapper.connect(5);
  mapper.button(5, SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
  g_assert_true(has_action(mapper.update(0), ControllerAction::Home));
  mapper.button(5, SDL_GAMEPAD_BUTTON_LEFT_STICK, false);
  g_assert_true(mapper.update(50).empty());
  mapper.button(5, SDL_GAMEPAD_BUTTON_RIGHT_STICK, true);
  g_assert_true(has_action(mapper.update(100), ControllerAction::Details));
  mapper.button(5, SDL_GAMEPAD_BUTTON_RIGHT_STICK, false);
  g_assert_true(mapper.update(150).empty());

  mapper.axis(5, SDL_GAMEPAD_AXIS_RIGHTX, 32000);
  mapper.axis(5, SDL_GAMEPAD_AXIS_RIGHTY, -32000);
  g_assert_true(mapper.update(200).empty());
}

void test_non_directional_actions_do_not_repeat() {
  ControllerMapper mapper;
  ControllerState state;
  state.pressed[index(ControllerAction::Activate)] = true;
  g_assert_true(has_action(mapper.update(state, 0), ControllerAction::Activate));
  for (std::uint64_t now = 100; now < 2000; now += 100) {
    g_assert_true(mapper.update(state, now).empty());
  }
}

void test_repeat_is_bounded() {
  ControllerMapper mapper;
  ControllerState state;
  state.pressed[index(ControllerAction::Down)] = true;
  g_assert_cmpuint(mapper.update(state, 0).size(), ==, 1);
  g_assert_cmpuint(mapper.update(state, 349).size(), ==, 0);
  g_assert_cmpuint(mapper.update(state, 350).size(), ==, 1);
  g_assert_cmpuint(mapper.update(state, 459).size(), ==, 0);
  g_assert_cmpuint(mapper.update(state, 460).size(), ==, 1);
}

void test_queued_button_transition() {
  ControllerMapper mapper;
  mapper.connect(1);
  mapper.button(1, SDL_GAMEPAD_BUTTON_SOUTH, true);
  g_assert_true(has_action(mapper.update(100), ControllerAction::Activate));
  mapper.button(1, SDL_GAMEPAD_BUTTON_SOUTH, false);
  g_assert_true(mapper.update(500).empty());
  mapper.button(1, SDL_GAMEPAD_BUTTON_SOUTH, true);
  g_assert_true(has_action(mapper.update(900), ControllerAction::Activate));
}

void test_dominant_axis_hysteresis() {
  ControllerMapper mapper;
  mapper.connect(7);
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTX, 22000);
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, 18000);
  g_assert_true(has_action(mapper.update(0), ControllerAction::Right));
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, 28000);
  g_assert_true(mapper.update(100).empty());
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTX, 0);
  g_assert_true(has_action(mapper.update(200), ControllerAction::Down));
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, -22000);
  g_assert_true(has_action(mapper.update(250), ControllerAction::Up));
  mapper.axis(7, SDL_GAMEPAD_AXIS_LEFTY, 8999);
  g_assert_true(mapper.update(300).empty());
}

void test_dpad_arbitrates_over_stick() {
  ControllerMapper mapper;
  mapper.connect(2);
  mapper.axis(2, SDL_GAMEPAD_AXIS_LEFTX, 24000);
  g_assert_true(has_action(mapper.update(0), ControllerAction::Right));
  mapper.button(2, SDL_GAMEPAD_BUTTON_DPAD_UP, true);
  g_assert_true(has_action(mapper.update(10), ControllerAction::Up));
  mapper.button(2, SDL_GAMEPAD_BUTTON_DPAD_UP, false);
  g_assert_true(has_action(mapper.update(20), ControllerAction::Right));
}

void test_disconnect_and_reconnect_reset() {
  ControllerMapper mapper;
  mapper.connect(3);
  mapper.button(3, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
  g_assert_true(has_action(mapper.update(0), ControllerAction::Down));
  mapper.disconnect(3);
  g_assert_true(mapper.update(10).empty());
  mapper.connect(3);
  mapper.button(3, SDL_GAMEPAD_BUTTON_DPAD_DOWN, true);
  g_assert_true(has_action(mapper.update(20), ControllerAction::Down));
}

void test_repeat_resets_on_direction_change() {
  ControllerMapper mapper;
  ControllerState state;
  state.pressed[index(ControllerAction::Down)] = true;
  g_assert_cmpuint(mapper.update(state, 0).size(), ==, 1);
  state.pressed.fill(false);
  state.pressed[index(ControllerAction::Right)] = true;
  g_assert_true(has_action(mapper.update(state, 100), ControllerAction::Right));
  state.pressed.fill(false);
  g_assert_true(mapper.update(state, 110).empty());
  state.pressed[index(ControllerAction::Down)] = true;
  g_assert_true(has_action(mapper.update(state, 120), ControllerAction::Down));
}

void test_focus_geometry() {
  const std::vector<gameslauncher::FocusRect> rectangles = {
      {0, 0, 10, 10}, {20, 0, 10, 10}, {0, 20, 10, 10}, {20, 20, 10, 10}};
  g_assert_cmpint(gameslauncher::nearest_focus(
                      rectangles, 0, ControllerAction::Right),
                  ==, 1);
  g_assert_cmpint(gameslauncher::nearest_focus(
                      rectangles, 0, ControllerAction::Down),
                  ==, 2);
  g_assert_cmpint(gameslauncher::nearest_focus(
                      rectangles, 3, ControllerAction::Left),
                  ==, 2);
}

void test_grid_navigation() {
  using gameslauncher::grid_navigation_target;

  // Row-preserving moves: Down keeps the logical column.
  g_assert_cmpint(grid_navigation_target(5, 24, 4, 1, ControllerAction::Down),
                  ==, 9);
  g_assert_cmpint(grid_navigation_target(9, 24, 4, 1, ControllerAction::Up),
                  ==, 5);
  g_assert_cmpint(grid_navigation_target(5, 24, 4, 1, ControllerAction::Left),
                  ==, 4);
  g_assert_cmpint(grid_navigation_target(5, 24, 4, 1, ControllerAction::Right),
                  ==, 6);

  // Row edges are boundaries.
  g_assert_cmpint(grid_navigation_target(4, 24, 4, 0, ControllerAction::Left),
                  ==, -1);
  g_assert_cmpint(grid_navigation_target(7, 24, 4, 3, ControllerAction::Right),
                  ==, -1);

  // Top and bottom boundaries report -1 so the state machine can transition.
  g_assert_cmpint(grid_navigation_target(2, 24, 4, 2, ControllerAction::Up),
                  ==, -1);
  g_assert_cmpint(grid_navigation_target(22, 24, 4, 2, ControllerAction::Down),
                  ==, -1);

  // An incomplete last row clamps to its final tile.
  for (const unsigned int columns : {2U, 3U, 5U, 12U}) {
    const unsigned int count = columns * 2 + 1;
    g_assert_cmpint(
        grid_navigation_target(columns * 2 - 1, count, columns, columns - 1,
                               ControllerAction::Down),
        ==, static_cast<int>(count - 1));
  }

  unsigned int current = 0;
  for (unsigned int repeat = 0; repeat < 100; ++repeat) {
    const int next =
        grid_navigation_target(current, 47, 5, current % 5, ControllerAction::Down);
    if (next < 0) {
      break;
    }
    current = static_cast<unsigned int>(next);
  }
  g_assert_cmpuint(current, ==, 45);
}

void test_synthetic_sdl_event_reaches_controller() {
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
    g_test_skip("SDL gamepad subsystem unavailable");
    return;
  }
  {
    Controller controller;
    std::vector<ControllerAction> actions;
    sigc::connection connection = controller.signal_action().connect(
        [&actions](ControllerAction action) { actions.push_back(action); });

    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    event.gbutton.which = 0;
    event.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    event.gbutton.down = true;
    if (!SDL_PushEvent(&event)) {
      connection.disconnect();
      SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
      g_test_skip("SDL queue unavailable");
      return;
    }

    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(500);
    while (actions.empty() && std::chrono::steady_clock::now() < deadline) {
      while (g_main_context_iteration(nullptr, false)) {
      }
      g_usleep(2'000);
    }
    connection.disconnect();
    g_assert_true(has_action(actions, ControllerAction::Activate));
  }
  SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

bool g_pump_pushed = false;

void push_button_during_pump() {
  SDL_Event event{};
  event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  event.gbutton.which = 7;
  event.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
  event.gbutton.down = true;
  g_pump_pushed = SDL_PushEvent(&event);
}

void noop_pump() {}

// A real HIDAPI device is unavailable in CI, so the injected pump stands in for
// SDL_PumpEvents: if the drain ran first, the queue would still be empty.
void test_pump_runs_before_drain() {
  if (!SDL_InitSubSystem(SDL_INIT_EVENTS)) {
    g_test_skip("SDL event subsystem unavailable");
    return;
  }
  g_pump_pushed = false;
  SDL_Event events[4];
  const int count = gameslauncher::pump_and_drain_gamepad_events(
      events, 4, push_button_during_pump);
  g_assert_true(g_pump_pushed);
  g_assert_cmpint(count, ==, 1);
  g_assert_cmpint(events[0].type, ==, SDL_EVENT_GAMEPAD_BUTTON_DOWN);
  g_assert_cmpint(events[0].gbutton.button, ==, SDL_GAMEPAD_BUTTON_SOUTH);
  g_assert_cmpint(
      gameslauncher::pump_and_drain_gamepad_events(events, 4, noop_pump), ==, 0);
  SDL_QuitSubSystem(SDL_INIT_EVENTS);
}

void test_input_watchdog_warns_once() {
  ControllerInputWatchdog watchdog;
  watchdog.opened(1000);
  g_assert_false(
      watchdog.take_warning(1000 + ControllerInputWatchdog::kGraceMs - 1));
  g_assert_true(watchdog.take_warning(1000 + ControllerInputWatchdog::kGraceMs));
  // Warned once: later polls stay quiet.
  g_assert_false(
      watchdog.take_warning(1000 + ControllerInputWatchdog::kGraceMs + 16));

  watchdog.closed();
  watchdog.opened(10'000);
  watchdog.input();
  g_assert_false(watchdog.take_warning(70'000));
  // A second controller opening must not re-arm the warning after input.
  watchdog.opened(11'000);
  g_assert_false(
      watchdog.take_warning(11'000 + ControllerInputWatchdog::kGraceMs));

  // Disconnect and reconnect with no input re-arms the watchdog.
  watchdog.closed();
  watchdog.opened(20'000);
  g_assert_false(
      watchdog.take_warning(20'000 + ControllerInputWatchdog::kGraceMs - 1));
  g_assert_true(
      watchdog.take_warning(20'000 + ControllerInputWatchdog::kGraceMs));
}

void test_diagnostics_summary_and_notice() {
  ControllerDiagnostics diagnostics;
  diagnostics.initialized = true;
  diagnostics.detected = 2;
  diagnostics.opened = 1;
  diagnostics.failed = 1;
  diagnostics.error = "Permission denied";

  const std::string summary =
      gameslauncher::controller_diagnostics_summary(diagnostics);
  g_assert_nonnull(strstr(summary.c_str(), "detected=2"));
  g_assert_nonnull(strstr(summary.c_str(), "opened=1"));
  g_assert_nonnull(strstr(summary.c_str(), "failed=1"));
  g_assert_nonnull(strstr(summary.c_str(), "Permission denied"));
  g_assert_true(gameslauncher::controller_diagnostics_notice(diagnostics).empty());

  diagnostics.opened = 0;
  const std::string unopened =
      gameslauncher::controller_diagnostics_notice(diagnostics);
  g_assert_nonnull(strstr(unopened.c_str(), "could not be opened"));
  g_assert_nonnull(strstr(unopened.c_str(), "Steam Input"));
  g_assert_nonnull(strstr(unopened.c_str(), "permissions"));
  g_assert_nonnull(strstr(unopened.c_str(), "Permission denied"));

  diagnostics.detected = 0;
  diagnostics.failed = 0;
  diagnostics.error.clear();
  const std::string absent =
      gameslauncher::controller_diagnostics_notice(diagnostics);
  g_assert_nonnull(strstr(absent.c_str(), "No controller detected"));
  g_assert_nonnull(strstr(absent.c_str(), "Steam Input"));

  diagnostics.initialized = false;
  diagnostics.error = "SDL unavailable";
  const std::string failed =
      gameslauncher::controller_diagnostics_notice(diagnostics);
  g_assert_nonnull(strstr(failed.c_str(), "could not start"));
  g_assert_nonnull(strstr(failed.c_str(), "SDL unavailable"));
  g_assert_nonnull(
      strstr(gameslauncher::controller_diagnostics_summary(diagnostics).c_str(),
             "SDL gamepad unavailable"));
}

} // namespace

int main(int argc, char** argv) {
  g_test_init(&argc, &argv, nullptr);
  g_test_add_func("/controller/dead-zone", test_dead_zone_and_mapping);
  g_test_add_func("/controller/button-mapping", test_complete_button_mapping);
  g_test_add_func("/controller/trigger-thresholds",
                  test_trigger_axes_have_press_and_release_thresholds);
  g_test_add_func("/controller/stick-clicks", test_stick_clicks_and_right_stick);
  g_test_add_func("/controller/no-repeat", test_non_directional_actions_do_not_repeat);
  g_test_add_func("/controller/repeat", test_repeat_is_bounded);
  g_test_add_func("/controller/queued-transition", test_queued_button_transition);
  g_test_add_func("/controller/dominant-axis", test_dominant_axis_hysteresis);
  g_test_add_func("/controller/dpad-arbitration", test_dpad_arbitrates_over_stick);
  g_test_add_func("/controller/reconnect", test_disconnect_and_reconnect_reset);
  g_test_add_func("/controller/repeat-reset", test_repeat_resets_on_direction_change);
  g_test_add_func("/controller/focus-geometry", test_focus_geometry);
  g_test_add_func("/controller/grid-navigation", test_grid_navigation);
  g_test_add_func("/controller/synthetic-sdl-event",
                  test_synthetic_sdl_event_reaches_controller);
  g_test_add_func("/controller/pump-before-drain", test_pump_runs_before_drain);
  g_test_add_func("/controller/input-watchdog", test_input_watchdog_warns_once);
  g_test_add_func("/controller/diagnostics", test_diagnostics_summary_and_notice);
  return g_test_run();
}
