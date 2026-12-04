#include "core/library.h"
#include "ui/gamepad_navigation.h"
#include "ui/library_view.h"
#include "ui/navigation_debug.h"
#include "ui/window.h"

#include <adwaita.h>
#include <gtkmm/application.h>
#include <gtkmm/button.h>
#include <gtkmm/dialog.h>
#include <gtkmm/stringlist.h>

#include <glib.h>

#include <sys/stat.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

using gameslauncher::ControllerAction;
using gameslauncher::Game;
using gameslauncher::GameKind;
using gameslauncher::InputMode;
using gameslauncher::NavigationScope;
using gameslauncher::Window;
using gameslauncher::WindowOptions;

Glib::RefPtr<Gtk::Application> application;
std::string temp_root;

void settle() {
  for (int pass = 0; pass < 50; ++pass) {
    while (g_main_context_iteration(nullptr, false)) {
    }
    g_usleep(2'000);
  }
}

// Popover surfaces are mapped from the frame clock, which is slow under Xvfb,
// so tests wait for the observable state instead of a fixed sleep.
bool wait_until(const std::function<bool()>& predicate, int timeout_ms = 4000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (std::chrono::steady_clock::now() < deadline) {
    while (g_main_context_iteration(nullptr, false)) {
    }
    if (predicate()) {
      return true;
    }
    g_usleep(2'000);
  }
  return predicate();
}

void set_temp_environment() {
  GError* error = nullptr;
  gchar* root = g_dir_make_tmp("lgl-controller-window-XXXXXX", &error);
  g_assert_no_error(error);
  g_assert_nonnull(root);
  temp_root = root;
  const std::string base(root);
  const std::string config = base + "/config";
  const std::string data = base + "/data";
  const std::string cache = base + "/cache";
  g_mkdir_with_parents(config.c_str(), 0700);
  g_mkdir_with_parents(data.c_str(), 0700);
  g_mkdir_with_parents(cache.c_str(), 0700);
  g_setenv("XDG_CONFIG_HOME", config.c_str(), TRUE);
  g_setenv("XDG_DATA_HOME", data.c_str(), TRUE);
  g_setenv("XDG_CACHE_HOME", cache.c_str(), TRUE);
  g_setenv("HOME", base.c_str(), TRUE);
  g_free(root);
}

std::vector<Game> games(unsigned int count) {
  std::vector<Game> result;
  result.reserve(count);
  for (unsigned int index = 0; index < count; ++index) {
    std::ostringstream id;
    id << "game-" << std::setw(3) << std::setfill('0') << index;
    Game game;
    game.app_id = id.str();
    game.title = id.str();
    game.source = "Test";
    game.kind = GameKind::Faugus;
    game.installed = index % 3 != 0;
    result.push_back(std::move(game));
  }
  return result;
}

struct Fixture {
  std::unique_ptr<Window> window;

  explicit Fixture(std::vector<Game> list, int width = 900, int height = 640) {
    window = std::make_unique<Window>(application, WindowOptions{false});
    window->set_default_size(width, height);
    window->present();
    settle();
    window->set_games(std::move(list));
    settle();
  }

  ~Fixture() {
    if (window) {
      window->hide();
      window.reset();
      settle();
    }
  }

  Window& w() { return *window; }
  gameslauncher::GamepadNavigation& nav() {
    return window->gamepad_navigation();
  }
  gameslauncher::LibraryView& library() { return window->library_view(); }

  // Enter controller mode without moving the grid cursor, so tests can assert
  // an exact number of directional steps from position 0.
  void wake() {
    window->handle_controller_action(ControllerAction::Home);
    settle();
  }
};

GtkWidget* focused_widget(GtkWidget* root) {
  GtkRoot* gtk_root = gtk_widget_get_root(root);
  return gtk_root != nullptr ? gtk_root_get_focus(gtk_root) : nullptr;
}

bool has_accel(const char* action, const char* accel) {
  const auto accels = application->get_accels_for_action(action);
  return std::any_of(accels.begin(), accels.end(),
                     [accel](const Glib::ustring& value) { return value == accel; });
}

GtkWidget* find_mapped_button_icon(GtkWidget* root, const char* icon) {
  if (root == nullptr || !gtk_widget_get_mapped(root)) {
    return nullptr;
  }
  if (GTK_IS_BUTTON(root) &&
      g_strcmp0(gtk_button_get_icon_name(GTK_BUTTON(root)), icon) == 0) {
    return root;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(root); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = find_mapped_button_icon(child, icon)) {
      return found;
    }
  }
  return nullptr;
}

// GtkWindow binds Escape to its close action, so this exercises the same
// dismissal path as the key without a private GDK event constructor.
void dismiss_with_escape(GtkWidget* dialog) {
  g_assert_true(gtk_widget_activate_action(dialog, "window.close", nullptr));
}

GtkWidget* find_widget_type(GtkWidget* root, GType type) {
  if (root == nullptr) {
    return nullptr;
  }
  if (G_TYPE_CHECK_INSTANCE_TYPE(root, type)) {
    return root;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(root); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = find_widget_type(child, type)) {
      return found;
    }
  }
  return nullptr;
}

GtkWidget* find_mapped_popover(GtkWidget* root) {
  if (root == nullptr) {
    return nullptr;
  }
  if (GTK_IS_POPOVER(root) && gtk_widget_get_mapped(root)) {
    return root;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(root); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = find_mapped_popover(child)) {
      return found;
    }
  }
  return nullptr;
}

void collect_dropdowns(GtkWidget* root, std::vector<GtkWidget*>& dropdowns) {
  if (root == nullptr) {
    return;
  }
  if (GTK_IS_DROP_DOWN(root)) {
    dropdowns.push_back(root);
    return;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(root); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    collect_dropdowns(child, dropdowns);
  }
}

GtkWidget* find_check(GtkWidget* root, const std::string& label) {
  if (root == nullptr) {
    return nullptr;
  }
  if (GTK_IS_CHECK_BUTTON(root)) {
    const char* text = gtk_check_button_get_label(GTK_CHECK_BUTTON(root));
    if (text != nullptr && label == text) {
      return root;
    }
  }
  for (GtkWidget* child = gtk_widget_get_first_child(root); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = find_check(child, label)) {
      return found;
    }
  }
  return nullptr;
}

std::string first_label_text(GtkWidget* widget) {
  if (widget == nullptr) {
    return {};
  }
  if (GTK_IS_LABEL(widget)) {
    return gtk_label_get_text(GTK_LABEL(widget));
  }
  for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    const std::string text = first_label_text(child);
    if (!text.empty()) {
      return text;
    }
  }
  return {};
}

GtkWidget* mapped_modal_window() {
  GListModel* toplevels = gtk_window_get_toplevels();
  if (toplevels == nullptr) {
    return nullptr;
  }
  GtkWidget* found = nullptr;
  const guint count = g_list_model_get_n_items(toplevels);
  for (guint index = 0; index < count; ++index) {
    auto* object = G_OBJECT(g_list_model_get_item(toplevels, index));
    if (object == nullptr) {
      continue;
    }
    if (GTK_IS_WINDOW(object) && gtk_window_get_modal(GTK_WINDOW(object)) &&
        gtk_widget_get_mapped(GTK_WIDGET(object))) {
      found = GTK_WIDGET(object);
      g_object_unref(object);
      break;
    }
    g_object_unref(object);
  }
  return found;
}

guint selected_position(Window& window) {
  GtkWidget* grid = window.library_view().grid_widget().gobj();
  auto* selection =
      GTK_SINGLE_SELECTION(gtk_grid_view_get_model(GTK_GRID_VIEW(grid)));
  return gtk_single_selection_get_selected(selection);
}

std::string model_string(Window& window, guint position) {
  GtkWidget* grid = window.library_view().grid_widget().gobj();
  auto* selection =
      GTK_SINGLE_SELECTION(gtk_grid_view_get_model(GTK_GRID_VIEW(grid)));
  if (position >= g_list_model_get_n_items(G_LIST_MODEL(selection))) {
    return {};
  }
  auto* item = GTK_STRING_OBJECT(
      g_list_model_get_item(G_LIST_MODEL(selection), position));
  const std::string text = gtk_string_object_get_string(item);
  g_object_unref(item);
  return text;
}

// Verifies the GTK list-item focus owner is the selected tile and returns its
// position.
guint assert_grid_focus(Window& window) {
  GtkWidget* grid = window.library_view().grid_widget().gobj();
  GtkWidget* focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(focused);
  g_assert_true(gtk_widget_is_ancestor(focused, grid));
  const guint position = selected_position(window);
  g_assert_true(position != GTK_INVALID_LIST_POSITION);
  const std::string focused_title = first_label_text(focused);
  const std::string selected_title = model_string(window, position);
  g_assert_cmpstr(focused_title.c_str(), ==, selected_title.c_str());
  return position;
}

int move_target(guint position, guint count, guint columns,
                ControllerAction direction) {
  return gameslauncher::grid_navigation_target(position, count, columns,
                                               position % columns, direction);
}

bool wait_for_popup_scope(gameslauncher::GamepadNavigation& nav) {
  return wait_until([&nav] { return nav.scope() == NavigationScope::Popup; });
}

void test_grid_scope_bootstrap() {
  Fixture fixture(games(40));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  g_assert_true(nav.scope() == NavigationScope::None);
  g_assert_true(nav.input_mode() == InputMode::Pointer);

  fixture.wake();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_true(nav.input_mode() == InputMode::Controller);
  g_assert_true(window.has_css_class("controller-input"));
  g_assert_cmpuint(assert_grid_focus(window), ==, 0);

  const guint columns = fixture.library().controller_columns();
  g_assert_cmpuint(columns, >=, 2);
  const guint target =
      static_cast<guint>(move_target(0, 40, columns, ControllerAction::Down));
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_cmpuint(assert_grid_focus(window), ==, target);
  const std::string target_title = model_string(window, target);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, target_title.c_str());
}

void test_first_direction_moves_once() {
  Fixture fixture(games(40));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  g_assert_true(nav.scope() == NavigationScope::None);
  g_assert_true(nav.input_mode() == InputMode::Pointer);

  const guint columns = fixture.library().controller_columns();
  g_assert_cmpuint(columns, >=, 2);
  const int target = move_target(0, 40, columns, ControllerAction::Down);
  g_assert_cmpint(target, >, 0);

  // The directional press that enters controller mode moves exactly one step;
  // it is neither discarded nor applied twice.
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.input_mode() == InputMode::Controller);
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpuint(assert_grid_focus(window), ==, static_cast<guint>(target));
  g_assert_cmpuint(selected_position(window), ==, static_cast<guint>(target));
  const std::string target_title = model_string(window, static_cast<guint>(target));
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, target_title.c_str());
}

void test_grid_back_is_safe_and_truthful() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  window.handle_controller_action(ControllerAction::Down);
  settle();
  const guint position = assert_grid_focus(window);
  const std::string selected = nav.selected_game_id();

  // At the library root Back is a defined no-op, reported as unhandled so it is
  // not silently consumed by the grid scope.
  window.handle_controller_action(ControllerAction::Back);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_true(nav.last_outcome().result == gameslauncher::NavResult::Unhandled);
  g_assert_cmpuint(assert_grid_focus(window), ==, position);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());

  // With a details entry in history Back still returns to a stable library
  // selection instead of dropping input inside the grid.
  window.handle_controller_action(ControllerAction::Activate);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Details);
  window.handle_controller_action(ControllerAction::Back);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpuint(assert_grid_focus(window), ==, position);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());

  window.handle_controller_action(ControllerAction::Back);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_true(nav.last_outcome().result == gameslauncher::NavResult::Unhandled);
  g_assert_cmpuint(assert_grid_focus(window), ==, position);
}

void test_details_empty_collect_is_unhandled() {
  Fixture fixture(games(10));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  // Force the Details scope while the page is not mapped, so collecting its
  // controls yields nothing.
  nav.set_details_page("missing-game");
  settle();
  g_assert_true(nav.scope() == NavigationScope::Details);
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.last_outcome().result == gameslauncher::NavResult::Unhandled);
}

void test_grid_rows_at_multiple_column_counts() {
  for (const int width : {560, 900, 1200}) {
    Fixture fixture(games(60), width, 640);
    Window& window = fixture.w();
    auto& nav = fixture.nav();
    fixture.wake();
    const guint columns = fixture.library().controller_columns();
    g_assert_cmpuint(columns, >=, 2);
    g_assert_cmpuint(columns, <=, 12);

    for (int row = 0; row < 3; ++row) {
      const guint before = selected_position(window);
      const int target = move_target(before, 60, columns, ControllerAction::Down);
      window.handle_controller_action(ControllerAction::Down);
      settle();
      g_assert_true(nav.scope() == NavigationScope::Grid);
      g_assert_cmpuint(assert_grid_focus(window), ==,
                       target < 0 ? before : static_cast<guint>(target));
    }

    guint position = selected_position(window);
    const bool can_move_right = position % columns + 1 < columns && position + 1 < 60;
    window.handle_controller_action(ControllerAction::Right);
    settle();
    g_assert_cmpuint(selected_position(window), ==,
                     can_move_right ? position + 1 : position);
    g_assert_cmpuint(assert_grid_focus(window), ==, selected_position(window));

    position = selected_position(window);
    const bool can_move_left = position % columns > 0;
    window.handle_controller_action(ControllerAction::Left);
    settle();
    g_assert_cmpuint(selected_position(window), ==,
                     can_move_left ? position - 1 : position);
    g_assert_cmpuint(assert_grid_focus(window), ==, selected_position(window));
  }
}

void test_header_and_filter_boundaries() {
  Fixture fixture(games(60), 640, 640);
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  // Walk up to the first grid row, then Up transfers into the filters scope.
  for (int step = 0; step < 4 && nav.scope() == NavigationScope::Grid; ++step) {
    window.handle_controller_action(ControllerAction::Up);
    settle();
  }
  g_assert_true(nav.scope() == NavigationScope::Filters);
  GtkWidget* filters = fixture.library().filter_controls().gobj();
  GtkWidget* focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(focused);
  g_assert_true(gtk_widget_is_ancestor(focused, filters));

  // Left/Right never leave the semantic row.
  for (int step = 0; step < 5; ++step) {
    GtkWidget* before = focused_widget(GTK_WIDGET(window.gobj()));
    graphene_rect_t before_bounds{};
    g_assert_true(gtk_widget_compute_bounds(before, filters, &before_bounds));
    window.handle_controller_action(ControllerAction::Right);
    settle();
    GtkWidget* after = focused_widget(GTK_WIDGET(window.gobj()));
    graphene_rect_t after_bounds{};
    g_assert_true(gtk_widget_compute_bounds(after, filters, &after_bounds));
    const bool same_row =
        before_bounds.origin.y < after_bounds.origin.y + after_bounds.size.height &&
        after_bounds.origin.y < before_bounds.origin.y + before_bounds.size.height;
    g_assert_true(same_row);
  }

  // Down eventually returns to the first grid row.
  for (int step = 0; step < 5 && nav.scope() == NavigationScope::Filters; ++step) {
    window.handle_controller_action(ControllerAction::Down);
    settle();
  }
  g_assert_true(nav.scope() == NavigationScope::Grid);
  const guint columns = fixture.library().controller_columns();
  g_assert_cmpuint(assert_grid_focus(window), <, columns);

  // Up to the filters, then to the header, then Down back into the grid.
  for (int step = 0; step < 4 && nav.scope() == NavigationScope::Grid; ++step) {
    window.handle_controller_action(ControllerAction::Up);
    settle();
  }
  g_assert_true(nav.scope() == NavigationScope::Filters);
  for (int step = 0; step < 3 && nav.scope() == NavigationScope::Filters; ++step) {
    window.handle_controller_action(ControllerAction::Up);
    settle();
  }
  g_assert_true(nav.scope() == NavigationScope::Header);
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpuint(assert_grid_focus(window), <, columns);
}

void test_virtualized_scrolling_holds_focus() {
  Fixture fixture(games(200), 900, 560);
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  GtkWidget* grid = fixture.library().grid_widget().gobj();
  GtkWidget* scroller = gtk_widget_get_parent(grid);
  while (scroller != nullptr && !GTK_IS_SCROLLED_WINDOW(scroller)) {
    scroller = gtk_widget_get_parent(scroller);
  }
  g_assert_nonnull(scroller);
  GtkAdjustment* adjustment =
      gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller));

  for (int step = 0; step < 20; ++step) {
    const guint columns = fixture.library().controller_columns();
    const guint before = selected_position(window);
    const int target = move_target(before, 200, columns, ControllerAction::Down);
    window.handle_controller_action(ControllerAction::Down);
    settle();
    g_assert_true(nav.scope() == NavigationScope::Grid);
    const guint after = assert_grid_focus(window);
    g_assert_cmpuint(after, ==, target < 0 ? before : static_cast<guint>(target));
    const std::string after_title = model_string(window, after);
    g_assert_cmpstr(nav.selected_game_id().c_str(), ==, after_title.c_str());
  }
  g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), >, 0.0);

  for (int step = 0; step < 30; ++step) {
    window.handle_controller_action(ControllerAction::Up);
    settle();
    if (selected_position(window) / fixture.library().controller_columns() == 0) {
      break;
    }
  }
  g_assert_cmpuint(assert_grid_focus(window), <,
                   fixture.library().controller_columns());
}

void test_resize_and_filter_keep_focus() {
  Fixture fixture(games(80), 900, 640);
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  for (int step = 0; step < 4; ++step) {
    window.handle_controller_action(ControllerAction::Down);
    settle();
  }
  const std::string selected = nav.selected_game_id();
  g_assert_false(selected.empty());

  window.set_default_size(1200, 700);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  assert_grid_focus(window);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());

  GtkWidget* installed_only = find_check(GTK_WIDGET(window.gobj()), "Installed only");
  g_assert_nonnull(installed_only);
  gtk_check_button_set_active(GTK_CHECK_BUTTON(installed_only), true);
  settle();
  g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(installed_only)));
  const guint position = assert_grid_focus(window);
  g_assert_true(position != GTK_INVALID_LIST_POSITION);

  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_cmpuint(assert_grid_focus(window), ==, selected_position(window));
  const std::string position_title = model_string(window, selected_position(window));
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, position_title.c_str());
}

void test_activate_secondary_details_and_home() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  window.handle_controller_action(ControllerAction::Down);
  settle();
  const std::string selected = nav.selected_game_id();
  g_assert_false(selected.empty());

  window.handle_controller_action(ControllerAction::Activate);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Details);
  g_assert_cmpstr(window.details_view().current_app_id().c_str(), ==,
                  selected.c_str());
  GtkWidget* detail_focus = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(detail_focus);
  g_assert_true(gtk_widget_is_ancestor(
      detail_focus, GTK_WIDGET(window.details_view().gobj())));

  window.handle_controller_action(ControllerAction::Back);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());
  g_assert_cmpuint(assert_grid_focus(window), ==, selected_position(window));
  const std::string selected_title = model_string(window, selected_position(window));
  g_assert_cmpstr(selected_title.c_str(), ==, selected.c_str());

  const bool before = window.game_is_favorite(selected);
  const guint selected_position_before = selected_position(window);
  window.handle_controller_action(ControllerAction::Secondary);
  settle();
  g_assert_true(window.game_is_favorite(selected) != before);
  g_assert_cmpuint(assert_grid_focus(window), ==, selected_position_before);
  window.handle_controller_action(ControllerAction::Secondary);
  settle();
  g_assert_true(window.game_is_favorite(selected) == before);
  g_assert_cmpuint(assert_grid_focus(window), ==, selected_position_before);

  window.handle_controller_action(ControllerAction::Details);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Details);
  g_assert_cmpstr(window.details_view().current_app_id().c_str(), ==,
                  selected.c_str());
  window.handle_controller_action(ControllerAction::Back);
  settle();

  GtkWidget* installed_only = find_check(GTK_WIDGET(window.gobj()), "Installed only");
  g_assert_nonnull(installed_only);
  gtk_check_button_set_active(GTK_CHECK_BUTTON(installed_only), true);
  settle();
  window.handle_controller_action(ControllerAction::Home);
  settle();
  g_assert_false(gtk_check_button_get_active(GTK_CHECK_BUTTON(installed_only)));
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpuint(selected_position(window), ==, 0);
  g_assert_cmpuint(assert_grid_focus(window), ==, 0);
}

void test_search_entry_and_exit() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  window.handle_controller_action(ControllerAction::Down);
  settle();
  const guint position = selected_position(window);
  const std::string selected = nav.selected_game_id();

  window.handle_controller_action(ControllerAction::Search);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Filters);
  GtkWidget* search = fixture.library().search_control().gobj();
  GtkWidget* focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(focused);
  g_assert_true(gtk_widget_is_ancestor(focused, search));

  window.handle_controller_action(ControllerAction::Back);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpuint(assert_grid_focus(window), ==, position);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());
}

void test_paging_grid_and_details() {
  // A short window keeps the details page genuinely scrollable regardless of
  // artwork or metadata that a previous test may have cached.
  Fixture fixture(games(120), 900, 420);
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  const guint columns = fixture.library().controller_columns();

  window.handle_controller_action(ControllerAction::PageDown);
  settle();
  const guint paged = assert_grid_focus(window);
  g_assert_cmpuint(paged, >=, columns);
  g_assert_cmpuint(paged, <, 120);

  window.handle_controller_action(ControllerAction::PageUp);
  settle();
  g_assert_cmpuint(assert_grid_focus(window), ==, 0);

  window.handle_controller_action(ControllerAction::Activate);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Details);
  GtkWidget* scroller = find_widget_type(
      GTK_WIDGET(window.details_view().gobj()), GTK_TYPE_SCROLLED_WINDOW);
  g_assert_nonnull(scroller);
  GtkAdjustment* adjustment =
      gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller));
  g_assert_true(wait_until([adjustment] {
    return gtk_adjustment_get_upper(adjustment) >
           gtk_adjustment_get_page_size(adjustment);
  }));
  g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), ==, 0.0);
  window.handle_controller_action(ControllerAction::PageDown);
  g_assert_true(wait_until(
      [adjustment] { return gtk_adjustment_get_value(adjustment) > 0.0; }));
  window.handle_controller_action(ControllerAction::PageUp);
  g_assert_true(wait_until([adjustment] {
    return gtk_adjustment_get_value(adjustment) == 0.0;
  }));
}

void test_start_menu_toggle() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  const std::string selected = nav.selected_game_id();

  window.handle_controller_action(ControllerAction::Menu);
  g_assert_true(wait_for_popup_scope(nav));
  GtkWidget* popover = find_mapped_popover(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(popover);
  GtkWidget* focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(focused);
  g_assert_true(gtk_widget_is_ancestor(focused, popover));

  window.handle_controller_action(ControllerAction::Down);
  settle();
  focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_true(gtk_widget_is_ancestor(focused, popover));

  window.handle_controller_action(ControllerAction::Menu);
  g_assert_true(wait_until([&window] {
    return find_mapped_popover(GTK_WIDGET(window.gobj())) == nullptr;
  }));
  g_assert_true(nav.scope() == NavigationScope::Header);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());

  window.handle_controller_action(ControllerAction::Menu);
  g_assert_true(wait_for_popup_scope(nav));
  window.handle_controller_action(ControllerAction::Back);
  g_assert_true(wait_until([&window] {
    return find_mapped_popover(GTK_WIDGET(window.gobj())) == nullptr;
  }));
  g_assert_true(nav.scope() == NavigationScope::Header);

  // A activates the focused menu item ("Show All Games" is first).
  window.handle_controller_action(ControllerAction::Menu);
  g_assert_true(wait_for_popup_scope(nav));
  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([&window] {
    return find_mapped_popover(GTK_WIDGET(window.gobj())) == nullptr;
  }));
  g_assert_true(nav.scope() == NavigationScope::Header);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());
}

void test_dropdown_current_value_and_cancel() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  std::vector<GtkWidget*> dropdowns;
  collect_dropdowns(GTK_WIDGET(window.gobj()), dropdowns);
  g_assert_cmpuint(dropdowns.size(), >=, 2);
  GtkWidget* sort = dropdowns.back();
  gtk_drop_down_set_selected(GTK_DROP_DOWN(sort), 1);
  settle();

  window.handle_controller_action(ControllerAction::Filters);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Filters);
  bool found = false;
  for (int step = 0; step < 12; ++step) {
    if (nav.focused_control() == sort) {
      found = true;
      break;
    }
    GtkWidget* before = nav.focused_control();
    window.handle_controller_action(ControllerAction::Right);
    settle();
    if (nav.focused_control() == before) {
      // The filter controls wrap, so the next control can be on the next row.
      window.handle_controller_action(ControllerAction::Down);
      settle();
    }
  }
  g_assert_true(found);

  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_for_popup_scope(nav));
  g_assert_cmpuint(nav.dropdown_value(), ==, 1);
  GtkWidget* popover = find_mapped_popover(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(popover);
  GtkWidget* focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(focused);
  g_assert_true(gtk_widget_is_ancestor(focused, popover));
  // Opening a dropdown focuses the current value.
  const std::string indicated = first_label_text(focused);
  g_assert_cmpstr(indicated.c_str(), ==, "Recently played");

  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_cmpuint(nav.dropdown_value(), ==, 2);

  window.handle_controller_action(ControllerAction::Back);
  g_assert_true(wait_until([&window] {
    return find_mapped_popover(GTK_WIDGET(window.gobj())) == nullptr;
  }));
  g_assert_true(nav.scope() == NavigationScope::Filters);
  g_assert_cmpuint(gtk_drop_down_get_selected(GTK_DROP_DOWN(sort)), ==, 1);
  focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(focused);
  g_assert_true(gtk_widget_is_ancestor(focused, sort));

  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_for_popup_scope(nav));
  window.handle_controller_action(ControllerAction::Down);
  settle();
  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([&window] {
    return find_mapped_popover(GTK_WIDGET(window.gobj())) == nullptr;
  }));
  g_assert_cmpuint(gtk_drop_down_get_selected(GTK_DROP_DOWN(sort)), ==, 2);
  g_assert_true(nav.scope() == NavigationScope::Filters);
}

void test_checkbox_and_toggle_controls() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  window.handle_controller_action(ControllerAction::Filters);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Filters);
  g_assert_nonnull(nav.focused_control());

  GtkWidget* favourites = nullptr;
  for (int step = 0; step < 8; ++step) {
    GtkWidget* control = nav.focused_control();
    if (control != nullptr && GTK_IS_TOGGLE_BUTTON(control)) {
      const char* text = gtk_button_get_label(GTK_BUTTON(control));
      if (text != nullptr && std::string(text) == "Favourites") {
        favourites = control;
        break;
      }
    }
    window.handle_controller_action(ControllerAction::Right);
    settle();
  }
  g_assert_nonnull(favourites);
  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([favourites] {
    return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(favourites));
  }));
  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([favourites] {
    return !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(favourites));
  }));

  GtkWidget* installed_only =
      find_check(GTK_WIDGET(window.gobj()), "Installed only");
  g_assert_nonnull(installed_only);
  bool reached = false;
  for (int step = 0; step < 8; ++step) {
    if (nav.focused_control() == installed_only) {
      reached = true;
      break;
    }
    window.handle_controller_action(ControllerAction::Right);
    settle();
  }
  g_assert_true(reached);
  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([installed_only] {
    return gtk_check_button_get_active(GTK_CHECK_BUTTON(installed_only));
  }));
  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([installed_only] {
    return !gtk_check_button_get_active(GTK_CHECK_BUTTON(installed_only));
  }));

  // Select/View again returns to the previous scope.
  window.handle_controller_action(ControllerAction::Filters);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Grid);
  assert_grid_focus(window);
}

void test_slider_normal_and_large_steps() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  GtkWidget* scale =
      gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 100, 1);
  gtk_box_prepend(GTK_BOX(fixture.library().filter_controls().gobj()), scale);
  settle();

  window.handle_controller_action(ControllerAction::Filters);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Filters);
  g_assert_nonnull(nav.focused_control());
  g_assert_true(nav.focused_control() == scale);
  GtkAdjustment* adjustment = gtk_range_get_adjustment(GTK_RANGE(scale));
  const double step = gtk_adjustment_get_step_increment(adjustment);
  const double page = gtk_adjustment_get_page_increment(adjustment);
  g_assert_cmpfloat(step, >, 0.0);
  g_assert_cmpfloat(page, >, 0.0);

  window.handle_controller_action(ControllerAction::Right);
  g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), ==, step);
  window.handle_controller_action(ControllerAction::Left);
  g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), ==, 0.0);
  window.handle_controller_action(ControllerAction::PageDown);
  g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), ==, page);
  window.handle_controller_action(ControllerAction::PageUp);
  g_assert_cmpfloat(gtk_adjustment_get_value(adjustment), ==, 0.0);
}

void test_modal_traps_focus_and_cancel_is_safe() {
  Fixture fixture(games(30));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  window.handle_controller_action(ControllerAction::Down);
  settle();
  const std::string selected = nav.selected_game_id();

  Gtk::Dialog dialog;
  dialog.set_transient_for(window);
  dialog.set_modal(true);
  dialog.set_hide_on_close(true);
  dialog.set_default_size(360, 220);
  dialog.add_button("Cancel", static_cast<int>(Gtk::ResponseType::CANCEL));
  dialog.add_button("Delete", 2);
  dialog.set_default_response(static_cast<int>(Gtk::ResponseType::CANCEL));
  bool deleted = false;
  bool cancelled = false;
  dialog.signal_response().connect([&deleted, &cancelled](int response) {
    if (response == 2) {
      deleted = true;
    } else if (response == static_cast<int>(Gtk::ResponseType::CANCEL)) {
      cancelled = true;
    }
  });
  dialog.present();
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));

  GtkWidget* modal = mapped_modal_window();
  g_assert_nonnull(modal);
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Modal);
  for (int step = 0; step < 6; ++step) {
    GtkWidget* focused = gtk_root_get_focus(GTK_ROOT(modal));
    g_assert_nonnull(focused);
    g_assert_true(gtk_widget_is_ancestor(focused, modal));
    window.handle_controller_action(
        step % 2 == 0 ? ControllerAction::Down : ControllerAction::Up);
    settle();
  }
  GtkWidget* focused = gtk_root_get_focus(GTK_ROOT(modal));
  g_assert_nonnull(focused);
  g_assert_true(gtk_widget_is_ancestor(focused, modal));

  window.handle_controller_action(ControllerAction::Back);
  g_assert_true(wait_until([&dialog] { return !dialog.get_visible(); }));
  g_assert_false(deleted);
  g_assert_false(cancelled);
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());
  assert_grid_focus(window);
}

void test_preferences_switch_row_in_modal() {
  Fixture fixture(games(20));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.preferences", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  // The next controller action notices the modal and traps focus in it.
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Modal);
  GtkWidget* modal = mapped_modal_window();
  g_assert_nonnull(modal);
  GtkWidget* switch_row = find_widget_type(modal, ADW_TYPE_SWITCH_ROW);
  g_assert_nonnull(switch_row);

  bool reached = false;
  for (int step = 0; step < 6; ++step) {
    if (nav.focused_control() == switch_row) {
      reached = true;
      break;
    }
    window.handle_controller_action(ControllerAction::Down);
    settle();
  }
  g_assert_true(reached);

  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([switch_row] {
    return adw_switch_row_get_active(ADW_SWITCH_ROW(switch_row));
  }));
  window.handle_controller_action(ControllerAction::Activate);
  g_assert_true(wait_until([switch_row] {
    return !adw_switch_row_get_active(ADW_SWITCH_ROW(switch_row));
  }));

  window.handle_controller_action(ControllerAction::Back);
  g_assert_true(wait_until([] { return mapped_modal_window() == nullptr; }));
  g_assert_true(nav.scope() == NavigationScope::Grid);
  assert_grid_focus(window);
}

void test_preferences_close_affordance() {
  Fixture fixture(games(20));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  g_assert_true(has_accel("win.preferences", "<Control>d"));
  g_assert_true(has_accel("win.close-preferences", "<Control>w"));

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.preferences", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  GtkWidget* modal = mapped_modal_window();
  g_assert_nonnull(modal);
  g_assert_true(gtk_window_get_application(GTK_WINDOW(modal)) == application->gobj());
  GtkWidget* titlebar = gtk_window_get_titlebar(GTK_WINDOW(modal));
  g_assert_nonnull(titlebar);
  g_assert_true(GTK_IS_HEADER_BAR(titlebar));
  GtkWidget* close = find_mapped_button_icon(titlebar, "window-close-symbolic");
  g_assert_nonnull(close);
  g_assert_true(gtk_widget_get_focusable(close));
  g_assert_true(gtk_widget_get_can_focus(close));
  const char* tooltip = gtk_widget_get_tooltip_text(close);
  g_assert_nonnull(tooltip);
  g_assert_nonnull(g_strstr_len(tooltip, -1, "Close Preferences"));

  // The close button is part of the modal focus ring, not just a pointer target.
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Modal);
  window.handle_controller_action(ControllerAction::Up);
  settle();
  g_assert_true(nav.focused_control() == close);

  g_assert_true(gtk_widget_activate(close));
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.preferences", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  modal = mapped_modal_window();
  dismiss_with_escape(modal);
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.preferences", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  modal = mapped_modal_window();
  gtk_widget_activate_action(modal, "win.close-preferences", nullptr);
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));
}

void test_preferences_escape_restores_scope_and_focus() {
  Fixture fixture(games(20));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  window.handle_controller_action(ControllerAction::Down);
  settle();
  const std::string selected = nav.selected_game_id();
  g_assert_false(selected.empty());

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.preferences", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Modal);

  GtkWidget* modal = mapped_modal_window();
  dismiss_with_escape(modal);
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));

  // No controller press after dismissal: the scope and focus are already back.
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());
  assert_grid_focus(window);
}

void test_dialog_close_restores_pointer_opener() {
  Fixture fixture(games(20));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  nav.set_pointer_input();
  settle();

  GtkWidget* menu_button =
      find_widget_type(GTK_WIDGET(window.gobj()), GTK_TYPE_MENU_BUTTON);
  g_assert_nonnull(menu_button);
  gtk_widget_grab_focus(menu_button);
  settle();

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.preferences", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  GtkWidget* modal = mapped_modal_window();
  dismiss_with_escape(modal);
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));

  GtkWidget* focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_nonnull(focused);
  g_assert_true(focused == menu_button ||
                gtk_widget_is_ancestor(focused, menu_button));
}

void test_about_close_affordance_and_version() {
  Fixture fixture(games(20));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.about", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  GtkWidget* modal = mapped_modal_window();
  g_assert_nonnull(modal);
  g_assert_true(GTK_IS_ABOUT_DIALOG(modal));
  g_assert_true(gtk_window_get_application(GTK_WINDOW(modal)) == application->gobj());
  const char* version = gtk_about_dialog_get_version(GTK_ABOUT_DIALOG(modal));
  g_assert_nonnull(version);
  g_assert_cmpstr(version, ==, "0.4.3");
  GtkWidget* titlebar = gtk_window_get_titlebar(GTK_WINDOW(modal));
  g_assert_nonnull(titlebar);
  g_assert_true(GTK_IS_HEADER_BAR(titlebar));
  GtkWidget* close = find_mapped_button_icon(titlebar, "window-close-symbolic");
  g_assert_nonnull(close);
  g_assert_true(gtk_widget_get_focusable(close));
  g_assert_true(gtk_widget_get_can_focus(close));
  const char* tooltip = gtk_widget_get_tooltip_text(close);
  g_assert_nonnull(tooltip);
  g_assert_nonnull(g_strstr_len(tooltip, -1, "Close About"));

  g_assert_true(gtk_widget_activate(close));
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.about", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  modal = mapped_modal_window();
  gtk_widget_activate_action(modal, "win.close-preferences", nullptr);
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.about", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  modal = mapped_modal_window();
  dismiss_with_escape(modal);
  g_assert_true(wait_until([modal] { return !gtk_widget_get_visible(modal); }));

  gtk_widget_activate_action(GTK_WIDGET(window.gobj()), "win.about", nullptr);
  g_assert_true(wait_until([] { return mapped_modal_window() != nullptr; }));
  const std::string selected = nav.selected_game_id();
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.scope() == NavigationScope::Modal);
  window.handle_controller_action(ControllerAction::Back);
  g_assert_true(wait_until([] { return mapped_modal_window() == nullptr; }));
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, selected.c_str());
  assert_grid_focus(window);
}

void test_input_mode_handoff() {
  Fixture fixture(games(40));
  Window& window = fixture.w();
  auto& nav = fixture.nav();
  fixture.wake();
  window.handle_controller_action(ControllerAction::Down);
  settle();
  const guint before = selected_position(window);
  const std::string selected = nav.selected_game_id();

  nav.set_pointer_input();
  g_assert_true(nav.input_mode() == InputMode::Pointer);
  g_assert_false(window.has_css_class("controller-input"));

  GtkWidget* installed_only =
      find_check(GTK_WIDGET(window.gobj()), "Installed only");
  g_assert_nonnull(installed_only);
  gtk_widget_grab_focus(installed_only);
  settle();
  GtkWidget* focused = focused_widget(GTK_WIDGET(window.gobj()));
  g_assert_true(focused == installed_only ||
                gtk_widget_is_ancestor(focused, installed_only));

  const guint columns = fixture.library().controller_columns();
  const int target = move_target(before, 40, columns, ControllerAction::Down);
  window.handle_controller_action(ControllerAction::Down);
  settle();
  g_assert_true(nav.input_mode() == InputMode::Controller);
  g_assert_true(window.has_css_class("controller-input"));
  g_assert_true(nav.scope() == NavigationScope::Grid);
  g_assert_cmpuint(assert_grid_focus(window), ==, static_cast<guint>(target));
  const std::string target_title = model_string(window, static_cast<guint>(target));
  g_assert_cmpstr(nav.selected_game_id().c_str(), ==, target_title.c_str());
  g_assert_cmpstr(selected.c_str(), !=, nav.selected_game_id().c_str());
}

void test_navigation_debug_channel() {
  const std::string disabled_path = temp_root + "/nav-debug-disabled.log";
  gameslauncher::NavigationDebugLog disabled{
      gameslauncher::NavigationDebugConfig{false, disabled_path}};
  g_assert_false(disabled.enabled());
  g_assert_false(disabled.write("must not be written"));
  g_assert_false(std::filesystem::exists(disabled_path));

  const std::string path = temp_root + "/nav-debug.log";
  {
    gameslauncher::NavigationDebugLog log{
        gameslauncher::NavigationDebugConfig{true, path}};
    g_assert_true(log.enabled());
    g_assert_true(log.write("scope=header registered root=GtkHeaderBar"));
    g_assert_true(log.write("action=right scope=header"));
  }
  struct stat info {};
  g_assert_cmpint(::stat(path.c_str(), &info), ==, 0);
  g_assert_cmpuint(info.st_mode & 0777, ==, 0600);

  std::ifstream input(path);
  std::string line;
  g_assert_true(std::getline(input, line));
  g_assert_cmpstr(line.c_str(), ==,
                  "[lgl-nav] scope=header registered root=GtkHeaderBar");
  g_assert_true(std::getline(input, line));
  g_assert_cmpstr(line.c_str(), ==, "[lgl-nav] action=right scope=header");
  g_assert_false(std::getline(input, line));

  const std::string none = gameslauncher::describe_widget(nullptr);
  g_assert_cmpstr(none.c_str(), ==, "none");
  const std::string rect = gameslauncher::describe_rect(1, 2, 30, 40);
  g_assert_cmpstr(rect.c_str(), ==, "(1,2,30,40)");

  Gtk::Button button;
  button.set_label("Refresh");
  button.add_css_class("gl-action");
  const std::string description =
      gameslauncher::describe_widget(GTK_WIDGET(button.gobj()));
  g_assert_true(description.find("GtkButton") != std::string::npos);
  g_assert_true(description.find("gl-action") != std::string::npos);
  g_assert_true(description.find("[label=\"Refresh\"]") != std::string::npos);
  g_assert_true(description.find("[mapped=0]") != std::string::npos);
  g_assert_true(description.find("[sensitive=1]") != std::string::npos);
  g_assert_true(description.find("[focusable=1]") != std::string::npos);
}

} // namespace

int main(int argc, char** argv) {
  set_temp_environment();
  adw_init();
  application =
      Gtk::Application::create("com.linuxgamerlife.controller-window-tests");
  application->register_application();
  g_test_init(&argc, &argv, nullptr);

  g_test_add_func("/controller-window/grid-scope", test_grid_scope_bootstrap);
  g_test_add_func("/controller-window/first-direction",
                  test_first_direction_moves_once);
  g_test_add_func("/controller-window/grid-back",
                  test_grid_back_is_safe_and_truthful);
  g_test_add_func("/controller-window/details-empty",
                  test_details_empty_collect_is_unhandled);
  g_test_add_func("/controller-window/grid-columns",
                  test_grid_rows_at_multiple_column_counts);
  g_test_add_func("/controller-window/boundaries",
                  test_header_and_filter_boundaries);
  g_test_add_func("/controller-window/virtualized-scroll",
                  test_virtualized_scrolling_holds_focus);
  g_test_add_func("/controller-window/resize-filter",
                  test_resize_and_filter_keep_focus);
  g_test_add_func("/controller-window/actions",
                  test_activate_secondary_details_and_home);
  g_test_add_func("/controller-window/search", test_search_entry_and_exit);
  g_test_add_func("/controller-window/paging", test_paging_grid_and_details);
  g_test_add_func("/controller-window/menu", test_start_menu_toggle);
  g_test_add_func("/controller-window/dropdown",
                  test_dropdown_current_value_and_cancel);
  g_test_add_func("/controller-window/checkbox",
                  test_checkbox_and_toggle_controls);
  g_test_add_func("/controller-window/slider", test_slider_normal_and_large_steps);
  g_test_add_func("/controller-window/modal",
                  test_modal_traps_focus_and_cancel_is_safe);
  g_test_add_func("/controller-window/preferences",
                  test_preferences_switch_row_in_modal);
  g_test_add_func("/controller-window/preferences-close",
                  test_preferences_close_affordance);
  g_test_add_func("/controller-window/preferences-escape-focus",
                  test_preferences_escape_restores_scope_and_focus);
  g_test_add_func("/controller-window/dialog-pointer-opener",
                  test_dialog_close_restores_pointer_opener);
  g_test_add_func("/controller-window/about-close",
                  test_about_close_affordance_and_version);
  g_test_add_func("/controller-window/input-handoff", test_input_mode_handoff);
  g_test_add_func("/controller-window/nav-debug", test_navigation_debug_channel);

  const int status = g_test_run();
  std::error_code error;
  if (!temp_root.empty() &&
      !std::filesystem::remove_all(temp_root, error) && error) {
    g_warning("Could not remove temporary test root: %s", error.message().c_str());
  }
  return status;
}
