// Copyright (c) 2016-2019 Patrick Dowling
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
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#ifndef OC_APP_H_
#define OC_APP_H_

#include "OC_options.h"
#include "OC_io.h"
#include "OC_ui.h"
#include "src/UI/ui_events.h"
#include "util/util_turing.h"
#include "util/util_misc.h"
#include "HSIOFrame.h"

#ifdef OC_DEBUG_APPS
# define APPS_SERIAL_PRINTLN(msg, ...) serial_printf(msg "\n", ##__VA_ARGS__)
#else
# define APPS_SERIAL_PRINTLN(...)
#endif

// Calibrate, USB Mode, Reflash, Reset and About are entries of the Z menu, so
// the app list does without Setup/About. Without a Z button it stays there.
#if defined(ARDUINO_TEENSY41) && !defined(VOR)
#define SETUP_IN_Z_MENU
#endif

namespace OC {

void draw_save_message(uint8_t c);
void SaveAppData();

static inline void save_app_data() { SaveAppData(); }

struct AppData;
void BuildAppData(AppData &data);
void ApplyAppData(const AppData &data);
void BuildGlobalSettingsValues();
void RestoreGlobalSettingsFromConfig(uint8_t scala_loaded_mask = 0);
// app-container index for an app id; falls back to the current app
size_t ResolveAppIndexByID(uint16_t app_id);

enum AppEvent {
  APP_EVENT_SUSPEND,
  APP_EVENT_RESUME,
  APP_EVENT_SCREENSAVER_ON,
  APP_EVENT_SCREENSAVER_OFF,
};

// The original "app" interface was built around structs filled with function
// pointers, i.e. without any form of "this" pointer. Mainly because that's
// how it evolved out of the original (single-app) firmware and protoapps.
//
// Adding the IO settings to each app, and having them be able to access it
// from within meant either:
// a) adding it as a parameter to all functions, or
// b) biting the refactoring bullet.
//
// Obviously, the choice was c).
//
// Using virtual functions make it (slightly) less trivial to instantiate an
// app (i.e. it can't just be an array of app) but that's the price to pay...
//
// It's possible there might be optimized ways of calling the virtual functions
// but only the ISR (Process) is in the critical path.
//
class AppBase {
public:
  virtual ~AppBase() { }
  
  inline uint16_t id() const { return id_; }
  inline const char *name() const { return name_; }
  inline const char *boring_name() const { return boring_name_; }

  IOSettings &mutable_io_settings() { return io_settings_; }
  const IOSettings &io_settings() const { return io_settings_; }

  void InitDefaults();
  size_t storage_size() const { return IOSettings::storageSize() + appdata_storage_size(); }
  size_t Save(util::StreamBufferWriter &) const;
  size_t Restore(util::StreamBufferReader &);
  void Draw(UiMode ui_mode) const;
  UiMode DispatchEvent(const UI::Event &);
  void DispatchAppEvent(AppEvent);
  void EditIOSettings();
  void DispatchLoop();

  // Main implementation interface for derived classes
  virtual void Init() = 0;
  virtual size_t appdata_storage_size() const = 0;
  virtual size_t SaveAppData(util::StreamBufferWriter &) const = 0;
  virtual size_t RestoreAppData(util::StreamBufferReader &) = 0;
  virtual void HandleAppEvent(AppEvent) = 0;
  virtual void Loop() = 0;
  virtual void DrawMenu() const = 0;
  virtual void DrawScreensaver() const = 0;
  virtual void HandleButtonEvent(const UI::Event &) = 0;
  virtual void HandleEncoderEvent(const UI::Event &) = 0;
  virtual void GetIOConfig(IOConfig &) const = 0;
  virtual void DrawDebugInfo() const = 0;

  virtual void HandleMIDIMessage(const HS::MIDIMessage &) { }

  // True while the Z menu is open: it takes all buttons.
  static bool preset_menu_open();

  // --- Save/Load menu (long-press Z) ---
  // Parts of an app preset that can be saved or loaded on their own.
  enum PresetPart : uint8_t {
    PRESET_ALL,
    PRESET_CV,       // all but the audio
    PRESET_CLOCK,    // clock + trigger length etc.
    PRESET_APPLETS,  // all applets
    // Libraries apart from the presets, one for applets and one for audio
    // chains: each part saves from its position or channel and loads into it.
    PRESET_APPLET_A, PRESET_APPLET_B, PRESET_APPLET_X, PRESET_APPLET_Y,
    PRESET_AUDIO,    // both audio channels, part of the presets
    PRESET_AUDIO_L, PRESET_AUDIO_R,
    PRESET_MIDI_LEARN, // the list of MIDI Learn, part of PRESET_ALL
    PRESET_PART_COUNT
  };
  static_assert(PRESET_PART_COUNT <= 16, "preset_parts() is a 16-bit mask");
  static constexpr int kPresetSlots = 32;

  // Bitmask of (1 << PresetPart) this app can save and load; 0 = no presets.
  virtual uint16_t preset_parts() const { return 0; }
  virtual int current_preset() const { return -1; }
  virtual bool preset_part_filled(PresetPart, int /*slot*/) const { return false; }
  // Draws what a slot holds into the panel at x,y (100 x 40 pixels).
  // page counts up about once per second, for contents that need more pages.
  virtual void DrawPresetInfo(PresetPart, int /*slot*/, int /*x*/, int /*y*/, uint32_t /*page*/) const { }
  // Parts where each slot holds one thing show it on the slot's own line
  // (x,y of that line, 100 pixels wide) instead of in the panel.
  virtual bool preset_part_one_line(PresetPart) const { return false; }
  virtual void DrawPresetLine(PresetPart, int /*slot*/, int /*x*/, int /*y*/) const { }
  virtual bool SavePresetPart(PresetPart, int /*slot*/) { return false; }
  virtual void LoadPresetPart(PresetPart, int /*slot*/) { }
  // The applet (index in the registry) a library slot holds; -1 = none
  virtual int library_applet(int /*slot*/) const { return -1; }
  // Preview: draws an applet as it would be after loading it into position 0-3,
  // without loading it: from a library slot with its settings, or new (slot -1).
  // Returns 8 pages of 64 pixels, 128 bytes apart, and fills in its help texts;
  // null = not possible.
  virtual const uint8_t *RenderAppletPreview(int /*index*/, int /*position*/, int /*slot*/, char (* /*help*/)[22]) { return nullptr; }
  virtual bool DeletePresetSlot(int /*slot*/) { return false; }
  // Preset banks 0-99; -1 = the app has none
  virtual int current_bank() const { return -1; }
  virtual void SelectBank(int) { }
  // Opens the Load list directly, for the app's own shortcut; Z closes it again.
  void OpenLoadList(PresetPart, int slot);

  // Jump Trig and MIDI Learn: the next or previous preset in use, and what is
  // loaded of it. -1 = the app has no such choice.
  enum JumpLoads : uint8_t { JUMP_CV, JUMP_AUDIO, JUMP_BOTH, JUMP_COUNT };
  virtual int jump_loads() const { return -1; }
  virtual void SetJumpLoads(int) { }
  virtual void StepPreset(int /*dir*/) { }

  // Applet Switcher: the applet (index in the registry) in slot 0-3 (A B X Y);
  // -1 = the app has no such slots
  virtual int applet_in_slot(int /*slot*/) const { return -1; }
  virtual void SetSlotApplet(int /*slot*/, int /*index*/) { }
  // Opens it from the app with its slot already picked, scrolled by some steps
  void OpenAppletSwitcher(int slot, int steps = 0);

  // Audio Switcher: the audio applets for mono or stereo stages by index,
  // nullptr after the last one
  virtual const char *audio_applet_name(bool /*stereo*/, int /*index*/) const { return nullptr; }
  // The one in a stage, L1 R1 L2 R2 ... = 0 1 2 3 ..., and if that is stereo
  virtual int audio_applet_in_stage(int /*stage*/, bool & /*stereo*/) const { return -1; }
  // Loads it, if it is another one, and shows its settings
  virtual void SetAudioStage(int /*stage*/, int /*index*/) { }
  void OpenAudioSwitcher(int stage);

  // MIDI Learn: turns parameter n (counted by the cursor) of the applet in
  // position 0-3, or of the audio stage L1 R1 L2 R2 ... = 0 1 2 3 ...
  virtual void TurnAppletParameter(int /*position*/, int /*n*/, int /*steps*/) { }
  virtual void TurnAudioParameter(int /*stage*/, int /*n*/, int /*steps*/) { }
  // Their names, as in AppletParams.h: positions 0-3, then the audio stages.
  // nullptr = unknown
  virtual const char *parameter_names(int /*place*/) const { return nullptr; }

  // Copy page: copy an applet (or audio stage) with its settings to another
  // place. Items are numbered by the app; some may be skipped (not valid).
  enum CopyKind : uint8_t { COPY_APPLETS, COPY_AUDIO, COPY_KIND_COUNT };
  virtual uint8_t copy_kinds() const { return 0; } // bitmask of (1 << CopyKind)
  virtual int copy_items(CopyKind) const { return 0; }
  virtual bool copy_item_valid(CopyKind, int /*item*/) const { return true; }
  virtual const char *copy_item_name(CopyKind, int /*item*/) const { return ""; } // max 3 chars
  virtual bool copy_compatible(CopyKind, int /*from*/, int /*to*/) const { return true; }
  // Draws the items into the panel (x 0-127, y 11-51); source < 0 = none picked yet.
  virtual void DrawCopyPanel(CopyKind, int /*cursor*/, int /*source*/) const { }
  // Options asked before copying, e.g. with or without routing; 0 = don't ask.
  virtual int copy_options(CopyKind) const { return 0; }
  virtual void DrawCopyOptions(CopyKind, int /*cursor*/) const { } // same panel
  virtual bool CopyItem(CopyKind, int /*from*/, int /*to*/, int /*option*/) { return false; }

  // Z menu: pages of the app it can open, listed in its main menu.
  enum AppPage : uint8_t {
    PAGE_GENERAL, PAGE_INPUTS,
    PAGE_CLOCK, PAGE_AUDIO, PAGE_OVERVIEW,
    PAGE_QUANTIZERS, PAGE_MIDI_MAPS, PAGE_MIDI_ROUTING, PAGE_SHOW_HIDE,
    APP_PAGE_COUNT
  };
  static_assert(APP_PAGE_COUNT <= 16, "app_pages() is a 16-bit mask");
  virtual uint16_t app_pages() const { return 0; } // bitmask of (1 << AppPage)
  virtual void OpenAppPage(AppPage) { }
  // The page now showing, -1 = none. A tap on Z closes it (CloseAppPage) and
  // goes back to the Z menu if it was opened from there; not on the Clock
  // Setup, where Z stays start/stop.
  virtual int open_app_page() const { return -1; }
  // False if it only went a step back within the page.
  virtual bool CloseAppPage() { return true; }
  // Z in the App Menu: back to the Z menu if it was opened from there
  static void BackFromAppMenu();
  // What the Z menu does for the whole module, from the main loop
  enum SetupAction : uint8_t {
    SETUP_NONE, SETUP_FLIP, SETUP_CALIBRATE, SETUP_USB_MODE, SETUP_REFLASH, SETUP_RESET,
    SETUP_CALIBRATED, // the calibration was left
  };
  static void RequestSetup(SetupAction action);
  static void LoadFavorites(); // at power-on
  bool io_menu_available() const { return io_settings_allowed(); }

private:
  const uint16_t id_;
  const char * const name_;
  const char * const boring_name_;

protected:
  IOSettings io_settings_;

  AppBase(uint16_t appid, const char *const appname, const char *const boring_name)
  : id_(appid), name_(appname), boring_name_(boring_name) { }

  virtual bool io_settings_allowed() const {
    return true;
  }

  uint32_t io_settings_status_mask() const;

  DISALLOW_COPY_AND_ASSIGN(AppBase);
};

void draw_save_message(uint8_t c);
void save_app_data();
void start_calibration();
void RunSetup(AppBase::SetupAction action);

template <typename T, typename Traits> class AppBaseImpl : public AppBase {
public:
  static constexpr uint16_t kAppId = Traits::id;
  static constexpr const char *const kAppName = Traits::app_name;
  static constexpr const char *const kBoringAppName = Traits::boring_app_name;
protected:
  AppBaseImpl() : AppBase(kAppId, kAppName, kBoringAppName) { }
};

#define OC_APP_CLASS(clazz, app_id, name, boring_name) \
struct MACRO_CONCAT(clazz, Traits) { \
  static constexpr uint16_t id = app_id; \
  static constexpr const char *const app_name = name; \
  static constexpr const char *const boring_app_name = boring_name; \
}; \
class clazz : public OC::AppBaseImpl<clazz, MACRO_CONCAT(clazz, Traits)>

#define OC_APP_INTERFACE_DECLARE(clazz, s) \
public: \
  clazz() : OC::AppBaseImpl<clazz, MACRO_CONCAT(clazz, Traits)>() { } \
  virtual void Init() final; \
  virtual size_t appdata_storage_size() const final { return kAppDataStorageSize; } \
  virtual size_t SaveAppData(util::StreamBufferWriter &) const final; \
  virtual size_t RestoreAppData(util::StreamBufferReader &) final; \
  virtual void HandleAppEvent(OC::AppEvent) final; \
  virtual void Loop() final; \
  virtual void DrawMenu() const final; \
  virtual void DrawScreensaver() const final; \
  virtual void HandleButtonEvent(const UI::Event &) final; \
  virtual void HandleEncoderEvent(const UI::Event &) final; \
  void Process(OC::IOFrame *ioframe); \
  virtual void GetIOConfig(OC::IOConfig &) const final; \
  virtual void DrawDebugInfo() const final; \
  static constexpr size_t kAppDataStorageSize = s

}; // namespace OC

#endif // OC_APP_H_
