#pragma once

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <sigc++/connection.h>
#include <sigc++/signal.h>

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gameslauncher {

// Startup snapshot of SDL gamepad setup. A complete no-input failure has to be
// distinguishable from a navigation bug, so the summary names counts and the
// SDL error detail.
struct ControllerDiagnostics {
  bool initialized = false;
  int detected = 0;
  int opened = 0;
  int failed = 0;
  std::string error;
};

[[nodiscard]] std::string controller_diagnostics_summary(
    const ControllerDiagnostics& diagnostics);

// Empty when at least one controller opened; otherwise a concise, non-modal
// notice explaining that SDL, Steam Input or permissions may be the cause.
[[nodiscard]] std::string controller_diagnostics_notice(
    const ControllerDiagnostics& diagnostics);

// Warns once when a gamepad stays open without any button or axis event.
class ControllerInputWatchdog {
public:
  static constexpr std::uint64_t kGraceMs = 5000;

  void opened(std::uint64_t now_ms);
  void input();
  void closed();
  // True at most once per open session, once the grace period has elapsed.
  [[nodiscard]] bool take_warning(std::uint64_t now_ms);

private:
  bool m_armed = false;
  bool m_input_seen = false;
  bool m_warned = false;
  std::uint64_t m_opened_at = 0;
};

// Generates pending SDL events and then drains one batch of gamepad events.
// The pump runs first because HIDAPI controller input is only produced during
// SDL_PumpEvents; the callback is a seam so tests can prove that ordering.
using ControllerEventPump = void (*)();
int pump_and_drain_gamepad_events(SDL_Event* events, int capacity,
                                  ControllerEventPump pump);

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
  [[nodiscard]] const ControllerDiagnostics& diagnostics() const {
    return m_diagnostics;
  }

private:
  bool poll();
  void open_gamepad(SDL_JoystickID id);
  void close_gamepad(SDL_JoystickID id);

  std::map<SDL_JoystickID, SDL_Gamepad*> m_gamepads;
  std::vector<SDL_JoystickID> m_open_failures;
  ControllerDiagnostics m_diagnostics;
  ControllerMapper m_mapper;
  ControllerInputWatchdog m_watchdog;
  sigc::connection m_poll;
  sigc::signal<void(ControllerAction)> m_action;
};

} // namespace gameslauncher
