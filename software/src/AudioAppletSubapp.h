#pragma once

#include "AudioIO.h"
#include "HemisphereAudioApplet.h"
#include "OC_backup.h" // FL()
#include "OC_ui.h"
#include "PhzConfig.h"
#include "elapsedMillis.h"
#include "waveheaderparser.h"
#include "src/UI/ui_events.h"
#include "util/util_math.h"
#include "util/util_tuples.h"

#define ForEachSide(ch) for (HEM_SIDE ch : {LEFT_HEMISPHERE, RIGHT_HEMISPHERE})

using std::array, std::tuple;

template <class T, size_t N>
class Slot {};

template <
  uint_fast8_t Slots,
  size_t NumMonoProcessors,
  size_t NumStereoProcessors,
  typename MonoReg,
  typename StereoReg>
class AudioAppletSubapp {
public:
  MonoReg &mono_applets;
  StereoReg &stereo_applets;

  const array<RegID, NumMonoProcessors> mono_appletIds;
  const array<RegID, NumStereoProcessors> stereo_appletIds;

  static constexpr size_t NumStereoSources = NumStereoProcessors;
  static constexpr size_t NumMonoSources = NumMonoProcessors;

  AudioAppletSubapp(MonoReg &mono_applets_, StereoReg &stereo_applets_)
    : mono_applets(mono_applets_)
    , stereo_applets(stereo_applets_)
    , mono_appletIds(mono_applets.getIds())
    , stereo_appletIds(stereo_applets.getIds())
  {
    selected_mono_applets[0].fill(0);
    selected_mono_applets[1].fill(0);
    selected_stereo_applets.fill(0);

    // Input applet for top slots
    selected_mono_applets[0][0] = 1;
    selected_mono_applets[1][0] = 1;
    selected_stereo_applets[0] = 1;
    stereo = 1; // stereo for top slot
  }

  FLASHMEM void Init() {
    for (size_t slot = 0; slot < Slots; slot++) {
      if (IsStereo(slot)) {
        get_selected_stereo_applet(slot).SetChannels(STEREO);
        get_selected_stereo_applet(slot).BaseStart(LEFT_HEMISPHERE);
        ForEachSide(side) ConnectStereoToNext(side, slot);
      } else {
        ForEachSide(side) {
          get_selected_mono_applet(side, slot).SetChannels(MONO);
          get_selected_mono_applet(side, slot).BaseStart(side);
          ConnectMonoToNext(side, slot);
        }
      }
    }
    peak_conns[0][0].connect(OC::AudioIO::InputStream(), 0, peaks[0][0], 0);
    peak_conns[1][0].connect(OC::AudioIO::InputStream(), 1, peaks[1][0], 0);
  }

  FLASHMEM void ReInit() {
    CloseMenu();
    SetBypassed(0);
    stereo |= 1;
    for (size_t slot = 0; slot < Slots; slot++) {
      // reset to defaults here
      if (IsStereo(slot)) {
        ChangeStereoApplet(LEFT_HEMISPHERE, slot, slot ? 0 : 1);
        if (slot)
          stereo ^= 1 << slot; // change it back to dual mono
        SwapMonoStereo(slot);
      }
      ForEachSide(side) {
        ChangeMonoApplet(side, slot, slot ? 0 : 1); // Input for top slots
      }
    }
  }

  void Controller() {
    AudioNoInterrupts();
    for (size_t i = 0; i < Slots; i++) {
      if (IsStereo(i)) {
        get_selected_stereo_applet(i).Controller();
      } else {
        get_selected_mono_applet(LEFT_HEMISPHERE, i).Controller();
        get_selected_mono_applet(RIGHT_HEMISPHERE, i).Controller();
      }
    }
    if (cpu_percent <= 100)
      AudioInterrupts();

    if (last_stats_update > STATS_TIMEOUT) {
      AudioInterrupts(); // force usage refresh
      last_stats_update = 0;
      mem_percent = static_cast<int16_t>(
        100 * static_cast<float>(AudioMemoryUsageMax_F32())
        / OC::AudioIO::AUDIO_MEMORY
      );
      cpu_percent = static_cast<int16_t>(AudioProcessorUsageMax());
      AudioProcessorUsageMaxReset();
      AudioMemoryUsageMaxReset_F32();
    }
  }

  FLASHMEM void OnMIDIMessage(const HS::MIDIMessage &msg) {
    for (size_t i = 0; i < Slots; i++) {
      if (IsStereo(i)) {
        get_selected_stereo_applet(i).OnMIDIMessage(msg);
      } else {
        get_selected_mono_applet(LEFT_HEMISPHERE, i).OnMIDIMessage(msg);
        get_selected_mono_applet(RIGHT_HEMISPHERE, i).OnMIDIMessage(msg);
      }
    }
  }

  FLASHMEM void mainloop() {
    for (size_t slot = 0; slot < Slots; slot++) {
      if (IsStereo(slot)) {
        get_selected_stereo_applet(slot).mainloop();
      } else {
        get_selected_mono_applet(LEFT_HEMISPHERE, slot).mainloop();
        get_selected_mono_applet(RIGHT_HEMISPHERE, slot).mainloop();
      }
    }
  }

  FLASHMEM void View() {
    gfxDottedLine(0, 0, 127, 0);
    if (menu != MENU_CLOSED) return DrawMenu();

    const bool forcemenu = state[0] != EDIT_APPLET && state[1] != EDIT_APPLET;

    if (forcemenu || (state[0] != EDIT_APPLET && menutimer[0] < MENU_TIMEOUT)
                  || (state[1] != EDIT_APPLET && menutimer[1] < MENU_TIMEOUT)) {
      for (size_t i = 0; i < Slots; i++) {
        print_applet_line(i);
      }
    }

    ForEachSide(side) {
      if (state[side] == EDIT_APPLET) {
        HemisphereAudioApplet& applet = get_selected_applet(side);
        applet.SetDisplaySide(static_cast<HEM_SIDE>(side + AUDIO_SLOT_L));
        const bool full = (state[1 - side] == MOVE_CURSOR)
          && menutimer[1 - side] > MENU_TIMEOUT + MENU_ANIMATE;
        applet.BaseView(full, full);
        continue;
      }

      if (forcemenu || menutimer[side] < MENU_TIMEOUT) {
        gfxIcon(120 * side, cursor[side] * 10 + 15, side ? LEFT_ICON : RIGHT_ICON);
        for (uint_fast8_t slot = 0; slot < Slots + 1; slot++) {
          draw_peak(side, slot);
        }

        gfxPos(1 + 64 * side, 2);
        if (side) graphics.printf("MEM%3d%%) R", mem_percent);
        else graphics.printf("L (CPU%3d%%", cpu_percent);
      } else if (menutimer[side] < MENU_TIMEOUT + MENU_ANIMATE) {
        // a smooth wipe transition
        int x = Proportion(menutimer[side] - MENU_TIMEOUT, MENU_ANIMATE, 62);
        if (side) x += 64;
        else x = 63 - x;
        gfxLine(x, 11, x, 63);
        if (side) ++x;
        else --x;
        gfxDottedLine(x, 11, x, 63);
      }
    }
  }

  // returns true to exit
  bool HandleButtonEvent(const UI::Event& event) {
    if (event.type == UI::EVENT_BUTTON_PRESS) {
      switch (event.control) {
        case OC::CONTROL_BUTTON_A:
          if (MOVE_CURSOR == state[0]) return true;
          state[0] = MOVE_CURSOR;
          menutimer[0] = 0;
          break;
        case OC::CONTROL_BUTTON_B:
          if (MOVE_CURSOR == state[1]) return true;
          state[1] = MOVE_CURSOR;
          menutimer[1] = 0;
          break;
        case OC::CONTROL_BUTTON_X:
          if (MOVE_CURSOR != state[0])
            get_selected_applet(LEFT_HEMISPHERE).AuxButton();
          break;
        case OC::CONTROL_BUTTON_Y:
          if (MOVE_CURSOR != state[1])
            get_selected_applet(RIGHT_HEMISPHERE).AuxButton();
          break;
        default:
          break;
      }
    }
    return false;
  }

  FLASHMEM void SwapMonoStereo(int c) {
    AudioNoInterrupts();
    if (IsStereo(c)) {
      get_selected_stereo_applet(c).SetChannels(STEREO);
      get_selected_stereo_applet(c).BaseStart(HEM_SIDE(LEFT_HEMISPHERE + AUDIO_SLOT_L));
      ForEachSide(side) {
        get_selected_mono_applet(side, c).Disconnect();
        get_selected_mono_applet(side, c).Unload();
        ConnectStereoToNext(side, c);
        if (c > 0) ConnectSlotToNext(side, c - 1);
      }
    } else {
      get_selected_stereo_applet(c).Disconnect();
      get_selected_stereo_applet(c).Unload();
      ForEachSide(side) {
        get_selected_mono_applet(side, c).SetChannels(MONO);
        get_selected_mono_applet(side, c).BaseStart(HEM_SIDE(side + AUDIO_SLOT_L));
        ConnectMonoToNext(side, c);
        if (c > 0) ConnectSlotToNext(side, c - 1);
      }
    }
    AudioInterrupts();
  }

  // Copies, moves or swaps the applets of two stages of the same kind (mono or
  // stereo), with their settings and bypass. Returns false if nothing was done.
  // The caller redirects the blobs of the applets (HarmOsc) to a scratch area.
  enum StageOp : uint8_t { STAGE_COPY, STAGE_MOVE, STAGE_SWAP };
  FLASHMEM bool TransferStage(StageOp op, HEM_SIDE from_side, size_t from, HEM_SIDE to_side, size_t to) {
    if (from >= Slots || to >= Slots) return false;
    const bool st = IsStereo(to);
    if (st != IsStereo(from)) return false;
    if (from == to && (st || from_side == to_side)) return false; // same stage

    StageSettings source, target;
    TakeStage(from_side, from, 0, source);
    if (op == STAGE_SWAP) TakeStage(to_side, to, 1, target); // else empty
    PutStage(to_side, to, 0, source);
    if (op != STAGE_COPY) PutStage(from_side, from, 1, target);
    return true;
  }
  FLASHMEM bool CopyStage(HEM_SIDE from_side, size_t from, HEM_SIDE to_side, size_t to) {
    return TransferStage(STAGE_COPY, from_side, from, to_side, to);
  }

  // --- Bypass: what comes into the stage goes on to the next one. The applet
  // keeps running and keeps its settings.
  bool IsBypassed(HEM_SIDE side, size_t slot) const {
    return (bypassed >> bypass_bit(side, slot, IsStereo(slot))) & 1;
  }
  FLASHMEM void SetBypass(HEM_SIDE side, size_t slot, bool on) {
    const uint32_t bit = 1u << bypass_bit(side, slot, IsStereo(slot));
    SetBypassed(on ? bypassed | bit : bypassed & ~bit);
  }

  // for the Copy page of the Save/Load menu
  bool StageIsStereo(size_t slot) { return IsStereo(slot); }
  const char *StageName(HEM_SIDE side, size_t slot) {
    return IsStereo(slot) ? stereo_applets.getName(selected_stereo_applets[slot])
                          : mono_applets.getName(selected_mono_applets[side][slot]);
  }
  // Returns the stage (L1 R1 L2 R2 ... = 0 1 2 3 ...) to pick an applet for, or -1
  FLASHMEM int HandleEncoderButtonEvent(const UI::Event& event) {
    const HEM_SIDE side = (event.control == OC::CONTROL_BUTTON_L) ? LEFT_HEMISPHERE : RIGHT_HEMISPHERE;
    if (event.type == UI::EVENT_BUTTON_DOWN) {
      if (event.mask == (OC::CONTROL_BUTTON_L | OC::CONTROL_BUTTON_R) && cursor[0] == cursor[1]) {
        int c = cursor[0];
        stereo ^= 1 << c;
        SwapMonoStereo(c);
        event.IgnoreRelease();
      }
    }
    if (event.type == UI::EVENT_BUTTON_PRESS) {
      if (state[side] == MOVE_CURSOR) {
        // an empty stage gets an applet, any other goes to its settings
        if (IsEmpty(side, cursor[side])) return cursor[side] * 2 + side;
        state[side] = EDIT_APPLET;
        menutimer[side] = 0;
        return -1;
      }
      get_selected_applet(side).OnButtonPress();
    }
    if (event.type == UI::EVENT_BUTTON_LONG_PRESS
        && state[side] == MOVE_CURSOR && !IsEmpty(side, cursor[side])) {
      menu = MENU_OPTIONS;
      menu_item = 0;
      menu_stage = cursor[side] * 2 + side;
    }
    return -1;
  }

  // --- Options of a stage: a long push on its encoder. Then either encoder
  // turns, pushing it or B selects, A, X, Y and Z go a step back.
  bool MenuOpen() const { return menu != MENU_CLOSED; }
  void CloseMenu() { menu = MENU_CLOSED; }
  void MenuBack() {
    menu = menu == MENU_OCCUPIED ? MENU_TARGET : menu == MENU_TARGET ? MENU_OPTIONS : MENU_CLOSED;
  }
  FLASHMEM void MenuTurn(int dir) {
    if (menu == MENU_OPTIONS) menu_item = constrain(menu_item + dir, 0, OPTION_COUNT - 1);
    if (menu == MENU_TARGET) {
      const int to = NextTarget(menu_target, dir);
      if (to >= 0) menu_target = to;
    }
    if (menu == MENU_OCCUPIED) menu_swap = dir > 0;
  }
  // Returns the stage to pick an applet for, or -1
  FLASHMEM int HandleMenuButton(const UI::Event& event) {
    if (event.type != UI::EVENT_BUTTON_PRESS) return -1;
    if (event.control != OC::CONTROL_BUTTON_L && event.control != OC::CONTROL_BUTTON_R
        && event.control != OC::CONTROL_BUTTON_B) {
      MenuBack();
      return -1;
    }
    const HEM_SIDE side = HEM_SIDE(menu_stage & 1);
    const int slot = menu_stage / 2;
    if (menu == MENU_OPTIONS) {
      switch (menu_item) {
        case OPTION_CHANGE:
          CloseMenu();
          return menu_stage;
        case OPTION_BYPASS:
          SetBypass(side, slot, !IsBypassed(side, slot));
          CloseMenu();
          break;
        case OPTION_DELETE:
          // the other side may have been editing the same stereo stage
          if (IsStereo(slot) && cursor[1 - side] == slot) state[1 - side] = MOVE_CURSOR;
          PickApplet(side, slot, 0);
          break;
        default: { // Copy, Move
          int to = NextTarget(menu_stage, 1);
          if (to < 0) to = NextTarget(menu_stage, -1);
          if (to < 0) {
            HS::PokePopup(HS::MESSAGE_POPUP, FL("No other stereo"));
            break;
          }
          menu_target = to;
          menu = MENU_TARGET;
        }
      }
      return -1;
    }

    const HEM_SIDE to_side = HEM_SIDE(menu_target & 1);
    const int to = menu_target / 2;
    if (menu == MENU_TARGET && menu_item == OPTION_MOVE && !IsEmpty(to_side, to)) {
      menu_swap = false;
      menu = MENU_OCCUPIED; // Replace or Swap?
      return -1;
    }
    const StageOp op = menu_item == OPTION_COPY ? STAGE_COPY
      : (menu == MENU_OCCUPIED && menu_swap) ? STAGE_SWAP : STAGE_MOVE;
    TransferStage(op, side, slot, to_side, to);
    cursor[IsStereo(slot) ? side : to_side] = to;
    ForEachSide(s) {
      state[s] = MOVE_CURSOR; // it may have been editing one of the two
      menutimer[s] = 0;
    }
    CloseMenu();
    return -1;
  }

  // For the Audio Switcher in the Z menu
  FLASHMEM const char *ListedName(bool st, int ix) const {
    if (ix < 0 || ix >= int(st ? NumStereoProcessors : NumMonoProcessors)) return nullptr;
    return st ? stereo_applets.getName(ix) : mono_applets.getName(ix);
  }
  FLASHMEM int StageApplet(HEM_SIDE side, size_t slot, bool &st) const {
    st = IsStereo(slot);
    return st ? selected_stereo_applets[slot] : selected_mono_applets[side][slot];
  }
  FLASHMEM void PickApplet(HEM_SIDE side, size_t slot, int ix) {
    if (slot >= Slots || !ListedName(IsStereo(slot), ix)) return;
    CloseMenu();
    bool st;
    if (ix != StageApplet(side, slot, st)) SetBypass(side, slot, false); // a new one is there to be heard
    if (IsStereo(slot)) ChangeStereoApplet(side, slot, ix);
    else ChangeMonoApplet(side, slot, ix);
    cursor[side] = slot;
    state[side] = ix ? EDIT_APPLET : MOVE_CURSOR; // don't edit the PassthruApplet (index 0)
    menutimer[side] = 0;
  }

  void ChangeStereoApplet(HEM_SIDE side, size_t slot, int ix) {
    int& sel = selected_stereo_applets[slot];
    if (ix == sel) return;
    AudioNoInterrupts();
    get_selected_stereo_applet(slot).Disconnect();
    get_selected_stereo_applet(slot).Unload();
    sel = ix;
    auto& app = get_selected_stereo_applet(slot);
    app.SetChannels(STEREO);
    app.BaseStart(HEM_SIDE(side + AUDIO_SLOT_L));
    ForEachSide(side) ConnectStereoToNext(side, slot);
    if (slot > 0) {
      ForEachSide(side) ConnectSlotToNext(side, slot - 1);
    }
    AudioInterrupts();
  }

  void ChangeMonoApplet(HEM_SIDE side, size_t slot, int ix) {
    int& sel = selected_mono_applets[side][slot];
    if (ix == sel) return;
    AudioNoInterrupts();
    get_selected_mono_applet(side, slot).Disconnect();
    get_selected_mono_applet(side, slot).Unload();
    sel = ix;
    auto& app = get_selected_mono_applet(side, slot);
    app.SetChannels(MONO);
    app.BaseStart(HEM_SIDE(side + AUDIO_SLOT_L));
    ConnectMonoToNext(side, slot);
    if (slot > 0) ConnectSlotToNext(side, slot - 1);
    AudioInterrupts();
  }

  FLASHMEM void TurnParameter(HEM_SIDE side, size_t slot, int param, int steps) {
    if (slot >= Slots) return;
    auto& app = IsStereo(slot) ? get_selected_stereo_applet(slot)
                               : get_selected_mono_applet(side, slot);
    app.TurnParameter(param, steps);
  }
  FLASHMEM void ForwardEncoderMove(HEM_SIDE side, size_t slot, int dir) {
    auto& app = IsStereo(slot) ? get_selected_stereo_applet(slot)
                               : get_selected_mono_applet(side, slot);
    app.OnEncoderMove(dir);
  }

  FLASHMEM void HandleEncoderEvent(const UI::Event& event) {
    if (event.control == OC::CONTROL_ENCODER_L)
      HandleEncoderEvent(LEFT_HEMISPHERE, event.value);
    if (event.control == OC::CONTROL_ENCODER_R)
      HandleEncoderEvent(RIGHT_HEMISPHERE, event.value);
  }

  FLASHMEM void HandleEncoderEvent(HEM_SIDE side, int dir) {
    if (menu != MENU_CLOSED) return MenuTurn(dir > 0 ? 1 : -1);
    int& c = cursor[side];
    switch (state[side]) {
      case MOVE_CURSOR:
        c = constrain(c + dir, 0, static_cast<int>(Slots) - 1);
        menutimer[side] = 0;
        break;
      case EDIT_APPLET:
        ForwardEncoderMove(side, c, dir);
        break;
    }
  }

  void ConnectSlotToNext(HEM_SIDE side, size_t slot) {
    if (IsStereo(slot)) {
      ConnectStereoToNext(side, slot);
    } else {
      ConnectMonoToNext(side, slot);
    }
  }

  void ConnectMonoToNext(HEM_SIDE side, size_t slot) {
    auto& app = get_selected_mono_applet(side, slot);
    AudioStream_F32& stream = IsBypassed(side, slot) ? app.InputF32() : app.OutputF32();
    AudioConnection_F32& conn = conns[side][slot];
    conn.disconnect();
    if (slot + 1 < Slots && !IsStereo(slot + 1)) {
      conn.connect(
        stream, 0, get_selected_mono_applet(side, slot + 1).InputF32(), 0
      );
    } else {
      AudioStream_F32& next_stream = slot + 1 < Slots
        ? get_selected_stereo_applet(slot + 1).InputF32()
        : OC::AudioIO::OutputStream();
      conn.connect(stream, 0, next_stream, side);
    }
    peak_conns[side][slot + 1].disconnect();
    peak_conns[side][slot + 1].connect(stream, 0, peaks[side][slot + 1], 0);
  }

  void ConnectStereoToNext(HEM_SIDE side, size_t slot) {
    auto& app = get_selected_stereo_applet(slot);
    AudioStream_F32& stream = IsBypassed(side, slot) ? app.InputF32() : app.OutputF32();
    AudioConnection_F32& conn = conns[side][slot];
    conn.disconnect();
    if (slot + 1 < Slots && !IsStereo(slot + 1)) {
      AudioStream_F32& next_stream
        = get_selected_mono_applet(side, slot + 1).InputF32();
      conn.connect(stream, side, next_stream, 0);
    } else {
      AudioStream_F32& next_stream = slot + 1 < Slots
        ? get_selected_stereo_applet(slot + 1).InputF32()
        : OC::AudioIO::OutputStream();
      conn.connect(stream, side, next_stream, side);
    }
    peak_conns[side][slot + 1].disconnect();
    peak_conns[side][slot + 1].connect(stream, side, peaks[side][slot + 1], 0);
  }

  // 3 bits, cannot be 0
  enum AudioConfigSections : uint8_t {
    MAIN = 1,
    MONO_APPLETS = 2,
    STEREO_APPLETS = 3,
    MONO_APPLET_PARAMS = 4,
    STEREO_APPLET_PARAMS = 5,
  };

  enum AudioConfigMainKeys : uint8_t { STEREO_MODE_FLAGS };

  constexpr uint16_t key(uint8_t section, uint8_t key) const {
    return (section << 8) | key;
  }

  // Returns a reference to the filtered peak dB value for a given side and slot. useful if we want to stop processing at some gated value without instantiating a whole applet.
  float& get_peak_db(HEM_SIDE side, size_t slot) {
    return lpf_peak_db[side][slot];
  }

  // --- read a saved preset without loading it (for the Save/Load menu) ---
  bool PresetSaved(int id) const {
    uint64_t data;
    return PhzConfig::getValue((id << 11) | key(MAIN, STEREO_MODE_FLAGS), data);
  }
  // Name of the applet in stage `slot` of channel `ch` of a saved preset.
  // is_stereo is set when that stage holds one stereo applet for both channels.
  FLASHMEM const char* PresetAppletName(int id, size_t slot, HEM_SIDE ch, bool &is_stereo) {
    const uint16_t preset_key = id << 11;
    uint64_t flags = 0, data = 0;
    PhzConfig::getValue(preset_key | key(MAIN, STEREO_MODE_FLAGS), flags);
    is_stereo = (flags >> slot) & 1;
    if (is_stereo) {
      PhzConfig::getValue(preset_key | key(STEREO_APPLETS, slot), data);
      return stereo_applets.getName(get_stereo_applet_ix_by_id(slot, data, 0));
    }
    PhzConfig::getValue(preset_key | key(MONO_APPLETS, slot + ch * Slots), data);
    return mono_applets.getName(get_mono_applet_ix_by_id(ch, slot, data, 0));
  }
  static constexpr size_t NumSlots() { return Slots; }
  // Removes the keys SavePreset() writes, and only those: the globals of the
  // bank share this range on preset A.
  FLASHMEM void DeletePreset(int id) {
    const uint16_t k = id << 11;
    PhzConfig::deleteKey(k | key(MAIN, STEREO_MODE_FLAGS));
    for (size_t i = 0; i < Slots * 2; ++i) { // stereo has one per slot, mono two
      PhzConfig::deleteKey(k | key(MONO_APPLETS, i));
      if (i < Slots) PhzConfig::deleteKey(k | key(STEREO_APPLETS, i));
      for (size_t p = 0; p < APPLET_CONFIG_SIZE; ++p) {
        PhzConfig::deleteKey(k | key(MONO_APPLET_PARAMS, i * APPLET_CONFIG_SIZE + p));
        if (i < Slots) PhzConfig::deleteKey(k | key(STEREO_APPLET_PARAMS, i * APPLET_CONFIG_SIZE + p));
      }
    }
  }

  // --- Chain library (Save/Load menu): one channel's chain per slot, apart
  // from the presets, loadable into either channel. Keys 0x700-0x7FF of a slot.
  enum ChainKeys : uint16_t {
    CHAIN_FLAGS = 0x700,         // stages holding a stereo applet; upper half: bypassed
    CHAIN_MONO = 0x710,          // + stage: mono applet id
    CHAIN_MONO_PARAMS = 0x720,   // + stage * APPLET_CONFIG_SIZE
    CHAIN_STEREO = 0x740,        // + stage: stereo applet id
    CHAIN_STEREO_PARAMS = 0x750, // + stage * APPLET_CONFIG_SIZE
  };

  bool ChainSaved(int id) const {
    uint64_t data;
    return PhzConfig::getValue((id << 11) | CHAIN_FLAGS, data);
  }
  FLASHMEM const char* ChainAppletName(int id, size_t slot, bool &is_stereo) {
    const uint16_t k = id << 11;
    uint64_t flags = 0, data = 0;
    PhzConfig::getValue(k | CHAIN_FLAGS, flags);
    is_stereo = (flags >> slot) & 1;
    if (is_stereo) {
      PhzConfig::getValue(k | (CHAIN_STEREO + slot), data);
      return stereo_applets.getName(get_stereo_applet_ix_by_id(slot, data, 0));
    }
    PhzConfig::getValue(k | (CHAIN_MONO + slot), data);
    return mono_applets.getName(get_mono_applet_ix_by_id(LEFT_HEMISPHERE, slot, data, 0));
  }
  // A stereo stage covers both channels, so it is saved and loaded as such.
  FLASHMEM void SaveChain(int id, HEM_SIDE side) {
    static_assert(CHAIN_MONO_PARAMS + Slots * APPLET_CONFIG_SIZE <= CHAIN_STEREO, "chain keys overlap");
    static_assert(CHAIN_STEREO_PARAMS + Slots * APPLET_CONFIG_SIZE <= 0x800, "chain keys must stay in a slot");
    const uint16_t k = id << 11;
    uint64_t flags = stereo;
    for (size_t slot = 0; slot < Slots; ++slot)
      if (IsBypassed(side, slot)) flags |= 1ull << (BYPASS_SHIFT + slot);
    PhzConfig::setValue(k | CHAIN_FLAGS, flags);
    for (size_t slot = 0; slot < Slots; ++slot) {
      if (IsStereo(slot)) {
        auto& app = get_selected_stereo_applet(slot);
        PhzConfig::setValue(k | (CHAIN_STEREO + slot), app.applet_id());
        SaveAppletData(k | (CHAIN_STEREO_PARAMS + slot * APPLET_CONFIG_SIZE), app, slot);
      } else {
        auto& app = get_selected_mono_applet(side, slot);
        PhzConfig::setValue(k | (CHAIN_MONO + slot), app.applet_id());
        SaveAppletData(k | (CHAIN_MONO_PARAMS + slot * APPLET_CONFIG_SIZE), app, slot);
      }
    }
  }
  FLASHMEM void LoadChain(int id, HEM_SIDE side) {
    const uint16_t k = id << 11;
    uint64_t flags = 0, data;
    if (!PhzConfig::getValue(k | CHAIN_FLAGS, flags)) return;
    CloseMenu();
    for (size_t slot = 0; slot < Slots; ++slot) {
      const bool st = (flags >> slot) & 1;
      if (st != IsStereo(slot)) {
        stereo ^= 1 << slot;
        SwapMonoStereo(slot);
      }
      data = 0; // input/passthrough if nothing is found
      if (st) {
        PhzConfig::getValue(k | (CHAIN_STEREO + slot), data);
        ChangeStereoApplet(LEFT_HEMISPHERE, slot, get_stereo_applet_ix_by_id(slot, data, 0));
        if (data)
          LoadAppletData(k | (CHAIN_STEREO_PARAMS + slot * APPLET_CONFIG_SIZE), get_selected_stereo_applet(slot), slot);
      } else {
        PhzConfig::getValue(k | (CHAIN_MONO + slot), data);
        ChangeMonoApplet(side, slot, get_mono_applet_ix_by_id(side, slot, data, 0));
        if (data)
          LoadAppletData(k | (CHAIN_MONO_PARAMS + slot * APPLET_CONFIG_SIZE), get_selected_mono_applet(side, slot), slot);
      }
      SetBypass(side, slot, (flags >> (BYPASS_SHIFT + slot)) & 1);
    }
  }

  FLASHMEM void LoadPreset(int id) {
    // preset id is upper 5 bits - 32 presets per bank
    uint16_t preset_key = id << 11;

    uint64_t data = 0;
    uint64_t oldstereo = stereo;
    PhzConfig::getValue(preset_key | key(MAIN, STEREO_MODE_FLAGS), data);
    stereo = data & 0xFFFFFFFF;
    const uint32_t bypass = data >> BYPASS_SHIFT; // none in older presets
    CloseMenu();

    for (size_t slot = 0; slot < Slots; ++slot) {

      if (IsStereo(slot)) {
        if (0 == ((oldstereo >> slot) & 1)) {
          SwapMonoStereo(slot);
        }
        data = 0; // Default to input/passthrough if nothing is found.
        // stereo applets
        PhzConfig::getValue(preset_key | key(STEREO_APPLETS, slot), data);
        int ix = get_stereo_applet_ix_by_id(slot, data, 0);
        // Serial.printf("\n%lu: Loading applet id=", slot);
        // Serial.print(data, HEX);
        // Serial.printf(" ix=%d", ix);
        ChangeStereoApplet(LEFT_HEMISPHERE, slot, ix);

        if (data) {
          LoadAppletData(
            preset_key | key(STEREO_APPLET_PARAMS, slot * APPLET_CONFIG_SIZE),
            get_selected_stereo_applet(slot),
            slot
          );
        }
      } else {
        if ((oldstereo >> slot) & 1) {
          SwapMonoStereo(slot);
        }
        // mono applets
        ForEachSide(ch) {
          uint8_t slot_key = slot + ch * Slots;
          data = 0; // Default to input/passthrough if nothing is found.
          PhzConfig::getValue(preset_key | key(MONO_APPLETS, slot_key), data);
          int ix = get_mono_applet_ix_by_id(ch, slot, data, 0);
          // Serial.printf("\n%lu, %d: Loading applet id=", slot, ch);
          // Serial.print(data, HEX);
          // Serial.printf(" ix=%d", ix);
          ChangeMonoApplet(ch, slot, ix);

          if (data) {
            LoadAppletData(
              preset_key | key(MONO_APPLET_PARAMS, slot_key * APPLET_CONFIG_SIZE),
              get_selected_mono_applet(ch, slot),
              slot
            );
          }
        }
      }
    }
    SetBypassed(bypass);
  }

  FLASHMEM void SavePreset(int id) {
    //PhzConfig::clear_config();
    // We assume the config file is already loaded somewhere else,
    // we're just injecting our keys into it.

    // preset id is upper 5 bits - 32 presets per bank
    uint16_t preset_key = id << 11;

    // bitsets; older versions only read the lower half
    PhzConfig::setValue(preset_key | key(MAIN, STEREO_MODE_FLAGS), stereo | (uint64_t)bypassed << BYPASS_SHIFT);
    uint64_t applet_id = 0;
    for (size_t slot = 0; slot < Slots; ++slot) {
      auto& stereo_applet = get_selected_stereo_applet(slot);
      applet_id = stereo_applet.applet_id();
      // Serial.printf("\n%lu: Saving applet id=", slot);
      // Serial.print(applet_id, HEX);
      PhzConfig::setValue(preset_key | key(STEREO_APPLETS, slot), applet_id);

      SaveAppletData(
        preset_key | key(STEREO_APPLET_PARAMS, slot * APPLET_CONFIG_SIZE),
        stereo_applet,
        slot
      );

      ForEachSide(ch) {
        uint8_t slot_key = slot + ch * Slots;
        auto& mono_applet = get_selected_mono_applet(ch, slot);
        applet_id = mono_applet.applet_id();
        // Serial.printf("\n%lu, %d: Saving applet id=", slot, ch);
        // Serial.print(applet_id, HEX);
        PhzConfig::setValue(preset_key | key(MONO_APPLETS, slot_key), applet_id);

        SaveAppletData(
          preset_key | key(MONO_APPLET_PARAMS, slot_key * APPLET_CONFIG_SIZE),
          mono_applet,
          slot
        );
      }
    }
  }

  FLASHMEM void LoadAppletData(uint16_t key, HemisphereAudioApplet& applet, size_t slot) {
    array<uint64_t, APPLET_CONFIG_SIZE> data;
    for (uint_fast8_t i = 0; i < APPLET_CONFIG_SIZE; ++i) {
      if (PhzConfig::getValue(key + i, data[i])) {
        // Serial.printf(" | data[%u]=", i);
        // Serial.print(data[i], HEX);
      } else {
        // Serial.printf(" | no data[%u]", i);
        data[i] = 0;
      }
    }
    applet.SetSlot(slot);
    applet.OnDataReceive(data);
  }

  FLASHMEM void SaveAppletData(uint16_t key, HemisphereAudioApplet& applet, size_t slot) {
    array<uint64_t, APPLET_CONFIG_SIZE> data = {0};
    applet.SetSlot(slot);
    applet.OnDataRequest(data);
    for (uint_fast8_t i = 0; i < APPLET_CONFIG_SIZE; ++i) {
      // We default to 0, so may as well skip them to save space
      if (data[i]) PhzConfig::setValue(key + i, data[i]);
      else PhzConfig::deleteKey(key + i); // clears old unused data
      // Serial.printf(" | data[%u]=", i);
      // Serial.print(data[i], HEX);
    }
  }

protected:
  inline bool IsStereo(size_t slot) const {
    return (stereo >> slot) & 1;
  }

private:
  static const size_t APPLET_CONFIG_SIZE = HemisphereAudioApplet::CONFIG_SIZE;

  uint32_t stereo = 0; // bitset

  // indexes
  array<array<int, Slots>, 2> selected_mono_applets;
  array<int, Slots> selected_stereo_applets;

  uint32_t bypassed = 0; // bitset, see bypass_bit
  static constexpr int BYPASS_SHIFT = 32; // in the saved flags, above stereo
  static_assert(Slots * 3 <= 32, "bypass flags are 32 bits");

  enum MenuState : uint8_t { MENU_CLOSED, MENU_OPTIONS, MENU_TARGET, MENU_OCCUPIED };
  enum MenuOption : uint8_t {
    OPTION_CHANGE, OPTION_COPY, OPTION_MOVE, OPTION_BYPASS, OPTION_DELETE, OPTION_COUNT
  };
  MenuState menu = MENU_CLOSED;
  int8_t menu_item = 0;
  int8_t menu_stage = 0;  // L1 R1 L2 R2 ..., a stereo stage from either side
  int8_t menu_target = 0; // same, a stereo stage as its left one
  bool menu_swap = false; // the answer when moving to a filled stage

  // A stage's applet, settings and bypass on the way to another stage
  struct StageSettings {
    int applet = 0;
    bool bypass = false;
    array<uint64_t, APPLET_CONFIG_SIZE> data = {0};
  };

  array<array<AudioConnection_F32, Slots + 1>, 2> conns;
  array<array<AudioAnalyzePeakF32, Slots + 1>, 2> peaks;
  array<array<AudioConnection_F32, Slots + 1>, 2> peak_conns;
  array<array<float, Slots + 1>, 2> lpf_peak_db;

  int16_t mem_percent = 0;
  int16_t cpu_percent = 0;

  elapsedMillis last_stats_update = 0;
  static constexpr int STATS_TIMEOUT = 250;

  // enum ViewState { NORMAL, RECORD_CONFIG, MASTER_FX };
  // ViewState view_state = NORMAL;

  enum EditState {
    MOVE_CURSOR,
    EDIT_APPLET,
  };

  // cursor movement to show menu
  elapsedMillis menutimer[2];
  static constexpr int MENU_TIMEOUT = 5000;
  static constexpr int MENU_ANIMATE = 500;

  EditState state[2];
  int cursor[2]; // selected slot for each side

  PassthruApplet dummy_passthru;

  HemisphereAudioApplet& get_mono_applet(
    HEM_SIDE side, size_t slot, size_t ix
  ) {
    HemisphereAudioApplet* target = mono_applets.get(mono_appletIds[ix], side * Slots + slot);
    if (target) return *target;

    static uint8_t counter = 0;
    if (counter < 10) {
      ++counter;
      SERIAL_PRINTLN("nullptr from mono_applets - side: %u slot: %u ix: %u", side, slot, ix);
    }
    return dummy_passthru;
  }

  HemisphereAudioApplet& get_stereo_applet(size_t slot, size_t ix) {
    HemisphereAudioApplet* target = stereo_applets.get(stereo_appletIds[ix], slot);
    if (target) return *target;

    static uint8_t counter = 0;
    if (counter < 10) {
      ++counter;
      SERIAL_PRINTLN("nullptr from stereo_applets - slot: %u ix: %u", slot, ix);
    }
    return dummy_passthru;
  }

  HemisphereAudioApplet& get_selected_mono_applet(HEM_SIDE side, size_t slot) {
    return get_mono_applet(side, slot, selected_mono_applets[side][slot]);
  }

  HemisphereAudioApplet& get_selected_stereo_applet(size_t slot) {
    return get_stereo_applet(slot, selected_stereo_applets[slot]);
  }

  template <size_t N>
  int get_applet_ix_by_id(array<RegID, N> appletIds, RegID id, int default_value = 0) {
    for (size_t i = 0; i < appletIds.size(); i++) {
      if (appletIds[i] == id) return static_cast<int>(i);
    }
    return default_value;
  }

  int get_mono_applet_ix_by_id(
    HEM_SIDE side, int slot, RegID id, int default_value = 0
  ) {
    return get_applet_ix_by_id(mono_appletIds, id, default_value);
  }

  int get_stereo_applet_ix_by_id(
    int slot, RegID id, int default_value = 0
  ) {
      return get_applet_ix_by_id(stereo_appletIds, id, default_value);
  }

  HemisphereAudioApplet& get_selected_applet(HEM_SIDE side) {
    int c = cursor[side];
    if (IsStereo(c)) {
      return get_selected_stereo_applet(c);
    } else {
      return get_selected_mono_applet(side, c);
    }
  }

  // a stereo stage and the two mono ones below it are bypassed on their own
  static constexpr size_t bypass_bit(HEM_SIDE side, size_t slot, bool st) {
    return st ? Slots * 2 + slot : side * Slots + slot;
  }
  FLASHMEM void SetBypassed(uint32_t flags) {
    if (flags == bypassed) return;
    bypassed = flags;
    AudioNoInterrupts();
    for (size_t slot = 0; slot < Slots; ++slot)
      ForEachSide(side) ConnectSlotToNext(side, slot);
    AudioInterrupts();
  }

  bool IsEmpty(HEM_SIDE side, size_t slot) const {
    return 0 == (IsStereo(slot) ? selected_stereo_applets[slot] : selected_mono_applets[side][slot]);
  }
  HemisphereAudioApplet& get_stage(HEM_SIDE side, size_t slot) {
    return IsStereo(slot) ? get_selected_stereo_applet(slot) : get_selected_mono_applet(side, slot);
  }
  // Applets with blobs keep them by slot: `park` = 0 or 1 is one of two slots
  // that don't exist, so that two stages on their way don't mix them up.
  FLASHMEM void TakeStage(HEM_SIDE side, size_t slot, int park, StageSettings &s) {
    auto& app = get_stage(side, slot);
    s.applet = IsStereo(slot) ? selected_stereo_applets[slot] : selected_mono_applets[side][slot];
    s.bypass = IsBypassed(side, slot);
    app.SetSlot(Slots + park);
    app.OnDataRequest(s.data);
    app.SetSlot(slot);
  }
  FLASHMEM void PutStage(HEM_SIDE side, size_t slot, int park, const StageSettings &s) {
    if (IsStereo(slot)) ChangeStereoApplet(side, slot, s.applet);
    else ChangeMonoApplet(side, slot, s.applet);
    if (s.applet) {
      auto& app = get_stage(side, slot);
      app.SetSlot(Slots + park);
      app.OnDataReceive(s.data);
      app.SetSlot(slot);
    }
    SetBypass(side, slot, s.bypass);
  }

  // The next stage from one on that the picked one can go to, or -1
  FLASHMEM int NextTarget(int stage, int dir) const {
    const bool st = IsStereo(menu_stage / 2);
    for (int i = stage + dir; i >= 0 && i < int(Slots * 2); i += dir) {
      if (IsStereo(i / 2) != st || (st && (i & 1))) continue;
      if (i == menu_stage || (st && i / 2 == menu_stage / 2)) continue;
      return i;
    }
    return -1;
  }

  // a line through the name of a bypassed one
  FLASHMEM void print_stage(HEM_SIDE side, int slot, int x, int y) {
    const char* name = StageName(side, slot);
    gfxPrint(x, y, name);
    if (IsBypassed(side, slot) && !IsEmpty(side, slot))
      gfxLine(x - 2, y + 3, x + static_cast<int>(strlen(name)) * 6, y + 3);
  }
  FLASHMEM void print_applet_line(int slot) {
    const int y = 15 + 10 * slot;
    if (IsStereo(slot)) {
      const int l = static_cast<int>(strlen(StageName(LEFT_HEMISPHERE, slot)));
      if (state[0] != EDIT_APPLET && state[1] != EDIT_APPLET) {
        print_stage(LEFT_HEMISPHERE, slot, 64 - l * 3, y);
      } else {
        ForEachSide(side) {
          if (state[side] != EDIT_APPLET && cursor[1 - side] != slot)
            print_stage(side, slot, 64 - (1 - side) * (1 + l * 6), y);
        }
      }
    } else {
      ForEachSide(side) {
        if (state[side] != EDIT_APPLET) print_side(side, slot);
      }
    }
  }
  FLASHMEM void print_side(HEM_SIDE side, int slot) {
    const int l = static_cast<int>(strlen(StageName(side, slot)));
    print_stage(side, slot, 8 + side * (110 - l * 6), 15 + 10 * slot);
  }

  FLASHMEM static void stage_label(char (&text)[4], int stage, bool st) {
    snprintf(text, sizeof(text), st ? FL("St%d") : (stage & 1) ? FL("R%d") : FL("L%d"), (stage / 2 + 1) % 10);
  }
  // White is what the encoder turns, a frame what was picked before
  FLASHMEM void DrawMenu() {
    const HEM_SIDE side = HEM_SIDE(menu_stage & 1);
    const int slot = menu_stage / 2;
    const bool st = IsStereo(slot);
    if (menu != MENU_OPTIONS) {
      char text[22], from[4], to[4];
      stage_label(from, menu_stage, st);
      stage_label(to, menu_target, st);
      snprintf(text, sizeof(text), menu_item == OPTION_COPY ? FL("Copy %s to %s")
        : menu == MENU_TARGET ? FL("Move %s to %s") : FL("Move %s to %s?"), from, to);
      gfxPrint(1, 2, text);
      for (int i = 0; i < int(Slots); ++i) {
        if (IsStereo(i)) print_stage(LEFT_HEMISPHERE, i, 64 - int(strlen(StageName(LEFT_HEMISPHERE, i))) * 3, 15 + 10 * i);
        else ForEachSide(s) print_side(s, i);
      }
      const int w = st ? 128 : 64;
      gfxFrame(st ? 0 : 64 * side, 14 + 10 * slot, w, 10);
      if (menu == MENU_TARGET) {
        gfxInvert(st ? 0 : 64 * (menu_target & 1), 14 + 10 * (menu_target / 2), w, 10);
        return;
      }
      // the target is picked: a frame, and the question below or above it
      const int t = menu_target / 2;
      gfxFrame(st ? 0 : 64 * (menu_target & 1), 14 + 10 * t, w, 10);
      const int bx = st ? 36 : (menu_target & 1) ? 69 : 3;
      const int by = t < 2 ? 25 + 10 * t : 10 * t - 10;
      graphics.clearRect(bx - 1, by - 1, 58, 25);
      gfxFrame(bx, by, 56, 23);
      gfxPrint(bx + 5, by + 2, FL("Replace"));
      gfxPrint(bx + 5, by + 12, FL("Swap"));
      gfxInvert(bx + 2, by + 1 + menu_swap * 10, 52, 10);
      return;
    }
    // the stages of this side, the options over the other one
    gfxPos(1, 2);
    graphics.printf("L (CPU%3d%%", cpu_percent);
    gfxPos(65, 2);
    graphics.printf("MEM%3d%%) R", mem_percent);
    for (int i = 0; i < int(Slots); ++i) print_side(side, i);
    for (int i = 0; i <= int(Slots); ++i)
      if (i != slot && i != slot + 1) draw_peak(side, i);
    gfxIcon(120 * side, slot * 10 + 15, side ? LEFT_ICON : RIGHT_ICON);
    gfxFrame(64 * side, 14 + 10 * slot, 64, 10);

    const int x = side ? 2 : 66;
    gfxFrame(x, 11, 60, 53);
    gfxPrint(x + 4, 13, FL("Change FX"));
    gfxPrint(x + 4, 23, FL("Copy"));
    gfxPrint(x + 4, 33, FL("Move"));
    gfxPrint(x + 4, 43, FL("Bypass"));
    if (IsBypassed(side, slot)) gfxIcon(x + 48, 43, CHECK_ICON);
    gfxPrint(x + 4, 53, FL("Delete"));
    gfxInvert(x + 2, 12 + menu_item * 10, 56, 10);
  }

  int peak_width(HEM_SIDE side, int slot) {
    AudioAnalyzePeakF32& p = peaks[side][slot];
    float& db = lpf_peak_db[side][slot];
    if (p.available()) {
      ONE_POLE(db, scalarToDb(p.read()), 0.25f);
      if (db < -48.0f) db = -48.0f;
    }
    return static_cast<int>((db + 48.0f) / 48.0f * 64);
  }
  FLASHMEM void draw_peak(HEM_SIDE side, int slot, int y = -1) {
    int w = peak_width(side, slot);
    if (y < 0) y = slot * 10 + 13;
    gfxInvert(side ? 64 : 64 - w, y, w, 1);
  }
};
