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
#include "OC_app_switcher.h"
#include "OC_global_settings.h"
#include "OC_io_settings_menu.h"
#include "OC_calibration.h"
#include "VBiasManager.h"
#include "OC_ui.h"
#include "OC_backup.h"
#include "OC_midi_learn.h"
#include "OC_strings.h"
#include "PhzConfig.h"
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
// is let go, pushing it opens the entry; the left encoder filters the list.
// The Z + button shortcuts stay. Z+X opens it on Presets, where A = Load,
// B = Save, X = Copy Settings.
// In Load and Save the left encoder picks what (Full Setup, Clock, Applets, Audio, Full
// Screen), the right encoder picks the slot, B does it.
//
// All pages look the same: title, line, content, line, and on the bottom line
// what Z does. If B does something, it is at the top right.
// ---------------------------------------------------------------------------
namespace zmenu {

// MAIN is shown while Z is held too (CLOSED), with the cursor on the first favorite or App Switcher.
// STORAGE picks where to back up to, JOB does it.
enum Level : uint8_t { CLOSED, MAIN, LIST, PREVIEW, COPY, BANK, DELETE, STORAGE, JOB, GAMEPAD, MIDI_LIST, MIDI_EDIT, APPLETS, AUDIO, ASK, ABOUT };

// The filters of the main menu, in the order the left encoder turns them.
// F_FAVS is left out while there are no favorites
enum Filter : uint8_t { F_FAVS, F_ALL, F_APPS, F_PRESETS, F_AUDIO, F_MIDI, F_CONFIG, F_SCREEN, F_BACKUP, F_COUNT };
static const char filter_names[F_COUNT][14] PROGMEM = {
  "Favs", "All", "Apps", "Presets", "Audio", "MIDI", "Device Config", "Screen", "Backup"
};
enum MainItem : uint8_t {
  M_APPS, M_APPLETS, M_OVERVIEW, M_IO, M_SHOW_HIDE,
  M_LOAD, M_SAVE, M_COPY, M_BANK, M_DELETE,
  M_AUDIO,
  M_MIDI_LEARN, M_MIDI_MAPS, M_MIDI_ROUTING, M_GAMEPAD,
  M_GENERAL, M_INPUTS, M_CLOCK, M_QUANTIZERS,
  M_JUMP_LOADS, M_ENCODER_ACCEL, M_DEBUG,
  M_CALIBRATE, M_USB_MODE, M_REFLASH, M_RESET, M_ABOUT,
  M_SCREENSAVER, M_FLIP,
  M_BACKUP, M_RESTORE,
  M_COUNT
};
// All entries, in the order they are listed. In flash: Teensy 4 would copy
// const data into RAM1
struct MenuEntry {
  char name[20];
  char key[4];     // its shortcut, shown behind it
  uint16_t filters; // bitmask of (1 << Filter), all are in F_ALL, below the heading of the last
  uint8_t page;    // the AppPage it opens, or NO_PAGE
};
constexpr uint8_t NO_PAGE = 0xFF;
static const MenuEntry entries[] PROGMEM = {
  { "App Switcher",        "Z+R", 1 << F_APPS, NO_PAGE },
  { "Applet Switcher",     "",    1 << F_APPS, NO_PAGE },
  { "Overview",            "A+Y", 1 << F_APPS, AppBase::PAGE_OVERVIEW },
  { "App I/O",             "Z+L", 1 << F_APPS, NO_PAGE },
  { "Show / Hide Applets", "",    1 << F_APPS, AppBase::PAGE_SHOW_HIDE },
  { "Load Preset",         "",    1 << F_PRESETS, NO_PAGE },
  { "Save Preset",         "",    1 << F_PRESETS, NO_PAGE },
  { "Copy Settings",       "",    1 << F_PRESETS, NO_PAGE },
  { "Bank",                "",    1 << F_PRESETS, NO_PAGE },
  { "Delete Preset",       "",    1 << F_PRESETS, NO_PAGE },
  { "Audio Rack",          "X+Y", 1 << F_AUDIO, AppBase::PAGE_AUDIO },
  { "MIDI Learn",          "",    1 << F_MIDI, NO_PAGE },
  { "MIDI Maps",           "",    1 << F_MIDI, AppBase::PAGE_MIDI_MAPS },
  { "MIDI Routing",        "",    1 << F_MIDI, AppBase::PAGE_MIDI_ROUTING },
  { "Game Controller",     "",    1 << F_MIDI, NO_PAGE },
  { "General Settings",    "",    1 << F_CONFIG, AppBase::PAGE_GENERAL },
  { "Input Mapping",       "B+Y", 1 << F_CONFIG, AppBase::PAGE_INPUTS },
  { "Clock Setup",         "A+B", 1 << F_CONFIG, AppBase::PAGE_CLOCK },
  { "Quantizers",          "",    1 << F_CONFIG, AppBase::PAGE_QUANTIZERS },
  { "Jump loads",          "",    1 << F_PRESETS | 1 << F_CONFIG, NO_PAGE },
  { "Enc Accel",           "",    1 << F_CONFIG, NO_PAGE },
  { "Debug Info",          "",    1 << F_CONFIG, NO_PAGE },
  { "Calibrate",           "",    1 << F_CONFIG, NO_PAGE },
  { "USB Mode",            "",    1 << F_CONFIG, NO_PAGE },
  { "Reflash",             "",    1 << F_CONFIG, NO_PAGE },
  { "Reset",               "",    1 << F_CONFIG, NO_PAGE },
  { "About",               "",    1 << F_CONFIG, NO_PAGE },
  { "Screensaver",         "Z+A", 1 << F_SCREEN, NO_PAGE },
  { "Flip Screen",         "",    1 << F_SCREEN, NO_PAGE },
  { "Backup",              "",    1 << F_BACKUP, NO_PAGE },
  { "Restore",             "",    1 << F_BACKUP, NO_PAGE },
};
static_assert(sizeof(entries) / sizeof(entries[0]) == M_COUNT, "one entry per MainItem");
enum StorageItem : uint8_t { ST_INTERNAL, ST_EXTERNAL, ST_COUNT };
static const char storage_names[ST_COUNT][17] PROGMEM = { "Internal", "External (USB-C)" };
// the last entry of every list, not selectable: what Z does there
// (Back, or in the main menu Exit / Clock Start)
constexpr uint8_t ID_BACK = 0xFF;
constexpr int MAX_LIST = M_COUNT + 1;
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
static int8_t main_filter = F_ALL;
static int8_t main_picked = 0; // the last entry scrolled to: comes back with its filter
static int8_t storage_cursor = 0; // Backup, Restore
static bool restoring = false; // STORAGE and JOB: Restore instead of Backup
static int internal_files = 0; // in the internal backup, read when the page opens
static int8_t bank_cursor = 0;
static bool confirm = false;   // DELETE, APPLETS, AUDIO: asking
static bool direct = false;    // LIST or APPLETS was opened by the app's shortcut: Z closes it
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
static uint32_t favorites = 0; // bitmask of (1 << MainItem), marked with Y
static_assert(M_COUNT <= 32);
static bool favorites_changed = false;
static AppBase::SetupAction want_setup = AppBase::SETUP_NONE; // for the main loop
static uint8_t setup_item = M_COUNT; // what ASK asks for, or was opened last: back to it
static int8_t setup_filter = F_ALL;
// a page, App I/O or the App Menu opened from the menu: where Z goes back to
static Level back_level = CLOSED;
static int8_t back_cursor = 0;
static int8_t back_filter = F_ALL;
static char message[24];
constexpr uint32_t HOLD_SCREEN_DELAY_MS = 300; // a tap on Z (clock) shows nothing

// Z held on its own: the hold screen with its shortcuts
static bool z_hold_screen() {
#ifdef VOR
  return false; // the M button belongs to VBias there
#endif
  return level == CLOSED && ui.held_ms(CONTROL_BUTTON_Z) >= HOLD_SCREEN_DELAY_MS;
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
  back_filter = main_filter;
  close();
}
FLASHMEM __attribute__((noinline)) static void back_to_menu() {
  if (back_level == CLOSED) return;
  level = back_level;
  main_cursor = back_cursor;
  main_filter = back_filter;
  back_level = CLOSED;
}
// a tap on Z closes the page now showing; not on the Clock Setup (start/stop)
FLASHMEM __attribute__((noinline)) static bool z_closes_page(const AppBase *app) {
  const int page = app->open_app_page();
  return page >= 0 && page != AppBase::PAGE_CLOCK;
}

FLASHMEM __attribute__((noinline)) static bool has_page(const AppBase *app, int page) { return (app->app_pages() >> page) & 1u; }

// Entries the app or the module has no use for are left out.
FLASHMEM __attribute__((noinline)) static bool entry_shown(const AppBase *app, int m) {
  if (entries[m].page != NO_PAGE) return has_page(app, entries[m].page);
  switch (m) {
    case M_APPLETS: return app->applet_in_slot(0) >= 0;
    case M_IO: return app->io_menu_available();
    case M_LOAD: return app->preset_parts();
    case M_COPY: return app->copy_kinds();
    case M_BANK:
    case M_DELETE: return app->current_bank() >= 0;
    case M_JUMP_LOADS: return app->jump_loads() >= 0;
#ifndef ENABLE_MIDI_LEARN
    case M_MIDI_LEARN: return false;
#endif
#ifndef USB_GAMEPAD
    case M_GAMEPAD: return false;
#endif
#ifndef SETUP_IN_Z_MENU
    case M_CALIBRATE:
    case M_REFLASH:
    case M_RESET:
    case M_ABOUT:
    case M_FLIP: return false;
#endif
#if !defined(SETUP_IN_Z_MENU) || !defined(MULTIBOOT)
    case M_USB_MODE: return false;
#endif
    default: return true;
  }
}
// The entries a list shows, as MainItem or StorageItem; returns how many.
FLASHMEM __attribute__((noinline)) static int list_items(const AppBase *app, Level lv, uint8_t *ids) {
  int n = 0;
  if (lv == STORAGE) {
    for (int i = 0; i < ST_COUNT; ++i) ids[n++] = i;
  } else {
    for (int m = 0; m < M_COUNT; ++m) {
      const uint32_t in = main_filter == F_FAVS ? favorites >> m : entries[m].filters >> main_filter;
      if (main_filter != F_ALL && !(in & 1)) continue;
      if (entry_shown(app, m)) ids[n++] = m;
    }
  }
  ids[n++] = ID_BACK;
  return n;
}
static int8_t &list_cursor(Level lv) { return lv == STORAGE ? storage_cursor : main_cursor; }
static bool is_list(Level lv) { return lv == MAIN || lv == STORAGE; }

FLASHMEM __attribute__((noinline)) static void step_list(const AppBase *app, Level lv, int dir) {
  uint8_t ids[MAX_LIST];
  const int n = list_items(app, lv, ids);
  int8_t &c = list_cursor(lv);
  c = constrain(c + dir, 0, n - 2); // the last entry (Z) only tells what Z does
  if (lv == MAIN) main_picked = ids[c];
}
// On the picked entry, or else the first
FLASHMEM __attribute__((noinline)) static bool set_filter(const AppBase *app, int filter) {
  uint8_t ids[MAX_LIST];
  const int8_t old = main_filter;
  main_filter = filter;
  const int n = list_items(app, MAIN, ids) - 1;
  if (!n) { main_filter = old; return false; }
  main_cursor = 0;
  for (int i = 0; i < n; ++i)
    if (ids[i] == main_picked) main_cursor = i;
  return true;
}
// Skips filters with nothing to show
FLASHMEM __attribute__((noinline)) static void step_filter(const AppBase *app, int dir) {
  for (int f = main_filter + dir; f >= 0 && f < F_COUNT; f += dir)
    if (set_filter(app, f)) return;
}
FLASHMEM __attribute__((noinline)) static void toggle_favorite(const AppBase *app) {
  uint8_t ids[MAX_LIST];
  int n = list_items(app, MAIN, ids) - 1;
  if (main_cursor < 0 || main_cursor >= n) return;
  main_picked = ids[main_cursor];
  favorites ^= 1u << main_picked;
  favorites_changed = true;
  if (main_filter != F_FAVS) return;
  // it is gone from this list: on to the next one, or after the last to All
  n = list_items(app, MAIN, ids) - 1;
  if (!n) { set_filter(app, F_ALL); return; }
  main_cursor = min(int(main_cursor), n - 1);
  main_picked = ids[main_cursor];
}
// In the file by name, so that the entries can be put in another order
constexpr int FAVORITES_SIZE = M_COUNT * sizeof(MenuEntry::name) + 1;
FLASHMEM __attribute__((noinline)) static int write_favorites(char *text) {
  int n = 0;
  for (int m = 0; m < M_COUNT; ++m) {
    if (!((favorites >> m) & 1)) continue;
    for (const char *c = entries[m].name; *c; ++c) text[n++] = *c;
    text[n++] = '\n';
  }
  if (!n) text[n++] = '\n'; // none, but a file
  return n;
}
FLASHMEM __attribute__((noinline)) static void read_favorites(const char *text, int size) {
  favorites = 0;
  for (int from = 0, to; from < size; from = to + 1) {
    for (to = from; to < size && text[to] != '\n'; ++to) { }
    for (int m = 0; m < M_COUNT; ++m)
      if (int(strlen(entries[m].name)) == to - from && !memcmp(entries[m].name, text + from, to - from))
        favorites |= 1u << m;
  }
}
FLASHMEM __attribute__((noinline)) static void open_presets(const AppBase *app) {
  main_picked = M_LOAD;
  set_filter(app, F_PRESETS);
  level = MAIN;
}

// Calibrate and the like stop the app: the main loop does them
FLASHMEM __attribute__((noinline)) static void start_setup(int id) {
  setup_item = id;
  setup_filter = main_filter;
  want_setup = id == M_FLIP ? AppBase::SETUP_FLIP : id == M_CALIBRATE ? AppBase::SETUP_CALIBRATE
             : id == M_USB_MODE ? AppBase::SETUP_USB_MODE : id == M_REFLASH ? AppBase::SETUP_REFLASH
             : AppBase::SETUP_RESET;
  close();
}
// Done: the menu comes again on the entry it was started from, if it was
FLASHMEM __attribute__((noinline)) static void back_from_setup(const AppBase *app) {
  if (setup_item == M_COUNT) return;
  main_picked = setup_item;
  setup_item = M_COUNT;
  set_filter(app, setup_filter);
  level = MAIN;
}

static void open_list(const AppBase *app, bool save);
static void open_copy(const AppBase *app);

FLASHMEM __attribute__((noinline)) static void open_main_item(AppBase *app, int id) {
  if (!entry_shown(app, id)) return;
  if (entries[id].page != NO_PAGE) {
    leave_menu();
    app->OpenAppPage(AppBase::AppPage(entries[id].page));
    return;
  }
  switch (id) {
    case M_APPS: leave_menu(); ui.JumpToMenu(); break;
#ifndef NO_HEMISPHERE
    case M_APPLETS: applets::Open(app, 0); direct = false; level = APPLETS; break;
#endif
    case M_IO: leave_menu(); app->EditIOSettings(); break;
    case M_LOAD:
    case M_SAVE: open_list(app, id == M_SAVE); break;
    case M_COPY: open_copy(app); break;
    case M_BANK: bank_cursor = app->current_bank(); level = BANK; break;
    case M_DELETE: open_list(app, false); confirm = false; level = DELETE; break;
    case M_JUMP_LOADS:
      app->SetJumpLoads((app->jump_loads() + 1) % AppBase::JUMP_COUNT); // saved with the next preset
      break;
#ifdef ENABLE_MIDI_LEARN
    case M_MIDI_LEARN: level = MIDI_LIST; break;
#endif
#ifdef USB_GAMEPAD
    case M_GAMEPAD: gamepad::learning = false; level = GAMEPAD; break;
#endif
    case M_ENCODER_ACCEL: {
      const bool enabled = !global_settings.encoders_enable_acceleration;
      ui.encoders_enable_acceleration(enabled);
      global_settings.encoders_enable_acceleration = enabled;
      break;
    }
    case M_SCREENSAVER: close(); want_screensaver = true; break;
    case M_DEBUG: close(); ui.DebugStats(); break;
    case M_CALIBRATE:
    case M_USB_MODE: start_setup(id); break;
    case M_FLIP:
    case M_REFLASH:
    case M_RESET: setup_item = id; level = ASK; break;
    case M_ABOUT: level = ABOUT; break;
    case M_BACKUP:
    case M_RESTORE: restoring = id == M_RESTORE; storage_cursor = 0; level = STORAGE; break;
    default: break;
  }
}

// Pushing the right encoder on an entry
FLASHMEM __attribute__((noinline)) static void open_entry(AppBase *app) {
  uint8_t ids[MAX_LIST];
  const int n = list_items(app, level, ids) - 1; // the last has no function, Z does it
  const int8_t c = list_cursor(level);
  if (c < 0 || c >= n) return;
  if (level == MAIN) { open_main_item(app, ids[c]); return; }
  level = JOB;
  if (ids[c] == ST_EXTERNAL) Backup::StartUsb(restoring); // the page on the computer does the rest
  else internal_files = Backup::InternalFiles();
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
      if (app->CloseAppPage()) back_to_menu(); // instead of the clock
      return true;
    }
    if (event.type == UI::EVENT_BUTTON_DOWN) {
      if (event.control == CONTROL_BUTTON_Z) {
        // on the favorites, or without any on App Switcher, the first under All
        main_cursor = main_picked = 0;
        main_filter = F_ALL;
        set_filter(app, F_FAVS); // stays on All if there are none
      } else if (event.control == CONTROL_BUTTON_X && ui.read_deliberate(CONTROL_BUTTON_Z)) {
        open_presets(app);
        ui.SetButtonIgnoreMask(); // the release of Z must not toggle the clock
        return true;
      }
    } else if (event.type == UI::EVENT_ENCODER && ui.read_deliberate(CONTROL_BUTTON_Z)) {
      level = MAIN; // stays open from here
      ui.SetButtonIgnoreMask();
      const int dir = event.value > 0 ? 1 : -1;
      if (event.control == CONTROL_ENCODER_L) step_filter(app, dir);
      else step_list(app, MAIN, dir);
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
    else if (level == MAIN && event.type == UI::EVENT_ENCODER) step_filter(app, event.value > 0 ? 1 : -1);
    else if (level == MAIN && pressed && event.control == CONTROL_BUTTON_Y) toggle_favorite(app);
    else if (level == MAIN && main_filter == F_PRESETS && pressed) { // the shortcuts
      if (event.control == CONTROL_BUTTON_A) open_main_item(app, M_LOAD);
      else if (event.control == CONTROL_BUTTON_B) open_main_item(app, M_SAVE);
      else if (event.control == CONTROL_BUTTON_X) open_main_item(app, M_COPY);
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

  if (level == ASK || level == ABOUT) {
    if (z_pressed) level = MAIN;
    else if (b_pressed && level == ASK) start_setup(setup_item);
    return true;
  }

  if (level == BANK) {
    if (turned) bank_cursor = constrain(bank_cursor + turned, 0, 99);
    else if (z_pressed) level = MAIN;
    else if (b_pressed) {
      app->SelectBank(bank_cursor);
      snprintf(message, sizeof(message), FL("Bank %d"), bank_cursor);
      HS::PokePopup(HS::MESSAGE_POPUP, message);
      level = MAIN;
    }
    return true;
  }

  if (level == DELETE) {
    if (turned && !confirm) cursor = constrain(cursor + turned, 0, AppBase::kPresetSlots - 1);
    else if (z_pressed) {
      if (confirm) confirm = false;
      else level = MAIN;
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
      else level = MAIN;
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
        level = MAIN;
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
      if (event.type == UI::EVENT_ENCODER && event.control == CONTROL_ENCODER_R) applets::TurnSlot(event.value);
      if (z_pressed) confirm = false;
      if (!b_pressed) return true;
      confirm = false;
      close();
      if (applets::cursor != app->applet_in_slot(applets::slot)) app->SetSlotApplet(applets::slot, applets::cursor);
      popup(FL("Loaded into %c!"), FL("ABXY")[applets::slot]);
    } else if (b_pressed || (pressed && event.control == CONTROL_BUTTON_R)) {
      applets::show_info = false; // the slots are beside the list
      confirm = true;
    } else if (applets::show_info) {
      if (z_pressed) applets::show_info = false;
      else if (pressed && event.control == CONTROL_BUTTON_Y) info::Turn();
    } else if (event.type == UI::EVENT_ENCODER) {
      // with X or Y still held from opening it, both encoders scroll
      if (event.mask & (CONTROL_BUTTON_X | CONTROL_BUTTON_Y)) applets::Scroll(app, event.value);
      else if (event.control == CONTROL_ENCODER_L) applets::TurnCategory(app, event.value > 0 ? 1 : -1);
      else applets::Scroll(app, event.value);
    } else if (pressed && event.control == CONTROL_BUTTON_Y) {
      info::Open(app, applets::cursor, applets::slot, -1);
      applets::show_info = true;
    } else if (z_pressed) {
      level = direct ? CLOSED : MAIN;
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
      else level = MAIN;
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
    else if (event.control == CONTROL_BUTTON_Z) level = direct ? CLOSED : MAIN;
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
  if (lv == STORAGE) {
    gfxPrint(1, 1, restoring ? FL("Restore from") : FL("Backup to"));
  } else { // Menu < Filter >
    gfxPrint(1, 1, FL("Menu"));
    gfxIcon(28, 1, LEFT_ICON);
    gfxPrint(38, 1, filter_names[main_filter]);
    gfxIcon(40 + int(strlen(filter_names[main_filter])) * 6, 1, RIGHT_ICON);
  }

  const bool clock_app = app->id() == TWOCCS("QS") || app->id() == TWOCCS("HS")
                      || app->id() == TWOCCS("C8");
  const char *z = FL("Z: Exit");
  if (lv != MAIN || (level == CLOSED && z_closes_page(app))) z = FL("Z: Back");
  else if (level == CLOSED && clock_app) // Z held: letting go toggles the clock
    z = FL("Z: Clock Start / Stop");
  DrawFrame(nullptr, z, level == MAIN ? FL("Y: Fav") : nullptr);

  // the shortcut of an entry behind it in ()
  constexpr int ROWS = 4;
  uint8_t ids[MAX_LIST];
  const int items = list_items(app, lv, ids) - 1; // without the last, what Z does
  // Under All every group has its heading: a line of its own, never selected
  constexpr uint8_t HEADING = 0x80; // | Filter
  uint8_t lines[MAX_LIST + F_COUNT];
  int n = 0, c = 0, group = -1;
  for (int i = 0; i < items; ++i) {
    if (lv != STORAGE && main_filter == F_ALL) {
      const int g = 31 - __builtin_clz(entries[ids[i]].filters);
      if (g != group) lines[n++] = HEADING | g;
      group = g;
    }
    if (i == list_cursor(lv)) c = n;
    lines[n++] = ids[i];
  }
  const int first = n > ROWS ? constrain(c - 1, 0, n - ROWS) : 0;
  char line[24];
  for (int r = 0; r < ROWS && first + r < n; ++r) {
    const int i = first + r, id = lines[i], y = 11 + r * 10;
    if (id & HEADING) {
      const char *name = filter_names[id & ~HEADING];
      const int w = strlen(name) * 6, x = 62 - w / 2; // centered, a line on both sides
      gfxPrint(x, y + 1, name);
      graphics.drawHLine(2, y + 5, x - 6);
      graphics.drawHLine(x + w + 3, y + 5, x - 6);
      continue;
    }
    if (lv == STORAGE) {
      const char *name = storage_names[id];
      if (id == ST_INTERNAL) name = SDcard_Ready ? FL("Internal (SD)") : FL("Internal (Flash)");
      snprintf(line, sizeof(line), FL("%s"), name);
    } else {
      const char *name = entries[id].name, *key = entries[id].key;
      if (main_filter == F_PRESETS) { // only there
        if (id == M_LOAD) key = FL("A");
        else if (id == M_SAVE) key = FL("B");
        else if (id == M_COPY) key = FL("X");
      }
      if (id == M_BANK) {
        snprintf(line, sizeof(line), FL("%s: %d"), name, app->current_bank());
      } else if (id == M_JUMP_LOADS) {
        const int what = app->jump_loads();
        snprintf(line, sizeof(line), FL("%s: %s"), name,
                 what == AppBase::JUMP_AUDIO ? FL("Audio") : what == AppBase::JUMP_BOTH ? FL("Both") : FL("CV"));
      } else if (id == M_ENCODER_ACCEL) {
        snprintf(line, sizeof(line), FL("%s: %s"), name,
                 global_settings.encoders_enable_acceleration ? FL("On") : FL("Off"));
      } else if (key[0]) {
        snprintf(line, sizeof(line), FL("%s (%s)"), name, key);
      } else {
        snprintf(line, sizeof(line), FL("%s"), name);
      }
    }
    gfxPrint(2, y + 1, line);
    if (lv == MAIN && main_filter != F_FAVS && ((favorites >> id) & 1)) gfxIcon(116, y + 1, FAVORITE_ICON);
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

// Before something that can't be taken back, or stops the module
FLASHMEM __attribute__((noinline)) static void DrawAsk() {
  static const char texts[][4][22] PROGMEM = {
    { "Now: Normal", "New: Flipped 180", "Screen+controls+jacks", "Restarts the module." },
    { "Now: Flipped 180", "New: Normal", "Screen+controls+jacks", "Restarts the module." },
    { "Waits for the Teensy", "Loader on a computer.", "To leave it, turn the", "power off and on." },
    { "Erases all settings", "and internal files.", "Presets on SD and", "calibration stay." },
  };
  const bool flipped = calibration_data.flipscreen() || calibration_data.flipcontrols(); // as toggle_flipmode()
  const auto &text = texts[setup_item == M_FLIP ? flipped : setup_item == M_REFLASH ? 2 : 3];
  char line[24];
  snprintf(line, sizeof(line), FL("%s?"), entries[setup_item].name);
  gfxPrint(1, 1, line);
  DrawFrame(FL("B:Yes"), FL("Z: Cancel"));
  for (int i = 0; i < 4; ++i) gfxPrint(1, 12 + i * 10, text[i]);
}
FLASHMEM __attribute__((noinline)) static void DrawAbout() {
  gfxPrint(1, 1, FL("About"));
  DrawFrame(FL("T4.1"), FL("Z: Back"));
  // which way the screen and the controls are turned
  gfxIcon(81, 1, calibration_data.flipscreen() ? DOWN_ICON : UP_ICON);
  gfxIcon(90, 1, calibration_data.flipcontrols() ? LEFT_ICON : RIGHT_ICON);

  static const uint8_t *const iconography[8] PROGMEM = {
    PhzIcons::voltage, ZAP_ICON, PhzIcons::pigeons, PhzIcons::camels,
    PhzIcons::legoFace, PhzIcons::tb3P0, PhzIcons::drLoFi, PhzIcons::umbrella,
  };
  // two others, five times a second
  const uint32_t pick = (millis() / 192) * 2654435761u;
  gfxIcon(0, 12, iconography[pick >> 29]);
  gfxIcon(120, 12, iconography[(pick >> 26) & 7]);
  gfxPrint(12, 12, Strings::RELEASE_NAME);
  gfxIcon(0, 22, PhzIcons::full_book);
  gfxPrint(10, 22, Strings::VERSION);
  gfxIcon(0, 32, PhzIcons::runglBook);
  gfxPrint(10, 32, Strings::BUILD_TAG);
  gfxIcon(0, 42, PhzIcons::frontBack);
  gfxPrint(10, 42, FL("github.com/djphazer"));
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

  if (level == ASK) return DrawAsk();
  if (level == ABOUT) return DrawAbout();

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
static constexpr char FAVORITES_FILE[] PROGMEM = "MENUFAVS.CFG"; // .CFG: part of a backup
FLASHMEM void AppBase::LoadFavorites() {
  char text[zmenu::FAVORITES_SIZE];
  const bool sd = SDcard_Ready && SD.exists(FAVORITES_FILE);
  File file = sd ? SD.open(FAVORITES_FILE) : PhzConfig::myfs.open(FAVORITES_FILE);
  if (!file) return;
  const int size = file.read((uint8_t *)text, sizeof(text));
  file.close();
  zmenu::read_favorites(text, size);
}
// Once the menu was left, or something was opened from it
FLASHMEM static void save_favorites() {
  if (!zmenu::favorites_changed || zmenu::level == zmenu::MAIN || Backup::active()) return;
  zmenu::favorites_changed = false;
  char text[zmenu::FAVORITES_SIZE];
  const int size = zmenu::write_favorites(text);
  FS *fs = &PhzConfig::myfs;
  if (SDcard_Ready) fs = &SD;
  File file = fs->open(FAVORITES_FILE, FILE_WRITE_BEGIN);
  bool ok = bool(file);
  if (ok) {
    ok = int(file.write((const uint8_t *)text, size)) == size && file.truncate(size);
    file.close();
  }
  if (!ok) HS::PokePopup(HS::MESSAGE_POPUP, FL("File ERROR !!"));
}
void AppBase::BackFromAppMenu() { zmenu::back_to_menu(); }
void AppBase::RequestSetup(SetupAction action) { zmenu::want_setup = action; }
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
  save_favorites();
#ifdef SETUP_IN_Z_MENU
  if (zmenu::want_setup != SETUP_NONE) {
    const SetupAction action = zmenu::want_setup;
    zmenu::want_setup = SETUP_NONE;
    RunSetup(action);
    if (action == SETUP_USB_MODE || action == SETUP_CALIBRATED)
      zmenu::back_from_setup(app_switcher.current_app());
    return; // it may be another app now
  }
#endif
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
