#include "core/autostart.h"

#include <glib.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <sys/stat.h>

namespace {

void test_content_and_state() {
  GError* error = nullptr;
  gchar* root = g_dir_make_tmp("lgl-autostart-XXXXXX", &error);
  g_assert_no_error(error);
  g_assert_nonnull(root);

  const std::filesystem::path config_root(root);
  gameslauncher::Autostart autostart(config_root);
  g_assert_false(autostart.enabled());

  std::string operation_error;
  g_assert_true(autostart.set_enabled(true, &operation_error));
  g_assert_cmpstr(operation_error.c_str(), ==, "");
  g_assert_true(autostart.enabled());

  std::ifstream input(autostart.path(), std::ios::binary);
  const std::string contents((std::istreambuf_iterator<char>(input)),
                             std::istreambuf_iterator<char>());
  g_assert_cmpstr(contents.c_str(), ==, gameslauncher::Autostart::desktop_entry());

  struct stat file_status {};
  g_assert_cmpint(::stat(autostart.path().c_str(), &file_status), ==, 0);
  g_assert_cmpint(file_status.st_mode & 0777, ==, 0600);

  g_assert_true(autostart.set_enabled(false, &operation_error));
  g_assert_false(std::filesystem::exists(autostart.path()));
  g_assert_true(autostart.set_enabled(false, &operation_error));

  std::filesystem::remove_all(config_root);
  g_free(root);
}

void test_invalid_content_is_disabled() {
  GError* error = nullptr;
  gchar* root = g_dir_make_tmp("lgl-autostart-invalid-XXXXXX", &error);
  g_assert_no_error(error);
  const std::filesystem::path config_root(root);
  std::filesystem::create_directory(config_root / "autostart");
  gameslauncher::Autostart autostart(config_root);
  std::ofstream(autostart.path()) << "[Desktop Entry]\nExec=other\n";
  g_assert_false(autostart.enabled());
  std::filesystem::remove_all(config_root);
  g_free(root);
}

void test_existing_directory_mode_is_preserved() {
  GError* error = nullptr;
  gchar* root = g_dir_make_tmp("lgl-autostart-mode-XXXXXX", &error);
  g_assert_no_error(error);
  const std::filesystem::path config_root(root);
  const std::filesystem::path directory = config_root / "autostart";
  g_assert_cmpint(::mkdir(directory.c_str(), 0755), ==, 0);
  gameslauncher::Autostart autostart(config_root);
  std::string operation_error;
  g_assert_true(autostart.set_enabled(true, &operation_error));
  struct stat directory_status {};
  g_assert_cmpint(::stat(directory.c_str(), &directory_status), ==, 0);
  g_assert_cmpint(directory_status.st_mode & 0777, ==, 0755);
  std::filesystem::remove_all(config_root);
  g_free(root);
}

} // namespace

int main(int argc, char** argv) {
  g_test_init(&argc, &argv, nullptr);
  g_test_add_func("/autostart/content-and-state", test_content_and_state);
  g_test_add_func("/autostart/invalid-content", test_invalid_content_is_disabled);
  g_test_add_func("/autostart/preserve-directory-mode",
                  test_existing_directory_mode_is_preserved);
  return g_test_run();
}
