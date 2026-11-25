#include "core/autostart.h"

#include <glibmm/miscutils.h>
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
    "Comment=Start LGL Games Launcher in the system tray\n"
    "Exec=lgl-games-launcher --start-in-tray\n"
    "TryExec=lgl-games-launcher\n"
    "Icon=lgl-games-launcher\n"
    "Terminal=false\n"
    "NoDisplay=true\n"
    "StartupNotify=false\n";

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

} // namespace

Autostart::Autostart() : Autostart(Glib::get_user_config_dir()) {}

Autostart::Autostart(std::filesystem::path config_root)
    : m_path(std::move(config_root) / "autostart" / kFilename) {}

const char* Autostart::desktop_entry() { return kDesktopEntry; }

bool Autostart::enabled() const {
  std::error_code error;
  if (!std::filesystem::is_regular_file(m_path, error) ||
      std::filesystem::is_symlink(m_path, error)) {
    return false;
  }
  std::ifstream input(m_path, std::ios::binary);
  const std::string contents((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
  return input.good() || input.eof() ? contents == kDesktopEntry : false;
}

bool Autostart::set_enabled(bool enabled_value, std::string* error) const {
  if (!enabled_value) {
    if (::unlink(m_path.c_str()) == 0 || errno == ENOENT) {
      return true;
    }
    set_error(error, "Could not remove autostart entry");
    return false;
  }

  const std::filesystem::path directory = m_path.parent_path();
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

  std::string temporary = m_path.string() + ".tmp.XXXXXX";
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
  if (::rename(temporary.c_str(), m_path.c_str()) != 0) {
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

} // namespace gameslauncher
