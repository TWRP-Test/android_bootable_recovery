#include "pages/file_actions_page.h"

#include <algorithm>

#include "components/icon.h"
#include "components/section_label.h"
#include "components/setting_card.h"
#include "core/ui_helpers.h"
#include "gui2_svg_assets.h"
#include "pages/file_manager_page.h"

namespace gui2_pages {
namespace {

using namespace gui2_core;

lv_obj_t* column(lv_obj_t* parent, int gap) {
  auto* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_set_size(object, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(object, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(object, gap, LV_PART_MAIN);
  disable_scrolling(object);
  lv_obj_set_clickable(object, false);
  return object;
}

void add_file_info(lv_obj_t* body, const file_actions_page_options& options) {
  const auto& metrics = *options.metrics;
  auto* info = lv_obj_create(body);
  set_surface_style(info, metrics.card_color);
  const int height = std::max(metrics.card_height, ui_px(132));
  lv_obj_set_size(info, LV_PCT(100), LV_SIZE_CONTENT);
  lv_obj_set_style_min_height(info, height, LV_PART_MAIN);
  lv_obj_set_style_radius(info, height / 4, LV_PART_MAIN);
  lv_obj_set_style_pad_hor(info, card_inner_padding(), LV_PART_MAIN);
  lv_obj_set_style_pad_ver(info, card_inner_padding() * 2 / 3, LV_PART_MAIN);
  lv_obj_set_style_pad_column(info, metrics.card_gap, LV_PART_MAIN);
  lv_obj_set_flex_flow(info, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(info, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  disable_scrolling(info);
  lv_obj_set_clickable(info, false);

  auto* icon = gui2_components::create_svg_image(info,
      options.is_folder ? &kGui2IconFolder : &kGui2IconFile, ui_px(54), ui_px(54));
  gui2_components::tint_on_surface(icon, options.is_folder ? metrics.accent : metrics.primary_text);
  auto* stack = column(info, metrics.cards_top_gap / 3);
  lv_obj_set_width(stack, 1);
  lv_obj_set_flex_grow(stack, 1);
  auto* name = lv_label_create(stack);
  lv_label_set_text(name, options.name);
  lv_obj_set_width(name, LV_PCT(100));
  lv_obj_set_style_text_font(name, metrics.text_font, LV_PART_MAIN);
  lv_obj_set_style_text_color(name, metrics.primary_text, LV_PART_MAIN);
  if (options.detail != nullptr) {
    auto* detail = gui2_components::create_section_label(stack, metrics, options.detail);
    lv_obj_set_width(detail, LV_PCT(100));
  }
}

}  // namespace

void build_file_actions_page(const file_actions_page_options& options) {
  if (options.content == nullptr || options.metrics == nullptr || options.strings == nullptr)
    return;

  const auto& metrics = *options.metrics;
  const auto& strings = *options.strings;
  const int row_gap = metrics.card_gap + ui_px(4);
  auto* body = column(options.content, row_gap * 2);
  lv_obj_set_pos(body, metrics.content_left, 0);
  lv_obj_set_width(body, metrics.content_width);
  if (options.name != nullptr) add_file_info(body, options);

  const auto group = [&](const char* title) {
    auto* panel = column(body, row_gap);
    gui2_components::create_section_label(panel, metrics, title);
    return panel;
  };
  const auto card = [&](lv_obj_t* parent, const char* title, const void* target,
                        lv_event_cb_t callback) {
    auto* row = gui2_components::create_setting_card(parent, metrics, title, nullptr,
        callback, target, options.press_guard_callback);
    auto* text_block = lv_obj_get_child(row, 0);
    lv_obj_update_layout(text_block);
    const int text_height = lv_obj_get_height(text_block);
    const int height = std::max(file_manager_row_height() + ui_px(20), text_height + ui_px(12));
    lv_obj_set_height(row, height);
    lv_obj_set_style_radius(row, height / 4, LV_PART_MAIN);
    return row;
  };
  if (options.flash_callback || options.can_edit || options.is_folder) {
    auto* open = group(strings.fm_open_with);
    if (options.flash_callback) card(open, strings.fm_flash, nullptr, options.flash_callback);
    if (options.can_edit) card(open, strings.fm_edit, options.edit_target, options.callback);
    if (options.is_folder)
      card(open, strings.fm_open_terminal, options.terminal_target, options.callback);
  }
  auto* files = group(strings.fm_operations);
  card(files, strings.fm_copy, options.copy_target, options.callback);
  card(files, strings.fm_move, options.move_target, options.callback);
  card(files, strings.fm_rename, options.rename_target, options.callback);
  card(files, strings.fm_chmod755, options.chmod755_target, options.callback);
  card(files, strings.fm_chmod, options.chmod_target, options.callback);
  auto* remove = card(body, strings.fm_delete, options.delete_target, options.callback);
  auto* title = lv_obj_get_child(lv_obj_get_child(remove, 0), 0);
  lv_obj_set_style_bg_color(remove, metrics.danger_surface, LV_PART_MAIN);
  lv_obj_set_style_bg_color(remove, tinted(metrics.danger_surface, 18), LV_STATE_PRESSED);
  lv_obj_set_style_text_color(title, metrics.danger, LV_PART_MAIN);
  auto* arrow = lv_obj_get_child(remove, 1);
  lv_obj_set_style_image_recolor(arrow, metrics.danger, LV_PART_MAIN);
  lv_obj_set_style_image_recolor_opa(arrow, LV_OPA_COVER, LV_PART_MAIN);
}

}  // namespace gui2_pages
