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
// Save/Load menu: long-press Z opens it, A = Load, B = Save.
// The left encoder picks what (All, Clk/Globals, Applets, Audio,
// Full Screen Apps), the right encoder picks the slot, B does it.
// Z goes back one level.
// ---------------------------------------------------------------------------
namespace zmenu {

enum Level : uint8_t { CLOSED, ROOT, LIST };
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

static Level level = CLOSED;
static bool saving = false;
static int8_t mode = 0;
static int8_t cursor = 0;
static char message[24];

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
    if (event.type == UI::EVENT_BUTTON_LONG_PRESS && event.control == CONTROL_BUTTON_Z) {
      level = ROOT;
      ui.SetButtonIgnoreMask(); // the release of Z must not toggle the clock
      return true;
    }
    return false;
  }

  const bool pressed = event.type == UI::EVENT_BUTTON_PRESS;
  if (level == ROOT) {
    if (pressed) {
      switch (event.control) {
        case CONTROL_BUTTON_A: open_list(app, false); break;
        case CONTROL_BUTTON_B: open_list(app, true); break;
        case CONTROL_BUTTON_Z: close(); break;
        case CONTROL_BUTTON_L: close(); app->EditIOSettings(); break;
        case CONTROL_BUTTON_R: close(); ui.JumpToMenu(); break;
        default: break;
      }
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
  graphics.drawFrame(9, 10, 110, 44);

  if (level == ROOT) {
    gfxPrint(12, 1, "Z= ");
    if (app->id() == TWOCCS("QS") || app->id() == TWOCCS("HS") || app->id() == TWOCCS("C8"))
      gfxPrint("Clock");
    else
      gfxPrint("???");
    gfxPrint(18, 15, "A  Load");
    gfxPrint(18, 27, "B  Save");
    gfxPrint(18, 39, "Z  Close");
    gfxPrint(1, 56, "L:I/O Cfg  R:App Menu");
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
  if (zmenu::is_open()) {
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
  if (!io_settings_menu.active() && zmenu::HandleEvent(this, event))
    return mode;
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
