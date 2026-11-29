#ifndef GUI2_PAGES_NETWORK_STORAGE_PAGE_H
#define GUI2_PAGES_NETWORK_STORAGE_PAGE_H
#include "components/keyboard.h"
#include "core/ui_metrics.h"
#include "ftpfs/session.h"
#include "i18n/i18n.h"
#include "lvgl.h"
namespace gui2_pages {
enum class network_action { connect, disconnect, cancel, browse, wifi };
struct network_storage_page_state;
struct network_storage_page_options {
  lv_obj_t* content = nullptr;
  lv_obj_t* overlay_layer = nullptr;
  const gui2_core::ui_metrics* metrics = nullptr;
  const gui2_i18n::language_pack* strings = nullptr;
  ftpfs::connection* connection = nullptr;
  network_storage_page_state* view = nullptr;
  ftpfs::status status;
  bool wifi_enabled = false;
  bool request_rejected = false;
  lv_event_cb_t callback = nullptr, press_guard = nullptr;
  gui2_components::keyboard_callback key_callback = nullptr;
};
// Owned by page_state. detach() runs before the scaffold deletes its objects.
// Values live only in the session's in-memory connection, never in settings.
struct network_storage_page_state {
  network_storage_page_options options;
  gui2_components::keyboard keyboard;
  lv_obj_t* body = nullptr;
  lv_obj_t* form = nullptr;
  lv_obj_t* fields[6] = {};  // host, port, path, user, password, CA
  lv_obj_t* protocols[3] = {};
  lv_obj_t* password_toggle = nullptr;
  lv_obj_t* advanced_row = nullptr;
  lv_obj_t* advanced_state = nullptr;
  lv_obj_t* advanced_arrow = nullptr;
  lv_obj_t* advanced = nullptr;
  lv_obj_t* certificate = nullptr;
  lv_obj_t* connection_card = nullptr;
  lv_obj_t* connection_status = nullptr;
  lv_obj_t* connection_address = nullptr;
  lv_obj_t* status_label = nullptr;
  lv_obj_t* rejection_label = nullptr;
  lv_obj_t* actions[5] = {};
  bool expanded = false;
  bool port_edited = false;
  void collect();
  void detach();
  void refresh(ftpfs::status status, bool wifi_enabled, bool request_rejected);
  void refresh_choices();
  static void edit_cb(lv_event_t* event);
  static void choice_cb(lv_event_t* event);
  static void delete_cb(lv_event_t* event);
  static void keyboard_shown(void* user_data);
  static void keyboard_hidden(void* user_data);
};
void build_network_storage_page(const network_storage_page_options& options);
const char* network_storage_status(const gui2_i18n::language_pack& strings, ftpfs::status status);
}  // namespace gui2_pages
#endif
