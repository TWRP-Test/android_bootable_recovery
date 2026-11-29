#include "pages/network_storage_page.h"
#include <algorithm>
#include "components/apply_button.h"
#include "components/choice_card.h"
#include "components/setting_card.h"
#include "core/ui_event_guard.h"
#include "core/ui_helpers.h"
#include "gui2_svg_assets.h"
#include "gui2_svg_cache.h"
namespace gui2_pages {
using namespace gui2_core;
namespace {
constexpr network_action action_ids[] = { network_action::connect, network_action::disconnect,
                                          network_action::cancel, network_action::browse,
                                          network_action::wifi };
lv_obj_t* box(lv_obj_t* parent, bool row = false) {
  auto* obj = lv_obj_create(parent);
  lv_obj_remove_style_all(obj);
  lv_obj_set_width(obj, LV_PCT(100));
  lv_obj_set_height(obj, LV_SIZE_CONTENT);
  disable_scrolling(obj);
  lv_obj_set_clickable(obj, false);
  lv_obj_set_flex_flow(obj, row ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(obj, ui_px(12), 0);
  lv_obj_set_style_pad_column(obj, ui.card_gap, 0);
  return obj;
}
lv_obj_t* label(lv_obj_t* parent, const ui_metrics& m, const char* text) {
  auto* obj = lv_label_create(parent);
  lv_label_set_text(obj, text);
  lv_obj_set_width(obj, LV_PCT(100));
  lv_label_set_long_mode(obj, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_font(obj, m.status_font, 0);
  lv_obj_set_style_text_color(obj, m.secondary_text, 0);
  lv_obj_set_clickable(obj, false);
  return obj;
}
void reveal_input(network_storage_page_state& v, lv_obj_t* input) {
  auto* content = v.options.content;
  if (!content || !v.keyboard.visible()) return;
  lv_obj_update_layout(content);
  lv_area_t field, viewport, keys;
  lv_obj_get_coords(input, &field);
  lv_obj_get_coords(content, &viewport);
  lv_obj_get_coords(v.keyboard.root(), &keys);
  if (field.y1 < viewport.y1) lv_obj_scroll_by(content, 0, viewport.y1 - field.y1, LV_ANIM_OFF);
  lv_obj_get_coords(input, &field);
  const int overlap = field.y2 + v.options.metrics->card_gap - keys.y1;
  if (overlap > 0) lv_obj_scroll_by(content, 0, -overlap, LV_ANIM_OFF);
}
}  // namespace
const char* network_storage_status(const gui2_i18n::language_pack& s, ftpfs::status v) {
  switch (v.error) {
    case ftpfs::failure::invalid_config:
      return s.ftp_invalid;
    case ftpfs::failure::local_setup:
      return s.ftp_local_error;
    case ftpfs::failure::probe:
      return s.ftp_probe_error;
    case ftpfs::failure::mount:
      return s.ftp_mount_error;
    case ftpfs::failure::busy:
      return s.ftp_busy;
    case ftpfs::failure::cleanup:
      return s.ftp_cleanup_error;
    case ftpfs::failure::died:
      return s.ftp_died;
    case ftpfs::failure::none:
      break;
  }
  switch (v.state) {
    case ftpfs::phase::connecting:
      return s.ftp_connecting;
    case ftpfs::phase::connected:
      return s.ftp_connected;
    case ftpfs::phase::disconnecting:
      return s.ftp_disconnecting;
    default:
      return s.ftp_disconnected;
  }
}
void network_storage_page_state::collect() {
  if (!body || !options.connection) return;
  auto& c = *options.connection;
  c.encoding = "auto";
  std::string* values[] = { &c.host, &c.port, &c.path, &c.user, &c.password, &c.ca };
  for (unsigned i = 0; i < 6; ++i) *values[i] = lv_textarea_get_text(fields[i]);
}
void network_storage_page_state::detach() {
  keyboard.dismiss();
  for (auto* field : fields)
    if (field) lv_obj_remove_event_cb_with_user_data(field, edit_cb, this);
  options = {};
  body = form = password_toggle = advanced_row = advanced_state = advanced_arrow = nullptr;
  advanced = certificate = status_label = rejection_label = nullptr;
  connection_card = connection_status = connection_address = nullptr;
  for (auto& field : fields) field = nullptr;
  for (auto& obj : protocols) obj = nullptr;
  for (auto& obj : actions) obj = nullptr;
}
void network_storage_page_state::delete_cb(lv_event_t* event) {
  auto& v = *static_cast<network_storage_page_state*>(lv_event_get_user_data(event));
  // A departing scaffold can survive until its transition finishes. Its DELETE
  // event must not detach the new form built with the same page state.
  if (lv_event_get_target(event) == v.body) v.detach();
}
void network_storage_page_state::keyboard_shown(void* user_data) {
  auto& v = *static_cast<network_storage_page_state*>(user_data);
  if (!v.body) return;
  lv_obj_set_scrollable(v.options.content, true);
  lv_obj_set_style_pad_bottom(
      v.options.content,
      std::max(navigation_safe_area(),
               gui2_components::keyboard_reserved_height(
                   *v.options.metrics, gui2_components::keyboard_layout::LETTERS) +
                   v.options.metrics->card_gap),
      0);
  lv_obj_update_layout(v.options.content);
}
void network_storage_page_state::keyboard_hidden(void* user_data) {
  auto& v = *static_cast<network_storage_page_state*>(user_data);
  if (v.body) lv_obj_set_style_pad_bottom(v.options.content, navigation_safe_area(), 0);
}
void network_storage_page_state::edit_cb(lv_event_t* event) {
  auto& v = *static_cast<network_storage_page_state*>(lv_event_get_user_data(event));
  auto* target = static_cast<lv_obj_t*>(lv_event_get_target(event));
  const auto code = lv_event_get_code(event);
  if (!v.body) return;
  if (code == LV_EVENT_VALUE_CHANGED) {
    if (target == v.fields[1]) v.port_edited = true;
    v.collect();
  } else if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
    reveal_input(v, target);
  }
}
void network_storage_page_state::refresh_choices() {
  if (!body) return;
  const auto& c = *options.connection;
  const auto& m = *options.metrics;
  const auto& s = *options.strings;
  const int protocol = c.tls == "off" ? 0 : c.tls == "implicit" ? 2 : 1;
  for (int i = 0; i < 3; ++i) set_selected_fill(protocols[i], protocol == i, m.card_color);
  lv_obj_set_scrollable(options.content, true);
  lv_obj_set_hidden(advanced_row, protocol == 0);
  lv_obj_set_hidden(advanced, !expanded || protocol == 0);
  lv_obj_set_hidden(certificate, protocol == 0);
  lv_label_set_text(advanced_state, expanded ? s.ftp_collapse : s.ftp_expand);
  lv_image_set_rotation(advanced_arrow, expanded ? 2700 : 900);
  lv_obj_update_layout(advanced_state);
  lv_obj_align_to(advanced_arrow, advanced_state, LV_ALIGN_OUT_RIGHT_MID, ui_px(18), 0);
  lv_label_set_text(lv_obj_get_child(password_toggle, 0), lv_textarea_get_password_mode(fields[4])
                                                              ? s.ftp_show_password
                                                              : s.ftp_hide_password);
  // Text can reflow while the form is being built; equalize only at its final width.
  lv_obj_update_layout(options.content);
  int protocol_height = ui_px(108);
  for (auto* card : protocols)
    protocol_height =
        std::max(protocol_height, lv_obj_get_height(lv_obj_get_child(card, 0)) + ui_px(24));
  for (auto* card : protocols) lv_obj_set_height(card, protocol_height);
  lv_obj_update_layout(options.content);
}
void network_storage_page_state::choice_cb(lv_event_t* event) {
  if (!accept_click(event)) return;
  auto& v = *static_cast<network_storage_page_state*>(lv_event_get_user_data(event));
  auto* target = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (!v.body) return;
  auto& c = *v.options.connection;
  for (int i = 0; i < 3; ++i)
    if (target == v.protocols[i]) {
      c.tls = i == 0 ? "off" : i == 2 ? "implicit" : "explicit";
      // Once the port was edited, changing protocol must not replace it.
      if (!v.port_edited) {
        lv_textarea_set_text(v.fields[1], i == 2 ? "990" : "21");
        v.port_edited = false;  // The programmatic value-change event is not a user edit.
      }
      if (i == 0) v.keyboard.hide(true);
    }
  if (target == v.advanced_row) {
    v.expanded = !v.expanded;
    if (!v.expanded) v.keyboard.hide(true);
  }
  if (target == v.password_toggle)
    lv_textarea_set_password_mode(v.fields[4], !lv_textarea_get_password_mode(v.fields[4]));
  v.refresh_choices();
}
void network_storage_page_state::refresh(ftpfs::status status, bool wifi_enabled, bool rejected) {
  if (!body) return;
  options.status = status;
  options.wifi_enabled = wifi_enabled;
  options.request_rejected = rejected;
  const bool editing =
      status.state == ftpfs::phase::disconnected || status.state == ftpfs::phase::error;
  if (!editing) {
    keyboard.hide(true);
    lv_textarea_set_password_mode(fields[4], true);
  }
  if (editing) lv_obj_set_scrollable(options.content, true);
  lv_obj_set_hidden(form, !editing);
  lv_obj_set_hidden(connection_card, editing);
  if (!editing) {
    const auto& connection = *options.connection;
    auto address = connection.host;
    if (address.find(':') != std::string::npos && address.front() != '[')
      address = "[" + address + "]";
    if (!connection.port.empty()) address += ":" + connection.port;
    lv_label_set_text(connection_address, address.c_str());
    lv_label_set_text(
        connection_status,
        network_storage_status(*options.strings, { status.state, ftpfs::failure::none }));
  }
  lv_obj_set_hidden(status_label, status.error == ftpfs::failure::none);
  lv_label_set_text(status_label, network_storage_status(*options.strings, status));
  lv_label_set_text(rejection_label,
                    wifi_enabled ? options.strings->ftp_busy : options.strings->ftp_wifi_required);
  lv_obj_set_hidden(rejection_label, !rejected);
  lv_obj_set_hidden(actions[0], !editing || !wifi_enabled);
  lv_obj_set_hidden(actions[1], status.state != ftpfs::phase::connected);
  lv_obj_set_hidden(actions[2], status.state != ftpfs::phase::connecting);
  lv_obj_set_hidden(actions[3], status.state != ftpfs::phase::connected);
  lv_obj_set_hidden(actions[4], !editing || wifi_enabled);
}
void build_network_storage_page(const network_storage_page_options& o) {
  if (!o.content || !o.metrics || !o.strings || !o.connection || !o.view || !o.overlay_layer)
    return;
  auto& v = *o.view;
  v.detach();
  v.options = o;
  const auto& m = *o.metrics;
  const auto& s = *o.strings;
  const auto& c = *o.connection;
  const bool narrow = m.content_width < ui_px(650);
  if (c.port != "21" && c.port != "990") v.port_edited = true;
  v.body = box(o.content);
  lv_obj_set_pos(v.body, m.content_left, 0);
  lv_obj_set_width(v.body, m.content_width);
  lv_obj_set_style_pad_row(v.body, ui_px(26), 0);
  lv_obj_add_event_cb(v.body, network_storage_page_state::delete_cb, LV_EVENT_DELETE, &v);
  v.form = box(v.body);
  lv_obj_set_style_pad_row(v.form, ui_px(26), 0);
  auto* protocol_group = box(v.form);
  label(protocol_group, m, s.ftp_protocol);
  auto* protocol_row = box(protocol_group, !narrow);
  const char* protocol_names[] = { "FTP", "FTPS", s.ftp_protocol_implicit };
  auto choice = [&](lv_obj_t* parent, const char* text, int width, int height) {
    auto* obj = gui2_components::create_choice_card(
        parent, m, text, width, height, network_storage_page_state::choice_cb, &v, o.press_guard);
    if (!o.press_guard) add_press_cancel_guard(obj);
    lv_obj_update_layout(obj);
    lv_obj_set_height(obj,
                      std::max(height, lv_obj_get_height(lv_obj_get_child(obj, 0)) + ui_px(24)));
    return obj;
  };
  for (int i = 0; i < 3; ++i) {
    v.protocols[i] =
        choice(protocol_row, protocol_names[i],
               narrow ? m.content_width : (m.content_width - m.card_gap * 2) / 3, ui_px(108));
  }
  lv_point_t show_size, hide_size;
  lv_text_get_size(&show_size, s.ftp_show_password, m.text_font, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  lv_text_get_size(&hide_size, s.ftp_hide_password, m.text_font, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  const int toggle_width =
      std::max(ui_px(230), std::max(show_size.x, hide_size.x) + card_inner_padding() * 2);
  auto field = [&](lv_obj_t* parent, int index, const char* title, const std::string& value) {
    auto* group = box(parent);
    label(group, m, title);
    auto* row = box(group, index == 4 && !narrow);
    auto* input = lv_textarea_create(row);
    v.fields[index] = input;
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, 2048);
    lv_textarea_set_text(input, value.c_str());
    lv_obj_set_width(input, LV_PCT(100));
    lv_obj_set_height(input, ui_px(108));
    set_surface_style(input, m.card_color);
    lv_obj_set_style_radius(input, ui_px(28), 0);
    lv_obj_set_style_pad_hor(input, ui_px(30), 0);
    lv_obj_set_style_pad_ver(input, ui_px(22), 0);
    lv_obj_set_style_text_font(input, m.text_font, 0);
    lv_obj_set_style_text_color(input, m.primary_text, 0);
    lv_obj_set_style_border_color(input, m.accent, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(input, ui_px(2), LV_STATE_FOCUSED);
    set_card_shadow(input);
    if (index == 4) {
      lv_textarea_set_password_mode(input, true);
      lv_textarea_set_password_show_time(input, 0);
      if (!narrow) lv_obj_set_width(input, m.content_width - toggle_width - m.card_gap);
      v.password_toggle =
          choice(row, s.ftp_show_password, narrow ? m.content_width : toggle_width, ui_px(108));
    }
    return input;
  };
  auto* server = box(v.form, !narrow);
  auto* host_wrap = box(server);
  if (!narrow) lv_obj_set_width(host_wrap, m.content_width - ui_px(240) - m.card_gap);
  field(host_wrap, 0, s.ftp_host, c.host);
  auto* port_wrap = box(server);
  if (!narrow) lv_obj_set_width(port_wrap, ui_px(240));
  field(port_wrap, 1, s.ftp_port, c.port);
  lv_textarea_set_accepted_chars(v.fields[1], "0123456789");
  field(v.form, 2, s.ftp_path, c.path);
  field(v.form, 3, s.ftp_user, c.user);
  field(v.form, 4, s.ftp_password, c.password);
  v.advanced_row = gui2_components::create_setting_card(
      v.form, m, s.ftp_advanced, nullptr, network_storage_page_state::choice_cb, &v, nullptr);
  add_press_cancel_guard(v.advanced_row);
  lv_obj_set_height(v.advanced_row, ui_px(76));
  lv_obj_set_style_radius(v.advanced_row, ui_px(16), 0);
  lv_obj_set_style_bg_opa(v.advanced_row, LV_OPA_TRANSP, 0);
  lv_obj_set_style_bg_color(v.advanced_row, m.card_color, LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(v.advanced_row, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(v.advanced_row, 0, 0);
  lv_obj_set_style_border_width(v.advanced_row, ui_px(1), 0);
  lv_obj_set_style_border_side(v.advanced_row, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_color(v.advanced_row, m.outline, 0);
  lv_obj_set_style_border_opa(v.advanced_row, LV_OPA_40, 0);
  auto* title_block = lv_obj_get_child(v.advanced_row, 0);
  lv_point_t expanded_size, collapsed_size;
  lv_text_get_size(&expanded_size, s.ftp_expand, m.status_font, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  lv_text_get_size(&collapsed_size, s.ftp_collapse, m.status_font, 0, 0, LV_COORD_MAX,
                   LV_TEXT_FLAG_NONE);
  const int state_width = std::max(expanded_size.x, collapsed_size.x);
  const int arrow_size = ui_px(30);
  const int disclosure_width = arrow_size + ui_px(18);
  const bool stacked_disclosure =
      m.content_width - card_inner_padding() - state_width - ui_px(72) < ui_px(120);
  const int disclosure_padding = stacked_disclosure ? ui_px(12) : 0;
  lv_obj_set_width(title_block,
                   std::max(1, m.content_width - disclosure_padding -
                                   (stacked_disclosure ? 0 : state_width + ui_px(72))));
  auto* title = lv_obj_get_child(title_block, 0);
  lv_obj_set_width(title, LV_PCT(100));
  lv_obj_set_style_text_font(title, m.status_font, 0);
  lv_obj_update_layout(title_block);
  lv_obj_set_height(v.advanced_row,
                    std::max(ui_px(76), lv_obj_get_height(title_block) + ui_px(24)));
  lv_obj_align(title_block, stacked_disclosure ? LV_ALIGN_TOP_LEFT : LV_ALIGN_LEFT_MID, 0,
               stacked_disclosure ? ui_px(12) : 0);
  v.advanced_arrow = lv_obj_get_child(v.advanced_row, 1);
  lv_image_set_src(v.advanced_arrow,
                   gui2_svg_get_raster(&kGui2IconArrowRight, ui_px(30), ui_px(30)));
  lv_image_set_inner_align(v.advanced_arrow, LV_IMAGE_ALIGN_CENTER);
  lv_image_set_scale(v.advanced_arrow, LV_SCALE_NONE);
  lv_obj_set_size(v.advanced_arrow, ui_px(30), ui_px(30));
  lv_image_set_pivot(v.advanced_arrow, ui_px(15), ui_px(15));
  lv_obj_set_style_image_recolor(v.advanced_arrow, m.secondary_text, 0);
  lv_obj_set_style_image_recolor_opa(v.advanced_arrow, LV_OPA_COVER, 0);
  v.advanced_state = label(v.advanced_row, m, s.ftp_expand);
  lv_obj_set_width(v.advanced_state, LV_SIZE_CONTENT);
  if (stacked_disclosure) {
    const int width = std::max(1, m.content_width - disclosure_padding * 2 - disclosure_width);
    lv_obj_set_width(v.advanced_state, width);
    lv_obj_set_style_text_align(v.advanced_state, LV_TEXT_ALIGN_RIGHT, 0);
    lv_text_get_size(&expanded_size, s.ftp_expand, m.status_font, 0, 0, width, LV_TEXT_FLAG_NONE);
    lv_text_get_size(&collapsed_size, s.ftp_collapse, m.status_font, 0, 0, width,
                     LV_TEXT_FLAG_NONE);
    lv_obj_set_height(v.advanced_row, lv_obj_get_height(title_block) +
                                          std::max(expanded_size.y, collapsed_size.y) + ui_px(36));
    lv_obj_align(v.advanced_state, LV_ALIGN_BOTTOM_RIGHT, -disclosure_padding - disclosure_width,
                 -ui_px(12));
  } else {
    lv_obj_align(v.advanced_state, LV_ALIGN_RIGHT_MID, -disclosure_width, 0);
  }
  v.advanced = box(v.form);
  lv_obj_set_style_pad_top(v.advanced, ui_px(8), 0);
  lv_obj_set_style_pad_bottom(v.advanced, ui_px(16), 0);
  lv_obj_set_style_pad_row(v.advanced, ui_px(36), 0);
  v.certificate = box(v.advanced);
  field(v.certificate, 5, s.ftp_certificate, c.ca);
  label(v.certificate, m, s.ftp_ca_hint);
  lv_textarea_set_cursor_pos(v.fields[5], 0);
  v.connection_card = box(v.body);
  set_surface_style(v.connection_card, m.card_color);
  lv_obj_set_style_radius(v.connection_card, ui_px(32), 0);
  lv_obj_set_style_pad_all(v.connection_card, card_inner_padding(), 0);
  v.connection_status = label(v.connection_card, m, "");
  lv_obj_set_style_text_font(v.connection_status, m.text_font, 0);
  lv_obj_set_style_text_color(v.connection_status, m.primary_text, 0);
  v.connection_address = label(v.connection_card, m, "");
  lv_label_set_long_mode(v.connection_address, LV_LABEL_LONG_DOT);
  v.status_label = label(v.body, m, "");
  lv_obj_set_style_text_color(v.status_label, m.danger, 0);
  v.rejection_label = label(v.body, m, "");
  lv_obj_set_style_text_color(v.rejection_label, m.danger, 0);
  const char* action_names[] = { s.ftp_connect, s.ftp_disconnect, s.ftp_cancel, s.ftp_browse,
                                 s.wifi_title };
  for (const int i : { 0, 3, 1, 2, 4 }) {
    if (i == 0 || i == 3) {
      v.actions[i] =
          gui2_components::create_apply_button(v.body, m, nullptr, action_names[i], o.press_guard);
      lv_obj_set_pos(v.actions[i], 0, 0);
    } else if (i == 4) {
      v.actions[i] = gui2_components::create_setting_card(
          v.body, m, action_names[i], s.ftp_wifi_required, nullptr, nullptr, o.press_guard);
    } else {
      const int height = single_line_card_height();
      v.actions[i] = gui2_components::create_choice_card(
          v.body, m, action_names[i], m.content_width, height, nullptr, nullptr, o.press_guard);
      set_selected_fill(v.actions[i], false, m.card_color);
      lv_obj_set_style_bg_opa(v.actions[i], LV_OPA_COVER, 0);
      lv_obj_set_style_radius(v.actions[i], height / 3, 0);
      lv_obj_set_height(
          v.actions[i],
          std::max(height, lv_obj_get_height(lv_obj_get_child(v.actions[i], 0)) + ui_px(24)));
    }
    if (!o.press_guard) add_press_cancel_guard(v.actions[i]);
    if (o.callback)
      lv_obj_add_event_cb(v.actions[i], o.callback, LV_EVENT_CLICKED,
                          const_cast<network_action*>(&action_ids[i]));
  }
  gui2_components::keyboard_options keys;
  keys.parent = o.overlay_layer;
  keys.metrics = &m;
  keys.strings = &s;
  keys.start_hidden = true;
  keys.manage_field_focus = true;
  keys.shown_callback = network_storage_page_state::keyboard_shown;
  keys.hidden_callback = network_storage_page_state::keyboard_hidden;
  keys.key_callback = o.key_callback;
  keys.user_data = &v;
  v.keyboard.create(keys);
  lv_obj_set_y(v.keyboard.root(),
               m.height - gui2_components::keyboard_reserved_height(m, keys.layout));
  for (auto* input : v.fields) {
    v.keyboard.bind(input);
    lv_obj_add_event_cb(input, network_storage_page_state::edit_cb, LV_EVENT_ALL, &v);
  }
  v.refresh_choices();
  v.refresh(o.status, o.wifi_enabled, o.request_rejected);
}
}  // namespace gui2_pages
