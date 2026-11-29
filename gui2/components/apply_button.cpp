#include "components/apply_button.h"

#include <algorithm>
#include <string>

#include "core/ui_helpers.h"

namespace {

// A label long enough to wrap made the button look broken: the text was
// centred at whatever width it needed and spilled over both edges. Fit it to
// one line instead, with an ellipsis when the translation is wider than the
// button.
std::string fit_single_line(const char* text, const lv_font_t* font, int width) {
  std::string value = text == nullptr ? "" : text;
  lv_point_t size{};
  lv_text_get_size(&size, value.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  if (size.x <= width) return value;

  const std::string ellipsis = "\xE2\x80\xA6";
  int best = 0;
  int low = 0;
  int high = static_cast<int>(value.size());
  while (low <= high) {
    const int mid = low + (high - low) / 2;
    const std::string candidate = value.substr(0, static_cast<size_t>(mid)) + ellipsis;
    lv_text_get_size(&size, candidate.c_str(), font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (size.x <= width) {
      best = mid;
      low = mid + 1;
    } else {
      high = mid - 1;
    }
  }
  // Never cut a multi-byte character in half.
  while (best > 0 && (static_cast<unsigned char>(value[static_cast<size_t>(best)]) & 0xC0) == 0x80)
    --best;
  return value.substr(0, static_cast<size_t>(best)) + ellipsis;
}

}  // namespace

lv_obj_t* gui2_components::create_apply_button(lv_obj_t* page_layer,
                                               const gui2_core::ui_metrics& metrics,
                                               lv_event_cb_t callback, const char* text,
                                               lv_event_cb_t press_guard_callback) {
  const int height = gui2_core::single_line_card_height();
  const int padding = metrics.cards_top_gap;
  const int page_height = metrics.height - metrics.status_height - metrics.nav_height;
  lv_obj_t* button = lv_obj_create(page_layer);
  lv_obj_set_size(button, metrics.content_width, height);
  lv_obj_set_pos(button, metrics.content_left, page_height - height - padding);
  lv_obj_set_clickable(button, true);
  lv_obj_set_style_radius(button, height / 3, LV_PART_MAIN);
  lv_obj_set_style_bg_color(button, metrics.accent, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(button, gui2_core::tinted(metrics.accent, 18), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
  gui2_core::set_card_shadow(button);
  gui2_core::disable_scrolling(button);
  if (press_guard_callback != nullptr)
    lv_obj_add_event_cb(button, press_guard_callback, LV_EVENT_ALL, nullptr);
  if (callback != nullptr) lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, nullptr);

  const int available = std::max(1, metrics.content_width - gui2_core::ui_px(32));
  const std::string fitted = fit_single_line(text, metrics.text_font, available);
  lv_obj_t* label = lv_label_create(button);
  lv_label_set_text(label, fitted.c_str());
  lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(label, available);
  lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
  lv_obj_set_style_text_color(label, metrics.on_accent, LV_PART_MAIN);
  lv_obj_set_style_text_font(label, metrics.text_font, LV_PART_MAIN);
  lv_obj_center(label);
  return button;
}
