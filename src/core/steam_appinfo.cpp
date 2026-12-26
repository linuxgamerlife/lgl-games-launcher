#include "core/steam_appinfo.h"

#include <json-glib/json-glib.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <vector>

namespace gameslauncher {
namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kShardMagic = 0x0756442AU;
constexpr std::size_t kHeaderBytes = 44;
constexpr std::size_t kRecordHashBytes = 20;
constexpr std::uintmax_t kMaxShardBytes = 64 * 1024 * 1024;
constexpr int kMaxShards = 4096;
constexpr int kMaxDepth = 64;

struct AppRecord {
  std::uint32_t app_id = 0;
  std::string name;
  std::string type;
};

// A bounds-checked little-endian cursor. Every read fails once the end is hit.
class Reader {
public:
  Reader(std::string_view data, std::size_t position) : m_data(data), m_position(position) {}

  [[nodiscard]] bool at_end() const { return m_position >= m_data.size(); }

  bool skip(std::size_t count) {
    if (count > m_data.size() - m_position) {
      return false;
    }
    m_position += count;
    return true;
  }

  bool byte(std::uint8_t* value) {
    if (at_end()) {
      return false;
    }
    *value = static_cast<std::uint8_t>(m_data[m_position++]);
    return true;
  }

  bool u32(std::uint32_t* value) {
    if (m_data.size() - m_position < 4) {
      return false;
    }
    *value = 0;
    for (int index = 0; index < 4; ++index) {
      *value |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(m_data[m_position++]))
                << (8 * index);
    }
    return true;
  }

  bool text(std::string_view* value) {
    const std::size_t end = m_data.find('\0', m_position);
    if (end == std::string_view::npos) {
      return false;
    }
    *value = m_data.substr(m_position, end - m_position);
    m_position = end + 1;
    return true;
  }

private:
  std::string_view m_data;
  std::size_t m_position;
};

bool read_record(Reader& reader, const std::vector<std::string_view>& keys, AppRecord* record) {
  enum : std::uint8_t { kObject = 0, kString = 1, kInt = 2, kFloat = 3, kPointer = 4,
                        kColor = 6, kUInt64 = 7, kEnd = 8, kInt64 = 10 };
  if (!reader.skip(kRecordHashBytes)) {
    return false;
  }
  std::vector<std::string_view> path;
  while (true) {
    std::uint8_t type = 0;
    if (!reader.byte(&type)) {
      return false;
    }
    if (type == kEnd) {
      if (path.empty()) {
        return true;
      }
      path.pop_back();
      continue;
    }
    std::uint32_t key_index = 0;
    if (!reader.u32(&key_index) || key_index >= keys.size()) {
      return false;
    }
    const std::string_view key = keys[key_index];
    const bool in_root = path.size() == 1 && path[0] == "appinfo";
    const bool in_common = path.size() == 2 && path[0] == "appinfo" && path[1] == "common";
    switch (type) {
      case kObject:
        if (path.size() >= kMaxDepth) {
          return false;
        }
        path.push_back(key);
        break;
      case kString: {
        std::string_view value;
        if (!reader.text(&value)) {
          return false;
        }
        if (in_common && key == "name") {
          record->name = value;
        } else if (in_common && key == "type") {
          record->type = value;
        }
        break;
      }
      case kInt: {
        std::uint32_t value = 0;
        if (!reader.u32(&value)) {
          return false;
        }
        if (in_root && key == "appid") {
          record->app_id = value;
        }
        break;
      }
      case kFloat:
      case kPointer:
      case kColor:
        if (!reader.skip(4)) {
          return false;
        }
        break;
      case kUInt64:
      case kInt64:
        if (!reader.skip(8)) {
          return false;
        }
        break;
      default:
        return false;
    }
  }
}

bool is_playable_type(std::string type) {
  std::transform(type.begin(), type.end(), type.begin(),
                 [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  return type.empty() || type == "game" || type == "demo" || type == "beta" ||
         type == "playtest";
}

void read_shard(const std::string& data, const std::set<std::string>& wanted,
                std::map<std::string, std::string>* names) {
  // Header: magic, universe, shard, shard count, app count, index bytes,
  // string count, string bytes, record bytes, two checksums. The index, the
  // string table and the records follow in that order.
  Reader header(data, 0);
  std::uint32_t fields[9]{};
  for (std::uint32_t& field : fields) {
    if (!header.u32(&field)) {
      return;
    }
  }
  const std::uint64_t index_bytes = fields[5];
  const std::uint64_t string_count = fields[6];
  const std::uint64_t string_bytes = fields[7];
  const std::uint64_t record_bytes = fields[8];
  if (fields[0] != kShardMagic || string_count > string_bytes ||
      kHeaderBytes + index_bytes + string_bytes + record_bytes != data.size()) {
    return;
  }

  const std::string_view view(data);
  const std::size_t strings_at = kHeaderBytes + static_cast<std::size_t>(index_bytes);
  Reader strings(view.substr(strings_at, static_cast<std::size_t>(string_bytes)), 0);
  std::vector<std::string_view> keys;
  keys.reserve(static_cast<std::size_t>(string_count));
  for (std::uint64_t index = 0; index < string_count; ++index) {
    std::string_view key;
    if (!strings.text(&key)) {
      return;
    }
    keys.push_back(key);
  }

  Reader records(view, strings_at + static_cast<std::size_t>(string_bytes));
  for (std::uint32_t index = 0; index < fields[4] && !records.at_end(); ++index) {
    AppRecord record;
    if (!read_record(records, keys, &record)) {
      return;
    }
    const std::string app_id = std::to_string(record.app_id);
    if (record.name.empty() || record.name.size() > 256 || !wanted.contains(app_id) ||
        !is_playable_type(record.type) || record.name.find(" EULA") != std::string::npos) {
      continue;
    }
    names->emplace(app_id, std::move(record.name));
  }
}

JsonObject* object_at(JsonNode* node) {
  return node != nullptr && JSON_NODE_HOLDS_OBJECT(node) ? json_node_get_object(node) : nullptr;
}

JsonArray* array_at(JsonNode* node) {
  return node != nullptr && JSON_NODE_HOLDS_ARRAY(node) ? json_node_get_array(node) : nullptr;
}

bool is_string(JsonNode* node) {
  return node != nullptr && JSON_NODE_HOLDS_VALUE(node) &&
         json_node_get_value_type(node) == G_TYPE_STRING;
}

// The collection is itself JSON, stored as a string value.
void read_collection(const char* text, std::set<std::string>* ids) {
  JsonParser* parser = json_parser_new();
  if (json_parser_load_from_data(parser, text, -1, nullptr)) {
    JsonObject* collection = object_at(json_parser_get_root(parser));
    JsonArray* added =
        collection != nullptr ? array_at(json_object_get_member(collection, "added")) : nullptr;
    for (guint index = 0; added != nullptr && index < json_array_get_length(added); ++index) {
      JsonNode* id = json_array_get_element(added, index);
      if (JSON_NODE_HOLDS_VALUE(id) && json_node_get_value_type(id) == G_TYPE_INT64) {
        ids->insert(std::to_string(json_node_get_int(id)));
      }
    }
  }
  g_object_unref(parser);
}

} // namespace

std::set<std::string> steam_hidden_ids(const std::string& user_config) {
  std::set<std::string> ids;
  const fs::path path =
      fs::path(user_config) / "cloudstorage" / "cloud-storage-namespace-1.json";
  std::error_code ec;
  const std::uintmax_t size = fs::file_size(path, ec);
  if (ec || size > kMaxShardBytes) {
    return ids;
  }
  JsonParser* parser = json_parser_new();
  if (json_parser_load_from_file(parser, path.c_str(), nullptr)) {
    // The file is a list of [key, entry] pairs.
    JsonArray* entries = array_at(json_parser_get_root(parser));
    for (guint index = 0; entries != nullptr && index < json_array_get_length(entries); ++index) {
      JsonArray* pair = array_at(json_array_get_element(entries, index));
      if (pair == nullptr || json_array_get_length(pair) != 2 ||
          !is_string(json_array_get_element(pair, 0)) ||
          std::string_view(json_array_get_string_element(pair, 0)) != "user-collections.hidden") {
        continue;
      }
      JsonObject* entry = object_at(json_array_get_element(pair, 1));
      JsonNode* value = entry != nullptr ? json_object_get_member(entry, "value") : nullptr;
      if (is_string(value)) {
        read_collection(json_node_get_string(value), &ids);
      }
    }
  }
  g_object_unref(parser);
  return ids;
}

std::map<std::string, std::string> sharded_appinfo_names(const std::string& directory,
                                                         const std::set<std::string>& wanted) {
  std::map<std::string, std::string> names;
  std::error_code ec;
  if (wanted.empty() || !fs::is_directory(directory, ec)) {
    return names;
  }
  int inspected = 0;
  for (fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied, ec),
       end;
       it != end && !ec && inspected < kMaxShards; it.increment(ec), ++inspected) {
    const std::string filename = it->path().filename().string();
    std::error_code file_error;
    if (!filename.starts_with("appinfo_") || it->path().extension() != ".vdf" ||
        !it->is_regular_file(file_error)) {
      continue;
    }
    const std::uintmax_t size = it->file_size(file_error);
    if (file_error || size < kHeaderBytes || size > kMaxShardBytes) {
      continue;
    }
    std::ifstream input(it->path(), std::ios::binary);
    std::string data(static_cast<std::size_t>(size), '\0');
    if (!input.read(data.data(), static_cast<std::streamsize>(data.size()))) {
      continue;
    }
    read_shard(data, wanted, &names);
  }
  return names;
}

} // namespace gameslauncher
