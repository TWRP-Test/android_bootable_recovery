#include <map>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include "app/gui2_lifecycle.h"
#include "app/gui2_loop.h"
#include "app/gui2_runtime.h"
#include "app/screen_actions.h"
#include "app/storage_task.h"
#include "backend/hardware_settings.h"
#include "backend/screen_backend.h"
#include "components/apply_button.h"
#include "components/check_row.h"
#include "components/setting_card.h"
#include "components/option_card.h"
#include "components/flat_button.h"
#include "components/choice_card.h"
#include "components/icon.h"
#include "components/quick_action_button.h"
#include "components/section_label.h"
#include "components/slider.h"
#include "components/slider_card.h"
#include "core/page_transition.h"
#include "core/ui_event_guard.h"
#include "core/ui_helpers.h"
#include "core/ui_metrics.h"
#include "core/wheel_scroll.h"
#include "gui2.h"

#include <linux/input.h>
#include "gui2_display.h"
#include "gui2_input.h"
#include "gui2_svg_assets.h"
#include "gui2_svg_cache.h"
#include "gui2/console/messages.h"
#include "i18n/i18n.h"
#include "lvgl.h"
#include "pages/action_definitions.h"
#include "pages/action_page.h"
#include "pages/advanced_page.h"
#include "pages/network_storage_page.h"
#include "pages/console_page.h"
#include "pages/backup_page.h"
#include "pages/decrypt_page.h"
#include "pages/mount_page.h"
#include "pages/export_log_page.h"
#include "pages/hardware_page.h"
#include "pages/home_page.h"
#include "pages/language_page.h"
#include "pages/page_router.h"
#include "pages/page_state.h"
#include "pages/reboot_page.h"
#include "pages/file_actions_page.h"
#include "pages/file_input_page.h"
#include "pages/fastbootd_page.h"
#include "pages/file_manager_page.h"
#include "pages/general_settings_page.h"
#include "pages/install_confirm_page.h"
#include "pages/select_storage_page.h"
#include "pages/terminal_page.h"
#include "pages/wifi_page.h"
#include "pages/settings_data.h"
#include "pages/settings_page.h"
#include "pages/sideload_page.h"
#include "pages/system_read_only_page.h"
#include "pages/tool_pages.h"
#include "pages/wipe_page.h"
#include "pages/progress_page.h"
#include "pages/restore_page.h"
#include "pages/timezone_logic.h"
#include "pages/timezone_page.h"
#include "shell/bottom_navigation.h"
#include "shell/confirm_dialog.h"
#include "shell/gui_shell_base.h"
#include "shell/mouse_cursor.h"
#include "shell/navigation_fade.h"
#include "shell/page_host.h"
#include "shell/page_scaffold.h"
#include "shell/quick_panel.h"
#include "shell/quick_panel_controller.h"
#include "shell/screen_feedback.h"
#include "shell/screen_lock.h"
#include "components/tip_card.h"
#include "shell/splash.h"
#include "shell/status_bar.h"
#include "shell/status_bar_controller.h"
#include "twrpminui/minui.h"

// Load WQY from recovery resources.

static lv_font_t* runtime_text_font;
static lv_font_t* runtime_status_font;
static lv_font_t* runtime_console_fonts[3];
static lv_font_t* runtime_brand_font;
static lv_font_t* runtime_keyboard_font;
static gui2_app::graphics_state graphics;
static gui2_app::runtime_state runtime;
static gui2_backend::settings_store*& settings = runtime.settings;
static gui2_backend::hardware_settings*& hardware = runtime.hardware;
static gui2_backend::screen_backend*& screen = runtime.screen;
static gui2_backend::reboot_backend*& reboot = runtime.reboot;
static gui2_backend::console_backend*& console = runtime.console;
static gui2_backend::log_export_backend*& log_export = runtime.log_export;
static gui2_backend::wipe_backend*& wipe = runtime.wipe;
static gui2_backend::decrypt_backend*& decrypt = runtime.decrypt;
static gui2_backend::backup_backend*& backup = runtime.backup;
static gui2_backend::mount_backend*& mount = runtime.mount;
static gui2_backend::restore_backend*& restore = runtime.restore;
static gui2_backend::terminal_backend*& terminal = runtime.terminal;
static gui2_backend::wifi_backend*& wifi = runtime.wifi;
static gui2_backend::network_storage_backend*& network_storage = runtime.network_storage;
static gui2_backend::file_manager_backend*& file_manager = runtime.file_manager;
static gui2_backend::install_backend*& install = runtime.install;
static gui2_backend::startup_backend*& startup = runtime.startup;
static gui2_backend::sideload_backend*& sideload = runtime.sideload;
static gui2_backend::tools_backend*& tools = runtime.tools;
static gui2_backend::background_backend*& background = runtime.background;
static gui2_shell::status_bar_controller status_controller;
static gui2_pages::mount_page_view mount_view;

using gui2_core::card_inner_padding;
using gui2_core::navigation_safe_area;
using gui2_core::single_line_card_height;
using gui2_core::ui;
using gui2_core::ui_px;

static uint64_t monotonic_ms(void) {
  timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return static_cast<uint64_t>(ts.tv_sec) * 1000ULL + ts.tv_nsec / 1000000ULL;
}

static uint32_t lv_tick_ms(void) {
  return static_cast<uint32_t>(monotonic_ms());
}

static lv_indev_t* pointer_indev;
static lv_obj_t* main_content;
static lv_obj_t* page_layer;
static lv_obj_t* page_summary;
static gui2_shell::page_host page_host;
static gui2_pages::page_state page_state;
static gui2_shell::status_bar_view status_view;
static gui2_shell::bottom_navigation_view navigation_view;
static lv_obj_t* mouse_cursor;
static gui2_shell::quick_panel_view quick_panel_view;
static gui2_shell::quick_panel_controller quick_panel_controller;
static lv_obj_t* quick_record_button;
static lv_obj_t* quick_record_label;
static lv_obj_t* quick_feedback;
static bool quick_feedback_pending;
static gui2_shell::screen_feedback screen_feedback;
static gui2_shell::screen_lock screen_lock;
static gui2_app::screen_actions screen_actions;
static gui2_core::wheel_scroll_controller wheel_scroll_controller;
static bool home_page_active;
static bool home_navigation_active;
static bool fastboot_mode = false;
static bool& reboot_requested = runtime.reboot_requested;

using app_language = gui2_i18n::language_id;
using language_pack = gui2_i18n::language_pack;
using gui2_pages::action_definition;
using gui2_pages::action_id;
using page_kind = gui2_pages::page_id;

// A long operation owns the screen: leaving the navigation there invites a tap
// that walks away from a wipe or a restore mid-write. Decrypting is the
// exception, because cancelling it is a normal thing to want.
// A running operation owns the whole screen. Decrypt is the exception: it is
// reached before anything else and still needs a way out.
static bool page_is_progress(page_kind page) {
  switch (page) {
    case page_kind::INSTALL_PROGRESS:
    case page_kind::WIPE_PROGRESS:
    case page_kind::DECRYPT_PROGRESS:
    case page_kind::BACKUP_PROGRESS:
    case page_kind::RESTORE_PROGRESS:
    case page_kind::STARTUP_SCRIPT:
    case page_kind::CLI_COMMAND:
    case page_kind::USB_STORAGE:
    case page_kind::SIDELOAD_PROGRESS:
    case page_kind::TOOL_PROGRESS:
      return true;
    default:
      return false;
  }
}

// Pages whose body measures itself against the viewport. Handing them the
// navigation reserve on top of that is what turns the whole page into a
// scroller behind a pane that already fits.
static bool page_fills_viewport(page_kind page) {
  return page == page_kind::CONSOLE;
}

static bool page_keeps_navigation(page_kind page) {
  if (page == page_kind::SYSTEM_READ_ONLY) return false;
  return !page_is_progress(page) || page == page_kind::DECRYPT_PROGRESS;
}
using gui2_core::page_transition;
using gui2_pages::format_indices;
using gui2_pages::offset_indices;
using gui2_pages::recording_fps_at;
using gui2_pages::recording_fps_count;
using gui2_pages::recording_fps_limit;
using gui2_pages::recording_fps_values;
using gui2_pages::timezone_indices;
using gui2_pages::timezone_offsets;
using gui2_pages::timezone_values;

static app_language& current_language = page_state.current_language;
static app_language& pending_language = page_state.pending_language;
static void route_page(const gui2_pages::page_request& request);
static gui2_pages::page_router page_router(route_page);
static void build_page(const gui2_pages::page_request& request);

static const language_pack& strings(void) {
  return gui2_i18n::get_language_pack(current_language);
}

using gui2_components::create_svg_image;

static auto& language_option_cards = page_state.language_option_cards;
static auto& language_check_labels = page_state.language_check_labels;
static constexpr auto& language_values = gui2_i18n::kLanguageValues;

static void show_home_page(page_transition transition);
static void show_action_page(const action_definition& definition, page_transition transition);
static void show_reboot_page(page_transition transition);
static void show_language_page(page_transition transition);
static void show_appearance_page(page_transition transition);
static bool theme_is_dark(void);
static void show_timezone_page(page_transition transition);
static void show_brightness_page(page_transition transition);
static void show_haptics_page(page_transition transition);
static void show_recording_page(page_transition transition);
static void show_console_page(page_transition transition);
static void show_export_log_page(page_transition transition);
static void show_console_settings_page(page_transition transition);
static void show_file_manager_page(page_transition transition);
static void show_file_actions_page(page_transition transition);
static void show_file_input_page(page_transition transition);
static void show_wifi_page(page_transition transition);
static void show_wifi_password_page(page_transition transition);
static void show_install_page(page_transition transition);
static void show_startup_script_page(page_transition transition);
static void show_sideload_page(page_transition transition);
static void show_fastbootd_page(page_transition transition);
static void show_sideload_progress_page(page_transition transition);
static void show_system_read_only_page(page_transition transition);
static void progress_reboot_system_cb(lv_event_t* event);
static void export_log_event_cb(lv_event_t* event);
static void failed_install_back_cb(lv_event_t* event);
static void progress_back_cb(lv_event_t* event);
static void show_install_confirm_page(page_transition transition);
static void show_install_progress_page(page_transition transition);
static void refresh_install_progress(void);
static void keyboard_feedback_cb(void*);
static void show_general_settings_page(page_transition transition);
static void show_keyboard_settings_page(page_transition transition);
// Preserve choices by path across snapshot updates.
static bool refreshing_partition_list = false;
static std::map<std::string, bool> refreshing_partition_choices;

static void show_wipe_page(page_transition transition);
static void show_advanced_wipe_page(page_transition transition);
static void show_format_data_page(page_transition transition);
static void show_wipe_progress_page(page_transition transition);
static void refresh_wipe_progress(void);
static void show_decrypt_page(page_transition transition);
static void show_decrypt_progress_page(page_transition transition);
static void refresh_decrypt_progress(void);
static void show_backup_page(page_transition transition);
static void show_backup_progress_page(page_transition transition);
static void show_mount_page(page_transition transition);
static std::string current_storage_snapshot();
static std::string storage_snapshot;
// Match submitted frames to page instances, including reopening the same page.
static size_t page_sequence = 0;
static size_t rendered_page_sequence = 0;
static bool rendered_install_page = false;
static bool rendered_decrypt_page = false;
static void show_select_storage_page(page_transition transition);
static void show_restore_list_page(page_transition transition);
static void show_restore_page(page_transition transition);
static void show_restore_progress_page(page_transition transition);
static void show_cli_command_page(page_transition transition);
static void show_usb_storage_page(page_transition transition);
static std::string format_text(const char* format, const std::string& first,
                               const std::string& second = std::string());
static const void* advanced_definition(void);
static void refresh_restore_progress(void);
static void refresh_backup_progress(void);
static void create_gui2_shell(lv_obj_t* screen);
static void close_quick_menu(void);
static void refresh_recording_ui(void);
static void status_gesture_event_cb(lv_event_t* event);
static void quick_panel_gesture_event_cb(lv_event_t* event);
static void create_quick_menu(void);
static void screen_lock_unlocked(void* user_data);
static void reboot_option_event_cb(lv_event_t* event);
static void reboot_slot_event_cb(lv_event_t* event);
static void reboot_confirmation_complete(void* user_data);

static void navigate_to(page_kind page, const void* payload = nullptr,
                        page_transition transition = page_transition::PUSH) {
  if (page_router.current() == page_kind::REBOOT) page_state.reboot.confirmation_slider.detach();
  page_router.navigate(page, payload, transition);
}

static int& pending_timezone_index = page_state.pending_timezone_index;
static int& pending_offset_index = page_state.pending_offset_index;
static bool& pending_military_time = page_state.pending_military_time;
static bool& pending_dst = page_state.pending_dst;
static lv_obj_t* (&timezone_cards)[24] = page_state.timezone_cards;
static lv_obj_t* (&offset_cards)[4] = page_state.offset_cards;
static lv_obj_t* (&format_cards)[2] = page_state.format_cards;
static lv_obj_t*& dst_card = page_state.dst_card;
static lv_obj_t*& current_timezone_label = page_state.current_timezone_label;
static lv_obj_t*& hardware_error_label = page_state.hardware_error_label;
static bool& hardware_settings_dirty = page_state.hardware_settings_dirty;
static bool hardware_settings_pending_save = false;
using hardware_slider_binding = gui2_pages::hardware_slider_binding;
static hardware_slider_binding& brightness_binding = page_state.brightness_binding;
static hardware_slider_binding& screen_timeout_binding = page_state.screen_timeout_binding;
static hardware_slider_binding& console_font_binding = page_state.console_font_binding;
static hardware_slider_binding& keyboard_lift_binding = page_state.keyboard_lift_binding;
static hardware_slider_binding& quick_brightness_binding = page_state.quick_brightness_binding;
static hardware_slider_binding (&haptic_bindings)[3] = page_state.haptic_bindings;
static hardware_slider_binding& recording_binding = page_state.recording_binding;
static bool& quick_brightness_dirty = page_state.quick_brightness_dirty;

static void hardware_slider_state_event_cb(lv_event_t* event);

using gui2_i18n::language_code;
using gui2_i18n::language_from_code;

using gui2_core::accept_click;
using gui2_core::add_press_cancel_guard;
using gui2_core::clear_click_guard;
using gui2_core::disable_scrolling;
using gui2_core::press_cancel_guard_cb;
using gui2_core::set_surface_style;

static void action_card_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;

  if (!accept_click(event)) return;

  const auto* definition = static_cast<const action_definition*>(lv_event_get_user_data(event));
  if (definition == nullptr) return;
  // Install has its own page. Going through the action page first built that
  // page only to leave it at once, and it showed while the next one slid in.
  if (definition->id == action_id::INSTALL) {
    page_state.install_queue.clear();
    page_state.install_from_file_manager = false;
    page_state.install_repack = false;
    navigate_to(page_kind::INSTALL, nullptr, page_transition::PUSH);
    return;
  }
  navigate_to(page_kind::ACTION, definition, page_transition::PUSH);
}

static void reset_reboot_page_state(void) {
  page_state.reboot.target_selected = false;
  page_state.reboot.has_error = false;
  page_state.reboot.selected_target = gui2_backend::reboot_target::SYSTEM;
  page_state.reboot.slot_pending = false;
}

static void reboot_option_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* target =
      static_cast<const gui2_backend::reboot_target*>(lv_event_get_user_data(event));
  if (target == nullptr) return;

  page_state.reboot.selected_target = *target;
  page_state.reboot.target_selected = true;
  page_state.reboot.has_error = false;
  navigate_to(page_kind::REBOOT, nullptr, page_transition::REPLACE);
}

static void reboot_slot_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* slot = static_cast<const gui2_backend::boot_slot*>(lv_event_get_user_data(event));
  if (slot == nullptr || reboot == nullptr) return;

  const char* name = *slot == gui2_backend::boot_slot::A ? "A" : "B";
  page_state.reboot.slot_pending = reboot->active_slot() != name;
  page_state.reboot.pending_slot = *slot;
  // The swipe that applies the slot also reboots, so it needs a target.
  if (page_state.reboot.slot_pending && !page_state.reboot.target_selected) {
    page_state.reboot.selected_target = gui2_backend::reboot_target::SYSTEM;
    page_state.reboot.target_selected = true;
  }
  page_state.reboot.has_error = false;
  navigate_to(page_kind::REBOOT, nullptr, page_transition::REPLACE);
}

static void reboot_confirmation_complete(void* user_data) {
  auto* state = static_cast<gui2_pages::reboot_page_state*>(user_data);
  if (state == nullptr || reboot == nullptr || !state->target_selected) return;

  if (state->slot_pending) {
    if (!reboot->set_active_slot(state->pending_slot)) {
      state->has_error = true;
      navigate_to(page_kind::REBOOT, nullptr, page_transition::REPLACE);
      return;
    }
    state->slot_pending = false;
  }
  if (!reboot->request_reboot(state->selected_target)) {
    state->has_error = true;
    navigate_to(page_kind::REBOOT, nullptr, page_transition::REPLACE);
    return;
  }
  reboot_requested = true;
}

// Legacy asks before rebooting into an empty system. The reboot page carries
// that question, so an empty system goes there with the target picked.
static void reboot_to_system(void) {
  if (reboot == nullptr) return;
  if (!fastboot_mode && !reboot->os_installed()) {
    page_state.reboot.return_request = page_router.current_request();
    reset_reboot_page_state();
    page_state.reboot.selected_target = gui2_backend::reboot_target::SYSTEM;
    page_state.reboot.target_selected = true;
    navigate_to(page_kind::REBOOT, nullptr, page_transition::PUSH);
    return;
  }
  if (!reboot->request_reboot(gui2_backend::reboot_target::SYSTEM)) return;
  reboot_requested = true;
}

enum class settings_target {
  LANGUAGE,
  APPEARANCE,
  TIMEZONE,
  BRIGHTNESS,
  HAPTICS,
  RECORDING,
  EXPORT_LOG,
  CONSOLE_SETTINGS,
  GENERAL_SETTINGS,
  KEYBOARD_SETTINGS,
  ADVANCED_WIPE,
  FILE_MANAGER,
  NETWORK_STORAGE,
  WIFI,
  SIDELOAD,
  FORMAT_DATA,
  WIPE_ENCRYPTION,
  TWRP_FOLDER,
  FIX_BOOTLOOP,
  MERGE_SNAPSHOTS,
  DISABLE_AVB2,
  FIX_CONTEXTS,
  INSTALL_RAMDISK,
  REFLASH_TWRP,
  INSTALL_KERNEL,
  UNMAP_SUPER,
};

static constexpr settings_target language_target = settings_target::LANGUAGE;
static constexpr settings_target appearance_target = settings_target::APPEARANCE;
static constexpr settings_target timezone_target = settings_target::TIMEZONE;
static constexpr settings_target brightness_target = settings_target::BRIGHTNESS;
static constexpr settings_target haptics_target = settings_target::HAPTICS;
static constexpr settings_target recording_target = settings_target::RECORDING;
static constexpr settings_target export_log_target = settings_target::EXPORT_LOG;
static constexpr settings_target console_settings_target = settings_target::CONSOLE_SETTINGS;
static constexpr settings_target general_settings_target = settings_target::GENERAL_SETTINGS;
static constexpr settings_target keyboard_settings_target = settings_target::KEYBOARD_SETTINGS;
static constexpr settings_target advanced_wipe_target = settings_target::ADVANCED_WIPE;
static constexpr settings_target file_manager_target = settings_target::FILE_MANAGER;
static constexpr settings_target network_storage_target = settings_target::NETWORK_STORAGE;
static constexpr settings_target wifi_target = settings_target::WIFI;
static constexpr settings_target sideload_target = settings_target::SIDELOAD;
static constexpr settings_target format_data_target = settings_target::FORMAT_DATA;
static constexpr settings_target wipe_encryption_target = settings_target::WIPE_ENCRYPTION;
static constexpr settings_target twrp_folder_target = settings_target::TWRP_FOLDER;
static constexpr settings_target fix_bootloop_target = settings_target::FIX_BOOTLOOP;
static constexpr settings_target merge_snapshots_target = settings_target::MERGE_SNAPSHOTS;
static constexpr settings_target disable_avb2_target = settings_target::DISABLE_AVB2;
static constexpr settings_target fix_contexts_target = settings_target::FIX_CONTEXTS;
static constexpr settings_target install_ramdisk_target = settings_target::INSTALL_RAMDISK;
static constexpr settings_target reflash_twrp_target = settings_target::REFLASH_TWRP;
static constexpr settings_target install_kernel_target = settings_target::INSTALL_KERNEL;
static constexpr settings_target unmap_super_target = settings_target::UNMAP_SUPER;
// 0..count-1 for the rows of a list to carry as their user data. A longer list
// gets a new table; the old ones stay, so rows already built keep theirs.
static const int* row_indices(size_t count) {
  if (count == 0) return nullptr;
  static std::vector<std::unique_ptr<int[]>> tables;
  static size_t capacity = 0;
  if (count > capacity) {
    capacity = std::max<size_t>(count, capacity * 2 + 64);
    tables.push_back(std::make_unique<int[]>(capacity));
    for (size_t i = 0; i < capacity; ++i) tables.back()[i] = static_cast<int>(i);
  }
  return tables.back().get();
}

// ---- Legacy tools: shared state --------------------------------------------
// One confirm page and one progress page serve every job; the request says
// what they show and where each of them returns to.
struct tool_request {
  gui2_backend::tool_job job = gui2_backend::tool_job::REPAIR;
  std::string target;
  std::string value;
  std::string title;
  std::string summary;
  std::string text;
  gui2_pages::confirm_tone tone = gui2_pages::confirm_tone::INFO;
  const char* swipe = nullptr;
  const char* running = nullptr;
  const char* done = nullptr;
  gui2_pages::page_request back{ page_kind::HOME };
  gui2_pages::page_request after{ page_kind::HOME };
  // Set: the swipe starts this wipe instead of a tools job, and the wipe
  // progress page follows.
  bool (*wipe_start)() = nullptr;
  // A checkbox on the confirm page, bound to this variable.
  const char* check_label = nullptr;
  const char* check_variable = nullptr;
};
static tool_request tool_job_request;
static void open_tool_confirm(const tool_request& request);

enum class tool_input_kind {
  RENAME_BACKUP,
  TWRP_FOLDER,
};
static tool_input_kind tool_input_mode = tool_input_kind::RENAME_BACKUP;

// ---- File search and sort: shared state ------------------------------------
static lv_obj_t* sort_menu = nullptr;
static gui2_pages::file_toolbar_view file_manager_toolbar;
static gui2_pages::file_toolbar_view install_toolbar;
static void close_open_sort_menu(bool animate);

static void wipe_repair_event_cb(lv_event_t* event);
static void restore_manage_event_cb(lv_event_t* event);
static void open_advanced_tool(settings_target target);
static void show_partition_options_page(page_transition transition);
static void show_change_fs_page(page_transition transition);
static void show_tool_confirm_page(page_transition transition);
static void show_tool_progress_page(page_transition transition);
static void show_tool_input_page(page_transition transition);
static void poll_tool_console(void);
static void refresh_tool_progress(void);

static int navigation_rank(page_kind page) {
  if (page == page_kind::HOME) return 0;
  if (page == page_kind::CONSOLE) return 1;
  if (page == page_kind::REBOOT) return 2;
  return -1;
}

static page_transition navigation_transition(page_kind target) {
  const int current = navigation_rank(page_router.current());
  const int from = current < 0 ? navigation_rank(page_kind::CONSOLE) : current;
  const int to = navigation_rank(target);
  if (to < 0 || from == to) return page_transition::PUSH;
  return to > from ? page_transition::PUSH : page_transition::POP;
}

// One level up, or empty once there is nowhere left to go.
static std::string parent_path(const std::string& path) {
  if (path.empty() || path == "/") return std::string();
  const size_t slash = path.find_last_of('/');
  if (slash == std::string::npos) return std::string();
  return slash == 0 ? std::string("/") : path.substr(0, slash);
}

static void navigate_back(void) {
  close_quick_menu();
  if (page_router.current() == page_kind::REBOOT) {
    const auto return_request = page_state.reboot.return_request;
    navigate_to(return_request.id, return_request.payload, page_transition::POP);
  } else if (page_router.current() == page_kind::LANGUAGE ||
             page_router.current() == page_kind::APPEARANCE ||
             page_router.current() == page_kind::TIMEZONE ||
             page_router.current() == page_kind::BRIGHTNESS ||
             page_router.current() == page_kind::HAPTICS ||
             page_router.current() == page_kind::RECORDING ||
             page_router.current() == page_kind::CONSOLE_SETTINGS ||
             page_router.current() == page_kind::GENERAL_SETTINGS ||
             page_router.current() == page_kind::KEYBOARD_SETTINGS) {
    if (page_router.current() == page_kind::LANGUAGE && page_state.language_from_decrypt) {
      page_state.language_from_decrypt = false;
      navigate_to(page_kind::DECRYPT, nullptr, page_transition::POP);
      return;
    }
    navigate_to(page_kind::ACTION,
                &gui2_pages::action_definitions()[static_cast<int>(action_id::SETTINGS)],
                page_transition::POP);
  } else if (page_router.current() == page_kind::ADVANCED_WIPE ||
             page_router.current() == page_kind::FORMAT_DATA) {
    navigate_to(page_kind::WIPE, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::SELECT_STORAGE) {
    navigate_to(page_state.select_storage_back, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::BACKUP_PROGRESS) {
    if (backup == nullptr || backup->status().state != gui2_backend::backup_state::RUNNING) {
      if (backup != nullptr) backup->acknowledge();
      navigate_to(page_kind::HOME, nullptr, page_transition::POP);
    }
  } else if (page_router.current() == page_kind::WIPE_PROGRESS) {
    if (wipe == nullptr || wipe->status().state != gui2_backend::wipe_state::RUNNING)
      navigate_to(page_kind::HOME, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::RESTORE_PROGRESS) {
    if (restore == nullptr || restore->status().state != gui2_backend::restore_state::RUNNING) {
      if (restore != nullptr) restore->acknowledge();
      navigate_to(page_kind::HOME, nullptr, page_transition::POP);
    }
  } else if (page_router.current() == page_kind::INSTALL_CONFIRM) {
    // Legacy calls cancelzip here, which drops the zip that was just added.
    if (!page_state.install_image && !page_state.install_queue.empty())
      page_state.install_queue.pop_back();
    navigate_to(page_state.install_from_file_manager ? page_kind::FILE_MANAGER : page_kind::INSTALL,
                nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::INSTALL_PROGRESS) {
    if (install == nullptr ||
        install->status().state != gui2_backend::install_state::RUNNING) {
      if (install != nullptr) install->acknowledge();
      navigate_to(page_state.install_from_file_manager ? page_kind::FILE_MANAGER : page_kind::HOME,
                  nullptr, page_transition::POP);
    }
  } else if (page_router.current() == page_kind::INSTALL) {
    if (page_state.install_repack) {
      page_state.install_repack = false;
      page_state.install_path.clear();
      navigate_to(page_kind::ACTION, advanced_definition(), page_transition::POP);
    } else {
      navigate_to(page_kind::HOME, nullptr, page_transition::POP);
    }
  } else if (page_router.current() == page_kind::FILE_INPUT) {
    const bool creating = page_state.file_input_kind ==
        gui2_pages::page_state::file_input_mode::create_folder;
    navigate_to(creating ? page_kind::FILE_MANAGER : page_kind::FILE_ACTIONS,
                nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::FILE_ACTIONS) {
    navigate_to(page_kind::FILE_MANAGER, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::NETWORK_STORAGE_INPUT) {
    navigate_to(page_kind::NETWORK_STORAGE, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::NETWORK_STORAGE) {
    navigate_to(page_kind::ACTION,
                &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)],
                page_transition::POP);
  } else if (page_router.current() == page_kind::WIFI_PASSWORD) {
    navigate_to(page_kind::WIFI, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::FASTBOOTD ||
             page_router.current() == page_kind::CLI_COMMAND ||
             page_router.current() == page_kind::USB_STORAGE ||
             page_router.current() == page_kind::SYSTEM_READ_ONLY) {
    // Legacy has no way back from these either.
  } else if (page_router.current() == page_kind::SIDELOAD) {
    navigate_to(page_kind::ACTION,
                &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)],
                page_transition::POP);
  } else if (page_router.current() == page_kind::SIDELOAD_PROGRESS) {
    if (sideload == nullptr || sideload->status().state != gui2_backend::sideload_state::RUNNING) {
      if (sideload != nullptr) sideload->acknowledge();
      navigate_to(page_kind::ACTION,
                  &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)],
                  page_transition::POP);
    }
  } else if (page_router.current() == page_kind::WIFI) {
    navigate_to(page_kind::ACTION,
                &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)],
                page_transition::POP);
  } else if (page_router.current() == page_kind::FILE_MANAGER) {
    // Back leaves the page; the first row of the list is the way up a level.
    navigate_to(page_kind::ACTION,
                &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)],
                page_transition::POP);
  } else if (page_router.current() == page_kind::EXPORT_LOG) {
    navigate_to(page_kind::ACTION,
                &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)],
                page_transition::POP);
  } else if (page_router.current() == page_kind::DECRYPT) {
    if (page_state.decrypt_prompt_ms != 0 || page_state.decrypt_during_startup) return;
    if (decrypt != nullptr && decrypt->is_encrypted() && decrypt->start_refresh()) {
      page_state.decrypt_refreshing = true;
      page_state.decrypt_prompt_ms = 0;
      navigate_to(page_kind::DECRYPT_PROGRESS, nullptr, page_transition::PUSH);
    } else {
      navigate_to(page_kind::HOME, nullptr, page_transition::POP);
    }
  } else if (page_router.current() == page_kind::PARTITION_OPTIONS) {
    navigate_to(page_kind::ADVANCED_WIPE, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::CHANGE_FS) {
    navigate_to(page_kind::PARTITION_OPTIONS, nullptr, page_transition::POP);
  } else if (page_router.current() == page_kind::TOOL_CONFIRM) {
    navigate_to(tool_job_request.back.id, tool_job_request.back.payload, page_transition::POP);
  } else if (page_router.current() == page_kind::TOOL_PROGRESS) {
    if (tools == nullptr || tools->status() != gui2_backend::tool_state::RUNNING) {
      if (tools != nullptr) tools->acknowledge();
      navigate_to(tool_job_request.after.id, tool_job_request.after.payload,
                  page_transition::POP);
    }
  } else if (page_router.current() == page_kind::TOOL_INPUT) {
    if (tool_input_mode == tool_input_kind::RENAME_BACKUP)
      navigate_to(page_kind::RESTORE, nullptr, page_transition::POP);
    else
      navigate_to(page_kind::ACTION,
                  &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)],
                  page_transition::POP);
  } else if (!home_page_active) {
    navigate_to(page_kind::HOME, nullptr, page_transition::POP);
  }
}

static void navigation_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;

  if (!accept_click(event)) return;

  const auto* action =
      static_cast<const gui2_shell::navigation_action*>(lv_event_get_user_data(event));
  if (action == nullptr) return;

  close_quick_menu();

  if (*action == gui2_shell::navigation_action::POWER) {
    if (page_router.current() != page_kind::REBOOT) {
      const page_transition transition = navigation_transition(page_kind::REBOOT);
      page_state.reboot.return_request = page_router.current_request();
      reset_reboot_page_state();
      navigate_to(page_kind::REBOOT, nullptr, transition);
    }
    return;
  }

  if (*action == gui2_shell::navigation_action::LOG) {
    if (page_router.current() != page_kind::CONSOLE)
      navigate_to(page_kind::CONSOLE, nullptr, navigation_transition(page_kind::CONSOLE));
    return;
  }

  if (*action == gui2_shell::navigation_action::BACK ||
      (*action == gui2_shell::navigation_action::HOME && !home_page_active)) {
    if (*action == gui2_shell::navigation_action::HOME && fastboot_mode) {
      navigate_to(page_kind::FASTBOOTD, nullptr, page_transition::POP);
    } else if (*action == gui2_shell::navigation_action::HOME) {
      navigate_to(page_kind::HOME, nullptr, navigation_transition(page_kind::HOME));
    } else {
      navigate_back();
    }
  }
}

static void language_option_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;

  if (!accept_click(event)) return;

  const auto* language = static_cast<const app_language*>(lv_event_get_user_data(event));
  if (language == nullptr) return;

  pending_language = language_from_code(language_code(*language));
  for (size_t i = 0; i < gui2_i18n::kLanguageCount; ++i) {
    const bool selected = pending_language == language_values[i];
    gui2_core::set_selected_fill(language_option_cards[i], selected, ui.card_color);
    if (language_check_labels[i] != nullptr)
      lv_label_set_text(language_check_labels[i], selected ? LV_SYMBOL_OK : "");
  }
}

static void apply_language_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;

  if (!accept_click(event)) return;

  if (settings == nullptr) return;

  if (!settings->set_persistent("tw_language", language_code(pending_language)) ||
      !settings->flush())
    return;

  current_language = pending_language;
  if (console != nullptr) console->retranslate(language_code(current_language));
  status_controller.refresh();
  if (page_state.language_from_decrypt) {
    page_state.language_from_decrypt = false;
    navigate_to(page_kind::DECRYPT, nullptr, page_transition::POP);
    return;
  }
  navigate_to(page_kind::ACTION,
              &gui2_pages::action_definitions()[static_cast<int>(action_id::SETTINGS)],
              page_transition::POP);
}

static void refresh_time_choices(void) {
  gui2_pages::refresh_time_choices(format_cards, pending_military_time, timezone_cards,
                                   pending_timezone_index, offset_cards, pending_offset_index,
                                   dst_card, pending_dst, ui.card_color);
}

static void time_format_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr) return;
  pending_military_time = *index == 1;
  refresh_time_choices();
}

static void timezone_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr) return;
  pending_timezone_index = *index;
  refresh_time_choices();
}

static void offset_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr) return;
  pending_offset_index = *index;
  refresh_time_choices();
}

static void dst_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  pending_dst = !pending_dst;
  refresh_time_choices();
}

static void apply_timezone_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || settings == nullptr)
    return;

  // The page's listbox, offset buttons and checkboxes, then "Set Time Zone".
  const bool saved =
      settings->set("tw_military_time", pending_military_time ? "1" : "0") &&
      settings->set("tw_time_zone_guisel", timezone_values[pending_timezone_index]) &&
      settings->set("tw_time_zone_guioffset", timezone_offsets[pending_offset_index]) &&
      settings->set("tw_time_zone_guidst", pending_dst ? "1" : "0");
  if (saved) {
    settings->update_timezone();
    if (!settings->flush()) return;
    status_controller.refresh();
  }
  navigate_to(page_kind::TIMEZONE, nullptr, page_transition::REPLACE);
}

enum class quick_action {
  SCREENSHOT,
  SCREEN_OFF,
  RECORDING,
};

static constexpr quick_action screenshot_action = quick_action::SCREENSHOT;
static constexpr quick_action screen_off_action = quick_action::SCREEN_OFF;
static constexpr quick_action recording_action = quick_action::RECORDING;

static void set_quick_feedback(const char* title, const char* detail = nullptr) {
  if (quick_feedback == nullptr) return;
  if (detail != nullptr && detail[0] != '\0')
    lv_label_set_text_fmt(quick_feedback, "%s: %s", title, detail);
  else
    lv_label_set_text(quick_feedback, title);

  if (quick_panel_controller.is_open()) {
    quick_feedback_pending = false;
    gui2_shell::set_quick_panel_feedback_visible(&quick_panel_view, true);
    quick_panel_controller.sync_geometry(quick_panel_view);
  } else {
    quick_feedback_pending = true;
  }
}

static void quick_action_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
  if (quick_panel_controller.gesture_moved()) {
    clear_click_guard();
    return;
  }
  if (!accept_click(event) || screen == nullptr) return;
  const auto* action = static_cast<const quick_action*>(lv_event_get_user_data(event));
  if (action == nullptr) return;

  if (*action == quick_action::SCREENSHOT) {
    // Close before capturing, and draw the closed frame now: this loop's refresh
    // may already have run, and the capture follows this loop's present.
    close_quick_menu();
    lv_refr_now(nullptr);
    screen_actions.request_screenshot();
    return;
  }

  if (*action == quick_action::SCREEN_OFF) {
    // Defer blanking until the touch frame is presented.
    close_quick_menu();
    screen_actions.request_screen_off();
    return;
  }

  // Both report to the console.
  if (screen->is_recording())
    screen->stop_recording();
  else
    screen->start_recording();
  refresh_recording_ui();
}

static void quick_brightness_event_cb(lv_event_t* event) {
  auto* binding = static_cast<hardware_slider_binding*>(lv_event_get_user_data(event));
  if (binding == nullptr || binding->visual.object == nullptr || hardware == nullptr) return;

  const lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_VALUE_CHANGED) {
    const int value = gui2_components::get_value(&binding->visual);
    if (!hardware->set_brightness_percent(value)) {
      set_quick_feedback(strings().hardware_error);
      return;
    }
    quick_brightness_dirty = true;
    hardware_settings_pending_save = true;
    if (binding->value_label != nullptr) lv_label_set_text_fmt(binding->value_label, "%d%%", value);
    gui2_components::refresh_slider(&binding->visual);
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    gui2_components::refresh_slider(&binding->visual);
    if (!quick_brightness_dirty || settings == nullptr) return;
    if (!settings->flush()) {
      set_quick_feedback(strings().hardware_error);
      return;
    }
    quick_brightness_dirty = false;
    hardware_settings_pending_save = false;
  }
}

static void sync_quick_brightness(void) {
  if (hardware == nullptr || !hardware->has_brightness() ||
      quick_brightness_binding.visual.object == nullptr)
    return;

  const int value = hardware->brightness_percent();
  gui2_components::set_value(&quick_brightness_binding.visual, value);
  if (quick_brightness_binding.value_label != nullptr)
    lv_label_set_text_fmt(quick_brightness_binding.value_label, "%d%%", value);
  gui2_components::refresh_slider(&quick_brightness_binding.visual);
}

static void refresh_recording_ui(void) {
  if (screen == nullptr) return;
  const bool recording = screen->is_recording();
  if (status_view.recording_indicator != nullptr) {
    lv_label_set_text(status_view.recording_indicator, strings().recording_indicator);
    if (recording)
      lv_obj_set_hidden(status_view.recording_indicator, false);
    else
      lv_obj_set_hidden(status_view.recording_indicator, true);
  }
  if (quick_record_label != nullptr) {
    lv_label_set_text(quick_record_label,
                      recording ? strings().stop_recording : strings().start_recording);
    lv_obj_set_style_text_color(quick_record_label,
                               recording ? ui.on_accent : ui.secondary_text, LV_PART_MAIN);
  }
  if (quick_record_button != nullptr) {
    lv_obj_set_style_bg_color(quick_record_button, recording ? ui.danger : ui.background,
                              LV_PART_MAIN);
    lv_obj_set_style_bg_color(quick_record_button,
                              gui2_core::tinted(recording ? ui.danger : ui.background, 18),
                              LV_STATE_PRESSED);
  }
  gui2_shell::layout_status_bar(status_view, ui);
}

static void refresh_quick_panel_on_open(void) {
  gui2_shell::set_quick_panel_feedback_visible(&quick_panel_view, quick_feedback_pending);
  quick_feedback_pending = false;
  quick_panel_controller.sync_geometry(quick_panel_view);
  refresh_recording_ui();
  sync_quick_brightness();
}

static bool quick_menu_input_active(void) {
  return quick_panel_controller.input_active();
}

static void queue_wheel_scroll(int amount) {
  wheel_scroll_controller.queue(amount, main_content, quick_menu_input_active());
}

static void advance_wheel_scroll(uint64_t now_ms) {
  wheel_scroll_controller.advance(now_ms, main_content, quick_menu_input_active());
}

static void close_quick_menu(void) {
  quick_panel_controller.close();
}

static void open_quick_menu(void) {
  quick_panel_controller.open();
}

static void begin_quick_drag(lv_event_t* event, bool from_dismiss) {
  quick_panel_controller.begin_drag(event, from_dismiss);
}

static void update_quick_drag(lv_event_t* event) {
  quick_panel_controller.update_drag(event);
}

static void finish_quick_drag(void) {
  quick_panel_controller.finish_drag();
}

static void status_gesture_event_cb(lv_event_t* event) {
  const lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_PRESSED) {
    begin_quick_drag(event, false);
  } else if (code == LV_EVENT_PRESSING) {
    update_quick_drag(event);
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    if (quick_panel_controller.gesture_tracking()) finish_quick_drag();
  }
}

static void quick_dismiss_event_cb(lv_event_t* event) {
  const lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_PRESSED) {
    begin_quick_drag(event, true);
  } else if (code == LV_EVENT_PRESSING) {
    update_quick_drag(event);
  } else if (code == LV_EVENT_CLICKED) {
    const bool moved = quick_panel_controller.gesture_moved();
    // Consume the click guard state, but never close or vibrate for an outside tap.
    clear_click_guard();
    if (!moved) quick_panel_controller.stop_tracking();
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    if (quick_panel_controller.gesture_tracking()) finish_quick_drag();
  }
}

static void quick_panel_gesture_event_cb(lv_event_t* event) {
  const lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_PRESSED) {
    begin_quick_drag(event, false);
  } else if (code == LV_EVENT_PRESSING) {
    update_quick_drag(event);
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    if (quick_panel_controller.gesture_tracking()) finish_quick_drag();
  }
}

static void create_quick_menu(void) {
  quick_brightness_binding = { nullptr, gui2_backend::haptic_channel::BUTTON, true, false };
  quick_brightness_dirty = false;

  gui2_shell::quick_action_item entries[3];
  int action_count = 0;
  entries[action_count++] = { &kGui2IconScrShot, strings().screenshot, &screenshot_action };
  if (screen != nullptr && screen->has_screen_off())
    entries[action_count++] = { &kGui2IconLock, strings().screen_off, &screen_off_action };
  entries[action_count++] = { &kGui2IconScrRecord, strings().start_recording, &recording_action };

  gui2_shell::quick_panel_options options;
  options.metrics = &ui;
  options.title = strings().quick_menu_title;
  options.brightness_available = hardware != nullptr && hardware->has_brightness();
  options.brightness_label = strings().brightness_label;
  options.brightness_value = options.brightness_available ? hardware->brightness_percent() : 0;
  options.brightness_visual = &quick_brightness_binding.visual;
  options.brightness_value_label = &quick_brightness_binding.value_label;
  options.brightness_user_data = &quick_brightness_binding;
  options.actions = entries;
  options.action_count = action_count;
  options.recording_action_user_data = &recording_action;
  options.dismiss_event_callback = quick_dismiss_event_cb;
  options.panel_gesture_callback = quick_panel_gesture_event_cb;
  options.brightness_event_callback = quick_brightness_event_cb;
  options.brightness_state_callback = hardware_slider_state_event_cb;
  options.action_event_callback = quick_action_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  quick_panel_view = gui2_shell::create_quick_panel(options);
  quick_record_button = quick_panel_view.recording_button;
  quick_record_label = quick_panel_view.recording_label;
  quick_feedback = quick_panel_view.feedback;
  screen_feedback.attach(quick_panel_view.screenshot_flash);
  quick_panel_controller.initialize(ui, quick_panel_view, pointer_indev,
                                    refresh_quick_panel_on_open);
  if (options.brightness_available) sync_quick_brightness();
  close_quick_menu();
}

static void flush_hardware_settings() {
  if (!hardware_settings_pending_save || settings == nullptr) return;
  if (settings->flush()) {
    hardware_settings_dirty = false;
    quick_brightness_dirty = false;
    hardware_settings_pending_save = false;
  } else {
    set_quick_feedback(strings().hardware_error);
  }
}

static gui2_shell::page_scaffold_result create_page_scaffold(
    page_kind page, bool is_home, const char* title,
                                 const char* summary, int bottom_reserved = 0,
                                 page_transition transition = page_transition::NONE) {
  page_sequence++;
  flush_hardware_settings();
#if LV_USE_GESTURE_RECOGNITION
  if (pointer_indev != nullptr) {
    const bool terminal_page = page == page_kind::CONSOLE && page_state.console_tab == 1;
    // Terminal has no rotation action. Its recognizer must not claim a pinch
    // when real fingers turn slightly; LVGL otherwise starts it at zero.
    lv_indev_set_rotation_rad_threshold(pointer_indev, terminal_page ? 6.3f :
                                       LV_INDEV_DEF_GESTURE_ROTATION_THRESHOLD / 1000.0f);
    lv_indev_set_pinch_up_threshold(pointer_indev, terminal_page ? 1.05f :
                                   LV_INDEV_DEF_GESTURE_PINCH_UP_THRESHOLD / 100.0f);
    lv_indev_set_pinch_down_threshold(pointer_indev, terminal_page ? 0.95f :
                                     LV_INDEV_DEF_GESTURE_PINCH_DOWN_THRESHOLD / 100.0f);
  }
#endif
  close_quick_menu();
  mount_view = {};
  for (size_t i = 0; i < gui2_i18n::kLanguageCount; ++i) {
    language_option_cards[i] = nullptr;
    language_check_labels[i] = nullptr;
  }
  page_state.console = {};
  page_state.console_consumed = 0;
  page_state.wipe_progress = {};
  page_state.wipe_console_consumed = 0;
  // Every progress view has to be forgotten here: the loop keeps polling any
  // whose body is still set, and that body belongs to the page just deleted.
  page_state.backup_progress = {};
  page_state.backup_console_consumed = 0;
  page_state.decrypt_progress = {};
  gui2_pages::console_window_reset(&page_state.decrypt_console);
  page_state.decrypt_console_armed = false;
  page_state.format_data_input = nullptr;
  page_state.format_data_track = nullptr;
  page_state.format_data_confirm.detach();
  page_state.decrypt_pattern.detach();
  page_state.backup_tabs.detach();
  page_state.backup_confirm.detach();
  page_state.backup_view = {};
  page_state.decrypt_input = nullptr;
  page_state.decrypt_keyboard = nullptr;
  // These live on the top layer so they can cover the navigation, which also
  // means deleting the page leaves them behind. dismiss() takes the objects
  // with it; detach() only forgets the pointers.
  page_state.decrypt_keyboard_widget.dismiss();
  page_state.decrypt_keyboard_closing_ms = 0;
  page_state.format_data_keyboard_widget.dismiss();
  page_state.backup_keyboard_widget.dismiss();
  page_state.restore_keyboard_widget.dismiss();
  page_state.terminal_keyboard_widget.dismiss();
  page_state.network_storage_view.detach();
  page_state.file_input_keyboard.dismiss();
  page_state.file_input = nullptr;
  page_state.file_input_submit = nullptr;
  page_state.file_input_error = nullptr;
  page_state.file_create_button = nullptr;
  page_state.file_clipboard_footer = nullptr;
  page_state.search_keyboard.dismiss();
  close_open_sort_menu(false);
  file_manager_toolbar = {};
  install_toolbar = {};
  page_state.install_confirm.detach();
  page_state.install_progress = {};
  gui2_pages::console_window_reset(&page_state.install_console);
  page_state.install_console_armed = false;
  page_state.terminal_view = {};
  page_state.restore_tabs.detach();
  page_state.restore_confirm.detach();
  page_state.restore_view = {};
  page_state.restore_progress = {};
  page_state.restore_console_consumed = 0;
  page_state.sideload_confirm.detach();
  page_state.sideload_progress = {};
  page_state.system_ro_confirm.detach();
  page_state.fastbootd_tabs.detach();
  page_state.fastbootd_console = {};
  page_state.change_fs_confirm.detach();
  page_state.tool_confirm.detach();
  page_state.tool_progress = {};
  page_state.tool_console_consumed = 0;
  page_state.tool_input_keyboard.dismiss();
  page_state.tool_input = nullptr;
  page_state.decrypt_status = nullptr;
  // dismiss() above already deleted this root.
  page_state.format_data_keyboard = nullptr;
  page_state.wipe_confirm.detach();
  page_state.kernel_log_card = nullptr;
  page_state.logcat_card = nullptr;
  home_page_active = is_home;
  home_navigation_active = true;
  const bool keeps_navigation = page_keeps_navigation(page);
  if (navigation_view.root != nullptr) {
    if (keeps_navigation)
      lv_obj_set_hidden(navigation_view.root, false);
    else
      lv_obj_set_hidden(navigation_view.root, true);
  }
  // A page that keeps the navigation has to clear it, whether or not it asked
  // for room of its own.
  const int reserved = keeps_navigation && !page_fills_viewport(page)
                           ? std::max(bottom_reserved, gui2_core::navigation_safe_area())
                           : bottom_reserved;
  const auto scaffold =
      page_host.build(title, summary, reserved, transition, !page_is_progress(page));
  if (is_home && scaffold.heading != nullptr) {
    lv_obj_t* version = lv_label_create(scaffold.heading);
    lv_label_set_text(version, gui2_shell::version_text());
    lv_label_set_long_mode(version, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_color(version, ui.secondary_text, LV_PART_MAIN);
    lv_obj_set_style_text_font(version, ui.status_font, LV_PART_MAIN);
    lv_obj_set_style_text_align(version, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_point_t size;
    lv_text_get_size(&size, gui2_shell::version_text(), ui.status_font,
                     lv_obj_get_style_text_letter_space(version, LV_PART_MAIN),
                     lv_obj_get_style_text_line_space(version, LV_PART_MAIN),
                     LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int box_width = size.x + gui2_core::ui_px(24);
    // Share the title's baseline even when its font size changes with the display.
    const int title_baseline = gui2_core::ui_px(2) + ui.brand_font->line_height -
                               ui.brand_font->base_line;
    const int version_top = title_baseline - ui.status_font->line_height +
                            ui.status_font->base_line;
    lv_obj_set_size(version, box_width, size.y);
    lv_obj_set_pos(version,
                    std::max(0, ui.content_width - gui2_core::ui_px(10) - box_width -
                                    gui2_core::ui_px(4)),
                    version_top);
  }
  main_content = scaffold.content;
  page_summary = scaffold.summary;
  page_layer = page_host.current_page();
  return scaffold;
}

static void show_reboot_page(page_transition transition) {
  const bool no_os = page_state.reboot.target_selected && reboot != nullptr && !fastboot_mode &&
                     !reboot->os_installed();
  const int bottom_reserved =
      page_state.reboot.target_selected
          ? ui.nav_height + gui2_pages::reboot_track_height() + ui.cards_top_gap * 2 +
                (no_os ? gui2_core::ui_px(240) : 0)
          : 0;
  create_page_scaffold(page_kind::REBOOT, false, strings().reboot_title, "",
                       bottom_reserved, transition);

  gui2_backend::reboot_capabilities capabilities;
  if (reboot != nullptr) capabilities = reboot->capabilities();

  size_t option_count = 0;
  auto add_option = [&](gui2_backend::reboot_target target, const char* label, bool available) {
    if (!available || option_count >= std::size(page_state.reboot.options)) return;
    page_state.reboot.options[option_count++] = { target, label };
  };
  add_option(gui2_backend::reboot_target::SYSTEM, strings().reboot_system, capabilities.system);
  add_option(gui2_backend::reboot_target::RECOVERY, strings().reboot_recovery,
             capabilities.recovery);
  add_option(gui2_backend::reboot_target::FASTBOOT, strings().reboot_fastboot,
             capabilities.fastboot);
  add_option(gui2_backend::reboot_target::BOOTLOADER, strings().reboot_bootloader,
             capabilities.bootloader);
  add_option(gui2_backend::reboot_target::DOWNLOAD, strings().reboot_download,
             capabilities.download);
  add_option(gui2_backend::reboot_target::EDL, strings().reboot_edl, capabilities.edl);
  // Powering off last: it is the one row that does not come back.
  add_option(gui2_backend::reboot_target::POWER_OFF, strings().reboot_power_off,
             capabilities.power_off);

  const std::string active_slot = reboot == nullptr ? std::string() : reboot->active_slot();
  // The slot cards show the pick; the label above them keeps the slot in use.
  const std::string shown_slot =
      page_state.reboot.slot_pending
          ? (page_state.reboot.pending_slot == gui2_backend::boot_slot::A ? "A" : "B")
          : active_slot;
  const std::string current_slot_text = std::string(strings().current_boot_slot) + ": " +
                                        (active_slot.empty() ? std::string("-") : active_slot);
  gui2_pages::reboot_page_options options;
  options.content = main_content;
  options.page_layer = page_layer;
  options.metrics = &ui;
  options.strings = &strings();
  options.options = page_state.reboot.options;
  options.option_count = option_count;
  options.target_selected = page_state.reboot.target_selected;
  options.selected_target = page_state.reboot.selected_target;
  options.error_text = page_state.reboot.has_error ? strings().reboot_failed : nullptr;
  options.warning_text = no_os ? strings().no_os_warning : nullptr;
  // Legacy's fastboot reboot page has no slot choice.
  options.has_boot_slots = capabilities.boot_slots && !fastboot_mode && !active_slot.empty();
  options.current_slot_text = current_slot_text.c_str();
  options.active_slot = &shown_slot;
  options.slots = page_state.reboot.slots;
  options.slot_count = std::size(page_state.reboot.slots);
  options.option_event_callback = reboot_option_event_cb;
  options.slot_event_callback = reboot_slot_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  options.confirmation_slider = &page_state.reboot.confirmation_slider;
  options.confirmation_callback = reboot_confirmation_complete;
  options.confirmation_user_data = &page_state.reboot;
  gui2_pages::build_reboot_page(options);
}

static void open_wipe_encryption(void);

static void settings_option_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* target = static_cast<const settings_target*>(lv_event_get_user_data(event));
  if (target == nullptr) return;
  if (*target == settings_target::LANGUAGE)
    navigate_to(page_kind::LANGUAGE);
  else if (*target == settings_target::APPEARANCE)
    navigate_to(page_kind::APPEARANCE);
  else if (*target == settings_target::TIMEZONE)
    navigate_to(page_kind::TIMEZONE);
  else if (*target == settings_target::BRIGHTNESS)
    navigate_to(page_kind::BRIGHTNESS);
  else if (*target == settings_target::HAPTICS)
    navigate_to(page_kind::HAPTICS);
  else if (*target == settings_target::RECORDING)
    navigate_to(page_kind::RECORDING);
  else if (*target == settings_target::FILE_MANAGER) {
    page_state.install_queue.clear();
    page_state.install_from_file_manager = false;
    page_state.install_repack = false;
    navigate_to(page_kind::FILE_MANAGER);
  } else if (*target == settings_target::NETWORK_STORAGE)
    navigate_to(page_kind::NETWORK_STORAGE);
  else if (*target == settings_target::WIFI)
    navigate_to(page_kind::WIFI);
  else if (*target == settings_target::SIDELOAD)
    navigate_to(page_kind::SIDELOAD);
  else if (*target == settings_target::EXPORT_LOG)
    navigate_to(page_kind::EXPORT_LOG);
  else if (*target == settings_target::CONSOLE_SETTINGS)
    navigate_to(page_kind::CONSOLE_SETTINGS);
  else if (*target == settings_target::GENERAL_SETTINGS)
    navigate_to(page_kind::GENERAL_SETTINGS);
  else if (*target == settings_target::KEYBOARD_SETTINGS)
    navigate_to(page_kind::KEYBOARD_SETTINGS);
  else if (*target == settings_target::ADVANCED_WIPE)
    navigate_to(page_kind::ADVANCED_WIPE);
  else if (*target == settings_target::FORMAT_DATA)
    navigate_to(page_kind::FORMAT_DATA);
  else if (*target == settings_target::WIPE_ENCRYPTION)
    open_wipe_encryption();
  else if (*target == settings_target::INSTALL_RAMDISK ||
           *target == settings_target::INSTALL_KERNEL) {
    // repackselect: the install list, images only, with tw_repack_kernel set.
    if (settings != nullptr)
      settings->set("tw_repack_kernel",
                    *target == settings_target::INSTALL_KERNEL ? "1" : "0");
    page_state.install_repack = true;
    page_state.install_path.clear();
    navigate_to(page_kind::INSTALL);
  } else if (*target == settings_target::TWRP_FOLDER ||
             *target == settings_target::FIX_BOOTLOOP ||
             *target == settings_target::MERGE_SNAPSHOTS ||
             *target == settings_target::DISABLE_AVB2 ||
             *target == settings_target::FIX_CONTEXTS ||
             *target == settings_target::REFLASH_TWRP ||
             *target == settings_target::UNMAP_SUPER)
    open_advanced_tool(*target);
}

static void refresh_language_options(void) {
  for (size_t i = 0; i < gui2_i18n::kLanguageCount; ++i) {
    const bool selected = pending_language == language_values[i];
    gui2_core::set_selected_fill(language_option_cards[i], selected, ui.card_color);
    if (language_check_labels[i] != nullptr)
      lv_label_set_text(language_check_labels[i], selected ? LV_SYMBOL_OK : "");
  }
}

static void show_hardware_error(const char* text) {
  if (hardware_error_label == nullptr) return;
  lv_label_set_text(hardware_error_label, text);
  lv_obj_set_hidden(hardware_error_label, false);
}

static void clear_hardware_error(void) {
  if (hardware_error_label != nullptr) lv_obj_set_hidden(hardware_error_label, true);
}

// The keys sit this far off the bottom edge. Stored as a percentage of the
// screen so the same setting reads the same on any panel.
static constexpr int kKeyboardLiftMax = 12;

static int keyboard_lift_percent(void) {
  if (settings == nullptr) return 0;
  return std::clamp(settings->get_int("tw_gui2_keyboard_lift", 0), 0, kKeyboardLiftMax);
}

static void apply_keyboard_lift(int percent) {
  gui2_components::set_keyboard_lift(ui.height * std::clamp(percent, 0, kKeyboardLiftMax) / 100);
}

static void update_hardware_slider_value(const hardware_slider_binding& binding, int value) {
  if (binding.value_label == nullptr) return;
  if (binding.recording_fps) {
    lv_label_set_text_fmt(binding.value_label, "%d FPS", recording_fps_at(screen, value));
  } else if (binding.brightness) {
    lv_label_set_text_fmt(binding.value_label, "%d%%", value);
  } else if (binding.screen_timeout) {
    const int seconds = gui2_pages::screen_timeout_at(value);
    if (seconds <= 0)
      lv_label_set_text(binding.value_label, strings().screen_timeout_never);
    else if (seconds % 60 == 0)
      lv_label_set_text_fmt(binding.value_label, "%d min", seconds / 60);
    else
      lv_label_set_text_fmt(binding.value_label, "%d s", seconds);
  } else if (binding.console_font) {
    lv_label_set_text(binding.value_label, strings().console_font_steps[std::clamp(value, 0, 2)]);
  } else if (binding.keyboard_lift) {
    lv_label_set_text_fmt(binding.value_label, "%d%%", value);
  } else {
    lv_label_set_text_fmt(binding.value_label, "%d ms", value);
  }
}

static void hardware_slider_state_event_cb(lv_event_t* event) {
  auto* binding = static_cast<hardware_slider_binding*>(lv_event_get_user_data(event));
  if (binding != nullptr) gui2_components::refresh_slider(&binding->visual);
}

static void hardware_slider_event_cb(lv_event_t* event) {
  auto* binding = static_cast<hardware_slider_binding*>(lv_event_get_user_data(event));
  lv_obj_t* slider = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (binding == nullptr || slider == nullptr ||
      (hardware == nullptr && !binding->recording_fps && !binding->screen_timeout &&
       !binding->console_font && !binding->keyboard_lift))
    return;

  const lv_event_code_t code = lv_event_get_code(event);
  if (code == LV_EVENT_VALUE_CHANGED) {
    const int value = gui2_components::get_value(&binding->visual);
    bool applied = false;
    if (binding->recording_fps) {
      applied = screen != nullptr && screen->set_recording_fps(recording_fps_at(screen, value));
    } else if (binding->screen_timeout) {
      page_state.screen_timeout_index = std::clamp(value, 0, gui2_pages::screen_timeout_count - 1);
      applied = settings != nullptr &&
                settings->set_persistent(
                    "tw_screen_timeout_secs",
                    std::to_string(gui2_pages::screen_timeout_at(page_state.screen_timeout_index)));
    } else if (binding->console_font) {
      page_state.console_font_index = std::clamp(value, 0, 2);
      applied = settings != nullptr &&
                settings->set_persistent("tw_gui2_console_font",
                                         std::to_string(page_state.console_font_index));
    } else if (binding->keyboard_lift) {
      const int percent = std::clamp(value, 0, kKeyboardLiftMax);
      apply_keyboard_lift(percent);
      applied = settings != nullptr &&
                settings->set_persistent("tw_gui2_keyboard_lift", std::to_string(percent));
    } else {
      applied = binding->brightness ? hardware->set_brightness_percent(value)
                                    : hardware->set_haptic_duration_ms(binding->channel, value);
    }
    if (!applied) {
      show_hardware_error(strings().hardware_error);
      return;
    }
    hardware_settings_dirty = true;
    hardware_settings_pending_save = true;
    update_hardware_slider_value(*binding, value);
    gui2_components::refresh_slider(&binding->visual);
    clear_hardware_error();
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    gui2_components::refresh_slider(&binding->visual);
    if (!hardware_settings_dirty || settings == nullptr) return;
    if (!settings->flush()) {
      show_hardware_error(strings().hardware_error);
      return;
    }
    hardware_settings_dirty = false;
    hardware_settings_pending_save = false;
  }
}

static gui2_pages::hardware_page_view create_hardware_page(
    const gui2_pages::hardware_slider_spec* sliders, size_t slider_count) {
  gui2_pages::hardware_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.sliders = sliders;
  options.slider_count = slider_count;
  options.value_changed_callback = hardware_slider_event_cb;
  options.pressed_callback = hardware_slider_state_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  const auto view = gui2_pages::build_hardware_page(options);
  hardware_error_label = view.error_label;
  return view;
}

static void show_brightness_page(page_transition transition) {
  hardware_settings_dirty = false;
  brightness_binding = { nullptr, gui2_backend::haptic_channel::BUTTON, true, false, false, false };
  screen_timeout_binding = { nullptr, gui2_backend::haptic_channel::BUTTON, false, false, true,
                             false };
  create_page_scaffold(page_kind::BRIGHTNESS, false, strings().screen_title,
                       "", 0, transition);

  const bool has_brightness = hardware != nullptr && hardware->has_brightness();
  const bool has_timeout = screen != nullptr && screen->has_screen_off();
  gui2_pages::hardware_slider_spec sliders[3];
  size_t slider_count = 0;
  hardware_slider_binding* bindings[3] = {};
  if (has_brightness) {
    bindings[slider_count] = &brightness_binding;
    sliders[slider_count++] = { strings().brightness_label,
                                10,
                                100,
                                hardware->brightness_percent(),
                                &brightness_binding.visual,
                                &brightness_binding.value_label,
                                &brightness_binding };
  }
  if (has_timeout) {
    const int stored = settings == nullptr ? 60 : settings->get_int("tw_screen_timeout_secs", 60);
    page_state.screen_timeout_index = gui2_pages::screen_timeout_index_for(stored);
    bindings[slider_count] = &screen_timeout_binding;
    sliders[slider_count++] = { strings().screen_timeout_label,
                                0,
                                gui2_pages::screen_timeout_count - 1,
                                page_state.screen_timeout_index,
                                &screen_timeout_binding.visual,
                                &screen_timeout_binding.value_label,
                                &screen_timeout_binding };
  }

  const auto page = create_hardware_page(sliders, slider_count);
  for (size_t i = 0; i < slider_count; ++i) {
    update_hardware_slider_value(*bindings[i], gui2_components::get_value(&bindings[i]->visual));
    gui2_components::refresh_slider(&bindings[i]->visual);
  }
  lv_obj_update_layout(page.body);
}

// The legacy General Settings tab, as switches over the same recovery
// variables. Conditions match the theme's, so a row that would do nothing on
// this device never shows up.
static gui2_pages::general_setting general_settings_items[16];
static size_t general_settings_count = 0;
static constexpr int general_settings_indices[16] = { 0, 1, 2,  3,  4,  5,  6,  7,
                                                      8, 9, 10, 11, 12, 13, 14, 15 };

static void rebuild_general_settings_items(void) {
  general_settings_count = 0;
  const auto& text = strings();
  const auto flag = [](const char* key, int fallback) {
    return settings == nullptr ? fallback : settings->get_int(key, fallback);
  };
  const auto add = [&](const char* group, const char* label, const char* key) {
    if (general_settings_count >= std::size(general_settings_items)) return;
    general_settings_items[general_settings_count++] = { group, label, key, flag(key, 0) != 0 };
  };

  add(text.appearance_title, text.swap_navigation, "tw_gui2_swap_navigation");
  add(text.general_group_install, text.general_zip_signature, "tw_signed_zip_verify");
  add(nullptr, text.general_skip_digest_zip, "tw_skip_digest_check_zip");
  add(nullptr, text.general_install_reboot, "tw_install_reboot");
  add(nullptr, text.general_unmount_system, "tw_unmount_system");
  add(nullptr, text.general_disable_avb2, "tw_auto_disable_avb2");
  if (flag("tw_has_boot_slots", 0) != 0 && flag("tw_no_flash_current_twrp", 0) == 0 &&
      flag("tw_is_vendor_boot_header_v3", 0) == 0)
    add(nullptr, text.general_reflash_twrp, "tw_auto_reflashtwrp");

  add(text.general_group_wipe_backup, text.general_rm_rf, "tw_rm_rf");
  add(nullptr, text.general_disable_free_space, "tw_disable_free_space");
  add(nullptr, text.general_skip_digest_generate, "tw_skip_digest_generate");
  add(nullptr, text.general_verify_digest, "tw_skip_digest_check");
  if (flag("tw_no_sha2", 0) == 0) add(nullptr, text.general_use_sha2, "tw_use_sha2");
}

static void general_setting_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (index == nullptr || toggle == nullptr || settings == nullptr) return;
  if (*index < 0 || static_cast<size_t>(*index) >= general_settings_count) return;

  gui2_pages::general_setting& item = general_settings_items[*index];
  const bool wanted = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  // The row keeps its old state unless the value actually reached the disk.
  if (!settings->set_persistent(item.key, wanted ? "1" : "0") || !settings->flush()) {
    settings->set_persistent(item.key, item.value ? "1" : "0");
    if (wanted)
      lv_obj_remove_state(toggle, LV_STATE_CHECKED);
    else
      lv_obj_add_state(toggle, LV_STATE_CHECKED);
    return;
  }
  item.value = wanted;
  if (strcmp(item.key, "tw_gui2_swap_navigation") == 0)
    gui2_shell::set_bottom_navigation_swapped(navigation_view, ui, wanted);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void restore_defaults_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || settings == nullptr)
    return;
  if (!settings->restore_defaults()) return;
  gui2_shell::set_bottom_navigation_swapped(
      navigation_view, ui, settings->get_int("tw_gui2_swap_navigation", 0) != 0);
  gui2_components::set_keyboard_keep_navigation(
      settings->get_int("tw_gui2_keyboard_keep_navigation", 0) != 0);
  apply_keyboard_lift(keyboard_lift_percent());
  // tw_language went back to its default as well.
  current_language = language_from_code(settings->get_string("tw_language", "en"));
  pending_language = current_language;
  if (console != nullptr) console->retranslate(language_code(current_language));
  status_controller.refresh();
  navigate_to(page_kind::GENERAL_SETTINGS, nullptr, page_transition::REPLACE);
}

static void show_general_settings_page(page_transition transition) {
  const int button_height = single_line_card_height();
  const int bottom_reserved = ui.nav_height + button_height + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::GENERAL_SETTINGS, false, strings().general_settings_title,
                       "", bottom_reserved, transition);

  rebuild_general_settings_items();

  gui2_pages::general_settings_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.items = general_settings_items;
  options.item_count = general_settings_count;
  options.item_indices = general_settings_indices;
  options.toggle_callback = general_setting_event_cb;
  gui2_pages::build_general_settings_page(options);

  gui2_components::create_apply_button(page_layer, ui, restore_defaults_event_cb,
                                       strings().general_restore_defaults, press_cancel_guard_cb);
}

static void keyboard_navigation_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED || settings == nullptr) return;
  auto* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  const bool previous = gui2_components::keyboard_keep_navigation();
  const bool wanted = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  if (!settings->set_persistent("tw_gui2_keyboard_keep_navigation", wanted ? "1" : "0") ||
      !settings->flush()) {
    settings->set_persistent("tw_gui2_keyboard_keep_navigation", previous ? "1" : "0");
    if (previous) lv_obj_add_state(toggle, LV_STATE_CHECKED);
    else lv_obj_remove_state(toggle, LV_STATE_CHECKED);
    return;
  }
  gui2_components::set_keyboard_keep_navigation(wanted);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void show_keyboard_settings_page(page_transition transition) {
  hardware_settings_dirty = false;
  keyboard_lift_binding = { nullptr, gui2_backend::haptic_channel::BUTTON, false, false, false,
                            false };
  keyboard_lift_binding.keyboard_lift = true;
  create_page_scaffold(page_kind::KEYBOARD_SETTINGS, false, strings().keyboard_settings_title,
                       "", 0, transition);

  gui2_pages::hardware_slider_spec sliders[1];
  sliders[0] = { strings().keyboard_lift_label,
                 0,
                 kKeyboardLiftMax,
                 keyboard_lift_percent(),
                 &keyboard_lift_binding.visual,
                 &keyboard_lift_binding.value_label,
                 &keyboard_lift_binding };

  const auto page = create_hardware_page(sliders, 1);
  update_hardware_slider_value(keyboard_lift_binding,
                               gui2_components::get_value(&keyboard_lift_binding.visual));
  gui2_components::refresh_slider(&keyboard_lift_binding.visual);
  gui2_components::create_switch_row(
      page.body, ui, strings().keyboard_keep_navigation,
      gui2_components::keyboard_keep_navigation(), keyboard_navigation_event_cb, nullptr);
  lv_obj_update_layout(page.body);
}


// The file manager keeps its own path rather than a page stack: every level is
// the same page with a different directory, and the trail at the top is how the
// user moves between them.
static std::vector<gui2_backend::file_entry> file_manager_entries;
static std::vector<std::string> file_manager_crumbs;
static std::vector<std::string> file_manager_crumb_labels;
static std::string file_manager_otg_snapshot;
static uint64_t file_manager_otg_poll_ms;
static const char* file_manager_crumb_text[16];

static std::string file_manager_join(const std::string& directory, const std::string& name) {
  if (directory.empty() || directory == "/") return "/" + name;
  return directory + "/" + name;
}

static void change_file_manager_folder(const std::string& path, int direction);

static void file_manager_crumb_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || *index < 0 ||
      static_cast<size_t>(*index) >= file_manager_crumbs.size())
    return;

  std::string path;
  for (int i = 1; i <= *index; ++i) path += "/" + file_manager_crumbs[i];
  change_file_manager_folder(path.empty() ? "/" : path, -1);
}

static const gui2_backend::file_entry* file_manager_event_entry(lv_event_t* event) {
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || *index < 0 ||
      static_cast<size_t>(*index) >= file_manager_entries.size())
    return nullptr;
  return &file_manager_entries[*index];
}

static void open_file_actions(const gui2_backend::file_entry& entry) {
  page_state.file_selection = file_manager_join(page_state.file_manager_path, entry.name);
  page_state.file_selection_is_folder = entry.directory;
  page_state.file_selection_mode = entry.mode;
  page_state.file_selection_size = entry.size;
  navigate_to(page_kind::FILE_ACTIONS);
}

static bool flash_from_file_manager(const gui2_backend::file_entry& entry);

// A tap opens a folder and takes a zip or an image straight to the flash
// confirmation; anything else, and a hold on any row, opens its actions.
static void file_manager_entry_cb(lv_event_t* event) {
  const lv_event_code_t code = lv_event_get_code(event);
  if ((code != LV_EVENT_SHORT_CLICKED && code != LV_EVENT_CLICKED) || !accept_click(event)) return;
  const auto* entry = file_manager_event_entry(event);
  if (entry == nullptr) return;
  if (entry->directory) {
    change_file_manager_folder(file_manager_join(page_state.file_manager_path, entry->name), 1);
    return;
  }
  if (flash_from_file_manager(*entry)) return;
  open_file_actions(*entry);
}

static void file_manager_entry_long_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_LONG_PRESSED || !accept_click(event)) return;
  const auto* entry = file_manager_event_entry(event);
  if (entry == nullptr) return;
  open_file_actions(*entry);
}


// The legacy options page, as cards. Copy and move are two steps there as
// well: pick the file, then walk to the destination and paste.
enum class file_action {
  EDIT,
  OPEN_TERMINAL,
  COPY,
  MOVE,
  CHMOD_755,
  CHMOD,
  RENAME,
  DELETE,
};

static constexpr file_action file_action_terminal = file_action::OPEN_TERMINAL;
static constexpr file_action file_action_edit = file_action::EDIT;
static constexpr file_action file_action_copy = file_action::COPY;
static constexpr file_action file_action_move = file_action::MOVE;
static constexpr file_action file_action_chmod755 = file_action::CHMOD_755;
static constexpr file_action file_action_chmod = file_action::CHMOD;
static constexpr file_action file_action_rename = file_action::RENAME;
static constexpr file_action file_action_delete = file_action::DELETE;

// filemanageraction: cmd "%tw_filemanager_command% "%tw_filename1%"", and
// with tw_include_text3 the destination after it. filemanagerconfirm asks
// first, and action_complete goes back to the list.
static void open_file_command(const char* label, const std::string& command,
                              const std::string& filename, const std::string* text3,
                              bool danger) {
  if (ftpfs::is_path(filename) ||
      (text3 != nullptr && (text3->find(ftpfs::legacy_mountpoint) != std::string::npos ||
                            text3->find(ftpfs::mountpoint) != std::string::npos))) {
    navigate_to(page_kind::NETWORK_STORAGE);
    return;
  }
  std::string line = command + " \"" + filename + "\"";
  if (text3 != nullptr) line += " \"" + *text3 + "\"";
  tool_request request;
  request.job = gui2_backend::tool_job::COMMAND;
  request.value = line;
  request.title = label;
  request.summary = filename;
  request.text = text3 == nullptr ? filename : filename + "\n\xE2\x86\x92 " + *text3;
  request.tone = danger ? gui2_pages::confirm_tone::DANGER : gui2_pages::confirm_tone::INFO;
  request.swipe = danger ? strings().fm_delete_confirm : strings().swipe_confirm;
  request.running = strings().fm_running;
  request.done = strings().fm_complete;
  request.back = { page_router.current() };
  request.after = { page_kind::FILE_MANAGER };
  open_tool_confirm(request);
}

// GUIAction::changeterminal
static void change_terminal(const std::string& arg) {
  if (terminal == nullptr || arg.empty()) return;
  if (settings != nullptr) settings->set("tw_terminal_location", arg);
  if (terminal->running()) {
    terminal->send_line("cd " + arg);
  } else if (chdir(arg.c_str()) != 0) {
    return;
  }
  terminal->start();
  page_state.console_tab = 1;
  navigate_to(page_kind::CONSOLE);
}

static void file_action_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* action = static_cast<const file_action*>(lv_event_get_user_data(event));
  if (action == nullptr || file_manager == nullptr) return;

  const std::string& target = page_state.file_selection;
  if (ftpfs::is_path(target)) {
    navigate_to(page_kind::NETWORK_STORAGE);
    return;
  }
  switch (*action) {
    case file_action::EDIT:
      // editfile: nano "<file>" typed into the terminal.
      if (terminal == nullptr || !terminal->start()) return;
      terminal->send_line("nano \"" + target + "\"");
      page_state.console_tab = 1;
      navigate_to(page_kind::CONSOLE);
      return;
    case file_action::OPEN_TERMINAL:
      change_terminal(target);
      return;
    case file_action::COPY:
    case file_action::MOVE:
      page_state.file_clipboard = target;
      page_state.file_clipboard_is_folder = page_state.file_selection_is_folder;
      page_state.file_clipboard_move = *action == file_action::MOVE;
      navigate_to(page_kind::FILE_MANAGER, nullptr, page_transition::POP);
      return;
    case file_action::CHMOD_755:
      open_file_command(strings().fm_chmod755, "chmod 755", target, nullptr, false);
      return;
    case file_action::CHMOD:
      page_state.file_input_kind = gui2_pages::page_state::file_input_mode::chmod;
      navigate_to(page_kind::FILE_INPUT);
      return;
    case file_action::RENAME:
      page_state.file_input_kind = gui2_pages::page_state::file_input_mode::rename;
      navigate_to(page_kind::FILE_INPUT);
      return;
    case file_action::DELETE:
      open_file_command(strings().fm_delete, "rm -rf", target, nullptr, true);
      return;
  }
}


static void sync_folder_input(lv_event_t*) {
  const bool empty = lv_textarea_get_text(page_state.file_input)[0] == '\0';
  if (empty)
    lv_obj_add_state(page_state.file_input_submit, LV_STATE_DISABLED);
  else
    lv_obj_remove_state(page_state.file_input_submit, LV_STATE_DISABLED);
  if (!lv_obj_is_hidden(page_state.file_input_error)) {
    lv_obj_add_flag(page_state.file_input_error, LV_OBJ_FLAG_HIDDEN);
    page_host.settle();
  }
}

static void create_folder(const std::string& name) {
  if (file_manager == nullptr || name.empty()) return;
  using result = gui2_backend::create_folder_result;
  const char* error = strings().fm_failed;
  switch (file_manager->create_folder(page_state.file_manager_path, name)) {
    case result::success:
      page_state.file_search.clear();
      navigate_to(page_kind::FILE_MANAGER, nullptr, page_transition::POP);
      return;
    case result::invalid_name:
      error = strings().fm_invalid_folder_name;
      break;
    case result::exists:
      error = strings().folder_exists;
      break;
    case result::failed:
      break;
  }
  lv_label_set_text(page_state.file_input_error, error);
  lv_obj_remove_flag(page_state.file_input_error, LV_OBJ_FLAG_HIDDEN);
  page_host.settle();
  gui2_pages::reveal_file_input_error(main_content, page_state.file_input_error,
                                     page_state.file_input_keyboard.root(), ui.card_gap);
}

// The keyboard's Enter key and the Create button submit the same input.
static void file_input_accept_cb(void*) {
  if (page_state.file_input == nullptr) return;
  const char* text = lv_textarea_get_text(page_state.file_input);
  const std::string value = text == nullptr ? std::string() : text;
  const std::string& target = page_state.file_selection;

  using mode = gui2_pages::page_state::file_input_mode;
  if (page_state.file_input_kind == mode::create_folder) {
    create_folder(value);
    return;
  }
  if (page_state.file_input_kind == mode::chmod) {
    if (value.size() < 3 || value.size() > 4 ||
        value.find_first_not_of("0123456789") != std::string::npos)
      return;
    open_file_command(strings().fm_chmod, "chmod " + value, target, nullptr, false);
    return;
  }
  if (value.empty() || value.size() > 128) return;
  if (page_state.file_selection_is_folder) {
    open_file_command(strings().fm_rename,
                      "cd \"" + target + "\" && cd .. && mv", target, &value, false);
  } else {
    const std::string text3 = "\"" + page_state.file_manager_path + "/" + value + "\"";
    open_file_command(strings().fm_rename, "mv", target, &text3, false);
  }
}

static void file_submit_cb(lv_event_t* event) {
  if (accept_click(event)) file_input_accept_cb(nullptr);
}

static void show_file_input_page(page_transition transition) {
  using mode = gui2_pages::page_state::file_input_mode;
  const bool creating = page_state.file_input_kind == mode::create_folder;
  const bool numeric = page_state.file_input_kind == mode::chmod;
  const auto scaffold = create_page_scaffold(page_kind::FILE_INPUT, false,
                       creating ? strings().fm_create_folder :
                           numeric ? strings().fm_chmod : strings().fm_rename,
                       creating ? page_state.file_manager_path.c_str() :
                                  page_state.file_selection.c_str(),
                       gui2_pages::file_input_bottom_reserved(ui, numeric), transition);

  // Rename starts from the current name, chmod from the current bits, so the
  // common case is a small edit rather than typing it all out.
  std::string initial = page_state.file_selection_mode;
  if (!numeric) {
    const size_t slash = page_state.file_selection.find_last_of('/');
    initial = slash == std::string::npos ? page_state.file_selection
                                         : page_state.file_selection.substr(slash + 1);
  }

  gui2_pages::file_input_page_options options;
  options.content = main_content;
  options.overlay_layer = lv_layer_top();
  options.metrics = &ui;
  options.strings = &strings();
  options.hint = creating ? strings().fm_folder_name :
                 numeric ? strings().fm_new_mode : strings().fm_new_name;
  options.initial_text = creating ? nullptr : initial.c_str();
  if (creating) {
    options.submit_title = strings().fm_create;
    options.submit_callback = file_submit_cb;
    options.press_guard_callback = press_cancel_guard_cb;
    if (page_summary != nullptr) {
      lv_obj_set_width(page_summary, ui.content_width - ui_px(10));
      lv_label_set_long_mode(page_summary, LV_LABEL_LONG_CLIP);
    }
  }
  options.numeric = numeric;
  options.keyboard = &page_state.file_input_keyboard;
  options.accept_callback = file_input_accept_cb;
  options.key_callback = keyboard_feedback_cb;
  const auto view = gui2_pages::build_file_input_page(options);
  page_state.file_input = view.input;
  if (creating) {
    page_state.file_input_submit = view.submit;
    page_state.file_input_error = view.error;
    lv_obj_add_event_cb(view.input, sync_folder_input, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_state(view.submit, LV_STATE_DISABLED);
    gui2_pages::fit_file_input_page(scaffold.heading, main_content, view, ui);
  }
}

// ---- WLAN ----------------------------------------------------------------
// The page only draws what the backend reports; the backend runs the same
// wpa_cli steps the legacy wlan* actions do.
static std::vector<gui2_backend::wifi_network> wifi_networks;
static constexpr int wifi_network_indices[32] = { 0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10,
                                                  11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21,
                                                  22, 23, 24, 25, 26, 27, 28, 29, 30, 31 };
static std::string wifi_selected_ssid;
static gui2_backend::wifi_security wifi_selected_security = gui2_backend::wifi_security::OPEN;
static std::string wifi_connected_text;
static bool wifi_last_failed = false;
// Which job the page started, so a status report does not show "Scanning" in
// place of the list the way a scan does.
enum class wifi_job { NONE, SCAN, CONNECT, REPORT };
static wifi_job wifi_running_job = wifi_job::NONE;
static bool wifi_seen_service = false;
static uint64_t wifi_last_poll_ms = 0;
static uint64_t wifi_last_status_ms = 0;
static lv_obj_t* wifi_password_input = nullptr;
static gui2_pages::wifi_page_view wifi_view;
static size_t wifi_log_rendered = 0;

static bool wifi_page_showing(void) {
  return page_router.current() == page_kind::WIFI && wifi_view.log.body != nullptr;
}

static void wifi_refresh_page(void) {
  if (page_router.current() == page_kind::WIFI)
    navigate_to(page_kind::WIFI, nullptr, page_transition::REPLACE);
}

static void wifi_start(wifi_job job, bool started) {
  if (!started) return;
  wifi_running_job = job;
  // A report only adds log lines; nothing else on the page changes.
  if (job == wifi_job::REPORT) return;
  wifi_last_failed = false;
  wifi_refresh_page();
}

static void wifi_service_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED || wifi == nullptr) return;
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  const bool wanted = toggle != nullptr && lv_obj_has_state(toggle, LV_STATE_CHECKED);
  // init takes a moment; the loop redraws once the service state follows.
  if (!wifi->set_service(wanted) && toggle != nullptr) {
    if (wanted)
      lv_obj_remove_state(toggle, LV_STATE_CHECKED);
    else
      lv_obj_add_state(toggle, LV_STATE_CHECKED);
  }
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void wifi_scan_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (wifi != nullptr) wifi_start(wifi_job::SCAN, wifi->start_scan());
}

static void wifi_status_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (wifi != nullptr) wifi_start(wifi_job::REPORT, wifi->start_status());
}

static void wifi_test_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (wifi != nullptr) wifi_start(wifi_job::REPORT, wifi->start_test());
}

static void wifi_network_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (wifi == nullptr || index == nullptr || *index < 0 ||
      static_cast<size_t>(*index) >= wifi_networks.size())
    return;

  const auto& network = wifi_networks[*index];
  wifi_selected_ssid = network.ssid;
  wifi_selected_security = network.security;
  // Legacy skips the password page for an open network.
  if (network.security == gui2_backend::wifi_security::OPEN) {
    wifi_start(wifi_job::CONNECT,
               wifi->start_connect(network.ssid, network.security, std::string()));
    return;
  }
  navigate_to(page_kind::WIFI_PASSWORD);
}

static void wifi_password_accept_cb(void*) {
  if (wifi == nullptr || wifi_password_input == nullptr) return;
  const char* text = lv_textarea_get_text(wifi_password_input);
  const std::string password = text == nullptr ? std::string() : text;
  if (password.empty()) return;
  if (!wifi->start_connect(wifi_selected_ssid, wifi_selected_security, password)) return;
  wifi_running_job = wifi_job::CONNECT;
  wifi_last_failed = false;
  navigate_to(page_kind::WIFI, nullptr, page_transition::POP);
}

// Everything the backend logged since the box last caught up.
static void wifi_append_log(void) {
  if (wifi == nullptr || !wifi_page_showing()) return;
  const size_t count = wifi->log_count();
  if (count == wifi_log_rendered) return;

  std::vector<gui2_backend::console_line> lines;
  for (size_t i = wifi_log_rendered; i < count; ++i) {
    std::string line = wifi->log_line(i);
    // Empty means the backend has already dropped it.
    if (!line.empty()) lines.push_back({ std::move(line), gui2_backend::console_severity::NORMAL });
  }
  wifi_log_rendered = count;
  gui2_pages::append_console_lines(&wifi_view.log, ui, lines);
  gui2_pages::scroll_console_to_end(wifi_view.log);
}

static void show_wifi_page(page_transition transition) {
  create_page_scaffold(page_kind::WIFI, false, strings().wifi_title, "", 0,
                       transition);
  wifi_view = {};
  wifi_log_rendered = 0;
  if (wifi == nullptr) return;

  const auto state = wifi->state();
  const bool busy =
      state == gui2_backend::wifi_state::SCANNING || state == gui2_backend::wifi_state::CONNECTING;
  wifi_seen_service = wifi->service_running();
  wifi_networks = wifi->networks();
  if (wifi_networks.size() > std::size(wifi_network_indices))
    wifi_networks.resize(std::size(wifi_network_indices));

  gui2_pages::wifi_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.log_font = runtime_console_fonts[page_state.console_font_index];
  options.service_running = wifi_seen_service;
  options.service_callback = wifi_service_cb;
  options.networks = wifi_networks.data();
  options.network_count = wifi_networks.size();
  options.network_indices = wifi_network_indices;
  options.network_callback = wifi_network_cb;
  options.connected_ssid = wifi_connected_text.c_str();
  if (busy && wifi_running_job == wifi_job::SCAN)
    options.busy_text = strings().wifi_scanning;
  else if (busy && wifi_running_job == wifi_job::CONNECT)
    options.busy_text = strings().wifi_connecting;
  options.failed_text = wifi_last_failed ? strings().wifi_failed : nullptr;
  options.scan_callback = wifi_scan_cb;
  options.status_callback = wifi_status_cb;
  options.test_callback = wifi_test_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  wifi_view = gui2_pages::build_wifi_page(options);
  wifi_append_log();
}

static void show_wifi_password_page(page_transition transition) {
  create_page_scaffold(page_kind::WIFI_PASSWORD, false, strings().wifi_password_title,
                       wifi_selected_ssid.c_str(),
                       gui2_pages::file_input_bottom_reserved(ui, false), transition);

  // The same field-and-keyboard page rename uses; only the words differ.
  gui2_pages::file_input_page_options options;
  options.content = main_content;
  options.overlay_layer = lv_layer_top();
  options.metrics = &ui;
  options.strings = &strings();
  options.hint = strings().wifi_password_hint;
  options.initial_text = "";
  options.numeric = false;
  options.keyboard = &page_state.file_input_keyboard;
  options.accept_callback = wifi_password_accept_cb;
  options.key_callback = keyboard_feedback_cb;
  const auto view = gui2_pages::build_file_input_page(options);
  wifi_password_input = view.input;
}

// Called from the loop. The log follows the jobs as they report; the page is
// rebuilt only when something it draws changes.
static void poll_wifi(uint64_t now_ms) {
  if (wifi == nullptr || !wifi->available()) return;

  // Cheap: the backend answers from a cache it refreshes in the background.
  if (now_ms - wifi_last_status_ms >= 500) {
    wifi_last_status_ms = now_ms;
    const std::string connected = wifi->connected_ssid();
    if (connected != wifi_connected_text) {
      wifi_connected_text = connected;
      gui2_shell::set_status_bar_wifi(status_view, !wifi_connected_text.empty());
      if (wifi_running_job == wifi_job::NONE) wifi_refresh_page();
    }
    if (page_router.current() == page_kind::WIFI && wifi->service_running() != wifi_seen_service)
      wifi_refresh_page();
  }

  if (now_ms - wifi_last_poll_ms < 200) return;
  wifi_last_poll_ms = now_ms;
  wifi_append_log();

  const auto state = wifi->state();
  if (state != gui2_backend::wifi_state::DONE && state != gui2_backend::wifi_state::FAILED)
    return;

  const wifi_job finished = wifi_running_job;
  wifi->acknowledge();
  wifi_running_job = wifi_job::NONE;
  if (finished == wifi_job::CONNECT) wifi_last_failed = state == gui2_backend::wifi_state::FAILED;
  // A report only adds log lines, which are already on screen.
  if (finished != wifi_job::REPORT) wifi_refresh_page();
}

// ---- Network storage -------------------------------------------------------
static ftpfs::connection network_connection;
static ftpfs::status network_seen;
static bool network_wifi_seen = false;
static void refresh_network_storage() {
  if (!network_storage) return;
  network_seen = network_storage->snapshot();
  network_wifi_seen = network_storage->wifi_enabled();
  page_state.network_storage_view.refresh(network_seen, network_wifi_seen,
                                          page_state.network_request_rejected);
}
static void network_action_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || !network_storage)
    return;
  const auto* selected =
      static_cast<const gui2_pages::network_action*>(lv_event_get_user_data(event));
  if (!selected) return;
  using action = gui2_pages::network_action;
  page_state.network_request_rejected = false;
  switch (*selected) {
    case action::connect:
      page_state.network_storage_view.collect();
      page_state.network_request_rejected = !network_storage->connect(network_connection);
      break;
    case action::wifi:
      if (wifi != nullptr && wifi->available()) navigate_to(page_kind::WIFI);
      return;
    case action::disconnect:
      page_state.network_request_rejected = !network_storage->disconnect();
      break;
    case action::cancel:
      network_storage->cancel();
      break;
    case action::browse:
      if (network_storage->snapshot().state != ftpfs::phase::connected) return;
      page_state.file_manager_path = ftpfs::mountpoint;
      navigate_to(page_kind::FILE_MANAGER);
      return;
  }
  refresh_network_storage();
}
static void show_network_storage_page(page_transition transition) {
  if (!network_storage || !network_storage->available()) {
    navigate_to(page_kind::HOME);
    return;
  }
  create_page_scaffold(page_kind::NETWORK_STORAGE, false, strings().ftp_title, nullptr, 0,
                       transition);
  network_seen = network_storage->snapshot();
  network_wifi_seen = network_storage->wifi_enabled();
  gui2_pages::network_storage_page_options options;
  options.content = main_content;
  options.overlay_layer = lv_layer_top();
  options.metrics = &ui;
  options.strings = &strings();
  options.view = &page_state.network_storage_view;
  options.connection = &network_connection;
  options.status = network_seen;
  options.wifi_enabled = network_wifi_seen;
  options.request_rejected = page_state.network_request_rejected;
  options.callback = network_action_cb;
  options.press_guard = press_cancel_guard_cb;
  options.key_callback = keyboard_feedback_cb;
  gui2_pages::build_network_storage_page(options);
}
static void poll_network_storage() {
  if (!network_storage || page_router.current() != page_kind::NETWORK_STORAGE) return;
  const auto value = network_storage->snapshot();
  if (value.state != network_seen.state || value.error != network_seen.error ||
      network_storage->wifi_enabled() != network_wifi_seen) {
    page_state.network_request_rejected = false;
    refresh_network_storage();
  }
}

// ---- ADB Sideload ----------------------------------------------------------
static void sideload_option_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (toggle == nullptr || index == nullptr) return;
  const bool checked = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  (*index == 0 ? page_state.sideload_wipe_dalvik : page_state.sideload_wipe_cache) = checked;
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void sideload_confirmed(void*) {
  if (sideload == nullptr) return;
  if (!sideload->start(page_state.sideload_wipe_dalvik, page_state.sideload_wipe_cache)) {
    page_state.sideload_confirm.reset();
    return;
  }
  navigate_to(page_kind::SIDELOAD_PROGRESS, nullptr, page_transition::PUSH);
}

static void show_sideload_page(page_transition transition) {
  const int track_height = gui2_pages::wipe_track_height();
  const int bottom_reserved = ui.nav_height + track_height + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::SIDELOAD, false, strings().sideload_title,
                       "", bottom_reserved, transition);

  gui2_pages::sideload_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.wipe_dalvik = page_state.sideload_wipe_dalvik;
  options.wipe_cache = page_state.sideload_wipe_cache;
  options.option_callback = sideload_option_cb;
  gui2_pages::build_sideload_page(options);

  page_state.sideload_confirm.create(page_layer, ui, ui.content_left,
                                     ui.height - ui.status_height - ui.nav_height - track_height -
                                         ui.cards_top_gap,
                                     ui.content_width, track_height, strings().sideload_swipe,
                                     sideload_confirmed, nullptr);
}

static void sideload_cancel_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (sideload != nullptr) sideload->cancel();
  if (page_state.sideload_progress.running_action != nullptr)
    lv_obj_set_hidden(page_state.sideload_progress.running_action, true);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void poll_sideload_console(void) {
  if (console == nullptr || page_state.sideload_progress.console.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  page_state.sideload_console_consumed =
      console->fetch(page_state.sideload_console_consumed, &lines);
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.sideload_progress.console, ui, lines);
  gui2_pages::scroll_console_to_end(page_state.sideload_progress.console);
}

// Waiting for the computer has no number to show; the zip's own progress
// takes over once it reports any.
static void refresh_sideload_progress(void) {
  if (sideload == nullptr) return;
  const auto status = sideload->status();
  gui2_pages::operation_status progress;
  switch (status.state) {
    case gui2_backend::sideload_state::DONE:
      progress.state = gui2_pages::operation_state::DONE;
      break;
    case gui2_backend::sideload_state::FAILED:
    case gui2_backend::sideload_state::CANCELLED:
      progress.state = gui2_pages::operation_state::FAILED;
      break;
    default:
      progress.state = gui2_pages::operation_state::RUNNING;
      progress.total = status.progress > 0 ? 100 : 0;
      progress.done = status.progress;
      break;
  }
  gui2_pages::operation_labels labels;
  labels.running = status.progress > 0 ? strings().installing : strings().sideload_waiting;
  labels.done = strings().sideload_complete;
  labels.failed = status.state == gui2_backend::sideload_state::CANCELLED
                      ? strings().sideload_cancelled
                      : strings().sideload_failed;
  progress.items = {progress.state == gui2_pages::operation_state::RUNNING ? labels.running :
                    progress.state == gui2_pages::operation_state::DONE ? labels.done : labels.failed};
  gui2_pages::update_progress(&page_state.sideload_progress, labels, progress);
}

static void show_sideload_progress_page(page_transition transition) {
  create_page_scaffold(page_kind::SIDELOAD_PROGRESS, false, strings().sideload_title,
                       strings().sideload_usage, gui2_pages::progress_actions_height(ui),
                       transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = strings().sideload_waiting;
  options.task_layout = true;
  options.log_title = strings().console_title;
  options.subtitle = page_summary;
  lv_obj_set_hidden(page_summary, true);
  options.page_layer = page_layer;
  options.left_action = { strings().action_back, progress_back_cb };
  options.right_action = { strings().action_reboot_system, progress_reboot_system_cb };
  options.running_action = { strings().cancel, sideload_cancel_cb };
  options.press_guard_callback = press_cancel_guard_cb;
  page_state.sideload_progress = gui2_pages::build_progress_page(options);
  lv_obj_set_hidden(page_state.sideload_progress.elapsed, true);
  page_state.sideload_console_consumed = 0;
  page_state.sideload_last_poll_ms = 0;
  refresh_sideload_progress();
}

// ---- Fastbootd -------------------------------------------------------------

static void fastbootd_usb_changed(size_t index, void*) {
  if (reboot != nullptr) reboot->set_usb_fastboot(index == 0);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void poll_fastbootd_console(void) {
  if (console == nullptr || page_state.fastbootd_console.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  page_state.fastbootd_console_consumed =
      console->fetch(page_state.fastbootd_console_consumed, &lines);
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.fastbootd_console, ui, lines);
  gui2_pages::scroll_console_to_end(page_state.fastbootd_console);
}

static void show_fastbootd_page(page_transition transition) {
  create_page_scaffold(page_kind::FASTBOOTD, true, strings().fastbootd_title,
                       "", 0, transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::fastbootd_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.usb_tabs = &page_state.fastbootd_tabs;
  options.usb_fastboot = reboot == nullptr || reboot->usb_fastboot();
  options.usb_callback = fastbootd_usb_changed;
  page_state.fastbootd_console = gui2_pages::build_fastbootd_page(options).console;
  page_state.fastbootd_console_consumed = 0;
  page_state.fastbootd_last_poll_ms = 0;
  poll_fastbootd_console();
}

static bool install_filter_matches(const std::string& name);

static void file_flash_cb(lv_event_t* event) {
  if (!accept_click(event)) return;
  gui2_backend::file_entry entry;
  entry.name = page_state.file_selection.substr(page_state.file_selection.find_last_of('/') + 1);
  flash_from_file_manager(entry);
}

static void show_file_actions_page(page_transition transition) {
  const size_t slash = page_state.file_selection.find_last_of('/');
  const std::string name = page_state.file_selection.substr(slash + 1);
  std::string detail = parent_path(page_state.file_selection);
  if (!page_state.file_selection_is_folder)
    detail += " · " + gui2_pages::file_size_text(page_state.file_selection_size);
  create_page_scaffold(page_kind::FILE_ACTIONS, false, strings().fm_choose_action,
                       nullptr, 0, transition);

  gui2_pages::file_actions_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.is_folder = page_state.file_selection_is_folder;
  options.name = name.c_str();
  options.detail = detail.c_str();
  if (!options.is_folder && install_filter_matches(name)) options.flash_callback = file_flash_cb;
  options.can_edit = !options.is_folder && settings != nullptr &&
      settings->get_int("tw_include_nano", 0) != 0;
  options.edit_target = &file_action_edit;
  options.callback = file_action_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  options.terminal_target = &file_action_terminal;
  options.copy_target = &file_action_copy;
  options.move_target = &file_action_move;
  options.chmod755_target = &file_action_chmod755;
  options.chmod_target = &file_action_chmod;
  options.rename_target = &file_action_rename;
  options.delete_target = &file_action_delete;
  gui2_pages::build_file_actions_page(options);
}

// choosedestinationfolder's button: cp, cp -R from the folder's parent, or mv,
// with the folder on screen as tw_fm_text3.
static void file_paste_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (page_state.file_clipboard.empty()) return;
  const std::string source = page_state.file_clipboard;
  const std::string destination = page_state.file_manager_path;
  if (ftpfs::is_path(source) || ftpfs::is_path(destination)) {
    navigate_to(page_kind::NETWORK_STORAGE);
    return;
  }
  std::string command = "mv";
  const char* label = strings().fm_move;
  if (!page_state.file_clipboard_move) {
    label = strings().fm_copy;
    command = page_state.file_clipboard_is_folder
                  ? "cd \"" + source + "\" && cd .. && cp -R"
                  : std::string("cp");
  }
  page_state.file_clipboard.clear();
  open_file_command(label, command, source, &destination, false);
}

static void file_cancel_paste_cb(lv_event_t* event) {
  if (!accept_click(event)) return;
  page_state.file_clipboard.clear();
  navigate_to(page_kind::FILE_MANAGER, nullptr, page_transition::NONE);
}

static void file_create_cb(lv_event_t* event) {
  if (!accept_click(event) || file_manager == nullptr ||
      ftpfs::is_path(page_state.file_manager_path))
    return;
  page_state.file_input_kind = gui2_pages::page_state::file_input_mode::create_folder;
  navigate_to(page_kind::FILE_INPUT);
}

static gui2_pages::file_manager_page_view file_manager_view;
static void file_manager_parent_cb(lv_event_t* event);
// ---- File search and sort ----------------------------------------------------
// tw_gui_sort_order keeps legacy's numbering: 1 name, 2 date, 3 size, and a
// negative value for the other direction. The menu lists them in this order.
static constexpr int kSortOrders[6] = { 1, -1, -2, 2, -3, 3 };
static constexpr int sort_indices[6] = { 0, 1, 2, 3, 4, 5 };

static void clear_file_manager_view(void);
static void build_file_manager_body(int direction);
static void clear_install_view(void);
static void build_install_body(int direction);

static int file_sort_order(void) {
  const int order = settings == nullptr ? 1 : settings->get_int("tw_gui_sort_order", 1);
  return std::find(std::begin(kSortOrders), std::end(kSortOrders), order) ==
                 std::end(kSortOrders)
             ? 1
             : order;
}

static const char* sort_key_label(int order) {
  switch (order < 0 ? -order : order) {
    case 2:
      return strings().sort_time;
    case 3:
      return strings().sort_size;
    default:
      return strings().sort_name;
  }
}

static void filter_file_entries(std::vector<gui2_backend::file_entry>* entries,
                                const std::string& query) {
  if (query.empty()) return;
  std::string needle = query;
  for (char& c : needle) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  entries->erase(std::remove_if(entries->begin(), entries->end(),
                                [&needle](const gui2_backend::file_entry& entry) {
                                  std::string name = entry.name;
                                  if (!entry.display_name.empty()) name += " " + entry.display_name;
                                  for (char& c : name)
                                    c = static_cast<char>(
                                        std::tolower(static_cast<unsigned char>(c)));
                                  return name.find(needle) == std::string::npos;
                                }),
                 entries->end());
}

static bool searching_install(void) {
  return page_router.current() == page_kind::INSTALL;
}

static gui2_pages::file_toolbar_view& active_toolbar(void) {
  return searching_install() ? install_toolbar : file_manager_toolbar;
}

static void rebuild_file_list(void) {
  if (searching_install()) {
    clear_install_view();
    build_install_body(0);
  } else {
    clear_file_manager_view();
    build_file_manager_body(0);
  }
  page_host.settle();
}

static void search_input_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  auto& toolbar = active_toolbar();
  if (toolbar.input == nullptr) return;
  const char* text = lv_textarea_get_text(toolbar.input);
  std::string& query = searching_install() ? page_state.install_search : page_state.file_search;
  const std::string value = text == nullptr ? std::string() : text;
  if (value == query) return;
  query = value;
  gui2_pages::show_file_toolbar_clear(toolbar, !query.empty());
  rebuild_file_list();
}

static void search_clear_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  auto& toolbar = active_toolbar();
  if (toolbar.input != nullptr) lv_textarea_set_text(toolbar.input, "");
  page_state.search_keyboard.hide();
}

// A new folder starts with an empty search, as a file manager's usually does.
static void reset_file_search(gui2_pages::file_toolbar_view& toolbar, std::string& query) {
  query.clear();
  if (toolbar.input != nullptr) lv_textarea_set_text(toolbar.input, "");
  gui2_pages::show_file_toolbar_clear(toolbar, false);
  page_state.search_keyboard.hide();
}

static void search_keyboard_shown(void*) {
  gui2_pages::set_file_toolbar_active(active_toolbar(), true);
}

static void search_keyboard_hidden(void*) {
  gui2_pages::set_file_toolbar_active(active_toolbar(), false);
}

static void search_keyboard_done(void*) {
  page_state.search_keyboard.hide();
}

static void close_open_sort_menu(bool animate) {
  if (sort_menu == nullptr) return;
  gui2_pages::close_sort_menu(sort_menu, animate);
  sort_menu = nullptr;
}

static void sort_menu_dismiss_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
  close_open_sort_menu(true);
}

static void sort_choice_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || *index < 0 || *index >= static_cast<int>(std::size(kSortOrders)))
    return;
  const int order = kSortOrders[*index];
  if (settings != nullptr && settings->set_persistent("tw_gui_sort_order", std::to_string(order)))
    settings->flush();
  close_open_sort_menu(true);
  if (file_manager_toolbar.sort_label != nullptr)
    lv_label_set_text(file_manager_toolbar.sort_label, sort_key_label(order));
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
  rebuild_file_list();
  gui2_pages::fade_file_list(file_manager_view);
}

static void sort_button_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (sort_menu != nullptr || file_manager_toolbar.sort_button == nullptr) return;
  page_state.search_keyboard.hide();
  const auto& text = strings();
  static const char* labels[6];
  labels[0] = text.sort_name_asc;
  labels[1] = text.sort_name_desc;
  labels[2] = text.sort_time_desc;
  labels[3] = text.sort_time_asc;
  labels[4] = text.sort_size_desc;
  labels[5] = text.sort_size_asc;
  const int order = file_sort_order();
  gui2_pages::sort_menu_options options;
  options.anchor = file_manager_toolbar.sort_button;
  options.metrics = &ui;
  options.labels = labels;
  options.count = std::size(labels);
  options.selected = static_cast<size_t>(
      std::find(std::begin(kSortOrders), std::end(kSortOrders), order) - std::begin(kSortOrders));
  options.indices = sort_indices;
  options.choice_callback = sort_choice_cb;
  options.dismiss_callback = sort_menu_dismiss_cb;
  sort_menu = gui2_pages::open_sort_menu(options);
}

static void build_search_toolbar(gui2_pages::file_toolbar_view* view, const std::string& query,
                                 bool sortable, int y) {
  gui2_pages::file_toolbar_options options;
  options.parent = page_layer;
  options.y = y;
  options.metrics = &ui;
  options.strings = &strings();
  options.query = query.c_str();
  options.input_callback = search_input_cb;
  options.clear_callback = search_clear_cb;
  options.sort_label = sortable ? sort_key_label(file_sort_order()) : nullptr;
  options.sort_callback = sort_button_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  *view = gui2_pages::build_file_toolbar(options);
  if (view->input == nullptr) return;

  gui2_components::keyboard_options keyboard;
  keyboard.parent = lv_layer_top();
  keyboard.metrics = &ui;
  keyboard.strings = &strings();
  keyboard.textarea = view->input;
  keyboard.start_hidden = true;
  keyboard.accept_callback = search_keyboard_done;
  keyboard.shown_callback = search_keyboard_shown;
  keyboard.hidden_callback = search_keyboard_hidden;
  keyboard.key_callback = keyboard_feedback_cb;
  lv_obj_t* root = page_state.search_keyboard.create(keyboard);
  if (root == nullptr) return;
  lv_obj_set_align(root, LV_ALIGN_TOP_LEFT);
  lv_obj_set_pos(root, 0,
                 ui.height - gui2_components::keyboard_reserved_height(
                                 ui, gui2_components::keyboard_layout::LETTERS));
  page_state.search_keyboard.bind(view->input);
}


static std::string file_manager_otg_label(
    const std::string& path, const std::vector<gui2_backend::mount_target>& targets) {
  const auto is_root_otg = [](const std::string& value) {
    return gui2_backend::is_otg_path(value) && value.find('/', 1) == std::string::npos;
  };
  if (!is_root_otg(path)) return {};
  const auto found = std::find_if(targets.begin(), targets.end(), [&](const auto& target) {
    return target.mount_point == path;
  });
  if (found == targets.end()) return {};
  const auto count = std::count_if(targets.begin(), targets.end(), [&](const auto& target) {
    return is_root_otg(target.mount_point);
  });
  if (count <= 1) return "usb-otg";
  // Keep disk/partition identity when more than one volume is available.
  const auto suffix = path.find('-', path.starts_with("/usb-otg") ? 8 : 1);
  return suffix == std::string::npos ? "usb-otg (" + path.substr(1) + ")" :
      "usb-otg " + path.substr(suffix + 1);
}

static std::string file_manager_otg_key(const std::vector<gui2_backend::mount_target>& targets) {
  std::vector<std::string> paths;
  for (const auto& target : targets)
    if (gui2_backend::is_otg_path(target.mount_point)) paths.push_back(target.mount_point);
  std::sort(paths.begin(), paths.end());
  std::string key;
  for (const auto& path : paths) key += path + "\n";
  return key;
}

// direction: 1 going deeper, -1 coming back up, 0 for a plain refresh.
static void build_file_manager_body(int direction) {
  file_manager_entries.clear();
  bool pending = false;
  if (file_manager != nullptr) {
    auto listing = file_manager->list(page_state.file_manager_path, {});
    // GetFileList: a folder that will not open sends the list to its parent.
    while (!listing.pending && !listing.opened && page_state.file_manager_path != "/") {
      const std::string parent = parent_path(page_state.file_manager_path);
      page_state.file_manager_path = parent.empty() ? "/" : parent;
      listing = file_manager->list(page_state.file_manager_path, {});
    }
    pending = listing.pending;
    file_manager_entries = std::move(listing.folders);
    for (auto& entry : listing.files) file_manager_entries.push_back(std::move(entry));
    if (settings != nullptr && !ftpfs::is_path(page_state.file_manager_path))
      settings->set("tw_file_location1", page_state.file_manager_path);
  }
  // targets() only consumes the worker-published snapshot; never mount or
  // probe a removable filesystem here on the GUI thread.
  const auto targets = mount == nullptr ? std::vector<gui2_backend::mount_target>() :
      mount->targets();
  file_manager_otg_snapshot = file_manager_otg_key(targets);
  if (page_state.file_manager_path == "/" && mount != nullptr) {
    for (auto& entry : file_manager_entries)
      if (entry.directory) entry.display_name = file_manager_otg_label("/" + entry.name, targets);
    std::erase_if(file_manager_entries, [](const auto& entry) {
      const bool placeholder = entry.name == "usbotg" || entry.name == "usb-otg" ||
          entry.name == "usb_otg";
      return entry.directory && placeholder && entry.display_name.empty();
    });
  }
  filter_file_entries(&file_manager_entries, page_state.file_search);

  // The root is a crumb of its own so there is always something to go back to.
  file_manager_crumbs.clear();
  file_manager_crumbs.push_back("/");
  size_t start = 0;
  while (start < page_state.file_manager_path.size()) {
    const size_t slash = page_state.file_manager_path.find('/', start);
    const std::string part = page_state.file_manager_path.substr(
        start, slash == std::string::npos ? std::string::npos : slash - start);
    if (!part.empty()) file_manager_crumbs.push_back(part);
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  if (file_manager_crumbs.size() > std::size(file_manager_crumb_text))
    file_manager_crumbs.resize(std::size(file_manager_crumb_text));
  // Labels are separate from the components used by the breadcrumb callback.
  file_manager_crumb_labels = file_manager_crumbs;
  if (file_manager_crumb_labels.size() > 1) {
    const auto label = file_manager_otg_label("/" + file_manager_crumbs[1], targets);
    if (!label.empty()) file_manager_crumb_labels[1] = label;
  }
  for (size_t i = 0; i < file_manager_crumb_labels.size(); ++i)
    file_manager_crumb_text[i] = file_manager_crumb_labels[i].c_str();

  gui2_pages::file_manager_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.crumbs = file_manager_crumb_text;
  options.crumb_count = file_manager_crumbs.size();
  options.crumb_indices = row_indices(file_manager_crumbs.size());
  options.crumb_callback = file_manager_crumb_cb;
  options.entries = file_manager_entries.data();
  options.entry_count = file_manager_entries.size();
  options.entry_indices = row_indices(file_manager_entries.size());
  options.entry_callback = file_manager_entry_cb;
  options.entry_long_press_callback = file_manager_entry_long_cb;
  options.crumb_parent = page_layer;
  options.crumb_y = lv_obj_get_y(file_manager_toolbar.root) - gui2_pages::crumb_bar_height(ui);
  const bool read_only = ftpfs::is_path(page_state.file_manager_path);
  if (page_state.file_create_button != nullptr)
    lv_obj_set_hidden(page_state.file_create_button, read_only);
  if (page_state.file_clipboard_footer != nullptr)
    lv_obj_set_hidden(page_state.file_clipboard_footer, read_only);
  options.hold_tip_dismissed = read_only ? nullptr : &page_state.file_hold_tip_dismissed;
  options.show_parent_row = page_state.file_manager_path != "/";
  options.parent_label = strings().fm_parent;
  options.parent_callback = file_manager_parent_cb;
  options.show_sizes = true;
  options.empty_text = pending                          ? strings().calculating
                       : page_state.file_search.empty() ? nullptr
                                                        : strings().search_empty;
  options.press_guard_callback = press_cancel_guard_cb;
  file_manager_view = gui2_pages::build_file_manager_page(options);
  if (direction != 0) gui2_pages::animate_file_list(file_manager_view, ui, direction > 0);
}

// Only the list changes when the folder does; rebuilding the whole page made
// the floating button and the navigation flicker on every step.
// The trail sits on the page layer, so it survives nothing and has to be taken
// down with the body it belongs to.
static void clear_file_manager_view(void) {
  if (file_manager_view.crumbs != nullptr) lv_obj_delete(file_manager_view.crumbs);
  if (file_manager_view.body != nullptr) lv_obj_delete(file_manager_view.body);
  file_manager_view = {};
}

static void change_file_manager_folder(const std::string& path, int direction) {
  if (path.empty()) return;
  page_state.file_manager_path = path;
  reset_file_search(file_manager_toolbar, page_state.file_search);
  clear_file_manager_view();
  build_file_manager_body(direction);
  page_host.settle();
}

static void file_manager_parent_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  change_file_manager_folder(parent_path(page_state.file_manager_path), -1);
}

static void show_file_manager_page(page_transition transition) {
  // tw_file_location1, default "/".
  if (page_state.file_manager_path.empty())
    page_state.file_manager_path =
        settings == nullptr ? "/" : settings->get_string("tw_file_location1", "/");
  if (page_state.file_manager_path.empty()) page_state.file_manager_path = "/";

  const bool pasting = !page_state.file_clipboard.empty();
  const int bottom_reserved = pasting ? gui2_core::navigation_safe_area() + single_line_card_height() +
      ui.text_font->line_height + ui.status_font->line_height + ui.card_gap * 3 : 0;
  const auto scaffold = create_page_scaffold(page_kind::FILE_MANAGER, false,
      strings().file_manager_title, nullptr, bottom_reserved, transition);
  lv_obj_update_layout(main_content);
  int scroll_top = lv_obj_get_y(main_content);
  if (file_manager != nullptr)
    scroll_top = gui2_pages::add_file_manager_create(&page_state.file_create_button,
        scaffold.heading, page_layer, ui, strings().fm_create_short, scroll_top,
        file_create_cb, press_cancel_guard_cb);
  const int bar = gui2_pages::crumb_bar_height(ui);
  const int toolbar = gui2_pages::file_toolbar_height(ui);
  lv_obj_set_pos(main_content, 0, scroll_top + bar + toolbar);
  lv_obj_set_height(main_content,
                    std::max(1, ui.height - ui.status_height - scroll_top - bar - toolbar));
  file_manager_view = {};
  build_search_toolbar(&file_manager_toolbar, page_state.file_search, true, scroll_top + bar);
  if (pasting) {
    const auto& source = page_state.file_clipboard;
    const std::string name = source.substr(source.find_last_of('/') + 1);
    const std::string title = format_text(page_state.file_clipboard_move ?
        strings().fm_move_pending : strings().fm_copy_pending, name);
    const std::string origin = parent_path(source);
    gui2_pages::file_clipboard_options options;
    options.parent = page_layer;
    options.metrics = &ui;
    options.strings = &strings();
    options.title = title.c_str();
    options.source = origin.c_str();
    options.cancel_callback = file_cancel_paste_cb;
    options.paste_callback = file_paste_cb;
    options.guard = press_cancel_guard_cb;
    page_state.file_clipboard_footer = gui2_pages::build_file_clipboard(options);
  }
  lv_obj_update_layout(page_layer);
  build_file_manager_body(0);
}


// Install browses with the file manager's list, filtered to what can actually
// be flashed. Legacy uses a fileselector with the same filter.
static std::vector<gui2_backend::file_entry> install_entries;
static std::vector<std::string> install_crumbs;
static const char* install_crumb_text[16];
static std::vector<gui2_backend::image_target> install_targets;
// Legacy caps the zip queue at ten and repeats the install options on the
// confirm page, over the same recovery variables the settings page writes.
static constexpr size_t kInstallQueueLimit = 10;
static const char* install_queue_text[kInstallQueueLimit];
static gui2_pages::install_option install_option_items[8];
static size_t install_option_count = 0;
static constexpr int install_option_indices[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
static std::string install_folder_text;
static std::string install_file_text;

static bool install_has_suffix(const std::string& name, const char* suffix) {
  const size_t length = strlen(suffix);
  if (name.size() < length) return false;
  return strcasecmp(name.c_str() + name.size() - length, suffix) == 0;
}

// The install page's <filter> and <prfxfilter>.
static const gui2_backend::file_filter install_filter{
  ".zip;.ozip;.ZIP;.OZIP;.img;.IMG", "Magisk-;Magisk.apk;app-release.apk;app-debug.apk" };

// Whether a ';' list of the filter has an entry the name ends (or starts) with.
static bool install_filter_has(const std::string& list, const std::string& name, bool suffix) {
  size_t start = 0;
  while (start <= list.size()) {
    const size_t end = std::min(list.find(';', start), list.size());
    const std::string item = list.substr(start, end - start);
    if (!item.empty() && name.size() >= item.size() &&
        name.compare(suffix ? name.size() - item.size() : 0, item.size(), item) == 0)
      return true;
    start = end + 1;
  }
  return false;
}

static bool install_filter_matches(const std::string& name) {
  return install_filter_has(install_filter.extn, name, true) ||
         install_filter_has(install_filter.prfx, name, false);
}

static void change_install_folder(const std::string& path, int direction);

// A file picked in the install list: GUIFileSelector::NotifySelect decides
// between image and zip, and the install page's action queues a zip
// (queuezip) before its confirm page.
static void select_install_file(const std::string& folder, const std::string& name) {
  page_state.install_selection = file_manager_join(folder, name);
  page_state.install_image = install_has_suffix(name, ".img");
  page_state.install_target_mount.clear();
  if (page_state.install_image) {
    if (install != nullptr) page_state.install_target_mount = install->image_target_for(name);
  } else if (page_state.install_queue.size() < kInstallQueueLimit) {
    page_state.install_queue.push_back(page_state.install_selection);
  }
  navigate_to(page_kind::INSTALL_CONFIRM);
}

// repackconfirm, with repackselect's pick in tw_filename.
static void open_repack_confirm(const std::string& path) {
  if (settings != nullptr) settings->set("tw_filename", path);
  const bool kernel = settings != nullptr && settings->get_int("tw_repack_kernel", 0) == 1;
  tool_request request;
  request.job = gui2_backend::tool_job::REPACK_IMAGE;
  request.title = kernel ? strings().kernel_title : strings().ramdisk_title;
  request.summary = path;
  request.text = path;
  request.tone = gui2_pages::confirm_tone::DANGER;
  request.swipe = strings().swipe_confirm;
  request.running = strings().installing;
  request.done = strings().install_complete;
  request.check_label = strings().repack_backup_first;
  request.check_variable = "tw_repack_backup_first";
  request.back = { page_kind::INSTALL };
  request.after = { page_kind::ACTION, advanced_definition() };
  open_tool_confirm(request);
}

static void install_entry_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || *index < 0 || static_cast<size_t>(*index) >= install_entries.size())
    return;

  const auto& entry = install_entries[*index];
  if (entry.directory) {
    change_install_folder(file_manager_join(page_state.install_path, entry.name), 1);
    return;
  }
  if (page_state.install_repack) {
    open_repack_confirm(file_manager_join(page_state.install_path, entry.name));
    return;
  }
  page_state.install_from_file_manager = false;
  select_install_file(page_state.install_path, entry.name);
}

// The install list's own pick, reached from a file manager row.
static bool flash_from_file_manager(const gui2_backend::file_entry& entry) {
  if (ftpfs::is_path(page_state.file_manager_path)) {
    navigate_to(page_kind::NETWORK_STORAGE);
    return true;
  }
  if (!install_filter_matches(entry.name)) return false;
  page_state.install_from_file_manager = true;
  select_install_file(page_state.file_manager_path, entry.name);
  return true;
}

static void install_crumb_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || *index < 0 || static_cast<size_t>(*index) >= install_crumbs.size())
    return;
  std::string path;
  for (int i = 1; i <= *index; ++i) path += "/" + install_crumbs[i];
  change_install_folder(path.empty() ? "/" : path, -1);
}

static gui2_pages::file_manager_page_view install_view;
static void install_parent_cb(lv_event_t* event);

// direction: 1 going deeper, -1 coming back up, 0 for a plain refresh.
static void build_install_body(int direction) {
  if (ftpfs::is_path(page_state.install_path)) page_state.install_path = "/";
  install_entries.clear();
  if (file_manager != nullptr) {
    static const gui2_backend::file_filter repack_filter{ ".img", "" };
    const auto& filter = page_state.install_repack ? repack_filter : install_filter;
    auto listing = file_manager->list(page_state.install_path, filter);
    while (!listing.opened && page_state.install_path != "/") {
      const std::string parent = parent_path(page_state.install_path);
      page_state.install_path = parent.empty() ? "/" : parent;
      listing = file_manager->list(page_state.install_path, filter);
    }
    install_entries = std::move(listing.folders);
    for (auto& entry : listing.files) install_entries.push_back(std::move(entry));
    // The selector's path variable, which the next visit starts from.
    if (settings != nullptr) settings->set_persistent("tw_zip_location", page_state.install_path);
  }
  filter_file_entries(&install_entries, page_state.install_search);

  install_crumbs.clear();
  install_crumbs.push_back("/");
  size_t start = 0;
  while (start < page_state.install_path.size()) {
    const size_t slash = page_state.install_path.find('/', start);
    const std::string part = page_state.install_path.substr(
        start, slash == std::string::npos ? std::string::npos : slash - start);
    if (!part.empty()) install_crumbs.push_back(part);
    if (slash == std::string::npos) break;
    start = slash + 1;
  }
  if (install_crumbs.size() > std::size(install_crumb_text))
    install_crumbs.resize(std::size(install_crumb_text));
  for (size_t i = 0; i < install_crumbs.size(); ++i)
    install_crumb_text[i] = install_crumbs[i].c_str();

  gui2_pages::file_manager_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.crumbs = install_crumb_text;
  options.crumb_count = install_crumbs.size();
  options.crumb_indices = row_indices(install_crumbs.size());
  options.crumb_callback = install_crumb_cb;
  options.entries = install_entries.data();
  options.entry_count = install_entries.size();
  options.entry_indices = row_indices(install_entries.size());
  options.entry_callback = install_entry_cb;
  options.crumb_parent = page_layer;
  options.crumb_y = ui.heading_top + ui.heading_height + ui.cards_top_gap;
  options.show_parent_row = page_state.install_path != "/";
  options.parent_label = strings().fm_parent;
  options.parent_callback = install_parent_cb;
  options.empty_text = page_state.install_search.empty() ? nullptr : strings().search_empty;
  options.press_guard_callback = press_cancel_guard_cb;
  install_view = gui2_pages::build_file_manager_page(options);
  if (direction != 0) gui2_pages::animate_file_list(install_view, ui, direction > 0);
}

static void clear_install_view(void) {
  if (install_view.crumbs != nullptr) lv_obj_delete(install_view.crumbs);
  if (install_view.body != nullptr) lv_obj_delete(install_view.body);
  install_view = {};
}

static void change_install_folder(const std::string& path, int direction) {
  if (path.empty()) return;
  page_state.install_path = path;
  reset_file_search(install_toolbar, page_state.install_search);
  clear_install_view();
  build_install_body(direction);
  page_host.settle();
}

static void install_parent_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  change_install_folder(parent_path(page_state.install_path), -1);
}

static void show_install_page(page_transition transition) {
  // SetPageFocus: the path variable, or the selector's default.
  if (page_state.install_path.empty())
    page_state.install_path =
        settings == nullptr ? "/sdcard" : settings->get_string("tw_zip_location", "/sdcard");
  if (page_state.install_path.empty()) page_state.install_path = "/sdcard";

  const char* install_title =
      !page_state.install_repack ? strings().actions[static_cast<int>(action_id::INSTALL)].title
      : settings != nullptr && settings->get_int("tw_repack_kernel", 0) == 1
          ? strings().kernel_title
          : strings().ramdisk_title;
  create_page_scaffold(page_kind::INSTALL, false, install_title, "", 0, transition);
  // Straight from the metrics: the box has not been laid out yet, so asking it
  // for its height here gives zero.
  const int bar = gui2_pages::crumb_bar_height(ui);
  const int toolbar = gui2_pages::file_toolbar_height(ui);
  const int scroll_top = ui.heading_top + ui.heading_height + ui.cards_top_gap;
  lv_obj_set_pos(main_content, 0, scroll_top + bar + toolbar);
  lv_obj_set_height(main_content,
                    std::max(1, ui.height - ui.status_height - scroll_top - bar - toolbar));
  install_view = {};
  build_search_toolbar(&install_toolbar, page_state.install_search, false, scroll_top + bar);
  build_install_body(0);
}

static void install_confirmed(void*) {
  if (install == nullptr) return;
  bool started = false;
  if (page_state.install_image) {
    if (!page_state.install_target_mount.empty())
      started = install->start_image(page_state.install_selection,
                                     page_state.install_target_mount,
                                     page_state.install_both_slots);
  } else if (!page_state.install_queue.empty()) {
    started = install->start_zip(page_state.install_queue);
  }
  if (!started) {
    page_state.install_confirm.reset();
    return;
  }
  page_state.install_queue.clear();
  page_state.install_countdown_start_ms = 0;
  page_state.install_countdown_done = false;
  navigate_to(page_kind::INSTALL_PROGRESS, nullptr, page_transition::PUSH);
}

static void install_target_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || *index < 0 || static_cast<size_t>(*index) >= install_targets.size())
    return;
  page_state.install_target_mount = install_targets[*index].mount_point;
  navigate_to(page_kind::INSTALL_CONFIRM, nullptr, page_transition::REPLACE);
}

// The four checkboxes of the legacy flash_confirm page, plus the flash image
// page's "both slots". All choices use the persistent settings store.
static void rebuild_install_options(void) {
  install_option_count = 0;
  const auto& text = strings();
  const auto flag = [](const char* key, int fallback) {
    return settings == nullptr ? fallback : settings->get_int(key, fallback);
  };
  const auto add = [&](const char* label, const char* key, bool value) {
    if (install_option_count >= std::size(install_option_items)) return;
    install_option_items[install_option_count++] = { label, key, value };
  };

  if (page_state.install_image) {
    // flashimage_confirm: tw_is_slot_part and tw_has_boot_slots, over
    // tw_flash_both_slots.
    page_state.install_both_slots = flag("tw_flash_both_slots", 0) != 0;
    for (const auto& target : install_targets)
      if (target.mount_point == page_state.install_target_mount && target.slot_partition &&
          flag("tw_has_boot_slots", 0) != 0)
        add(text.install_both_slots, "tw_flash_both_slots", page_state.install_both_slots);
    return;
  }

  add(text.general_zip_signature, "tw_signed_zip_verify", flag("tw_signed_zip_verify", 0) != 0);
  add(text.general_skip_digest_zip, "tw_skip_digest_check_zip",
      flag("tw_skip_digest_check_zip", 0) != 0);
  if (flag("tw_has_boot_slots", 0) != 0 && flag("tw_no_flash_current_twrp", 0) == 0 &&
      flag("tw_is_vendor_boot_header_v3", 0) == 0)
    add(text.general_reflash_twrp, "tw_auto_reflashtwrp", flag("tw_auto_reflashtwrp", 0) != 0);
  add(text.general_install_reboot, "tw_install_reboot", flag("tw_install_reboot", 0) != 0);
}

static void install_option_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (index == nullptr || toggle == nullptr) return;
  if (*index < 0 || static_cast<size_t>(*index) >= install_option_count) return;

  gui2_pages::install_option& item = install_option_items[*index];
  const bool wanted = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  if (settings == nullptr ||
      !settings->set_persistent(item.key, wanted ? "1" : "0") || !settings->flush()) {
    if (settings != nullptr) settings->set_persistent(item.key, item.value ? "1" : "0");
    // The row keeps its old state unless the value actually reached the disk.
    if (wanted)
      lv_obj_remove_state(toggle, LV_STATE_CHECKED);
    else
      lv_obj_add_state(toggle, LV_STATE_CHECKED);
    return;
  }
  item.value = wanted;
  if (page_state.install_image) page_state.install_both_slots = wanted;
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void install_add_zip_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  navigate_to(page_state.install_from_file_manager ? page_kind::FILE_MANAGER : page_kind::INSTALL,
              nullptr, page_transition::POP);
}

static void install_clear_queue_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  page_state.install_queue.clear();
  navigate_to(page_state.install_from_file_manager ? page_kind::FILE_MANAGER : page_kind::INSTALL,
              nullptr, page_transition::POP);
}

static void show_install_confirm_page(page_transition transition) {
  const int track_height = gui2_pages::wipe_track_height();
  const int bottom_reserved = ui.nav_height + track_height + ui.cards_top_gap * 2;
  const size_t slash = page_state.install_selection.find_last_of('/');
  install_folder_text = slash == std::string::npos ? std::string("/")
                                                   : page_state.install_selection.substr(0, slash);
  install_file_text = slash == std::string::npos ? page_state.install_selection
                                                 : page_state.install_selection.substr(slash + 1);
  if (install_folder_text.empty()) install_folder_text = "/";
  char counted[96];
  std::snprintf(counted, sizeof(counted), strings().install_queue_count,
                static_cast<int>(std::max<size_t>(page_state.install_queue.size(), 1)),
                static_cast<int>(kInstallQueueLimit));
  create_page_scaffold(
      page_kind::INSTALL_CONFIRM, false, strings().install_confirm,
      page_state.install_image ? install_file_text.c_str() : counted, bottom_reserved, transition);

  install_targets = page_state.install_image && install != nullptr
                        ? install->image_targets()
                        : std::vector<gui2_backend::image_target>();
  // No row is chosen until the name picked one or the user does.
  size_t selected_target = install_targets.size();
  for (size_t i = 0; i < install_targets.size(); ++i)
    if (install_targets[i].mount_point == page_state.install_target_mount) selected_target = i;

  rebuild_install_options();
  size_t queued = std::min(page_state.install_queue.size(), std::size(install_queue_text));
  for (size_t i = 0; i < queued; ++i)
    install_queue_text[i] = page_state.install_queue[i].c_str();
  if (queued == 0) {
    install_queue_text[0] = install_file_text.c_str();
    queued = 1;
  }

  gui2_pages::install_confirm_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.image = page_state.install_image;
  options.folder = install_folder_text.c_str();
  options.file = install_file_text.c_str();
  options.queue = install_queue_text;
  options.queue_count = queued;
  options.queue_limit = kInstallQueueLimit;
  options.option_list = install_option_items;
  options.option_count = install_option_count;
  options.option_indices = install_option_indices;
  options.option_callback = install_option_event_cb;
  options.add_zip_callback = install_add_zip_cb;
  options.clear_queue_callback = install_clear_queue_cb;
  options.targets = install_targets.data();
  options.target_count = install_targets.size();
  options.target_indices = row_indices(install_targets.size());
  options.selected_target = selected_target;
  options.target_callback = install_target_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  gui2_pages::build_install_confirm_page(options);

  page_state.install_confirm.create(page_layer, ui, ui.content_left,
                                    ui.height - ui.status_height - ui.nav_height - track_height -
                                        ui.cards_top_gap,
                                    ui.content_width, track_height, strings().swipe_install,
                                    install_confirmed, nullptr);
}

// Progress logs keep a bounded window; older output is read again on scroll.
// No log work runs until a frame containing this page has been submitted.
static void apply_progress_console_delta(gui2_pages::console_page_view& view,
                                         const gui2_pages::console_window_delta& delta) {
  if (delta.dropped_from_top > 0) gui2_pages::drop_console_rows(&view, delta.dropped_from_top);
  if (delta.dropped_from_bottom > 0)
    gui2_pages::drop_newest_console_rows(&view, delta.dropped_from_bottom);
  if (!delta.prepended.empty()) gui2_pages::prepend_console_rows(&view, ui, delta.prepended);
  if (!delta.appended.empty()) gui2_pages::append_console_lines(&view, ui, delta.appended);
}

static void poll_progress_console(gui2_pages::console_page_view& view,
                                  gui2_pages::console_window& window, bool armed) {
  if (console == nullptr || view.body == nullptr || !armed) return;

  gui2_pages::console_window_viewport viewport;
  viewport.at_top = lv_obj_get_scroll_top(view.body) <= 0;
  viewport.at_bottom = lv_obj_get_scroll_bottom(view.body) <= 0;

  const auto limits = gui2_pages::install_console_window_limits();
  const auto frame =
      gui2_pages::console_window_step(&window, limits, viewport, console);
  const auto& delta = frame.delta;
  if (delta.dropped_from_top == 0 && delta.dropped_from_bottom == 0 && delta.prepended.empty() &&
      delta.appended.empty())
    return;

  apply_progress_console_delta(view, delta);
  // Preserve the scroll anchor while browsing history.
  if (window.follow) gui2_pages::scroll_console_to_end(view);
}

static void poll_install_console(void) {
  poll_progress_console(page_state.install_progress.console, page_state.install_console,
                        page_state.install_console_armed);
}

static void refresh_install_progress(void) {
  if (install == nullptr) return;
  const auto status = install->status();

  gui2_pages::operation_status progress;
  // Report the current package's progress when the installer provides it.
  progress.total = status.progress > 0 ? 100 : 0;
  progress.done = status.progress;
  progress.items = status.items;
  progress.current = status.current;
  progress.completed = status.done;
  progress.elapsed_ms = status.elapsed_ms;
  switch (status.state) {
    case gui2_backend::install_state::DONE:
      progress.state = gui2_pages::operation_state::DONE;
      break;
    case gui2_backend::install_state::FAILED:
      progress.state = gui2_pages::operation_state::FAILED;
      break;
    default:
      progress.state = gui2_pages::operation_state::RUNNING;
      break;
  }

  gui2_pages::operation_labels labels;
  labels.running = strings().installing;
  labels.done = strings().install_complete;
  labels.failed = strings().install_failed;

  // tw_install_reboot: flash_done hands a finished zip to
  // flash_sleep_and_reboot, which counts tw_sleep_total down and reboots.
  static char countdown[96];
  if (status.state == gui2_backend::install_state::DONE && !page_state.install_image &&
      !page_state.install_countdown_done && settings != nullptr &&
      settings->get_int("tw_install_reboot", 0) != 0 && reboot != nullptr &&
      reboot->capabilities().system) {
    const uint64_t now = monotonic_ms();
    if (page_state.install_countdown_start_ms == 0) {
      page_state.install_countdown_start_ms = now;
      // sleepcounter: make sure the countdown can be seen and cancelled.
      if (screen != nullptr) screen->screen_on();
      if (page_state.install_progress.running_action != nullptr)
        lv_obj_set_hidden(page_state.install_progress.running_action, false);
    }
    const uint64_t total_ms =
        static_cast<uint64_t>(std::max(1, settings->get_int("tw_sleep_total", 5))) * 1000;
    const uint64_t elapsed = now - page_state.install_countdown_start_ms;
    if (elapsed >= total_ms) {
      page_state.install_countdown_done = true;
      reboot_to_system();
      return;
    }
    progress.state = gui2_pages::operation_state::RUNNING;
    progress.total = static_cast<int>(total_ms);
    progress.done = static_cast<int>(elapsed);
    std::snprintf(countdown, sizeof(countdown), strings().install_reboot_in,
                  static_cast<int>((total_ms - elapsed + 999) / 1000));
    labels.running = countdown;
  }
  gui2_pages::update_progress(&page_state.install_progress, labels, progress);
}

static void failed_install_back_cb(lv_event_t* event) {
  if (install != nullptr && install->status().state == gui2_backend::install_state::FAILED) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
    install->acknowledge();
    navigate_to(page_state.install_from_file_manager ? page_kind::FILE_MANAGER : page_kind::INSTALL,
                nullptr, page_transition::POP);
    return;
  }
  progress_back_cb(event);
}

static void install_countdown_cancel_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  // Cancel this countdown without changing the saved installation preference.
  page_state.install_countdown_done = true;
  if (page_state.install_progress.running_action != nullptr)
    lv_obj_set_hidden(page_state.install_progress.running_action, true);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
  refresh_install_progress();
}

// On A/B the button is "Reboot" and opens the reboot page.
static void flash_done_reboot_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  navigate_to(page_kind::REBOOT, nullptr, page_transition::PUSH);
}

static void show_install_progress_page(page_transition transition) {
  create_page_scaffold(page_kind::INSTALL_PROGRESS, false,
                       page_state.install_image ? strings().install_image_tab : strings().progress_install_title,
                       strings().installing,
                       gui2_pages::progress_actions_height(ui), transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = strings().installing;
  options.task_layout = true;
  options.log_title = strings().progress_install_log;
  options.subtitle = page_summary;
  options.page_layer = page_layer;
  const bool ab_device = settings != nullptr && settings->get_int("tw_ab_device", 0) != 0;
  options.left_action = { strings().action_back, failed_install_back_cb };
  options.failed_right_action = { strings().export_log, export_log_event_cb };
  if (page_state.install_image) {
    options.right_action = { strings().action_reboot_system, progress_reboot_system_cb };
  } else {
    options.right_action = { ab_device ? strings().reboot_title : strings().action_reboot_system,
                             ab_device ? flash_done_reboot_cb : progress_reboot_system_cb };
  }
  options.running_action = { strings().cancel, install_countdown_cancel_cb };
  options.press_guard_callback = press_cancel_guard_cb;
  page_state.install_progress = gui2_pages::build_progress_page(options);
  // The cancel belongs to the countdown only, not to the install itself.
  if (page_state.install_progress.running_action != nullptr &&
      (page_state.install_countdown_start_ms == 0 || page_state.install_countdown_done))
    lv_obj_set_hidden(page_state.install_progress.running_action, true);
  page_state.install_last_poll_ms = 0;
  gui2_pages::console_window_reset(&page_state.install_console);
  // Defer logs until the progress page has submitted its first frame.
  page_state.install_console_armed = false;
  refresh_install_progress();
}

static void show_console_settings_page(page_transition transition) {
  hardware_settings_dirty = false;
  console_font_binding = { nullptr, gui2_backend::haptic_channel::BUTTON, false, false, false,
                           true };
  create_page_scaffold(page_kind::CONSOLE_SETTINGS, false, strings().console_settings_title,
                       "", 0, transition);

  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);
  gui2_pages::hardware_slider_spec slider = { strings().console_font_label,
                                              0,
                                              2,
                                              page_state.console_font_index,
                                              &console_font_binding.visual,
                                              &console_font_binding.value_label,
                                              &console_font_binding };
  const auto page = create_hardware_page(&slider, 1);
  update_hardware_slider_value(console_font_binding,
                               gui2_components::get_value(&console_font_binding.visual));
  gui2_components::refresh_slider(&console_font_binding.visual);
  lv_obj_update_layout(page.body);
}

static void show_haptics_page(page_transition transition) {
  hardware_settings_dirty = false;
  for (auto& binding : haptic_bindings)
    binding = { nullptr, gui2_backend::haptic_channel::BUTTON, false, false };
  create_page_scaffold(page_kind::HAPTICS, false, strings().haptics_title,
                       "", 0, transition);
  const gui2_backend::haptic_channel channels[3] = {
    gui2_backend::haptic_channel::BUTTON,
    gui2_backend::haptic_channel::KEYBOARD,
    gui2_backend::haptic_channel::ACTION,
  };
  const char* labels[3] = { strings().button_haptics, strings().keyboard_haptics,
                            strings().action_haptics };
  gui2_pages::hardware_slider_spec sliders[3];
  for (int i = 0; i < 3; ++i) {
    haptic_bindings[i].channel = channels[i];
    const int maximum = i == 2 ? 500 : 300;
    const int value = hardware == nullptr ? 0 : hardware->haptic_duration_ms(channels[i]);
    sliders[i] = { labels[i],
                   0,
                   maximum,
                   value,
                   &haptic_bindings[i].visual,
                   &haptic_bindings[i].value_label,
                   &haptic_bindings[i] };
  }
  const auto page = create_hardware_page(sliders, 3);
  for (int i = 0; i < 3; ++i) {
    update_hardware_slider_value(haptic_bindings[i],
                                 gui2_components::get_value(&haptic_bindings[i].visual));
    gui2_components::refresh_slider(&haptic_bindings[i].visual);
  }
  lv_obj_update_layout(page.body);
}

static void show_recording_page(page_transition transition) {
  hardware_settings_dirty = false;
  recording_binding = { nullptr, gui2_backend::haptic_channel::BUTTON, false, true };
  create_page_scaffold(page_kind::RECORDING, false, strings().recording_settings_title,
                       "", 0, transition);
  int fps = screen == nullptr ? 30 : screen->recording_fps();
  int index = 2;
  for (int i = 0; i < recording_fps_count(screen); ++i) {
    if (recording_fps_at(screen, i) == fps) {
      index = i;
      break;
    }
  }
  gui2_pages::hardware_slider_spec slider = { strings().recording_fps_label,
                                              0,
                                              recording_fps_count(screen) - 1,
                                              index,
                                              &recording_binding.visual,
                                              &recording_binding.value_label,
                                              &recording_binding };
  const auto page = create_hardware_page(&slider, 1);
  update_hardware_slider_value(recording_binding,
                               gui2_components::get_value(&recording_binding.visual));
  gui2_components::refresh_slider(&recording_binding.visual);
  lv_obj_update_layout(page.body);
}

static void poll_console(bool scroll_to_end) {
  if (console == nullptr || page_state.console.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  const size_t total = console->fetch(page_state.console_consumed, &lines);
  page_state.console_consumed = total;
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.console, ui, lines);
  if (scroll_to_end) gui2_pages::scroll_console_to_end(page_state.console);
}


// The terminal shares the console page: one tab shows what recovery printed,
// the other a shell. Legacy keeps them on separate pages, but they are the
// same kind of thing and the user asked for one place.
static void show_console_tab(size_t index);
static void keyboard_feedback_cb(void*);

static void console_tab_changed(size_t index, void*) {
  show_console_tab(index);
}

static void append_terminal_text(const std::string& text) {
  if (text.empty() || page_state.terminal_view.output.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  size_t start = 0;
  while (start <= text.size()) {
    const size_t end = text.find('\n', start);
    const std::string piece =
        end == std::string::npos ? text.substr(start) : text.substr(start, end - start);
    if (!piece.empty() || end != std::string::npos)
      lines.push_back({ piece, gui2_backend::console_severity::NORMAL });
    if (end == std::string::npos) break;
    start = end + 1;
  }
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.terminal_view.output, ui, lines);
  gui2_pages::scroll_console_to_end(page_state.terminal_view.output);
}

// The engine keeps the text; the page only mirrors it. Only the lines that are
// new get built, plus the last one again, because the shell keeps writing into
// it until it ends.
static void render_terminal_buffer(void) {
  if (terminal == nullptr || page_state.terminal_view.output.body == nullptr) return;
  const int counter = terminal->update_counter();
  if (counter == page_state.terminal_update_counter) return;
  page_state.terminal_update_counter = counter;
  std::vector<std::string> lines;
  for (size_t i = 0; i < terminal->line_count(); ++i) lines.push_back(terminal->line(i));
  gui2_pages::render_terminal_screen(&page_state.terminal_view, lines,
                                    terminal->cursor_x(), terminal->cursor_y(),
                                    terminal->alternate_screen());
}

static void poll_terminal(void) {
  if (terminal == nullptr) return;
  terminal->pump();
  render_terminal_buffer();
}

static void terminal_input_cb(void*, int codepoint) {
  if (terminal == nullptr) return;
  terminal->send_char(codepoint);
  poll_terminal();
}

static void terminal_action_cb(void*, gui2_components::keyboard_action action) {
  if (terminal == nullptr) return;
  switch (action) {
    case gui2_components::keyboard_action::CTRL:
      // The keyboard owns its one-shot modifier state.
      break;
    case gui2_components::keyboard_action::ESCAPE:
      terminal->send_byte(27);
      break;
    case gui2_components::keyboard_action::TAB:
      terminal->send_byte(9);
      break;
    case gui2_components::keyboard_action::BACKSPACE:
      terminal->send_byte(8);
      break;
    case gui2_components::keyboard_action::UP:
      terminal->send_key(KEY_UP);
      break;
    case gui2_components::keyboard_action::DOWN:
      terminal->send_key(KEY_DOWN);
      break;
    case gui2_components::keyboard_action::LEFT:
      terminal->send_key(KEY_LEFT);
      break;
    case gui2_components::keyboard_action::RIGHT:
      terminal->send_key(KEY_RIGHT);
      break;
  }
  poll_terminal();
}

static void show_console_tab(size_t index) {
  page_state.console_tab = index > 1 ? 1 : index;
  navigate_to(page_kind::CONSOLE, nullptr, page_transition::REPLACE);
}

static int console_tabs_offset(void) {
  return gui2_core::single_line_card_height() + ui.cards_top_gap;
}

static void terminal_keyboard_moved(bool visible) {
  if (page_state.terminal_view.output.body == nullptr) return;
  page_state.terminal_keyboard_visible = visible;
  gui2_pages::layout_terminal_output(&page_state.terminal_view, ui,
                                    console_tabs_offset(), visible);
  // Preview the font continuously, but notify the PTY only after the pinch.
  // Overlapping shell redraws can still use an older width and wrap onto
  // another line if the terminal width changes again before they arrive.
  if (terminal != nullptr && !page_state.terminal_pinch_active)
    terminal->set_size(page_state.terminal_view.columns, page_state.terminal_view.rows);
  page_state.terminal_update_counter = -1;
}

static void terminal_keyboard_shown_cb(void*) {
  terminal_keyboard_moved(true);
}

static void terminal_keyboard_hidden_cb(void*) {
  terminal_keyboard_moved(false);
}

static void terminal_scroll_cb(lv_event_t*) {
  auto& view = page_state.terminal_view;
  if (view.rendering || view.alternate_screen) return;
  view.follow_output = lv_obj_get_scroll_bottom(view.output.body) <= gui2_core::ui_px(4);
}

static void terminal_touch_cb(lv_event_t* event) {
  const auto code = lv_event_get_code(event);
  if (code == LV_EVENT_GESTURE && lv_event_get_gesture_type(event) == LV_INDEV_GESTURE_PINCH) {
    const auto state = lv_event_get_gesture_state(event, LV_INDEV_GESTURE_PINCH);
    page_state.terminal_gesture_ms = lv_tick_ms();
    if (state == LV_INDEV_GESTURE_STATE_RECOGNIZED) {
      if (!page_state.terminal_pinch_active) {
        page_state.terminal_pinch_active = true;
        page_state.terminal_pinch_start_font = graphics.fonts.terminal_size();
      }
      const float scale = lv_event_get_pinch_scale(event);
      if (!std::isfinite(scale) || scale <= 0.0f) return;
      const int size = static_cast<int>(std::lround(std::clamp(
          page_state.terminal_pinch_start_font * scale, 20.0f, 64.0f)));
      if (size != graphics.fonts.terminal_size()) {
        graphics.fonts.resize_terminal(size);
        gui2_pages::set_terminal_font(&page_state.terminal_view, graphics.fonts.terminal());
        terminal_keyboard_moved(page_state.terminal_keyboard_visible);
      }
    } else if (state == LV_INDEV_GESTURE_STATE_ENDED || state == LV_INDEV_GESTURE_STATE_CANCELED) {
      const bool was_active = page_state.terminal_pinch_active;
      page_state.terminal_pinch_active = false;
      if (was_active) terminal_keyboard_moved(page_state.terminal_keyboard_visible);
    }
  } else if (code == LV_EVENT_SCROLL_BEGIN) {
    page_state.terminal_gesture_ms = lv_tick_ms();
  } else if (code == LV_EVENT_SHORT_CLICKED && !page_state.terminal_pinch_active &&
             (page_state.terminal_gesture_ms == 0 ||
              lv_tick_ms() - page_state.terminal_gesture_ms > 350)) {
    page_state.terminal_keyboard_widget.show();
  }
}

static void show_console_page(page_transition transition) {
  const bool terminal_tab = page_state.console_tab == 1;
  // The tab already says which pane this is; repeating it in the subtitle
  // just crowds the heading.
  // The heading follows the tab: the terminal is not command output.
  create_page_scaffold(
      page_kind::CONSOLE, false,
      terminal_tab ? strings().console_tab_terminal : strings().console_title,
      "", 0, transition);
  if (terminal_tab && ui.width > ui.height) {
    const int heading_height = ui.brand_font->line_height + gui2_core::ui_px(16);
    auto* heading = lv_obj_get_parent(page_summary);
    lv_obj_set_y(heading, 0);
    lv_obj_set_height(heading, heading_height);
    const int top = heading_height + ui.cards_top_gap;
    lv_obj_set_y(main_content, top);
    lv_obj_set_height(main_content, ui.height - ui.status_height - top);
  }
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  const char* labels[2] = { strings().console_tab_output, strings().console_tab_terminal };
  lv_obj_t* tabs = page_state.console_tabs.create(main_content, ui, labels, 2,
                                                 page_state.console_tab, console_tab_changed,
                                                 nullptr);
  // The tab bar sizes itself to the content width but does not know where the
  // margin starts.
  if (tabs != nullptr) lv_obj_set_pos(tabs, ui.content_left, 0);
  // Everything below the tabs has to start under them; both panes place
  // themselves at the top of the content otherwise.
  const int tabs_offset = gui2_core::single_line_card_height() + ui.cards_top_gap;

  if (!terminal_tab) {
    gui2_pages::console_page_options options;
    options.content = main_content;
    options.metrics = &ui;
    options.empty_text = strings().console_empty;
    options.font = runtime_console_fonts[page_state.console_font_index];
    // The box fills what the tabs leave and scrolls inside, the way the
    // terminal pane does, rather than growing the page past the screen.
    options.self_scrolling = true;
    page_state.console = gui2_pages::build_console_page(options);
    if (page_state.console.body != nullptr) {
      lv_obj_set_pos(page_state.console.body, ui.content_left, tabs_offset);
      const int height = std::max(gui2_core::ui_px(240),
                                  page_state.console.minimum_height - tabs_offset);
      lv_obj_set_height(page_state.console.body, height);
      page_state.console.minimum_height = height;
    }
    page_state.console_consumed = 0;
    page_state.console_last_poll_ms = 0;
    poll_console(true);
    return;
  }

  gui2_pages::terminal_page_options options;
  options.content = main_content;
  // Overlay keyboards reserve the shell navigation area below their viewport.
  options.overlay_layer = lv_layer_top();
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = graphics.fonts.terminal();
  options.top_offset = tabs_offset;
  options.keyboard = &page_state.terminal_keyboard_widget;
  options.input_callback = terminal_input_cb;
  options.action_callback = terminal_action_cb;
  options.key_callback = keyboard_feedback_cb;
  options.shown_callback = terminal_keyboard_shown_cb;
  options.hidden_callback = terminal_keyboard_hidden_cb;
  page_state.terminal_view = gui2_pages::build_terminal_page(options);
  page_state.terminal_last_poll_ms = 0;
  page_state.terminal_keyboard_visible = true;
  page_state.terminal_pinch_active = false;
  page_state.terminal_gesture_ms = 0;
  gui2_core::disable_scrolling(main_content);
  auto& view = page_state.terminal_view;
  lv_obj_add_event_cb(view.output.body, terminal_touch_cb, LV_EVENT_ALL, nullptr);
  lv_obj_add_event_cb(view.output.body, terminal_scroll_cb, LV_EVENT_SCROLL, nullptr);
  page_state.terminal_update_counter = -1;
  if (terminal != nullptr) {
    if (!terminal->start()) {
      append_terminal_text(strings().terminal_unavailable);
    } else {
      terminal->set_size(page_state.terminal_view.columns, page_state.terminal_view.rows);
    }
  }
  poll_terminal();
}

// A finished job leaves the user on the page with a choice, the way the legacy
// theme does; the navigation is hidden here, so these two are the way out.
static void progress_back_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  navigate_back();
}

static void progress_reboot_system_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  reboot_to_system();
}

static void add_progress_actions(gui2_pages::progress_page_options* options) {
  options->page_layer = page_layer;
  options->left_action = { strings().action_back, progress_back_cb };
  options->right_action = { strings().action_reboot_system, progress_reboot_system_cb };
  options->press_guard_callback = press_cancel_guard_cb;
}

static void poll_wipe_console(void) {
  if (console == nullptr || page_state.wipe_progress.console.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  const size_t total = console->fetch(page_state.wipe_console_consumed, &lines);
  page_state.wipe_console_consumed = total;
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.wipe_progress.console, ui, lines);
  gui2_pages::scroll_console_to_end(page_state.wipe_progress.console);
}

static void show_wipe_progress_page(page_transition transition) {
  create_page_scaffold(page_kind::WIPE_PROGRESS, false, strings().wipe_title,
                       strings().wiping,
                       gui2_pages::progress_actions_height(ui), transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = strings().wiping;
  options.task_layout = true;
  options.log_title = strings().progress_wipe_log;
  options.subtitle = page_summary;
  add_progress_actions(&options);
  page_state.wipe_progress = gui2_pages::build_progress_page(options);
  page_state.wipe_console_consumed = 0;
  page_state.wipe_last_poll_ms = 0;
  poll_wipe_console();
  refresh_wipe_progress();
}

static void refresh_wipe_progress(void) {
  if (wipe == nullptr) return;
  const auto status = wipe->status();

  gui2_pages::operation_status progress;
  // Item counts describe the queue; individual operations have unknown work.
  progress.items = status.items;
  progress.current = status.current;
  progress.completed = status.done;
  progress.elapsed_ms = status.elapsed_ms;
  for (auto& item : progress.items) {
    if (item == "data") item = strings().wipe_title;
    else if (item == "DATAMEDIA") item = strings().format_data_title;
    else if (item == "DALVIK") item = strings().dalvik_cache;
    else {
      for (const auto& target : wipe->targets())
        if (target.mount_point == item) { item = target.name; break; }
    }
  }
  switch (status.state) {
    case gui2_backend::wipe_state::DONE:
      progress.state = gui2_pages::operation_state::DONE;
      break;
    case gui2_backend::wipe_state::FAILED:
      progress.state = gui2_pages::operation_state::FAILED;
      break;
    default:
      progress.state = gui2_pages::operation_state::RUNNING;
      break;
  }

  gui2_pages::operation_labels labels;
  labels.running = strings().wiping;
  labels.done = strings().wipe_complete;
  labels.failed = strings().wipe_failed;
  gui2_pages::update_progress(&page_state.wipe_progress, labels, progress);
}

static void start_wipe_job(bool started) {
  if (!started) return;
  navigate_to(page_kind::WIPE_PROGRESS, nullptr, page_transition::PUSH);
}

static void factory_reset_confirmed(void*) {
  if (wipe == nullptr) return;
  start_wipe_job(wipe->start_factory_reset());
}

static void wipe_selection_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (index == nullptr || toggle == nullptr) return;
  if (*index < 0 || static_cast<size_t>(*index) >= std::size(page_state.wipe_selected)) return;

  page_state.wipe_selected[*index] = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static std::vector<gui2_backend::wipe_target> wipe_targets;

static void advanced_wipe_confirmed(void*) {
  if (wipe == nullptr) return;
  std::vector<std::string> selected;
  for (size_t i = 0; i < wipe_targets.size() && i < std::size(page_state.wipe_selected); ++i) {
    if (page_state.wipe_selected[i]) selected.push_back(wipe_targets[i].mount_point);
  }
  if (selected.empty()) return;
  start_wipe_job(wipe->start_wipe(selected));
}

static void format_data_confirmed(void*) {
  if (wipe == nullptr) return;
  start_wipe_job(wipe->start_format_data());
}

static bool start_format_data_wipe() {
  return wipe != nullptr && wipe->start_format_data();
}

// wipe DATAMEDIA through confirm_action.
static void open_wipe_encryption(void) {
  tool_request request;
  request.title = strings().wipe_encryption_title;
  request.text = strings().wipe_encryption_confirm;
  request.tone = gui2_pages::confirm_tone::DANGER;
  request.swipe = strings().swipe_format_data;
  request.back = { page_kind::WIPE };
  request.wipe_start = start_format_data_wipe;
  open_tool_confirm(request);
}

static void show_wipe_page(page_transition transition) {
  const int bottom_reserved = ui.nav_height + gui2_pages::wipe_track_height() +
                              gui2_pages::wipe_hint_height(ui, strings().factory_reset_detail) +
                              ui.cards_top_gap * 3;
  create_page_scaffold(page_kind::WIPE, false, strings().wipe_title, "",
                       bottom_reserved, transition);

  gui2_pages::action_page_options action_options;
  action_options.content = main_content;
  action_options.metrics = &ui;
  action_options.strings = &strings();
  action_options.definition =
      &gui2_pages::action_definitions()[static_cast<int>(action_id::WIPE)];
  lv_obj_t* body = gui2_pages::build_action_page(action_options);
  if (body == nullptr) return;

  gui2_pages::wipe_page_options options;
  options.content = body;
  options.page_layer = page_layer;
  options.metrics = &ui;
  options.strings = &strings();
  options.option_event_callback = settings_option_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  options.advanced_target = &advanced_wipe_target;
  options.format_data_target = &format_data_target;
  options.has_data_media = wipe != nullptr && wipe->has_data_media();
  options.show_wipe_encryption =
      !options.has_data_media && decrypt != nullptr && decrypt->is_encrypted();
  options.wipe_encryption_target = &wipe_encryption_target;
  options.confirm = &page_state.wipe_confirm;
  options.confirm_callback = factory_reset_confirmed;
  gui2_pages::build_wipe_page(options);
}

static void show_advanced_wipe_page(page_transition transition) {
  const int track_height = gui2_pages::wipe_track_height();
  const int bottom_reserved = ui.nav_height + track_height + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::ADVANCED_WIPE, false, strings().advanced_wipe_title,
                       "", bottom_reserved, transition);

  wipe_targets = wipe == nullptr ? std::vector<gui2_backend::wipe_target>() : wipe->targets();
  for (bool& selected : page_state.wipe_selected) selected = false;
  if (refreshing_partition_list)
    for (size_t i = 0; i < wipe_targets.size() && i < std::size(page_state.wipe_selected); ++i)
      page_state.wipe_selected[i] = refreshing_partition_choices[wipe_targets[i].mount_point];
  page_state.wipe_target_count = std::min(wipe_targets.size(), std::size(page_state.wipe_selected));

  gui2_pages::advanced_wipe_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.targets = wipe_targets.data();
  options.target_count = page_state.wipe_target_count;
  options.selected = page_state.wipe_selected;
  options.option_event_callback = wipe_selection_event_cb;
  options.target_indices = row_indices(std::size(page_state.wipe_selected));
  options.repair_callback = wipe_repair_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  gui2_pages::build_advanced_wipe_page(options);

  const int page_height = ui.height - ui.status_height - ui.nav_height;
  page_state.wipe_confirm.create(page_layer, ui, ui.content_left,
                                 page_height - track_height - ui.cards_top_gap, ui.content_width,
                                 track_height, strings().swipe_wipe, advanced_wipe_confirmed,
                                 nullptr);
}

static bool format_data_ready(void) {
  lv_obj_t* input = page_state.format_data_input;
  if (input == nullptr) return false;
  const char* text = lv_textarea_get_text(input);
  return text != nullptr && std::string(text) == "yes";
}

static void format_data_input_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  lv_obj_t* track = page_state.format_data_track;
  if (track == nullptr) return;

  page_state.format_data_confirm.set_enabled(format_data_ready());
}

static void format_data_slide_confirmed(void*) {
  if (!format_data_ready()) {
    page_state.format_data_confirm.reset();
    return;
  }
  format_data_confirmed(nullptr);
}

static void decrypt_attempt(const std::string& password) {
  if (decrypt == nullptr || password.empty() || !decrypt->start(password)) return;
  page_state.decrypt_refreshing = false;
  if (decrypt->kind() == gui2_backend::lock_kind::PIN && page_state.decrypt_input != nullptr)
    lv_obj_add_state(page_state.decrypt_input, LV_STATE_DISABLED);
  if (page_state.decrypt_status != nullptr) {
    lv_label_set_text(page_state.decrypt_status, strings().decrypting);
    lv_obj_set_style_text_color(page_state.decrypt_status, ui.primary_text, LV_PART_MAIN);
  }
  // Keep the prompt in place until the attempt finishes.
  page_state.decrypt_prompt_ms = std::max<uint64_t>(1, monotonic_ms());
}

static void poll_decrypt_console(void) {
  poll_progress_console(page_state.decrypt_progress.console, page_state.decrypt_console,
                        page_state.decrypt_console_armed);
}

static void refresh_decrypt_progress(void) {
  if (decrypt == nullptr || page_state.decrypt_during_startup) return;
  const auto state = decrypt->state();
  if (page_router.current() == page_kind::DECRYPT &&
      decrypt->kind() == gui2_backend::lock_kind::PIN) {
    if (state == gui2_backend::decrypt_state::DONE) {
      if (page_state.decrypt_keyboard_closing_ms == 0) {
        page_state.decrypt_keyboard_closing_ms = std::max<uint64_t>(1, monotonic_ms());
        lv_label_set_text(page_state.decrypt_status, strings().decrypt_complete);
        page_state.decrypt_keyboard_widget.hide(true);
        return;
      }
      if (monotonic_ms() - page_state.decrypt_keyboard_closing_ms < 180) return;
    } else if (state == gui2_backend::decrypt_state::FAILED) {
      decrypt->acknowledge();
      page_state.decrypt_prompt_ms = 0;
      page_state.decrypt_failed = true;
      if (page_state.decrypt_input != nullptr) {
        lv_obj_remove_state(page_state.decrypt_input, LV_STATE_DISABLED);
        lv_textarea_set_text(page_state.decrypt_input, "");
      }
      lv_label_set_text(page_state.decrypt_status, strings().decrypt_failed);
      lv_obj_set_style_text_color(page_state.decrypt_status, ui.danger, LV_PART_MAIN);
      return;
    }
  }

  gui2_pages::operation_status progress;
  progress.total = 0;  // the attempt cannot report how far along it is
  if (page_state.decrypt_refreshing) progress.items = {strings().refreshing_sizes};
  switch (state) {
    case gui2_backend::decrypt_state::DONE:
      progress.state = gui2_pages::operation_state::DONE;
      break;
    case gui2_backend::decrypt_state::FAILED:
      progress.state = gui2_pages::operation_state::FAILED;
      break;
    default:
      progress.state = gui2_pages::operation_state::RUNNING;
      break;
  }

  gui2_pages::operation_labels labels;
  labels.running =
      page_state.decrypt_refreshing ? strings().refreshing_sizes : strings().decrypting;
  labels.done =
      page_state.decrypt_refreshing ? strings().refresh_sizes_done : strings().decrypt_complete;
  labels.failed = strings().decrypt_failed;
  gui2_pages::update_progress(&page_state.decrypt_progress, labels, progress);

  if (state == gui2_backend::decrypt_state::RUNNING) {
    page_state.decrypt_prompt_ms = 0;
    return;
  }

  const bool succeeded = page_state.decrypt_refreshing || state == gui2_backend::decrypt_state::DONE;
  if (succeeded && startup != nullptr &&
      startup->status().pause == gui2_backend::startup_pause::DECRYPT) {
    // Legacy leaves the page with tw_page_done and lets startup go on; the
    // rest of it may still show a page, and home comes when it is done.
    page_state.decrypt_during_startup = true;
    startup->finish_decrypt();
    return;
  }

  const bool refreshing = page_state.decrypt_refreshing;
  decrypt->acknowledge();
  page_state.decrypt_prompt_ms = 0;
  page_state.decrypt_refreshing = false;
  if (refreshing || state == gui2_backend::decrypt_state::DONE) {
    page_state.decrypt_failed = false;
    navigate_to(page_kind::HOME, nullptr, page_transition::FADE);
  } else {
    page_state.decrypt_failed = true;
    navigate_to(page_kind::DECRYPT, nullptr, page_transition::REPLACE);
  }
}

static void show_decrypt_progress_page(page_transition transition) {
  create_page_scaffold(page_kind::DECRYPT_PROGRESS, false, strings().decrypt_title,
                       strings().decrypting, gui2_core::navigation_safe_area(), transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text =
      page_state.decrypt_refreshing ? strings().refreshing_sizes : strings().decrypting;
  options.subtitle = page_summary;
  options.task_layout = page_state.decrypt_refreshing;
  if (page_state.decrypt_refreshing) lv_obj_set_hidden(page_summary, true);
  options.log_title = strings().console_title;
  page_state.decrypt_progress = gui2_pages::build_progress_page(options);
  if (page_state.decrypt_refreshing && page_state.decrypt_progress.elapsed != nullptr)
    lv_obj_set_hidden(page_state.decrypt_progress.elapsed, true);
  gui2_pages::console_window_reset(&page_state.decrypt_console);
  page_state.decrypt_console_armed = false;
  page_state.decrypt_last_poll_ms = 0;
  refresh_decrypt_progress();
}

static void decrypt_pattern_complete(const std::string& passphrase, void*) {
  decrypt_attempt(passphrase);
}

static void decrypt_pattern_dot(void*) {
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void decrypt_accept_cb(void*) {
  lv_obj_t* input = page_state.decrypt_input;
  if (input == nullptr) return;
  const char* text = lv_textarea_get_text(input);
  if (decrypt == nullptr || decrypt->kind() != gui2_backend::lock_kind::PIN)
    page_state.decrypt_keyboard_widget.hide();
  decrypt_attempt(text == nullptr ? std::string() : std::string(text));
}

static void keyboard_feedback_cb(void*) {
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::KEYBOARD);
}

static void decrypt_language_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) ||
      page_state.decrypt_prompt_ms != 0 || page_state.decrypt_during_startup) return;
  page_state.language_from_decrypt = true;
  navigate_to(page_kind::LANGUAGE);
}

// TWRP's default password, as Decrypt_Data uses it at startup.
static constexpr const char* kDefaultCryptoPassword = "!";

static bool data_locked(void) {
  return decrypt != nullptr && decrypt->is_encrypted() &&
         (settings == nullptr || settings->get_int("tw_is_fbe", 0) != 0 ||
          settings->get_int("tw_is_decrypted", 0) == 0);
}

static void enter_decrypt_flow(page_transition transition) {
  if (decrypt == nullptr) return;
  navigate_to(page_kind::DECRYPT, nullptr, transition);
}

// The legacy "Decrypt Data" button.
static void home_notice_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (decrypt != nullptr) decrypt->select_user();
  page_state.decrypt_failed = false;
  enter_decrypt_flow(page_transition::PUSH);
}

static std::vector<gui2_backend::backup_target> backup_targets;
static std::vector<gui2_backend::mount_target> mount_targets;
static std::vector<gui2_backend::restore_backup> restore_backups;
static std::vector<gui2_backend::restore_target> restore_targets;
static constexpr int kBackupCompressTarget = 100;
static constexpr int kBackupSkipDigestTarget = 101;
static constexpr int kRestoreSkipDigestTarget = 111;
static constexpr int kRestoreRenameTarget = 112;
static constexpr int kRestoreDeleteTarget = 113;
static constexpr int kBackupEncryptTarget = 103;
static constexpr int kBackupFreeSpaceTarget = 104;
static constexpr int kMountSystemTarget = 102;

// What legacy asked on its multiuser_warning and restore_keymaster pages.
static void add_backup_tips(lv_obj_t* body, bool restoring) {
  const auto add = [&](const char* text) {
    gui2_components::create_tip_card(body, ui, text, ui.warning, ui.warning_surface);
  };
  if (tools != nullptr && tools->users_locked()) add(strings().multiuser_body);
  if (restoring && decrypt != nullptr && decrypt->kind() != gui2_backend::lock_kind::DEFAULT)
    add(strings().restore_lock_tip);
}

static void backup_selection_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (index == nullptr || toggle == nullptr) return;
  if (*index < 0 || static_cast<size_t>(*index) >= std::size(page_state.backup_selected)) return;

  page_state.backup_selected[*index] = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  std::string list;
  for (size_t i = 0; i < backup_targets.size() && i < std::size(page_state.backup_selected); ++i)
    if (page_state.backup_selected[i]) list += backup_targets[i].mount_point + ";";
  if (settings != nullptr) settings->set("tw_backup_list", list);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void backup_option_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* target = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (target == nullptr || toggle == nullptr) return;

  const bool checked = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  const char* value = checked ? "1" : "0";
  if (settings != nullptr && *target == kBackupCompressTarget)
    settings->set("tw_use_compression", value);
  else if (settings != nullptr && *target == kBackupSkipDigestTarget)
    settings->set("tw_skip_digest_generate", value);
  else if (settings != nullptr && *target == kBackupFreeSpaceTarget)
    settings->set("tw_disable_free_space", value);
  else if (*target == kBackupEncryptTarget) {
    page_state.backup_encrypt = checked;
    gui2_pages::show_backup_password(page_state.backup_view, checked);
  }
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void backup_tab_changed(size_t index, void*) {
  page_state.backup_active_tab = index;
  gui2_pages::show_backup_tab(page_state.backup_view, index);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static std::string textarea_text(lv_obj_t* input) {
  const char* text = input == nullptr ? nullptr : lv_textarea_get_text(input);
  return text == nullptr ? std::string() : std::string(text);
}

static constexpr const char* kAutoBackupName = "(Auto Generate)";

// backupname1: opening the name with "(Auto Generate)" in it generates one.
static void backup_name_focus_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_FOCUSED || backup == nullptr) return;
  lv_obj_t* input = page_state.backup_view.name_input;
  if (input == nullptr || !textarea_text(input).empty()) return;
  lv_textarea_set_text(input, backup->generate_name().c_str());
}

static void backup_append_date_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || backup == nullptr)
    return;
  lv_obj_t* input = page_state.backup_view.name_input;
  if (input == nullptr) return;
  lv_textarea_set_text(input, backup->append_date(textarea_text(input)).c_str());
}

static void backup_select_storage_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  page_state.backup_name = textarea_text(page_state.backup_view.name_input);
  page_state.select_storage_back = page_kind::BACKUP;
  navigate_to(page_kind::SELECT_STORAGE);
}

// "Refresh Sizes" runs refreshsizes and comes back to the page it was on.
static void backup_refresh_sizes_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || tools == nullptr ||
      page_router.current() != page_kind::BACKUP)
    return;
  page_state.backup_name = textarea_text(page_state.backup_view.name_input);
  tool_request request;
  request.job = gui2_backend::tool_job::REFRESH_SIZES;
  request.title = strings().refresh_sizes_button;
  request.running = strings().refreshing_sizes;
  request.done = strings().refresh_sizes_done;
  request.back = { page_kind::BACKUP };
  request.after = { page_kind::BACKUP };
  if (!tools->start(request.job, request.target, request.value)) return;
  tool_job_request = request;
  navigate_to(page_kind::TOOL_PROGRESS, nullptr, page_transition::PUSH);
}

static void backup_confirmed(void*) {
  if (backup == nullptr || settings == nullptr) return;

  const std::string name = textarea_text(page_state.backup_view.name_input);
  page_state.backup_name = name;
  settings->set("tw_backup_name", name.empty() ? kAutoBackupName : name);

  // checkbackuppassword: the two entries have to agree.
  if (page_state.backup_encrypt) {
    const std::string password = textarea_text(page_state.backup_view.password_input);
    const std::string again = textarea_text(page_state.backup_view.password_confirm_input);
    if (password.empty() || password != again) {
      settings->set("tw_encrypt_backup", "0");
      page_state.backup_password_mismatch = true;
      page_state.backup_active_tab = 1;
      navigate_to(page_kind::BACKUP, nullptr, page_transition::REPLACE);
      return;
    }
    settings->set("tw_backup_password", password);
    settings->set("tw_encrypt_backup", "1");
  } else {
    settings->set("tw_encrypt_backup", "0");
  }
  page_state.backup_password_mismatch = false;

  if (!backup->start()) {
    page_state.backup_confirm.reset();
    return;
  }
  page_state.backup_name.clear();
  page_state.backup_encrypt = false;
  navigate_to(page_kind::BACKUP_PROGRESS, nullptr, page_transition::PUSH);
}

// backup_options: setbootslot A or B, then back to the options.
static void backup_set_slot(gui2_backend::boot_slot slot) {
  if (reboot == nullptr) return;
  page_state.backup_name = textarea_text(page_state.backup_view.name_input);
  reboot->set_active_slot(slot);
  page_state.backup_active_tab = 1;
  navigate_to(page_kind::BACKUP, nullptr, page_transition::REPLACE);
}

static void backup_slot_a_cb(lv_event_t* event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED && accept_click(event))
    backup_set_slot(gui2_backend::boot_slot::A);
}

static void backup_slot_b_cb(lv_event_t* event) {
  if (lv_event_get_code(event) == LV_EVENT_CLICKED && accept_click(event))
    backup_set_slot(gui2_backend::boot_slot::B);
}

static void backup_cancel_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (backup != nullptr) backup->cancel();
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static bool system_ro_never_show = false;
static std::string mount_feedback;
static bool mount_feedback_failed = false;
static uint32_t mount_feedback_finished_ms = 0;
static bool mount_pending = false;
static std::string pending_mount_path;
static std::string pending_mount_name;
static bool pending_mount_wanted = false;
static gui2_app::storage_task mount_task;
static bool storage_select_pending = false;
static std::string storage_error;
static lv_obj_t* storage_busy_overlay = nullptr;

static void show_storage_busy(const std::string& message) {
  storage_busy_overlay = lv_obj_create(lv_layer_top());
  lv_obj_set_size(storage_busy_overlay, ui.width, ui.height);
  lv_obj_set_pos(storage_busy_overlay, 0, 0);
  lv_obj_set_style_bg_color(storage_busy_overlay, ui.scrim, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(storage_busy_overlay, LV_OPA_70, LV_PART_MAIN);
  lv_obj_set_style_border_width(storage_busy_overlay, 0, LV_PART_MAIN);
  gui2_core::disable_scrolling(storage_busy_overlay);
  lv_obj_set_clickable(storage_busy_overlay, true);
  lv_obj_t* label = lv_label_create(storage_busy_overlay);
  lv_label_set_text(label, message.c_str());
  lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(label, ui.content_width);
  lv_obj_set_style_text_font(label, ui.text_font, LV_PART_MAIN);
  lv_obj_set_style_text_color(label, ui.primary_text, LV_PART_MAIN);
  lv_obj_center(label);
}

static void refresh_mount_rows() {
  if (page_router.current() != page_kind::MOUNT) return;
  const int scroll = lv_obj_get_scroll_y(main_content);
  for (size_t i = 0; i < mount_view.rows.size() && i < mount_targets.size(); ++i) {
    const auto& row = mount_view.rows[i];
    if (row.toggle == nullptr || row.feedback == nullptr) continue;
    lv_obj_set_state(row.toggle, LV_STATE_CHECKED, mount_targets[i].mounted);
    lv_obj_set_state(row.toggle, LV_STATE_DISABLED, mount_pending);
    const bool visible = !mount_feedback.empty() &&
                         mount_targets[i].mount_point == pending_mount_path;
    lv_label_set_text(row.feedback, visible ? mount_feedback.c_str() : "");
    lv_obj_set_style_text_color(row.feedback, mount_feedback_failed ? ui.danger :
                                   (!mount_pending && mount_targets[i].mounted ? ui.success : ui.secondary_text),
                               LV_PART_MAIN);
    lv_obj_set_hidden(row.feedback, !visible);
    lv_obj_t* text = lv_obj_get_parent(row.feedback);
    lv_obj_t* card = lv_obj_get_parent(text);
    lv_obj_update_layout(text);
    const int height = std::max(lv_obj_get_height(text) + gui2_core::card_inner_padding(),
                                lv_obj_get_height(row.toggle) + gui2_core::card_inner_padding());
    lv_obj_set_height(card, height);
    lv_obj_update_layout(card);
    lv_obj_set_y(text, (lv_obj_get_height(card) - lv_obj_get_height(text)) / 2);
    lv_obj_set_y(row.toggle, (lv_obj_get_height(card) - lv_obj_get_height(row.toggle)) / 2);
  }
  lv_obj_update_layout(main_content);
  lv_obj_scroll_to_y(main_content, scroll, LV_ANIM_OFF);
}

static void complete_mount_request() {
  bool ok = false;
  if (!mount_pending || !mount_task.take_result(&ok)) return;
  if (storage_busy_overlay != nullptr) lv_obj_delete(storage_busy_overlay);
  storage_busy_overlay = nullptr;
  mount_pending = false;
  if (storage_select_pending) {
    storage_select_pending = false;
    storage_error = ok ? std::string() : strings().fm_failed;
    navigate_to(ok ? page_state.select_storage_back : page_kind::SELECT_STORAGE,
                nullptr, ok ? page_transition::POP : page_transition::REPLACE);
    return;
  }
  mount_feedback = std::string(pending_mount_wanted
                                  ? (ok ? strings().mount_done : strings().mount_failed)
                                  : (ok ? strings().unmount_done : strings().unmount_failed)) +
                   ": " + pending_mount_name;
  mount_feedback_failed = !ok;
  mount_feedback_finished_ms = lv_tick_get();
  // Hotplug may have changed the target count or order while the worker ran.
  // Rebuild rows and their indices together from the published snapshot.
  if (page_router.current() == page_kind::MOUNT) {
    const int scroll = lv_obj_get_scroll_y(main_content);
    navigate_to(page_kind::MOUNT, nullptr, page_transition::REPLACE);
    lv_obj_update_layout(main_content);
    lv_obj_scroll_to_y(main_content, scroll, LV_ANIM_OFF);
  }
  if (ok && pending_mount_wanted && pending_mount_path == "/data" && data_locked()) {
    decrypt->select_user();
    page_state.decrypt_failed = false;
    enter_decrypt_flow(page_transition::PUSH);
  }
}

static void mount_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (index == nullptr || toggle == nullptr || mount == nullptr) return;

  const bool wanted = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  if (*index == kMountSystemTarget) {
    if (wanted && mount->system_needs_warning()) {
      page_state.system_ro_from_mount = true;
      system_ro_never_show =
          settings != nullptr && settings->get_int("tw_never_show_system_ro_page", 0) != 0;
      navigate_to(page_kind::SYSTEM_READ_ONLY, nullptr, page_transition::PUSH);
      return;
    }
    if (!mount->set_system_writable(wanted)) {
      if (wanted)
        lv_obj_remove_state(toggle, LV_STATE_CHECKED);
      else
        lv_obj_add_state(toggle, LV_STATE_CHECKED);
    }
    if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
    return;
  }

  if (*index < 0 || static_cast<size_t>(*index) >= mount_targets.size() || mount_pending) return;
  pending_mount_path = mount_targets[*index].mount_point;
  pending_mount_name = mount_targets[*index].name;
  pending_mount_wanted = wanted;
  mount_pending = true;
  mount_feedback_failed = false;
  mount_feedback = std::string(wanted ? strings().mount_running : strings().unmount_running) +
                   ": " + pending_mount_name;
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
  refresh_mount_rows();
  show_storage_busy(mount_feedback);
  mount_task.start([backend = mount, path = pending_mount_path, wanted] {
    return backend->set_mounted(path, wanted);
  });
}

static gui2_pages::backup_page_options backup_partition_options() {
  backup_targets = backup == nullptr ? std::vector<gui2_backend::backup_target>()
                                     : backup->targets();
  page_state.backup_target_count =
      std::min(backup_targets.size(), std::size(page_state.backup_selected));
  // GUIPartitionList::MatchList over tw_backup_list.
  const std::string selected_list =
      settings == nullptr ? std::string() : settings->get_string("tw_backup_list", "");
  for (size_t i = 0; i < page_state.backup_target_count; ++i)
    page_state.backup_selected[i] =
        (";" + selected_list).find(";" + backup_targets[i].mount_point + ";") != std::string::npos;
  if (refreshing_partition_list)
    for (size_t i = 0; i < page_state.backup_target_count; ++i) {
      const auto found = refreshing_partition_choices.find(backup_targets[i].mount_point);
      if (found != refreshing_partition_choices.end()) page_state.backup_selected[i] = found->second;
    }
  gui2_pages::backup_page_options options;
  options.metrics = &ui;
  options.strings = &strings();
  options.targets = backup_targets.data();
  options.target_count = page_state.backup_target_count;
  options.selected = page_state.backup_selected;
  options.target_indices = row_indices(std::size(page_state.wipe_selected));
  options.selection_callback = backup_selection_event_cb;
  options.select_storage_callback = backup_select_storage_cb;
  options.refresh_sizes_callback = backup_refresh_sizes_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  return options;
}

static void show_backup_page(page_transition transition) {
  const int track_height = gui2_pages::wipe_track_height();
  const int bottom_reserved = ui.nav_height + track_height + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::BACKUP, false, strings().backup_title, "",
                       bottom_reserved, transition);

  if (page_state.backup_name.empty() && settings != nullptr) {
    const std::string name = settings->get_string("tw_backup_name", kAutoBackupName);
    if (name != kAutoBackupName) page_state.backup_name = name;
  }

  gui2_pages::action_page_options action_options;
  action_options.content = main_content;
  action_options.metrics = &ui;
  action_options.strings = &strings();
  action_options.definition =
      &gui2_pages::action_definitions()[static_cast<int>(action_id::BACKUP)];
  lv_obj_t* action_body = gui2_pages::build_action_page(action_options);
  if (action_body == nullptr) return;
  add_backup_tips(action_body, false);

  auto options = backup_partition_options();
  options.content = action_body;
  options.page_layer = page_layer;
  options.overlay_layer = lv_layer_top();
  options.name = page_state.backup_name.c_str();
  options.name_focus_callback = backup_name_focus_cb;
  options.append_date_callback = backup_append_date_cb;
  const auto flag = [](const char* key) {
    return settings != nullptr && settings->get_int(key, 0) != 0;
  };
  options.compress = flag("tw_use_compression");
  options.skip_digest = flag("tw_skip_digest_generate");
  options.disable_free_space = flag("tw_disable_free_space");
  options.compress_target = &kBackupCompressTarget;
  options.skip_digest_target = &kBackupSkipDigestTarget;
  options.disable_free_space_target = &kBackupFreeSpaceTarget;
  options.password_mismatch = page_state.backup_password_mismatch;
  static std::string backup_slot_text;
  if (reboot != nullptr && reboot->capabilities().boot_slots && !reboot->active_slot().empty()) {
    backup_slot_text = format_text(strings().backup_slot_label, reboot->active_slot());
    options.slot_label = backup_slot_text.c_str();
    options.slot_a_callback = backup_slot_a_cb;
    options.slot_b_callback = backup_slot_b_cb;
  }
  options.encrypt = page_state.backup_encrypt;
  options.encrypt_target = &kBackupEncryptTarget;
  options.option_callback = backup_option_event_cb;
  options.keyboard = &page_state.backup_keyboard_widget;
  options.key_callback = keyboard_feedback_cb;
  options.tabs = &page_state.backup_tabs;
  options.tab_callback = backup_tab_changed;
  options.active_tab = page_state.backup_active_tab;
  options.confirm = &page_state.backup_confirm;
  options.confirm_callback = backup_confirmed;
  page_state.backup_view = gui2_pages::build_backup_page(options);
}

static void poll_backup_console(void) {
  if (console == nullptr || page_state.backup_progress.console.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  const size_t total = console->fetch(page_state.backup_console_consumed, &lines);
  page_state.backup_console_consumed = total;
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.backup_progress.console, ui, lines);
  gui2_pages::scroll_console_to_end(page_state.backup_progress.console);
}

static void refresh_backup_progress(void) {
  if (backup == nullptr) return;
  const auto status = backup->status();

  gui2_pages::operation_status progress;
  progress.total = 0;  // Run_Backup does not report step counts from outside
  switch (status.state) {
    case gui2_backend::backup_state::DONE:
      progress.state = gui2_pages::operation_state::DONE;
      break;
    case gui2_backend::backup_state::FAILED:
    case gui2_backend::backup_state::CANCELLED:
      progress.state = gui2_pages::operation_state::FAILED;
      break;
    default:
      progress.state = gui2_pages::operation_state::RUNNING;
      break;
  }

  gui2_pages::operation_labels labels;
  labels.running = status.detail.empty() ? strings().backing_up : status.detail.c_str();
  labels.done = strings().backup_complete;
  labels.failed = status.state == gui2_backend::backup_state::CANCELLED
                      ? strings().backup_cancelled
                      : strings().backup_failed;
  gui2_pages::update_progress(&page_state.backup_progress, labels, progress);
}

static void show_backup_progress_page(page_transition transition) {
  create_page_scaffold(page_kind::BACKUP_PROGRESS, false, strings().backup_title,
                       strings().backing_up,
                       gui2_pages::progress_actions_height(ui), transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = strings().backing_up;
  options.subtitle = page_summary;
  add_progress_actions(&options);
  options.running_action = { strings().cancel, backup_cancel_cb };
  page_state.backup_progress = gui2_pages::build_progress_page(options);
  page_state.backup_console_consumed = 0;
  page_state.backup_last_poll_ms = 0;
  poll_backup_console();
  refresh_backup_progress();
}

static void restore_select_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || restore == nullptr) return;
  if (*index < 0 || static_cast<size_t>(*index) >= restore_backups.size()) return;

  page_state.restore_path = restore_backups[*index].path;
  page_state.restore_name = restore_backups[*index].name;
  if (!restore->open(page_state.restore_path)) return;
  // A freshly opened folder starts with everything it holds selected, the way
  // the legacy UI fills tw_restore_selected.
  for (bool& selected : page_state.restore_selected) selected = true;
  page_state.restore_active_tab = 0;
  page_state.restore_wrong_password = false;
  navigate_to(page_kind::RESTORE, nullptr, page_transition::PUSH);
}

static void restore_selection_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (index == nullptr || toggle == nullptr) return;
  if (*index < 0 || static_cast<size_t>(*index) >= std::size(page_state.restore_selected)) return;

  page_state.restore_selected[*index] = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void restore_option_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (toggle == nullptr) return;
  // "Enable Digest Verification of Backup Files" is tw_skip_digest_check.
  if (settings != nullptr)
    settings->set("tw_skip_digest_check", lv_obj_has_state(toggle, LV_STATE_CHECKED) ? "1" : "0");
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void restore_tab_changed(size_t index, void*) {
  page_state.restore_active_tab = index;
  gui2_pages::show_restore_tab(page_state.restore_view, index);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void restore_confirmed(void*) {
  if (restore == nullptr) return;

  std::vector<std::string> selected;
  for (size_t i = 0; i < restore_targets.size() && i < std::size(page_state.restore_selected);
       ++i) {
    if (page_state.restore_selected[i]) selected.push_back(restore_targets[i].mount_point);
  }
  if (selected.empty()) {
    page_state.restore_confirm.reset();
    return;
  }

  // An encrypted folder has to open before anything is written back, so a bad
  // password costs nothing but the message.
  if (restore->encrypted()) {
    std::string password;
    if (page_state.restore_view.password_input != nullptr) {
      const char* text = lv_textarea_get_text(page_state.restore_view.password_input);
      if (text != nullptr) password = text;
    }
    if (!restore->unlock(password)) {
      page_state.restore_wrong_password = true;
      page_state.restore_confirm.reset();
      navigate_to(page_kind::RESTORE, nullptr, page_transition::NONE);
      return;
    }
    page_state.restore_wrong_password = false;
  }
  if (!restore->start(selected)) {
    page_state.restore_confirm.reset();
    return;
  }
  navigate_to(page_kind::RESTORE_PROGRESS, nullptr, page_transition::PUSH);
}

static void restore_select_storage_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  page_state.select_storage_back = page_kind::RESTORE_LIST;
  navigate_to(page_kind::SELECT_STORAGE);
}

static void show_restore_list_page(page_transition transition) {
  create_page_scaffold(page_kind::RESTORE_LIST, false, strings().restore_title,
                       "", 0, transition);

  lv_obj_set_scrollbar_mode(main_content, LV_SCROLLBAR_MODE_OFF);
  restore_backups = restore == nullptr ? std::vector<gui2_backend::restore_backup>()
                                       : restore->backups();

  gui2_pages::action_page_options action_options;
  action_options.content = main_content;
  action_options.metrics = &ui;
  action_options.strings = &strings();
  action_options.definition =
      &gui2_pages::action_definitions()[static_cast<int>(action_id::RESTORE)];
  lv_obj_t* action_body = gui2_pages::build_action_page(action_options);
  if (action_body == nullptr) return;
  add_backup_tips(action_body, true);

  gui2_pages::restore_list_page_options options;
  options.content = action_body;
  options.metrics = &ui;
  options.strings = &strings();
  options.backups = restore_backups.data();
  options.backup_count = restore_backups.size();
  options.backup_indices = row_indices(restore_backups.size());
  options.select_callback = restore_select_event_cb;
  options.select_storage_callback = restore_select_storage_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  gui2_pages::build_restore_list_page(options);
}

static gui2_pages::restore_page_options restore_partition_options() {
  restore_targets = restore == nullptr ? std::vector<gui2_backend::restore_target>()
                                       : restore->targets();
  page_state.restore_target_count =
      std::min(restore_targets.size(), std::size(page_state.restore_selected));
  if (refreshing_partition_list)
    for (size_t i = 0; i < page_state.restore_target_count; ++i) {
      const auto found = refreshing_partition_choices.find(restore_targets[i].mount_point);
      page_state.restore_selected[i] = found == refreshing_partition_choices.end() || found->second;
    }
  gui2_pages::restore_page_options options;
  options.metrics = &ui;
  options.strings = &strings();
  options.targets = restore_targets.data();
  options.target_count = page_state.restore_target_count;
  options.selected = page_state.restore_selected;
  options.target_indices = row_indices(std::size(page_state.wipe_selected));
  options.selection_callback = restore_selection_event_cb;
  return options;
}

static void show_restore_page(page_transition transition) {
  const int track_height = gui2_pages::wipe_track_height();
  const int bottom_reserved = ui.nav_height + track_height + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::RESTORE, false, strings().restore_title,
                       page_state.restore_name.c_str(), bottom_reserved, transition);

  auto options = restore_partition_options();
  options.content = main_content;
  options.page_layer = page_layer;
  options.overlay_layer = lv_layer_top();
  options.check_digest = settings != nullptr && settings->get_int("tw_skip_digest_check", 0) != 0;
  options.check_digest_target = &kRestoreSkipDigestTarget;
  options.wrong_password = page_state.restore_wrong_password;
  options.option_callback = restore_option_event_cb;
  options.encrypted = restore != nullptr && restore->encrypted();
  options.keyboard = &page_state.restore_keyboard_widget;
  options.key_callback = keyboard_feedback_cb;
  options.tabs = &page_state.restore_tabs;
  options.tab_callback = restore_tab_changed;
  options.active_tab = page_state.restore_active_tab;
  options.confirm = &page_state.restore_confirm;
  options.confirm_callback = restore_confirmed;
  options.manage_callback = restore_manage_event_cb;
  options.rename_target = &kRestoreRenameTarget;
  options.delete_target = &kRestoreDeleteTarget;
  options.press_guard_callback = press_cancel_guard_cb;
  page_state.restore_view = gui2_pages::build_restore_page(options);
}

static void poll_restore_console(void) {
  if (console == nullptr || page_state.restore_progress.console.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  const size_t total = console->fetch(page_state.restore_console_consumed, &lines);
  page_state.restore_console_consumed = total;
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.restore_progress.console, ui, lines);
  gui2_pages::scroll_console_to_end(page_state.restore_progress.console);
}

static void refresh_restore_progress(void) {
  if (restore == nullptr) return;
  const auto status = restore->status();

  gui2_pages::operation_status progress;
  progress.total = 0;  // Run_Restore does not report step counts from outside
  switch (status.state) {
    case gui2_backend::restore_state::DONE:
      progress.state = gui2_pages::operation_state::DONE;
      break;
    case gui2_backend::restore_state::FAILED:
      progress.state = gui2_pages::operation_state::FAILED;
      break;
    default:
      progress.state = gui2_pages::operation_state::RUNNING;
      break;
  }

  gui2_pages::operation_labels labels;
  labels.running = status.detail.empty() ? strings().restoring : status.detail.c_str();
  labels.done = strings().restore_complete;
  labels.failed = strings().restore_failed;
  gui2_pages::update_progress(&page_state.restore_progress, labels, progress);
}

static void show_restore_progress_page(page_transition transition) {
  create_page_scaffold(page_kind::RESTORE_PROGRESS, false, strings().restore_title,
                       strings().restoring,
                       gui2_pages::progress_actions_height(ui), transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = strings().restoring;
  options.subtitle = page_summary;
  add_progress_actions(&options);
  page_state.restore_progress = gui2_pages::build_progress_page(options);
  page_state.restore_console_consumed = 0;
  page_state.restore_last_poll_ms = 0;
  poll_restore_console();
  refresh_restore_progress();
}

// ---- Legacy tools ------------------------------------------------------------
static std::string format_text(const char* format, const std::string& first,
                               const std::string& second) {
  char buffer[512];
  std::snprintf(buffer, sizeof(buffer), format, first.c_str(), second.c_str());
  return buffer;
}

static gui2_pages::page_request page_at(page_kind page, const void* payload = nullptr) {
  return { page, payload, page_transition::POP };
}

static const void* advanced_definition(void) {
  return &gui2_pages::action_definitions()[static_cast<int>(action_id::ADVANCED)];
}

static void create_bottom_swipe(gui2_components::swipe_slider* slider, const char* text,
                                gui2_components::swipe_complete_callback callback, bool danger) {
  const int track_height = gui2_pages::wipe_track_height();
  slider->create(page_layer, ui, ui.content_left,
                 ui.height - ui.status_height - ui.nav_height - track_height - ui.cards_top_gap,
                 ui.content_width, track_height, text, callback, nullptr);
  slider->set_danger(danger);
}

static int bottom_swipe_reserved(void) {
  return ui.nav_height + gui2_pages::wipe_track_height() + ui.cards_top_gap * 2;
}

static void open_tool_confirm(const tool_request& request) {
  tool_job_request = request;
  navigate_to(page_kind::TOOL_CONFIRM, nullptr, page_transition::PUSH);
}

static void start_tool_job(gui2_components::swipe_slider* slider) {
  if (tool_job_request.wipe_start != nullptr) {
    if (!tool_job_request.wipe_start()) {
      slider->reset();
      return;
    }
    navigate_to(page_kind::WIPE_PROGRESS, nullptr, page_transition::PUSH);
    return;
  }
  if (tools == nullptr ||
      !tools->start(tool_job_request.job, tool_job_request.target, tool_job_request.value)) {
    slider->reset();
    return;
  }
  navigate_to(page_kind::TOOL_PROGRESS, nullptr, page_transition::PUSH);
}

static void tool_confirmed(void*) {
  start_tool_job(&page_state.tool_confirm);
}

static void tool_check_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED || settings == nullptr ||
      tool_job_request.check_variable == nullptr)
    return;
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  settings->set(tool_job_request.check_variable,
                toggle != nullptr && lv_obj_has_state(toggle, LV_STATE_CHECKED) ? "1" : "0");
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void show_tool_confirm_page(page_transition transition) {
  create_page_scaffold(page_kind::TOOL_CONFIRM, false, tool_job_request.title.c_str(),
                       tool_job_request.summary.c_str(), bottom_swipe_reserved(), transition);
  if (!tool_job_request.text.empty()) {
    gui2_pages::confirm_page_options options;
    options.content = main_content;
    options.metrics = &ui;
    options.text = tool_job_request.text.c_str();
    options.tone = tool_job_request.tone;
    gui2_pages::build_confirm_page(options);
  }
  if (tool_job_request.check_variable != nullptr) {
    // GUICheckbox: a variable that does not exist yet starts at 0.
    if (settings != nullptr && settings->get_string(tool_job_request.check_variable, "").empty())
      settings->set(tool_job_request.check_variable, "0");
    gui2_components::create_check_row(
        main_content, ui, tool_job_request.check_label,
        settings != nullptr && settings->get_int(tool_job_request.check_variable, 0) != 0,
        tool_check_event_cb, nullptr);
  }
  create_bottom_swipe(&page_state.tool_confirm, tool_job_request.swipe, tool_confirmed,
                      tool_job_request.tone == gui2_pages::confirm_tone::DANGER);
}

static void poll_tool_console(void) {
  if (console == nullptr || page_state.tool_progress.console.body == nullptr) return;
  std::vector<gui2_backend::console_line> lines;
  page_state.tool_console_consumed = console->fetch(page_state.tool_console_consumed, &lines);
  if (lines.empty()) return;
  gui2_pages::append_console_lines(&page_state.tool_progress.console, ui, lines);
  gui2_pages::scroll_console_to_end(page_state.tool_progress.console);
}

static void refresh_tool_progress(void) {
  if (tools == nullptr) return;
  gui2_pages::operation_status progress;
  progress.total = 0;
  switch (tools->status()) {
    case gui2_backend::tool_state::DONE:
      progress.state = gui2_pages::operation_state::DONE;
      break;
    case gui2_backend::tool_state::IDLE:
    case gui2_backend::tool_state::FAILED:
      progress.state = gui2_pages::operation_state::FAILED;
      break;
    case gui2_backend::tool_state::RUNNING:
      progress.state = gui2_pages::operation_state::RUNNING;
      break;
  }
  gui2_pages::operation_labels labels;
  labels.running = tool_job_request.running;
  labels.done = tool_job_request.done;
  labels.failed = strings().operation_failed;
  gui2_pages::update_progress(&page_state.tool_progress, labels, progress);
}

static void show_tool_progress_page(page_transition transition) {
  create_page_scaffold(page_kind::TOOL_PROGRESS, false, tool_job_request.title.c_str(),
                       tool_job_request.running, gui2_pages::progress_actions_height(ui),
                       transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = tool_job_request.running;
  options.subtitle = page_summary;
  add_progress_actions(&options);
  page_state.tool_progress = gui2_pages::build_progress_page(options);
  page_state.tool_console_consumed = 0;
  page_state.tool_last_poll_ms = 0;
  poll_tool_console();
  refresh_tool_progress();
}

// Advanced wipe -> partition options -> change file system.
static gui2_backend::partition_details partition_info;
static constexpr int kPartitionRepair = 0;
static constexpr int kPartitionResize = 1;
static constexpr int kPartitionChange = 2;
static constexpr int change_fs_indices[6] = { 0, 1, 2, 3, 4, 5 };
static std::string change_fs_summary;
static std::string change_fs_swipe;

// checkpartitionlist: these rows are not partitions and do not count.
static bool counts_as_partition(const std::string& mount_point) {
  return mount_point != "DALVIK" && mount_point != "INTERNAL" && mount_point != "/and-sec";
}

static void wipe_repair_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  std::string chosen;
  int count = 0;
  for (size_t i = 0; i < wipe_targets.size() && i < std::size(page_state.wipe_selected); ++i) {
    if (!page_state.wipe_selected[i] || !counts_as_partition(wipe_targets[i].mount_point))
      continue;
    ++count;
    chosen = wipe_targets[i].mount_point;
  }
  if (count != 1) {
    // Rebuilding the page would clear the ticks, so only the detail changes.
    auto* card = static_cast<lv_obj_t*>(lv_event_get_current_target(event));
    lv_obj_t* detail = card == nullptr ? nullptr : lv_obj_get_child(lv_obj_get_child(card, 0), 1);
    if (detail != nullptr) {
      lv_label_set_text(detail, count == 0 ? strings().repair_change_hint
                                           : strings().repair_change_invalid);
      lv_obj_set_style_text_color(detail, ui.danger, LV_PART_MAIN);
    }
    return;
  }
  page_state.partition_mount_point = chosen;
  navigate_to(page_kind::PARTITION_OPTIONS);
}

static void partition_action_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* action = static_cast<const int*>(lv_event_get_user_data(event));
  if (action == nullptr) return;
  if (*action == kPartitionChange) {
    page_state.change_fs_selected = -1;
    navigate_to(page_kind::CHANGE_FS);
    return;
  }
  const bool repair = *action == kPartitionRepair;
  tool_request request;
  request.job = repair ? gui2_backend::tool_job::REPAIR : gui2_backend::tool_job::RESIZE;
  request.target = partition_info.mount_point;
  request.title = repair ? strings().repair_fs : strings().resize_fs;
  request.summary = partition_info.name;
  request.text = format_text(repair ? strings().repair_confirm : strings().resize_confirm,
                             partition_info.name);
  request.swipe = repair ? strings().swipe_repair : strings().swipe_resize;
  request.running = repair ? strings().repairing : strings().resizing;
  request.done = repair ? strings().repair_complete : strings().resize_complete;
  request.back = request.after = page_at(page_kind::PARTITION_OPTIONS);
  open_tool_confirm(request);
}

static void show_partition_options_page(page_transition transition) {
  partition_info = {};
  if (tools != nullptr) tools->details(page_state.partition_mount_point, &partition_info);
  create_page_scaffold(page_kind::PARTITION_OPTIONS, false,
                       partition_info.name.empty() ? page_state.partition_mount_point.c_str()
                                                   : partition_info.name.c_str(),
                       strings().part_options, 0, transition);
  gui2_pages::partition_options_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.details = &partition_info;
  options.action_callback = partition_action_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  options.repair_target = &kPartitionRepair;
  options.resize_target = &kPartitionResize;
  options.change_target = &kPartitionChange;
  gui2_pages::build_partition_options_page(options);
}

static void change_fs_choice_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr) return;
  page_state.change_fs_selected = *index;
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
  navigate_to(page_kind::CHANGE_FS, nullptr, page_transition::NONE);
}

static void change_fs_confirmed(void*) {
  const int selected = page_state.change_fs_selected;
  if (selected < 0 || static_cast<size_t>(selected) >= partition_info.file_systems.size()) {
    page_state.change_fs_confirm.reset();
    return;
  }
  tool_request request;
  request.job = gui2_backend::tool_job::CHANGE_FILE_SYSTEM;
  request.target = partition_info.mount_point;
  request.value = partition_info.file_systems[selected];
  request.title = strings().change_fs;
  request.summary = partition_info.name;
  request.running = strings().formatting;
  request.done = strings().format_complete;
  request.back = page_at(page_kind::CHANGE_FS);
  request.after = page_at(page_kind::PARTITION_OPTIONS);
  tool_job_request = request;
  start_tool_job(&page_state.change_fs_confirm);
}

static void show_change_fs_page(page_transition transition) {
  change_fs_summary =
      format_text(strings().change_fs_summary, partition_info.name, partition_info.file_system);
  create_page_scaffold(page_kind::CHANGE_FS, false, strings().change_fs, change_fs_summary.c_str(),
                       bottom_swipe_reserved(), transition);
  gui2_pages::change_fs_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.details = &partition_info;
  options.selected = page_state.change_fs_selected;
  options.choice_indices = change_fs_indices;
  options.choice_callback = change_fs_choice_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  gui2_pages::build_change_fs_page(options);

  const int selected = page_state.change_fs_selected;
  const bool chosen =
      selected >= 0 && static_cast<size_t>(selected) < partition_info.file_systems.size();
  change_fs_swipe =
      chosen ? format_text(strings().swipe_change_fs,
                           gui2_pages::file_system_label(partition_info.file_systems[selected]))
             : strings().change_fs_new;
  create_bottom_swipe(&page_state.change_fs_confirm, change_fs_swipe.c_str(), change_fs_confirmed,
                      true);
  page_state.change_fs_confirm.set_enabled(chosen);
}

// Rename backup and the TWRP folder both type a name into the file input page.
static std::string tool_input_text;
static std::string tool_input_summary;
static const char* tool_input_error = nullptr;

static void open_tool_input(tool_input_kind kind, const std::string& initial) {
  tool_input_mode = kind;
  tool_input_text = initial;
  tool_input_error = nullptr;
  navigate_to(page_kind::TOOL_INPUT);
}

// The <restrict allow="..."> of the legacy input: letters, digits and extra.
static bool name_allowed(const std::string& name, const char* extra) {
  if (name.empty() || name.size() > 64) return false;
  for (char c : name) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && std::strchr(extra, c) == nullptr)
      return false;
  }
  return true;
}

static std::string twrp_folder_summary(void) {
  if (tools == nullptr) return std::string();
  return format_text(strings().twrp_folder_current, tools->storage_path() + tools->twrp_folder());
}

static void confirm_twrp_folder(const std::string& name) {
  tool_request request;
  request.job = gui2_backend::tool_job::TWRP_FOLDER;
  request.value = name;
  request.title = strings().twrp_folder_title;
  request.summary = twrp_folder_summary();
  request.text = format_text(strings().twrp_folder_confirm, name);
  request.tone = gui2_pages::confirm_tone::WARNING;
  request.swipe = strings().swipe_confirm;
  request.running = strings().changing_twrp_folder;
  request.done = strings().twrp_folder_changed;
  request.back = page_at(page_kind::TOOL_INPUT);
  request.after = page_at(page_kind::ACTION, advanced_definition());
  open_tool_confirm(request);
}

static void show_tool_input_error(const char* error) {
  tool_input_error = error;
  navigate_to(page_kind::TOOL_INPUT, nullptr, page_transition::NONE);
}

static void tool_input_accept_cb(void*) {
  if (tools == nullptr || page_state.tool_input == nullptr) return;
  const char* text = lv_textarea_get_text(page_state.tool_input);
  tool_input_text = text == nullptr ? std::string() : text;

  if (tool_input_mode == tool_input_kind::TWRP_FOLDER) {
    if (!name_allowed(tool_input_text, ""))
      show_tool_input_error(strings().folder_name_invalid);
    else if (tools->path_exists(tools->storage_path() + '/' + tool_input_text))
      show_tool_input_error(strings().folder_exists);
    else
      confirm_twrp_folder(tool_input_text);
    return;
  }

  const size_t slash = page_state.restore_path.find_last_of('/');
  const std::string parent =
      slash == std::string::npos ? std::string() : page_state.restore_path.substr(0, slash + 1);
  if (!name_allowed(tool_input_text, " -_.{}[]")) {
    show_tool_input_error(strings().backup_name_invalid);
    return;
  }
  if (tools->path_exists(parent + tool_input_text)) {
    show_tool_input_error(strings().backup_name_exists);
    return;
  }
  tool_request request;
  request.job = gui2_backend::tool_job::RENAME_BACKUP;
  request.target = page_state.restore_path;
  request.value = tool_input_text;
  request.title = strings().rename_backup;
  request.summary = page_state.restore_name;
  request.text = format_text(strings().rename_backup_confirm, tool_input_text);
  request.tone = gui2_pages::confirm_tone::WARNING;
  request.swipe = strings().swipe_rename;
  request.running = strings().renaming_backup;
  request.done = strings().rename_backup_complete;
  request.back = page_at(page_kind::TOOL_INPUT);
  request.after = page_at(page_kind::RESTORE_LIST);
  open_tool_confirm(request);
}

static void twrp_folder_default_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || tools == nullptr)
    return;
  if (tools->path_exists(tools->storage_path() + "/TWRP")) {
    show_tool_input_error(strings().folder_exists);
    return;
  }
  confirm_twrp_folder("TWRP");
}

static void show_tool_input_page(page_transition transition) {
  const bool rename = tool_input_mode == tool_input_kind::RENAME_BACKUP;
  const std::string folder = tools == nullptr ? std::string("/TWRP") : tools->twrp_folder();
  tool_input_summary = rename ? page_state.restore_name : twrp_folder_summary();
  create_page_scaffold(page_kind::TOOL_INPUT, false,
                       rename ? strings().rename_backup : strings().twrp_folder_title,
                       tool_input_summary.c_str(),
                       gui2_pages::file_input_bottom_reserved(ui, false), transition);

  gui2_pages::file_input_page_options options;
  options.content = main_content;
  options.overlay_layer = lv_layer_top();
  options.metrics = &ui;
  options.strings = &strings();
  options.hint = strings().fm_new_name;
  options.initial_text = tool_input_text.c_str();
  options.keyboard = &page_state.tool_input_keyboard;
  options.accept_callback = tool_input_accept_cb;
  options.key_callback = keyboard_feedback_cb;
  options.error_text = tool_input_error;
  options.press_guard_callback = press_cancel_guard_cb;
  if (!rename) {
    options.note_text = strings().twrp_folder_hint;
    // Legacy offers the way back only once the folder was renamed.
    if (folder != "/TWRP") {
      options.action_title = strings().restore_default_folder;
      options.action_detail = strings().restore_default_folder_detail;
      options.action_callback = twrp_folder_default_event_cb;
    }
  }
  page_state.tool_input = gui2_pages::build_file_input_page(options).input;
}

static void restore_manage_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* target = static_cast<const int*>(lv_event_get_user_data(event));
  if (target == nullptr) return;
  if (*target == kRestoreRenameTarget) {
    open_tool_input(tool_input_kind::RENAME_BACKUP, page_state.restore_name);
    return;
  }
  tool_request request;
  request.job = gui2_backend::tool_job::DELETE_BACKUP;
  request.target = page_state.restore_path;
  request.title = strings().delete_backup;
  request.summary = page_state.restore_name;
  request.text = strings().delete_backup_body;
  request.tone = gui2_pages::confirm_tone::DANGER;
  request.swipe = strings().swipe_delete_backup;
  request.running = strings().deleting_backup;
  request.done = strings().backup_deleted;
  request.back = page_at(page_kind::RESTORE);
  request.after = page_at(page_kind::RESTORE_LIST);
  open_tool_confirm(request);
}

static std::string advanced_twrp_folder_detail;

static void open_advanced_tool(settings_target target) {
  if (tools == nullptr) return;
  if (target == settings_target::TWRP_FOLDER) {
    std::string folder = tools->twrp_folder();
    if (!folder.empty() && folder[0] == '/') folder.erase(0, 1);
    open_tool_input(tool_input_kind::TWRP_FOLDER, folder);
    return;
  }
  tool_request request;
  request.swipe = strings().swipe_confirm;
  request.back = request.after = page_at(page_kind::ACTION, advanced_definition());
  if (target == settings_target::FIX_BOOTLOOP) {
    request.job = gui2_backend::tool_job::FIX_RECOVERY_BOOTLOOP;
    request.title = strings().fix_bootloop_title;
    request.summary = strings().fix_bootloop_summary;
    request.tone = gui2_pages::confirm_tone::DANGER;
    request.running = strings().fixing_bootloop;
    request.done = strings().fix_bootloop_complete;
  } else if (target == settings_target::FIX_CONTEXTS) {
    request.job = gui2_backend::tool_job::FIX_CONTEXTS;
    request.title = strings().fix_contexts_title;
    request.summary = strings().fix_contexts_summary;
    request.running = strings().fix_contexts_running;
    request.done = strings().fix_contexts_done;
  } else if (target == settings_target::REFLASH_TWRP) {
    // tw_repack_kernel=0 first, as the list item sets it.
    if (settings != nullptr) settings->set("tw_repack_kernel", "0");
    request.job = gui2_backend::tool_job::REFLASH_TWRP;
    request.title = strings().reflash_title;
    request.summary = strings().reflash_summary;
    request.tone = gui2_pages::confirm_tone::DANGER;
    request.running = strings().reflash_running;
    request.done = strings().reflash_done;
  } else if (target == settings_target::UNMAP_SUPER) {
    request.job = gui2_backend::tool_job::UNMAP_SUPER_DEVICES;
    request.title = strings().unmap_title;
    request.summary = strings().unmap_summary;
    request.running = strings().unmap_running;
    request.done = strings().unmap_done;
  } else if (target == settings_target::MERGE_SNAPSHOTS) {
    request.job = gui2_backend::tool_job::MERGE_SNAPSHOTS;
    request.title = strings().merge_title;
    request.summary = strings().merge_summary;
    request.running = strings().merging;
    request.done = strings().merge_complete;
  } else {
    request.job = gui2_backend::tool_job::DISABLE_AVB2;
    request.title = strings().avb_title;
    request.summary = strings().avb_summary;
    request.tone = gui2_pages::confirm_tone::DANGER;
    request.running = strings().disabling_avb;
    request.done = strings().avb_complete;
  }
  open_tool_confirm(request);
}

// Targets the mount page hands back through its events. The partition rows
// already use their own index, so these sit past the end of that range.
static constexpr int kMountStorageTarget = -2;
static constexpr int kMountDecryptTarget = -3;
static constexpr int kMountMtpTarget = -4;
static constexpr int kMountUsbStorageTarget = -5;

static std::vector<gui2_backend::storage_device> storage_devices;
static std::string mount_storage_name;
static std::string mount_storage_free;
static uint64_t storage_last_poll_ms = 0;

static std::string current_storage_snapshot() {
  if (mount == nullptr) return {};
  std::string value = mount->storage_name() + "\n" + mount->storage_free();
  for (const auto& item : mount->targets())
    value += "\n" + item.mount_point + item.name + (item.mounted ? "1" : "0");
  for (const auto& item : mount->storages())
    value += "\n" + item.path + item.name + (item.selected ? "1" : "0");
  return value;
}

static void show_storage_error() {
  if (storage_error.empty()) return;
  lv_obj_t* label = lv_label_create(main_content);
  lv_label_set_text(label, storage_error.c_str());
  lv_obj_set_width(label, ui.content_width);
  lv_obj_set_pos(label, ui.content_left, 0);
  lv_obj_set_style_text_color(label, ui.danger, LV_PART_MAIN);
  lv_obj_set_style_text_font(label, ui.text_font, LV_PART_MAIN);
  lv_obj_update_layout(main_content);
  const int offset = lv_obj_get_height(label) + ui.card_gap;
  for (uint32_t i = 0; i < lv_obj_get_child_count(main_content); ++i) {
    lv_obj_t* child = lv_obj_get_child(main_content, i);
    if (child != label) lv_obj_set_y(child, lv_obj_get_y(child) + offset);
  }
}

static void mount_card_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  const auto* target = static_cast<const int*>(lv_event_get_user_data(event));
  if (target == nullptr) return;
  if (*target == kMountStorageTarget) {
    page_state.select_storage_back = page_kind::MOUNT;
    navigate_to(page_kind::SELECT_STORAGE);
  } else if (*target == kMountDecryptTarget) {
    // The legacy "Decrypt Data" button.
    if (decrypt != nullptr) decrypt->select_user();
    page_state.decrypt_failed = false;
    enter_decrypt_flow(page_transition::PUSH);
  }
}

static void mount_toggle_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* target = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (target == nullptr || toggle == nullptr || mount == nullptr) return;

  const bool wanted = lv_obj_has_state(toggle, LV_STATE_CHECKED);
  bool ok = false;
  if (*target == kMountMtpTarget)
    ok = mount->set_mtp_enabled(wanted);
  else if (*target == kMountUsbStorageTarget && wanted) {
    ok = mount->set_usb_storage_enabled(true);
    if (ok) {
      storage_error.clear();
      navigate_to(page_kind::USB_STORAGE, nullptr, page_transition::PUSH);
      return;
    }
    storage_error = strings().fm_failed;
    navigate_to(page_kind::MOUNT, nullptr, page_transition::REPLACE);
    return;
  }
  // The row only earns its new state once the recovery actually switched.
  if (!ok) {
    if (wanted)
      lv_obj_remove_state(toggle, LV_STATE_CHECKED);
    else
      lv_obj_add_state(toggle, LV_STATE_CHECKED);
  }
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void usb_storage_unmount_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  if (mount != nullptr && !mount->set_usb_storage_enabled(false)) return;
  storage_error.clear();
  navigate_to(page_kind::MOUNT, nullptr, page_transition::POP);
}

static void show_usb_storage_page(page_transition transition) {
  create_page_scaffold(page_kind::USB_STORAGE, false, strings().mount_usb_storage, "", 0,
                       transition);
  lv_obj_t* body = lv_obj_create(main_content);
  lv_obj_set_pos(body, ui.content_left, 0);
  lv_obj_set_size(body, ui.content_width, LV_SIZE_CONTENT);
  gui2_core::set_surface_style(body, ui.background, LV_OPA_TRANSP);
  lv_obj_set_style_pad_all(body, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_row(body, ui.card_gap, LV_PART_MAIN);
  lv_obj_set_layout(body, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  gui2_core::disable_scrolling(body);

  gui2_components::create_tip_card(body, ui, strings().usb_storage_mounted,
                                   ui.accent_soft, ui.accent_surface);
  gui2_components::create_flat_button(body, ui, ui.content_width,
                                      strings().usb_storage_unmount, usb_storage_unmount_cb,
                                      press_cancel_guard_cb);
}

static void storage_select_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || mount == nullptr)
    return;
  const auto* index = static_cast<const int*>(lv_event_get_user_data(event));
  if (index == nullptr || *index < 0 || static_cast<size_t>(*index) >= storage_devices.size())
    return;
  if (mount_pending) return;
  mount_pending = true;
  storage_select_pending = true;
  show_storage_busy(std::string(strings().mount_running) + ": " + storage_devices[*index].name);
  mount_task.start([backend = mount, path = storage_devices[*index].path] {
    return backend->select_storage(path);
  });
}

static void show_select_storage_page(page_transition transition) {
  create_page_scaffold(page_kind::SELECT_STORAGE, false, strings().select_storage_title,
                       strings().select_storage_summary, 0, transition);

  storage_devices =
      mount == nullptr ? std::vector<gui2_backend::storage_device>() : mount->storages();

  gui2_pages::select_storage_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.storages = storage_devices.data();
  options.storage_count = storage_devices.size();
  options.storage_indices = row_indices(storage_devices.size());
  options.select_callback = storage_select_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  gui2_pages::build_select_storage_page(options);
  show_storage_error();
  storage_snapshot = current_storage_snapshot();
}

static void show_mount_page(page_transition transition) {
  create_page_scaffold(page_kind::MOUNT, false, strings().mount_title, "", 0,
                       transition);

  mount_targets = mount == nullptr ? std::vector<gui2_backend::mount_target>() : mount->targets();
  page_state.mount_target_count =
      std::min(mount_targets.size(), std::size(page_state.wipe_selected));

  gui2_pages::action_page_options action_options;
  action_options.content = main_content;
  action_options.metrics = &ui;
  action_options.strings = &strings();
  action_options.definition =
      &gui2_pages::action_definitions()[static_cast<int>(action_id::MOUNT)];
  lv_obj_t* action_body = gui2_pages::build_action_page(action_options);
  if (action_body == nullptr) return;

  gui2_pages::mount_page_options options;
  options.content = action_body;
  options.metrics = &ui;
  options.strings = &strings();
  options.targets = mount_targets.data();
  options.target_count = page_state.mount_target_count;
  options.target_indices = row_indices(std::size(page_state.wipe_selected));
  options.mount_callback = mount_event_cb;
  if (!mount_pending && !mount_feedback.empty() &&
      lv_tick_elaps(mount_feedback_finished_ms) >= 3000)
    mount_feedback.clear();
  options.feedback_path = pending_mount_path.c_str();
  options.feedback_text = mount_feedback.c_str();
  options.feedback_failed = mount_feedback_failed;
  options.has_system = mount != nullptr && mount->system_toggle_visible();
  options.system_writable = mount != nullptr && mount->system_writable();
  options.system_target = &kMountSystemTarget;
  options.system_callback = mount_event_cb;

  mount_storage_name = mount == nullptr ? std::string() : mount->storage_name();
  mount_storage_free = mount == nullptr ? std::string() : mount->storage_free();
  if (!mount_storage_free.empty())
    mount_storage_free = std::string(strings().part_free) + ": " + mount_storage_free;
  options.storage_name = mount_storage_name.c_str();
  options.storage_free = mount_storage_free.c_str();
  options.storage_callback = mount_card_event_cb;
  options.storage_target = &kMountStorageTarget;
  options.press_guard_callback = press_cancel_guard_cb;
  options.has_decrypt = data_locked();
  options.decrypt_callback = mount_card_event_cb;
  options.decrypt_target = &kMountDecryptTarget;
  options.mtp_enabled = mount != nullptr && mount->mtp_enabled();
  options.mtp_target = mount != nullptr && mount->has_mtp() ? &kMountMtpTarget : nullptr;
  options.has_usb_storage = mount != nullptr && mount->has_usb_storage();
  options.usb_storage_enabled = mount != nullptr && mount->usb_storage_enabled();
  options.usb_storage_target = &kMountUsbStorageTarget;
  options.toggle_callback = mount_toggle_event_cb;
  mount_view = gui2_pages::build_mount_page(options);
  refresh_mount_rows();
  show_storage_error();
  storage_snapshot = current_storage_snapshot();
}

static void show_decrypt_page(page_transition transition) {
  const int bottom_reserved = ui.nav_height + single_line_card_height() + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::DECRYPT, false, strings().decrypt_title,
                       "", bottom_reserved, transition);

  gui2_pages::decrypt_page_options options;
  options.content = main_content;
  options.page_layer = page_layer;
  options.overlay_layer = lv_layer_top();
  options.metrics = &ui;
  options.strings = &strings();
  options.kind = decrypt == nullptr ? gui2_backend::lock_kind::PASSWORD : decrypt->kind();
  options.failed = page_state.decrypt_failed;
  options.pattern = &page_state.decrypt_pattern;
  options.pattern_callback = decrypt_pattern_complete;
  options.pattern_dot_callback = decrypt_pattern_dot;
  options.keyboard = &page_state.decrypt_keyboard_widget;
  options.accept_callback = decrypt_accept_cb;
  options.key_callback = keyboard_feedback_cb;
  options.language_callback = decrypt_language_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  const auto view = gui2_pages::build_decrypt_page(options);
  page_state.decrypt_input = view.input;
  page_state.decrypt_keyboard = view.keyboard;
  page_state.decrypt_status = view.status;
  if (decrypt != nullptr && decrypt->kind() == gui2_backend::lock_kind::DEFAULT &&
      !page_state.decrypt_failed)
    decrypt_attempt(kDefaultCryptoPassword);
}

static void show_format_data_page(page_transition transition) {
  const int bottom_reserved =
      ui.nav_height + gui2_pages::wipe_track_height() + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::FORMAT_DATA, false, strings().format_data_title,
                       strings().format_data_summary, bottom_reserved, transition);

  gui2_pages::format_data_page_options options;
  options.content = main_content;
  options.page_layer = page_layer;
  options.metrics = &ui;
  options.strings = &strings();
  options.input_event_callback = format_data_input_event_cb;
  options.keyboard = &page_state.format_data_keyboard_widget;
  options.key_callback = keyboard_feedback_cb;
  options.overlay_layer = lv_layer_top();
  options.confirm = &page_state.format_data_confirm;
  options.confirm_callback = format_data_slide_confirmed;
  const auto view = gui2_pages::build_format_data_page(options);
  page_state.format_data_input = view.input;
  page_state.format_data_keyboard = view.keyboard;
  page_state.format_data_track = view.slider_track;
  page_state.format_data_confirm.set_enabled(false);
  page_state.format_data_confirm.set_danger(true);
}

static constexpr int kKernelLogTarget = 0;
static constexpr int kLogcatTarget = 1;

static void log_option_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  const auto* target = static_cast<const int*>(lv_event_get_user_data(event));
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  if (target == nullptr || toggle == nullptr) return;

  const char* value = lv_obj_has_state(toggle, LV_STATE_CHECKED) ? "1" : "0";
  if (settings != nullptr)
    settings->set(*target == kKernelLogTarget ? "tw_include_kernel_log" : "tw_include_logcat",
                  value);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

// The copylog page's button runs copylog on action_page.
static void export_log_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || tools == nullptr)
    return;
  tool_request request;
  request.job = gui2_backend::tool_job::COPY_LOG;
  request.title = strings().export_log_title;
  request.running = strings().export_log;
  request.done = strings().export_log_done;
  request.back = { page_kind::EXPORT_LOG };
  request.after = { page_kind::EXPORT_LOG };
  tool_job_request = request;
  if (!tools->start(request.job, request.target, request.value)) return;
  navigate_to(page_kind::TOOL_PROGRESS, nullptr, page_transition::PUSH);
}

static void show_timezone_page(page_transition transition) {
  pending_military_time = settings != nullptr && settings->get_int("tw_military_time", 0) != 0;
  pending_dst = settings != nullptr && settings->get_int("tw_time_zone_guidst", 0) != 0;
  pending_offset_index = 0;
  if (settings != nullptr) {
    const std::string offset = settings->get_string("tw_time_zone_guioffset", "0");
    for (int i = 0; i < 4; ++i) {
      if (offset == timezone_offsets[i]) {
        pending_offset_index = i;
        break;
      }
    }
  }

  const std::string selected_zone =
      settings == nullptr ? timezone_values[5]
                          : settings->get_string("tw_time_zone_guisel", timezone_values[5]);
  pending_timezone_index = 5;
  for (int i = 0; i < 24; ++i) {
    if (selected_zone == timezone_values[i]) {
      pending_timezone_index = i;
      break;
    }
  }

  const int button_height = single_line_card_height();
  const int bottom_reserved = ui.nav_height + button_height + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::TIMEZONE, false, strings().time_title, "",
                       bottom_reserved, transition);

  const std::string current = settings == nullptr
                                  ? "CST6CDT,M3.2.0,M11.1.0"
                                  : settings->get_string("tw_time_zone", "CST6CDT,M3.2.0,M11.1.0");
  std::string current_text = std::string(strings().current_timezone) + ": " + current;
  gui2_pages::timezone_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.timezone_indices = timezone_indices;
  options.offset_indices = offset_indices;
  options.format_indices = format_indices;
  options.current_timezone_text = current_text.c_str();
  options.timezone_event_callback = timezone_event_cb;
  options.offset_event_callback = offset_event_cb;
  options.format_event_callback = time_format_event_cb;
  options.dst_event_callback = dst_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  const auto view = gui2_pages::build_timezone_page(options);
  for (int i = 0; i < 24; ++i) timezone_cards[i] = view.timezone_cards[i];
  for (int i = 0; i < 4; ++i) offset_cards[i] = view.offset_cards[i];
  for (int i = 0; i < 2; ++i) format_cards[i] = view.format_cards[i];
  dst_card = view.dst_card;
  current_timezone_label = view.current_timezone_label;

  refresh_time_choices();
  gui2_components::create_apply_button(page_layer, ui, apply_timezone_event_cb, strings().apply,
                                       press_cancel_guard_cb);
}

static void show_home_page(page_transition transition) {
  create_page_scaffold(page_kind::HOME, true, "YARP", "", 0, transition);
  gui2_pages::home_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.actions = gui2_pages::action_definitions();
  options.action_count = gui2_pages::action_definition_count();
  options.action_event_callback = action_card_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  if (data_locked()) {
    options.notice_text = strings().data_encrypted_notice;
    options.notice_event_callback = home_notice_event_cb;
  }
  gui2_pages::build_home_page(options);
}

static void show_action_page(const action_definition& definition, page_transition transition) {
  if (definition.id == action_id::WIPE) {
    show_wipe_page(transition);
    return;
  }
  if (definition.id == action_id::BACKUP) {
    show_backup_page(transition);
    return;
  }
  if (definition.id == action_id::MOUNT) {
    navigate_to(page_kind::MOUNT, nullptr, transition);
    return;
  }
  if (definition.id == action_id::RESTORE) {
    show_restore_list_page(transition);
    return;
  }

  const auto& action_text = strings().actions[static_cast<int>(definition.id)];
  create_page_scaffold(page_kind::ACTION, false, action_text.title, "", 0,
                       transition);
  gui2_pages::action_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.definition = &definition;
  lv_obj_t* body = gui2_pages::build_action_page(options);
  if (body == nullptr) return;

  if (definition.id == action_id::SETTINGS) {
    gui2_pages::settings_page_options settings_options;
    settings_options.content = body;
    settings_options.metrics = &ui;
    settings_options.strings = &strings();
    settings_options.option_event_callback = settings_option_event_cb;
    settings_options.press_guard_callback = press_cancel_guard_cb;
    settings_options.general_target = &general_settings_target;
    settings_options.keyboard_target = &keyboard_settings_target;
    settings_options.language_target = &language_target;
    settings_options.appearance_target = &appearance_target;
    settings_options.appearance_detail =
        theme_is_dark() ? strings().appearance_dark : strings().appearance_light;
    settings_options.timezone_target = &timezone_target;
    settings_options.screen_target = &brightness_target;
    settings_options.haptics_target = &haptics_target;
    settings_options.recording_target = &recording_target;
    settings_options.console_settings_target = &console_settings_target;
    settings_options.has_screen = true;
    settings_options.has_haptics = hardware != nullptr && hardware->has_haptics();
    settings_options.has_recording = screen != nullptr && screen->has_recording();
    gui2_pages::build_settings_page(settings_options);
  } else if (definition.id == action_id::ADVANCED) {
    gui2_pages::advanced_page_options advanced_options;
    advanced_options.content = body;
    advanced_options.metrics = &ui;
    advanced_options.strings = &strings();
    advanced_options.file_manager_target = &file_manager_target;
    // Absent from the build, or switched off for this device: no row at all.
    advanced_options.sideload_target = sideload != nullptr ? &sideload_target : nullptr;
    advanced_options.network_storage_target =
        network_storage != nullptr && network_storage->available() ? &network_storage_target
                                                                   : nullptr;
    advanced_options.wifi_target = wifi != nullptr && wifi->available() ? &wifi_target
                                                                     : nullptr;
    advanced_options.option_event_callback = settings_option_event_cb;
    advanced_options.press_guard_callback = press_cancel_guard_cb;
    advanced_options.export_log_target = &export_log_target;
    const auto available =
        tools == nullptr ? gui2_backend::tool_availability() : tools->availability();
    advanced_twrp_folder_detail =
        tools == nullptr ? std::string()
                         : format_text(strings().twrp_folder_current, tools->twrp_folder());
    advanced_options.twrp_folder_target = available.twrp_folder ? &twrp_folder_target : nullptr;
    advanced_options.twrp_folder_detail = advanced_twrp_folder_detail.c_str();
    advanced_options.fix_bootloop_target =
        available.fix_recovery_bootloop ? &fix_bootloop_target : nullptr;
    advanced_options.merge_snapshots_target =
        available.merge_snapshots ? &merge_snapshots_target : nullptr;
    advanced_options.disable_avb2_target = available.disable_avb2 ? &disable_avb2_target : nullptr;
    advanced_options.fix_contexts_target = available.fix_contexts ? &fix_contexts_target : nullptr;
    advanced_options.install_ramdisk_target =
        available.install_ramdisk ? &install_ramdisk_target : nullptr;
    advanced_options.reflash_twrp_target = available.reflash_twrp ? &reflash_twrp_target : nullptr;
    advanced_options.install_kernel_target =
        available.install_kernel ? &install_kernel_target : nullptr;
    advanced_options.unmap_super_target =
        available.unmap_super_devices ? &unmap_super_target : nullptr;
    if (!available.sideload) advanced_options.sideload_target = nullptr;
    gui2_pages::build_advanced_page(advanced_options);
  }
}

static void show_export_log_page(page_transition transition) {
  const int bottom_reserved = ui.nav_height + single_line_card_height() + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::EXPORT_LOG, false, strings().export_log_title,
                       "", bottom_reserved, transition);

  const bool has_logcat = log_export != nullptr && log_export->has_logcat();
  // GUICheckbox: a variable that does not exist yet starts at 0.
  for (const char* key : { "tw_include_kernel_log", "tw_include_logcat" })
    if (settings != nullptr && settings->get_string(key, "").empty()) settings->set(key, "0");

  gui2_pages::export_log_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.option_event_callback = log_option_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  options.kernel_log_target = &kKernelLogTarget;
  options.logcat_target = &kLogcatTarget;
  options.include_kernel_log =
      settings != nullptr && settings->get_int("tw_include_kernel_log", 0) != 0;
  options.include_logcat = settings != nullptr && settings->get_int("tw_include_logcat", 0) != 0;
  options.has_logcat = has_logcat;
  const auto view = gui2_pages::build_export_log_page(options);
  page_state.kernel_log_card = view.kernel_log_card;
  page_state.logcat_card = view.logcat_card;

  gui2_components::create_apply_button(page_layer, ui, export_log_event_cb, strings().export_log,
                                       press_cancel_guard_cb);
}

static void show_language_page(page_transition transition) {
  pending_language = current_language;

  const int button_height = single_line_card_height();
  const int bottom_reserved = ui.nav_height + button_height + ui.cards_top_gap * 2;
  create_page_scaffold(page_kind::LANGUAGE, false, strings().language_title,
                       "", bottom_reserved, transition);

  gui2_pages::language_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.languages = language_values;
  options.language_count = gui2_i18n::kLanguageCount;
  options.pending_language = pending_language;
  options.option_event_callback = language_option_event_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  const auto view = gui2_pages::build_language_page(options);
  for (size_t i = 0; i < gui2_i18n::kLanguageCount; ++i) {
    language_option_cards[i] = view.option_cards[i];
    language_check_labels[i] = view.check_labels[i];
  }

  gui2_components::create_apply_button(page_layer, ui, apply_language_event_cb, strings().apply,
                                       press_cancel_guard_cb);
}

static void route_page(const gui2_pages::page_request& request) {
  build_page(request);
  // Several cases below return rather than break, so the measuring pass cannot
  // live at the end of the switch.
  page_host.settle();
}

static void build_page(const gui2_pages::page_request& request) {
  switch (request.id) {
    case page_kind::HOME:
      show_home_page(request.transition);
      return;
    case page_kind::ACTION:
      if (request.payload != nullptr)
        show_action_page(*static_cast<const action_definition*>(request.payload),
                         request.transition);
      return;
    case page_kind::REBOOT:
      show_reboot_page(request.transition);
      return;
    case page_kind::LANGUAGE:
      show_language_page(request.transition);
      return;
    case page_kind::APPEARANCE:
      show_appearance_page(request.transition);
      return;
    case page_kind::TIMEZONE:
      show_timezone_page(request.transition);
      return;
    case page_kind::BRIGHTNESS:
      show_brightness_page(request.transition);
      return;
    case page_kind::HAPTICS:
      show_haptics_page(request.transition);
      return;
    case page_kind::RECORDING:
      show_recording_page(request.transition);
      return;
    case page_kind::NETWORK_STORAGE:
      show_network_storage_page(request.transition);
      break;
    case page_kind::NETWORK_STORAGE_INPUT:
      show_network_storage_page(request.transition);
      break;
    case page_kind::WIFI:
      show_wifi_page(request.transition);
      break;
    case page_kind::WIFI_PASSWORD:
      show_wifi_password_page(request.transition);
      break;
    case page_kind::CONSOLE:
      show_console_page(request.transition);
      return;
    case page_kind::EXPORT_LOG:
      show_export_log_page(request.transition);
      return;
    case page_kind::GENERAL_SETTINGS:
      show_general_settings_page(request.transition);
      break;
    case page_kind::KEYBOARD_SETTINGS:
      show_keyboard_settings_page(request.transition);
      break;
    case page_kind::FILE_MANAGER:
      show_file_manager_page(request.transition);
      break;
    case page_kind::FILE_ACTIONS:
      show_file_actions_page(request.transition);
      break;
    case page_kind::FILE_INPUT:
      show_file_input_page(request.transition);
      break;
    case page_kind::INSTALL:
      show_install_page(request.transition);
      break;
    case page_kind::INSTALL_CONFIRM:
      show_install_confirm_page(request.transition);
      break;
    case page_kind::INSTALL_PROGRESS:
      show_install_progress_page(request.transition);
      break;
    case page_kind::CONSOLE_SETTINGS:
      show_console_settings_page(request.transition);
      return;
    case page_kind::WIPE:
      show_wipe_page(request.transition);
      return;
    case page_kind::ADVANCED_WIPE:
      show_advanced_wipe_page(request.transition);
      return;
    case page_kind::FORMAT_DATA:
      show_format_data_page(request.transition);
      return;
    case page_kind::WIPE_PROGRESS:
      show_wipe_progress_page(request.transition);
      return;
    case page_kind::DECRYPT:
      show_decrypt_page(request.transition);
      return;
    case page_kind::DECRYPT_PROGRESS:
      show_decrypt_progress_page(request.transition);
      return;
    case page_kind::BACKUP:
      show_backup_page(request.transition);
      return;
    case page_kind::BACKUP_PROGRESS:
      show_backup_progress_page(request.transition);
      return;
    case page_kind::RESTORE_LIST:
      show_restore_list_page(request.transition);
      return;
    case page_kind::RESTORE:
      show_restore_page(request.transition);
      return;
    case page_kind::RESTORE_PROGRESS:
      show_restore_progress_page(request.transition);
      return;
    case page_kind::SELECT_STORAGE:
      show_select_storage_page(request.transition);
      break;
    case page_kind::MOUNT:
      show_mount_page(request.transition);
      return;
    case page_kind::STARTUP_SCRIPT:
      show_startup_script_page(request.transition);
      return;
    case page_kind::CLI_COMMAND:
      show_cli_command_page(request.transition);
      return;
    case page_kind::USB_STORAGE:
      show_usb_storage_page(request.transition);
      return;
    case page_kind::SIDELOAD:
      show_sideload_page(request.transition);
      return;
    case page_kind::FASTBOOTD:
      show_fastbootd_page(request.transition);
      return;
    case page_kind::SIDELOAD_PROGRESS:
      show_sideload_progress_page(request.transition);
      return;
    case page_kind::SYSTEM_READ_ONLY:
      show_system_read_only_page(request.transition);
      return;
    case page_kind::PARTITION_OPTIONS:
      show_partition_options_page(request.transition);
      return;
    case page_kind::CHANGE_FS:
      show_change_fs_page(request.transition);
      return;
    case page_kind::TOOL_CONFIRM:
      show_tool_confirm_page(request.transition);
      return;
    case page_kind::TOOL_PROGRESS:
      show_tool_progress_page(request.transition);
      return;
    case page_kind::TOOL_INPUT:
      show_tool_input_page(request.transition);
      return;
  }
}

static bool theme_is_dark(void) {
  return settings == nullptr || settings->get_int("tw_gui2_theme", 0) == 0;
}

static void apply_lvgl_theme(bool dark) {
  lv_display_t* display = lv_display_get_default();
  if (display == nullptr) return;
  lv_display_set_theme(display, lv_theme_default_init(display, lv_palette_main(LV_PALETTE_BLUE),
                                                      lv_palette_main(LV_PALETTE_RED), dark,
                                                      LV_FONT_DEFAULT));
}

static void create_gui2_shell(lv_obj_t* screen) {
  gui2_shell::gui_shell_base_options options;
  options.dark = theme_is_dark();
  apply_lvgl_theme(options.dark);
  options.screen = screen;
  options.text_font = runtime_text_font;
  options.status_font = runtime_status_font;
  options.brand_font = runtime_brand_font;
  options.keyboard_font = runtime_keyboard_font;
  options.recording_text = strings().recording_indicator;
  options.status_gesture_callback = status_gesture_event_cb;
  const auto base = gui2_shell::create_gui_shell_base(options);
  status_view = base.status;
  page_layer = base.page_layer;
  if (page_layer == nullptr) return;
  page_host.initialize(page_layer, ui);
  wheel_scroll_controller.initialize(ui, pointer_indev);
  // Every page that reserves keyboard space asks the component for the height,
  // so the stored lift has to be in place before the first page is built.
  apply_keyboard_lift(keyboard_lift_percent());
  gui2_components::set_keyboard_keep_navigation(
      settings != nullptr && settings->get_int("tw_gui2_keyboard_keep_navigation", 0) != 0);

  navigate_to(page_kind::HOME, nullptr, page_transition::NONE);

  navigation_view = gui2_shell::create_bottom_navigation(
      screen, ui, home_navigation_active, navigation_event_cb, press_cancel_guard_cb,
      !fastboot_mode);
  gui2_shell::set_bottom_navigation_swapped(
      navigation_view, ui, settings != nullptr && settings->get_int("tw_gui2_swap_navigation", 0) != 0);

  create_quick_menu();
  if (mouse_cursor == nullptr)
    mouse_cursor = gui2_shell::create_mouse_cursor(pointer_indev, ev_has_mouse(), ui);
}

static void screen_lock_unlocked(void*) {
  screen_lock.hide();
}

static void screen_lock_before_screen_off(void*) {
  screen_lock.show();
}

// ---- Startup ---------------------------------------------------------------
// Pages are built only once the startup thread stops touching the partitions.
static gui2_shell::splash_view splash_view;
static std::string splash_device;
static bool shell_ready = false;
static bool startup_language_known = false;
static bool startup_failed = false;
static uint64_t startup_last_poll_ms = 0;
static uint64_t splash_started_ms = 0;
static bool splash_dismiss_pending = false;
static gui2_pages::progress_page_view startup_script_view;
static size_t startup_script_consumed = 0;

static bool create_pages(void) {
  if (shell_ready) return true;
  create_gui2_shell(lv_screen_active());
  screen_lock.create(ui, "", strings().swipe_to_unlock, screen_lock_unlocked, nullptr);
  screen_actions.initialize(screen, &screen_feedback, screen_lock_before_screen_off, nullptr);
  shell_ready = true;
  if (splash_view.root != nullptr) lv_obj_move_foreground(splash_view.root);
  return status_controller.start(settings, ui, status_view, refresh_recording_ui);
}

static constexpr int appearance_values[2] = { 0, 1 };

// Every object keeps the colors it was built with, so the shell is built again.
static void rebuild_for_theme(void*) {
  status_controller.stop();
  if (terminal != nullptr && terminal->running()) terminal->stop();
  page_state.reboot.confirmation_slider.detach();
  page_host.clear();
  screen_lock.reset();
  screen_actions.reset();
  screen_feedback.reset();
  wheel_scroll_controller.reset();
  quick_panel_view = {};
  quick_panel_controller = {};
  quick_record_button = nullptr;
  quick_record_label = nullptr;
  quick_feedback = nullptr;
  quick_brightness_binding = {};
  quick_brightness_dirty = false;
  // The system-layer cursor belongs to the input device and survives shell rebuilds.
  lv_obj_clean(lv_layer_top());
  lv_obj_clean(lv_screen_active());
  status_view = {};
  navigation_view = {};
  page_layer = nullptr;
  main_content = nullptr;
  shell_ready = false;
  create_pages();
  navigate_to(page_kind::APPEARANCE, nullptr, page_transition::NONE);
}

static void appearance_event_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event) || settings == nullptr)
    return;
  const auto* value = static_cast<const int*>(lv_event_get_user_data(event));
  if (value == nullptr || (*value == 0) == theme_is_dark()) return;
  if (!settings->set_persistent("tw_gui2_theme", std::to_string(*value)) || !settings->flush())
    return;
  // The card that was tapped is among what the rebuild deletes.
  lv_async_call(rebuild_for_theme, nullptr);
}

static void show_appearance_page(page_transition transition) {
  create_page_scaffold(page_kind::APPEARANCE, false, strings().appearance_title, "", 0,
                       transition);
  lv_obj_t* body = lv_obj_create(main_content);
  lv_obj_set_pos(body, ui.content_left, 0);
  lv_obj_set_width(body, ui.content_width);
  lv_obj_set_height(body, LV_SIZE_CONTENT);
  gui2_core::set_surface_style(body, ui.background, LV_OPA_TRANSP);
  lv_obj_set_style_pad_all(body, 0, LV_PART_MAIN);
  lv_obj_set_style_pad_row(body, ui.card_gap, LV_PART_MAIN);
  lv_obj_set_layout(body, LV_LAYOUT_FLEX);
  lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
  gui2_core::disable_scrolling(body);

  const bool dark = theme_is_dark();
  const char* labels[2] = { strings().appearance_dark, strings().appearance_light };
  for (int i = 0; i < 2; ++i)
    gui2_components::create_option_card(body, ui, labels[i], (i == 0) == dark,
                                        appearance_event_cb, &appearance_values[i],
                                        press_cancel_guard_cb);
}

static const char* startup_step_text(gui2_backend::startup_step step) {
  switch (step) {
    case gui2_backend::startup_step::SYSTEM:
      return strings().startup_system;
    case gui2_backend::startup_step::SCRIPTS:
      return strings().startup_scripts;
    case gui2_backend::startup_step::SERVICES:
      return strings().startup_services;
    case gui2_backend::startup_step::FINISHING:
    case gui2_backend::startup_step::DONE:
      return strings().startup_finishing;
    default:
      return "";
  }
}

static float startup_fraction(gui2_backend::startup_step step) {
  return static_cast<float>(static_cast<int>(step)) /
         static_cast<float>(static_cast<int>(gui2_backend::startup_step::DONE));
}

static void enter_startup_pause(page_kind page) {
  if (page_router.current() == page && shell_ready) return;
  create_pages();
  navigate_to(page, nullptr, page_transition::REPLACE);
  gui2_shell::dismiss_splash(&splash_view);
  splash_dismiss_pending = false;
}

static void poll_startup_script(void) {
  if (page_router.current() != page_kind::STARTUP_SCRIPT || startup_script_view.body == nullptr)
    return;
  if (console != nullptr) {
    std::vector<gui2_backend::console_line> lines;
    startup_script_consumed = console->fetch(startup_script_consumed, &lines);
    if (!lines.empty()) {
      gui2_pages::append_console_lines(&startup_script_view.console, ui, lines);
      gui2_pages::scroll_console_to_end(startup_script_view.console);
    }
  }

  gui2_pages::operation_status progress;
  progress.total = 0;
  const bool running =
      startup != nullptr && startup->status().pause == gui2_backend::startup_pause::SCRIPT;
  progress.state =
      running ? gui2_pages::operation_state::RUNNING : gui2_pages::operation_state::DONE;
  gui2_pages::operation_labels labels;
  labels.running = strings().ors_running;
  labels.done = strings().ors_done;
  labels.failed = strings().ors_done;
  gui2_pages::update_progress(&startup_script_view, labels, progress);
}

static void poll_startup(uint64_t now_ms) {
  if (startup == nullptr || now_ms - startup_last_poll_ms < 100) return;
  startup_last_poll_ms = now_ms;

  const auto status = startup->status();
  if (status.failed) {
    startup->finish();
    startup = nullptr;
    startup_failed = true;
    return;
  }

  // TWRP: minui inotify discovers vendor input nodes without restarting input.

  if (!startup_language_known && status.step > gui2_backend::startup_step::SETTINGS) {
    current_language = language_from_code(settings->get_string("tw_language", "en"));
    pending_language = current_language;
    if (console != nullptr) console->set_language(settings->get_string("tw_language", "en"));
    startup_language_known = true;
  }

  if (status.pause == gui2_backend::startup_pause::SCRIPT)
    enter_startup_pause(page_kind::STARTUP_SCRIPT);
  else if (status.pause == gui2_backend::startup_pause::SYSTEM_READ_ONLY)
    enter_startup_pause(page_kind::SYSTEM_READ_ONLY);
  else if (status.pause == gui2_backend::startup_pause::DECRYPT &&
           !page_state.decrypt_during_startup && !shell_ready)
    enter_startup_pause(page_kind::DECRYPT);
  poll_startup_script();

  // A normal start is over before any of this could be read.
  if (now_ms - splash_started_ms >= 3000) gui2_shell::show_splash_details(&splash_view);

  if (status.step != gui2_backend::startup_step::DONE) {
    gui2_shell::update_splash(&splash_view,
                              startup_language_known ? startup_step_text(status.step) : "",
                              startup_fraction(status.step));
    return;
  }

  startup->finish();
  startup = nullptr;
  if (console != nullptr) console->retranslate(language_code(current_language));
  gui2_shell::update_splash(&splash_view, strings().startup_finishing, 1.0f);

  const bool from_pause = shell_ready;
  const bool from_decrypt = page_state.decrypt_during_startup;
  if (!create_pages()) {
    startup_failed = true;
    return;
  }
  if (page_state.decrypt_during_startup) {
    page_state.decrypt_during_startup = false;
    page_state.decrypt_refreshing = false;
    page_state.decrypt_prompt_ms = 0;
    if (decrypt != nullptr) decrypt->acknowledge();
  }
  if (fastboot_mode)
    navigate_to(page_kind::FASTBOOTD, nullptr, page_transition::REPLACE);
  else if (from_pause)
    navigate_to(page_kind::HOME, nullptr,
                from_decrypt ? page_transition::FADE : page_transition::REPLACE);
  // Startup can end with Data still locked; try the default password then.
  if (!fastboot_mode && data_locked()) {
    decrypt->select_user();
    if (decrypt->kind() == gui2_backend::lock_kind::DEFAULT)
      enter_decrypt_flow(page_transition::NONE);
  }
  if (background != nullptr) background->start();
  if (splash_view.root != nullptr) lv_obj_move_foreground(splash_view.root);
  splash_dismiss_pending = splash_view.root != nullptr;
}

static void show_startup_script_page(page_transition transition) {
  create_page_scaffold(page_kind::STARTUP_SCRIPT, false, strings().ors_title,
                       strings().ors_running, gui2_core::navigation_safe_area(), transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = strings().ors_running;
  options.subtitle = page_summary;
  startup_script_view = gui2_pages::build_progress_page(options);
  startup_script_consumed = 0;
  poll_startup_script();
}

// singleaction_page for a command from the "twrp" tool: shown while it runs,
// then back to the page it came in on.
static gui2_pages::page_request cli_return_page{ page_kind::HOME, nullptr };
static gui2_pages::progress_page_view cli_view;
static size_t cli_consumed = 0;

static void poll_cli_command(void) {
  if (background == nullptr) return;
  const bool running = background->command_running();
  if (running && page_router.current() != page_kind::CLI_COMMAND) {
    cli_return_page = page_router.current_request();
    navigate_to(page_kind::CLI_COMMAND, nullptr, page_transition::PUSH);
  }
  if (page_router.current() != page_kind::CLI_COMMAND || cli_view.body == nullptr) return;
  if (console != nullptr) {
    std::vector<gui2_backend::console_line> lines;
    cli_consumed = console->fetch(cli_consumed, &lines);
    if (!lines.empty()) {
      gui2_pages::append_console_lines(&cli_view.console, ui, lines);
      gui2_pages::scroll_console_to_end(cli_view.console);
    }
  }
  if (!running) {
    cli_view = {};
    navigate_to(cli_return_page.id, cli_return_page.payload, page_transition::POP);
  }
}

static void show_cli_command_page(page_transition transition) {
  create_page_scaffold(page_kind::CLI_COMMAND, false, strings().cli_title, strings().cli_running,
                       gui2_core::navigation_safe_area(), transition);
  page_state.console_font_index =
      settings == nullptr ? 1 : std::clamp(settings->get_int("tw_gui2_console_font", 1), 0, 2);

  gui2_pages::progress_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.console_font = runtime_console_fonts[page_state.console_font_index];
  options.initial_text = strings().cli_running;
  options.subtitle = page_summary;
  cli_view = gui2_pages::build_progress_page(options);
  cli_consumed = 0;
  gui2_pages::operation_status progress;
  progress.total = 0;
  progress.state = gui2_pages::operation_state::RUNNING;
  gui2_pages::operation_labels labels;
  labels.running = strings().cli_running;
  labels.done = strings().cli_done;
  labels.failed = strings().cli_done;
  gui2_pages::update_progress(&cli_view, labels, progress);
}

// The checkbox is only there while data is not encrypted.
static bool startup_can_hide_system_ro(void) {
  if (startup != nullptr) return startup->can_hide_system_read_only();
  return decrypt == nullptr || !decrypt->is_encrypted();
}

static void system_ro_never_show_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
  lv_obj_t* toggle = static_cast<lv_obj_t*>(lv_event_get_target(event));
  system_ro_never_show = toggle != nullptr && lv_obj_has_state(toggle, LV_STATE_CHECKED);
  if (hardware != nullptr) hardware->vibrate(gui2_backend::haptic_channel::BUTTON);
}

static void answer_system_read_only(bool keep_read_only) {
  if (page_state.system_ro_from_mount) {
    // The page's buttons: its checkbox, mountsystemtoggle, back to %tw_back%.
    page_state.system_ro_from_mount = false;
    if (settings != nullptr && startup_can_hide_system_ro())
      settings->set("tw_never_show_system_ro_page", system_ro_never_show ? "1" : "0");
    if (mount != nullptr) mount->set_system_writable(!keep_read_only);
    navigate_to(page_kind::MOUNT, nullptr, page_transition::POP);
    return;
  }
  if (startup == nullptr) return;
  startup->answer_system_read_only(keep_read_only, system_ro_never_show);
}

static void system_ro_keep_cb(lv_event_t* event) {
  if (lv_event_get_code(event) != LV_EVENT_CLICKED || !accept_click(event)) return;
  answer_system_read_only(true);
}

static void system_ro_allow_cb(void*) {
  answer_system_read_only(false);
}

static void show_system_read_only_page(page_transition transition) {
  const int track_height = gui2_pages::wipe_track_height();
  create_page_scaffold(page_kind::SYSTEM_READ_ONLY, false, strings().sys_ro_title,
                       strings().sys_ro_summary, track_height + ui.cards_top_gap * 2, transition);

  gui2_pages::system_read_only_page_options options;
  options.content = main_content;
  options.metrics = &ui;
  options.strings = &strings();
  options.show_never_show = startup_can_hide_system_ro();
  options.never_show = system_ro_never_show;
  options.never_show_callback = system_ro_never_show_cb;
  options.keep_callback = system_ro_keep_cb;
  options.press_guard_callback = press_cancel_guard_cb;
  gui2_pages::build_system_read_only_page(options);

  page_state.system_ro_confirm.create(
      page_layer, ui, ui.content_left,
      ui.height - ui.status_height - track_height - ui.cards_top_gap * 2, ui.content_width,
      track_height, strings().sys_ro_swipe, system_ro_allow_cb, nullptr);
}

static void shutdown_gui2() {
  mount_task.join();
  mount_pending = false;
  storage_select_pending = false;
  if (storage_busy_overlay != nullptr) lv_obj_delete(storage_busy_overlay);
  storage_busy_overlay = nullptr;
  if (background != nullptr) background->stop();
  flush_hardware_settings();
  if (hardware != nullptr) {
    hardware->stop_brightness();
    if (hardware->take_brightness_error())
      std::fprintf(stderr, "GUI2: Unable to write brightness before shutdown\n");
  }
  if (screen != nullptr && screen->is_recording()) screen->stop_recording();
  status_controller.stop();
  if (terminal != nullptr && terminal->running()) terminal->stop();
  page_state.reboot.confirmation_slider.detach();
  page_host.clear();

  gui2_app::shutdown_graphics(&graphics);
  runtime_text_font = nullptr;
  runtime_keyboard_font = nullptr;
  runtime_status_font = nullptr;
  runtime_brand_font = nullptr;
  for (lv_font_t*& font : runtime_console_fonts) font = nullptr;
  pointer_indev = nullptr;
  gui2_core::configure_click_guard(nullptr, nullptr);
  status_view = {};
  page_layer = nullptr;
  main_content = nullptr;
  mouse_cursor = nullptr;
  quick_panel_view = {};
  quick_panel_controller = {};
  quick_record_button = nullptr;
  quick_record_label = nullptr;
  quick_feedback = nullptr;
  quick_brightness_binding = {};
  quick_brightness_dirty = false;
  screen_feedback.reset();
  screen_lock.reset();
  screen_actions.reset();
  wheel_scroll_controller.reset();
  screen = nullptr;
  reboot = nullptr;
  reboot_requested = false;
}

static bool gui2_loop_should_exit(void*) {
  return reboot_requested || startup_failed;
}

static void refresh_partition_list() {
  if (background == nullptr) return;
  const auto page = page_router.current();
  const char* list_type = nullptr;
  switch (page) {
    case page_kind::BACKUP: list_type = "backup"; break;
    case page_kind::RESTORE: list_type = "restore"; break;
    case page_kind::ADVANCED_WIPE: list_type = "wipe"; break;
    case page_kind::INSTALL_CONFIRM:
      if (page_state.install_image) list_type = "flashimg";
      break;
    default: break;
  }
  if (list_type == nullptr) return;

  static std::map<std::string, uint64_t> shown_revisions;
  const uint64_t revision = background->partition_list_revision(list_type);
  auto& shown = shown_revisions[list_type];
  if (revision == shown) return;
  shown = revision;

  refreshing_partition_choices.clear();
  const auto save_choices = [](const auto& targets, const auto& selected) {
    for (size_t i = 0; i < targets.size() && i < std::size(selected); ++i)
      refreshing_partition_choices[targets[i].mount_point] = selected[i];
  };
  switch (page) {
    case page_kind::BACKUP: save_choices(backup_targets, page_state.backup_selected); break;
    case page_kind::RESTORE: save_choices(restore_targets, page_state.restore_selected); break;
    case page_kind::ADVANCED_WIPE: save_choices(wipe_targets, page_state.wipe_selected); break;
    case page_kind::INSTALL_CONFIRM:
      if (install != nullptr && page_state.install_target_mount.empty())
        page_state.install_target_mount = install->image_target_for(install_file_text);
      break;
    default: break;
  }

  const int scroll = main_content == nullptr ? 0 : lv_obj_get_scroll_y(main_content);
  refreshing_partition_list = true;
  // Keep text inputs and the keyboard alive when refreshing backup/restore rows.
  if (page == page_kind::BACKUP)
    gui2_pages::refresh_backup_partitions(page_state.backup_view, backup_partition_options());
  else if (page == page_kind::RESTORE)
    gui2_pages::refresh_restore_partitions(page_state.restore_view, restore_partition_options());
  else
    navigate_to(page, nullptr, page_transition::REPLACE);
  if (page == page_kind::BACKUP || page == page_kind::RESTORE) page_host.settle();
  refreshing_partition_list = false;
  lv_obj_update_layout(main_content);
  lv_obj_scroll_to_y(main_content, scroll, LV_ANIM_OFF);
}

static void gui2_loop_tick(void*, uint64_t now_ms) {
  poll_startup(now_ms);
  if (splash_dismiss_pending && gui2_shell::splash_intro_finished()) {
    gui2_shell::dismiss_splash(&splash_view);
    splash_dismiss_pending = false;
  }
  if (!shell_ready) return;
  if (hardware != nullptr && hardware->take_brightness_error()) {
    show_hardware_error(strings().hardware_error);
    set_quick_feedback(strings().hardware_error);
  }
  const bool has_mouse = ev_has_mouse() != 0;
  if (has_mouse && mouse_cursor == nullptr)
    mouse_cursor = gui2_shell::create_mouse_cursor(pointer_indev, true, ui);
  if (mouse_cursor != nullptr) lv_obj_set_hidden(mouse_cursor, !has_mouse);
  // The legacy page loop runs whenever a page is up, which during startup is
  // only while it waits on one.
  if (background != nullptr) background->poll();
  complete_mount_request();
  if (!mount_pending) refresh_partition_list();
  const auto storage_page = page_router.current();
  if (!mount_pending && !mount_feedback.empty() &&
      lv_tick_elaps(mount_feedback_finished_ms) >= 3000) {
    mount_feedback.clear();
    refresh_mount_rows();
  }
  if (!mount_pending && (storage_page == page_kind::MOUNT || storage_page == page_kind::SELECT_STORAGE) &&
      now_ms - storage_last_poll_ms >= 500) {
    storage_last_poll_ms = now_ms;
    const auto snapshot = current_storage_snapshot();
    if (snapshot != storage_snapshot) {
      const int scroll = main_content == nullptr ? 0 : lv_obj_get_scroll_y(main_content);
      navigate_to(storage_page, nullptr, page_transition::REPLACE);
      lv_obj_update_layout(main_content);
      lv_obj_scroll_to_y(main_content, scroll, LV_ANIM_OFF);
    }
  }
  if (!mount_pending) poll_cli_command();
  advance_wheel_scroll(now_ms);
  screen_feedback.update(now_ms);
  if (page_state.console.body != nullptr && now_ms - page_state.console_last_poll_ms >= 100) {
    page_state.console_last_poll_ms = now_ms;
    poll_console(false);
  }
  if (page_state.install_progress.body != nullptr &&
      now_ms - page_state.install_last_poll_ms >= 100) {
    page_state.install_last_poll_ms = now_ms;
    poll_install_console();
    refresh_install_progress();
  }
  poll_wifi(now_ms);
  poll_network_storage();
  // A first subscription can initially be empty; consume the eventual worker
  // snapshot and hotplug changes without recreating the search field/keyboard.
  if (!mount_pending && mount != nullptr &&
      page_router.current() == page_kind::FILE_MANAGER &&
      now_ms - file_manager_otg_poll_ms >= 500) {
    file_manager_otg_poll_ms = now_ms;
    const auto key = file_manager_otg_key(mount->targets());
    if (key != file_manager_otg_snapshot) {
      const int scroll = main_content == nullptr ? 0 : lv_obj_get_scroll_y(main_content);
      clear_file_manager_view();
      build_file_manager_body(0);
      page_host.settle();
      lv_obj_update_layout(main_content);
      lv_obj_scroll_to_y(main_content, scroll, LV_ANIM_OFF);
    }
  }
  if (file_manager != nullptr) {
    static uint64_t seen_file_revision = 0;
    const auto revision = file_manager->revision();
    if (revision != seen_file_revision) {
      seen_file_revision = revision;
      if (page_router.current() == page_kind::FILE_MANAGER) {
        clear_file_manager_view();
        build_file_manager_body(0);
        page_host.settle();
      }
    }
  }
  if (page_state.fastbootd_console.body != nullptr &&
      now_ms - page_state.fastbootd_last_poll_ms >= 100) {
    page_state.fastbootd_last_poll_ms = now_ms;
    poll_fastbootd_console();
  }
  if (page_state.tool_progress.body != nullptr &&
      now_ms - page_state.tool_last_poll_ms >= 100) {
    page_state.tool_last_poll_ms = now_ms;
    poll_tool_console();
    refresh_tool_progress();
  }
  if (page_state.sideload_progress.body != nullptr &&
      now_ms - page_state.sideload_last_poll_ms >= 100) {
    page_state.sideload_last_poll_ms = now_ms;
    poll_sideload_console();
    refresh_sideload_progress();
  }
  if (page_state.terminal_view.output.body != nullptr &&
      now_ms - page_state.terminal_last_poll_ms >= 100) {
    page_state.terminal_last_poll_ms = now_ms;
    poll_terminal();
  }
  if (page_state.wipe_progress.body != nullptr && now_ms - page_state.wipe_last_poll_ms >= 100) {
    page_state.wipe_last_poll_ms = now_ms;
    poll_wipe_console();
    refresh_wipe_progress();
  }
  if (page_state.decrypt_prompt_ms != 0 &&
      page_router.current() == page_kind::DECRYPT) {
    const auto state = decrypt == nullptr ? gui2_backend::decrypt_state::IDLE : decrypt->state();
    if (state != gui2_backend::decrypt_state::RUNNING) {
      refresh_decrypt_progress();
    }
  }
  if (page_state.decrypt_progress.body != nullptr &&
      now_ms - page_state.decrypt_last_poll_ms >= 100) {
    page_state.decrypt_last_poll_ms = now_ms;
    poll_decrypt_console();
    refresh_decrypt_progress();
  }
  if (page_state.restore_progress.body != nullptr &&
      now_ms - page_state.restore_last_poll_ms >= 100) {
    page_state.restore_last_poll_ms = now_ms;
    poll_restore_console();
    refresh_restore_progress();
  }
  if (page_state.backup_progress.body != nullptr &&
      now_ms - page_state.backup_last_poll_ms >= 100) {
    page_state.backup_last_poll_ms = now_ms;
    poll_backup_console();
    refresh_backup_progress();
  }
}

static bool input_locked(void) {
  return screen_lock.visible() || (screen != nullptr && screen->is_screen_off());
}

static void gui2_loop_key_action(void*, gui2_key_action key_action) {
  if (!shell_ready) return;
  if ((key_action == gui2_key_action::BACK || key_action == gui2_key_action::HOME) &&
      (input_locked() || mount_pending))
    return;
  if (key_action == gui2_key_action::SCREENSHOT) {
    close_quick_menu();
    screen_actions.request_screenshot();
  } else if (key_action == gui2_key_action::BACK) {
    navigate_back();
  } else if (key_action == gui2_key_action::HOME) {
    // The pages' <touch key="home"/>: back to main, unless a job owns the screen.
    if (page_is_progress(page_router.current()) ||
        page_router.current() == page_kind::SYSTEM_READ_ONLY ||
        page_router.current() == page_kind::DECRYPT ||
        page_router.current() == page_kind::FASTBOOTD)
      return;
    if (fastboot_mode)
      navigate_to(page_kind::FASTBOOTD, nullptr, page_transition::POP);
    else
      navigate_to(page_kind::HOME, nullptr, page_transition::POP);
  } else if (key_action == gui2_key_action::TOGGLE_SCREEN) {
    if (screen_actions.toggle_screen()) screen_lock.show();
  }
}

static bool terminal_has_focus(void) {
  return terminal != nullptr && page_router.current() == page_kind::CONSOLE &&
         page_state.console_tab == 1;
}

// Route character input to the terminal or the active field
// the on-screen keyboard is typing into.
static void gui2_loop_char(void*, int ch) {
  if (!shell_ready || input_locked() || mount_pending) return;
  if (terminal_has_focus()) {
    terminal->send_char(ch);
    return;
  }
  if (auto* keyboard = gui2_components::keyboard::current()) keyboard->type(ch);
}

static void gui2_loop_key(void*, int key_code) {
  if (!shell_ready || input_locked() || mount_pending) return;
  if (terminal_has_focus()) {
    terminal->send_key(key_code);
    return;
  }
  auto* keyboard = gui2_components::keyboard::current();
  if (keyboard == nullptr) return;
  if (key_code == KEY_LEFT) keyboard->move_cursor(false);
  if (key_code == KEY_RIGHT) keyboard->move_cursor(true);
}

static void gui2_loop_wheel(void*, int wheel) {
  if (!shell_ready || mount_pending || main_content == nullptr || quick_menu_input_active() ||
      pointer_indev == nullptr)
    return;
  lv_point_t point;
  lv_indev_get_point(pointer_indev, &point);
  lv_area_t content_area;
  lv_obj_get_coords(main_content, &content_area);
  const bool over_content = point.x >= content_area.x1 && point.x <= content_area.x2 &&
                            point.y >= content_area.y1 && point.y <= content_area.y2;
  if (over_content) queue_wheel_scroll(wheel);
}

static void gui2_loop_after_present(void*, bool presented) {
  if (!shell_ready) return;
  screen_actions.process_after_present();
  // A page opened after rendering must wait for its own first frame.
  if (!page_state.install_console_armed &&
      gui2_pages::console_window_frame_arms(presented, rendered_install_page,
                                            rendered_page_sequence == page_sequence) &&
      page_router.current() == page_kind::INSTALL_PROGRESS &&
      page_state.install_progress.console.body != nullptr)
    page_state.install_console_armed = true;
  if (!page_state.decrypt_console_armed &&
      gui2_pages::console_window_frame_arms(presented, rendered_decrypt_page,
                                            rendered_page_sequence == page_sequence) &&
      page_router.current() == page_kind::DECRYPT_PROGRESS &&
      page_state.decrypt_progress.console.body != nullptr)
    page_state.decrypt_console_armed = true;
}

static void gui2_loop_before_render(void*) {
  if (!shell_ready) return;
  status_controller.refresh_if_requested();
  rendered_install_page = page_router.current() == page_kind::INSTALL_PROGRESS;
  rendered_decrypt_page = page_router.current() == page_kind::DECRYPT_PROGRESS;
  rendered_page_sequence = page_sequence;
}

void gui2_notify_battery_changed(int capacity, bool charging) {
  status_controller.set_battery_status({capacity, charging});
}

int gui2_start(const gui2_context* context) {
  if (context == nullptr || context->settings == nullptr || context->hardware == nullptr ||
      context->screen == nullptr || context->reboot == nullptr)
    return GUI2_EXIT_INITIALIZATION_FAILED;

  settings = context->settings;
  hardware = context->hardware;
  screen = context->screen;
  reboot = context->reboot;
  console = context->console;
  log_export = context->log_export;
  wipe = context->wipe;
  decrypt = context->decrypt;
  backup = context->backup;
  mount = context->mount;
  terminal = context->terminal;
  wifi = context->wifi;
  network_storage = context->network_storage;
  file_manager = context->file_manager;
  install = context->install;
  restore = context->restore;
  startup = context->startup;
  sideload = context->sideload;
  tools = context->tools;
  background = context->background;
  fastboot_mode = context->fastboot_mode;
  current_language = language_from_code(settings->get_string("tw_language", "en"));
  pending_language = current_language;
  startup_language_known = startup == nullptr;
  gui2_console::set_language(current_language);
  startup_failed = false;
  shell_ready = false;
  reboot_requested = false;
  screen_actions.reset();

  if (!gui2_app::initialize_graphics(context, &graphics, lv_tick_ms)) {
    shutdown_gui2();
    return GUI2_EXIT_INITIALIZATION_FAILED;
  }
  runtime_text_font = graphics.text_font;
  runtime_status_font = graphics.status_font;
  runtime_brand_font = graphics.brand_font;
  runtime_keyboard_font = graphics.keyboard_font;
  for (size_t i = 0; i < std::size(runtime_console_fonts); ++i)
    runtime_console_fonts[i] = graphics.console_fonts[i];
  pointer_indev = graphics.pointer_indev;
  gui2_core::configure_click_guard(pointer_indev, hardware);
  gui2_input_set_power_key(settings->get_int("tw_power_button", 0));

  if (startup != nullptr) {
    gui2_shell::gui_shell_base_options metrics_options;
    metrics_options.text_font = runtime_text_font;
    metrics_options.status_font = runtime_status_font;
    metrics_options.brand_font = runtime_brand_font;
    metrics_options.keyboard_font = runtime_keyboard_font;
    gui2_shell::init_ui_metrics(metrics_options);
    splash_device = startup->device_label();
    gui2_shell::splash_options splash;
    splash.layer = lv_layer_top();
    splash.metrics = &ui;
    splash.text_font = runtime_status_font;
    splash.small_font = runtime_console_fonts[1];
    splash.version = gui2_shell::version_text();
    splash.device = splash_device.c_str();
    splash_view = gui2_shell::create_splash(splash);
    splash_started_ms = monotonic_ms();
    splash_dismiss_pending = false;
    startup->start();
  } else {
    if (!create_pages()) {
      shutdown_gui2();
      return GUI2_EXIT_INITIALIZATION_FAILED;
    }
    if (data_locked()) enter_decrypt_flow(page_transition::NONE);
  }

  gui2_app::loop_callbacks callbacks;
  callbacks.should_exit = gui2_loop_should_exit;
  callbacks.on_tick = gui2_loop_tick;
  callbacks.on_key_action = gui2_loop_key_action;
  callbacks.on_wheel = gui2_loop_wheel;
  callbacks.on_char = gui2_loop_char;
  callbacks.on_key = gui2_loop_key;
  callbacks.before_render = gui2_loop_before_render;
  callbacks.after_present = gui2_loop_after_present;
  gui2_app::run_gui2_loop(screen, pointer_indev, nullptr, callbacks);

  if (network_storage != nullptr) network_storage->stop();
  if (file_manager != nullptr) file_manager->stop();
  network_connection.password.clear();
  if (startup != nullptr) {
    startup->finish();
    startup = nullptr;
  }
  splash_view = {};
  shell_ready = false;
  if (startup_failed) {
    shutdown_gui2();
    return GUI2_EXIT_STARTUP_FAILED;
  }
  shutdown_gui2();
  return 0;
}
