#include "platform/controller.h"

#include <SDL3/SDL.h>
#include <glib.h>
#include <glibmm/main.h>

#include <algorithm>
#include <utility>

namespace gameslauncher {
namespace {

constexpr std::uint64_t kInitialRepeatMs = 350;
constexpr std::uint64_t kRepeatMs = 110;

std::size_t index(ControllerAction action) {
  return static_cast<std::size_t>(action);
}

} // namespace

ControllerState ControllerMapper::map(std::int16_t x, std::int16_t y,
                                      const std::array<bool, 15>& buttons) {
  ControllerState state;
  state.pressed[index(ControllerAction::Up)] =
      buttons[SDL_GAMEPAD_BUTTON_DPAD_UP] || y < -kDeadZone;
  state.pressed[index(ControllerAction::Down)] =
      buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN] || y > kDeadZone;
  state.pressed[index(ControllerAction::Left)] =
      buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT] || x < -kDeadZone;
  state.pressed[index(ControllerAction::Right)] =
      buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT] || x > kDeadZone;
  state.pressed[index(ControllerAction::Activate)] = buttons[SDL_GAMEPAD_BUTTON_SOUTH];
  state.pressed[index(ControllerAction::Back)] = buttons[SDL_GAMEPAD_BUTTON_EAST];
  state.pressed[index(ControllerAction::Previous)] =
      buttons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER];
  state.pressed[index(ControllerAction::Next)] =
      buttons[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER];
  state.pressed[index(ControllerAction::Menu)] = buttons[SDL_GAMEPAD_BUTTON_START];
  return state;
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
  refresh_gamepads();
  m_poll = Glib::signal_timeout().connect(sigc::mem_fun(*this, &Controller::poll), 16);
}

Controller::~Controller() {
  m_poll.disconnect();
  for (SDL_Gamepad* gamepad : m_gamepads) {
    SDL_CloseGamepad(gamepad);
  }
  SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

void Controller::refresh_gamepads() {
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  std::vector<SDL_Gamepad*> current;
  std::vector<SDL_JoystickID> seen;
  current.reserve(static_cast<std::size_t>(std::max(count, 0)));
  seen.reserve(static_cast<std::size_t>(std::max(count, 0)));
  for (int i = 0; i < count; ++i) {
    seen.push_back(ids[i]);
    if (SDL_Gamepad* gamepad = SDL_GetGamepadFromID(ids[i])) {
      const auto found = std::find(m_gamepads.begin(), m_gamepads.end(), gamepad);
      if (found != m_gamepads.end()) {
        current.push_back(gamepad);
      }
    } else if (SDL_Gamepad* gamepad = SDL_OpenGamepad(ids[i])) {
      current.push_back(gamepad);
      std::erase(m_open_failures, ids[i]);
    } else if (std::find(m_open_failures.begin(), m_open_failures.end(), ids[i]) ==
               m_open_failures.end()) {
      g_warning("Could not open SDL gamepad %u: %s", ids[i], SDL_GetError());
      m_open_failures.push_back(ids[i]);
    }
  }
  SDL_free(ids);
  std::erase_if(m_open_failures, [&seen](SDL_JoystickID id) {
    return std::find(seen.begin(), seen.end(), id) == seen.end();
  });
  for (SDL_Gamepad* gamepad : m_gamepads) {
    if (std::find(current.begin(), current.end(), gamepad) == current.end()) {
      SDL_CloseGamepad(gamepad);
    }
  }
  m_gamepads = std::move(current);
}

bool Controller::poll() {
  SDL_UpdateGamepads();
  const std::uint64_t now = SDL_GetTicks();
  if (now - m_last_refresh >= 1000) {
    refresh_gamepads();
    m_last_refresh = now;
  }
  ControllerState combined;
  for (SDL_Gamepad* gamepad : m_gamepads) {
    std::array<bool, 15> buttons{};
    for (int i = 0; i < static_cast<int>(buttons.size()); ++i) {
      buttons[static_cast<std::size_t>(i)] =
          SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(i));
    }
    const ControllerState state =
        ControllerMapper::map(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX),
                              SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTY),
                              buttons);
    for (std::size_t i = 0; i < combined.pressed.size(); ++i) {
      combined.pressed[i] = combined.pressed[i] || state.pressed[i];
    }
  }
  for (ControllerAction action : m_mapper.update(combined, now)) {
    m_action.emit(action);
  }
  return true;
}

} // namespace gameslauncher
