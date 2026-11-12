#pragma once

#include <gdkmm/texture.h>

#include <string>

namespace gameslauncher {

// Returns a cached JPEG, at most width x height, derived from source_path. The
// file lives under the launcher cache and is created on first use, so scrolling
// decodes a small thumbnail instead of the full-size cover.
// Returns an empty string when the thumbnail cannot be produced.
std::string cover_thumbnail(const std::string& source_path, int width, int height);

// Returns the decoded texture for a thumbnail path. Textures are kept in a
// bounded LRU cache so scrolling back to a cover does not decode it again.
Glib::RefPtr<Gdk::Texture> cover_texture(const std::string& path);

// Releases every cached texture.
void clear_cover_textures();

} // namespace gameslauncher
