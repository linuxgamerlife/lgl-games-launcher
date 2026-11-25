#include "platform/controller.h"

#include <SDL3/SDL.h>
#include <glib.h>
#include <glibmm/main.h>

#include <algorithm>
#include <utility>

namespace gameslauncher {
namespace {

std::size_t index(ControllerAction action) {
  return static_cast<std::size_t>(action);
}

} // namespace

ControllerState ControllerMapper::map(std::int16_t x, std::int16_t y,
                                      const std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>& buttons) {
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
  state.pressed[index(ControllerAction::Activate)] = buttons[SDL_GAMEPAD_BUTTON_SOUTH];
  state.pressed[index(ControllerAction::Back)] = buttons[SDL_GAMEPAD_BUTTON_EAST];
  state.pressed[index(ControllerAction::Previous)] =
      buttons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER];
  state.pressed[index(ControllerAction::Next)] =
      buttons[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER];
  state.pressed[index(ControllerAction::Menu)] = buttons[SDL_GAMEPAD_BUTTON_START];
  return state;
}

void ControllerMapper::connect(SDL_JoystickID id) { m_devices.try_emplace(id); }

void ControllerMapper::disconnect(SDL_JoystickID id) {
  m_devices.erase(id);
  if (m_devices.empty()) {
    m_stick_direction = ControllerAction::Count;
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
  }
}

ControllerState ControllerMapper::combined_state() {
  ControllerState state;
  std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
  int strongest_x = 0;
  int strongest_y = 0;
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
  state.pressed[index(ControllerAction::Activate)] =
      buttons[SDL_GAMEPAD_BUTTON_SOUTH];
  state.pressed[index(ControllerAction::Back)] = buttons[SDL_GAMEPAD_BUTTON_EAST];
  state.pressed[index(ControllerAction::Previous)] =
      buttons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER];
  state.pressed[index(ControllerAction::Next)] =
      buttons[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER];
  state.pressed[index(ControllerAction::Menu)] = buttons[SDL_GAMEPAD_BUTTON_START];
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

Controller::Controller() {
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
    g_warning("Could not initialize SDL gamepad support: %s", SDL_GetError());
    return;
  }
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  for (int i = 0; i < count; ++i) {
    open_gamepad(ids[i]);
  }
  SDL_free(ids);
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
    std::erase(m_open_failures, id);
  } else if (std::find(m_open_failures.begin(), m_open_failures.end(), id) ==
             m_open_failures.end()) {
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
  std::erase(m_open_failures, id);
}

bool Controller::poll() {
  const std::uint64_t now = SDL_GetTicks();
  SDL_Event events[32];
  int count = 0;
  do {
    count = SDL_PeepEvents(events, 32, SDL_GETEVENT, SDL_EVENT_GAMEPAD_AXIS_MOTION,
                           SDL_EVENT_GAMEPAD_UPDATE_COMPLETE);
    for (int i = 0; i < count; ++i) {
      const SDL_Event& event = events[i];
      if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
        open_gamepad(event.gdevice.which);
      } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
        close_gamepad(event.gdevice.which);
        (void)m_mapper.update(now);
      } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                 event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        m_mapper.button(event.gbutton.which,
                        static_cast<SDL_GamepadButton>(event.gbutton.button),
                        event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        for (ControllerAction action : m_mapper.update(now)) {
          m_action.emit(action);
        }
      } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        m_mapper.axis(event.gaxis.which,
                      static_cast<SDL_GamepadAxis>(event.gaxis.axis),
                      event.gaxis.value);
      }
    }
  } while (count == 32);
  for (ControllerAction action : m_mapper.update(now)) {
    m_action.emit(action);
  }
  return true;
}

} // namespace gameslauncher
