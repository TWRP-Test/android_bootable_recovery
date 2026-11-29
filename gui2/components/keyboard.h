#ifndef GUI2_COMPONENTS_KEYBOARD_H
#define GUI2_COMPONENTS_KEYBOARD_H

#include <string>
#include <vector>

#include "core/ui_metrics.h"
#include "i18n/i18n.h"
#include "lvgl.h"

namespace gui2_components {

// On-screen keyboard built from ordinary buttons rather than LVGL's button
// matrix. The matrix cannot colour one key differently from the rest, and its
// handler treats several glyphs as its own, which left the close key doing
// nothing until it was intercepted. Owning the keys outright gets the layout
// the design asks for and keeps the behaviour in one place.

enum class keyboard_layout {
  LETTERS,
  SYMBOLS,
  NUMBER,
};

using keyboard_callback = void (*)(void* user_data);
using keyboard_input_callback = void (*)(void* user_data, int codepoint);

enum class keyboard_action {
  CTRL,
  ESCAPE,
  TAB,
  BACKSPACE,
  UP,
  DOWN,
  LEFT,
  RIGHT,
};
using keyboard_action_callback = void (*)(void* user_data, keyboard_action action);

struct keyboard_options {
  lv_obj_t* parent = nullptr;
  const gui2_core::ui_metrics* metrics = nullptr;
  const gui2_i18n::language_pack* strings = nullptr;
  lv_obj_t* textarea = nullptr;
  keyboard_layout layout = keyboard_layout::LETTERS;
  // Pages that type into a field the user has to tap first start hidden.
  bool start_hidden = false;
  // Form owns a single focused caret, visible only while this keyboard is open.
  bool manage_field_focus = false;
  bool pin_entry = false;
  bool show_hide_key = true;
  // An extra row of the punctuation a shell needs, which is otherwise two
  // layout switches away.
  bool shell_row = false;
  // The enter key. Without one it simply puts the keyboard away, and the hide
  // key always does.
  keyboard_callback accept_callback = nullptr;
  keyboard_callback hidden_callback = nullptr;
  keyboard_callback shown_callback = nullptr;
  // Fired for every key so the caller can add its own feedback.
  keyboard_callback key_callback = nullptr;
  keyboard_input_callback input_callback = nullptr;
  keyboard_action_callback action_callback = nullptr;
  void* user_data = nullptr;
};

// Blank space kept under the bottom row, so the keys clear the gesture bar by
// as much as the user wants. Held here rather than passed in, because every
// page that reserves keyboard space has to agree on it.
void set_keyboard_lift(int pixels);
int keyboard_lift();
void set_keyboard_keep_navigation(bool enabled);
bool keyboard_keep_navigation();

// The visible keyboard panel height, including the user's bottom margin.
int keyboard_height(const gui2_core::ui_metrics& metrics, keyboard_layout layout,
                    bool shell_row = false);

// Panel plus navigation when the keyboard navigation option is enabled.
// Use metrics.height - this height for placement and content-area calculations.
int keyboard_reserved_height(const gui2_core::ui_metrics& metrics, keyboard_layout layout,
                             bool shell_row = false);

// Key rows and padding without the user's extra bottom margin.
int keyboard_base_height(const gui2_core::ui_metrics& metrics, keyboard_layout layout,
                         bool shell_row = false);

class keyboard {
 public:
  lv_obj_t* create(const keyboard_options& options);
  // Forgets the objects without deleting them, for when the page that owns
  // them is torn down.
  void detach();

  void show();
  void hide(bool force = false);
  // Deletes the objects. detach() only forgets them, which leaves a keyboard
  // parented to the top layer on screen after its page is gone.
  void dismiss();
  bool visible() const;

  // Types into this field, and shows the keyboard, when the field is tapped.
  // One keyboard can serve several fields this way.
  void bind(lv_obj_t* textarea);

  lv_obj_t* root() const {
    return root_;
  }

  // The active editing target, including a temporarily hidden keyboard.
  static keyboard* current();
  // Hides the software keyboard after an actual physical-keyboard press.
  static void notify_hardware_keyboard_input();
  // HardwareKeyboard's characters (8 backspace, 13 enter) and the arrow keys.
  void type(int ch);
  void move_cursor(bool right);
  void move_vertical(bool down);

 private:
  enum class key_kind {
    CHARACTER,
    SHIFT,
    BACKSPACE,
    ENTER,
    TO_SYMBOLS,
    TO_LETTERS,
    HIDE,
    CTRL,
    ESCAPE,
    TAB,
    CURSOR_UP,
    CURSOR_DOWN,
    CURSOR_LEFT,
    CURSOR_RIGHT,
    COPY,
    PASTE,
    CARET,  // the inert divider inside the cursor group
  };

  struct key {
    key_kind kind = key_kind::CHARACTER;
    std::string label;   // what the key shows
    std::string text;    // what it types, when it types
    float weight = 1.0f;
    bool symbol_font = false;
    bool accent = false;
    bool subdued = false;  // the function row and the modifier keys
    // Adjacent keys sharing a non-zero id are drawn on one background, the way
    // the cursor pad reads as a single control rather than three keys.
    int group = 0;
  };

  void build_rows();
  void clear_rows();
  lv_obj_t* add_row(int width, int height, int gap);
  lv_obj_t* add_key(lv_obj_t* parent, const key& definition, int width, int height, int radius,
                    bool inside_group);
  void handle(const key& definition);
  void focus_next();
  void hide_internal();
  void clear_field_focus();
  static void key_event_cb(lv_event_t* event);
  static void focus_event_cb(lv_event_t* event);
  static void root_delete_cb(lv_event_t* event);

  std::vector<key> function_row() const;
  std::vector<key> shell_row() const;
  std::vector<std::vector<key>> letter_rows() const;
  std::vector<std::vector<key>> symbol_rows() const;
  std::vector<std::vector<key>> number_rows() const;

  lv_obj_t* root_ = nullptr;  // Fixed clipping viewport above navigation.
  lv_obj_t* rows_ = nullptr;  // Panel animated within the viewport.
  const gui2_core::ui_metrics* metrics_ = nullptr;
  const gui2_i18n::language_pack* strings_ = nullptr;
  lv_obj_t* textarea_ = nullptr;
  std::vector<lv_obj_t*> fields_;
  keyboard_layout layout_ = keyboard_layout::LETTERS;
  bool shifted_ = true;
  bool ctrl_pending_ = false;
  lv_obj_t* ctrl_button_ = nullptr;
  bool shell_row_ = false;
  bool pin_entry_ = false;
  bool show_hide_key_ = true;
  keyboard_callback accept_callback_ = nullptr;
  keyboard_callback hidden_callback_ = nullptr;
  keyboard_callback shown_callback_ = nullptr;
  keyboard_callback key_callback_ = nullptr;
  keyboard_input_callback input_callback_ = nullptr;
  keyboard_action_callback action_callback_ = nullptr;
  void* user_data_ = nullptr;
  static void slide_y_cb(void* target, int32_t value);
  static void hidden_anim_done(lv_anim_t* anim);
  bool manually_hidden_ = false;
  bool manage_field_focus_ = false;

  std::vector<key> keys_;  // stable storage the buttons point into
};

}  // namespace gui2_components

#endif  // GUI2_COMPONENTS_KEYBOARD_H
