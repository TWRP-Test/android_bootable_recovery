#ifndef GUI2_PAGES_ADVANCED_PAGE_H
#define GUI2_PAGES_ADVANCED_PAGE_H

#include "core/ui_metrics.h"
#include "i18n/i18n.h"
#include "lvgl.h"

namespace gui2_pages {

struct advanced_page_options {
  lv_obj_t* content = nullptr;
  const gui2_core::ui_metrics* metrics = nullptr;
  const gui2_i18n::language_pack* strings = nullptr;
  lv_event_cb_t option_event_callback = nullptr;
  lv_event_cb_t press_guard_callback = nullptr;
  const void* file_manager_target = nullptr;
  const void* export_log_target = nullptr;
  // Null hides the row, which is what a build without Wi-Fi wants.
  const void* wifi_target = nullptr;
  const void* network_storage_target = nullptr;
  const void* sideload_target = nullptr;
  // The legacy advanced tools; null hides a row the device does not qualify for.
  const void* twrp_folder_target = nullptr;
  const char* twrp_folder_detail = nullptr;
  const void* fix_bootloop_target = nullptr;
  const void* merge_snapshots_target = nullptr;
  const void* disable_avb2_target = nullptr;
  const void* fix_contexts_target = nullptr;
  const void* install_ramdisk_target = nullptr;
  const void* reflash_twrp_target = nullptr;
  const void* install_kernel_target = nullptr;
  const void* unmap_super_target = nullptr;
};

void build_advanced_page(const advanced_page_options& options);

}  // namespace gui2_pages

#endif
