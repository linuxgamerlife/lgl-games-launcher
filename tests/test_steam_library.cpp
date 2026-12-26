#include "core/library.h"
#include "core/steam_appinfo.h"

#include <glib.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace gameslauncher;

fs::path make_root() {
  GError* error = nullptr;
  gchar* root = g_dir_make_tmp("lgl-steam-XXXXXX", &error);
  g_assert_no_error(error);
  const fs::path path(root);
  g_free(root);
  return path;
}

void write(const fs::path& path, const std::string& contents) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << contents;
}

std::string u32(std::uint32_t value) {
  std::string out;
  for (int index = 0; index < 4; ++index) {
    out.push_back(static_cast<char>((value >> (8 * index)) & 0xFFU));
  }
  return out;
}

std::string text(const std::string& value) { return value + '\0'; }

// Key order differs between shards, so tests pass their own.
std::string shard(const std::vector<std::string>& keys, std::uint32_t app_id,
                  const std::string& name, const std::string& type) {
  const auto key = [&keys](const std::string& wanted) {
    return u32(static_cast<std::uint32_t>(
        std::distance(keys.begin(), std::find(keys.begin(), keys.end(), wanted))));
  };
  std::string record(20, 'h');
  record += '\0' + key("appinfo") + '\x02' + key("appid") + u32(app_id);
  record += '\0' + key("common") + '\x01' + key("name") + text(name);
  record += '\x01' + key("type") + text(type) + '\x08';
  // A name outside "common" must not replace the real one.
  record += '\0' + key("extended") + '\x01' + key("name") + text("Wrong") + '\x08';
  record += "\x08\x08";
  std::string strings;
  for (const std::string& value : keys) {
    strings += text(value);
  }
  const std::string index(80, 'i');
  std::string out = u32(0x0756442A) + u32(1) + u32(0) + u32(256) + u32(1);
  out += u32(static_cast<std::uint32_t>(index.size()));
  out += u32(static_cast<std::uint32_t>(keys.size()));
  out += u32(static_cast<std::uint32_t>(strings.size()));
  out += u32(static_cast<std::uint32_t>(record.size())) + u32(0) + u32(0);
  return out + index + strings + record;
}

void test_sharded_appinfo() {
  const fs::path root = make_root();
  const std::string first =
      shard({"appinfo", "appid", "common", "name", "type", "extended"}, 10, "First", "game");
  write(root / "appinfo_00.vdf", first);
  write(root / "appinfo_01.vdf",
        shard({"extended", "type", "name", "common", "appid", "appinfo"}, 20, "Second", "Demo"));
  write(root / "appinfo_02.vdf",
        shard({"appinfo", "appid", "common", "name", "type", "extended"}, 30, "Extra", "DLC"));
  write(root / "appinfo_03.vdf", first.substr(0, first.size() - 7));

  const auto names = sharded_appinfo_names(root.string(), {"10", "20", "30"});
  g_assert_cmpuint(names.size(), ==, 2);
  g_assert_cmpstr(names.at("10").c_str(), ==, "First");
  g_assert_cmpstr(names.at("20").c_str(), ==, "Second");
  g_assert_true(sharded_appinfo_names(root.string(), {"99"}).empty());
  g_assert_true(sharded_appinfo_names((root / "missing").string(), {"10"}).empty());

  // No truncation point may read out of bounds.
  const fs::path cut = root / "cut";
  for (std::size_t length = 0; length < first.size(); ++length) {
    write(cut / "appinfo_00.vdf", first.substr(0, length));
    g_assert_true(sharded_appinfo_names(cut.string(), {"10"}).empty());
  }
  fs::remove_all(root);
}

void test_steam_hidden() {
  const fs::path root = make_root();
  const fs::path file = root / "cloudstorage/cloud-storage-namespace-1.json";
  write(file, R"([["user-collections.favorite",{"value":"{\"added\":[7]}"}],
                  ["user-collections.hidden",{"value":"{\"id\":\"hidden\",\"added\":[10,20,\"x\"]}"}]])");
  const auto ids = steam_hidden_ids(root.string());
  g_assert_cmpuint(ids.size(), ==, 2);
  g_assert_true(ids.contains("10") && ids.contains("20"));
  for (const char* damaged : {"", "{}", "[1,[]]", R"([["user-collections.hidden",{}]])",
                              R"([["user-collections.hidden",{"value":"nope"}]])"}) {
    write(file, damaged);
    g_assert_true(steam_hidden_ids(root.string()).empty());
  }
  g_assert_true(steam_hidden_ids({}).empty());

  SteamScanResult steam;
  steam.games.resize(2);
  steam.games[0].app_id = "10";
  steam.games[0].hidden = true;
  steam.games[1].app_id = "11";
  FlagsStore flags;
  const std::vector<Game> library = load_games(steam, {}, {}, flags);
  LibraryFilter filter;
  g_assert_cmpuint(filter_games(library, filter).size(), ==, 1);
  filter.show_hidden = true;
  g_assert_cmpuint(filter_games(library, filter).size(), ==, 2);
  fs::remove_all(root);
}

} // namespace

int main(int argc, char** argv) {
  g_test_init(&argc, &argv, nullptr);
  g_test_add_func("/steam-library/sharded-appinfo", test_sharded_appinfo);
  g_test_add_func("/steam-library/steam-hidden", test_steam_hidden);
  return g_test_run();
}
