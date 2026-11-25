#pragma once

#include <SDL3/SDL_gamepad.h>
#include <sigc++/connection.h>
#include <sigc++/signal.h>

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace gameslauncher {

// Every controller action the window understands. `Count` is not an action.
// The four directions stay first: held repeat applies to them only.
enum class ControllerAction {
  Up,
  Down,
  Left,
  Right,
  Activate,   // A / South: activate, toggle, open, confirm
  Back,       // B / East: dismiss, cancel, go back
  Secondary,  // X / West: contextual secondary action, Favourite on a tile
  Search,     // Y / North: focus Search
  Previous,   // LB: history back
  Next,       // RB: history forward
  PageUp,     // LT: viewport page up / large slider step
  PageDown,   // RT: viewport page down / large slider step
  Filters,    // Select / View: focus the filter controls
  Home,       // L3: existing Home behaviour
  Details,    // R3: details for the selected game
  Menu,       // Start: open or close the application menu
  Count
};

struct ControllerState {
  std::array<bool, static_cast<std::size_t>(ControllerAction::Count)> pressed{};
};

class ControllerMapper {
public:
  static constexpr std::int16_t kActivationThreshold = 16000;
  static constexpr std::int16_t kReleaseThreshold = 9000;
  static constexpr std::int16_t kCrossoverMargin = 5000;
  static constexpr std::int16_t kTriggerPressThreshold = 16000;
  static constexpr std::int16_t kTriggerReleaseThreshold = 9000;
  static constexpr std::uint64_t kInitialRepeatMs = 350;
  static constexpr std::uint64_t kRepeatMs = 110;

  [[nodiscard]] static ControllerState map(
      std::int16_t x, std::int16_t y,
      const std::array<bool, SDL_GAMEPAD_BUTTON_COUNT>& buttons,
      std::int16_t left_trigger = 0, std::int16_t right_trigger = 0);
  void connect(SDL_JoystickID id);
  void disconnect(SDL_JoystickID id);
  void button(SDL_JoystickID id, SDL_GamepadButton button, bool pressed);
  void axis(SDL_JoystickID id, SDL_GamepadAxis axis, std::int16_t value);
  [[nodiscard]] std::vector<ControllerAction> update(const ControllerState& state,
                                                     std::uint64_t now_ms);
  [[nodiscard]] std::vector<ControllerAction> update(std::uint64_t now_ms);

private:
  struct DeviceState {
    std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
    std::int16_t x = 0;
    std::int16_t y = 0;
    std::int16_t left_trigger = 0;
    std::int16_t right_trigger = 0;
  };

  [[nodiscard]] ControllerState combined_state();

  std::map<SDL_JoystickID, DeviceState> m_devices;
  std::array<bool, static_cast<std::size_t>(ControllerAction::Count)> m_previous{};
  std::array<std::uint64_t, static_cast<std::size_t>(ControllerAction::Count)> m_repeat_at{};
  ControllerAction m_stick_direction = ControllerAction::Count;
  bool m_left_trigger_held = false;
  bool m_right_trigger_held = false;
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
  void open_gamepad(SDL_JoystickID id);
  void close_gamepad(SDL_JoystickID id);

  std::map<SDL_JoystickID, SDL_Gamepad*> m_gamepads;
  std::vector<SDL_JoystickID> m_open_failures;
  ControllerMapper m_mapper;
  sigc::connection m_poll;
  sigc::signal<void(ControllerAction)> m_action;
};

} // namespace gameslauncher
