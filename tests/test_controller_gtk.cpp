#include "core/library.h"
#include "ui/gamepad_navigation.h"
#include "ui/library_view.h"

#include <adwaita.h>
#include <gtkmm/application.h>
#include <gtkmm/applicationwindow.h>
#include <gtkmm/box.h>
#include <gtkmm/button.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/dropdown.h>
#include <gtkmm/flowbox.h>
#include <gtkmm/menubutton.h>
#include <gtkmm/popover.h>
#include <gtkmm/stringlist.h>
#include <gtkmm/togglebutton.h>

#include <glib.h>

#include <iomanip>
#include <sstream>
#include <vector>

namespace {

void settle() {
  for (int pass = 0; pass < 40; ++pass) {
    while (g_main_context_iteration(nullptr, false)) {
    }
    g_usleep(2'000);
  }
}

GtkWidget* find_widget(GtkWidget* root, GType type) {
  if (G_TYPE_CHECK_INSTANCE_TYPE(root, type)) {
    return root;
  }
  for (GtkWidget* child = gtk_widget_get_first_child(root); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (GtkWidget* found = find_widget(child, type)) {
      return found;
    }
  }
  return nullptr;
}

guint focused_grid_position(GtkWidget* focused) {
  for (GtkWidget* widget = focused; widget != nullptr;
       widget = gtk_widget_get_parent(widget)) {
    const gpointer value =
        g_object_get_data(G_OBJECT(widget), "lgl-grid-position");
    if (value != nullptr) {
      return GPOINTER_TO_UINT(value) - 1;
    }
  }
  return GTK_INVALID_LIST_POSITION;
}

std::vector<gameslauncher::Game> games(unsigned int count) {
  std::vector<gameslauncher::Game> result;
  result.reserve(count);
  for (unsigned int index = 0; index < count; ++index) {
    std::ostringstream id;
    id << "game-" << std::setw(3) << std::setfill('0') << index;
    gameslauncher::Game game;
    game.app_id = id.str();
    game.title = id.str();
    game.source = "Test";
    game.installed = true;
    result.push_back(std::move(game));
  }
  return result;
}

void test_grid_focus_and_activation() {
  gameslauncher::LibraryView library;
  Gtk::ApplicationWindow window;
  window.set_default_size(560, 420);
  window.set_child(library);
  window.present();
  library.set_games(games(80));
  settle();

  gameslauncher::GamepadNavigation navigation(window, library);
  g_assert_true(
      library.move_controller(gameslauncher::ControllerAction::Down));
  settle();
  for (int move = 0; move < 12; ++move) {
    if (move == 4) {
      window.set_default_size(760, 420);
      settle();
    } else if (move == 7) {
      library.set_installed_only(true);
      settle();
    }
    navigation.handle(gameslauncher::ControllerAction::Down);
    settle();

    GtkWidget* grid =
        find_widget(GTK_WIDGET(window.gobj()), GTK_TYPE_GRID_VIEW);
    g_assert_nonnull(grid);
    auto* selection =
        GTK_SINGLE_SELECTION(gtk_grid_view_get_model(GTK_GRID_VIEW(grid)));
    const guint selected = gtk_single_selection_get_selected(selection);
    GtkWidget* focused = gtk_root_get_focus(GTK_ROOT(window.gobj()));
    g_assert_nonnull(focused);
    g_assert_true(gtk_widget_is_ancestor(focused, grid));
    g_assert_cmpuint(focused_grid_position(focused), ==, selected);
    GtkWidget* card = gtk_widget_get_first_child(focused);
    g_assert_nonnull(card);
    g_assert_false(gtk_widget_get_focusable(card));
  }

  std::string opened;
  library.signal_open_game().connect(
      [&opened](const std::string& id) { opened = id; });
  GtkWidget* grid =
      find_widget(GTK_WIDGET(window.gobj()), GTK_TYPE_GRID_VIEW);
  auto* selection =
      GTK_SINGLE_SELECTION(gtk_grid_view_get_model(GTK_GRID_VIEW(grid)));
  const guint selected = gtk_single_selection_get_selected(selection);
  auto* selected_item = GTK_STRING_OBJECT(
      g_list_model_get_item(G_LIST_MODEL(selection), selected));
  const std::string selected_id =
      gtk_string_object_get_string(selected_item);
  g_object_unref(selected_item);
  navigation.handle(gameslauncher::ControllerAction::Activate);
  g_assert_cmpstr(opened.c_str(), ==, selected_id.c_str());
  window.close();
  settle();
}

void test_flowbox_semantic_activation() {
  gameslauncher::LibraryView library;
  Gtk::ApplicationWindow window;
  Gtk::FlowBox flow;
  Gtk::CheckButton check("Check");
  Gtk::ToggleButton toggle("Toggle");
  Gtk::DropDown dropdown(
      Gtk::StringList::create({"First", "Second"}));
  GtkWidget* gtk_switch = gtk_switch_new();
  GtkWidget* switch_row = adw_switch_row_new();
  adw_preferences_row_set_title(ADW_PREFERENCES_ROW(switch_row), "Switch row");
  flow.set_selection_mode(Gtk::SelectionMode::NONE);
  flow.append(check);
  flow.append(toggle);
  flow.append(dropdown);
  gtk_flow_box_append(flow.gobj(), gtk_switch);
  gtk_flow_box_append(flow.gobj(), switch_row);
  window.set_child(flow);
  window.present();
  settle();

  gameslauncher::GamepadNavigation navigation(window, library);
  GtkWidget* wrapper = gtk_widget_get_parent(GTK_WIDGET(check.gobj()));
  g_assert_nonnull(wrapper);
  gtk_widget_grab_focus(wrapper);
  navigation.handle(gameslauncher::ControllerAction::Activate);
  g_assert_true(check.get_active());

  gtk_widget_grab_focus(
      gtk_widget_get_parent(GTK_WIDGET(toggle.gobj())));
  navigation.handle(gameslauncher::ControllerAction::Activate);
  settle();
  g_assert_true(toggle.get_active());

  dropdown.grab_focus();
  navigation.handle(gameslauncher::ControllerAction::Activate);
  settle();
  g_assert_nonnull(
      find_widget(GTK_WIDGET(window.gobj()), GTK_TYPE_POPOVER));
  navigation.handle(gameslauncher::ControllerAction::Back);

  gtk_widget_grab_focus(gtk_widget_get_parent(gtk_switch));
  navigation.handle(gameslauncher::ControllerAction::Activate);
  g_assert_true(gtk_switch_get_active(GTK_SWITCH(gtk_switch)));

  gtk_widget_grab_focus(gtk_widget_get_parent(switch_row));
  navigation.handle(gameslauncher::ControllerAction::Activate);
  g_assert_true(adw_switch_row_get_active(ADW_SWITCH_ROW(switch_row)));
  window.close();
  settle();
}

void test_popup_initial_focus_and_restore() {
  gameslauncher::LibraryView library;
  Gtk::ApplicationWindow window;
  Gtk::Box box(Gtk::Orientation::VERTICAL);
  Gtk::Popover popover;
  Gtk::Box popup_box(Gtk::Orientation::VERTICAL);
  Gtk::Button first("First");
  Gtk::Button second("Second");
  bool second_activated = false;
  second.signal_clicked().connect(
      [&second_activated] { second_activated = true; });
  Gtk::MenuButton menu;
  popup_box.append(first);
  popup_box.append(second);
  popover.set_child(popup_box);
  menu.set_label("Menu");
  menu.set_popover(popover);
  box.append(menu);
  window.set_child(box);
  auto action = Gio::SimpleAction::create("menu");
  action->signal_activate().connect([&menu](const Glib::VariantBase&) {
    menu.popup();
  });
  window.add_action(action);
  window.present();
  menu.grab_focus();
  settle();

  gameslauncher::GamepadNavigation navigation(window, library);
  navigation.handle(gameslauncher::ControllerAction::Menu);
  settle();
  g_assert_true(popover.get_visible());
  g_assert_true(first.has_focus());

  navigation.handle(gameslauncher::ControllerAction::Down);
  g_assert_true(second.has_focus());
  navigation.handle(gameslauncher::ControllerAction::Activate);
  settle();
  g_assert_true(second_activated);
  navigation.handle(gameslauncher::ControllerAction::Back);
  settle();
  g_assert_false(popover.get_visible());
  GtkWidget* restored = gtk_root_get_focus(GTK_ROOT(window.gobj()));
  g_assert_true(restored == GTK_WIDGET(menu.gobj()) ||
                gtk_widget_is_ancestor(restored, GTK_WIDGET(menu.gobj())));
  window.close();
  settle();
}

} // namespace

int main(int argc, char** argv) {
  auto application =
      Gtk::Application::create("com.linuxgamerlife.controller-tests");
  application->register_application();
  adw_init();
  g_test_init(&argc, &argv, nullptr);
  g_test_add_func("/controller-gtk/grid", test_grid_focus_and_activation);
  g_test_add_func("/controller-gtk/flowbox", test_flowbox_semantic_activation);
  g_test_add_func("/controller-gtk/popup", test_popup_initial_focus_and_restore);
  return g_test_run();
}
