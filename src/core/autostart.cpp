#include "core/autostart.h"

#include <glibmm/miscutils.h>
#include <glibmm/keyfile.h>
#include <glib.h>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <system_error>
#include <sys/stat.h>
#include <utility>
#include <unistd.h>

namespace gameslauncher {
namespace {

constexpr const char* kFilename = "com.linuxgamerlife.lgl-games-launcher.desktop";
constexpr const char* kDesktopEntry =
    "[Desktop Entry]\n"
    "Type=Application\n"
    "Name=LGL Games Launcher\n"
    "Comment=Start LGL Games Launcher minimized\n"
    "Exec=lgl-games-launcher --start-minimized\n"
    "TryExec=lgl-games-launcher\n"
    "Icon=lgl-games-launcher\n"
    "Terminal=false\n"
    "NoDisplay=true\n"
    "StartupNotify=false\n";
constexpr const char* kExec = "lgl-games-launcher --start-minimized";
constexpr const char* kLegacyExec = "lgl-games-launcher --start-in-tray";

void set_error(std::string* error, const std::string& operation) {
  if (error != nullptr) {
    *error = operation + ": " + std::strerror(errno);
  }
}

bool write_all(int fd, const char* data, std::size_t size) {
  while (size > 0) {
    const ssize_t written = ::write(fd, data, size);
    if (written < 0) {
      if (errno == EINTR) {
        continue;
      }
      return false;
    }
    data += written;
    size -= static_cast<std::size_t>(written);
  }
  return true;
}

enum class EntryKind { Missing, Current, Legacy, Foreign, Symlink };

EntryKind inspect(const std::filesystem::path& path) {
  std::error_code error;
  const auto status = std::filesystem::symlink_status(path, error);
  if (error == std::errc::no_such_file_or_directory ||
      status.type() == std::filesystem::file_type::not_found) {
    return EntryKind::Missing;
  }
  if (error) {
    return EntryKind::Foreign;
  }
  if (status.type() == std::filesystem::file_type::symlink) {
    return EntryKind::Symlink;
  }
  if (status.type() != std::filesystem::file_type::regular) {
    return EntryKind::Foreign;
  }
  try {
    auto key_file = Glib::KeyFile::create();
    key_file->load_from_file(path.string());
    if (key_file->get_string("Desktop Entry", "Type") != "Application" ||
        key_file->get_string("Desktop Entry", "Name") != "LGL Games Launcher") {
      return EntryKind::Foreign;
    }
    const std::string exec = key_file->get_string("Desktop Entry", "Exec");
    if (exec == kExec) {
      return EntryKind::Current;
    }
    if (exec == kLegacyExec) {
      return EntryKind::Legacy;
    }
  } catch (const Glib::Error& error) {
    (void)error;
  }
  return EntryKind::Foreign;
}

bool install_entry(const std::filesystem::path& path, std::string* error) {
  const std::filesystem::path directory = path.parent_path();
  std::error_code filesystem_error;
  const auto status = std::filesystem::symlink_status(directory, filesystem_error);
  if (filesystem_error && filesystem_error != std::errc::no_such_file_or_directory) {
    if (error != nullptr) {
      *error = "Could not inspect autostart directory: " + filesystem_error.message();
    }
    return false;
  }
  if (status.type() == std::filesystem::file_type::not_found) {
    if (::mkdir(directory.c_str(), 0700) != 0 && errno != EEXIST) {
      set_error(error, "Could not create autostart directory");
      return false;
    }
  } else if (status.type() != std::filesystem::file_type::directory) {
    if (error != nullptr) {
      *error = "Autostart path is not a directory";
    }
    return false;
  }

  std::string temporary = path.string() + ".tmp.XXXXXX";
  int fd = ::g_mkstemp_full(temporary.data(), O_RDWR | O_CLOEXEC, 0600);
  if (fd < 0) {
    set_error(error, "Could not create temporary autostart entry");
    return false;
  }
  bool ok = write_all(fd, kDesktopEntry, std::strlen(kDesktopEntry));
  if (ok && ::fsync(fd) != 0) {
    ok = false;
  }
  const int saved_errno = errno;
  ::close(fd);
  errno = saved_errno;
  if (!ok) {
    set_error(error, "Could not write autostart entry");
    ::unlink(temporary.c_str());
    return false;
  }
  if (::rename(temporary.c_str(), path.c_str()) != 0) {
    set_error(error, "Could not install autostart entry");
    ::unlink(temporary.c_str());
    return false;
  }
  const int directory_fd = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (directory_fd < 0 || ::fsync(directory_fd) != 0) {
    const int directory_errno = errno;
    if (directory_fd >= 0) {
      ::close(directory_fd);
    }
    errno = directory_errno;
    set_error(error, "Could not sync autostart directory");
    return false;
  }
  ::close(directory_fd);
  return true;
}

} // namespace

Autostart::Autostart() : Autostart(Glib::get_user_config_dir()) {}

Autostart::Autostart(const std::filesystem::path& config_root)
    : m_path(config_root / "autostart" / kFilename) {}

const char* Autostart::desktop_entry() { return kDesktopEntry; }

bool Autostart::enabled() const {
  return inspect(m_path) == EntryKind::Current;
}

bool Autostart::set_enabled(bool enabled_value, std::string* error) const {
  if (!enabled_value) {
    const EntryKind kind = inspect(m_path);
    if (kind == EntryKind::Missing) {
      return true;
    }
    if (kind != EntryKind::Current) {
      if (error != nullptr) {
        *error = "Autostart entry is not owned by LGL and was left unchanged";
      }
      return false;
    }
    if (::unlink(m_path.c_str()) == 0 || errno == ENOENT) {
      return true;
    }
    set_error(error, "Could not remove autostart entry");
    return false;
  }

  const EntryKind kind = inspect(m_path);
  if (kind == EntryKind::Current) {
    return true;
  }
  if (kind != EntryKind::Missing) {
    if (error != nullptr) {
      *error = "A conflicting autostart entry already exists and was left unchanged";
    }
    return false;
  }
  return install_entry(m_path, error);
}

bool Autostart::migrate_legacy(std::string* error) const {
  const EntryKind kind = inspect(m_path);
  if (kind == EntryKind::Current || kind == EntryKind::Missing) {
    return true;
  }
  if (kind != EntryKind::Legacy) {
    if (error != nullptr) {
      *error = "Legacy autostart entry is not safely identifiable and was left unchanged";
    }
    return false;
  }
  return install_entry(m_path, error);
}

} // namespace gameslauncher
