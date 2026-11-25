#pragma once

#include <SDL3/SDL_gamepad.h>
#include <sigc++/connection.h>
#include <sigc++/signal.h>

#include <array>
#include <cstdint>
#include <vector>

namespace gameslauncher {

enum class ControllerAction {
  Up,
  Down,
  Left,
  Right,
  Activate,
  Back,
  Previous,
  Next,
  Menu,
  Count
};

struct ControllerState {
  std::array<bool, static_cast<std::size_t>(ControllerAction::Count)> pressed{};
};

class ControllerMapper {
public:
  static constexpr std::int16_t kDeadZone = 12000;

  [[nodiscard]] static ControllerState map(std::int16_t x, std::int16_t y,
                                           const std::array<bool, 15>& buttons);
  [[nodiscard]] std::vector<ControllerAction> update(const ControllerState& state,
                                                     std::uint64_t now_ms);

private:
  std::array<bool, static_cast<std::size_t>(ControllerAction::Count)> m_previous{};
  std::array<std::uint64_t, static_cast<std::size_t>(ControllerAction::Count)> m_repeat_at{};
};

class Controller {
public:
  Controller();
  ~Controller();

  Controller(const Controller&) = delete;
  Controller& operator=(const Controller&) = delete;

  sigc::signal<void(ControllerAction)>& signal_action() { return m_action; }

private:
  bool poll();
  void refresh_gamepads();

  std::vector<SDL_Gamepad*> m_gamepads;
  std::vector<SDL_JoystickID> m_open_failures;
  ControllerMapper m_mapper;
  sigc::connection m_poll;
  std::uint64_t m_last_refresh = 0;
  sigc::signal<void(ControllerAction)> m_action;
};

} // namespace gameslauncher
