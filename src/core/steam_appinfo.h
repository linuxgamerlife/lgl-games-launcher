#pragma once

#include <map>
#include <set>
#include <string>

namespace gameslauncher {

// Reads names from the split app cache that Steam clients from December 2026
// write to appcache/appinfo/appinfo_XX.vdf. Each shard carries its own string
// table, so key indexes are only valid inside one shard. Only games, demos,
// betas and playtests whose id is in `wanted` are returned. A shard that does
// not match the expected layout is ignored.
[[nodiscard]] std::map<std::string, std::string> sharded_appinfo_names(
    const std::string& directory, const std::set<std::string>& wanted);

// App ids the user has hidden in Steam, from the "Hidden" collection below
// userdata/<user>/config. Empty when Steam has no such list.
[[nodiscard]] std::set<std::string> steam_hidden_ids(const std::string& user_config);

} // namespace gameslauncher
