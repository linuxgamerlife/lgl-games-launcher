#include "ui/gamepad_navigation.h"

#include "ui/details_view.h"
#include "ui/library_view.h"

#include <adwaita.h>
#include <glibmm/main.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <vector>

namespace gameslauncher {
namespace {

bool is_semantic_control(GtkWidget* widget) {
  if (widget == nullptr || GTK_IS_SCROLLBAR(widget)) {
    return false;
  }
  return GTK_IS_ACTIONABLE(widget) || GTK_IS_ENTRY(widget) ||
         GTK_IS_SEARCH_ENTRY(widget) || GTK_IS_RANGE(widget) ||
         GTK_IS_SWITCH(widget) || GTK_IS_DROP_DOWN(widget) ||
         GTK_IS_MENU_BUTTON(widget) || ADW_IS_SWITCH_ROW(widget) ||
         ADW_IS_ACTION_ROW(widget);
}

bool collect_controls(GtkWidget* widget, std::vector<GtkWidget*>& controls) {
  if (widget == nullptr) {
    return false;
  }
  if (!gtk_widget_get_mapped(widget) || !gtk_widget_get_sensitive(widget)) {
    return false;
  }
  if (is_semantic_control(widget)) {
    controls.push_back(widget);
    return true;
  }
  bool found = false;
  // A header bar is a window titlebar, not a regular child, so include it
  // explicitly to keep its buttons reachable in modal dialogs.
  if (GTK_IS_WINDOW(widget)) {
    if (GtkWidget* titlebar = gtk_window_get_titlebar(GTK_WINDOW(widget))) {
      found = collect_controls(titlebar, controls) || found;
    }
  }
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    found = collect_controls(child, controls) || found;
  }
  if (!found && gtk_widget_get_focusable(widget) && !GTK_IS_WINDOW(widget) &&
      !GTK_IS_POPOVER(widget)) {
    controls.push_back(widget);
    found = true;
  }
  return found;
}

GtkWidget* find_widget_type(GtkWidget* widget, GType type) {
  if (widget == nullptr) {
    return nullptr;
  }
  if (G_TYPE_CHECK_INSTANCE_TYPE(widget, type)) {
    return widget;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = find_widget_type(child, type)) {
      return found;
    }
  }
  return nullptr;
}

GtkWidget* peek_weak(GWeakRef& reference) {
  auto* object = G_OBJECT(g_weak_ref_get(&reference));
  if (object == nullptr) {
    return nullptr;
  }
  GtkWidget* widget = GTK_IS_WIDGET(object) ? GTK_WIDGET(object) : nullptr;
  g_object_unref(object);
  return widget;
}

double centre_x(const FocusRect& rect) { return rect.x + rect.width / 2.0; }
double centre_y(const FocusRect& rect) { return rect.y + rect.height / 2.0; }

// Distance from x to the nearest edge of the rectangle's horizontal span.
double horizontal_distance(const FocusRect& rect, double x) {
  if (x < rect.x) {
    return rect.x - x;
  }
  if (x > rect.x + rect.width) {
    return x - (rect.x + rect.width);
  }
  return 0.0;
}

} // namespace

GamepadNavigation::GamepadNavigation(Gtk::Widget& root, LibraryView& library,
                                     DetailsView& details)
    : m_root(root),
      m_library(library),
      m_details(details),
      m_debug(navigation_debug_config_from_environment()) {
  g_weak_ref_init(&m_popup_surface, nullptr);
  g_weak_ref_init(&m_popup_opener, nullptr);
  g_weak_ref_init(&m_modal_window, nullptr);
  g_weak_ref_init(&m_focus_control_ref, nullptr);
  log_scope("grid", &m_library.grid_widget(), false);
}

GamepadNavigation::~GamepadNavigation() {
  g_weak_ref_clear(&m_popup_surface);
  g_weak_ref_clear(&m_popup_opener);
  g_weak_ref_clear(&m_modal_window);
  g_weak_ref_clear(&m_focus_control_ref);
}

void GamepadNavigation::set_header_scope(Gtk::Widget& header) {
  const bool replaced = m_header_scope != nullptr && m_header_scope != &header;
  m_header_scope = &header;
  log_scope("header", m_header_scope, replaced);
}

void GamepadNavigation::set_filters_scope(Gtk::Widget& filters) {
  const bool replaced = m_filters_scope != nullptr && m_filters_scope != &filters;
  m_filters_scope = &filters;
  log_scope("filters", m_filters_scope, replaced);
}

void GamepadNavigation::set_details_scope(Gtk::Widget& details) {
  const bool replaced = m_details_scope != nullptr && m_details_scope != &details;
  m_details_scope = &details;
  log_scope("details", m_details_scope, replaced);
}

NavigationScope GamepadNavigation::scope() const {
  if (modal_widget() != nullptr) {
    return NavigationScope::Modal;
  }
  if (popup_widget() != nullptr) {
    return NavigationScope::Popup;
  }
  return m_scope;
}

// ---------------------------------------------------------------------------
// Entry point and input mode

void GamepadNavigation::handle(ControllerAction action) {
  // A stale focus pointer from a rebuilt Details page must be resolved before
  // any handler dereferences it.
  refresh_focus_control();
  ActionTrace trace(*this, action);
  if (m_input_mode != InputMode::Controller) {
    apply_input_mode(InputMode::Controller);
    sync_transient_scopes();
    focus_current_context();
  } else {
    sync_transient_scopes();
  }
  ensure_page_focus();
  if (trace.active) {
    trace.target = scope();
  }

  const NavigationScope active = scope();
  if (active == NavigationScope::Popup) {
    m_last_outcome = handle_popup(action);
    if (m_last_outcome.result == NavResult::Boundary) {
      apply_transition(m_last_outcome.transition);
    }
    return;
  }
  if (active == NavigationScope::Modal) {
    m_last_outcome = handle_modal(action);
    if (m_last_outcome.result == NavResult::Boundary) {
      apply_transition(m_last_outcome.transition);
    }
    return;
  }

  // Sliders take Left/Right as a step and LT/RT as a page regardless of scope.
  if ((action == ControllerAction::Left || action == ControllerAction::Right ||
       action == ControllerAction::PageUp || action == ControllerAction::PageDown) &&
      adjust_range(action)) {
    m_last_outcome = NavOutcome::handled();
    return;
  }
  if (handle_global(action)) {
    m_last_outcome = NavOutcome::handled();
    sync_transient_scopes();
    return;
  }
  m_last_outcome = dispatch(action);
  if (m_last_outcome.result == NavResult::Boundary) {
    apply_transition(m_last_outcome.transition);
  }
  sync_transient_scopes();
  // Popovers can map one frame after activation; re-check even when the
  // handler reports unhandled so the first directional press works.
  schedule_scope_sync();
}

void GamepadNavigation::set_focus_control(GtkWidget* widget) {
  m_focus_control = widget;
  g_weak_ref_set(&m_focus_control_ref,
                 widget != nullptr ? G_OBJECT(widget) : nullptr);
}

void GamepadNavigation::refresh_focus_control() {
  GtkWidget* live = peek_weak(m_focus_control_ref);
  if (live == nullptr) {
    m_focus_control = nullptr;
  } else {
    m_focus_control = live;
  }
}

GtkWidget* GamepadNavigation::focused_control() const {
  return peek_weak(const_cast<GWeakRef&>(m_focus_control_ref));
}

void GamepadNavigation::apply_input_mode(InputMode mode) {
  m_input_mode = mode;
  m_input_mode_signal.emit(mode == InputMode::Controller);
}

void GamepadNavigation::focus_search() {
  if (scope() == NavigationScope::Popup || scope() == NavigationScope::Modal) {
    return;
  }
  enter_search();
}

void GamepadNavigation::set_pointer_input() {
  if (m_input_mode == InputMode::Pointer) {
    return;
  }
  apply_input_mode(InputMode::Pointer);
  m_library.controller_set_active(false);
  sync_transient_scopes();
}

void GamepadNavigation::modal_closed() {
  if (modal_widget() != nullptr) {
    leave_modal();
  }
}

void GamepadNavigation::focus_current_context() {
  const NavigationScope active = scope();
  if (active == NavigationScope::Popup) {
    GtkWidget* popover = popup_widget();
    if (popover != nullptr) {
      GtkRoot* root = gtk_widget_get_root(popover);
      GtkWidget* focused = root != nullptr ? gtk_root_get_focus(root) : nullptr;
      if (focused != nullptr && gtk_widget_is_ancestor(focused, popover)) {
        return;
      }
      if (m_dropdown_opener != nullptr) {
        focus_popup_row(m_dropdown_value);
        return;
      }
      std::vector<GtkWidget*> controls;
      collect_controls(popover, controls);
      if (!controls.empty()) {
        set_focus_control(controls.front());
        gtk_widget_grab_focus(m_focus_control);
      }
    }
    return;
  }
  if (active == NavigationScope::Modal) {
    if (m_focus_control != nullptr && gtk_widget_get_mapped(m_focus_control)) {
      gtk_widget_grab_focus(m_focus_control);
    }
    return;
  }
  // Without prior logical controller focus the library grid is the entry
  // point, even if GTK happened to focus a filter control on startup.
  if (m_scope == NavigationScope::None) {
    m_scope = NavigationScope::Grid;
  }
  if (m_scope == NavigationScope::Grid) {
    m_library.controller_set_active(true);
    if (!m_library.controller_focus_game(m_grid_game_id)) {
      m_library.controller_focus_column(m_grid_column);
    }
    set_focus_control(m_library.grid_widget().gobj());
    sync_grid_cursor();
    return;
  }
  m_library.controller_set_active(false);
  if (m_focus_control == nullptr ||
      !gtk_widget_get_mapped(m_focus_control)) {
    GtkWidget* scope_widget =
        m_scope == NavigationScope::Header ? m_header_scope->gobj()
        : m_scope == NavigationScope::Filters ? m_filters_scope->gobj()
        : m_scope == NavigationScope::Details ? m_details_scope->gobj()
                                              : nullptr;
    if (scope_widget != nullptr) {
      (void)focus_first_control(scope_widget);
    }
  }
  if (m_focus_control != nullptr) {
    gtk_widget_grab_focus(m_focus_control);
  }
}

// ---------------------------------------------------------------------------
// Page scope registration

void GamepadNavigation::set_library_page() {
  if (m_scope == NavigationScope::Grid) {
    sync_grid_cursor();
  }
  m_scope = NavigationScope::Grid;
  set_focus_control(m_library.grid_widget().gobj());
  m_library.controller_set_active(m_input_mode == InputMode::Controller);
  if (m_input_mode == InputMode::Controller) {
    if (!m_library.controller_focus_game(m_grid_game_id)) {
      m_library.controller_focus_column(m_grid_column);
    }
    sync_grid_cursor();
  }
}

void GamepadNavigation::set_details_page(const std::string& app_id) {
  if (m_scope == NavigationScope::Grid) {
    sync_grid_cursor();
  } else if (m_grid_game_id.empty()) {
    m_grid_game_id = app_id;
  }
  m_scope = NavigationScope::Details;
  m_library.controller_set_active(false);
  set_focus_control(nullptr);
  if (m_details_scope != nullptr) {
    std::vector<ControlGeometry> controls = collect(m_details_scope->gobj());
    if (!controls.empty()) {
      set_focus_control(controls.front().widget);
    }
  }
  if (m_input_mode == InputMode::Controller && m_focus_control != nullptr) {
    gtk_widget_grab_focus(m_focus_control);
  }
  schedule_scope_sync();
}

void GamepadNavigation::ensure_page_focus() {
  if (scope() != m_scope) {
    return;
  }
  if (m_scope == NavigationScope::Grid || m_scope == NavigationScope::None) {
    return;
  }
  if (m_focus_control != nullptr &&
      gtk_widget_get_mapped(m_focus_control)) {
    return;
  }
  GtkWidget* scope_widget =
      m_scope == NavigationScope::Header ? m_header_scope->gobj()
      : m_scope == NavigationScope::Filters ? m_filters_scope->gobj()
      : m_scope == NavigationScope::Details ? m_details_scope->gobj()
                                            : nullptr;
  if (scope_widget != nullptr) {
    (void)focus_first_control(scope_widget);
  }
}

// ---------------------------------------------------------------------------
// Transient scopes: popups and modal windows

void GamepadNavigation::sync_transient_scopes() {
  GtkWidget* surface = active_surface();
  GtkWidget* popover = open_popover(surface);
  if (popover == nullptr) {
    // A dialog can own the popup while the application's active window is
    // still the main window.
    if (GtkWindow* modal = active_modal()) {
      popover = open_popover(GTK_WIDGET(modal));
    }
  }
  if (popover != nullptr) {
    if (popup_widget() != popover) {
      sync_popup(popover);
    }
    return;
  }
  if (popup_widget() != nullptr) {
    leave_popup();
  }
  GtkWindow* modal = active_modal();
  if (modal != nullptr) {
    if (modal_widget() != modal) {
      sync_modal(modal);
    }
    return;
  }
  if (modal_widget() != nullptr) {
    leave_modal();
  }
}

void GamepadNavigation::schedule_scope_sync() {
  if (m_sync_scheduled) {
    return;
  }
  m_sync_scheduled = true;
  // sigc::trackable disconnects this pending source if the window is torn down
  // before the next frame.
  Glib::signal_timeout().connect_once(
      sigc::mem_fun(*this, &GamepadNavigation::on_scope_sync), 10);
}

void GamepadNavigation::on_scope_sync() {
  m_sync_scheduled = false;
  sync_transient_scopes();
  ensure_page_focus();
  if (m_wait_for_popup && scope() == NavigationScope::Popup) {
    m_wait_for_popup = false;
  }
  // Popover surfaces map from the frame clock, which can lag the activation by
  // several frames. Keep retrying briefly so the first directional press lands
  // inside the popup.
  if (m_wait_for_popup && ++m_sync_attempts < 100) {
    schedule_scope_sync();
  } else {
    m_wait_for_popup = false;
  }
}

void GamepadNavigation::sync_popup(GtkWidget* popover) {
  m_popup_return_scope = m_scope;
  m_popup_return_control = m_focus_control;
  g_weak_ref_set(&m_popup_surface, popover);

  GtkWidget* opener = gtk_widget_get_parent(popover);
  if (opener == nullptr) {
    opener = m_focus_control != nullptr ? m_focus_control : nullptr;
  }
  g_weak_ref_set(&m_popup_opener, opener);

  if (opener != nullptr && GTK_IS_DROP_DOWN(opener)) {
    m_dropdown_opener = opener;
    m_dropdown_pre_value = gtk_drop_down_get_selected(GTK_DROP_DOWN(opener));
    m_dropdown_value = m_dropdown_pre_value;
    set_focus_control(GTK_WIDGET(opener));
    focus_popup_row(m_dropdown_value);
    return;
  }

  m_dropdown_opener = nullptr;
  std::vector<GtkWidget*> controls;
  collect_controls(popover, controls);
  GtkRoot* root = gtk_widget_get_root(popover);
  GtkWidget* focused = root != nullptr ? gtk_root_get_focus(root) : nullptr;
  GtkWidget* chosen = nullptr;
  if (focused != nullptr && gtk_widget_is_ancestor(focused, popover)) {
    chosen = control_widget(focused);
  }
  if (chosen == nullptr && !controls.empty()) {
    chosen = controls.front();
  }
  if (chosen != nullptr) {
    set_focus_control(chosen);
    gtk_widget_grab_focus(chosen);
  }
}

void GamepadNavigation::sync_modal(GtkWindow* modal) {
  // Trust the logical grid cursor: presenting a modal can move the GTK
  // selection, while the saved return target must stay on the opened tile.
  m_modal_return_scope = m_scope;
  m_modal_return_control = m_focus_control;
  m_modal_return_game = m_grid_game_id;
  m_modal_return_column = m_grid_column;
  g_weak_ref_set(&m_modal_window, modal);
  m_library.controller_set_active(false);

  std::vector<ControlGeometry> controls = collect(GTK_WIDGET(modal));
  if (!controls.empty()) {
    set_focus_control(controls.front().widget);
    gtk_widget_grab_focus(m_focus_control);
  } else {
    set_focus_control(nullptr);
  }
}

void GamepadNavigation::leave_popup() {
  GtkWidget* opener = peek_weak(m_popup_opener);
  NavigationScope return_scope = m_popup_return_scope;
  GtkWidget* return_control = m_popup_return_control;
  if (opener != nullptr && gtk_widget_get_mapped(opener)) {
    return_control = control_widget(opener);
    const NavigationScope opener_scope = scope_of(opener);
    if (opener_scope != NavigationScope::None) {
      return_scope = opener_scope;
    }
  }
  g_weak_ref_set(&m_popup_surface, nullptr);
  g_weak_ref_set(&m_popup_opener, nullptr);
  m_dropdown_opener = nullptr;
  m_dropdown_value = 0;
  m_dropdown_pre_value = 0;
  m_wait_for_popup = false;

  // A popup opened inside a modal dialog restores focus inside that dialog so
  // the modal keeps trapping input.
  if (GtkWindow* modal = active_modal()) {
    set_focus_control(return_control);
    if (m_focus_control == nullptr ||
        !gtk_widget_is_ancestor(m_focus_control, GTK_WIDGET(modal))) {
      std::vector<ControlGeometry> controls = collect(GTK_WIDGET(modal));
      set_focus_control(controls.empty() ? nullptr : controls.front().widget);
    }
    (void)modal;
    if (m_focus_control != nullptr) {
      gtk_widget_grab_focus(m_focus_control);
    }
    return;
  }

  m_scope = return_scope;
  if (m_scope == NavigationScope::Grid) {
    set_focus_control(m_library.grid_widget().gobj());
    m_library.controller_set_active(m_input_mode == InputMode::Controller);
    if (!m_library.controller_focus_game(m_grid_game_id)) {
      m_library.controller_focus_column(m_grid_column);
    }
    sync_grid_cursor();
    return;
  }
  m_library.controller_set_active(false);
  set_focus_control(return_control);
  if (m_focus_control == nullptr ||
      !gtk_widget_get_mapped(m_focus_control)) {
    GtkWidget* scope_widget =
        m_scope == NavigationScope::Header ? m_header_scope->gobj()
        : m_scope == NavigationScope::Filters ? m_filters_scope->gobj()
        : m_scope == NavigationScope::Details ? m_details_scope->gobj()
                                              : nullptr;
    if (scope_widget != nullptr) {
      (void)focus_first_control(scope_widget);
      return;
    }
  }
  if (m_focus_control != nullptr) {
    gtk_widget_grab_focus(m_focus_control);
  }
}

void GamepadNavigation::leave_modal() {
  g_weak_ref_set(&m_modal_window, nullptr);
  m_scope = m_modal_return_scope;
  if (m_scope == NavigationScope::Grid) {
    m_grid_game_id = m_modal_return_game;
    m_grid_column = m_modal_return_column;
    set_focus_control(m_library.grid_widget().gobj());
    m_library.controller_set_active(m_input_mode == InputMode::Controller);
    if (!m_library.controller_focus_game(m_grid_game_id)) {
      m_library.controller_focus_column(m_grid_column);
    }
    sync_grid_cursor();
    return;
  }
  m_library.controller_set_active(false);
  set_focus_control(m_modal_return_control);
  if (m_focus_control != nullptr && gtk_widget_get_mapped(m_focus_control)) {
    gtk_widget_grab_focus(m_focus_control);
  }
}

void GamepadNavigation::sync_grid_cursor() {
  const GridCursor cursor = m_library.controller_cursor();
  if (!cursor.app_id.empty()) {
    m_grid_game_id = cursor.app_id;
  }
  m_grid_column = cursor.column;
  if (m_scope == NavigationScope::Grid) {
    set_focus_control(m_library.grid_widget().gobj());
  }
}

// ---------------------------------------------------------------------------
// Per-scope action handlers

NavOutcome GamepadNavigation::dispatch(ControllerAction action) {
  switch (m_scope) {
    case NavigationScope::Header:
      return handle_header(action);
    case NavigationScope::Filters:
      return handle_filters(action);
    case NavigationScope::Grid:
      return handle_grid(action);
    case NavigationScope::Details:
      return handle_details(action);
    default:
      return NavOutcome::unhandled();
  }
}

NavOutcome GamepadNavigation::handle_header(ControllerAction action) {
  switch (action) {
    case ControllerAction::Up:
      return NavOutcome::unhandled();
    case ControllerAction::Down:
      return NavOutcome::boundary(NavTransition::HeaderToGrid);
    case ControllerAction::Left:
    case ControllerAction::Right:
      if (m_header_scope != nullptr &&
          move_within(m_header_scope->gobj(), action)) {
        return NavOutcome::handled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Activate:
      if (activate_control(m_focus_control)) {
        sync_transient_scopes();
        return NavOutcome::handled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Back:
      return NavOutcome::boundary(NavTransition::HeaderToGrid);
    default:
      return NavOutcome::unhandled();
  }
}

NavOutcome GamepadNavigation::handle_filters(ControllerAction action) {
  switch (action) {
    case ControllerAction::Left:
    case ControllerAction::Right:
      if (m_filters_scope != nullptr &&
          move_within(m_filters_scope->gobj(), action)) {
        return NavOutcome::handled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Up:
      if (m_filters_scope != nullptr &&
          move_within(m_filters_scope->gobj(), action)) {
        return NavOutcome::handled();
      }
      return NavOutcome::boundary(NavTransition::FiltersToHeader);
    case ControllerAction::Down:
      if (m_filters_scope != nullptr &&
          move_within(m_filters_scope->gobj(), action)) {
        return NavOutcome::handled();
      }
      return NavOutcome::boundary(NavTransition::FiltersToGrid);
    case ControllerAction::Activate:
      if (activate_control(m_focus_control)) {
        sync_transient_scopes();
        schedule_scope_sync();
        return NavOutcome::handled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Back:
      return NavOutcome::boundary(NavTransition::ReturnToPrevious);
    default:
      return NavOutcome::unhandled();
  }
}

NavOutcome GamepadNavigation::handle_grid(ControllerAction action) {
  switch (action) {
    case ControllerAction::Left:
    case ControllerAction::Right: {
      sync_grid_cursor();
      const std::string before = m_grid_game_id;
      const GridMove move =
          m_library.controller_move(m_grid_game_id, m_grid_column, action);
      sync_grid_cursor();
      if (move == GridMove::Unavailable || m_grid_game_id == before) {
        return NavOutcome::unhandled();
      }
      return NavOutcome::handled();
    }
    case ControllerAction::Up: {
      sync_grid_cursor();
      const GridMove move =
          m_library.controller_move(m_grid_game_id, m_grid_column, action);
      if (move == GridMove::TopBoundary) {
        return NavOutcome::boundary(NavTransition::GridToFilters);
      }
      if (move == GridMove::Unavailable) {
        return NavOutcome::unhandled();
      }
      sync_grid_cursor();
      return NavOutcome::handled();
    }
    case ControllerAction::Down: {
      sync_grid_cursor();
      const std::string before = m_grid_game_id;
      const GridMove move =
          m_library.controller_move(m_grid_game_id, m_grid_column, action);
      sync_grid_cursor();
      if (move == GridMove::Unavailable || m_grid_game_id == before) {
        return NavOutcome::unhandled();
      }
      return NavOutcome::handled();
    }
    case ControllerAction::Activate:
      sync_grid_cursor();
      return m_library.controller_activate() ? NavOutcome::handled()
                                            : NavOutcome::unhandled();
    case ControllerAction::Secondary:
      sync_grid_cursor();
      if (m_grid_game_id.empty()) {
        return NavOutcome::unhandled();
      }
      toggle_selected_favourite();
      return NavOutcome::handled();
    case ControllerAction::Back:
      // Library Back follows the existing history action. At the root it is a
      // defined no-op, so report it as unhandled instead of consuming input.
      activate_history(ControllerAction::Previous);
      return scope() == NavigationScope::Grid ? NavOutcome::unhandled()
                                              : NavOutcome::handled();
    default:
      return NavOutcome::unhandled();
  }
}

NavOutcome GamepadNavigation::handle_details(ControllerAction action) {
  switch (action) {
    case ControllerAction::Up:
    case ControllerAction::Down:
    case ControllerAction::Left:
    case ControllerAction::Right:
      if (m_details_scope != nullptr &&
          move_within(m_details_scope->gobj(), action)) {
        return NavOutcome::handled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Activate:
      if (activate_control(m_focus_control)) {
        sync_transient_scopes();
        return NavOutcome::handled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Back:
      return NavOutcome::boundary(NavTransition::DetailsToLibrary);
    case ControllerAction::Secondary:
      if (m_details.current_app_id().empty()) {
        return NavOutcome::unhandled();
      }
      toggle_selected_favourite();
      return NavOutcome::handled();
    default:
      return NavOutcome::unhandled();
  }
}

NavOutcome GamepadNavigation::handle_popup(ControllerAction action) {
  switch (action) {
    case ControllerAction::Up:
    case ControllerAction::Down:
      if (m_dropdown_opener != nullptr) {
        return move_dropdown(action) ? NavOutcome::handled()
                                     : NavOutcome::unhandled();
      }
      if (GtkWidget* surface = popup_widget()) {
        return move_within(surface, action) ? NavOutcome::handled()
                                            : NavOutcome::unhandled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Left:
    case ControllerAction::Right:
      if (m_dropdown_opener == nullptr) {
        if (GtkWidget* surface = popup_widget()) {
          return move_within(surface, action) ? NavOutcome::handled()
                                              : NavOutcome::unhandled();
        }
      }
      return NavOutcome::unhandled();
    case ControllerAction::Activate:
      if (m_dropdown_opener != nullptr) {
        (void)commit_dropdown();
        return NavOutcome::handled();
      }
      if (activate_control(m_focus_control)) {
        sync_transient_scopes();
        schedule_scope_sync();
        return NavOutcome::handled();
      }
      return NavOutcome::unhandled();
    case ControllerAction::Back:
    case ControllerAction::Menu:
      return NavOutcome::boundary(NavTransition::ClosePopup);
    default:
      return NavOutcome::unhandled();
  }
}

NavOutcome GamepadNavigation::handle_modal(ControllerAction action) {
  GtkWindow* modal = modal_widget();
  if (modal == nullptr) {
    return NavOutcome::unhandled();
  }
  switch (action) {
    case ControllerAction::Up:
    case ControllerAction::Down:
    case ControllerAction::Left:
    case ControllerAction::Right:
      return move_within(GTK_WIDGET(modal), action) ? NavOutcome::handled()
                                                    : NavOutcome::unhandled();
    case ControllerAction::Activate:
      return activate_control(m_focus_control) ? NavOutcome::handled()
                                               : NavOutcome::unhandled();
    case ControllerAction::Back:
      return NavOutcome::boundary(NavTransition::CloseModal);
    default:
      return NavOutcome::unhandled();
  }
}

bool GamepadNavigation::handle_global(ControllerAction action) {
  switch (action) {
    case ControllerAction::Search:
      if (m_scope == NavigationScope::Details) {
        m_library_requested.emit();
      }
      enter_search();
      return true;
    case ControllerAction::Filters:
      if (m_scope == NavigationScope::Details) {
        m_library_requested.emit();
      }
      toggle_filters();
      return true;
    case ControllerAction::Home:
      activate_home();
      return true;
    case ControllerAction::Menu:
      toggle_menu();
      return true;
    case ControllerAction::Previous:
    case ControllerAction::Next:
      activate_history(action);
      return true;
    case ControllerAction::Details:
      open_selected_details();
      return true;
    case ControllerAction::PageUp:
    case ControllerAction::PageDown:
      page(action);
      return true;
    default:
      return false;
  }
}

// ---------------------------------------------------------------------------
// Explicit transitions

void GamepadNavigation::apply_transition(NavTransition transition) {
  switch (transition) {
    case NavTransition::HeaderToGrid:
    case NavTransition::FiltersToGrid: {
      double x = grid_x_for_column(m_grid_column);
      if (m_focus_control != nullptr && m_scope != NavigationScope::Grid) {
        const FocusRect rect = bounds(m_focus_control, active_surface());
        if (rect.width > 0) {
          x = centre_x(rect);
        }
      }
      m_previous_scope = m_scope;
      m_previous_control = m_focus_control;
      m_scope = NavigationScope::Grid;
      m_library.controller_set_active(true);
      m_library.controller_focus_column(grid_column_for_x(x));
      set_focus_control(m_library.grid_widget().gobj());
      sync_grid_cursor();
      break;
    }
    case NavTransition::FiltersToHeader: {
      double x = 0;
      if (m_focus_control != nullptr) {
        const FocusRect rect = bounds(m_focus_control, active_surface());
        x = centre_x(rect);
      }
      m_previous_scope = m_scope;
      m_previous_control = m_focus_control;
      m_scope = NavigationScope::Header;
      m_library.controller_set_active(false);
      if (m_header_scope != nullptr && !focus_nearest_control(m_header_scope->gobj(), x)) {
        (void)focus_first_control(m_header_scope->gobj());
      }
      break;
    }
    case NavTransition::GridToFilters: {
      const double x = grid_x_for_column(m_grid_column);
      m_previous_scope = m_scope;
      m_previous_control = nullptr;
      m_scope = NavigationScope::Filters;
      m_library.controller_set_active(false);
      if (m_filters_scope != nullptr) {
        if (!focus_nearest_control(m_filters_scope->gobj(), x)) {
          (void)focus_first_control(m_filters_scope->gobj());
        }
      }
      break;
    }
    case NavTransition::DetailsToLibrary: {
      m_scope = NavigationScope::Grid;
      m_library.controller_set_active(m_input_mode == InputMode::Controller);
      if (!m_library.controller_focus_game(m_grid_game_id)) {
        m_library.controller_focus_column(m_grid_column);
      }
      set_focus_control(m_library.grid_widget().gobj());
      sync_grid_cursor();
      m_library_requested.emit();
      sync_grid_cursor();
      break;
    }
    case NavTransition::ReturnToPrevious: {
      const NavigationScope target = m_previous_scope;
      GtkWidget* control = m_previous_control;
      if (target == NavigationScope::Grid || target == NavigationScope::None) {
        m_scope = NavigationScope::Grid;
        m_library.controller_set_active(m_input_mode == InputMode::Controller);
        if (!m_library.controller_focus_game(m_grid_game_id)) {
          m_library.controller_focus_column(m_grid_column);
        }
        set_focus_control(m_library.grid_widget().gobj());
        sync_grid_cursor();
        break;
      }
      m_scope = target;
      m_library.controller_set_active(false);
      if (control != nullptr && gtk_widget_get_mapped(control)) {
        set_focus_control(control);
        gtk_widget_grab_focus(control);
      } else {
        GtkWidget* scope_widget =
            target == NavigationScope::Header ? m_header_scope->gobj()
            : target == NavigationScope::Filters ? m_filters_scope->gobj()
            : target == NavigationScope::Details ? m_details_scope->gobj()
                                                 : nullptr;
        if (scope_widget != nullptr) {
          (void)focus_first_control(scope_widget);
        }
      }
      break;
    }
    case NavTransition::ClosePopup: {
      if (GtkWidget* surface = popup_widget()) {
        gtk_popover_popdown(GTK_POPOVER(surface));
      }
      leave_popup();
      break;
    }
    case NavTransition::CloseModal: {
      GtkWindow* modal = modal_widget();
      if (modal != nullptr) {
        gtk_window_close(modal);
      }
      // The hide handler normally restores the scope; keep the direct path for
      // windows that close asynchronously.
      if (modal_widget() != nullptr) {
        leave_modal();
      }
      break;
    }
    case NavTransition::None:
      break;
  }
}

void GamepadNavigation::enter_search() {
  Gtk::Widget& search = m_library.search_control();
  if (m_focus_control != search.gobj()) {
    m_previous_scope = m_scope;
    m_previous_control = m_focus_control;
  }
  m_scope = NavigationScope::Filters;
  m_library.controller_set_active(false);
  set_focus_control(search.gobj());
  gtk_widget_grab_focus(search.gobj());
}

void GamepadNavigation::enter_filters() {
  if (m_scope == NavigationScope::Filters) {
    return;
  }
  m_previous_scope = m_scope;
  m_previous_control = m_focus_control;
  m_scope = NavigationScope::Filters;
  m_library.controller_set_active(false);
  if (m_filters_scope == nullptr) {
    return;
  }
  std::vector<ControlGeometry> controls = collect(m_filters_scope->gobj());
  for (const ControlGeometry& control : controls) {
    if (!GTK_IS_ENTRY(control.widget) && !GTK_IS_SEARCH_ENTRY(control.widget)) {
      set_focus_control(control.widget);
      gtk_widget_grab_focus(control.widget);
      return;
    }
  }
  (void)focus_first_control(m_filters_scope->gobj());
}

void GamepadNavigation::toggle_filters() {
  if (m_scope == NavigationScope::Filters) {
    apply_transition(NavTransition::ReturnToPrevious);
    return;
  }
  enter_filters();
}

void GamepadNavigation::toggle_menu() {
  gtk_widget_activate_action(m_root.gobj(), "win.menu", nullptr);
  m_wait_for_popup = true;
  m_sync_attempts = 0;
  schedule_scope_sync();
}

void GamepadNavigation::activate_home() {
  gtk_widget_activate_action(m_root.gobj(), "win.home", nullptr);
  m_scope = NavigationScope::Grid;
  m_library.controller_set_active(true);
  m_library.controller_focus_column(0);
  set_focus_control(m_library.grid_widget().gobj());
  sync_grid_cursor();
}

void GamepadNavigation::activate_history(ControllerAction action) {
  gtk_widget_activate_action(m_root.gobj(),
                             action == ControllerAction::Previous ? "win.back"
                                                                  : "win.forward",
                             nullptr);
}

void GamepadNavigation::open_selected_details() {
  if (m_scope == NavigationScope::Details) {
    return;
  }
  sync_grid_cursor();
  if (m_grid_game_id.empty()) {
    return;
  }
  m_library.controller_focus_game(m_grid_game_id);
  m_library.controller_activate();
}

void GamepadNavigation::toggle_selected_favourite() {
  const std::string app_id = m_scope == NavigationScope::Details
                                 ? m_details.current_app_id()
                                 : m_grid_game_id;
  if (!app_id.empty()) {
    m_favourite_game.emit(app_id);
  }
}

void GamepadNavigation::page(ControllerAction action) {
  const int direction = action == ControllerAction::PageUp ? -1 : 1;
  if (m_scope == NavigationScope::Grid) {
    m_library.controller_page(direction);
    sync_grid_cursor();
  } else if (m_scope == NavigationScope::Details) {
    m_details.controller_page(direction);
  }
}

// ---------------------------------------------------------------------------
// Movement and activation primitives

std::vector<GamepadNavigation::ControlGeometry> GamepadNavigation::collect(
    GtkWidget* scope) const {
  std::vector<GtkWidget*> widgets;
  collect_controls(scope, widgets);
  std::vector<ControlGeometry> controls;
  controls.reserve(widgets.size());
  for (GtkWidget* widget : widgets) {
    const FocusRect rect = bounds(widget, scope);
    if (rect.width <= 0 && rect.height <= 0) {
      continue;
    }
    controls.push_back({widget, rect});
  }
  return controls;
}

FocusRect GamepadNavigation::bounds(GtkWidget* widget,
                                    GtkWidget* relative_to) const {
  graphene_rect_t rect{};
  if (widget == nullptr || relative_to == nullptr ||
      !gtk_widget_compute_bounds(widget, relative_to, &rect)) {
    return {};
  }
  return {rect.origin.x, rect.origin.y, rect.size.width, rect.size.height};
}

// ---------------------------------------------------------------------------
// Opt-in controller navigation diagnostics

GamepadNavigation::ActionTrace::ActionTrace(GamepadNavigation& navigation,
                                            ControllerAction action)
    : navigation(navigation), action(action) {
  if (!navigation.m_debug.enabled()) {
    return;
  }
  active = true;
  mode = navigation.m_input_mode;
  scope = navigation.m_scope;
  before = describe_widget(navigation.m_focus_control);
  popover = describe_widget(navigation.popup_widget());
  GtkWindow* modal_window = navigation.modal_widget();
  modal = describe_widget(modal_window != nullptr ? GTK_WIDGET(modal_window)
                                                  : nullptr);
  grid_game = navigation.m_grid_game_id;
  grid_column = navigation.m_grid_column;
  navigation.m_move_trace = {};
}

GamepadNavigation::ActionTrace::~ActionTrace() {
  if (active) {
    navigation.trace_action(*this);
  }
}

void GamepadNavigation::log_scope(const char* name, Gtk::Widget* widget,
                                  bool replaced) const {
  if (!m_debug.enabled()) {
    return;
  }
  m_debug.write(std::string("scope=") + name +
                (replaced ? " replaced" : " registered") + " root=" +
                describe_widget(widget != nullptr ? widget->gobj() : nullptr));
}

void GamepadNavigation::trace_candidates(
    const std::vector<ControlGeometry>& controls, GtkWidget* previous,
    GtkWidget* chosen) {
  if (!m_debug.enabled()) {
    return;
  }
  m_move_trace = {};
  m_move_trace.valid = true;
  m_move_trace.count = controls.size();
  m_move_trace.chosen = chosen;
  for (std::size_t index = 0; index < controls.size(); ++index) {
    if (previous != nullptr && controls[index].widget == previous) {
      m_move_trace.previous = static_cast<int>(index);
      m_move_trace.previous_rect = controls[index].rect;
      break;
    }
  }
  for (const ControlGeometry& control : controls) {
    if (chosen != nullptr && control.widget == chosen) {
      m_move_trace.chosen_rect = control.rect;
      break;
    }
  }
}

void GamepadNavigation::trace_action(const ActionTrace& trace) const {
  std::string line = "action=";
  line += action_name(trace.action);
  line += " mode=";
  line += input_mode_name(trace.mode);
  line += " scope=";
  line += scope_name(trace.scope);
  line += " target=";
  line += scope_name(trace.target);
  line += " before=";
  line += trace.before;
  line += " popover=";
  line += trace.popover;
  line += " modal=";
  line += trace.modal;
  line += " candidates=";
  if (m_move_trace.valid) {
    line += std::to_string(m_move_trace.count);
    line += " focus=";
    line += std::to_string(m_move_trace.previous);
    line += describe_rect(m_move_trace.previous_rect.x, m_move_trace.previous_rect.y,
                          m_move_trace.previous_rect.width,
                          m_move_trace.previous_rect.height);
    line += " chosen=";
    if (m_move_trace.chosen != nullptr) {
      line += describe_widget(m_move_trace.chosen);
      line += describe_rect(m_move_trace.chosen_rect.x, m_move_trace.chosen_rect.y,
                            m_move_trace.chosen_rect.width,
                            m_move_trace.chosen_rect.height);
    } else {
      line += "none";
    }
  } else {
    line += "none";
  }
  line += " result=";
  line += nav_result_name(m_last_outcome.result);
  line += " transition=";
  line += nav_transition_name(m_last_outcome.transition);
  line += " after=";
  line += describe_widget(focused_control());
  line += " selection=";
  line += m_grid_game_id != trace.grid_game || m_grid_column != trace.grid_column
              ? "changed"
              : "same";
  m_debug.write(line);
}

bool GamepadNavigation::move_within(GtkWidget* scope,
                                    ControllerAction direction) {
  const std::vector<ControlGeometry> controls = collect(scope);
  if (controls.empty()) {
    trace_candidates(controls, m_focus_control, nullptr);
    return false;
  }

  struct Row {
    std::vector<std::size_t> items;
    double top = 0;
    double bottom = 0;
  };
  std::vector<std::size_t> order(controls.size());
  for (std::size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  std::sort(order.begin(), order.end(),
            [&controls](std::size_t left, std::size_t right) {
              if (std::abs(controls[left].rect.y - controls[right].rect.y) < 2.0) {
                return controls[left].rect.x < controls[right].rect.x;
              }
              return controls[left].rect.y < controls[right].rect.y;
            });
  std::vector<Row> rows;
  for (std::size_t index : order) {
    const FocusRect& rect = controls[index].rect;
    if (rows.empty() || rect.y >= rows.back().bottom - 1.0) {
      Row row;
      row.top = rect.y;
      row.bottom = rect.y + std::max(rect.height, 1.0);
      row.items.push_back(index);
      rows.push_back(std::move(row));
    } else {
      rows.back().items.push_back(index);
      rows.back().bottom =
          std::max(rows.back().bottom, rect.y + std::max(rect.height, 1.0));
    }
  }
  for (Row& row : rows) {
    std::sort(row.items.begin(), row.items.end(),
              [&controls](std::size_t left, std::size_t right) {
                return controls[left].rect.x < controls[right].rect.x;
              });
  }

  GtkWidget* focused = m_focus_control != nullptr ? m_focus_control : nullptr;
  int current_row = -1;
  int current_item = -1;
  for (std::size_t row_index = 0; row_index < rows.size() && current_row < 0;
       ++row_index) {
    for (std::size_t item = 0; item < rows[row_index].items.size(); ++item) {
      if (controls[rows[row_index].items[item]].widget == focused) {
        current_row = static_cast<int>(row_index);
        current_item = static_cast<int>(item);
        break;
      }
    }
  }
  if (current_row < 0) {
    trace_candidates(controls, focused, controls.front().widget);
    set_focus_control(controls.front().widget);
    gtk_widget_grab_focus(m_focus_control);
    return true;
  }

  if (direction == ControllerAction::Left || direction == ControllerAction::Right) {
    const Row& row = rows[static_cast<std::size_t>(current_row)];
    const int next = current_item + (direction == ControllerAction::Right ? 1 : -1);
    if (next < 0 || next >= static_cast<int>(row.items.size())) {
      // The edge of a row is a boundary, not consumed input.
      trace_candidates(controls, focused, nullptr);
      return false;
    }
    GtkWidget* next_widget =
        controls[row.items[static_cast<std::size_t>(next)]].widget;
    trace_candidates(controls, focused, next_widget);
    set_focus_control(next_widget);
    gtk_widget_grab_focus(m_focus_control);
    return true;
  }

  const int next_row = current_row + (direction == ControllerAction::Down ? 1 : -1);
  if (next_row < 0 || next_row >= static_cast<int>(rows.size())) {
    trace_candidates(controls, focused, nullptr);
    return false;
  }
  const FocusRect& current =
      controls[rows[static_cast<std::size_t>(current_row)].items[
          static_cast<std::size_t>(current_item)]].rect;
  const double target_x = centre_x(current);
  int best = -1;
  double best_score = std::numeric_limits<double>::max();
  for (std::size_t index : rows[static_cast<std::size_t>(next_row)].items) {
    const double score = horizontal_distance(controls[index].rect, target_x) +
                         std::abs(centre_y(controls[index].rect) - centre_y(current)) * 0.01;
    if (score < best_score) {
      best = static_cast<int>(index);
      best_score = score;
    }
  }
  if (best < 0) {
    trace_candidates(controls, focused, nullptr);
    return false;
  }
  trace_candidates(controls, focused, controls[static_cast<std::size_t>(best)].widget);
  set_focus_control(controls[static_cast<std::size_t>(best)].widget);
  gtk_widget_grab_focus(m_focus_control);
  return true;
}

bool GamepadNavigation::focus_first_control(GtkWidget* scope) {
  const std::vector<ControlGeometry> controls = collect(scope);
  if (controls.empty()) {
    return false;
  }
  set_focus_control(controls.front().widget);
  gtk_widget_grab_focus(m_focus_control);
  return true;
}

bool GamepadNavigation::focus_nearest_control(GtkWidget* scope, double x) {
  const std::vector<ControlGeometry> controls = collect(scope);
  if (controls.empty()) {
    trace_candidates(controls, m_focus_control, nullptr);
    return false;
  }
  const ControlGeometry* best = &controls.front();
  double best_score = std::numeric_limits<double>::max();
  for (const ControlGeometry& control : controls) {
    const double score = horizontal_distance(control.rect, x) -
                         control.rect.y * 0.001;
    if (score < best_score) {
      best = &control;
      best_score = score;
    }
  }
  trace_candidates(controls, m_focus_control, best->widget);
  set_focus_control(best->widget);
  gtk_widget_grab_focus(m_focus_control);
  return true;
}

bool GamepadNavigation::focus_grid_column(double x) {
  if (!m_library.controller_focus_column(grid_column_for_x(x))) {
    return false;
  }
  set_focus_control(m_library.grid_widget().gobj());
  sync_grid_cursor();
  return true;
}

bool GamepadNavigation::adjust_range(ControllerAction action) {
  GtkWidget* widget = m_focus_control != nullptr ? m_focus_control : nullptr;
  if (widget == nullptr || !GTK_IS_RANGE(widget)) {
    return false;
  }
  GtkAdjustment* adjustment = gtk_range_get_adjustment(GTK_RANGE(widget));
  if (adjustment == nullptr) {
    return false;
  }
  double delta = 0;
  if (action == ControllerAction::Left || action == ControllerAction::Right) {
    delta = gtk_adjustment_get_step_increment(adjustment);
    if (delta <= 0) {
      delta = gtk_adjustment_get_page_increment(adjustment) / 10.0;
    }
    if (action == ControllerAction::Left) {
      delta = -delta;
    }
  } else {
    delta = gtk_adjustment_get_page_increment(adjustment);
    if (delta <= 0) {
      delta = gtk_adjustment_get_page_size(adjustment);
    }
    if (action == ControllerAction::PageUp) {
      delta = -delta;
    }
  }
  const double before = gtk_adjustment_get_value(adjustment);
  gtk_adjustment_set_value(adjustment, before + delta);
  return gtk_adjustment_get_value(adjustment) != before;
}

bool GamepadNavigation::activate_control(GtkWidget* widget) {
  GtkWidget* target = control_widget(widget);
  if (target == nullptr || GTK_IS_RANGE(target)) {
    return false;
  }
  if (GTK_IS_MENU_BUTTON(target) || GTK_IS_DROP_DOWN(target)) {
    m_wait_for_popup = true;
    m_sync_attempts = 0;
  }
  if (GTK_IS_MENU_BUTTON(target)) {
    gtk_menu_button_popup(GTK_MENU_BUTTON(target));
    return true;
  }
  if (GTK_IS_DROP_DOWN(target)) {
    const gboolean ok = gtk_widget_activate(target);
    return ok;
  }
  if (gtk_widget_activate(target)) {
    return true;
  }
  if (GTK_IS_SWITCH(target)) {
    gtk_switch_set_active(GTK_SWITCH(target),
                          !gtk_switch_get_active(GTK_SWITCH(target)));
    return true;
  }
  if (ADW_IS_SWITCH_ROW(target)) {
    adw_switch_row_set_active(ADW_SWITCH_ROW(target),
                              !adw_switch_row_get_active(ADW_SWITCH_ROW(target)));
    return true;
  }
  if (ADW_IS_ACTION_ROW(target)) {
    g_signal_emit_by_name(target, "activated");
    return true;
  }
  return false;
}

GtkWidget* GamepadNavigation::control_widget(GtkWidget* widget) const {
  for (GtkWidget* current = widget; current != nullptr;
       current = gtk_widget_get_parent(current)) {
    if (is_semantic_control(current)) {
      return current;
    }
  }
  return nullptr;
}

bool GamepadNavigation::move_dropdown(ControllerAction action) {
  if (m_dropdown_opener == nullptr) {
    return false;
  }
  GListModel* model =
      gtk_drop_down_get_model(GTK_DROP_DOWN(m_dropdown_opener));
  const guint count = model != nullptr ? g_list_model_get_n_items(model) : 0;
  if (count == 0) {
    return false;
  }
  int next = static_cast<int>(m_dropdown_value) +
             (action == ControllerAction::Down ? 1 : -1);
  next = std::clamp(next, 0, static_cast<int>(count) - 1);
  if (static_cast<unsigned int>(next) == m_dropdown_value) {
    return false;
  }
  m_dropdown_value = static_cast<unsigned int>(next);
  focus_popup_row(m_dropdown_value);
  return true;
}

bool GamepadNavigation::commit_dropdown() {
  if (m_dropdown_opener == nullptr) {
    return false;
  }
  gtk_drop_down_set_selected(GTK_DROP_DOWN(m_dropdown_opener), m_dropdown_value);
  if (GtkWidget* surface = popup_widget()) {
    gtk_popover_popdown(GTK_POPOVER(surface));
  }
  leave_popup();
  return true;
}

void GamepadNavigation::focus_popup_row(unsigned int position) {
  GtkWidget* list = popup_list();
  if (list == nullptr) {
    return;
  }
  gtk_list_view_scroll_to(GTK_LIST_VIEW(list), position,
                          GTK_LIST_SCROLL_FOCUS, nullptr);
}

GtkWidget* GamepadNavigation::popup_list() const {
  GtkWidget* surface = popup_widget();
  return surface != nullptr ? find_widget_type(surface, GTK_TYPE_LIST_VIEW) : nullptr;
}

// ---------------------------------------------------------------------------
// GTK discovery helpers

GtkWidget* GamepadNavigation::active_surface() const {
  GtkRoot* root = gtk_widget_get_root(m_root.gobj());
  if (root != nullptr && GTK_IS_WINDOW(root)) {
    GtkApplication* application = gtk_window_get_application(GTK_WINDOW(root));
    if (application != nullptr) {
      GtkWindow* active = gtk_application_get_active_window(application);
      if (active != nullptr && gtk_widget_get_mapped(GTK_WIDGET(active))) {
        return GTK_WIDGET(active);
      }
    }
  }
  return GTK_WIDGET(root);
}

GtkWidget* GamepadNavigation::open_popover(GtkWidget* surface) const {
  if (surface == nullptr) {
    return nullptr;
  }
  if (GTK_IS_POPOVER(surface) && gtk_widget_get_mapped(surface)) {
    return surface;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(surface); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* popover = open_popover(child)) {
      return popover;
    }
  }
  return nullptr;
}

GtkWindow* GamepadNavigation::active_modal() const {
  GtkRoot* root = gtk_widget_get_root(m_root.gobj());
  GtkWindow* self = root != nullptr && GTK_IS_WINDOW(root) ? GTK_WINDOW(root) : nullptr;
  GListModel* toplevels = gtk_window_get_toplevels();
  if (toplevels == nullptr) {
    return nullptr;
  }
  GtkWindow* found = nullptr;
  const guint count = g_list_model_get_n_items(toplevels);
  for (guint index = 0; index < count; ++index) {
    auto* object = G_OBJECT(g_list_model_get_item(toplevels, index));
    if (object == nullptr) {
      continue;
    }
    if (GTK_IS_WINDOW(object)) {
      auto* window = GTK_WINDOW(object);
      if (window != self && gtk_window_get_modal(window) &&
          gtk_widget_get_mapped(GTK_WIDGET(window))) {
        found = window;
        if (gtk_window_is_active(window)) {
          g_object_unref(object);
          break;
        }
      }
    }
    g_object_unref(object);
  }
  return found;
}

GtkWidget* GamepadNavigation::popup_widget() const {
  return peek_weak(const_cast<GWeakRef&>(m_popup_surface));
}

GtkWindow* GamepadNavigation::modal_widget() const {
  GtkWidget* widget = peek_weak(const_cast<GWeakRef&>(m_modal_window));
  return widget != nullptr && GTK_IS_WINDOW(widget) ? GTK_WINDOW(widget) : nullptr;
}

NavigationScope GamepadNavigation::scope_of(GtkWidget* widget) const {
  if (widget == nullptr) {
    return NavigationScope::None;
  }
  if (m_header_scope != nullptr &&
      gtk_widget_is_ancestor(widget, m_header_scope->gobj())) {
    return NavigationScope::Header;
  }
  if (m_filters_scope != nullptr &&
      gtk_widget_is_ancestor(widget, m_filters_scope->gobj())) {
    return NavigationScope::Filters;
  }
  if (m_details_scope != nullptr &&
      gtk_widget_is_ancestor(widget, m_details_scope->gobj())) {
    return NavigationScope::Details;
  }
  if (gtk_widget_is_ancestor(widget, m_library.grid_widget().gobj())) {
    return NavigationScope::Grid;
  }
  return NavigationScope::None;
}

double GamepadNavigation::grid_x_for_column(unsigned int column) const {
  const FocusRect rect =
      bounds(m_library.grid_widget().gobj(), active_surface());
  const unsigned int columns = std::max(1U, m_library.controller_columns());
  if (rect.width <= 0) {
    return 0;
  }
  return rect.x + rect.width * (static_cast<double>(column) + 0.5) /
                      static_cast<double>(columns);
}

unsigned int GamepadNavigation::grid_column_for_x(double x) const {
  const FocusRect rect =
      bounds(m_library.grid_widget().gobj(), active_surface());
  const unsigned int columns = std::max(1U, m_library.controller_columns());
  if (rect.width <= 0) {
    return 0;
  }
  const double step = rect.width / static_cast<double>(columns);
  const int column = static_cast<int>((x - rect.x) / step);
  return static_cast<unsigned int>(
      std::clamp(column, 0, static_cast<int>(columns) - 1));
}

} // namespace gameslauncher
