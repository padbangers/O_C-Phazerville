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
#include "OC_strings.h"
#include "icons.h"

namespace OC {

// This isn't necessarily ideal place for this to live, but it's simultaneously
// global (there can be only one) and app-specific. Really we kind of want some
// kind of popup/overlay/menu stack.
static IOSettingsMenu io_settings_menu;

// ---------------------------------------------------------------------------
// Z menu: hold Z to see it. Turning the right encoder keeps it open after Z
// is let go, pushing it opens the entry. The Z + button shortcuts stay.
// Presets: A = Load, B = Save, X = Copy Settings.
// The left encoder picks what (All, Clk/Globals, Applets, Audio,
// Full Screen Apps), the right encoder picks the slot, B does it.
// Z goes back one level.
// ---------------------------------------------------------------------------
namespace zmenu {

// MAIN is shown while Z is held too (CLOSED), with the cursor on Apps.
// ROOT is the preset menu.
enum Level : uint8_t { CLOSED, MAIN, CONFIGS, ROOT, LIST, COPY };

enum MainItem : uint8_t {
  M_APPS, M_CONFIGS, M_PRESETS, M_IO, M_SCREENSAVER,
  M_COUNT
};
static const char main_names[M_COUNT][17] PROGMEM = {
  "App Switcher", "Device Configs",
  "Presets", "App I/O", "Screensaver"
};
// the shortcut of an entry, shown behind it
static const char main_keys[M_COUNT][4] PROGMEM = {
  "Z+R", "", "Z+X", "Z+L", "Z+A"
};
static const char page_names[AppBase::APP_PAGE_COUNT][20] PROGMEM = {
  "General Settings", "Input Mapping",
  "Clock Setup", "Audio Setup", "Overview",
  "Quantizers", "MIDI Maps", "MIDI Routing", "Show / Hide Applets"
};
static const char page_keys[AppBase::APP_PAGE_COUNT][4] PROGMEM = {
  "", "B+Y", "A+B", "X+Y", "A+Y", "", "", "", ""
};
// device settings, listed after the app's pages in Device Configs
enum SetupItem : uint8_t { S_ENCODER_ACCEL = 0x80, S_DEBUG, S_END };
// the last entry of every list, not selectable: what Z does there
// (Back, or in the main menu Exit / Clock Start)
constexpr uint8_t ID_BACK = 0xFF;
constexpr int MAX_LIST = (M_COUNT > AppBase::APP_PAGE_COUNT + 2 ? M_COUNT : AppBase::APP_PAGE_COUNT + 2) + 1;
constexpr int FULL_SCREEN_APPS = AppBase::PRESET_PART_COUNT; // last mode
constexpr int MODE_COUNT = FULL_SCREEN_APPS + 1;
// in flash: Teensy 4 would copy const data into RAM1
static const char mode_names[MODE_COUNT][17] PROGMEM = {
  "All", "Clk/Globals", "Applets",
  "Applet A", "Applet B", "Applet X", "Applet Y",
  "Audio St", "Audio L", "Audio R", "Full Screen Apps"
};
// the position or channel a library part saves from and loads into
static char into(int m) {
  if (m >= AppBase::PRESET_APPLET_A && m <= AppBase::PRESET_APPLET_Y) return "ABXY"[m - AppBase::PRESET_APPLET_A];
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

// The entries a list shows, as MainItem, AppPage or SetupItem; returns how many.
FLASHMEM __attribute__((noinline)) static int list_items(const AppBase *app, Level lv, uint8_t *ids) {
  int n = 0;
  if (lv == CONFIGS) {
    for (int p = AppBase::PAGE_GENERAL; p < AppBase::APP_PAGE_COUNT; ++p)
      if (has_page(app, p)) ids[n++] = p;
    for (int s = S_ENCODER_ACCEL; s < S_END; ++s) ids[n++] = s;
  } else {
    for (int m = 0; m < M_COUNT; ++m) {
      bool shown = true;
      switch (m) {
        case M_IO: shown = app->io_menu_available(); break;
        default: break;
      }
      if (shown) ids[n++] = m;
    }
  }
  ids[n++] = ID_BACK;
  return n;
}
static int8_t &list_cursor(Level lv) { return lv == MAIN || lv == CLOSED ? main_cursor : sub_cursor; }

FLASHMEM __attribute__((noinline)) static void step_list(const AppBase *app, Level lv, int dir) {
  uint8_t ids[MAX_LIST];
  const int n = list_items(app, lv, ids);
  int8_t &c = list_cursor(lv);
  c = constrain(c + dir, 0, n - 2); // the last entry (Z) only tells what Z does
}

// Pushing the right encoder on an entry
FLASHMEM __attribute__((noinline)) static void open_entry(AppBase *app) {
  uint8_t ids[MAX_LIST];
  const int n = list_items(app, level, ids);
  const int8_t c = list_cursor(level);
  if (c < 0 || c >= n) return;
  const int id = ids[c];

  if (id == ID_BACK) return; // no function, Z does it
  if (level == CONFIGS) {
    if (id < AppBase::APP_PAGE_COUNT) {
      leave_menu();
      app->OpenAppPage(AppBase::AppPage(id));
    } else if (id == S_ENCODER_ACCEL) {
      const bool enabled = !global_settings.encoders_enable_acceleration;
      ui.encoders_enable_acceleration(enabled);
      global_settings.encoders_enable_acceleration = enabled;
    } else if (id == S_DEBUG) {
      close();
      ui.DebugStats();
    }
    return;
  }
  switch (id) {
    case M_APPS: leave_menu(); ui.JumpToMenu(); break;
    case M_CONFIGS: level = CONFIGS; sub_cursor = 0; break;
    case M_PRESETS: level = ROOT; break;
    case M_IO: leave_menu(); app->EditIOSettings(); break;
    case M_SCREENSAVER: close(); want_screensaver = true; break;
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
    snprintf(message, sizeof(message), "Copied %s to %s!", from, app->copy_item_name(kind, cursor));
    HS::PokePopup(HS::MESSAGE_POPUP, message);
  }
}


FLASHMEM __attribute__((noinline)) static void open_list(const AppBase *app, bool save) {
  saving = save;
  mode = first_mode(app);
  const int current = app->current_preset();
  cursor = (current >= 0 && current < AppBase::kPresetSlots) ? current : 0;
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
  HS::PokePopup(HS::MESSAGE_POPUP, "Saved!");
}

FLASHMEM __attribute__((noinline)) static void execute(AppBase *app) {
  if (mode == FULL_SCREEN_APPS) { save_full_screen_apps(app); return; }
  if (mode < 0) { close(); return; }
  const auto part = AppBase::PresetPart(mode);
  const char letter = Strings::capital_letters[cursor][0];
  if (saving) {
    close();
    if (app->SavePresetPart(part, cursor)) popup("Saved to %c!", letter);
    else HS::PokePopup(HS::MESSAGE_POPUP, "Save failed!");
  } else {
    if (!app->preset_part_filled(part, cursor)) return; // nothing to load
    close();
    app->LoadPresetPart(part, cursor);
    if (into(mode)) {
      snprintf(message, sizeof(message), "Loaded %c into %c!", letter, into(mode));
      HS::PokePopup(HS::MESSAGE_POPUP, message);
    } else {
      popup("Loaded %c!", letter);
    }
  }
}

// Returns true if the menu took the event.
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
        level = ROOT;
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

  // a long hold ends in a long release instead of a press
  const bool pressed = event.type == UI::EVENT_BUTTON_PRESS
                    || event.type == UI::EVENT_BUTTON_LONG_RELEASE;
  if (level == MAIN || level == CONFIGS) {
    if (event.type == UI::EVENT_ENCODER && event.control == CONTROL_ENCODER_R)
      step_list(app, level, event.value > 0 ? 1 : -1);
    else if (pressed && event.control == CONTROL_BUTTON_R)
      open_entry(app);
    else if (pressed && event.control == CONTROL_BUTTON_Z)
      level = level == MAIN ? CLOSED : MAIN;
    return true;
  }

  if (level == ROOT) {
    if (pressed) {
      switch (event.control) {
        case CONTROL_BUTTON_A: open_list(app, false); break;
        case CONTROL_BUTTON_B: open_list(app, true); break;
        case CONTROL_BUTTON_X: open_copy(app); break;
        case CONTROL_BUTTON_Z: level = MAIN; break;
        default: break; // the encoder pushes do nothing here: only Z leaves
      }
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
    else if (event.control == CONTROL_BUTTON_Z) level = ROOT;
  }
  return true;
}

// Header: the mode between arrows, for the left encoder.
FLASHMEM __attribute__((noinline)) static void DrawModeHeader(const char *name) {
  gfxIcon(1, 1, LEFT_ICON);
  gfxPrint(11, 1, name);
  gfxIcon(11 + int(strlen(name)) * 6 + 2, 1, RIGHT_ICON);
}

FLASHMEM __attribute__((noinline)) static void Draw(const AppBase *app) {
  graphics.clearRect(0, 0, 128, 64);

  if (level == CLOSED || level == MAIN || level == CONFIGS) {
    const Level lv = level == CLOSED ? MAIN : level;
    gfxPrint(1, 1, lv == MAIN ? "Main Menu" : "Device Configs");
    graphics.drawHLine(0, 9, 128);

    // a plain list, the shortcut of an entry behind it in ();
    // the last entry (what Z does) stays on the bottom line
    constexpr int ROWS = 4;
    uint8_t ids[MAX_LIST];
    const int n = list_items(app, lv, ids);
    const int scrolled = n - 1;
    const int c = list_cursor(lv);
    const int first = scrolled > ROWS ? constrain(c - 1, 0, scrolled - ROWS) : 0;
    char line[24];
    for (int r = 0; r <= ROWS; ++r) {
      const bool bottom = r == ROWS;
      if (!bottom && first + r >= scrolled) continue;
      const int i = bottom ? n - 1 : first + r, id = ids[i];
      const int y = bottom ? 54 : 11 + r * 10;
      const char *name = "", *key = "";
      if (id == ID_BACK) {
        const bool clock_app = app->id() == TWOCCS("QS") || app->id() == TWOCCS("HS")
                            || app->id() == TWOCCS("C8");
        if (lv != MAIN || (level == CLOSED && z_closes_page(app))) name = "Z: Back";
        else if (level == CLOSED && clock_app) // Z held: letting go toggles the clock
          name = "Z: Clock Start / Stop";
        else name = "Z: Exit";
      } else if (lv == MAIN) {
        name = main_names[id]; key = main_keys[id];
      } else if (id < AppBase::APP_PAGE_COUNT) {
        name = page_names[id]; key = page_keys[id];
      } else if (id == S_ENCODER_ACCEL) {
        name = global_settings.encoders_enable_acceleration ? "Enc Accel: On" : "Enc Accel: Off";
      } else {
        name = "Debug Info";
      }
      if (key[0]) snprintf(line, sizeof(line), "%s (%s)", name, key);
      else snprintf(line, sizeof(line), "%s", name);
      gfxPrint(bottom ? 1 : 2, y + 1, line); // 21 characters fill the line from x 1
      if (i == c) graphics.invertRect(0, y, scrolled > ROWS ? 124 : 128, 10);
    }
    graphics.drawHLine(0, 52, 128);
    if (scrolled > ROWS) {
      graphics.drawVLine(126, 11, 40);
      graphics.drawRect(125, 11 + first * 35 / (scrolled - ROWS), 3, 5);
    }
    return;
  }

  graphics.drawFrame(9, 10, 110, 44);

  if (level == ROOT) {
    gfxPrint(1, 1, "Presets");
    gfxPrint(92, 1, "Z:Back");
    gfxPrint(18, 13, "A  Load");
    gfxPrint(18, 23, "B  Save");
    if (app->copy_kinds()) gfxPrint(18, 33, "X  Copy Settings");
    return;
  }

  if (level == COPY) {
    const auto kind = AppBase::CopyKind(copy_kind);
    char line[24];
    if (copy_source < 0) {
      DrawModeHeader(copy_kind_names[copy_kind]);
      snprintf(line, sizeof(line), "B:Copy %s", app->copy_item_name(kind, cursor));
    } else if (copy_option >= 0) {
      snprintf(line, sizeof(line), "Copy %s to %s:", app->copy_item_name(kind, copy_source),
               app->copy_item_name(kind, cursor));
      gfxPrint(1, 1, line);
      gfxPrint(92, 1, "Z:Back");
      app->DrawCopyOptions(kind, copy_option);
      gfxPrint(1, 56, "B:Copy");
      return;
    } else {
      snprintf(line, sizeof(line), "Copy %s to:", app->copy_item_name(kind, copy_source));
      gfxPrint(1, 1, line);
      if (cursor == copy_source)
        snprintf(line, sizeof(line), "Pick a target");
      else if (!app->copy_compatible(kind, copy_source, cursor))
        snprintf(line, sizeof(line), "Not mono/stereo alike");
      else
        snprintf(line, sizeof(line), "B:Copy %s to %s", app->copy_item_name(kind, copy_source),
                 app->copy_item_name(kind, cursor));
    }
    gfxPrint(92, 1, "Z:Back");
    app->DrawCopyPanel(kind, cursor, copy_source);
    gfxPrint(1, 56, line);
    return;
  }

  if (mode < 0) { // an app without presets, in Load
    gfxPrint(1, 1, saving ? "Save" : "Load");
    gfxPrint(92, 1, "Z:Back");
    gfxPrint(13, 27, "Nothing to load");
    return;
  }

  if (mode == FULL_SCREEN_APPS) {
    DrawModeHeader(mode_names[mode]);
    gfxPrint(13, 15, "Scales, waveforms");
    gfxPrint(13, 27, "and other apps.");
    gfxPrint(13, 39, "Loads at power-on");
    gfxPrint(1, 56, "B:Save");
    gfxPrint(92, 56, "Z:Back");
    return;
  }

  const auto part = AppBase::PresetPart(mode);
  const bool filled = app->preset_part_filled(part, cursor);
  const char letter = Strings::capital_letters[cursor][0];
  char line[24];

  DrawModeHeader(mode_names[mode]);
  gfxPrint(92, 1, "Z:Back");

  // slot list: white column, the selected slot stays black and joins the panel
  const bool one_line = app->preset_part_one_line(part);
  const int first = constrain(cursor - 1, 0, AppBase::kPresetSlots - 4);
  for (int r = 0; r < 4; ++r) {
    const int i = first + r, y = 12 + r * 10;
    gfxPrint(14, y + 1, Strings::capital_letters[i]);
    if (one_line) { // e.g. a library: one applet per slot, on its own line
      if (app->preset_part_filled(part, i))
        app->DrawPresetLine(part, i, 29, y + 1);
      else
        gfxPrint(29, y + 1, "(empty)");
    }
    if (i != cursor) graphics.invertRect(10, y, 16, 10);
  }
  graphics.drawVLine(116, 12, 40);
  graphics.drawRect(115, 12 + first * 35 / (AppBase::kPresetSlots - 4), 3, 5);

  if (one_line)
    ; // already drawn
  else if (filled)
    app->DrawPresetInfo(part, cursor, 29, 12, millis() / 1000);
  else
    gfxPrint(29, 27, "(empty)");

  if (saving)
    snprintf(line, sizeof(line), filled ? "B:Save %c (overwrite)" : "B:Save to %c", letter);
  else if (!filled)
    snprintf(line, sizeof(line), "%c is empty", letter);
  else if (into(mode))
    snprintf(line, sizeof(line), "B:Load %c into %c", letter, into(mode));
  else
    snprintf(line, sizeof(line), "B:Load %c", letter);
  gfxPrint(1, 56, line);
}

} // namespace zmenu

bool AppBase::preset_menu_open() { return zmenu::is_open(); }
void AppBase::BackFromAppMenu() { zmenu::back_to_menu(); }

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

void AppBase::DispatchLoop()
{
  if (io_settings_menu.active())
    io_settings_menu.Update();

  Loop();
}

uint32_t AppBase::io_settings_status_mask() const
{
  return io_settings_.status_mask() &
         global_settings.autotune_calibration_data.valid_mask();
}

} // OC
