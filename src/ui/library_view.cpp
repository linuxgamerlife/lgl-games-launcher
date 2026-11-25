#include "ui/library_view.h"

#include "core/format.h"
#include "ui/cover_cache.h"
#include "ui/gamepad_navigation.h"
#include "ui/picture_util.h"

#include <gtkmm/image.h>
#include <gtkmm/listitem.h>
#include <gtkmm/listitemfactory.h>
#include <gtkmm/signallistitemfactory.h>
#include <gtkmm/picture.h>
#include <gtkmm/searchentry.h>
#include <gtkmm/stringobject.h>
#include <pangomm/layout.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <utility>

namespace gameslauncher {
namespace {

class GameCard final : public Gtk::Box {
public:
  GameCard() : Gtk::Box(Gtk::Orientation::VERTICAL, 6) {
    add_css_class("game-card");
    set_halign(Gtk::Align::CENTER);
    m_cover_frame.add_css_class("cover-frame");
    m_cover_frame.set_overflow(Gtk::Overflow::HIDDEN);
    m_cover_frame.append(m_picture);
    m_picture.set_can_shrink(true);
    m_picture.set_content_fit(Gtk::ContentFit::COVER);
    m_picture.set_halign(Gtk::Align::FILL);
    m_picture.set_valign(Gtk::Align::FILL);
    append(m_cover_frame);
    m_title.set_justify(Gtk::Justification::CENTER);
    m_title.set_wrap(true);
    m_title.set_lines(2);
    m_title.set_ellipsize(Pango::EllipsizeMode::END);
    m_title.set_max_width_chars(18);
    m_title.add_css_class("cover-title");
    append(m_title);
    m_meta.set_justify(Gtk::Justification::CENTER);
    m_meta.add_css_class("muted");
    m_meta.add_css_class("small");
    append(m_meta);
    m_favorite.set_halign(Gtk::Align::CENTER);
    m_favorite.add_css_class("small");
    append(m_favorite);

    // GTK creates a card for every entry, including those scrolled far out of
    // view. Decoding a cover for all of them would keep hundreds of textures
    // alive, so only a mapped card holds its artwork.
    signal_map().connect([this] { load_art(); });
    signal_unmap().connect([this] { clear_art(); });
  }

  void set_game(const Game& game, int cover_size) {
    const int height = cover_size * 3 / 2;
    m_cover_frame.set_size_request(cover_size, height);
    m_picture.set_size_request(cover_size, height);
    m_picture.set_content_fit(game.kind == GameKind::Faugus ? Gtk::ContentFit::CONTAIN
                                                           : Gtk::ContentFit::COVER);
    if (!game.cover_path.empty() && std::filesystem::is_regular_file(game.cover_path)) {
      m_cover_path = game.cover_path;
      m_cover_width = cover_size * 2;
      m_cover_height = height * 2;
    } else {
      m_cover_path.clear();
    }
    if (get_mapped()) {
      load_art();
    } else {
      clear_art();
    }
    m_title.set_text(game.title);
    std::string meta = game.source;
    if (!game.installed) {
      meta += " · not installed";
    } else if (game.playtime_minutes > 0) {
      meta += " · " + format_playtime(game.playtime_minutes);
    }
    m_meta.set_text(meta);
    m_favorite.set_text(game.flags.favorite ? "★" : "");
    set_tooltip_text(game.title);
    set_size_request(cover_size + 12, -1);
  }

  // Drops the decoded texture so a pooled or off-screen card does not keep
  // artwork alive.
  void clear_art() {
    set_resource_picture(m_picture, "/com/linuxgamerlife/gameslauncher/icons/no-art.png");
  }

private:
  void load_art() {
    if (m_cover_path.empty()) {
      clear_art();
      return;
    }
    // A thumbnail is a few KB, so the common path decodes in about a
    // millisecond instead of decoding the full cover on every scroll.
    const std::string thumbnail =
        cover_thumbnail(m_cover_path, m_cover_width, m_cover_height);
    if (!thumbnail.empty()) {
      if (auto texture = cover_texture(thumbnail)) {
        m_picture.set_paintable(texture);
        return;
      }
    }
    try {
      set_picture_scaled(m_picture, m_cover_path, m_cover_width, m_cover_height);
    } catch (const Glib::Error&) {
      clear_art();
    }
  }

  std::string m_cover_path;
  int m_cover_width = 0;
  int m_cover_height = 0;

  Gtk::Box m_cover_frame;
  Gtk::Picture m_picture;
  Gtk::Label m_title;
  Gtk::Label m_meta;
  Gtk::Label m_favorite;
};

} // namespace

LibraryView::LibraryView()
    : Gtk::Box(Gtk::Orientation::VERTICAL, 12) {
  add_css_class("body");
  set_hexpand(true);
  set_vexpand(true);

  m_filter_bar.set_orientation(Gtk::Orientation::VERTICAL);
  m_filter_bar.set_spacing(6);
  m_filter_bar.add_css_class("filter-bar");

  m_filter_row.set_orientation(Gtk::Orientation::HORIZONTAL);
  m_filter_row.set_spacing(8);
  m_search.set_placeholder_text("Search games…");
  m_search.set_hexpand(true);
  m_search.add_css_class("search-entry");
  m_search.signal_search_changed().connect([this] { apply(); });
  m_filter_row.append(m_search);
  m_filter_bar.append(m_filter_row);

  // A FlowBox wraps the controls instead of forcing the window to stay as wide
  // as every filter combined, so the window can be tiled to any width.
  m_filter_controls.set_selection_mode(Gtk::SelectionMode::NONE);
  m_filter_controls.set_homogeneous(false);
  m_filter_controls.set_column_spacing(8);
  m_filter_controls.set_row_spacing(6);
  m_filter_controls.set_min_children_per_line(1);
  m_filter_controls.set_max_children_per_line(12);
  m_filter_controls.set_valign(Gtk::Align::CENTER);
  m_filter_bar.append(m_filter_controls);

  m_favorites.set_label("Favourites");
  m_favorites.add_css_class("gl-small");
  m_favorites.signal_toggled().connect([this] {
    m_favorites_only = m_favorites.get_active();
    apply();
  });
  m_filter_controls.append(m_favorites);

  m_show_hidden_button.set_label("Show hidden");
  m_show_hidden_button.add_css_class("small");
  m_show_hidden_button.signal_toggled().connect([this] {
    m_show_hidden = m_show_hidden_button.get_active();
    m_show_hidden_changed.emit(m_show_hidden);
    apply();
  });
  m_filter_controls.append(m_show_hidden_button);

  m_installed_only_button.set_label("Installed only");
  m_installed_only_button.add_css_class("small");
  m_installed_only_button.signal_toggled().connect([this] {
    m_installed_only = m_installed_only_button.get_active();
    m_installed_only_changed.emit(m_installed_only);
    apply();
  });
  m_filter_controls.append(m_installed_only_button);

  m_source_model = Gtk::StringList::create(
      {"All sources", "Steam", "Faugus", "Epic", "EA", "Ubisoft"});
  m_source_dropdown.set_model(m_source_model);
  m_source_dropdown.set_selected(0);
  m_source_dropdown.set_tooltip_text("Filter by source");
  m_source_dropdown.property_selected().signal_changed().connect([this] {
    switch (m_source_dropdown.get_selected()) {
      case 1:
        m_source = "steam";
        break;
      case 2:
        m_source = "faugus";
        break;
      case 3:
        m_source = "epic";
        break;
      case 4:
        m_source = "ea";
        break;
      case 5:
        m_source = "ubisoft";
        break;
      default:
        m_source = "all";
        break;
    }
    apply();
  });
  m_filter_controls.append(m_source_dropdown);

  m_sort_model = Gtk::StringList::create({"Title", "Recently played", "Playtime"});
  m_sort_dropdown.set_model(m_sort_model);
  m_sort_dropdown.set_selected(0);
  m_sort_dropdown.set_tooltip_text("Sort games");
  m_sort_dropdown.property_selected().signal_changed().connect([this] {
    const guint selected = m_sort_dropdown.get_selected();
    m_sort = selected == 1 ? "recent" : (selected == 2 ? "playtime" : "title");
    m_sort_changed.emit(m_sort);
    apply();
  });
  m_filter_controls.append(m_sort_dropdown);
  append(m_filter_bar);

  m_grid.set_min_columns(2);
  m_grid.set_max_columns(12);
  m_grid.set_single_click_activate(true);
  m_grid.set_vexpand(true);
  m_grid.add_css_class("library-grid");

  auto factory = Gtk::SignalListItemFactory::create();
  factory->signal_setup().connect([](const Glib::RefPtr<Gtk::ListItem>& item) {
    auto* card = Gtk::make_managed<GameCard>();
    item->set_child(*card);
  });
  factory->signal_bind().connect([this](const Glib::RefPtr<Gtk::ListItem>& item) {
    auto* card = dynamic_cast<GameCard*>(item->get_child());
    auto object = std::dynamic_pointer_cast<Gtk::StringObject>(item->get_item());
    if (card == nullptr || object == nullptr) {
      return;
    }
    const auto found = m_by_id.find(object->get_string());
    if (found == m_by_id.end()) {
      return;
    }
    card->set_game(found->second, m_cover_size);
  });
  factory->signal_unbind().connect([](const Glib::RefPtr<Gtk::ListItem>& item) {
    if (auto* card = dynamic_cast<GameCard*>(item->get_child())) {
      card->clear_art();
    }
  });
  m_grid.set_factory(factory);
  m_grid.signal_activate().connect([this](guint position) {
    if (m_model == nullptr || position >= m_model->get_n_items()) {
      return;
    }
    m_open_game.emit(m_model->get_string(position));
  });

  m_model = Gtk::StringList::create();
  m_selection = Gtk::SingleSelection::create(m_model);
  m_grid.set_model(m_selection);

  m_scroller.set_policy(Gtk::PolicyType::AUTOMATIC, Gtk::PolicyType::AUTOMATIC);
  m_scroller.set_vexpand(true);
  m_scroller.set_child(m_grid);
  m_scroller.add_css_class("gl-scroller");

  m_empty.set_text("No games found.\nCheck that Steam or Faugus is installed and has a library.");
  m_empty.set_wrap(true);
  m_empty.set_justify(Gtk::Justification::CENTER);
  m_empty.add_css_class("muted");
  m_empty.add_css_class("empty-state");
  m_empty.set_vexpand(true);
  m_empty.set_valign(Gtk::Align::CENTER);

  m_stack.set_vexpand(true);
  m_stack.add(m_scroller, "grid");
  m_stack.add(m_empty, "empty");
  append(m_stack);
}

void LibraryView::set_games(std::vector<Game> games) {
  m_games = std::move(games);
  m_by_id.clear();
  for (const Game& game : m_games) {
    m_by_id[game.app_id] = game;
  }
  apply();
}

void LibraryView::set_sort_mode(const std::string& sort) {
  m_sort = sort;
  const guint index = sort == "recent" ? 1 : (sort == "playtime" ? 2 : 0);
  m_sort_dropdown.set_selected(index);
  apply();
}

void LibraryView::set_show_hidden(bool value) {
  m_show_hidden = value;
  m_show_hidden_button.set_active(value);
  apply();
}

void LibraryView::update_game_flags(const std::string& app_id, const GameFlags& flags) {
  GameFlags previous;
  for (Game& game : m_games) {
    if (game.app_id == app_id) {
      previous = game.flags;
      game.flags = flags;
      break;
    }
  }
  const auto found = m_by_id.find(app_id);
  if (found != m_by_id.end()) {
    found->second.flags = flags;
  }
  const bool was_visible = (!previous.hidden || m_show_hidden) &&
                           (!m_favorites_only || previous.favorite);
  const bool now_visible = (!flags.hidden || m_show_hidden) &&
                           (!m_favorites_only || flags.favorite);
  if (was_visible != now_visible || m_favorites_only) {
    apply();
  } else if (was_visible && previous.favorite != flags.favorite) {
    for (guint index = 0; index < m_model->get_n_items(); ++index) {
      if (m_model->get_string(index) == app_id) {
        m_model->splice(index, 1, {app_id});
        if (m_controller_focus_active) {
          focus_controller_position(index);
        }
        break;
      }
    }
  }
}

void LibraryView::set_installed_only(bool value) {
  m_installed_only = value;
  m_installed_only_button.set_active(value);
  apply();
}

void LibraryView::show_all() {
  m_search.set_text({});
  m_favorites.set_active(false);
  m_show_hidden_button.set_active(false);
  m_installed_only_button.set_active(false);
  m_favorites_only = false;
  m_show_hidden = false;
  m_installed_only = false;
  apply();
}

void LibraryView::set_cover_size(int pixels) {
  m_cover_size = std::clamp(pixels, 96, 260);
  reload_cards();
}

// Removes every item before repopulating so GTK unbinds the old cards. Setting
// the same model again would leave the existing textures in place.
void LibraryView::reload_cards() {
  if (m_model != nullptr) {
    m_model->splice(0, m_model->get_n_items(), {});
  }
  apply();
}

void LibraryView::refresh() { apply(); }

void LibraryView::controller_set_active(bool active) {
  m_controller_focus_active = active;
  if (!active) {
    m_focus_tick_active = false;
    return;
  }
  if (m_selection != nullptr) {
    const guint selected = m_selection->get_selected();
    if (selected != GTK_INVALID_LIST_POSITION) {
      focus_controller_position(selected);
    }
  }
}

// The column count comes from the items GTK has actually laid out. Positions
// and game ids are the navigation identity; bounds only describe the layout.
unsigned int LibraryView::controller_columns() {
  GtkWidget* grid = GTK_WIDGET(m_grid.gobj());
  if (!gtk_widget_get_mapped(grid)) {
    return m_controller_columns;
  }
  std::vector<float> x_positions;
  for (GtkWidget* child = gtk_widget_get_first_child(grid); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (!gtk_widget_get_mapped(child)) {
      continue;
    }
    graphene_rect_t bounds{};
    if (!gtk_widget_compute_bounds(child, grid, &bounds)) {
      continue;
    }
    const float x = bounds.origin.x;
    const bool known = std::any_of(
        x_positions.begin(), x_positions.end(),
        [x](float existing) { return std::abs(existing - x) < 2.0F; });
    if (!known) {
      x_positions.push_back(x);
    }
  }
  if (x_positions.size() >= 2) {
    m_controller_columns =
        std::clamp(static_cast<unsigned int>(x_positions.size()), 2U, 12U);
  }
  return m_controller_columns;
}

unsigned int LibraryView::controller_position_of(const std::string& app_id) const {
  if (m_model == nullptr) {
    return 0;
  }
  for (guint index = 0; index < m_model->get_n_items(); ++index) {
    if (m_model->get_string(index) == app_id) {
      return index;
    }
  }
  return m_model->get_n_items();
}

GridCursor LibraryView::controller_cursor() {
  GridCursor cursor;
  if (m_model == nullptr) {
    return cursor;
  }
  cursor.count = m_model->get_n_items();
  cursor.columns = controller_columns();
  guint selected = m_selection != nullptr ? m_selection->get_selected()
                                          : GTK_INVALID_LIST_POSITION;
  if (cursor.count > 0 &&
      (selected == GTK_INVALID_LIST_POSITION || selected >= cursor.count)) {
    selected = 0;
  }
  if (selected != GTK_INVALID_LIST_POSITION && selected < cursor.count) {
    cursor.position = selected;
    cursor.app_id = m_model->get_string(selected);
    cursor.column = selected % cursor.columns;
  }
  return cursor;
}

void LibraryView::focus_controller_position(unsigned int position) {
  if (m_model == nullptr || position >= m_model->get_n_items()) {
    return;
  }
  m_controller_focus_active = true;
  m_selection->set_selected(position);
  // Focus has to be on the list itself before scroll_to can hand it to the
  // item; otherwise GTK leaves focus on the control that had it.
  m_grid.grab_focus();
  m_grid.scroll_to(position,
                   Gtk::ListScrollFlags::FOCUS | Gtk::ListScrollFlags::SELECT);
  if (m_focus_tick_active) {
    return;
  }
  m_focus_tick_active = true;
  m_focus_attempts = 0;
  gtk_widget_add_tick_callback(
      GTK_WIDGET(m_grid.gobj()),
      +[](GtkWidget*, GdkFrameClock*, gpointer data) -> gboolean {
        auto* library = static_cast<LibraryView*>(data);
        if (!library->m_focus_tick_active) {
          return G_SOURCE_REMOVE;
        }
        if (library->reconcile_controller_focus() ||
            ++library->m_focus_attempts >= 30) {
          library->m_focus_tick_active = false;
          return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
      },
      this, nullptr);
}

// Keeps the single GTK list-item focus owner on the selected tile while
// virtualized cards are recycled, the window resizes, or a filter re-applies.
bool LibraryView::reconcile_controller_focus() {
  if (!m_controller_focus_active || m_selection == nullptr) {
    return true;
  }
  const guint selected = m_selection->get_selected();
  if (selected == GTK_INVALID_LIST_POSITION) {
    return true;
  }
  m_grid.grab_focus();
  m_grid.scroll_to(selected,
                   Gtk::ListScrollFlags::FOCUS | Gtk::ListScrollFlags::SELECT);
  GtkWidget* grid = GTK_WIDGET(m_grid.gobj());
  GtkRoot* root = gtk_widget_get_root(grid);
  GtkWidget* focused = root != nullptr ? gtk_root_get_focus(root) : nullptr;
  return focused != nullptr && gtk_widget_is_ancestor(focused, grid);
}

GridMove LibraryView::controller_move(const std::string& current_id,
                                      unsigned int column,
                                      ControllerAction direction) {
  if (m_model == nullptr || m_model->get_n_items() == 0) {
    return GridMove::Unavailable;
  }
  const unsigned int count = m_model->get_n_items();
  const unsigned int columns = controller_columns();
  unsigned int current = controller_position_of(current_id);
  if (current >= count) {
    const guint selected = m_selection->get_selected();
    current = selected < count ? selected : 0;
  }
  const int target =
      grid_navigation_target(current, count, columns, column, direction);
  if (target < 0) {
    if (direction == ControllerAction::Up) {
      return GridMove::TopBoundary;
    }
    if (direction == ControllerAction::Down) {
      return GridMove::BottomBoundary;
    }
    return GridMove::Moved;
  }
  focus_controller_position(static_cast<unsigned int>(target));
  return GridMove::Moved;
}

bool LibraryView::controller_focus_game(const std::string& app_id) {
  if (m_model == nullptr) {
    return false;
  }
  const unsigned int position = controller_position_of(app_id);
  if (position >= m_model->get_n_items()) {
    return false;
  }
  focus_controller_position(position);
  return true;
}

bool LibraryView::controller_focus_column(unsigned int column) {
  if (m_model == nullptr || m_model->get_n_items() == 0) {
    return false;
  }
  focus_controller_position(
      std::min(column, m_model->get_n_items() - 1));
  return true;
}

unsigned int LibraryView::controller_visible_rows() {
  GtkWidget* grid = GTK_WIDGET(m_grid.gobj());
  std::vector<float> y_positions;
  for (GtkWidget* child = gtk_widget_get_first_child(grid); child != nullptr;
       child = gtk_widget_get_next_sibling(child)) {
    if (!gtk_widget_get_mapped(child)) {
      continue;
    }
    graphene_rect_t bounds{};
    if (!gtk_widget_compute_bounds(child, grid, &bounds)) {
      continue;
    }
    const bool known = std::any_of(
        y_positions.begin(), y_positions.end(),
        [y = bounds.origin.y](float existing) { return std::abs(existing - y) < 2.0F; });
    if (!known) {
      y_positions.push_back(bounds.origin.y);
    }
  }
  return std::max(1U, static_cast<unsigned int>(y_positions.size()));
}

bool LibraryView::controller_page(int direction) {
  if (m_model == nullptr || m_model->get_n_items() == 0) {
    return false;
  }
  const unsigned int count = m_model->get_n_items();
  const unsigned int step =
      std::max(1U, controller_columns() * controller_visible_rows());
  const guint selected = m_selection->get_selected();
  const unsigned int current =
      selected != GTK_INVALID_LIST_POSITION && selected < count ? selected : 0;
  int target = static_cast<int>(current) + direction * static_cast<int>(step);
  target = std::clamp(target, 0, static_cast<int>(count) - 1);
  focus_controller_position(static_cast<unsigned int>(target));
  return true;
}

bool LibraryView::controller_activate() {
  if (m_model == nullptr) {
    return false;
  }
  const guint selected = m_selection->get_selected();
  if (selected == GTK_INVALID_LIST_POSITION ||
      selected >= m_model->get_n_items()) {
    return false;
  }
  m_open_game.emit(m_model->get_string(selected));
  return true;
}

void LibraryView::apply() {
  std::string selected_id;
  if (m_selection != nullptr && m_model != nullptr) {
    const guint current = m_selection->get_selected();
    if (current != GTK_INVALID_LIST_POSITION &&
        current < m_model->get_n_items()) {
      selected_id = m_model->get_string(current);
    }
  }
  LibraryFilter filter;
  filter.search = m_search.get_text();
  filter.sort = m_sort;
  filter.favorites_only = m_favorites_only;
  filter.show_hidden = m_show_hidden;
  filter.installed_only = m_installed_only;
  filter.source = m_source;
  const auto visible = filter_games(m_games, filter);

  std::vector<Glib::ustring> ids;
  ids.reserve(visible.size());
  for (const Game& game : visible) {
    ids.emplace_back(game.app_id);
  }
  m_model->splice(0, m_model->get_n_items(), ids);
  guint selected = 0;
  if (!selected_id.empty()) {
    const auto found = std::find_if(
        ids.begin(), ids.end(),
        [&selected_id](const Glib::ustring& id) { return id == selected_id; });
    if (found != ids.end()) {
      selected = static_cast<guint>(std::distance(ids.begin(), found));
    }
  }
  if (!ids.empty()) {
    m_selection->set_selected(selected);
    if (m_controller_focus_active) {
      focus_controller_position(selected);
    }
  }
  if (visible.empty()) {
    if (m_source == "steam") {
      m_empty.set_text("No Steam games found.\nCheck that Steam is installed and has a library.");
    } else if (m_source == "faugus") {
      m_empty.set_text("No Faugus launchers found.\nAdd a store launcher in Faugus.");
    } else if (m_source == "epic") {
      m_empty.set_text(
          "No Epic games found.\nSign in to Epic in Settings → Connections, or install a "
          "game through Epic in Faugus.");
    } else if (m_source == "ea" || m_source == "ubisoft") {
      std::string name = m_source == "ea" ? "EA" : m_source;
      name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
      m_empty.set_text("No " + name +
                       " games found.\nInstall a game through " + name +
                       " in Faugus, then refresh.");
    } else {
      m_empty.set_text("No games found.\nCheck that Steam or Faugus is installed and has a library.");
    }
    m_stack.set_visible_child(m_empty);
  } else {
    m_stack.set_visible_child(m_scroller);
  }
}

} // namespace gameslauncher
