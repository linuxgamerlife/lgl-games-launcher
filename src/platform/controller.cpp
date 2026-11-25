#include "platform/controller.h"

#include <SDL3/SDL.h>
#include <glib.h>
#include <glibmm/main.h>

#include <algorithm>
#include <utility>

namespace gameslauncher {
namespace {

std::string sdl_error_detail() {
  const char* error = SDL_GetError();
  return error != nullptr && error[0] != '\0' ? std::string(error) : std::string();
}

std::size_t index(ControllerAction action) {
  return static_cast<std::size_t>(action);
}

struct ButtonBinding {
  SDL_GamepadButton button;
  ControllerAction action = ControllerAction::Count;
};

// Guide, touchpad, paddles and other misc buttons are deliberately unmapped.
constexpr ButtonBinding kButtonBindings[] = {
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
};

void apply_buttons(ControllerState& state,
                   const std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>& buttons) {
  for (const ButtonBinding& binding : kButtonBindings) {
    if (buttons[static_cast<std::size_t>(binding.button)]) {
      state.pressed[index(binding.action)] = true;
    }
  }
}

// Triggers are axes, so they use press/release thresholds and never repeat.
bool trigger_pressed(std::int16_t value, bool held) {
  return value >=
         (held ? ControllerMapper::kTriggerReleaseThreshold
               : ControllerMapper::kTriggerPressThreshold);
}

void apply_triggers(ControllerState& state, std::int16_t left_trigger,
                    std::int16_t right_trigger, bool left_held, bool right_held) {
  state.pressed[index(ControllerAction::PageUp)] =
      trigger_pressed(left_trigger, left_held);
  state.pressed[index(ControllerAction::PageDown)] =
      trigger_pressed(right_trigger, right_held);
}

} // namespace

ControllerState ControllerMapper::map(
    std::int16_t x, std::int16_t y,
    const std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>& buttons,
    std::int16_t left_trigger, std::int16_t right_trigger) {
  ControllerState state;
  ControllerAction direction = ControllerAction::Count;
  if (buttons[SDL_GAMEPAD_BUTTON_DPAD_UP]) {
    direction = ControllerAction::Up;
  } else if (buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN]) {
    direction = ControllerAction::Down;
  } else if (buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT]) {
    direction = ControllerAction::Left;
  } else if (buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT]) {
    direction = ControllerAction::Right;
  } else if (std::max(std::abs(static_cast<int>(x)),
                      std::abs(static_cast<int>(y))) > kActivationThreshold) {
    if (std::abs(static_cast<int>(x)) > std::abs(static_cast<int>(y))) {
      direction = x < 0 ? ControllerAction::Left : ControllerAction::Right;
    } else {
      direction = y < 0 ? ControllerAction::Up : ControllerAction::Down;
    }
  }
  if (direction != ControllerAction::Count) {
    state.pressed[index(direction)] = true;
  }
  apply_buttons(state, buttons);
  apply_triggers(state, std::max<std::int16_t>(left_trigger, 0),
                 std::max<std::int16_t>(right_trigger, 0), false, false);
  return state;
}

void ControllerMapper::connect(SDL_JoystickID id) { m_devices.try_emplace(id); }

void ControllerMapper::disconnect(SDL_JoystickID id) {
  m_devices.erase(id);
  if (m_devices.empty()) {
    m_stick_direction = ControllerAction::Count;
    m_left_trigger_held = false;
    m_right_trigger_held = false;
  }
}

void ControllerMapper::button(SDL_JoystickID id, SDL_GamepadButton button_value,
                              bool pressed) {
  if (button_value >= 0 && button_value < SDL_GAMEPAD_BUTTON_COUNT) {
    m_devices[id].buttons[static_cast<std::size_t>(button_value)] = pressed;
  }
}

void ControllerMapper::axis(SDL_JoystickID id, SDL_GamepadAxis axis_value,
                            std::int16_t value) {
  DeviceState& device = m_devices[id];
  if (axis_value == SDL_GAMEPAD_AXIS_LEFTX) {
    device.x = value;
  } else if (axis_value == SDL_GAMEPAD_AXIS_LEFTY) {
    device.y = value;
  } else if (axis_value == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
    device.left_trigger = value;
  } else if (axis_value == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
    device.right_trigger = value;
  }
}

ControllerState ControllerMapper::combined_state() {
  ControllerState state;
  std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
  int strongest_x = 0;
  int strongest_y = 0;
  int left_trigger = 0;
  int right_trigger = 0;
  for (const auto& [id, device] : m_devices) {
    (void)id;
    for (std::size_t i = 0; i < buttons.size(); ++i) {
      buttons[i] = buttons[i] || device.buttons[i];
    }
    if (std::abs(static_cast<int>(device.x)) > std::abs(strongest_x)) {
      strongest_x = device.x;
    }
    if (std::abs(static_cast<int>(device.y)) > std::abs(strongest_y)) {
      strongest_y = device.y;
    }
    left_trigger = std::max(left_trigger, static_cast<int>(device.left_trigger));
    right_trigger = std::max(right_trigger, static_cast<int>(device.right_trigger));
  }

  ControllerAction dpad = ControllerAction::Count;
  if (buttons[SDL_GAMEPAD_BUTTON_DPAD_UP]) {
    dpad = ControllerAction::Up;
  } else if (buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN]) {
    dpad = ControllerAction::Down;
  } else if (buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT]) {
    dpad = ControllerAction::Left;
  } else if (buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT]) {
    dpad = ControllerAction::Right;
  }

  const int abs_x = std::abs(strongest_x);
  const int abs_y = std::abs(strongest_y);
  if (abs_x < kReleaseThreshold && abs_y < kReleaseThreshold) {
    m_stick_direction = ControllerAction::Count;
  } else if (m_stick_direction == ControllerAction::Count) {
    if (std::max(abs_x, abs_y) > kActivationThreshold) {
      m_stick_direction =
          abs_x > abs_y
              ? (strongest_x < 0 ? ControllerAction::Left : ControllerAction::Right)
              : (strongest_y < 0 ? ControllerAction::Up : ControllerAction::Down);
    }
  } else {
    const bool horizontal = m_stick_direction == ControllerAction::Left ||
                            m_stick_direction == ControllerAction::Right;
    const int locked = horizontal ? abs_x : abs_y;
    const int other = horizontal ? abs_y : abs_x;
    const bool reversed =
        (m_stick_direction == ControllerAction::Left &&
         strongest_x > kActivationThreshold) ||
        (m_stick_direction == ControllerAction::Right &&
         strongest_x < -kActivationThreshold) ||
        (m_stick_direction == ControllerAction::Up &&
         strongest_y > kActivationThreshold) ||
        (m_stick_direction == ControllerAction::Down &&
         strongest_y < -kActivationThreshold);
    if (reversed) {
      m_stick_direction =
          horizontal
              ? (strongest_x < 0 ? ControllerAction::Left : ControllerAction::Right)
              : (strongest_y < 0 ? ControllerAction::Up : ControllerAction::Down);
    } else if (locked < kReleaseThreshold && other > kActivationThreshold &&
        other > locked + kCrossoverMargin) {
      m_stick_direction =
          horizontal
              ? (strongest_y < 0 ? ControllerAction::Up : ControllerAction::Down)
              : (strongest_x < 0 ? ControllerAction::Left : ControllerAction::Right);
    }
  }
  const ControllerAction direction =
      dpad != ControllerAction::Count ? dpad : m_stick_direction;
  if (direction != ControllerAction::Count) {
    state.pressed[index(direction)] = true;
  }
  apply_buttons(state, buttons);

  const std::int16_t left = static_cast<std::int16_t>(left_trigger);
  const std::int16_t right = static_cast<std::int16_t>(right_trigger);
  apply_triggers(state, left, right, m_left_trigger_held, m_right_trigger_held);
  m_left_trigger_held = trigger_pressed(left, m_left_trigger_held);
  m_right_trigger_held = trigger_pressed(right, m_right_trigger_held);
  return state;
}

std::vector<ControllerAction> ControllerMapper::update(std::uint64_t now_ms) {
  return update(combined_state(), now_ms);
}

std::vector<ControllerAction> ControllerMapper::update(const ControllerState& state,
                                                       std::uint64_t now_ms) {
  std::vector<ControllerAction> actions;
  for (std::size_t i = 0; i < m_previous.size(); ++i) {
    const bool directional = i <= index(ControllerAction::Right);
    if (state.pressed[i] && !m_previous[i]) {
      actions.push_back(static_cast<ControllerAction>(i));
      m_repeat_at[i] = directional ? now_ms + kInitialRepeatMs : 0;
    } else if (state.pressed[i] && directional && now_ms >= m_repeat_at[i]) {
      actions.push_back(static_cast<ControllerAction>(i));
      m_repeat_at[i] = now_ms + kRepeatMs;
    } else if (!state.pressed[i]) {
      m_repeat_at[i] = 0;
    }
    m_previous[i] = state.pressed[i];
  }
  return actions;
}

std::string controller_diagnostics_summary(
    const ControllerDiagnostics& diagnostics) {
  std::string summary =
      diagnostics.initialized ? "SDL gamepad ready" : "SDL gamepad unavailable";
  summary += ": detected=" + std::to_string(diagnostics.detected) +
             " opened=" + std::to_string(diagnostics.opened) +
             " failed=" + std::to_string(diagnostics.failed);
  if (!diagnostics.error.empty()) {
    summary += "; " + diagnostics.error;
  }
  return summary;
}

std::string controller_diagnostics_notice(
    const ControllerDiagnostics& diagnostics) {
  if (diagnostics.initialized && diagnostics.opened > 0) {
    return {};
  }
  const std::string hint =
      " If a controller is connected, Steam Input or device permissions may be "
      "holding or blocking it.";
  if (!diagnostics.initialized) {
    std::string notice = "Controller support could not start";
    if (!diagnostics.error.empty()) {
      notice += ": " + diagnostics.error;
    }
    return notice + "." + hint;
  }
  if (diagnostics.detected == 0) {
    return "No controller detected." + hint;
  }
  std::string notice = "Controller detected but could not be opened";
  if (!diagnostics.error.empty()) {
    notice += ": " + diagnostics.error;
  }
  return notice + "." + hint;
}

void ControllerInputWatchdog::opened(std::uint64_t now_ms) {
  if (m_input_seen) {
    return;
  }
  // A controller that appears before any input restarts the grace period.
  m_armed = true;
  m_opened_at = now_ms;
  m_warned = false;
}

void ControllerInputWatchdog::input() { m_input_seen = true; }

void ControllerInputWatchdog::closed() {
  m_armed = false;
  m_input_seen = false;
  m_warned = false;
  m_opened_at = 0;
}

bool ControllerInputWatchdog::take_warning(std::uint64_t now_ms) {
  if (!m_armed || m_input_seen || m_warned ||
      now_ms - m_opened_at < kGraceMs) {
    return false;
  }
  m_warned = true;
  return true;
}

int pump_and_drain_gamepad_events(SDL_Event* events, int capacity,
                                  ControllerEventPump pump) {
  if (pump != nullptr) {
    pump();
  }
  return SDL_PeepEvents(events, capacity, SDL_GETEVENT,
                        SDL_EVENT_GAMEPAD_AXIS_MOTION,
                        SDL_EVENT_GAMEPAD_UPDATE_COMPLETE);
}

Controller::Controller() {
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
    m_diagnostics.error = sdl_error_detail();
    g_warning("Could not initialize SDL gamepad support: %s", SDL_GetError());
    g_message("%s", controller_diagnostics_summary(m_diagnostics).c_str());
    return;
  }
  m_diagnostics.initialized = true;
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  m_diagnostics.detected = count;
  for (int i = 0; i < count; ++i) {
    open_gamepad(ids[i]);
  }
  SDL_free(ids);
  m_diagnostics.opened = static_cast<int>(m_gamepads.size());
  m_diagnostics.failed = static_cast<int>(m_open_failures.size());
  g_message("%s", controller_diagnostics_summary(m_diagnostics).c_str());
  m_poll = Glib::signal_timeout().connect(sigc::mem_fun(*this, &Controller::poll), 16);
}

Controller::~Controller() {
  m_poll.disconnect();
  for (const auto& [id, gamepad] : m_gamepads) {
    (void)id;
    SDL_CloseGamepad(gamepad);
  }
  SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

void Controller::open_gamepad(SDL_JoystickID id) {
  if (m_gamepads.contains(id)) {
    return;
  }
  if (SDL_Gamepad* gamepad = SDL_OpenGamepad(id)) {
    m_gamepads.emplace(id, gamepad);
    m_mapper.connect(id);
    m_watchdog.opened(SDL_GetTicks());
    std::erase(m_open_failures, id);
  } else if (std::find(m_open_failures.begin(), m_open_failures.end(), id) ==
             m_open_failures.end()) {
    const std::string detail = sdl_error_detail();
    if (m_diagnostics.error.empty()) {
      m_diagnostics.error = detail;
    }
    g_warning("Could not open SDL gamepad %u: %s", id, SDL_GetError());
    m_open_failures.push_back(id);
  }
}

void Controller::close_gamepad(SDL_JoystickID id) {
  const auto found = m_gamepads.find(id);
  if (found != m_gamepads.end()) {
    SDL_CloseGamepad(found->second);
    m_gamepads.erase(found);
  }
  m_mapper.disconnect(id);
  if (m_gamepads.empty()) {
    m_watchdog.closed();
  }
  // Keep the failure record so a reconnect loop does not repeat the warning.
  // A successful open clears it.
}

bool Controller::poll() {
  const std::uint64_t now = SDL_GetTicks();
  SDL_Event events[32];
  int count = pump_and_drain_gamepad_events(events, 32, SDL_PumpEvents);
  while (count > 0) {
    for (int i = 0; i < count; ++i) {
      const SDL_Event& event = events[i];
      if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
        open_gamepad(event.gdevice.which);
      } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        close_gamepad(event.gdevice.which);
        (void)m_mapper.update(now);
      } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                 event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        m_watchdog.input();
        m_mapper.button(event.gbutton.which,
                        static_cast<SDL_GamepadButton>(event.gbutton.button),
                        event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        for (ControllerAction action : m_mapper.update(now)) {
          m_action.emit(action);
        }
      } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        m_watchdog.input();
        m_mapper.axis(event.gaxis.which,
                      static_cast<SDL_GamepadAxis>(event.gaxis.axis),
                      event.gaxis.value);
      }
    }
    if (count < 32) {
      break;
    }
    count = SDL_PeepEvents(events, 32, SDL_GETEVENT,
                           SDL_EVENT_GAMEPAD_AXIS_MOTION,
                           SDL_EVENT_GAMEPAD_UPDATE_COMPLETE);
  }
  if (m_watchdog.take_warning(now)) {
    g_warning("Controller is open but no gamepad input events have arrived "
              "after %u s; SDL event pumping or Steam Input may be at fault",
              static_cast<unsigned>(ControllerInputWatchdog::kGraceMs / 1000));
  }
  for (ControllerAction action : m_mapper.update(now)) {
    m_action.emit(action);
  }
  return true;
}

} // namespace gameslauncher
