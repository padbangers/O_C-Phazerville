// Copyright 2019 Patrick Dowling
//
// Author: Patrick Dowling (pld@gurkenkiste.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//

#include "OC_apps.h"
#include "OC_global_settings.h"
#include "OC_io_settings_menu.h"
#include "OC_calibration.h"
#include "VBiasManager.h"
#include "OC_ui.h"
#include "OC_backup.h"
#include "OC_midi_learn.h"
#include "OC_strings.h"
#include "icons.h"

#ifndef NO_HEMISPHERE
namespace HS { // applets/_config.h
  int get_applet_count();
  bool applet_is_hidden(const int& index);
  uint16_t get_applet_categories(const int index);
  int get_category_count();
  const char * get_category_name(const int category);
  int get_applet_by_name(const int position);
  bool get_applet_help(const int index, const int slot, char (*text)[22]);
  void get_applet_about(const int index, char (*lines)[22]);
  const char * get_applet_name(const int index);
  const uint8_t * get_applet_icon(const int index);
}
#endif

#if defined(ARDUINO_TEENSY41) && !defined(NO_HEMISPHERE)
#define ENABLE_AUDIO_SWITCHER // the Audio Rack is in Quadrants
#include "audio_applets/_about.h"
#endif

namespace OC {

// This isn't necessarily ideal place for this to live, but it's simultaneously
// global (there can be only one) and app-specific. Really we kind of want some
// kind of popup/overlay/menu stack.
static IOSettingsMenu io_settings_menu;

// ---------------------------------------------------------------------------
// Z menu: hold Z to see it. Turning the right encoder keeps it open after Z
// is let go, pushing it opens the entry. The Z + button shortcuts stay.
// Presets: A = Load, B = Save, X = Copy Settings.
// The left encoder picks what (Full Setup, Clock, Applets, Audio, Full
// Screen), the right encoder picks the slot, B does it.
//
// All pages look the same: title, line, content, line, and on the bottom line
// what Z does. If B does something, it is at the top right.
// ---------------------------------------------------------------------------
namespace zmenu {

// MAIN is shown while Z is held too (CLOSED), with the cursor on Apps.
// ROOT is the preset menu, STORAGE picks where to back up to, JOB does it.
enum Level : uint8_t { CLOSED, MAIN, CONFIGS, ROOT, LIST, PREVIEW, COPY, BANK, DELETE, STORAGE, JOB, GAMEPAD, MIDI_LIST, MIDI_EDIT, APPLETS, AUDIO };

enum MainItem : uint8_t {
  M_APPS, M_APPLETS, M_AUDIO, M_LOAD, M_SAVE, M_CONFIGS, M_PRESETS, M_IO, M_SCREENSAVER, M_BACKUP, M_RESTORE,
  M_COUNT
};
static const char main_names[M_COUNT][17] PROGMEM = {
  "App Switcher", "Applet Switcher", "Audio Rack", "Load Preset", "Save Preset", "Device Configs",
  "Presets", "App I/O", "Screensaver", "Backup", "Restore"
};
// the shortcut of an entry, shown behind it
static const char main_keys[M_COUNT][4] PROGMEM = {
  "Z+R", "", "X+Y", "", "", "", "Z+X", "Z+L", "Z+A", "", ""
};
enum PresetItem : uint8_t { P_LOAD, P_SAVE, P_COPY, P_BANK, P_DELETE, P_COUNT };
static const char preset_names[P_COUNT][14] PROGMEM = { "Load", "Save", "Copy Settings", "Bank", "Delete" };
static const char preset_keys[P_COUNT][2] PROGMEM = { "A", "B", "X", "", "" };
enum StorageItem : uint8_t { ST_INTERNAL, ST_EXTERNAL, ST_COUNT };
static const char storage_names[ST_COUNT][17] PROGMEM = { "Internal", "External (USB-C)" };
static const char page_names[AppBase::APP_PAGE_COUNT][20] PROGMEM = {
  "General Settings", "Input Mapping",
  "Clock Setup", "Audio Setup", "Overview",
  "Quantizers", "MIDI Maps", "MIDI Routing", "Show / Hide Applets"
};
static const char page_keys[AppBase::APP_PAGE_COUNT][4] PROGMEM = {
  "", "B+Y", "A+B", "X+Y", "A+Y", "", "", "", ""
};
// device settings, listed after the app's pages in Device Configs
enum SetupItem : uint8_t {
  S_FIRST = 0x80,
#ifdef USB_GAMEPAD
  S_GAMEPAD = S_FIRST,
  S_MIDI_LEARN,
#else
  S_MIDI_LEARN = S_FIRST,
#endif
  S_JUMP_LOADS,
  S_ENCODER_ACCEL,
  S_DEBUG, S_END
};
// the last entry of every list, not selectable: what Z does there
// (Back, or in the main menu Exit / Clock Start)
constexpr uint8_t ID_BACK = 0xFF;
constexpr int CONFIG_COUNT = AppBase::APP_PAGE_COUNT + (S_END - S_FIRST);
constexpr int MAX_LIST = (M_COUNT > CONFIG_COUNT ? M_COUNT : CONFIG_COUNT) + 1;
constexpr int FULL_SCREEN_APPS = AppBase::PRESET_PART_COUNT; // last mode
constexpr int MODE_COUNT = FULL_SCREEN_APPS + 1;
// in flash: Teensy 4 would copy const data into RAM1
// B:Load fits beside at most 12 characters
static const char mode_names[MODE_COUNT][13] PROGMEM = {
  "Full Setup", "CV Setup", "Clock", "Applets",
  "Applet A", "Applet B", "Applet X", "Applet Y",
  "Audio St", "Audio L", "Audio R", "MIDI Learn", "App Settings"
};
// the position or channel a library part saves from and loads into
static char into(int m) {
  if (m >= AppBase::PRESET_APPLET_A && m <= AppBase::PRESET_APPLET_Y) return FL("ABXY")[m - AppBase::PRESET_APPLET_A];
  if (m == AppBase::PRESET_AUDIO_L) return 'L';
  if (m == AppBase::PRESET_AUDIO_R) return 'R';
  return 0;
}

static const char copy_kind_names[AppBase::COPY_KIND_COUNT][8] PROGMEM = { "Applets", "Audio" };

static Level level = CLOSED;
static bool saving = false;
static int8_t mode = 0;
static int8_t cursor = 0;
static int8_t copy_kind = 0;
static int8_t copy_source = -1; // Copy page: the picked source, -1 = none yet
static int8_t copy_option = -1; // Copy page: the option dialog's cursor, -1 = not shown
static int8_t main_cursor = 0; // index into the shown entries
static int8_t sub_cursor = 0;  // Device Configs
static int8_t root_cursor = 0; // Presets
static int8_t storage_cursor = 0; // Backup, Restore
static bool restoring = false; // STORAGE and JOB: Restore instead of Backup
static int internal_files = 0; // in the internal backup, read when the page opens
static int8_t bank_cursor = 0;
static bool confirm = false;   // DELETE, APPLETS, AUDIO: asking
static bool direct = false;    // LIST or APPLETS was opened by the app's shortcut: Z closes it
static Level list_back = CLOSED; // LIST: where Z goes back to, unless direct
#ifdef USB_GAMEPAD
#include "OC_gamepad_page.h"
#endif
static void DrawFrame(const char *b, const char *z, const char *hint = nullptr);
static void DrawScrollbar(int first, int hidden);
static void DrawModeHeader(const char *name);
static void print_right(int y, const char *text);
#ifdef ENABLE_MIDI_LEARN
#include "OC_midi_learn_page.h"
#endif
#ifndef NO_HEMISPHERE
#include "OC_info_page.h"
#include "OC_applet_page.h"
#endif
#ifdef ENABLE_AUDIO_SWITCHER
#include "OC_audio_page.h"
#endif
static bool want_screensaver = false;
// a page, App I/O or the App Menu opened from the menu: where Z goes back to
static Level back_level = CLOSED;
static int8_t back_cursor = 0;
static char message[24];
static uint32_t z_down_ms = 0; // when Z went down, for the hold screen
constexpr uint32_t HOLD_SCREEN_DELAY_MS = 150; // a quick tap on Z (clock) shows nothing

// Z held on its own: the hold screen with its shortcuts
static bool z_hold_screen() {
#ifdef VOR
  return false; // the M button belongs to VBias there
#endif
  return level == CLOSED && ui.read_deliberate(CONTROL_BUTTON_Z)
      && millis() - z_down_ms >= HOLD_SCREEN_DELAY_MS;
}

static bool available(const AppBase *app, int m) {
  if (m == FULL_SCREEN_APPS) return saving; // loads at power-on
  return (app->preset_parts() >> m) & 1u;
}
static int first_mode(const AppBase *app) {
  for (int m = 0; m < MODE_COUNT; ++m)
    if (available(app, m)) return m;
  return -1;
}
static void step_mode(const AppBase *app, int dir) {
  for (int m = mode + dir; m >= 0 && m < MODE_COUNT; m += dir) {
    if (available(app, m)) { mode = m; return; }
  }
}
static bool is_open() { return level != CLOSED; }
static void close() { level = CLOSED; }
FLASHMEM __attribute__((noinline)) static bool can_preview(const AppBase *app) {
  const auto part = AppBase::PresetPart(mode);
  return level == LIST && !saving && mode >= 0 && mode < FULL_SCREEN_APPS
      && app->preset_part_one_line(part) && app->preset_part_filled(part, cursor);
}
// something of the whole preset is saved there
FLASHMEM __attribute__((noinline)) static bool slot_used(const AppBase *app, int slot) {
  return app->preset_part_filled(AppBase::PRESET_ALL, slot) || app->preset_part_filled(AppBase::PRESET_AUDIO, slot);
}
// remember the list before opening something from it, for Z: Back
FLASHMEM __attribute__((noinline)) static void leave_menu() {
  back_level = level;
  back_cursor = main_cursor;
  close();
}
FLASHMEM __attribute__((noinline)) static void back_to_menu() {
  if (back_level == CLOSED) return;
  level = back_level;
  main_cursor = back_cursor;
  back_level = CLOSED;
}
// a tap on Z closes the page now showing; not on the Clock Setup (start/stop)
FLASHMEM __attribute__((noinline)) static bool z_closes_page(const AppBase *app) {
  const int page = app->open_app_page();
  return page >= 0 && page != AppBase::PAGE_CLOCK;
}

FLASHMEM __attribute__((noinline)) static bool has_page(const AppBase *app, int page) { return (app->app_pages() >> page) & 1u; }

// The entries a list shows, as MainItem, AppPage, SetupItem etc.; returns how many.
FLASHMEM __attribute__((noinline)) static int list_items(const AppBase *app, Level lv, uint8_t *ids) {
  int n = 0;
  if (lv == CONFIGS) {
    for (int p = AppBase::PAGE_GENERAL; p < AppBase::APP_PAGE_COUNT; ++p) {
      if (has_page(app, p)) ids[n++] = p;
      if (p != AppBase::PAGE_MIDI_ROUTING) continue;
      // together with the MIDI pages
#ifdef ENABLE_MIDI_LEARN
      ids[n++] = S_MIDI_LEARN;
#endif
#ifdef USB_GAMEPAD
      ids[n++] = S_GAMEPAD;
#endif
    }
    for (int s = S_JUMP_LOADS; s < S_END; ++s) {
      if (s == S_JUMP_LOADS && app->jump_loads() < 0) continue;
      ids[n++] = s;
    }
  } else if (lv == ROOT) {
    for (int p = 0; p < P_COUNT; ++p) {
      if (p == P_COPY && !app->copy_kinds()) continue;
      if ((p == P_BANK || p == P_DELETE) && app->current_bank() < 0) continue;
      ids[n++] = p;
    }
  } else if (lv == STORAGE) {
    for (int i = 0; i < ST_COUNT; ++i) ids[n++] = i;
  } else {
    for (int m = 0; m < M_COUNT; ++m) {
      bool shown = true;
      switch (m) {
        case M_IO: shown = app->io_menu_available(); break;
        case M_LOAD: shown = app->preset_parts(); break;
        case M_AUDIO: shown = has_page(app, AppBase::PAGE_AUDIO); break;
        case M_APPLETS: shown = app->applet_in_slot(0) >= 0; break;
        default: break;
      }
      if (shown) ids[n++] = m;
    }
  }
  ids[n++] = ID_BACK;
  return n;
}
static int8_t &list_cursor(Level lv) {
  switch (lv) {
    case CONFIGS: return sub_cursor;
    case ROOT:    return root_cursor;
    case STORAGE: return storage_cursor;
    default:      return main_cursor;
  }
}
static bool is_list(Level lv) { return lv == MAIN || lv == CONFIGS || lv == ROOT || lv == STORAGE; }
static void open_presets() { level = ROOT; root_cursor = 0; }

FLASHMEM __attribute__((noinline)) static void step_list(const AppBase *app, Level lv, int dir) {
  uint8_t ids[MAX_LIST];
  const int n = list_items(app, lv, ids);
  int8_t &c = list_cursor(lv);
  c = constrain(c + dir, 0, n - 2); // the last entry (Z) only tells what Z does
}

static void open_list(const AppBase *app, bool save);
static void open_copy(const AppBase *app);

FLASHMEM __attribute__((noinline)) static void open_preset_item(const AppBase *app, int item) {
  switch (item) {
    case P_LOAD: open_list(app, false); break;
    case P_SAVE: open_list(app, true); break;
    case P_COPY: open_copy(app); break;
    case P_BANK: bank_cursor = app->current_bank(); level = BANK; break;
    case P_DELETE: open_list(app, false); confirm = false; level = DELETE; break;
    default: break;
  }
}

// Pushing the right encoder on an entry
FLASHMEM __attribute__((noinline)) static void open_entry(AppBase *app) {
  uint8_t ids[MAX_LIST];
  const int n = list_items(app, level, ids);
  const int8_t c = list_cursor(level);
  if (c < 0 || c >= n) return;
  const int id = ids[c];

  if (id == ID_BACK) return; // no function, Z does it
  if (level == ROOT) { open_preset_item(app, id); return; }
  if (level == STORAGE) {
    level = JOB;
    if (id == ST_EXTERNAL) Backup::StartUsb(restoring); // the page on the computer does the rest
    else internal_files = Backup::InternalFiles();
    return;
  }
  if (level == CONFIGS) {
    if (id < AppBase::APP_PAGE_COUNT) {
      leave_menu();
      app->OpenAppPage(AppBase::AppPage(id));
    } else if (id == S_ENCODER_ACCEL) {
      const bool enabled = !global_settings.encoders_enable_acceleration;
      ui.encoders_enable_acceleration(enabled);
      global_settings.encoders_enable_acceleration = enabled;
#ifdef USB_GAMEPAD
    } else if (id == S_GAMEPAD) {
      gamepad::learning = false;
      level = GAMEPAD;
#endif
#ifdef ENABLE_MIDI_LEARN
    } else if (id == S_MIDI_LEARN) {
      level = MIDI_LIST;
#endif
    } else if (id == S_JUMP_LOADS) {
      app->SetJumpLoads((app->jump_loads() + 1) % AppBase::JUMP_COUNT); // saved with the next preset
    } else if (id == S_DEBUG) {
      close();
      ui.DebugStats();
    }
    return;
  }
  switch (id) {
    case M_APPS: leave_menu(); ui.JumpToMenu(); break;
#ifndef NO_HEMISPHERE
    case M_APPLETS: applets::Open(app, 0); direct = false; level = APPLETS; break;
#endif
    case M_AUDIO: leave_menu(); app->OpenAppPage(AppBase::PAGE_AUDIO); break;
    case M_CONFIGS: level = CONFIGS; sub_cursor = 0; break;
    case M_PRESETS: open_presets(); break;
    case M_LOAD:
    case M_SAVE: open_list(app, id == M_SAVE); list_back = MAIN; break;
    case M_IO: leave_menu(); app->EditIOSettings(); break;
    case M_SCREENSAVER: close(); want_screensaver = true; break;
    case M_BACKUP:
    case M_RESTORE: restoring = id == M_RESTORE; storage_cursor = 0; level = STORAGE; break;
    default: break;
  }
}

// Copy page: move the cursor to the next valid item in that direction
FLASHMEM __attribute__((noinline)) static void step_copy_cursor(const AppBase *app, int from, int dir) {
  const auto kind = AppBase::CopyKind(copy_kind);
  for (int i = from + dir; i >= 0 && i < app->copy_items(kind); i += dir) {
    if (app->copy_item_valid(kind, i)) { cursor = i; return; }
  }
}
FLASHMEM __attribute__((noinline)) static void step_copy_kind(const AppBase *app, int dir) {
  for (int k = copy_kind + dir; k >= 0 && k < AppBase::COPY_KIND_COUNT; k += dir) {
    if ((app->copy_kinds() >> k) & 1) {
      copy_kind = k;
      cursor = 0;
      if (!app->copy_item_valid(AppBase::CopyKind(k), 0)) step_copy_cursor(app, 0, 1);
      return;
    }
  }
}
FLASHMEM __attribute__((noinline)) static void open_copy(const AppBase *app) {
  if (!app->copy_kinds()) return;
  copy_kind = -1;
  copy_source = -1;
  copy_option = -1;
  step_copy_kind(app, 1);
  level = COPY;
}
FLASHMEM __attribute__((noinline)) static void copy_execute(AppBase *app) {
  const auto kind = AppBase::CopyKind(copy_kind);
  if (copy_source < 0) { // pick the source, then the target
    copy_source = cursor;
    step_copy_cursor(app, cursor, 1);
    if (cursor == copy_source) step_copy_cursor(app, cursor, -1);
    return;
  }
  if (cursor == copy_source || !app->copy_compatible(kind, copy_source, cursor)) return;
  if (copy_option < 0 && app->copy_options(kind) > 0) { // ask first
    copy_option = 0;
    return;
  }
  char from[4];
  strncpy(from, app->copy_item_name(kind, copy_source), sizeof(from) - 1);
  from[sizeof(from) - 1] = 0;
  const bool done = app->CopyItem(kind, copy_source, cursor, copy_option < 0 ? 0 : copy_option);
  close();
  if (done) {
    snprintf(message, sizeof(message), FL("Copied %s to %s!"), from, app->copy_item_name(kind, cursor));
    HS::PokePopup(HS::MESSAGE_POPUP, message);
  }
}


FLASHMEM __attribute__((noinline)) static void open_list(const AppBase *app, bool save) {
  saving = save;
  mode = first_mode(app);
  const int current = app->current_preset();
  cursor = (current >= 0 && current < AppBase::kPresetSlots) ? current : 0;
  direct = false;
  list_back = ROOT;
  level = LIST;
}

static void popup(const char *text, char slot) {
  snprintf(message, sizeof(message), text, slot);
  HS::PokePopup(HS::MESSAGE_POPUP, message);
}

// Same steps as a long-press save in the App Menu.
FLASHMEM __attribute__((noinline)) static void save_full_screen_apps(AppBase *app) {
  close();
  app->DispatchAppEvent(APP_EVENT_SUSPEND);
  CORE::app_isr_enabled = false;
  delay(1);
  draw_save_message(0);
  SaveAppData();
  for (int c = 0; c < 120; c += 6) { draw_save_message(c); delay(10); }
  CORE::app_isr_enabled = true;
  app->DispatchAppEvent(APP_EVENT_RESUME);
  HS::PokePopup(HS::MESSAGE_POPUP, FL("Saved!"));
}

FLASHMEM __attribute__((noinline)) static void execute(AppBase *app) {
  if (mode == FULL_SCREEN_APPS) { save_full_screen_apps(app); return; }
  if (mode < 0) { close(); return; }
  const auto part = AppBase::PresetPart(mode);
  const char letter = Strings::capital_letters[cursor][0];
  if (saving) {
    close();
    if (app->SavePresetPart(part, cursor)) popup(FL("Saved to %c!"), letter);
    else HS::PokePopup(HS::MESSAGE_POPUP, FL("Save failed!"));
  } else {
    if (!app->preset_part_filled(part, cursor)) return; // nothing to load
    close();
    app->LoadPresetPart(part, cursor);
    if (into(mode)) {
      snprintf(message, sizeof(message), FL("Loaded %c into %c!"), letter, into(mode));
      HS::PokePopup(HS::MESSAGE_POPUP, message);
    } else {
      popup(FL("Loaded %c!"), letter);
    }
  }
}

// Returns true if the menu took the event.
FLASHMEM __attribute__((noinline)) static void leave_all() {
  if (level == JOB) {
    if (!Backup::can_cancel()) return;
    Backup::Stop(); // restarts the module if files were restored
  }
#ifdef USB_GAMEPAD
  gamepad::learning = false;
#endif
#ifdef ENABLE_MIDI_LEARN
  if (MidiLearn::learning() >= 0) MidiLearn::StopLearn();
  if (level == MIDI_EDIT) midilearn::CloseEdit();
#endif
  confirm = false;
  back_level = CLOSED;
  close();
  ui.SetButtonIgnoreMask(); // the release of Z must not toggle the clock
}

FLASHMEM __attribute__((noinline)) static bool HandleEvent(AppBase *app, const UI::Event &event) {
#ifdef VOR
  return false; // the M button belongs to VBias there
#endif
  if (level == CLOSED) {
    if (back_level != CLOSED && app->open_app_page() < 0)
      back_level = CLOSED; // the page was closed some other way
    if (event.control == CONTROL_BUTTON_Z && z_closes_page(app)
        && (event.type == UI::EVENT_BUTTON_PRESS || event.type == UI::EVENT_BUTTON_LONG_RELEASE)) {
      app->CloseAppPage(); // instead of the clock
      back_to_menu();
      return true;
    }
    if (event.type == UI::EVENT_BUTTON_DOWN) {
      if (event.control == CONTROL_BUTTON_Z) {
        z_down_ms = millis();
        main_cursor = 0; // on Apps: Z + right encoder push opens the App Menu as before
      } else if (event.control == CONTROL_BUTTON_X && ui.read_deliberate(CONTROL_BUTTON_Z)) {
        open_presets();
        ui.SetButtonIgnoreMask(); // the release of Z must not toggle the clock
        return true;
      }
    } else if (event.type == UI::EVENT_ENCODER && event.control == CONTROL_ENCODER_R
               && ui.read_deliberate(CONTROL_BUTTON_Z)) {
      level = MAIN; // stays open from here
      ui.SetButtonIgnoreMask();
      step_list(app, MAIN, event.value > 0 ? 1 : -1);
      return true;
    }
    return false;
  }

  // Holding Z leaves the menu from anywhere, as Z: Back all the way out
  if (event.type == UI::EVENT_BUTTON_LONG_PRESS && event.control == CONTROL_BUTTON_Z) {
    leave_all();
    return true;
  }

  // a long hold ends in a long release instead of a press
  const bool pressed = event.type == UI::EVENT_BUTTON_PRESS
                    || event.type == UI::EVENT_BUTTON_LONG_RELEASE;
  const bool z_pressed = pressed && event.control == CONTROL_BUTTON_Z;
  const bool b_pressed = pressed && event.control == CONTROL_BUTTON_B;
  const int turned = event.type == UI::EVENT_ENCODER && event.control == CONTROL_ENCODER_R ? event.value : 0;

  if (is_list(level)) {
    if (turned) step_list(app, level, turned > 0 ? 1 : -1);
    else if (pressed && event.control == CONTROL_BUTTON_R) open_entry(app);
    else if (z_pressed) level = level == MAIN ? CLOSED : MAIN;
    else if (level == ROOT && pressed) { // the shortcuts
      if (event.control == CONTROL_BUTTON_A) open_preset_item(app, P_LOAD);
      else if (event.control == CONTROL_BUTTON_B) open_preset_item(app, P_SAVE);
      else if (event.control == CONTROL_BUTTON_X) open_preset_item(app, P_COPY);
    }
    return true;
  }

#ifndef NO_HEMISPHERE
  if (level == PREVIEW) {
    if (b_pressed) execute(app);
    else if (z_pressed) level = LIST;
    else if (pressed && event.control == CONTROL_BUTTON_Y) info::Turn();
    return true;
  }
#endif

  if (level == BANK) {
    if (turned) bank_cursor = constrain(bank_cursor + turned, 0, 99);
    else if (z_pressed) level = ROOT;
    else if (b_pressed) {
      app->SelectBank(bank_cursor);
      snprintf(message, sizeof(message), FL("Bank %d"), bank_cursor);
      HS::PokePopup(HS::MESSAGE_POPUP, message);
      level = ROOT;
    }
    return true;
  }

  if (level == DELETE) {
    if (turned && !confirm) cursor = constrain(cursor + turned, 0, AppBase::kPresetSlots - 1);
    else if (z_pressed) {
      if (confirm) confirm = false;
      else level = ROOT;
    } else if (b_pressed && slot_used(app, cursor)) {
      if (confirm) {
        if (app->DeletePresetSlot(cursor)) popup(FL("Deleted %c!"), Strings::capital_letters[cursor][0]);
        else HS::PokePopup(HS::MESSAGE_POPUP, FL("Delete failed!"));
      }
      confirm = !confirm;
    }
    return true;
  }

#ifdef USB_GAMEPAD
  if (level == GAMEPAD) {
    if (event.type == UI::EVENT_ENCODER) gamepad::Turn(event.control == CONTROL_ENCODER_L, event.value);
    else if (b_pressed) gamepad::ToggleLearn();
    else if (z_pressed) {
      if (gamepad::learning) gamepad::learning = false;
      else level = CONFIGS;
    }
    return true;
  }
#endif

#ifdef ENABLE_MIDI_LEARN
  if (level == MIDI_LIST || level == MIDI_EDIT) {
    const bool left = event.control == CONTROL_ENCODER_L;
    if (event.type == UI::EVENT_ENCODER) {
      if (level == MIDI_LIST) midilearn::TurnView(left, event.value);
      else midilearn::TurnEdit(left, event.value);
    } else if (b_pressed) {
      if (level == MIDI_EDIT) midilearn::ToggleLearn();
    } else if (z_pressed) {
      if (MidiLearn::learning() >= 0) {
        MidiLearn::StopLearn();
      } else if (level == MIDI_EDIT) {
        midilearn::CloseEdit();
        level = MIDI_LIST;
      } else {
        level = CONFIGS;
      }
    } else if (pressed && event.control == CONTROL_BUTTON_R && MidiLearn::learning() < 0) {
      if (level == MIDI_EDIT) {
        if (midilearn::PushEdit()) level = MIDI_LIST;
      } else {
        midilearn::OpenEdit();
        level = MIDI_EDIT;
      }
    }
    return true;
  }
#endif

#ifndef NO_HEMISPHERE
  if (level == APPLETS) {
    if (confirm) {
      if (z_pressed) confirm = false;
      if (!b_pressed) return true;
      confirm = false;
      close();
      if (applets::cursor != app->applet_in_slot(applets::slot)) app->SetSlotApplet(applets::slot, applets::cursor);
      popup(FL("Loaded into %c!"), FL("ABXY")[applets::slot]);
    } else if (applets::show_info) {
      if (z_pressed) applets::show_info = false;
      else if (b_pressed) confirm = true;
      else if (pressed && event.control == CONTROL_BUTTON_Y) info::Turn();
    } else if (event.type == UI::EVENT_ENCODER) {
      // with X or Y still held from opening it, both encoders scroll
      if (event.mask & (CONTROL_BUTTON_X | CONTROL_BUTTON_Y)) applets::Scroll(app, event.value);
      else if (applets::pick_slot) applets::TurnSlot(event.control == CONTROL_ENCODER_L ? 0 : event.value);
      else if (event.control == CONTROL_ENCODER_L) applets::TurnCategory(app, event.value > 0 ? 1 : -1);
      else applets::Scroll(app, event.value);
    } else if (pressed && event.control == CONTROL_BUTTON_R) {
      applets::pick_slot = !applets::pick_slot;
    } else if (pressed && event.control == CONTROL_BUTTON_Y) {
      info::Open(app, applets::cursor, applets::slot, -1);
      applets::show_info = true;
    } else if (z_pressed && applets::pick_slot) {
      applets::pick_slot = false;
    } else if (z_pressed) {
      level = direct ? CLOSED : MAIN;
    } else if (b_pressed) {
      confirm = true;
    }
    return true;
  }
#endif

#ifdef ENABLE_AUDIO_SWITCHER
  if (level == AUDIO) {
    if (audio::Refresh(app)) return true; // this was meant for the page before
    const bool push = pressed && (event.control == CONTROL_BUTTON_L || event.control == CONTROL_BUTTON_R);
    if (confirm) {
      if (z_pressed) confirm = false;
      if (!b_pressed) return true;
      confirm = false;
      close();
      audio::Load(app);
    } else if (b_pressed || push) {
      if (audio::Select()) {
        close();
        audio::Load(app);
      }
    } else if (z_pressed) {
      if (audio::show_info) audio::show_info = false;
      else close(); // back to the Audio Rack
    } else if (pressed && event.control == CONTROL_BUTTON_Y) {
      audio::show_info = !audio::show_info;
    } else if (event.type == UI::EVENT_ENCODER && !audio::show_info) {
      if (event.control == CONTROL_ENCODER_L) audio::TurnCategory(app, event.value > 0 ? 1 : -1);
      else audio::Scroll(app, event.value);
    }
    return true;
  }
#endif

  if (level == JOB) {
    if (z_pressed && Backup::can_cancel()) {
      const bool remote = Backup::remote();
      Backup::Stop(); // restarts the module if files were restored
      level = remote ? CLOSED : STORAGE;
    } else if (b_pressed && !Backup::active() && (!restoring || internal_files)) {
      Backup::StartInternal(restoring);
    }
    return true;
  }

  if (level == COPY) {
    if (event.type == UI::EVENT_ENCODER) {
      const int dir = event.value > 0 ? 1 : -1;
      if (event.control == CONTROL_ENCODER_L && copy_source < 0)
        step_copy_kind(app, dir);
      else if (event.control == CONTROL_ENCODER_R && copy_option >= 0)
        copy_option = constrain(copy_option + dir, 0, app->copy_options(AppBase::CopyKind(copy_kind)) - 1);
      else if (event.control == CONTROL_ENCODER_R)
        step_copy_cursor(app, cursor, dir);
    } else if (pressed && event.control == CONTROL_BUTTON_B) {
      copy_execute(app);
    } else if (pressed && event.control == CONTROL_BUTTON_Z) {
      if (copy_option >= 0) copy_option = -1;
      else if (copy_source >= 0) { cursor = copy_source; copy_source = -1; }
      else level = ROOT;
    }
    return true;
  }

  // LIST
  if (event.type == UI::EVENT_ENCODER) {
    if (event.control == CONTROL_ENCODER_L)
      step_mode(app, event.value > 0 ? 1 : -1);
    else if (event.control == CONTROL_ENCODER_R)
      cursor = constrain(cursor + event.value, 0, AppBase::kPresetSlots - 1);
    return true;
  }
  if (pressed) {
    if (event.control == CONTROL_BUTTON_B) execute(app);
    else if (event.control == CONTROL_BUTTON_Z) level = direct ? CLOSED : list_back;
#ifndef NO_HEMISPHERE
    else if (event.control == CONTROL_BUTTON_Y && can_preview(app)) {
      info::Open(app, app->library_applet(cursor), mode - AppBase::PRESET_APPLET_A, cursor);
      confirm = false;
      level = PREVIEW;
    }
#endif
  }
  return true;
}

// Header: the mode between arrows, for the left encoder.
FLASHMEM __attribute__((noinline)) static void DrawModeHeader(const char *name) {
  gfxIcon(1, 1, LEFT_ICON);
  gfxPrint(11, 1, name);
  gfxIcon(min(11 + int(strlen(name)) * 6 + 2, 84), 1, RIGHT_ICON);
}
FLASHMEM __attribute__((noinline)) static void print_right(int y, const char *text) {
  gfxPrint(128 - int(strlen(text)) * 6, y, text);
}
// The frame of every page: what B does (or null), the two lines, what Z does,
// and beside it a hint (or null, max. 13 characters). The title comes from the page.
FLASHMEM __attribute__((noinline)) static void DrawFrame(const char *b, const char *z, const char *hint) {
  if (b) print_right(1, b);
  graphics.drawHLine(0, 9, 128);
  graphics.drawHLine(0, 52, 128);
  gfxPrint(1, 55, z);
  if (hint) print_right(55, hint);
}
FLASHMEM __attribute__((noinline)) static void DrawScrollbar(int first, int hidden) {
  graphics.drawVLine(126, 11, 40);
  graphics.drawRect(125, 11 + first * 35 / hidden, 3, 5);
}

FLASHMEM __attribute__((noinline)) static void DrawList(const AppBase *app) {
  const Level lv = level == CLOSED ? MAIN : level;
  const char *title = FL("Main Menu");
  if (lv == CONFIGS) title = FL("Device Configs");
  else if (lv == ROOT) title = FL("Presets");
  else if (lv == STORAGE) title = restoring ? FL("Restore from") : FL("Backup to");
  gfxPrint(1, 1, title);

  const bool clock_app = app->id() == TWOCCS("QS") || app->id() == TWOCCS("HS")
                      || app->id() == TWOCCS("C8");
  const char *z = FL("Z: Exit");
  if (lv != MAIN || (level == CLOSED && z_closes_page(app))) z = FL("Z: Back");
  else if (level == CLOSED && clock_app) // Z held: letting go toggles the clock
    z = FL("Z: Clock Start / Stop");
  DrawFrame(nullptr, z);

  // the shortcut of an entry behind it in ()
  constexpr int ROWS = 4;
  uint8_t ids[MAX_LIST];
  const int n = list_items(app, lv, ids) - 1; // without the last, what Z does
  const int c = list_cursor(lv);
  const int first = n > ROWS ? constrain(c - 1, 0, n - ROWS) : 0;
  char line[24];
  for (int r = 0; r < ROWS && first + r < n; ++r) {
    const int i = first + r, id = ids[i], y = 11 + r * 10;
    const char *name = "", *key = "";
    if (lv == MAIN) {
      name = main_names[id]; key = main_keys[id];
    } else if (lv == ROOT) {
      name = preset_names[id]; key = preset_keys[id];
    } else if (lv == STORAGE) {
      name = storage_names[id];
      if (id == ST_INTERNAL) name = SDcard_Ready ? FL("Internal (SD)") : FL("Internal (Flash)");
    } else if (id < AppBase::APP_PAGE_COUNT) {
      name = page_names[id]; key = page_keys[id];
    } else if (id == S_ENCODER_ACCEL) {
      name = global_settings.encoders_enable_acceleration ? FL("Enc Accel: On") : FL("Enc Accel: Off");
#ifdef USB_GAMEPAD
    } else if (id == S_GAMEPAD) {
      name = FL("Game Controller");
#endif
    } else if (id == S_MIDI_LEARN) {
      name = FL("MIDI Learn");
    } else if (id == S_JUMP_LOADS) {
      const int what = app->jump_loads();
      name = what == AppBase::JUMP_AUDIO ? FL("Jump loads: Audio")
           : what == AppBase::JUMP_BOTH ? FL("Jump loads: Both") : FL("Jump loads: CV");
    } else {
      name = FL("Debug Info");
    }
    if (lv == ROOT && id == P_BANK) snprintf(line, sizeof(line), FL("%s: %d"), name, app->current_bank());
    else if (key[0]) snprintf(line, sizeof(line), FL("%s (%s)"), name, key);
    else snprintf(line, sizeof(line), FL("%s"), name);
    gfxPrint(2, y + 1, line);
    if (i == c) graphics.invertRect(0, y, n > ROWS ? 124 : 128, 10);
  }
  if (n > ROWS) DrawScrollbar(first, n - ROWS);
}

FLASHMEM __attribute__((noinline)) static void DrawCopy(const AppBase *app) {
  const auto kind = AppBase::CopyKind(copy_kind);
  char line[24];
  if (copy_source < 0) {
    DrawModeHeader(copy_kind_names[copy_kind]);
    DrawFrame(FL("B:Copy"), FL("Z: Back"), FL("From where?"));
    app->DrawCopyPanel(kind, cursor, copy_source);
    return;
  }
  char from[4];
  strncpy(from, app->copy_item_name(kind, copy_source), sizeof(from) - 1);
  from[sizeof(from) - 1] = 0;
  if (copy_option >= 0) {
    snprintf(line, sizeof(line), FL("%s to %s"), from, app->copy_item_name(kind, cursor));
    gfxPrint(1, 1, line);
    DrawFrame(FL("B:Copy"), FL("Z: Back"));
    app->DrawCopyOptions(kind, copy_option);
    return;
  }
  const bool alike = app->copy_compatible(kind, copy_source, cursor);
  const bool ready = cursor != copy_source && alike;
  if (ready) snprintf(line, sizeof(line), FL("%s to %s"), from, app->copy_item_name(kind, cursor));
  else snprintf(line, sizeof(line), FL("%s to:"), from);
  gfxPrint(1, 1, line);
  DrawFrame(ready ? FL("B:Copy") : nullptr, FL("Z: Back"), alike ? FL("To where?") : FL("Mono/Stereo!"));
  app->DrawCopyPanel(kind, cursor, copy_source);
}

// The slots with what they hold, for Load, Save and Delete
FLASHMEM __attribute__((noinline)) static void DrawSlots(const AppBase *app, AppBase::PresetPart part, bool filled) {
  // The selection is white, as in the menus: the slot's letter, with a line
  // between the slots and the contents, or the whole line with one per slot
  const bool one_line = app->preset_part_one_line(part);
  const int first = constrain(cursor - 1, 0, AppBase::kPresetSlots - 4);
  for (int r = 0; r < 4; ++r) {
    const int i = first + r, y = 11 + r * 10;
    gfxPrint(5, y + 1, Strings::capital_letters[i]);
    if (one_line) { // e.g. a library: one applet per slot, on its own line
      if (app->preset_part_filled(part, i))
        app->DrawPresetLine(part, i, 20, y + 1);
      else
        gfxPrint(20, y + 1, FL("(empty)"));
    }
    if (!one_line && i == cursor) graphics.invertRect(0, y, 16, 10);
  }
  DrawScrollbar(first, AppBase::kPresetSlots - 4);
  if (one_line) { // the contents are drawn; the title tells where they go
    graphics.invertRect(0, 11 + (cursor - first) * 10, 124, 10);
    return;
  }
  graphics.drawVLine(17, 11, 40);
  if (filled) app->DrawPresetInfo(part, cursor, 20, 11, millis() / 1000);
  else gfxPrint(20, 27, FL("(empty)"));
}

FLASHMEM __attribute__((noinline)) static void DrawJob() {
  const auto state = Backup::state();
  const bool files = Backup::is_files();
  gfxPrint(1, 1, files ? FL("Files") : restoring ? FL("Restore") : FL("Backup"));
  char line[24] = "";

  if (state == Backup::IDLE) { // Internal, before it starts
    const bool possible = !restoring || internal_files;
    DrawFrame(possible ? FL("B:Start") : nullptr, FL("Z: Back"));
    if (internal_files) snprintf(line, sizeof(line), FL("Backup: %d files"), internal_files);
    gfxPrint(2, 12, internal_files ? line : FL("No backup yet"));
    if (restoring && internal_files) {
      gfxPrint(2, 27, FL("Replaces all presets"));
      gfxPrint(2, 37, FL("and restarts!"));
    } else if (!restoring) {
      gfxPrint(2, 27, FL("Saved presets and"));
      gfxPrint(2, 37, SDcard_Ready ? FL("settings, to SD") : FL("settings, to flash"));
    }
    return;
  }

  const bool restart = restoring && state == Backup::DONE;
  const char *z = files ? FL("Z: Close") : FL("Z: Cancel");
  if (!Backup::can_cancel()) z = FL("Please wait");
  else if (restart) z = FL("Restarting...");
  else if (state == Backup::DONE || state == Backup::FAILED || state == Backup::USB_WAIT) z = FL("Z: Back");
  DrawFrame(nullptr, z);

  switch (state) {
    case Backup::USB_WAIT:
      gfxPrint(1, 12, FL("Connect via USB-C"));
      gfxPrint(1, 22, FL("Open"));
      gfxPrint(1, 32, FL("www.padbangers.com/oc")); // leads to the backup page
      gfxPrint(1, 43, FL("Waiting..."));
      break;
    case Backup::DONE:
      gfxPrint(2, 27, files ? FL("Closed") : restoring ? FL("Restored!") : FL("Backup done!"));
      break;
    case Backup::FAILED:
      gfxPrint(2, 17, FL("Failed:"));
      gfxPrint(2, 32, Backup::message());
      break;
    default:
      if (!Backup::file_number()) { gfxPrint(2, 27, FL("Connected")); break; }
      if (Backup::file_count())
        snprintf(line, sizeof(line), FL("File %d of %d"), Backup::file_number(), Backup::file_count());
      else
        snprintf(line, sizeof(line), FL("File %d"), Backup::file_number());
      gfxPrint(2, 14, line);
      gfxPrint(2, 26, Backup::message());
      if (Backup::file_count()) {
        graphics.drawFrame(2, 40, 124, 7);
        graphics.drawRect(4, 42, 120 * Backup::file_number() / Backup::file_count(), 3);
      }
      break;
  }
}

FLASHMEM __attribute__((noinline)) static void Draw(const AppBase *app) {
  graphics.clearRect(0, 0, 128, 64);
  char line[24];

  if (level == CLOSED || is_list(level)) return DrawList(app);
  if (level == COPY) return DrawCopy(app);
  if (level == JOB) return DrawJob();
#ifdef USB_GAMEPAD
  if (level == GAMEPAD) {
    gfxPrint(1, 1, FL("Controller"));
    DrawFrame(gamepad::learning ? FL("B:Cancel") : FL("B:Learn"), gamepad::learning ? FL("Z: Cancel") : FL("Z: Back"), gamepad::Hint());
    gamepad::DrawMaps();
    DrawScrollbar(gamepad::first(), HS::GAMEPAD_MAP_MAX - 4);
    return;
  }
#endif

#ifdef ENABLE_MIDI_LEARN
  if (level == MIDI_LIST) return midilearn::Draw(false);
  if (level == MIDI_EDIT) return midilearn::Draw(true);
#endif

#ifndef NO_HEMISPHERE
  if (level == PREVIEW) return info::Draw();
  if (level == APPLETS) return applets::DrawPage(app);
#endif
#ifdef ENABLE_AUDIO_SWITCHER
  if (level == AUDIO) return audio::DrawPage(app);
#endif

  if (level == BANK) {
    gfxPrint(1, 1, FL("Bank"));
    DrawFrame(FL("B:Load"), FL("Z: Back"));
    snprintf(line, sizeof(line), FL("Bank %d"), bank_cursor);
    gfxPrint(2, 17, line);
    snprintf(line, sizeof(line), FL("Now: %d"), app->current_bank());
    gfxPrint(2, 32, line);
    print_right(32, SDcard_Ready ? FL("SD card") : FL("Internal"));
    return;
  }

  if (level == DELETE) {
    const bool used = slot_used(app, cursor);
    if (confirm) snprintf(line, sizeof(line), FL("Delete %c?"), Strings::capital_letters[cursor][0]);
    else snprintf(line, sizeof(line), FL("Delete"));
    gfxPrint(1, 1, line);
    DrawFrame(!used ? nullptr : confirm ? FL("B:Yes") : FL("B:Delete"), FL("Z: Back"));
    DrawSlots(app, AppBase::PRESET_ALL, used);
    return;
  }

  // LIST
  const char *z = direct ? FL("Z: Exit") : FL("Z: Back");
  if (mode < 0) { // an app without presets, in Load
    gfxPrint(1, 1, FL("Load"));
    DrawFrame(nullptr, z);
    gfxPrint(2, 27, FL("Nothing to load"));
    return;
  }

  DrawModeHeader(mode_names[mode]);
  if (mode == FULL_SCREEN_APPS) {
    DrawFrame(FL("B:Save"), z);
    gfxPrint(2, 14, FL("Scales, waveforms"));
    gfxPrint(2, 26, FL("and other apps."));
    gfxPrint(2, 38, FL("Loads at power-on"));
    return;
  }

  const auto part = AppBase::PresetPart(mode);
  const bool filled = app->preset_part_filled(part, cursor);
  const char *hint = nullptr;
  if (saving && filled) {
    snprintf(line, sizeof(line), FL("Overwrites %c"), Strings::capital_letters[cursor][0]);
    hint = line;
  } else if (can_preview(app)) {
    hint = FL("Y: Info");
  }
  DrawFrame(saving ? FL("B:Save") : filled ? FL("B:Load") : nullptr, z, hint);
  DrawSlots(app, part, filled);
}

} // namespace zmenu

bool AppBase::preset_menu_open() { return zmenu::is_open(); }
void AppBase::BackFromAppMenu() { zmenu::back_to_menu(); }
FLASHMEM void AppBase::OpenLoadList(PresetPart part, int slot) {
  zmenu::open_list(this, false);
  zmenu::mode = part;
  zmenu::cursor = constrain(slot, 0, kPresetSlots - 1);
  zmenu::direct = true;
}
FLASHMEM void AppBase::OpenAppletSwitcher(int slot, int steps) {
#ifndef NO_HEMISPHERE
  zmenu::applets::Open(this, slot);
  zmenu::applets::Scroll(this, steps);
  zmenu::direct = true;
  zmenu::level = zmenu::APPLETS;
#endif
}
FLASHMEM void AppBase::OpenAudioSwitcher(int stage) {
#ifdef ENABLE_AUDIO_SWITCHER
  zmenu::audio::Open(this, stage);
  zmenu::level = zmenu::AUDIO;
#endif
}

void AppBase::InitDefaults()
{
  io_settings_.InitDefaults();
  Init();
}

size_t AppBase::Save(util::StreamBufferWriter &stream_buffer) const
{
  io_settings_.Save(stream_buffer);
  SaveAppData(stream_buffer);
  return stream_buffer.written();
}

size_t AppBase::Restore(util::StreamBufferReader &stream_buffer)
{
  io_settings_.Restore(stream_buffer);
  RestoreAppData(stream_buffer);
  return stream_buffer.read();
}

void AppBase::Draw(UiMode ui_mode) const
{
  if (zmenu::is_open() || (!io_settings_menu.active() && zmenu::z_hold_screen())) {
    zmenu::Draw(this); // covers the whole screen: skip drawing the app below
  } else if (UI_MODE_MENU == ui_mode) {
    if (!io_settings_menu.active())
      DrawMenu();
    else
      io_settings_menu.Draw();

#ifdef VOR
    VBiasManager *vbias_m = vbias_m->get();
    vbias_m->DrawPopupPerhaps();
#endif
  } else {
    DrawScreensaver();
  }

  // Overlay popup window last
  if (HS::get_tick() - HS::popup_tick < HS::popup_duration) {
    HS::DrawPopup();
  }
}

UiMode AppBase::DispatchEvent(const UI::Event &event)
{
  UiMode mode = UI_MODE_MENU;
  if (!io_settings_menu.active() && zmenu::HandleEvent(this, event)) {
    if (zmenu::want_screensaver) {
      zmenu::want_screensaver = false;
      mode = UI_MODE_SCREENSAVER;
    }
    return mode;
  }
  if (!io_settings_menu.active()) {
    switch (event.type) {
      case UI::EVENT_ENCODER:
        HandleEncoderEvent(event);
        break;

      case UI::EVENT_BUTTON_RELEASE: // aka release or falling edge
      case UI::EVENT_BUTTON_LONG_RELEASE: // same thing, but after a longer hold time
#ifdef VOR
        if (OC::CONTROL_BUTTON_M == event.control) {
            VBiasManager *vbias_m = vbias_m->get();
            vbias_m->AdvanceBias();
        } else
#endif
        HandleButtonEvent(event);
        break;

      case UI::EVENT_BUTTON_DOWN: // aka just-pressed or rising edge
#ifdef VOR
        // dual encoder press
        if ( ((OC::CONTROL_BUTTON_L | OC::CONTROL_BUTTON_R) == event.mask) )
        {
            VBiasManager *vbias_m = vbias_m->get();
            vbias_m->AdvanceBias();
            ui.SetButtonIgnoreMask(); // ignore release and long-press
            break;
        }
#endif
        HandleButtonEvent(event);
        break;

      case UI::EVENT_BUTTON_LONG_PRESS:
      case UI::EVENT_MISC:
        // for now, MISC events are lumped in with buttons
      default:
        HandleButtonEvent(event);
        break;
    }
  } else {
    mode = io_settings_menu.DispatchEvent(event);
    if (!io_settings_menu.active() && event.control == CONTROL_BUTTON_Z)
      zmenu::back_to_menu(); // Z closes App I/O like any button: back to the menu
  }
  return mode;
}

void AppBase::DispatchAppEvent(AppEvent app_event)
{
  switch(app_event) {
    case APP_EVENT_RESUME:
    io_settings_menu.Close();
    default:
    break;
  }

  // NOTE it might make sense/simplify things further to split this into
  // dedicated functions for the derived classes (OnSuspend/OnResume etc) since
  // a lot of the apps have very similar, mostly empty implementations.
  // The screensaver must not stop a transfer, and no auto-save may write the
  // old presets over restored files.
  if (Backup::active()) return;
  HandleAppEvent(app_event);
  zmenu::close();
}

void AppBase::EditIOSettings()
{
  if (io_settings_allowed()) {
    APPS_SERIAL_PRINTLN("EditIOSettings(%s)", name());
    io_settings_menu.Edit(this);
  }
}

// The computer started a transfer: its page opens, and closes with it
FLASHMEM __attribute__((noinline)) static void follow_remote_backup() {
  static bool shown = false;
  const bool remote = Backup::remote();
  if (remote && !shown) {
    io_settings_menu.Close();
    ui.Poke(); // no screensaver
    zmenu::confirm = false;
    zmenu::restoring = Backup::is_restore();
    zmenu::level = zmenu::JOB;
  } else if (!remote && shown && zmenu::level == zmenu::JOB && !Backup::active()) {
    zmenu::close();
  }
  shown = remote;
}

void AppBase::DispatchLoop()
{
  follow_remote_backup();
  if (io_settings_menu.active())
    io_settings_menu.Update();
#ifdef USB_GAMEPAD
  if (zmenu::level == zmenu::GAMEPAD) zmenu::gamepad::PollLearn();
#endif

#ifdef ENABLE_MIDI_LEARN
  if (zmenu::level != zmenu::MIDI_EDIT) MidiLearn::StopLearn();
  if (zmenu::level != zmenu::MIDI_LIST && zmenu::level != zmenu::MIDI_EDIT) {
    MidiLearn::Save(); // if something changed: when the pages were left, or by a preset
  }
#endif

  Loop();
}

uint32_t AppBase::io_settings_status_mask() const
{
  return io_settings_.status_mask() &
         global_settings.autotune_calibration_data.valid_mask();
}

} // OC
