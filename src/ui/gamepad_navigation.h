#pragma once

#include "platform/controller.h"
#include "ui/navigation_debug.h"

#include <gtkmm/widget.h>
#include <sigc++/signal.h>
#include <sigc++/trackable.h>

#include <string>
#include <vector>

namespace gameslauncher {

class LibraryView;
class DetailsView;

struct FocusRect {
  double x;
  double y;
  double width;
  double height;
};

[[nodiscard]] int nearest_focus(const std::vector<FocusRect>& rectangles, int current,
                                 ControllerAction direction);

// Returns the next grid position, or -1 when the move leaves the grid at a
// boundary (top, bottom, or the edge of a row).
[[nodiscard]] int grid_navigation_target(unsigned int current, unsigned int item_count,
                                         unsigned int columns, unsigned int column,
                                         ControllerAction direction);

// Semantic scopes replace the CSS classes the old implementation routed on.
enum class NavigationScope { None, Header, Filters, Grid, Details, Popup, Modal };

// Every action handler reports what happened so the one state machine decides
// whether a transition runs.
enum class NavResult { Unhandled, Handled, Boundary };

enum class NavTransition {
  None,
  HeaderToGrid,
  FiltersToGrid,
  FiltersToHeader,
  GridToFilters,
  DetailsToLibrary,
  ReturnToPrevious,
  ClosePopup,
  CloseModal,
};

enum class InputMode { Pointer, Controller };

// Stable names for the opt-in controller diagnostics.
[[nodiscard]] const char* action_name(ControllerAction action);
[[nodiscard]] const char* scope_name(NavigationScope scope);
[[nodiscard]] const char* input_mode_name(InputMode mode);
[[nodiscard]] const char* nav_result_name(NavResult result);
[[nodiscard]] const char* nav_transition_name(NavTransition transition);

struct NavOutcome {
  NavResult result = NavResult::Unhandled;
  NavTransition transition = NavTransition::None;

  [[nodiscard]] static NavOutcome handled() { return {NavResult::Handled, NavTransition::None}; }
  [[nodiscard]] static NavOutcome unhandled() { return {}; }
  [[nodiscard]] static NavOutcome boundary(NavTransition transition) {
    return {NavResult::Boundary, transition};
  }
};

class GamepadNavigation : public sigc::trackable {
public:
  GamepadNavigation(Gtk::Widget& root, LibraryView& library, DetailsView& details);
  ~GamepadNavigation();

  GamepadNavigation(const GamepadNavigation&) = delete;
  GamepadNavigation& operator=(const GamepadNavigation&) = delete;

  // The single controller entry point. The window forwards the SDL signal here
  // and tests drive the same path.
  void handle(ControllerAction action);

  // Scope registration is explicit; navigation never derives scope from CSS or
  // from which private wrapper happens to hold GTK focus.
  void set_header_scope(Gtk::Widget& header);
  void set_filters_scope(Gtk::Widget& filters);
  void set_details_scope(Gtk::Widget& details);

  void set_library_page();
  void set_details_page(const std::string& app_id);
  void set_pointer_input();
  void focus_search();
  // Called when a registered modal closes outside the controller path so
  // scopes and focus are restored without waiting for the next action.
  void modal_closed();

  [[nodiscard]] NavigationScope scope() const;
  [[nodiscard]] InputMode input_mode() const { return m_input_mode; }
  [[nodiscard]] GtkWidget* focused_control() const;
  // The result of the most recent action, exposed so regressions can assert
  // that input is consumed truthfully.
  [[nodiscard]] const NavOutcome& last_outcome() const { return m_last_outcome; }
  [[nodiscard]] const std::string& selected_game_id() const { return m_grid_game_id; }
  [[nodiscard]] unsigned int grid_column() const { return m_grid_column; }
  [[nodiscard]] unsigned int dropdown_value() const { return m_dropdown_value; }

  sigc::signal<void(const std::string&)>& signal_favourite_game() {
    return m_favourite_game;
  }
  sigc::signal<void()>& signal_library_requested() { return m_library_requested; }
  sigc::signal<void(bool)>& signal_input_mode() { return m_input_mode_signal; }

private:
  struct ControlGeometry {
    GtkWidget* widget = nullptr;
    FocusRect rect{};
  };

  // What the most recent directional movement collected. Only filled while the
  // debug channel is enabled.
  struct MoveTrace {
    bool valid = false;
    std::size_t count = 0;
    int previous = -1;
    FocusRect previous_rect{};
    GtkWidget* chosen = nullptr;
    FocusRect chosen_rect{};
  };

  // Captures one action's before and after state and emits the single log line
  // on destruction, so the handler's early returns stay untouched.
  struct ActionTrace {
    ActionTrace(GamepadNavigation& navigation, ControllerAction action);
    ~ActionTrace();
    ActionTrace(const ActionTrace&) = delete;
    ActionTrace& operator=(const ActionTrace&) = delete;

    GamepadNavigation& navigation;
    ControllerAction action = ControllerAction::Count;
    bool active = false;
    InputMode mode = InputMode::Pointer;
    NavigationScope scope = NavigationScope::None;
    NavigationScope target = NavigationScope::None;
    std::string before;
    std::string popover;
    std::string modal;
    std::string grid_game;
    unsigned int grid_column = 0;
  };

  void apply_input_mode(InputMode mode);
  void set_focus_control(GtkWidget* widget);
  void refresh_focus_control();
  void focus_current_context();
  void ensure_page_focus();
  void sync_transient_scopes();
  void schedule_scope_sync();
  void on_scope_sync();
  void sync_popup(GtkWidget* popover);
  void sync_modal(GtkWindow* modal);
  void leave_popup();
  void leave_modal();
  void sync_grid_cursor();

  [[nodiscard]] NavOutcome dispatch(ControllerAction action);
  [[nodiscard]] NavOutcome handle_header(ControllerAction action);
  [[nodiscard]] NavOutcome handle_filters(ControllerAction action);
  [[nodiscard]] NavOutcome handle_grid(ControllerAction action);
  [[nodiscard]] NavOutcome handle_details(ControllerAction action);
  [[nodiscard]] NavOutcome handle_popup(ControllerAction action);
  [[nodiscard]] NavOutcome handle_modal(ControllerAction action);
  [[nodiscard]] bool handle_global(ControllerAction action);

  void apply_transition(NavTransition transition);
  void enter_search();
  void enter_filters();
  void toggle_filters();
  void toggle_menu();
  void activate_home();
  void activate_history(ControllerAction action);
  void open_selected_details();
  void toggle_selected_favourite();
  void page(ControllerAction action);

  [[nodiscard]] bool move_within(GtkWidget* scope, ControllerAction direction);
  [[nodiscard]] bool move_popup(ControllerAction direction);
  [[nodiscard]] bool move_dropdown(ControllerAction direction);
  [[nodiscard]] bool commit_dropdown();
  [[nodiscard]] bool focus_first_control(GtkWidget* scope);
  [[nodiscard]] bool focus_nearest_control(GtkWidget* scope, double x);
  [[nodiscard]] bool focus_grid_column(double x);
  [[nodiscard]] bool adjust_range(ControllerAction action);
  [[nodiscard]] bool activate_control(GtkWidget* widget);
  [[nodiscard]] GtkWidget* control_widget(GtkWidget* widget) const;

  [[nodiscard]] std::vector<ControlGeometry> collect(GtkWidget* scope) const;
  [[nodiscard]] FocusRect bounds(GtkWidget* widget, GtkWidget* relative_to) const;

  void log_scope(const char* name, Gtk::Widget* widget, bool replaced) const;
  void trace_candidates(const std::vector<ControlGeometry>& controls,
                        GtkWidget* previous, GtkWidget* chosen);
  void trace_action(const ActionTrace& trace) const;
  [[nodiscard]] GtkWidget* active_surface() const;
  [[nodiscard]] GtkWidget* open_popover(GtkWidget* surface) const;
  [[nodiscard]] GtkWindow* active_modal() const;
  [[nodiscard]] GtkWidget* popup_widget() const;
  [[nodiscard]] GtkWindow* modal_widget() const;
  [[nodiscard]] NavigationScope scope_of(GtkWidget* widget) const;
  [[nodiscard]] double grid_x_for_column(unsigned int column) const;
  [[nodiscard]] unsigned int grid_column_for_x(double x) const;
  void focus_popup_row(unsigned int position);
  [[nodiscard]] GtkWidget* popup_list() const;

  Gtk::Widget& m_root;
  LibraryView& m_library;
  DetailsView& m_details;
  NavigationDebugLog m_debug;
  MoveTrace m_move_trace;

  NavigationScope m_scope = NavigationScope::None;
  Gtk::Widget* m_header_scope = nullptr;
  Gtk::Widget* m_filters_scope = nullptr;
  Gtk::Widget* m_details_scope = nullptr;
  GtkWidget* m_focus_control = nullptr;
  GWeakRef m_focus_control_ref;
  GtkWidget* m_previous_control = nullptr;
  NavigationScope m_previous_scope = NavigationScope::None;
  NavigationScope m_filters_return_scope = NavigationScope::Grid;
  GtkWidget* m_filters_return_control = nullptr;
  InputMode m_input_mode = InputMode::Pointer;
  NavOutcome m_last_outcome;

  std::string m_grid_game_id;
  unsigned int m_grid_column = 0;

  GWeakRef m_popup_surface;
  GWeakRef m_popup_opener;
  NavigationScope m_popup_return_scope = NavigationScope::Grid;
  GtkWidget* m_popup_return_control = nullptr;
  GtkWidget* m_dropdown_opener = nullptr;
  unsigned int m_dropdown_value = 0;
  unsigned int m_dropdown_pre_value = 0;

  GWeakRef m_modal_window;
  NavigationScope m_modal_return_scope = NavigationScope::Grid;
  GtkWidget* m_modal_return_control = nullptr;
  std::string m_modal_return_game;
  unsigned int m_modal_return_column = 0;

  bool m_sync_scheduled = false;
  bool m_wait_for_popup = false;
  int m_sync_attempts = 0;
  sigc::signal<void(const std::string&)> m_favourite_game;
  sigc::signal<void()> m_library_requested;
  sigc::signal<void(bool)> m_input_mode_signal;
};

} // namespace gameslauncher
