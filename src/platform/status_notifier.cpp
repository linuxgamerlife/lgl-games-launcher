#include "platform/status_notifier.h"

#include <utility>

namespace gameslauncher {
namespace {

constexpr const char* kPath = "/StatusNotifierItem";
constexpr const char* kXml =
    "<node>"
    "<interface name='org.kde.StatusNotifierItem'>"
    "<method name='Activate'><arg name='x' type='i' direction='in'/>"
    "<arg name='y' type='i' direction='in'/></method>"
    "<property name='Category' type='s' access='read'/>"
    "<property name='Id' type='s' access='read'/>"
    "<property name='Title' type='s' access='read'/>"
    "<property name='Status' type='s' access='read'/>"
    "<property name='IconName' type='s' access='read'/>"
    "<property name='ItemIsMenu' type='b' access='read'/>"
    "</interface>"
    "</node>";

const GDBusInterfaceVTable kVtable = {
    StatusNotifier::method_call, StatusNotifier::get_property, nullptr, {nullptr}};

} // namespace

StatusNotifier::StatusNotifier() {
  GError* error = nullptr;
  m_introspection = g_dbus_node_info_new_for_xml(kXml, &error);
  if (error != nullptr) {
    g_error_free(error);
  }
}

StatusNotifier::~StatusNotifier() {
  stop();
  if (m_introspection != nullptr) {
    g_dbus_node_info_unref(m_introspection);
  }
}

void StatusNotifier::set_activate_callback(std::function<void()> callback) {
  m_activate = std::move(callback);
}

void StatusNotifier::set_availability_callback(std::function<void(bool)> callback) {
  m_availability = std::move(callback);
}

void StatusNotifier::start() {
  if (m_watch_id != 0 || m_introspection == nullptr) {
    return;
  }
  m_watch_id = g_bus_watch_name(G_BUS_TYPE_SESSION, "org.kde.StatusNotifierWatcher",
                                G_BUS_NAME_WATCHER_FLAGS_NONE, watcher_appeared,
                                watcher_vanished, this, nullptr);
}

void StatusNotifier::stop() {
  if (m_watch_id != 0) {
    g_bus_unwatch_name(m_watch_id);
    m_watch_id = 0;
  }
  set_available(false);
  if (m_connection != nullptr && m_object_id != 0) {
    g_dbus_connection_unregister_object(m_connection, m_object_id);
  }
  m_object_id = 0;
  g_clear_object(&m_connection);
}

void StatusNotifier::watcher_appeared(GDBusConnection* connection, const gchar*,
                                      const gchar*, gpointer data) {
  auto* self = static_cast<StatusNotifier*>(data);
  if (self->m_connection == nullptr) {
    self->m_connection = G_DBUS_CONNECTION(g_object_ref(connection));
    GError* error = nullptr;
    self->m_object_id = g_dbus_connection_register_object(
        connection, kPath, self->m_introspection->interfaces[0], &kVtable, self,
        nullptr, &error);
    if (error != nullptr) {
      g_error_free(error);
      return;
    }
  }
  g_dbus_connection_call(connection, "org.kde.StatusNotifierWatcher",
                         "/StatusNotifierWatcher", "org.kde.StatusNotifierWatcher",
                         "RegisterStatusNotifierItem", g_variant_new("(s)", kPath),
                         nullptr, G_DBUS_CALL_FLAGS_NONE, 2000, nullptr, registered, self);
}

void StatusNotifier::watcher_vanished(GDBusConnection*, const gchar*, gpointer data) {
  static_cast<StatusNotifier*>(data)->set_available(false);
}

void StatusNotifier::registered(GObject* source, GAsyncResult* result, gpointer data) {
  GError* error = nullptr;
  GVariant* reply =
      g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
  auto* self = static_cast<StatusNotifier*>(data);
  self->set_available(reply != nullptr);
  if (reply != nullptr) {
    g_variant_unref(reply);
  }
  if (error != nullptr) {
    g_error_free(error);
  }
}

void StatusNotifier::set_available(bool available_value) {
  if (m_available == available_value) {
    return;
  }
  m_available = available_value;
  if (m_availability) {
    m_availability(m_available);
  }
}

void StatusNotifier::method_call(GDBusConnection*, const gchar*, const gchar*,
                                 const gchar*, const gchar* method_name, GVariant*,
                                 GDBusMethodInvocation* invocation, gpointer data) {
  auto* self = static_cast<StatusNotifier*>(data);
  if (g_str_equal(method_name, "Activate")) {
    if (self->m_activate) {
      self->m_activate();
    }
    g_dbus_method_invocation_return_value(invocation, nullptr);
    return;
  }
  g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR,
                                        G_DBUS_ERROR_UNKNOWN_METHOD,
                                        "Unsupported method");
}

GVariant* StatusNotifier::get_property(GDBusConnection*, const gchar*, const gchar*,
                                       const gchar*, const gchar* property_name,
                                       GError**, gpointer) {
  if (g_str_equal(property_name, "Category")) {
    return g_variant_new_string("ApplicationStatus");
  }
  if (g_str_equal(property_name, "Id")) {
    return g_variant_new_string("lgl-games-launcher");
  }
  if (g_str_equal(property_name, "Title")) {
    return g_variant_new_string("LGL Games Launcher");
  }
  if (g_str_equal(property_name, "Status")) {
    return g_variant_new_string("Active");
  }
  if (g_str_equal(property_name, "IconName")) {
    return g_variant_new_string("lgl-games-launcher");
  }
  if (g_str_equal(property_name, "ItemIsMenu")) {
    return g_variant_new_boolean(false);
  }
  return nullptr;
}

} // namespace gameslauncher
