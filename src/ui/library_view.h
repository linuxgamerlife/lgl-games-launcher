#pragma once

#include "core/library.h"
#include "platform/controller.h"

#include <gtkmm/box.h>
#include <gtkmm/checkbutton.h>
#include <gtkmm/dropdown.h>
#include <gtkmm/flowbox.h>
#include <gtkmm/gridview.h>
#include <gtkmm/label.h>
#include <gtkmm/scrolledwindow.h>
#include <gtkmm/searchentry.h>
#include <gtkmm/singleselection.h>
#include <gtkmm/stack.h>
#include <gtkmm/stringlist.h>
#include <gtkmm/togglebutton.h>
#include <sigc++/signal.h>

#include <map>
#include <string>
#include <vector>

namespace gameslauncher {

enum class GridMove { Moved, TopBoundary, BottomBoundary, Unavailable };

struct GridCursor {
  std::string app_id;
  unsigned int position = 0;
  unsigned int column = 0;
  unsigned int columns = 1;
  unsigned int count = 0;
};

class LibraryView : public Gtk::Box {
public:
  LibraryView();

  void set_games(std::vector<Game> games);
  void set_sort_mode(const std::string& sort);
  void set_show_hidden(bool value);
  void set_installed_only(bool value);
  void update_game_flags(const std::string& app_id, const GameFlags& flags);
  void show_all();
  void refresh();
  void set_cover_size(int pixels);

  // Semantic scopes the controller state machine drives. The grid owns its
  // selection and the GTK list-item focus; the filter bar owns its controls.
  [[nodiscard]] Gtk::Widget& filter_controls() { return m_filter_bar; }
  [[nodiscard]] Gtk::Widget& grid_widget() { return m_grid; }
  [[nodiscard]] Gtk::Widget& search_control() { return m_search; }

  void controller_set_active(bool active);
  [[nodiscard]] bool controller_active() const { return m_controller_focus_active; }
  [[nodiscard]] GridCursor controller_cursor();
  [[nodiscard]] unsigned int controller_columns();
  [[nodiscard]] GridMove controller_move(const std::string& current_id,
                                          unsigned int column,
                                          ControllerAction direction);
  bool controller_focus_game(const std::string& app_id);
  bool controller_focus_column(unsigned int column);
  bool controller_page(int direction);
  bool controller_activate();

  sigc::signal<void(const std::string&)>& signal_open_game() { return m_open_game; }
  sigc::signal<void(const std::string&)>& signal_sort_changed() { return m_sort_changed; }
  sigc::signal<void(bool)>& signal_show_hidden_changed() { return m_show_hidden_changed; }
  sigc::signal<void(bool)>& signal_installed_only_changed() { return m_installed_only_changed; }

private:
  void apply();
  void reload_cards();
  [[nodiscard]] unsigned int controller_position_of(const std::string& app_id) const;
  [[nodiscard]] unsigned int controller_visible_rows();
  void focus_controller_position(unsigned int position);
  bool reconcile_controller_focus();

  std::vector<Game> m_games;
  std::map<std::string, Game> m_by_id;
  std::string m_sort = "title";
  std::string m_source = "all";
  bool m_show_hidden = false;
  bool m_installed_only = false;
  bool m_favorites_only = false;
  int m_cover_size = 160;
  unsigned int m_controller_columns = 2;
  bool m_controller_focus_active = false;
  bool m_focus_tick_active = false;
  unsigned int m_focus_attempts = 0;

  Gtk::Box m_filter_bar;
  Gtk::Box m_filter_row;
  Gtk::FlowBox m_filter_controls;
  Gtk::SearchEntry m_search;
  Gtk::ToggleButton m_favorites;
  Gtk::CheckButton m_show_hidden_button;
  Gtk::CheckButton m_installed_only_button;
  Gtk::DropDown m_source_dropdown;
  Glib::RefPtr<Gtk::StringList> m_source_model;
  Gtk::DropDown m_sort_dropdown;
  Glib::RefPtr<Gtk::StringList> m_sort_model;
  Gtk::Stack m_stack;
  Gtk::ScrolledWindow m_scroller;
  Gtk::GridView m_grid;
  Glib::RefPtr<Gtk::StringList> m_model;
  Glib::RefPtr<Gtk::SingleSelection> m_selection;
  Gtk::Label m_empty;
  sigc::signal<void(const std::string&)> m_open_game;
  sigc::signal<void(const std::string&)> m_sort_changed;
  sigc::signal<void(bool)> m_show_hidden_changed;
  sigc::signal<void(bool)> m_installed_only_changed;
};

} // namespace gameslauncher
