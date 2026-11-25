#pragma once

#include <filesystem>
#include <string>

namespace gameslauncher {

class Autostart {
public:
  Autostart();
  explicit Autostart(const std::filesystem::path& config_root);

  [[nodiscard]] bool enabled() const;
  bool set_enabled(bool enabled, std::string* error = nullptr) const;
  bool migrate_legacy(std::string* error = nullptr) const;
  [[nodiscard]] const std::filesystem::path& path() const { return m_path; }

  static const char* desktop_entry();

private:
  std::filesystem::path m_path;
};

} // namespace gameslauncher
