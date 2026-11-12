#include "ui/cover_cache.h"

#include "core/paths.h"

#include <gdkmm/pixbuf.h>
#include <glib.h>
#include <glibmm/miscutils.h>

#include <cstdio>
#include <filesystem>
#include <list>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gameslauncher {
namespace {

constexpr std::size_t kMaxCacheBytes = 48 * 1024 * 1024;
constexpr int kJpegQuality = 85;

struct Entry {
  Glib::RefPtr<Gdk::Texture> texture;
  std::list<std::string>::iterator order{};
  std::size_t bytes = 0;
};

// Thumbnails are generated from the UI thread and from the background warm-up,
// so file creation is serialised.
std::mutex g_generate_mutex;

std::list<std::string> g_order;
std::unordered_map<std::string, Entry> g_cache;
std::size_t g_bytes = 0;

void touch(std::unordered_map<std::string, Entry>::iterator found) {
  g_order.splice(g_order.begin(), g_order, found->second.order);
  found->second.order = g_order.begin();
}

void evict() {
  while (g_bytes > kMaxCacheBytes && !g_order.empty()) {
    const std::string oldest = g_order.back();
    g_order.pop_back();
    const auto found = g_cache.find(oldest);
    if (found == g_cache.end()) {
      continue;
    }
    g_bytes -= found->second.bytes;
    g_cache.erase(found);
  }
}

std::string thumbnail_path(const std::string& source_path, int width, int height) {
  std::error_code error;
  const auto modified = std::filesystem::last_write_time(source_path, error);
  if (error) {
    return {};
  }
  const std::string key = source_path + "|" +
                          std::to_string(modified.time_since_epoch().count()) + "|" +
                          std::to_string(width) + "x" + std::to_string(height);
  gchar* checksum = g_compute_checksum_for_string(G_CHECKSUM_SHA256, key.c_str(), -1);
  const std::string hash = checksum != nullptr ? checksum : "";
  g_free(checksum);
  if (hash.empty()) {
    return {};
  }
  return Glib::build_filename(cache_dir(), "thumbs", hash + ".jpg");
}

} // namespace

std::string cover_thumbnail(const std::string& source_path, int width, int height) {
  if (source_path.empty() || width <= 0 || height <= 0) {
    return {};
  }
  const std::string path = thumbnail_path(source_path, width, height);
  if (path.empty()) {
    return {};
  }
  if (g_file_test(path.c_str(), G_FILE_TEST_IS_REGULAR)) {
    return path;
  }
  const std::string directory = Glib::path_get_dirname(path);
  if (!ensure_private_dir(directory)) {
    return {};
  }
  try {
    const auto pixbuf = Gdk::Pixbuf::create_from_file(source_path, width, height, true);
    // Decoding happens without the lock so the UI thread never waits for the
    // background warm-up. Only publishing the file is serialised.
    const std::string temporary =
        path + "." + std::to_string(g_get_monotonic_time()) + ".tmp";
    pixbuf->save(temporary, "jpeg", {"quality"}, {std::to_string(kJpegQuality)});
    {
      std::lock_guard lock(g_generate_mutex);
      if (std::rename(temporary.c_str(), path.c_str()) != 0) {
        std::remove(temporary.c_str());
        return {};
      }
    }
  } catch (const Glib::Error&) {
    return {};
  }
  return path;
}

Glib::RefPtr<Gdk::Texture> cover_texture(const std::string& path) {
  const auto found = g_cache.find(path);
  if (found != g_cache.end()) {
    touch(found);
    return found->second.texture;
  }
  Glib::RefPtr<Gdk::Texture> texture;
  try {
    texture = Gdk::Texture::create_for_pixbuf(Gdk::Pixbuf::create_from_file(path));
  } catch (const Glib::Error&) {
    return {};
  }
  if (!texture) {
    return {};
  }
  const std::size_t bytes =
      static_cast<std::size_t>(texture->get_width()) * texture->get_height() * 4;
  g_order.push_front(path);
  g_cache.emplace(path, Entry{texture, g_order.begin(), bytes});
  g_bytes += bytes;
  evict();
  return texture;
}

void clear_cover_textures() {
  g_cache.clear();
  g_order.clear();
  g_bytes = 0;
}

} // namespace gameslauncher
