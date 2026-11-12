#pragma once

#include <gdkmm/pixbuf.h>
#include <gdkmm/texture.h>
#include <gtkmm/picture.h>

#include <map>
#include <string>

namespace gameslauncher {

// Decodes an image downscaled to fit within max_width x max_height before it is
// handed to a Gtk::Picture. GTK keeps the decoded texture at the size it was
// loaded, so loading with set_filename() would keep a full 1200x1600 cover in
// memory even when the card only draws it at 160 px.
inline void set_picture_scaled(Gtk::Picture& picture, const std::string& path,
                               int max_width, int max_height) {
  if (max_width <= 0 || max_height <= 0) {
    picture.set_filename(path);
    return;
  }
  auto pixbuf = Gdk::Pixbuf::create_from_file(path, max_width, max_height, true);
  picture.set_paintable(Gdk::Texture::create_for_pixbuf(pixbuf));
}

// Gtk::Picture::set_resource() decodes the resource for every widget, which for
// a grid of hundreds of cards means hundreds of copies of the same placeholder.
// Decode each resource once and share the texture.
inline Glib::RefPtr<Gdk::Texture> cached_resource_texture(const std::string& path) {
  static std::map<std::string, Glib::RefPtr<Gdk::Texture>> cache;
  const auto found = cache.find(path);
  if (found != cache.end()) {
    return found->second;
  }
  Glib::RefPtr<Gdk::Texture> texture;
  try {
    texture = Gdk::Texture::create_for_pixbuf(Gdk::Pixbuf::create_from_resource(path));
  } catch (const Glib::Error&) {
    texture.reset();
  }
  cache.emplace(path, texture);
  return texture;
}

inline void set_resource_picture(Gtk::Picture& picture, const std::string& path) {
  const auto texture = cached_resource_texture(path);
  if (texture) {
    picture.set_paintable(texture);
  } else {
    picture.set_paintable({});
  }
}

} // namespace gameslauncher
