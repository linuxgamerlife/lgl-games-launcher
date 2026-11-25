#pragma once

#include <functional>

#include <gio/gio.h>

namespace gameslauncher {

class StatusNotifier {
public:
  StatusNotifier();
  ~StatusNotifier();

  StatusNotifier(const StatusNotifier&) = delete;
  StatusNotifier& operator=(const StatusNotifier&) = delete;

  void start();
  void stop();
  [[nodiscard]] bool available() const { return m_available; }
  void set_activate_callback(std::function<void()> callback);
  void set_availability_callback(std::function<void(bool)> callback);

  static void watcher_appeared(GDBusConnection* connection, const gchar* name,
                               const gchar* owner, gpointer data);
  static void watcher_vanished(GDBusConnection* connection, const gchar* name,
                               gpointer data);
  static void registered(GObject* source, GAsyncResult* result, gpointer data);
  static void method_call(GDBusConnection* connection, const gchar* sender,
                          const gchar* object_path, const gchar* interface_name,
                          const gchar* method_name, GVariant* parameters,
                          GDBusMethodInvocation* invocation, gpointer data);
  static GVariant* get_property(GDBusConnection* connection, const gchar* sender,
                                const gchar* object_path, const gchar* interface_name,
                                const gchar* property_name, GError** error, gpointer data);

private:
  void set_available(bool available);

  GDBusConnection* m_connection = nullptr;
  GDBusNodeInfo* m_introspection = nullptr;
  guint m_object_id = 0;
  guint m_watch_id = 0;
  bool m_available = false;
  std::function<void()> m_activate;
  std::function<void(bool)> m_availability;
};

} // namespace gameslauncher
