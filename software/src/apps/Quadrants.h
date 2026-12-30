// Copyright (c) 2018, Jason Justian
// Copyright (c) 2024, Nicholas J. Michalek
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

#pragma once

#include "../OC_midi_learn.h"
#ifdef USB_GAMEPAD
#include <USBHost_t36.h>
#include "HSGamepad.h"
#endif

// per bank file
static constexpr int QUAD_PRESET_COUNT = 32;
static constexpr int AUDIO_MAGIC_OFFSET = 1024; // something bigger than PRESET_COUNT, just for runtime

static constexpr int PRESET_FILE_REVISION = 1;

using namespace HS;

OC_APP_CLASS(AppQuadrants, TWOCCS("QS"), "Quadrants", "4x Applets"),
  public HSApplication {
public:
  OC_APP_INTERFACE_DECLARE(AppQuadrants, 0);

    // Save/Load menu (long-press Z), see OC_app_base.cpp
    uint16_t preset_parts() const override {
      constexpr uint16_t all = (1 << PRESET_PART_COUNT) - 1;
#ifdef ENABLE_MIDI_LEARN
      return all;
#else
      return all & ~(1 << PRESET_MIDI_LEARN);
#endif
    }
    bool preset_part_one_line(PresetPart part) const override { return LibraryPosition(part) >= 0; }
    void DrawPresetLine(PresetPart part, int slot, int x, int y) const override;
    int current_preset() const override { return preset_id; }
    bool preset_part_filled(PresetPart part, int slot) const override;
    void DrawPresetInfo(PresetPart part, int slot, int x, int y, uint32_t page) const override;
    bool SavePresetPart(PresetPart part, int slot) override;
    void LoadPresetPart(PresetPart part, int slot) override;
    int library_applet(int slot) const override;
    const uint8_t *RenderAppletPreview(int index, int position, int slot, char (*help)[22]) override;
    bool DeletePresetSlot(int slot) override;
    int current_bank() const override { return bank_num; }
    void SelectBank(int bank) override { bank_num = constrain(bank, 0, 99); SetBank(bank_num); }
    int jump_loads() const override { return jump_loads_; }
    void SetJumpLoads(int what) override { jump_loads_ = constrain(what, 0, JUMP_COUNT - 1); }
    void StepPreset(int dir) override { ChangePreset(dir); }
    // Applet Switcher
    int applet_in_slot(int slot) const override { return slot >= 0 && slot < APPLET_SLOTS ? active_applet_index[slot] : -1; }
    void SetSlotApplet(int slot, int index) override;
    // Audio Switcher
    const char *audio_applet_name(bool stereo, int index) const override { return audio_app.ListedName(stereo, index); }
    int audio_applet_in_stage(int stage, bool &stereo) const override {
      return audio_app.StageApplet(HEM_SIDE(stage & 1), stage / 2, stereo);
    }
    void SetAudioStage(int stage, int index) override { audio_app.PickApplet(HEM_SIDE(stage & 1), stage / 2, index); }
    void TurnAppletParameter(int position, int n, int steps) override {
      if (position >= 0 && position < APPLET_SLOTS) active_applet[position]->TurnParameter(n, steps);
    }
    void TurnAudioParameter(int stage, int n, int steps) override {
      audio_app.TurnParameter(HEM_SIDE(stage & 1), stage / 2, n, steps);
    }
    const char *parameter_names(int place) const override;
    // Copy page: applets A B X Y; audio stages as L1 R1 L2 R2 ..., a stereo
    // stage is one item (St1) on the left
    uint8_t copy_kinds() const override { return (1 << COPY_APPLETS) | (1 << COPY_AUDIO); }
    int copy_items(CopyKind kind) const override;
    bool copy_item_valid(CopyKind kind, int item) const override;
    const char *copy_item_name(CopyKind kind, int item) const override;
    bool copy_compatible(CopyKind kind, int from, int to) const override;
    void DrawCopyPanel(CopyKind kind, int cursor, int source) const override;
    int copy_options(CopyKind kind) const override { return kind == COPY_APPLETS ? 2 : 0; }
    void DrawCopyOptions(CopyKind kind, int cursor) const override;
    bool CopyItem(CopyKind kind, int from, int to, int option) override;
    // Z menu: all pages
    uint16_t app_pages() const override { return (1 << APP_PAGE_COUNT) - 1; }
    void OpenAppPage(AppPage page) override;
    int open_app_page() const override;
    bool CloseAppPage() override;

    FLASHMEM void Start() {
        audio_app.Init();

        //bank_filename[16] = "BANK_000.DAT";
        bank_num = 0;
        preset_id = -1;
        audio_preset_id = -1;
        queued_preset = -1;
        queued_audio = -1;
        preset_cursor = 0;

        //HemisphereApplet *active_applet[4]; // Pointers to actual applets
        view_slot[0] = 0;
        view_slot[1] = 0;
        config_cursor = LOAD_PRESET;

        zoom_slot = HEM_SIDE(0);
        zoom_cursor = ZOOM_PICK_APPLET;
        click_tick = 0;
        first_click = -1;

        mask = 0;
        last_mask = 0;

        Randomizer();
        //SetApplet(HEM_SIDE(0), HS::get_applet_index_by_id(18)); // DualTM
        //SetApplet(HEM_SIDE(1), HS::get_applet_index_by_id(15)); // EuclidX
        //SetApplet(HEM_SIDE(2), HS::get_applet_index_by_id(68)); // DivSeq
        //SetApplet(HEM_SIDE(3), HS::get_applet_index_by_id(71)); // Pigeons
    }

    FLASHMEM void Resume() {
        SetBank(bank_num);

        if (preset_id < 0) {
          LoadFromPreset((queued_preset < 0 ? 0 : queued_preset) + AUDIO_MAGIC_OFFSET*2);
          queued_preset = -1;
        }


        for (auto& env : HS::env_) env.reset();
    }
    FLASHMEM void Suspend() {
        if (preset_id >= 0) {
            if (HS::auto_save_enabled && !detached())
              StoreToPreset(preset_id);
            // TODO
            //OnSendSysEx();
        }
    }
    FLASHMEM void SetBank(uint8_t id) {
      if (id != loaded_bank && loaded_bank >= 0) {
        // loads waiting for the beat still mean the old bank
        const bool isr = OC::CORE::app_isr_enabled;
        OC::CORE::app_isr_enabled = false;
        ProcessQueue();
        OC::CORE::app_isr_enabled = isr;
      }
      loaded_bank = id;

      bank_filename[5] = '0' + char(id / 100);
      bank_filename[6] = '0' + char(id / 10 % 10);
      bank_filename[7] = '0' + char(id % 10);

      bool success = false;
      if (SDcard_Ready) // load from SD card
        success = PhzConfig::load_config(bank_filename, SD);

      if (!success) // fallback load from LFS
        PhzConfig::load_config(bank_filename);

      LoadGlobals();

      // Version flag - for future reconfigurations...
      //  - This can be used to migrate old data after breaking changes to the schema
      //  - Right now, its existence indicates v1.10.1+
      uint64_t data = 0;
      bool version_key_present = PhzConfig::getValue(VERSION_KEY, data);
      int preset_file_revision = version_key_present? data : 0;

      // Data migration to protect against a bug in v1.10
      // This can be removed later, when we're sure no one is still using broken preset files...
      if (!version_key_present) {
        for (size_t i = 0; i < QUAD_PRESET_COUNT; ++i) {
          PhzConfig::deleteKey((i << 11) | (CVMAP_KEY + 1));
          PhzConfig::deleteKey((i << 11) | (TRIGMAP_KEY + 1));
        }
      }
      if (preset_file_revision < 1) {
        // migrations from v1.x to v2.0 go here
        // these are handled elsewhere in Unpack() functions:
        // - CVInputMap sources got remapped
        // - MIDI Map functions got remapped
      }

      // update version key after all data migrations
      PhzConfig::setValue(VERSION_KEY, PRESET_FILE_REVISION);
    }

    // lower 11 bits of PhzConfig KEY
    // Audio applet data keys also use 11 bits, with the upper 3 being non-zero...
    // - watch out for collisions, especially on Preset A (index 0)
    enum PresetDataKeys : uint16_t {
        APPLET_METADATA_KEY = 0, // applet ids
        CLOCK_DATA_KEY = 1,
        GLOBALS_KEY = 2,
        ANCIENT_TRIGMAP_KEY = 3, // from v1.9
        ANCIENT_CVMAP_KEY = 4, // from v1.9
        OUTSKIP_KEY = 5,
        OUTSLEW_KEY = 6,
        OUTATTEN_KEY = 7,
        INSKIP_KEY = 8,

        APPLET_L1_DATA_KEY = 10,
        APPLET_R1_DATA_KEY = 11,
        APPLET_L2_DATA_KEY = 12,
        APPLET_R2_DATA_KEY = 13,

        CVMAP_KEY = 20, // 16-bit CVInputMap, multiple pages

        OLD_TRIGMAP_KEY = 30, // 2 blobs, 16-bit DigitalInputMap
        TRIGMAP_KEY = 32, // 32-bit DigitalInputMap, 4 pages

        // 100s = Globals
        FILTERMASK1_KEY = 100,
        FILTERMASK2_KEY = 101,
        LAST_PRESET_KEY = 102,

        MIDI_GLOBALS_KEY  = 110,
        PRESET_JUMP_KEY = 111,

        MIDI_MAPS_KEY   = 150, // + 0..32

        // 200s = Quantizers
        Q_ENGINE_KEY    = 200, // + slot number (200 - 207)

        // 256 = used by Audio Applets

        // 300-428 = Sequences (aka Patterns)
        SEQUENCES_KEY   = 300, // + blob index

        // More ranges used by Audio Applet data:
        // 512-522
        // 768-778
        // 1024+
        // ... check AudioAppletSubapp to be sure! (sections 1-5: up to 0x5FF)

        // 0x600+ = Applet library, apart from the presets: one applet per slot,
        // in the 11-bit range of each preset slot (Save/Load menu, long-press Z)
        LIBRARY_APPLET_KEY  = 0x600, // applet id
        LIBRARY_DATA_KEY    = 0x601, // OnDataRequest()
        LIBRARY_OUTPUTS_KEY = 0x602, // slew, atten, out skip, in skip of its 2 channels

        // MIDI Learn, part of the Full Setup: one key per slot, up to 0x65F
        MIDI_LEARN_KEY = 0x640,

        GAMEPAD_MAPS_KEY = 600,

        VERSION_KEY = 0xFFFF // 65535
    };

    FLASHMEM void DeletePreset(int id) {
        if (id == preset_id && loaded_bank == home_bank) home_bank = -1; // auto-save must not bring it back
        uint16_t preset_key = id << 11;
        // non-global values are all 0-99 in the enum
        for (int i = 0; i < 100; ++i) {
          PhzConfig::deleteKey(preset_key | i);
        }
#ifdef ENABLE_MIDI_LEARN
        for (int i = 0; i < OC::MidiLearn::kMaps; ++i) PhzConfig::deleteKey(preset_key | (MIDI_LEARN_KEY + i));
#endif
        // TODO:
        //audio_app.deletePresetData(id);
    }

    void StoreToPreset(int id);
    FLASHMEM bool store_to_preset(int id, bool with_audio = true) {
        home_bank = loaded_bank;
        preset_id = id;
        if (with_audio) audio_preset_id = id;
        // preset id is upper 5 bits - 32 presets per bank
        uint16_t preset_key = id << 11;

        // clock data
        clock_data = ClockSetup_instance.OnDataRequest();
        PhzConfig::setValue(preset_key | CLOCK_DATA_KEY, clock_data);

        // vague globals
        global_data = ClockSetup_instance.GetGlobals();
        PhzConfig::setValue(preset_key | GLOBALS_KEY, global_data);

        uint64_t data = 0;
        // Input Mappings
        for (size_t i = 0; i < ADC_CHANNEL_COUNT/4; ++i) {
          data = PackPackables(HS::trigmap[i*4], HS::trigmap[i*4+1]);
          PhzConfig::setValue(preset_key | (TRIGMAP_KEY + i*2), data);
          data = PackPackables(HS::trigmap[i*4+2], HS::trigmap[i*4+3]);
          PhzConfig::setValue(preset_key | (TRIGMAP_KEY + i*2 + 1), data);

          data = PackPackables(HS::cvmap[i*4], HS::cvmap[i*4+1], HS::cvmap[i*4+2], HS::cvmap[i*4+3]);
          PhzConfig::setValue(preset_key | (CVMAP_KEY + i), data);
        }
        PhzConfig::deleteKey(preset_key | OLD_TRIGMAP_KEY);
        PhzConfig::deleteKey(preset_key | (OLD_TRIGMAP_KEY + 1));

        data = 0;
        for (size_t i = 0; i < 8; ++i) {
          Pack(data, PackLocation{i*8, 8}, HS::frame.clockinskip[i]);
        }
        PhzConfig::setValue(preset_key | INSKIP_KEY, data);
        data = 0;
        for (size_t i = 0; i < 8; ++i) {
          Pack(data, PackLocation{i*8, 8}, HS::frame.clockoutskip[i]);
        }
        PhzConfig::setValue(preset_key | OUTSKIP_KEY, data);
        data = 0;
        for (size_t i = 0; i < 8; ++i) {
          Pack(data, PackLocation{i*8, 8}, HS::frame.output_slew[i]);
        }
        PhzConfig::setValue(preset_key | OUTSLEW_KEY, data);
        data = 0;
        for (size_t i = 0; i < 8; ++i) {
          Pack(data, PackLocation{i*8, 8}, static_cast<uint8_t>(HS::frame.output_atten[i]));
        }
        PhzConfig::setValue(preset_key | OUTATTEN_KEY, data);

        data = 0;
        for (size_t h = 0; h < APPLET_SLOTS; h++)
        {
            int index = active_applet_index[h];
            Pack(data, PackLocation{h*8,8}, HS::appletIds[index]);

            // applet data
            applet_data[h] = IsLive(index) ? StoreApplet(h, PresetBlobs(id, h))
                                           : HS::get_applet(index, HEM_SIDE(h))->OnDataRequest();
            PhzConfig::setValue(preset_key | (APPLET_L1_DATA_KEY + h), applet_data[h]);
        }

        // applet ids, and maybe some other stuff?
        PhzConfig::setValue(preset_key | APPLET_METADATA_KEY, data);

        // applet filtering is actually just global
        PhzConfig::setValue(FILTERMASK1_KEY, HS::hidden_applets[0]);
        PhzConfig::setValue(FILTERMASK2_KEY, HS::hidden_applets[1]);
        PhzConfig::setValue(LAST_PRESET_KEY, HS::preset_id);

        data = PackPackables(
          HS::frame.MIDIState.pc_channel,
          HS::frame.MIDIState.bend_range,
          midi_thru_disable,
          midi_clkrx_disable,
          midi_clktx_disable,
          midi_msgrx_disable,
          midi_msgtx_disable
        );
        PhzConfig::setValue(MIDI_GLOBALS_KEY, data);

        static_assert(DigitalInputMap::Size <= 32, "the upper half holds what the jump loads");
        data = PackPackables(jump_trig_) | uint64_t(jump_loads_) << 32;
        PhzConfig::setValue(PRESET_JUMP_KEY, data);

        // Global quantizer settings
        for (size_t qslot = 0; qslot < QUANT_CHANNEL_COUNT; ++qslot) {
          /*
            // XXX: fine-tuning stuff from Calibr8or that should also be global
            int8_t offset;
            int16_t scale_factor; // precision of 0.01% as an offset from 100%
            int8_t transpose; // in semitones
          */
          auto &q = q_engine[qslot];
          data = PackPackables(
              q.scale,
              q.octave,
              q.root_note,
              q.mask
              );
          PhzConfig::setValue(Q_ENGINE_KEY + qslot, data);
        }

        // Global MIDI Maps
        for (size_t midx = 0; midx < MIDIMAP_MAX; ++midx) {
          data = PackPackables(frame.MIDIState.mapping[midx]);
          PhzConfig::setValue(MIDI_MAPS_KEY + midx, data);
        }

#ifdef USB_GAMEPAD
        // Global Gamepad Maps
        for (size_t gpx = 0; gpx < GAMEPAD_MAP_MAX / 4; ++gpx) {
          data = PackPackables(
            frame.GamepadState.mapping[gpx * 4 + 0],
            frame.GamepadState.mapping[gpx * 4 + 1],
            frame.GamepadState.mapping[gpx * 4 + 2],
            frame.GamepadState.mapping[gpx * 4 + 3]
          );
          PhzConfig::setValue(GAMEPAD_MAPS_KEY + gpx, data);
        }
#endif

        // User Patterns aka Sequences
        for (size_t i = 0; i < OC::Patterns::PATTERN_USER_COUNT; ++i) {
          data = 0;
          for (size_t step = 0; step < ARRAY_SIZE(OC::Pattern::notes); ++step) {
            Pack(data, PackLocation{(step & 0x3)*16, 16}, (uint16_t)OC::user_patterns[i].notes[step]);
            if ((step & 0x3) == 0x3) {
              PhzConfig::setValue(SEQUENCES_KEY + ((i << 2) | (step >> 2)), data);
              data = 0;
            }
          }
        }

        if (with_audio) {
          audio_app.SavePreset(id);
#ifdef ENABLE_MIDI_LEARN
          StoreMidiLearn(id);
#endif
        }

        bool success = false;
        if (SDcard_Ready)
          success = PhzConfig::save_config(bank_filename, SD);
        else
          success = PhzConfig::save_config(bank_filename);

        if (success)
          PokePopup(HS::MESSAGE_POPUP, "PRESET SAVED!");
        return success;
    }

    void LoadFromPreset(int id);
    FLASHMEM void load_from_preset(int id) {
        queued_preset = -1;
        uint16_t preset_key = id << 11;
        uint64_t data = 0;
        // an empty slot changes nothing: what is running stays where it belongs
        if (preset_id >= 0 && !(PhzConfig::getValue(preset_key | APPLET_METADATA_KEY, data) && data)) return;
        home_bank = loaded_bank;
        preset_id = id;

        // applet ids + misc
        if (!PhzConfig::getValue(preset_key | APPLET_METADATA_KEY, data)) return;
        if (!data) return;

        for (size_t h = 0; h < APPLET_SLOTS; h++)
        {
            int index = HS::get_applet_index_by_id( Unpack(data, PackLocation{h*8, 8}) );

            // applet data
            PhzConfig::getValue(preset_key | (APPLET_L1_DATA_KEY + h), applet_data[h]);
            SetApplet(HEM_SIDE(h), index);
            if (IsLive(index)) LoadLiveBlobs(h, PresetBlobs(id, h));
            HS::get_applet(index, HEM_SIDE(h))->OnDataReceive(applet_data[h]);
        }

        // clock data
        if (!PhzConfig::getValue(preset_key | CLOCK_DATA_KEY, clock_data)) return;
        ClockSetup_instance.OnDataReceive(clock_data);
        // if the first key exists, we are assuming the rest are present...

        // vague globals
        PhzConfig::getValue(preset_key | GLOBALS_KEY, global_data);
        ClockSetup_instance.SetGlobals(global_data);

        // Input Mappings
        if (PhzConfig::getValue(preset_key | TRIGMAP_KEY, data)) {
          for (size_t i = 0; i < ADC_CHANNEL_COUNT/2; ++i) {
            UnpackPackables(data, HS::trigmap[i*2], HS::trigmap[i*2+1]);
            if (!PhzConfig::getValue(preset_key | (TRIGMAP_KEY + i+1), data)) break;
          }
        } else if (PhzConfig::getValue(preset_key | OLD_TRIGMAP_KEY, data)) {
          // migrate from v1.x
          uint16_t mapdata[4];
          UnpackPackables(data, mapdata[0], mapdata[1], mapdata[2], mapdata[3]);
          HS::trigmap[0].Unpack(mapdata[0]);
          HS::trigmap[1].Unpack(mapdata[1]);
          HS::trigmap[2].Unpack(mapdata[2]);
          HS::trigmap[3].Unpack(mapdata[3]);
          PhzConfig::getValue(preset_key | (OLD_TRIGMAP_KEY + 1), data);
          UnpackPackables(data, mapdata[0], mapdata[1], mapdata[2], mapdata[3]);
          HS::trigmap[4].Unpack(mapdata[0]);
          HS::trigmap[5].Unpack(mapdata[1]);
          HS::trigmap[6].Unpack(mapdata[2]);
          HS::trigmap[7].Unpack(mapdata[3]);
        }

        if (PhzConfig::getValue(preset_key | CVMAP_KEY, data)) {
          for (size_t i = 0; i < ADC_CHANNEL_COUNT/4; ++i) {
            UnpackPackables(data, HS::cvmap[i*4], HS::cvmap[i*4+1], HS::cvmap[i*4+2], HS::cvmap[i*4+3]);
            if (!PhzConfig::getValue(preset_key | (CVMAP_KEY + i+1), data)) break;
          }
        }

        data = 0;
        PhzConfig::getValue(preset_key | INSKIP_KEY, data);
        for (size_t i = 0; i < 8; ++i) {
          HS::frame.clockinskip[i] = Unpack(data, PackLocation{i*8, 8});
        }

        PhzConfig::getValue(preset_key | OUTSKIP_KEY, data);
        for (size_t i = 0; i < 8; ++i)
        {
          HS::frame.clockoutskip[i] = Unpack(data, PackLocation{i*8, 8});
        }

        PhzConfig::getValue(preset_key | OUTSLEW_KEY, data);
        for (size_t i = 0; i < 8; ++i)
        {
          HS::frame.output_slew[i] = Unpack(data, PackLocation{i*8, 8});
        }

        const bool has_output_atten = PhzConfig::getValue(preset_key | OUTATTEN_KEY, data);
        for (size_t i = 0; i < 8; ++i)
        {
          HS::frame.output_atten[i] = has_output_atten ? Unpack(data, PackLocation{i*8, 8}) : 60;
        }

        //LoadGlobals();

        PokePopup(PRESET_POPUP, OC::Strings::capital_letters[id]);
    }
    FLASHMEM void load_audio(int id) {
        queued_audio = -1;
        audio_preset_id = id;
        audio_app.LoadPreset(id);
        PokePopup(PRESET_POPUP, OC::Strings::capital_letters[id]);
    }
    FLASHMEM void LoadGlobals() {
        // applet filtering
        PhzConfig::getValue(FILTERMASK1_KEY, HS::hidden_applets[0]);
        PhzConfig::getValue(FILTERMASK2_KEY, HS::hidden_applets[1]);
        uint64_t data = 0;
        if (preset_id < 0 && PhzConfig::getValue(LAST_PRESET_KEY, data)) { // for Resume()
          queued_preset = constrain(int(data), 0, QUAD_PRESET_COUNT - 1);
        }

        if (PhzConfig::getValue(MIDI_GLOBALS_KEY, data)) {
          UnpackPackables(data,
              HS::frame.MIDIState.pc_channel,
              HS::frame.MIDIState.bend_range,
              midi_thru_disable,
              midi_clkrx_disable,
              midi_clktx_disable,
              midi_msgrx_disable,
              midi_msgtx_disable
          );
        }
        if (midi_thru_disable & mMaskSerial) MIDI1.turnThruOff();
        else MIDI1.turnThruOn();

        if (PhzConfig::getValue(PRESET_JUMP_KEY, data)) {
          UnpackPackables(data, jump_trig_);
          SetJumpLoads((data >> 32) & 3); // 0 = CV in older files
        }

        // Global quantizer settings
        for (size_t qslot = 0; qslot < QUANT_CHANNEL_COUNT; ++qslot) {
          if (!PhzConfig::getValue(Q_ENGINE_KEY + qslot, data))
              break;
          auto &q = q_engine[qslot];
          UnpackPackables(data,
              q.scale,
              q.octave,
              q.root_note,
              q.mask);
          q.Reconfig();
        }

        // Global MIDI Maps
        for (size_t midx = 0; midx < MIDIMAP_MAX; ++midx) {
          if (!PhzConfig::getValue(MIDI_MAPS_KEY + midx, data))
              break;
          UnpackPackables(data, frame.MIDIState.mapping[midx]);
        }
        frame.MIDIState.UpdateMidiChannelFilter();
        frame.MIDIState.UpdateMaxPolyphony();

#ifdef USB_GAMEPAD
        // Global Gamepad Maps
        for (size_t gpx = 0; gpx < GAMEPAD_MAP_MAX / 4; ++gpx) {
          if (!PhzConfig::getValue(GAMEPAD_MAPS_KEY + gpx, data))
              break;
          UnpackPackables(data,
            frame.GamepadState.mapping[gpx * 4 + 0],
            frame.GamepadState.mapping[gpx * 4 + 1],
            frame.GamepadState.mapping[gpx * 4 + 2],
            frame.GamepadState.mapping[gpx * 4 + 3]
          );
        }
#endif
        // User Patterns aka Sequences
        for (size_t i = 0; i < OC::Patterns::PATTERN_USER_COUNT; ++i) {
          for (size_t step = 0; step < ARRAY_SIZE(OC::Pattern::notes); ++step) {
            if ((step & 0x3) == 0x0) {
              data = 0;
              if (!PhzConfig::getValue(SEQUENCES_KEY + ((i << 2) | (step >> 2)), data))
                break;
            }
            OC::user_patterns[i].notes[step] = Unpack(data, PackLocation{(step & 0x3)*16, 16});
          }
        }
    }
#ifdef ENABLE_MIDI_LEARN
    FLASHMEM void StoreMidiLearn(int id) {
      uint64_t data[OC::MidiLearn::kMaps];
      OC::MidiLearn::Export(data);
      for (int i = 0; i < OC::MidiLearn::kMaps; ++i) {
        const uint16_t key = (id << 11) | (MIDI_LEARN_KEY + i);
        if (data[i]) PhzConfig::setValue(key, data[i]);
        else PhzConfig::deleteKey(key);
      }
    }
    FLASHMEM int ReadMidiLearn(int id, uint64_t *data) const { // returns how many
      int n = 0;
      for (int i = 0; i < OC::MidiLearn::kMaps; ++i) {
        data[i] = 0;
        if (PhzConfig::getValue((id << 11) | (MIDI_LEARN_KEY + i), data[i])) ++n;
      }
      return n;
    }
    // A preset without any, e.g. an older one, keeps those in use
    FLASHMEM void LoadMidiLearn(int id) {
      uint64_t data[OC::MidiLearn::kMaps];
      if (ReadMidiLearn(id, data)) OC::MidiLearn::Import(data);
    }
#endif

    void ProcessQueue() {
      const int cv = queued_preset, audio = queued_audio;
      if (queued_midi_learn >= 0) load_midi_learn = queued_midi_learn;
      queued_preset = queued_audio = queued_midi_learn = -1;
      if (audio >= 0) LoadFromPreset(audio + AUDIO_MAGIC_OFFSET);
      if (cv >= 0) LoadFromPreset(cv);
    }
    void QueuePresetLoad(int id) {
      if (HS::clock_m.IsRunning()) {
        // CV and audio wait apart: a later load of one keeps the other
        const int slot = id % AUDIO_MAGIC_OFFSET, what = id / AUDIO_MAGIC_OFFSET;
        if (what != 1) queued_preset = slot;
        if (what != 0) queued_audio = slot;
        if (what != 1) queued_midi_learn = what ? slot : -1; // only with both
        HS::clock_m.BeatSync( [this](){ ProcessQueue(); } );
      }
      else
        LoadFromPreset(id);
    }

    void ChangePreset(int dir) {
      if (dir == 0) return;
      const bool audio = jump_loads_ == JUMP_AUDIO;
      const int current = audio ? audio_preset_id : preset_id;
      int id = (current < 0) ? 0 : current;
      for (int i = 0; i < QUAD_PRESET_COUNT; i++) {
        id = (id + dir + QUAD_PRESET_COUNT) % QUAD_PRESET_COUNT;
        if (audio ? audio_app.PresetSaved(id) : isValidPreset(id)) {
          QueuePresetLoad(id + jump_loads_ * AUDIO_MAGIC_OFFSET);
          return;
        }
      }
    }
    void JumpToNextPreset() {
      ChangePreset(1);
    }

    void SetAudioSetup(bool on) {
      view_state = on ? AUDIO_SETUP : APPLETS;
    }

    // does not modify the preset, only the current state
    void SetApplet(HEM_SIDE hemisphere, int index) {
        /*noInterrupts();*/
        HemisphereApplet* next_ = HS::get_applet(index, hemisphere);
        HemisphereApplet* old_ = active_applet[hemisphere];
        if (next_ == old_) {
            active_applet_index[hemisphere] = index;
            return;
        }
        // its blobs in RAM stay, like the rest of its state, when it comes back
        if (IsLive(index)) HemisphereApplet::live[hemisphere] = true;
        next_->BaseStart(hemisphere);
        // make sure we've called Start before changing the shared pointer
        active_applet[hemisphere] = next_;
        HemisphereApplet::live[hemisphere] = IsLive(index);
        // unload previous applet after swapping
        if (old_) old_->Unload();
        active_applet_index[hemisphere] = index;
        /*interrupts();*/
    }

    FLASHMEM void HandleMIDIMessage(const HS::MIDIMessage &msg) final {
      for (int h = 0; h < APPLET_SLOTS; h++) {
        active_applet[h]->OnMIDIMessage(msg);
      }
      audio_app.OnMIDIMessage(msg);
    }

    void Controller() {
        HS::MIDIMessage int_msg;
        while (HS::frame.MIDIState.PopInternalMsg(int_msg)) {
          for (int h = 0; h < APPLET_SLOTS; h++) {
            active_applet[h]->OnMIDIMessage(int_msg);
          }
          audio_app.OnMIDIMessage(int_msg);
        }

        // this might be triggered by the internal clock...
        if (jump_trig_.Clock() && !HS::clock_m.auto_reset) {
          JumpToNextPreset();
          // ^ this will sometimes queue a preset load

          // The paradox is we need to process the clock first, in case jump_trig needs it,
          // but then jump_trig will queue another preset load,
          // so we have to process the queue again.
          if (jump_trig_.is_clock()) ProcessQueue();
        }

        // execute Applets
        for (int h = 0; h < APPLET_SLOTS; h++)
        {
            if (HS::clock_m.auto_reset)
                active_applet[h]->Reset();

            active_applet[h]->Controller();
        }
        audio_app.Controller();
        HemisphereApplet::ProcessCursors();
    }

    FLASHMEM void DrawFullScreen() const {
      // applet UI view, fullscreen and parked
      active_applet[zoom_slot]->BaseView(true, true);
      // Applets 3 and 4 get inverted titles
      if (zoom_slot > 1) gfxInvert(0 + (zoom_slot%2)*64, 0, 63, 10);
      // a helpful arrow
      gfxIcon(64 - 8*(zoom_slot & 1), 1, DOWN_ICON, true);
    }
    FLASHMEM void DrawAppletConfig() const {
      // applet UI view, fullscreen, not parked
      active_applet[zoom_slot]->BaseView(true, false);
      // Applets 3 and 4 get inverted titles
      if (zoom_slot > 1) gfxInvert(0 + (zoom_slot%2)*64, 0, 63, 10);

      const char* const zoomactions[] = {"Reset","Copy","Paste"};
      const bool rightside = (zoom_slot & 1);
      // draw cursors for editing applet select and input maps
      switch (zoom_cursor) {
        case ZOOM_PICK_APPLET:
          if (CursorBlink())
            gfxIcon(64 - 8*rightside, 1, rightside? RIGHT_ICON : LEFT_ICON, true);
          break;
        case ZOOM_RESET:
        case ZOOM_COPY:
        case ZOOM_PASTE:
          gfxPrint(71 - 45*rightside, 1, zoomactions[zoom_cursor]);
          if (CursorBlink())
            gfxIcon(64 - 8*rightside, 1, rightside? LEFT_ICON : RIGHT_ICON, true);
          break;
        default:
          if (isEditing) {
            const int x = 64*((zoom_cursor-ZOOM_TRIG1)%2);
            const int y = 13 + 10*((zoom_cursor-ZOOM_TRIG1)/2);
            gfxInvert(x, y, 19, 9);
            gfxFrame(x, y, 19, 9, true);

            if (zoom_cursor <= ZOOM_TRIG2) {
              // trigmap & clock multiplier
              const int io_chan = zoom_slot * 2 + zoom_cursor - ZOOM_TRIG1;
              const int mult = HS::clock_m.GetMultiply(io_chan);

              graphics.clearRect(x, y - 9, 36, 8);
              graphics.drawBitmap8(x, y - 9, 8, RIGHT_ICON);
              graphics.drawBitmap8(x + 8, y - 9, 8, CLOCK_ICON);
              graphics.setPrintPos(x + 16, y - 9);
              graphics.print((mult >= 0) ? "x" : "/");
              graphics.print((mult >= 0) ? mult : 1 - mult);
            }
            if (zoom_cursor >= ZOOM_OUT1) {
              gfxIcon(x + 18, y + 1, DOWN_ICON, true);

              graphics.clearRect(0, y + 10, 127, 20);
              gfxPrint(x, y+10, "Slew=");
              gfxPrint(HS::frame.output_slew[zoom_slot*2 + zoom_cursor-ZOOM_OUT1]);
              gfxPrint("%");

              const int att = Atten(HS::frame.output_atten[zoom_slot*2 + zoom_cursor-ZOOM_OUT1]);
              gfxPrint(x, y+20, "Lvl=");
              if (att < 0) gfxPrint("-");
              graphics.printf("%d.%d%%", abs(att) / 10, abs(att) % 10);
            }
          } else {
            if (CursorBlink()) {
              const int x = 18 + 64*((zoom_cursor-ZOOM_TRIG1)%2);
              const int y = 14 + 10*((zoom_cursor-ZOOM_TRIG1)/2);
              gfxIcon(x, y, LEFT_ICON, true);
            }
          }
          break;
      }

      gfxDisplayInputMapEditor();
    }

    FLASHMEM void DrawOverview() const {
      active_applet[0]->gfxHeader(0);
      active_applet[1]->gfxHeader(0);
      active_applet[2]->gfxHeader(54);
      active_applet[3]->gfxHeader(54);

      gfxDottedLine(63, 0, 63, 63); // vert
      gfxDottedLine(0, 32, 127, 32); // horiz

      ForAllChannels(applet) {
        ForEachChannel(ch) {
            int length;
            int max_length = 62;
            int in_bar_y = 13 + (applet>>1)*22 + (ch * 10);
            int out_bar_y = 17 + (applet>>1)*22 + (ch * 10);

            // positive values extend bars from left side of screen to the right
            // negative values go from right side to left
            length = ProportionCV(abs(DetentedIn(applet*2 + ch)), max_length);
            if (DetentedIn(applet*2 + ch) < 0)
                active_applet[applet]->gfxFrame(max_length - length, in_bar_y, length, 3);
            else
                active_applet[applet]->gfxFrame(0, in_bar_y, length, 3);

            length = ProportionCV(abs(ViewOut(applet*2 + ch)), max_length);
            if (ViewOut(applet*2 + ch) < 0)
                active_applet[applet]->gfxRect(max_length - length, out_bar_y, length, 3);
            else
                active_applet[applet]->gfxRect(0, out_bar_y, length, 3);
        }
      }
    }

    // Fullscreen of all 4 CV applets
    FLASHMEM void RenderQuadApplets() const {
      graphics.setScreen(0);
      active_applet[0]->BaseView(true, true);

      graphics.setScreen(1);
      active_applet[1]->BaseView(true, true);

      // Applets 3 and 4 get inverted titles
      graphics.setScreen(2);
      active_applet[2]->BaseView(true, true);
      gfxInvert(0, 0, 63, 10);

      graphics.setScreen(3);
      active_applet[3]->BaseView(true, true);
      gfxInvert(64, 0, 63, 10); // inverted titles
    }
    // Compact default views
    FLASHMEM void RenderAll() const {
      // Screen 0 - two visible applets
      graphics.setScreen(0);
      for (int h = 0; h < 2; h++) {
        HEM_SIDE slot = HEM_SIDE(h + view_slot[h]*2);
        active_applet[slot]->BaseView();
        // Applets 3 and 4 get inverted titles
        if (slot > 1) gfxInvert(0 + h*64, 0, 63, 10);
      }
      graphics.drawLine(63, 0, 63, 63, 2); // vertical separator

      // Screen 1 - Overview
      graphics.setScreen(1);
      DrawOverview();

      // Screen 2 - MISC: Fullscreen, or Config menus
      graphics.setScreen(2);
      if (preset_cursor) {
        DrawPresetSelector();
      } else if (config_page > LOADSAVE_POPUP) {
        DrawConfig();
      } else if (view_state == APPLET_FULLSCREEN) {
        DrawFullScreen();
      } else if (view_state == APPLET_CONFIG) {
        DrawAppletConfig();
      } else
        DrawConfig();

      // Screen 3 - Audio view
      // XXX: I kinda want this to fill 2 screens
      graphics.setScreen(3);
      audio_app.View();
    }

    // Config menus, or Preset picker or Overview
    FLASHMEM void DrawConfig() const {
      switch (config_page) {
        case LOADSAVE_POPUP:
          PokePopup(MENU_POPUP);
          break;

        case CONFIG_SETTINGS:
          DrawConfigMenu();
          break;

        case INPUT_SETTINGS:
          DrawInputMappings();
          break;

        case QUANTIZER_SETTINGS:
          DrawQuantizerConfig();
          break;

        default:
        case MIDI_MAPS_PAGE:
          DrawMidiMaps(config_cursor - MIDIMAP1);
          break;

        case MIDI_ROUTING_PAGE:
          DrawMidiRouting(config_cursor - MIDI_THRU_SERIAL);
          break;

        case SHOWHIDE_APPLETS:
          DrawAppletList();
          break;
      }
    }

    FLASHMEM void View() const {
        int screen = 0;
        if (preset_cursor || config_page > LOADSAVE_POPUP) {
          screen = 2;
          RenderAll();
        } else if (APPLET_FULLSCREEN == view_state) {
          RenderQuadApplets();
          screen = zoom_slot;
        } else {
          RenderAll();
          switch (view_state) {
            case AUDIO_SETUP:
              screen = 3;
              break;
            case APPLET_CONFIG:
              screen = 2;
              break;
            case OVERVIEW:
              screen = 1;
              break;
            default:
              screen = 0;
              break;
          }
        }
        display::frame_buffer.set_screen_view(screen);
        graphics.setScreen(screen);

        if (HS::q_edit)
          PokePopup(QUANTIZER_POPUP);
        else if (HS::midi_edit)
          PokePopup(MIDI_POPUP);

        // --- Popups & Overlays
        // draws on whatever screen we ended up on

        // Clock setup is an overlay
        if (clock_overlay) {
          ClockSetup_instance.View();
        } else {
          ClockSetup_instance.DrawIndicator(view_state == OVERVIEW);
        }

        // Overlay popup Load/Save menu last
        // TODO: this is kinda cool but not that important or useful
        if (HS::popup_type == HS::MENU_POPUP &&
            HS::get_tick() - HS::popup_tick < HS::popup_duration) {
          HS::DrawMenuPopup(config_cursor);
        }
    }

    void AppletRestart(HEM_SIDE slot) {
      ForEachChannel(ch) {
        const int chan = ch + slot * 2;
        clock_m.SetMultiply(0, chan);
        HS::trigmap[chan].SetGateInput(chan % 4);
        HS::trigmap[chan].Reset(true);
        HS::cvmap[chan].SetInput(chan);
        HS::cvmap[chan].SetAtten(60);
        HS::frame.output_slew[chan] = 0;
        HS::frame.output_atten[chan] = 60;
        HS::frame.clockoutskip[chan] = 0;
        HS::frame.clockinskip[chan] = 0;
      }
      active_applet[slot]->Restart();
      HS::PokePopup(HS::MESSAGE_POPUP, "Applet Reset!");
    }
    void AppletCopy(HEM_SIDE slot) {
      copy_src = slot;
      HS::PokePopup(HS::MESSAGE_POPUP, "Applet Copied!");
    }
    void AppletPaste(int slot) {
      if (slot == copy_src || copy_src < 0 || copy_src > RIGHT2_HEMISPHERE) return;
      SetApplet(HEM_SIDE(slot), active_applet_index[copy_src]);
      // by way of a scratch area: the blobs (e.g. sequence steps) come along
      const uint64_t data = StoreApplet(copy_src, BLOBS_SCRATCH);
      RecallApplet(slot, data, BLOBS_SCRATCH);
      EraseBlobs(BLOBS_SCRATCH);
      ForEachChannel(ch) {
        const int dest = ch + slot * 2;
        const int src = ch + copy_src * 2;
        HS::frame.output_slew[dest] = HS::frame.output_slew[src];
        HS::frame.output_atten[dest] = HS::frame.output_atten[src];
        HS::frame.clockoutskip[dest] = HS::frame.clockoutskip[src];
        HS::frame.clockinskip[dest] = HS::frame.clockinskip[src];
      }
      // TODO: input mappings? clock settings?
      HS::PokePopup(HS::MESSAGE_POPUP, "Applet Pasted!");
    }

    // always act-on-press for encoder
    FLASHMEM void DelegateEncoderPush(const UI::Event &event) {
        int h = (event.control == OC::CONTROL_BUTTON_L) ? LEFT_HEMISPHERE : RIGHT_HEMISPHERE;
        HEM_SIDE slot = HEM_SIDE(view_slot[h]*2 + h);

        if (config_page > HIDE_CONFIG || preset_cursor) {
          ConfigButtonPush(h);
          return;
        }
        if (view_state == AUDIO_SETUP) {
          // audio_app.HandleButtonEvent(event);
          return;
        }
        if (view_state == APPLET_FULLSCREEN) {
          active_applet[zoom_slot]->OnButtonPress();
          return;
        }
        if (view_state == APPLET_CONFIG) {
          switch (zoom_cursor) {
            case ZOOM_RESET:
              AppletRestart(zoom_slot);
              ExitFullScreen();
              break;
            case ZOOM_COPY:
              AppletCopy(zoom_slot);
              ExitFullScreen();
              break;
            case ZOOM_PASTE:
              AppletPaste(zoom_slot);
              ExitFullScreen();
              break;
            case ZOOM_PICK_APPLET:
              OpenAppletSwitcher(zoom_slot);
              break;
            //// 0=select; 1,2=trigmap; 3,4=cvmap; 5,6=outmode
            case ZOOM_CV1:
            case ZOOM_CV2:
              if (CheckEditInputMapPress(
                    zoom_cursor,
                    IndexedInput(ZOOM_CV1, cvmap[zoom_slot*2]),
                    IndexedInput(ZOOM_CV2, cvmap[zoom_slot*2+1])
                  ))
                break;
            case ZOOM_TRIG1:
            case ZOOM_TRIG2:
              if (h == RIGHT_HEMISPHERE && CheckEditInputMapPress(
                    zoom_cursor,
                    IndexedInput(ZOOM_TRIG1, trigmap[zoom_slot*2]),
                    IndexedInput(ZOOM_TRIG2, trigmap[zoom_slot*2+1])
                  ))
                break;
            case ZOOM_OUT1:
            case ZOOM_OUT2:
            default:
              isEditing = !isEditing;
              break;
          }
          return;
        }

        if (view_state == OVERVIEW) {
          // TODO:
          return;
        }

        active_applet[slot]->OnButtonPress();
    }

    const HEM_SIDE ButtonToSlot(const UI::Event &event) {
      if (event.control == OC::CONTROL_BUTTON_X)
        return LEFT2_HEMISPHERE;
      if (event.control == OC::CONTROL_BUTTON_B)
        return RIGHT_HEMISPHERE;
      if (event.control == OC::CONTROL_BUTTON_Y)
        return RIGHT2_HEMISPHERE;

      //if (event.control == OC::CONTROL_BUTTON_A)
      return LEFT_HEMISPHERE; // default
    }

    // returns true if combo detected and button release should be ignored
    bool CheckButtonCombos(const UI::Event &event) {
        HEM_SIDE slot = ButtonToSlot(event);

        // hold Left Enc + (A or B) to toggle view
        if (CheckButtonCombo(OC::CONTROL_BUTTON_L | OC::CONTROL_BUTTON_A) ||
            CheckButtonCombo(OC::CONTROL_BUTTON_L | OC::CONTROL_BUTTON_B)) {
            SwapViewSlot(slot);
            return true;
        }

        // dual press A+B for Clock Setup
        if (CheckButtonCombo(OC::CONTROL_BUTTON_A | OC::CONTROL_BUTTON_B)) {
            clock_overlay = true;
            return true;
        }
        // dual press X+Y for Audio Setup
        if (CheckButtonCombo(OC::CONTROL_BUTTON_X | OC::CONTROL_BUTTON_Y)) {
            view_state = AUDIO_SETUP;
            return true;
        }
        // dual press A+X for Load Preset
        if (CheckButtonCombo(OC::CONTROL_BUTTON_A | OC::CONTROL_BUTTON_X)) {
            ShowPresetSelector();
            return true;
        }

        // dual press B+Y for Input Mapping
        if (CheckButtonCombo(OC::CONTROL_BUTTON_B | OC::CONTROL_BUTTON_Y)) {
            config_page = INPUT_SETTINGS;
            config_cursor = TRIGMAP1;
            return true;
        }

        // cancel clock view
        if (clock_overlay) {
          clock_overlay = false;
          return true;
        }

        // cancel preset select or config screens
        if (config_page || preset_cursor) {
          preset_cursor = 0;
          config_page = HIDE_CONFIG;
          HS::popup_tick = 0;
          return true;
        }

        return false;
    }

    FLASHMEM void DelegateEncoderMovement(const UI::Event &event) {
        const int increment = event.value;
        int h = (event.control == OC::CONTROL_ENCODER_L) ? LEFT_HEMISPHERE : RIGHT_HEMISPHERE;
        HEM_SIDE slot = HEM_SIDE(view_slot[h]*2 + h);
        if (HS::q_edit) {
          HS::QEditEncoderMove(h, increment);
          return;
        }
        if (HS::midi_edit) {
          HS::MEditEncoderMove(h, increment);
          return;
        }

        if (clock_overlay) {
          if (h == LEFT_HEMISPHERE)
            ClockSetup_instance.OnLeftEncoderMove(increment);
          else
            ClockSetup_instance.OnEncoderMove(increment);
          return;
        }

        if (config_page > HIDE_CONFIG || preset_cursor) {
            ConfigEncoderAction(h, increment);
            return;
        }
        if (view_state == AUDIO_SETUP) {
          audio_app.HandleEncoderEvent(event);
          return;
        }

        if (view_state == OVERVIEW) {
          // TODO:
          return;
        }

        if (view_state == APPLET_FULLSCREEN) {
          active_applet[zoom_slot]->OnEncoderMove(increment);
        } else if (view_state == APPLET_CONFIG) {
            if (isEditing) { // enc changes value
              switch (zoom_cursor)
              {
                case ZOOM_TRIG1:
                case ZOOM_TRIG2:
                {
                  const int chan = zoom_slot*2 + zoom_cursor - ZOOM_TRIG1;
                  if (h == LEFT_HEMISPHERE) {
                    clock_m.SetMultiply(clock_m.GetMultiply(chan) + increment, chan);
                  } else if (!EditSelectedInputMap(increment))
                    HS::trigmap[chan].ChangeSource(increment);
                  break;
                }
                case ZOOM_CV1:
                case ZOOM_CV2:
                  if (!EditSelectedInputMap(increment))
                    HS::cvmap[zoom_slot*2 + zoom_cursor - ZOOM_CV1].ChangeSource(increment);
                  break;
                case ZOOM_OUT1:
                case ZOOM_OUT2:
                  if (h == LEFT_HEMISPHERE)
                    HS::frame.NudgeAtten(zoom_slot*2 + zoom_cursor - ZOOM_OUT1, increment);
                  else
                    HS::frame.NudgeSlew(zoom_slot*2 + zoom_cursor - ZOOM_OUT1, increment);
                  break;
                default:
                  isEditing = false;
                  break;
              }
            } else { // enc moves cursor
              zoom_cursor = constrain(zoom_cursor + increment, 0, ZOOM_COUNT - 1);
              ResetCursor();
            }
        } else if (event.mask & (OC::CONTROL_BUTTON_X | OC::CONTROL_BUTTON_Y)) {
            // hold down X or Y to pick another applet with encoder
            OpenAppletSwitcher(slot, increment);
            OC::ui.SetButtonIgnoreMask(event.mask);
        } else {
            active_applet[slot]->OnEncoderMove(increment);
        }
    }

    void SetConfigPageFromCursor() {
      if (config_cursor <= RANDOMIZE_PRESET) config_page = LOADSAVE_POPUP;
      else if (config_cursor < TRIGMAP1) config_page = CONFIG_SETTINGS;
      else if (config_cursor < QUANT1) config_page = INPUT_SETTINGS;
      else if (config_cursor < MIDIMAP1) config_page = QUANTIZER_SETTINGS;
      else if (config_cursor < MIDI_THRU_SERIAL) config_page = MIDI_MAPS_PAGE;
      else if (config_cursor < SHOWHIDELIST) config_page = MIDI_ROUTING_PAGE;
      else config_page = LAST_PAGE;
    }
    void ToggleConfigMenu() {
      if (config_page) {
        config_page = HIDE_CONFIG;
      } else {
        SetConfigPageFromCursor();
      }
    }
    void ShowPresetSelector() {
      if (view_state == AUDIO_SETUP) OpenLoadList(PRESET_AUDIO, audio_preset_id);
      else OpenLoadList(PRESET_CV, preset_id); // the audio goes on
    }

    // this toggles the view on a given side
    void SwapViewSlot(int h) {
      // h should be 0 or 1 (left or right)
      //h %= 2;

      view_slot[h] = 1 - view_slot[h];

      // also switch fullscreen to corresponding side/slot
      zoom_slot = HEM_SIDE(view_slot[h]*2 + h);
    }

    bool SlotIsVisible(HEM_SIDE h) {
      if (view_state == APPLET_FULLSCREEN)
        return zoom_slot == h;

      return (view_slot[h % 2] == h / 2);
    }
    // this brings a specific applet into view on the appropriate side
    void SwitchToSlot(HEM_SIDE h) {
      view_slot[h % 2] = h / 2;
      zoom_slot = h;
    }

    void ExitFullScreen() {
      view_state = APPLETS;
      isEditing = false;
      ClearEditInputMap();
    }
    void SetFullScreen(HEM_SIDE hemisphere) {
      SwitchToSlot(hemisphere);
      view_state = APPLET_FULLSCREEN;
      isEditing = false;
      ClearEditInputMap();
    }
    void SetAppletConfig(HEM_SIDE hemisphere) {
      SwitchToSlot(hemisphere);
      view_state = APPLET_CONFIG;
      isEditing = false;
      ClearEditInputMap();
    }

protected:
    bool CheckButtonCombo(uint16_t combo) {
        return mask == combo && mask != last_mask;
    }

private:
    char bank_filename[16] = "BANK_000.DAT";
    uint8_t bank_num = 0;
    int queued_preset = -1;
    int queued_audio = -1;
    int queued_midi_learn = -1;
    // Presets may load in the interrupt, the controls follow in the main loop
    volatile int load_midi_learn = -1;
    int loaded_bank = -1;
    uint8_t jump_loads_ = JUMP_CV; // times AUDIO_MAGIC_OFFSET, as for QueuePresetLoad()
    int home_bank = -1; // where the running setup was loaded from or saved to; -1 = deleted there
    // the running setup is in no preset of this bank: no auto-save
    bool detached() const { return home_bank != loaded_bank; }
    int preset_cursor = 0;
    int copy_src = -1;
    HemisphereApplet *active_applet[4]; // Pointers to actual applets
    int active_applet_index[4]; // Indexes to applets
                      // Left side: 0,2
                      // Right side: 1,3
    uint64_t clock_data, global_data, applet_data[4]; // cache of applet data
    bool view_slot[2] = {0, 0}; // Two applets on each side, only one visible at a time
    int config_cursor = LOAD_PRESET;

    HEM_SIDE zoom_slot; // Which of the hemispheres (if any) is in fullscreen/help mode
    int zoom_cursor; // QuadZoomCursor
    uint32_t click_tick; // Measure time between clicks for double-click
    int first_click; // The first button pushed of a double-click set, to see if the same one is pressed

    // Button combos can cause multiple triggers if the buttons are pressed
    // close enough together. Each press will have its own event with both
    // button marked in the mask. So, we track mask history to ensure button
    // state has actually changed between events to register a combo.
    uint16_t mask = 0;
    uint16_t last_mask = 0;

    // State machine
    enum QuadrantsView {
      APPLETS,
      APPLET_FULLSCREEN,
      APPLET_CONFIG,
      OVERVIEW,
      //CONFIG_MENU,
      //PRESET_PICKER,
      //CLOCK_SETUP,
      AUDIO_SETUP,
    };
    QuadrantsView view_state = APPLETS;
    bool clock_overlay = false;

    enum QuadZoomCursor {
      ZOOM_RESET, ZOOM_COPY, ZOOM_PASTE,
      ZOOM_PICK_APPLET,
      ZOOM_TRIG1, ZOOM_TRIG2,
      ZOOM_CV1, ZOOM_CV2,
      ZOOM_OUT1, ZOOM_OUT2,

      ZOOM_COUNT
    };

    enum QuadrantsConfigPage {
      HIDE_CONFIG,
      LOADSAVE_POPUP,
      CONFIG_SETTINGS,
      INPUT_SETTINGS,
      QUANTIZER_SETTINGS,
      MIDI_MAPS_PAGE,
      MIDI_ROUTING_PAGE,
      SHOWHIDE_APPLETS,

      LAST_PAGE = SHOWHIDE_APPLETS
    };
    int config_page = HIDE_CONFIG;

    enum QuadrantsConfigCursor {
        DELETE_PRESET,
        LOAD_PRESET, SAVE_PRESET,
        AUTO_SAVE,
        RANDOMIZE_PRESET, // past this point goes full screen

        // General Settings
        TRIG_LENGTH,
        SCREENSAVER_MODE,
        CURSOR_MODE,
        PRESET_JUMP_TRIG,
        MIDI_BEND_RANGE,
        MIDI_PC_CHANNEL,
        AUTO_MIDI,
        MIDI_POLY_MODE,

        // Input Remapping
        TRIGMAP1, TRIGMAP2, TRIGMAP3, TRIGMAP4,
        CVMAP1, CVMAP2, CVMAP3, CVMAP4,
        TRIGMAP5, TRIGMAP6, TRIGMAP7, TRIGMAP8,
        CVMAP5, CVMAP6, CVMAP7, CVMAP8,

        // Global Quantizers: 4x(Scale, Root, Octave, Mask?)
        QUANT1, QUANT2, QUANT3, QUANT4,
        QUANT5, QUANT6, QUANT7, QUANT8,

        // MIDI Mappings
        MIDIMAP1, MIDIMAP2, MIDIMAP3, MIDIMAP4,
        MIDIMAP5, MIDIMAP6, MIDIMAP7, MIDIMAP8,
        MIDIMAP9, MIDIMAP10, MIDIMAP11, MIDIMAP12,
        MIDIMAP13, MIDIMAP14, MIDIMAP15, MIDIMAP16,
        MIDIMAP17, MIDIMAP18, MIDIMAP19, MIDIMAP20,
        MIDIMAP21, MIDIMAP22, MIDIMAP23, MIDIMAP24,
        MIDIMAP25, MIDIMAP26, MIDIMAP27, MIDIMAP28,
        MIDIMAP29, MIDIMAP30, MIDIMAP31, MIDIMAP32,

        // MIDI Routing
        MIDI_THRU_SERIAL,  MIDI_THRU_USBDEV,  MIDI_THRU_USBHOST1,  MIDI_THRU_USBHOST2,
        MIDI_CLKRX_SERIAL, MIDI_CLKRX_USBDEV, MIDI_CLKRX_USBHOST1, MIDI_CLKRX_USBHOST2,
        MIDI_CLKTX_SERIAL, MIDI_CLKTX_USBDEV, MIDI_CLKTX_USBHOST1, MIDI_CLKTX_USBHOST2,
        MIDI_MSGRX_SERIAL, MIDI_MSGRX_USBDEV, MIDI_MSGRX_USBHOST1, MIDI_MSGRX_USBHOST2,
        MIDI_MSGTX_SERIAL, MIDI_MSGTX_USBDEV, MIDI_MSGTX_USBHOST1, MIDI_MSGTX_USBHOST2,

        // Applet visibility (dummy position)
        SHOWHIDELIST,

        MAX_CURSOR = MIDI_MSGTX_USBHOST2
    };

    FLASHMEM void Randomizer(bool audio = false) {
      static uint8_t cycle = 0;

      if (audio) audio_app.ReInit();

      switch (cycle) {
        case 0:
          // randomize all applets
          for (int ch = 0; ch < APPLET_SLOTS; ++ch) {
            size_t index = random(HEMISPHERE_AVAILABLE_APPLETS);
            SetApplet(HEM_SIDE(ch), index);
#ifdef PEWPEWPEW
            // load random data !!!
            // this will expose critical bugs in data validation ;)
            HS::get_applet(index, ch)->OnDataReceive(uint64_t(random()) << 32 | (uint64_t)random());
#endif
          }
          PokePopup(HS::MESSAGE_POPUP, "Reset/Random");
          break;
        case 3:
          // oops all LFOs
          SetApplet(HEM_SIDE(0), HS::get_applet_index_by_id(7)); // Ebb&LFO
          SetApplet(HEM_SIDE(1), HS::get_applet_index_by_id(89)); // Relabi
          SetApplet(HEM_SIDE(2), HS::get_applet_index_by_id(49)); // VectorLFO
          SetApplet(HEM_SIDE(3), HS::get_applet_index_by_id(49)); // VectorLFO
          PokePopup(HS::MESSAGE_POPUP, "LFOs!");
          break;
        case 2:
          // oops all envelopes
          SetApplet(HEM_SIDE(0), HS::get_applet_index_by_id(8)); // ADSR
          SetApplet(HEM_SIDE(1), HS::get_applet_index_by_id(52)); // VectorEG
          SetApplet(HEM_SIDE(2), HS::get_applet_index_by_id(8)); // ADSR
          SetApplet(HEM_SIDE(3), HS::get_applet_index_by_id(52)); // VectorEG
          PokePopup(HS::MESSAGE_POPUP, "Envelopes!");
          break;
        case 1:
          // oops all quantizers
          SetApplet(HEM_SIDE(0), HS::get_applet_index_by_id(9)); // DualQuant
          SetApplet(HEM_SIDE(1), HS::get_applet_index_by_id(9)); // DualQuant
          SetApplet(HEM_SIDE(2), HS::get_applet_index_by_id(46)); // Squanch
          SetApplet(HEM_SIDE(3), HS::get_applet_index_by_id(46)); // Squanch
          PokePopup(HS::MESSAGE_POPUP, "Quantizers!");
          break;
        case 4:
          // oops all sequencers
          SetApplet(HEM_SIDE(0), HS::get_applet_index_by_id(14)); // SeqX
          SetApplet(HEM_SIDE(1), HS::get_applet_index_by_id(60)); // TB-3PO
          SetApplet(HEM_SIDE(2), HS::get_applet_index_by_id(58)); // Shredder
          SetApplet(HEM_SIDE(3), HS::get_applet_index_by_id(18)); // TwoRings
          PokePopup(HS::MESSAGE_POPUP, "Sequencers!");
          break;
        case 5:
          // oops all clocks
          SetApplet(HEM_SIDE(0), HS::get_applet_index_by_id(6)); // ClockDiv
          SetApplet(HEM_SIDE(1), HS::get_applet_index_by_id(50)); // Metronome
          SetApplet(HEM_SIDE(2), HS::get_applet_index_by_id(72)); // PolyDiv
          SetApplet(HEM_SIDE(3), HS::get_applet_index_by_id(15)); // EuclidX
          PokePopup(HS::MESSAGE_POPUP, "Clocks!");
          break;
      }

      ++cycle %= 6;
    }

    FLASHMEM void ConfigEncoderAction(int h, int dir) {
        if (!isEditing && !preset_cursor) {
          if (h == 0) { // change pages
            config_page += dir;
            config_page = constrain(config_page, LOADSAVE_POPUP, LAST_PAGE);

            const int cursorpos[] = { 0, LOAD_PRESET, TRIG_LENGTH, TRIGMAP1, QUANT1, MIDIMAP1, MIDI_THRU_SERIAL, SHOWHIDELIST };
            config_cursor = cursorpos[config_page];
          } else if (config_page == SHOWHIDE_APPLETS) {
            showhide_cursor.Scroll(dir);
          } else { // move cursor
            config_cursor = constrain(config_cursor + dir, LOAD_PRESET, MAX_CURSOR);

            SetConfigPageFromCursor();
          }
          ResetCursor();
          if (config_cursor > RANDOMIZE_PRESET) HS::popup_tick = 0;
          return;
        }

        if (preset_cursor && isEditing) {
          // bank select
          bank_num = constrain(bank_num + dir, 0, 99);
          return;
        }

        switch (config_cursor) {
        case TRIGMAP1:
        case TRIGMAP2:
        case TRIGMAP3:
        case TRIGMAP4:
            if (!EditSelectedInputMap(dir))
              HS::trigmap[config_cursor-TRIGMAP1].ChangeSource(dir);
            break;
        case CVMAP1:
        case CVMAP2:
        case CVMAP3:
        case CVMAP4:
            if (!EditSelectedInputMap(dir))
              HS::cvmap[config_cursor-CVMAP1].ChangeSource(dir);
            break;
        case TRIGMAP5:
        case TRIGMAP6:
        case TRIGMAP7:
        case TRIGMAP8:
            if (!EditSelectedInputMap(dir))
              HS::trigmap[config_cursor-TRIGMAP5 + 4].ChangeSource(dir);
            break;
        case CVMAP5:
        case CVMAP6:
        case CVMAP7:
        case CVMAP8:
            if (!EditSelectedInputMap(dir))
              HS::cvmap[config_cursor-CVMAP5 + 4].ChangeSource(dir);
            break;

        case TRIG_LENGTH:
            HS::trig_length = (uint32_t) constrain( int(HS::trig_length + dir), 1, 127);
            break;
        case PRESET_JUMP_TRIG:
            if (!EditSelectedInputMap(dir))
              jump_trig_.ChangeSource(dir);
            break;
        case MIDI_BEND_RANGE:
            HS::frame.MIDIState.bend_range =
              constrain(HS::frame.MIDIState.bend_range + dir, 0, 36);
            break;
        case MIDI_PC_CHANNEL:
            HS::frame.MIDIState.pc_channel =
              constrain(HS::frame.MIDIState.pc_channel + dir, 0, 17);
            break;
        case MIDI_POLY_MODE:
            HS::frame.MIDIState.poly_mode =
              constrain(HS::frame.MIDIState.poly_mode + dir, 0, HS::MIDIPolyMode::POLY_LAST);
            break;
        case SCREENSAVER_MODE:
            HS::screensaver_mode = constrain(HS::screensaver_mode + dir, 0, SCREENSAVER_MODE_COUNT - 1);
            break;

        case DELETE_PRESET:
        case LOAD_PRESET:
        case SAVE_PRESET:
            if (h == 0) {
              config_cursor = constrain(config_cursor + dir, DELETE_PRESET, SAVE_PRESET);
            } else {
              preset_cursor = constrain(preset_cursor + dir, 1, QUAD_PRESET_COUNT);
            }
            break;
        }
    }
    FLASHMEM void ConfigButtonPush(int h) {
      static uint8_t old_bank_num = 0xff;
        if (preset_cursor) {
            // left enc toggles bank select
            if (0 == h || isEditing) {
              isEditing = !isEditing;
              if (!isEditing) {
                if (old_bank_num != bank_num) SetBank(bank_num);
              } else
                old_bank_num = bank_num;

              return;
            }

            // Save or Load on button push
            switch (config_cursor) {
              case DELETE_PRESET:
                DeletePreset(preset_cursor - 1);
                return; // don't close menu
                break;
              case SAVE_PRESET:
                StoreToPreset(preset_cursor - 1);
                break;
              case LOAD_PRESET:
                QueuePresetLoad(preset_cursor - 1 + (view_state==AUDIO_SETUP)*AUDIO_MAGIC_OFFSET);
                break;
            }

            preset_cursor = 0; // deactivate preset selection
            config_page = HIDE_CONFIG;
            view_state = APPLETS;
            isEditing = false;
            return;
        }

        if (config_page == MIDI_ROUTING_PAGE) {
          ToggleMidiRouting(config_cursor - MIDI_THRU_SERIAL);
          return;
        }

        switch (config_cursor) {
          case RANDOMIZE_PRESET:
            // reset input mappings to defaults
            HS::Init();
            Randomizer(true);
            jump_trig_.Clear();
            config_page = HIDE_CONFIG;
            break;

          case DELETE_PRESET:
          case SAVE_PRESET:
          case LOAD_PRESET:
            preset_cursor = (view_state == AUDIO_SETUP ? audio_preset_id : preset_id) + 1;
            break;

          case AUTO_SAVE:
            HS::auto_save_enabled = !HS::auto_save_enabled;
            break;

          case QUANT1:
          case QUANT2:
          case QUANT3:
          case QUANT4:
          case QUANT5:
          case QUANT6:
          case QUANT7:
          case QUANT8:
            HS::QuantizerEdit(config_cursor - QUANT1);
            break;

          case CVMAP1:
          case CVMAP2:
          case CVMAP3:
          case CVMAP4:
          case CVMAP5:
          case CVMAP6:
          case CVMAP7:
          case CVMAP8:
            if (CheckEditInputMapPress(
                  config_cursor,
                  IndexedInput(CVMAP1, cvmap[0]),
                  IndexedInput(CVMAP2, cvmap[1]),
                  IndexedInput(CVMAP3, cvmap[2]),
                  IndexedInput(CVMAP4, cvmap[3]),
                  IndexedInput(CVMAP5, cvmap[4]),
                  IndexedInput(CVMAP6, cvmap[5]),
                  IndexedInput(CVMAP7, cvmap[6]),
                  IndexedInput(CVMAP8, cvmap[7])
                ))
              break;
          case TRIGMAP1:
          case TRIGMAP2:
          case TRIGMAP3:
          case TRIGMAP4:
          case TRIGMAP5:
          case TRIGMAP6:
          case TRIGMAP7:
          case TRIGMAP8:
            if (CheckEditInputMapPress(
                  config_cursor,
                  IndexedInput(TRIGMAP1, trigmap[0]),
                  IndexedInput(TRIGMAP2, trigmap[1]),
                  IndexedInput(TRIGMAP3, trigmap[2]),
                  IndexedInput(TRIGMAP4, trigmap[3]),
                  IndexedInput(TRIGMAP5, trigmap[4]),
                  IndexedInput(TRIGMAP6, trigmap[5]),
                  IndexedInput(TRIGMAP7, trigmap[6]),
                  IndexedInput(TRIGMAP8, trigmap[7])
                ))
              break;
          case TRIG_LENGTH:
          case MIDI_BEND_RANGE:
          case MIDI_PC_CHANNEL:
          case MIDI_POLY_MODE:
          case SCREENSAVER_MODE:
            isEditing = !isEditing;
            break;

          case PRESET_JUMP_TRIG:
            if (!CheckEditInputMapPress(
                  config_cursor, IndexedInput(PRESET_JUMP_TRIG, jump_trig_)
                ))
              isEditing ^= 1;
            break;

          case CURSOR_MODE:
            HS::cursor_wrap = !HS::cursor_wrap;
            break;

          case AUTO_MIDI:
            HS::frame.autoMIDIOut = !HS::frame.autoMIDIOut;
            break;

          case SHOWHIDELIST:
            if (h == 0) // left encoder inverts selection
            {
              HS::hidden_applets[0] = ~HS::hidden_applets[0];
              HS::hidden_applets[1] = ~HS::hidden_applets[1];
            } else // right encoder toggles current
              HS::showhide_applet(showhide_cursor.cursor_pos());
            break;
          default: {
            // I'm not going to paste 32 different MIDI cursor positions so it's just the default :P
            int midx = constrain(config_cursor - MIDIMAP1, 0, 31);
            HS::MidiMapEdit(midx);
            break;
          }
        }
    }

    FLASHMEM void DrawInputMappings() const {
        gfxHeader("<  Input Mapping    >");
        gfxIcon(25, 13, TR_ICON); gfxIcon(89, 13, TR_ICON);
        gfxIcon(25, 26, CV_ICON); gfxIcon(89, 26, CV_ICON);
        gfxIcon(25, 39, TR_ICON); gfxIcon(89, 39, TR_ICON);
        gfxIcon(25, 52, CV_ICON); gfxIcon(89, 52, CV_ICON);

        for (int ch=0; ch<4; ++ch) {
          // Physical trigger input mappings
          // Physical CV input mappings
          // Top 2 applets
          gfxPrint(4 + ch*32, 15, HS::trigmap[ch].InputName() );
          gfxPrint(4 + ch*32, 28, HS::cvmap[ch].InputName() );

          // Bottom 2 applets
          gfxPrint(4 + ch*32, 41, HS::trigmap[ch + 4].InputName() );
          gfxPrint(4 + ch*32, 54, HS::cvmap[ch + 4].InputName() );
        }

        gfxDottedLine(63, 11, 63, 63); // vert
        gfxDottedLine(0, 38, 127, 38); // horiz

        // Cursor location is within a 4x4 grid
        const int cur_x = (config_cursor-TRIGMAP1) % 4;
        const int cur_y = (config_cursor-TRIGMAP1) / 4;

        gfxCursor(4 + 32*cur_x, 23 + 13*cur_y, 19);

        gfxDisplayInputMapEditor();
    }
    FLASHMEM void DrawQuantizerConfig() const {
        gfxHeader("<  Quantizer Setup  >");

        for (int ch=0; ch<4; ++ch) {
          const int x = 8 + ch*32;

          // 1-4 on top
          gfxPrint(x, 15, "Q");
          gfxPrint(ch + 1);
          gfxLine(x, 23, x + 14, 23);
          gfxLine(x + 14, 13, x + 14, 23);

          const bool upper = config_cursor < QUANT5;
          const int ch_view = upper ? ch : ch + 4;
          auto &q = q_engine[ch_view];

          gfxIcon(x + 3, upper? 25 : 45, upper? UP_BTN_ICON : DOWN_BTN_ICON);

          // Scale
          gfxPrint(x - 3, 30, OC::scale_names_short[ q.scale ]);

          // Root Note + Octave
          gfxPrint(x - 3, 40, OC::Strings::note_names[ q.root_note ]);
          if (q.octave >= 0) gfxPrint("+");
          gfxPrint(q.octave);

          // 5-8 on bottom
          gfxPrint(x, 55, "Q");
          gfxPrint(ch + 5);
          gfxLine(x, 53, x + 14, 53);
          gfxLine(x + 14, 53, x + 14, 63);
        }

        switch (config_cursor) {
        case QUANT1:
        case QUANT2:
        case QUANT3:
        case QUANT4:
          gfxIcon( 32*(config_cursor-QUANT1), 15, RIGHT_ICON);
          break;
        case QUANT5:
        case QUANT6:
        case QUANT7:
        case QUANT8:
          gfxIcon( 32*(config_cursor-QUANT5), 55, RIGHT_ICON);
          break;
        }
    }

    FLASHMEM void DrawConfigMenu() const {
        // --- Config Selection
        gfxHeader("< General Settings  >");
        const int NUM_ROWS = TRIGMAP1 - TRIG_LENGTH; // lol weird
        const int SHOW_ROWS = 6; // originally 5
        const int ROW_HEIGHT = 8; // originally 10

        int scroll_top = config_cursor - TRIG_LENGTH - 2;
        CONSTRAIN(scroll_top, 0, NUM_ROWS - SHOW_ROWS);

        // Draw 6 visible rows from scroll_top (scroll_top is a row index)
        for (int i = 0; i < SHOW_ROWS; ++i) {
            int row = scroll_top + i;
            if (row >= NUM_ROWS) break;
            HS::DrawConfigRow(
              row,
              15 + i * ROW_HEIGHT,
              (config_cursor - TRIG_LENGTH) == row,
              EditMode()
            );
        }

        // Scroll arrows
        if (scroll_top > 0)
            gfxIcon(121, 14, UP_ICON);
        if (scroll_top + SHOW_ROWS < NUM_ROWS)
            gfxIcon(121, 56, DOWN_ICON);

        gfxDisplayInputMapEditor();
    }

    // Applet library part -> applet position 0..3 (A B X Y), or -1
    static int LibraryPosition(PresetPart part) {
      return (part >= PRESET_APPLET_A && part <= PRESET_APPLET_Y) ? part - PRESET_APPLET_A : -1;
    }
    // --- Blobs: data some applets keep apart from their 64 bits (SetData), e.g.
    // the steps of a sequence. Bases are the upper 8 bits of the key: preset, slot.
    // Of the 8 positions, applets use 0-3, the library 4 and audio 6-7. In 5:
    static constexpr uint16_t BLOBS_SCRATCH = (31 << 11) | (GLOBAL_CURSOR_EXTRA << 8); // erased after use
    static constexpr uint16_t PresetBlobs(int preset, int pos) { return uint16_t(preset << 11) | (pos << 8); }
    static bool IsLive(int index) { return HS::appletIds[index] == FROGSEQ_ID; }
    static void LoadLiveBlobs(int pos, uint16_t from);
    static void StoreLiveBlobs(int pos, uint16_t to);
    static constexpr uint16_t LibraryBlobs(int slot) { return PresetBlobs(slot, 4); } // the presets use 0-3
    static constexpr int FROGSEQ_ID = 95;

    static void EraseBlobs(uint16_t base);
    uint64_t StoreApplet(int pos, uint16_t to);
    void RecallApplet(int pos, uint64_t data, uint16_t from);
    bool AppletRunning(int applet_id) const;
    int PreviewPosition(int index, int wanted) const;

    bool isValidPreset(int id) const {
      uint64_t data;
      return PhzConfig::getValue(id << 11 | APPLET_METADATA_KEY, data);
    }
    const uint8_t* GetAppletIcon(int id, size_t h) const {
      uint64_t data = 0;
      PhzConfig::getValue(id << 11 | APPLET_METADATA_KEY, data);
      int idx = HS::get_applet_index_by_id( Unpack(data, PackLocation{h*8, 8}) );
      return HS::get_applet_icon(idx);
    }
    const char* GetAppletName(int id, size_t h) const {
      uint64_t data = 0;
      PhzConfig::getValue(id << 11 | APPLET_METADATA_KEY, data);
      int idx = HS::get_applet_index_by_id( Unpack(data, PackLocation{h*8, 8}) );
      return HS::get_applet_name(idx);
    }
    FLASHMEM void DrawPresetSelector() const {
        const char * const hdrtxt[] = { "DEL!", "Load", "Save", "???" };
        gfxHeader(hdrtxt[config_cursor]);
        if (config_cursor == 1)
          gfxPrint(30, 1, view_state == AUDIO_SETUP ? "Audio:" : "CV:");
        else
          gfxPrint(30, 1, "Preset:");
        gfxPrint(78, 1, "Bank# ");
        gfxPrint(bank_num);
        if (!SDcard_Ready) gfxInvert(78, 0, 30, 9);

        // bank select cursor
        if (isEditing) {
          gfxIcon(114, 11, UP_ICON);
          return;
        }

        // Draw preset list
        gfxDottedLine(16, 11, 16, 63);
        int y = 5 + constrain(preset_cursor,1,5)*10;
        gfxIcon(0, y, RIGHT_ICON);
        const int top = constrain(preset_cursor - 4, 1, QUAD_PRESET_COUNT) - 1;
        y = 15;
        for (int i = top; i < QUAD_PRESET_COUNT && i < top + 5; ++i)
        {
            if (i == preset_id)
              gfxIcon(8, y, ZAP_ICON);
            else
              gfxPrint(8, y, OC::Strings::capital_letters[i]);

            if (!isValidPreset(i))
                gfxPrint(18, y, "(empty)");
            else {
                gfxIcon(18, y, GetAppletIcon(i, LEFT_HEMISPHERE));
                gfxPrint(26, y, GetAppletName(i, LEFT_HEMISPHERE));
                gfxPrint(", ");
                gfxPrint(GetAppletName(i, RIGHT_HEMISPHERE));
                gfxIcon(120, y, GetAppletIcon(i, RIGHT_HEMISPHERE), true);
            }

            y += 10;
        }
    }
};

////////////////////////////////////////////////////////////////////////////////
//// Save/Load menu (long-press Z)
////////////////////////////////////////////////////////////////////////////////
static_assert(OC::AppBase::kPresetSlots == QUAD_PRESET_COUNT, "Save/Load menu shows one line per preset");
static_assert(AppQuadrants::LIBRARY_OUTPUTS_KEY < 0x800, "library keys must stay in the 11 bits of a slot");
static_assert(AppQuadrants::LIBRARY_APPLET_KEY > 0x5FF, "library keys must stay above the audio sections 1-5");
static_assert(AppQuadrants::LIBRARY_OUTPUTS_KEY < decltype(audio_app)::CHAIN_FLAGS, "applet library and audio chain library overlap");

FLASHMEM
void AppQuadrants::EraseBlobs(uint16_t base) {
  for (int k = 0; k < 256; ++k) PhzConfig::deleteData(base | k);
}
// Between a running applet and a preset or library slot
FLASHMEM
void AppQuadrants::LoadLiveBlobs(int pos, uint16_t from) {
  HemisphereApplet::live_has[pos] = 0;
  for (int k = 0; k < HemisphereApplet::LIVE_KEYS; ++k)
    if (PhzConfig::getData(from | k, HemisphereApplet::live_data[pos][k]))
      HemisphereApplet::live_has[pos] |= 1u << k;
}
FLASHMEM
void AppQuadrants::StoreLiveBlobs(int pos, uint16_t to) {
  EraseBlobs(to);
  for (int k = 0; k < HemisphereApplet::LIVE_KEYS; ++k)
    if ((HemisphereApplet::live_has[pos] >> k) & 1)
      PhzConfig::setData(to | k, HemisphereApplet::live_data[pos][k]);
}

// Sends the blobs of all applets to one place while it exists. The applets stand
// still meanwhile (well under a millisecond), so that no other one uses it too.
struct BlobRedirect {
  const bool isr = OC::CORE::app_isr_enabled;
  explicit BlobRedirect(int32_t base) { // -1 = they stay where they are
    OC::CORE::app_isr_enabled = false;
    HemisphereApplet::data_base = base;
  }
  ~BlobRedirect() {
    HemisphereApplet::data_base = -1;
    OC::CORE::app_isr_enabled = isr;
  }
};

// The settings of a running applet, with its blobs stored at `to`
FLASHMEM
uint64_t AppQuadrants::StoreApplet(int pos, uint16_t to) {
  const bool live = IsLive(active_applet_index[pos]);
  BlobRedirect redirect(live ? -1 : int32_t(to));
  if (!live) EraseBlobs(to);
  const uint64_t data = active_applet[pos]->OnDataRequest();
  if (live) StoreLiveBlobs(pos, to);
  return data;
}
// Hands settings to a running applet, with its blobs read from `from`
FLASHMEM
void AppQuadrants::RecallApplet(int pos, uint64_t data, uint16_t from) {
  const bool live = IsLive(active_applet_index[pos]);
  BlobRedirect redirect(live ? -1 : int32_t(from));
  if (live) LoadLiveBlobs(pos, from);
  active_applet[pos]->OnDataReceive(data);
}

FLASHMEM
bool AppQuadrants::AppletRunning(int applet_id) const {
  for (size_t h = 0; h < APPLET_SLOTS; ++h)
    if (int(HS::appletIds[active_applet_index[h]]) == applet_id) return true;
  return false;
}
// A position whose instance of this applet is not running, the wanted one if
// possible; -1 = the preview would disturb a running applet.
FLASHMEM
int AppQuadrants::PreviewPosition(int index, int wanted) const {
  const int id = HS::appletIds[index];
  switch (id) {
    case 39: return -1; // Tuner: starts the frequency measurement
    case 81: return -1; // MidiCapture: clears the held notes
    case 47: case 73: case 89: case 91: // ASR, MultiScale, Relabi, EnvSeq: all instances share data
      if (AppletRunning(id)) return -1;
      break;
    case 59: case 62: // ProbDiv and ProbMeloD: linked with each other
      if (AppletRunning(59) || AppletRunning(62)) return -1;
      break;
    default: break;
  }
  for (size_t i = 0; i < APPLET_SLOTS; ++i) {
    const int pos = (wanted + i) % APPLET_SLOTS;
    if (active_applet_index[pos] != index) return pos;
  }
  return -1;
}

FLASHMEM
const char *AppQuadrants::parameter_names(int place) const {
  if (place >= APPLET_SLOTS) {
    place -= APPLET_SLOTS;
    return AppletParams::find(AppletParams::audio_applets, audio_app.StageName(HEM_SIDE(place & 1), place / 2));
  }
  const int index = applet_in_slot(place);
  if (index < 0) return nullptr;
  return AppletParams::find(AppletParams::cv_applets, AppletParams::key_of(HS::appletIds[index]).text);
}

FLASHMEM
int AppQuadrants::library_applet(int slot) const {
  uint64_t id = 0;
  if (!PhzConfig::getValue((slot << 11) | LIBRARY_APPLET_KEY, id)) return -1;
  return HS::get_applet_index_by_id(id);
}

// Loads the settings into an instance that is not running, draws it once and
// puts everything back, before the running applets go on.
FLASHMEM
const uint8_t *AppQuadrants::RenderAppletPreview(int index, int position, int slot, char (*help)[22]) {
  static DMAMEM uint8_t image[weegfx::Graphics::kFrameSize];
  if (index < 0 || index >= HEMISPHERE_AVAILABLE_APPLETS) return nullptr;
  uint64_t settings = 0;
  if (slot >= 0) PhzConfig::getValue((slot << 11) | LIBRARY_DATA_KEY, settings);
  const int pos = PreviewPosition(index, position);
  if (pos < 0) return nullptr;
  const bool temporary = !HS::applet_exists(index, pos);
  HemisphereApplet *applet = HS::get_applet(index, HEM_SIDE(pos));
  if (!applet) return nullptr;

  {
    BlobRedirect redirect(BLOBS_SCRATCH);
    // starting or loading an applet may set its outputs and quantizers
    const int c = pos * 2;
    const auto out0 = HS::frame.outputs[c], out1 = HS::frame.outputs[c + 1];
    const HS::QuantEngineSettings quant[2] = { HS::q_engine[c], HS::q_engine[c + 1] };
    const int clock0 = HS::frame.clock_countdown[c], clock1 = HS::frame.clock_countdown[c + 1];
    auto &midi = HS::frame.MIDIState;
    const bool omni = midi.any_channel_omni;
    const int log_index = midi.log_index;
    int16_t midi_out[MIDIMAP_MAX];
    for (size_t i = 0; i < MIDIMAP_MAX; ++i) midi_out[i] = midi.mapping[i].output;
    const int lag0 = HS::frame.adc_lag_countdown[c], lag1 = HS::frame.adc_lag_countdown[c + 1];

    applet->BaseStart(HEM_SIDE(pos));
    const uint64_t before = applet->OnDataRequest(); // what it held, blobs go to the scratch area
    if (slot >= 0) {
      HemisphereApplet::data_base = LibraryBlobs(slot);
      applet->OnDataReceive(settings);
    }

    memset(image, 0, sizeof(image));
    const size_t screen = graphics.screen();
    graphics.Begin(image, weegfx::CLEAR_FRAME_DISABLE);
    graphics.setScreen(0);
    applet->BaseView();
    graphics.End();
    graphics.setScreen(screen);
    HS::copy_applet_help(applet, help);

    HemisphereApplet::data_base = BLOBS_SCRATCH;
    if (slot >= 0) applet->OnDataReceive(before);
    applet->Unload(); // as after swapping it out
    if (temporary) HS::free_applet(index, pos);

    midi.any_channel_omni = omni;
    midi.log_index = log_index;
    for (size_t i = 0; i < MIDIMAP_MAX; ++i) midi.mapping[i].output = midi_out[i];
    HS::frame.outputs[c] = out0; HS::frame.outputs[c + 1] = out1;
    ForEachChannel(ch) {
      auto &q = HS::q_engine[c + ch];
      const auto &old = quant[ch];
      const bool changed = q.scale != old.scale || q.mask != old.mask;
      static_cast<HS::QuantEngineSettings &>(q) = old;
      if (changed) q.Reconfig();
    }
    HS::frame.clock_countdown[c] = clock0; HS::frame.clock_countdown[c + 1] = clock1;
    HS::frame.adc_lag_countdown[c] = lag0; HS::frame.adc_lag_countdown[c + 1] = lag1;
  }
  EraseBlobs(BLOBS_SCRATCH);
  return image + (pos & 1) * 64;
}

// The whole preset: applets, clock, mappings and audio. The libraries stay.
FLASHMEM
bool AppQuadrants::DeletePresetSlot(int slot) {
  if (slot < 0 || slot >= QUAD_PRESET_COUNT) return false;
  DeletePreset(slot);
  audio_app.DeletePreset(slot);
  for (size_t h = 0; h < APPLET_SLOTS; ++h) EraseBlobs(PresetBlobs(slot, h));
  return SDcard_Ready ? PhzConfig::save_config(bank_filename, SD)
                      : PhzConfig::save_config(bank_filename);
}

// Applet library entry: which applet, its settings, and its two output channels
FLASHMEM
void AppQuadrants::DrawPresetLine(PresetPart part, int slot, int x, int y) const {
  const int pos = LibraryPosition(part);
  if (pos < 0) return;
  uint64_t id = 0;
  PhzConfig::getValue(slot << 11 | LIBRARY_APPLET_KEY, id);
  const int index = HS::get_applet_index_by_id(id);
  // lightning = the same applet as now at this position: loading keeps it, changes only its settings
  if (index == active_applet_index[pos]) gfxIcon(x, y, ZAP_ICON);
  gfxPrint(x + 10, y, HS::get_applet_name(index));
}

FLASHMEM
int AppQuadrants::copy_items(CopyKind kind) const {
  return kind == COPY_APPLETS ? int(APPLET_SLOTS) : int(audio_app.NumSlots() * 2);
}
FLASHMEM
bool AppQuadrants::copy_item_valid(CopyKind kind, int item) const {
  return kind == COPY_APPLETS || !(item & 1) || !audio_app.StageIsStereo(item / 2);
}
FLASHMEM
bool AppQuadrants::copy_compatible(CopyKind kind, int from, int to) const {
  return kind == COPY_APPLETS || audio_app.StageIsStereo(from / 2) == audio_app.StageIsStereo(to / 2);
}

// in flash: Teensy 4 would copy const data into RAM1
static const char copy_positions[4][2] PROGMEM = { "A", "B", "X", "Y" };
static const char copy_stages[10][3] PROGMEM = { "L1", "R1", "L2", "R2", "L3", "R3", "L4", "R4", "L5", "R5" };
static const char copy_stereo_stages[5][4] PROGMEM = { "St1", "St2", "St3", "St4", "St5" };
static_assert(sizeof(copy_stages) / sizeof(copy_stages[0]) == 2 * decltype(audio_app)::NumSlots(), "two items per audio stage");

FLASHMEM
const char *AppQuadrants::copy_item_name(CopyKind kind, int item) const {
  if (kind == COPY_APPLETS) return copy_positions[constrain(item, 0, 3)];
  item = constrain(item, 0, 9);
  return audio_app.StageIsStereo(item / 2) ? copy_stereo_stages[item / 2] : copy_stages[item];
}

FLASHMEM
void AppQuadrants::DrawCopyPanel(CopyKind kind, int cursor, int source) const {
  if (kind == COPY_APPLETS) {
    // like the slot list: the cursor's letter is white. Picking the source:
    // column on the left; picking the target: on the right, the source framed.
    const bool target = source >= 0;
    for (int h = 0; h < int(APPLET_SLOTS); ++h) {
      const int y = 12 + h * 10;
      gfxPrint(target ? 117 : 5, y + 1, copy_item_name(kind, h));
      gfxPrint(target ? 3 : 20, y + 1, HS::get_applet_name(active_applet_index[h]));
      if (h == cursor) graphics.invertRect(target ? 112 : 0, y, 16, 10);
      if (h == source) graphics.drawFrame(0, y, 108, 10);
    }
    graphics.drawVLine(target ? 110 : 17, 12, 39);
    return;
  }
  // audio: 5 stages, L and R side by side; a stereo stage spans both
  char name[17];
  for (int s = 0; s < int(audio_app.NumSlots()); ++s) {
    const int y = 12 + s * 8;
    const bool stereo = audio_app.StageIsStereo(s);
    for (int side = 0; side < (stereo ? 1 : 2); ++side) {
      const int item = s * 2 + side;
      const int x = side * 64;
      const int w = stereo ? 128 : 64;
      strncpy(name, audio_app.StageName(HEM_SIDE(side), s), stereo ? 16 : 10);
      name[stereo ? 16 : 10] = 0;
      gfxPrint(x + (w - int(strlen(name)) * 6) / 2, y, name);
      if (item == cursor) gfxInvert(x, y - 1, w, 9);
      if (item == source) graphics.drawFrame(x, y - 1, w, 9);
    }
    if (!stereo) gfxDottedLine(63, y - 1, 63, y + 7, 2); // between L and R
  }
}

FLASHMEM
void AppQuadrants::DrawCopyOptions(CopyKind kind, int cursor) const {
  if (kind != COPY_APPLETS) return;
  gfxPrint(2, 12, "Settings only");
  gfxPrint(2, 22, "With routing");
  graphics.invertRect(0, 11 + cursor * 10, 128, 10);
  gfxPrint(2, 34, "Routing: inputs,");
  gfxPrint(2, 43, "clock multiplier");
}

FLASHMEM
bool AppQuadrants::CopyItem(CopyKind kind, int from, int to, int option) {
  if (from == to) return false;
  if (kind == COPY_APPLETS) {
    if (from < 0 || from >= int(APPLET_SLOTS) || to < 0 || to >= int(APPLET_SLOTS)) return false;
    const int clipboard = copy_src; // keep the applet Copy/Paste clipboard
    copy_src = from;
    AppletPaste(to); // the applet, its settings, slew, atten and skips
    copy_src = clipboard;
    if (option == 1) { // with routing: inputs and clock multiplier of both channels
      ForEachChannel(ch) {
        const int src = ch + from * 2, dest = ch + to * 2;
        HS::trigmap[dest].Unpack(HS::trigmap[src].Pack());
        HS::cvmap[dest].Unpack(HS::cvmap[src].Pack());
        clock_m.SetMultiply(clock_m.GetMultiply(src), dest);
      }
    }
    return true;
  }
  BlobRedirect blobs(BLOBS_SCRATCH);
  return audio_app.CopyStage(HEM_SIDE(from & 1), from / 2, HEM_SIDE(to & 1), to / 2);
}

FLASHMEM
int AppQuadrants::open_app_page() const {
  // The quantizer and MIDI learn popups take Z on its press (MIDI learn) and
  // ignore its release, so their Z never gets here.
  if (clock_overlay) return PAGE_CLOCK;
  if (preset_cursor) return -1;
  switch (config_page) {
    case CONFIG_SETTINGS:    return PAGE_GENERAL;
    case INPUT_SETTINGS:     return PAGE_INPUTS;
    case QUANTIZER_SETTINGS: return PAGE_QUANTIZERS;
    case MIDI_MAPS_PAGE:     return PAGE_MIDI_MAPS;
    case MIDI_ROUTING_PAGE:  return PAGE_MIDI_ROUTING;
    case SHOWHIDE_APPLETS:   return PAGE_SHOW_HIDE;
    default: break;
  }
  if (view_state == AUDIO_SETUP) return PAGE_AUDIO;
  if (view_state == OVERVIEW) return PAGE_OVERVIEW;
  return -1;
}

FLASHMEM
bool AppQuadrants::CloseAppPage() {
  if (open_app_page() == PAGE_AUDIO && audio_app.MenuOpen()) {
    audio_app.MenuBack();
    return false;
  }
  OpenAppPage(APP_PAGE_COUNT); // leaves every layer
  if (view_state == AUDIO_SETUP || view_state == OVERVIEW) view_state = APPLETS;
  return true;
}

// Applet Switcher: loads it and shows that slot
FLASHMEM
void AppQuadrants::SetSlotApplet(int slot, int index) {
  if (slot < 0 || slot >= APPLET_SLOTS || index < 0 || index >= HEMISPHERE_AVAILABLE_APPLETS) return;
  OpenAppPage(APP_PAGE_COUNT); // leaves every layer
  ExitFullScreen();
  SwitchToSlot(HEM_SIDE(slot));
  SetApplet(HEM_SIDE(slot), index);
}

// Z menu: the same views the button combos open; A/B/X/Y leave them as before
FLASHMEM
void AppQuadrants::OpenAppPage(AppPage page) {
  // leave whatever layer is open
  audio_app.CloseMenu();
  clock_overlay = false;
  preset_cursor = 0;
  config_page = HIDE_CONFIG;
  HS::q_edit = 0;
  HS::midi_edit = 0;
  HS::popup_tick = 0;
  isEditing = false;
  ClearEditInputMap();

  switch (page) {
    case PAGE_CLOCK:    clock_overlay = true; return;
    case PAGE_AUDIO:    view_state = AUDIO_SETUP; return;
    case PAGE_OVERVIEW: view_state = OVERVIEW; return;
    case PAGE_GENERAL:      config_cursor = TRIG_LENGTH; break;
    case PAGE_INPUTS:       config_cursor = TRIGMAP1; break;
    case PAGE_QUANTIZERS:   config_cursor = QUANT1; break;
    case PAGE_MIDI_MAPS:    config_cursor = MIDIMAP1; break;
    case PAGE_MIDI_ROUTING: config_cursor = MIDI_THRU_SERIAL; break;
    case PAGE_SHOW_HIDE:    config_cursor = SHOWHIDELIST; break;
    default: return;
  }
  SetConfigPageFromCursor();
}

FLASHMEM
bool AppQuadrants::preset_part_filled(PresetPart part, int slot) const {
  uint64_t data;
  switch (part) {
    case PRESET_ALL:
    case PRESET_CV:
    case PRESET_APPLETS: return isValidPreset(slot);
    case PRESET_CLOCK:   return PhzConfig::getValue(slot << 11 | CLOCK_DATA_KEY, data);
    case PRESET_AUDIO:   return audio_app.PresetSaved(slot);
    case PRESET_AUDIO_L:
    case PRESET_AUDIO_R: return audio_app.ChainSaved(slot); // one library for both
#ifdef ENABLE_MIDI_LEARN
    case PRESET_MIDI_LEARN: {
      uint64_t slots[OC::MidiLearn::kMaps];
      return ReadMidiLearn(slot, slots) > 0;
    }
#endif
    case PRESET_APPLET_A:
    case PRESET_APPLET_B:
    case PRESET_APPLET_X:
    case PRESET_APPLET_Y: return PhzConfig::getValue(slot << 11 | LIBRARY_APPLET_KEY, data); // one library for all 4
    default:             return false;
  }
}

FLASHMEM
void AppQuadrants::DrawPresetInfo(PresetPart part, int slot, int x, int y, uint32_t page) const {
  const uint16_t preset_key = slot << 11;
  switch (part) {
    case PRESET_ALL:
    case PRESET_CV:
    case PRESET_APPLETS: {
      const char * const sides[] = { "A ", "B ", "X ", "Y " };
      for (size_t h = 0; h < APPLET_SLOTS; ++h) {
        gfxPrint(x, y + 1 + h * 10, sides[h]);
        gfxPrint(GetAppletName(slot, h));
      }
      break;
    }
    case PRESET_CLOCK: {
      uint64_t clock = 0, globals = 0;
      PhzConfig::getValue(preset_key | CLOCK_DATA_KEY, clock);
      PhzConfig::getValue(preset_key | GLOBALS_KEY, globals);
      // field layout: ClockSetup::OnDataRequest() / GetGlobals()
      gfxPrint(x, y + 1, int(Unpack(clock, PackLocation{0, 9})));
      gfxPrint(" BPM");
      gfxPrint(x, y + 11, "Shuffle ");
      gfxPrint(int(Unpack(clock, PackLocation{9, 7})));
      gfxPrint(x, y + 21, "PPQN ");
      gfxPrint(int(Unpack(clock, PackLocation{40, 5})));
      gfxPrint(x, y + 31, "Trig ");
      gfxPrint(int(Unpack(globals, PackLocation{4, 7})));
      gfxPrint("ms");
      break;
    }
    case PRESET_AUDIO: {
      // 5 stages per channel: one channel at a time, flipping every second
      const HEM_SIDE ch = HEM_SIDE(page & 1);
      for (size_t s = 0; s < audio_app.NumSlots(); ++s) {
        bool stereo = false;
        const char *name = audio_app.PresetAppletName(slot, s, ch, stereo);
        gfxPrint(x, y + s * 8, name);
        if (stereo) gfxPrint(" (st)");
      }
      gfxPrint(x + 74, y, ch ? "R" : "L");
      gfxInvert(x + 73, y - 1, 8, 10);
      break;
    }
    case PRESET_AUDIO_L:
    case PRESET_AUDIO_R:
      for (size_t s = 0; s < audio_app.NumSlots(); ++s) {
        bool stereo = false;
        gfxPrint(x, y + s * 8, audio_app.ChainAppletName(slot, s, stereo));
        if (stereo) gfxPrint(" (st)");
      }
      break;
#ifdef ENABLE_MIDI_LEARN
    case PRESET_MIDI_LEARN: {
      // how many, and their targets: 3 at a time, flipping every 2 seconds
      uint64_t data[OC::MidiLearn::kMaps];
      const int n = ReadMidiLearn(slot, data);
      if (!n) break;
      char text[20];
      gfxPrint(x, y + 1, n);
      gfxPrint(n == 1 ? " command" : " commands");
      int skip = page / 2 % ((n + 2) / 3) * 3, row = 0;
      for (int i = 0; i < OC::MidiLearn::kMaps && row < 3; ++i) {
        if (!data[i] || skip-- > 0) continue;
        snprintf(text, sizeof(text), "%d ", i + 1);
        OC::MidiLearn::describe(data[i], text + strlen(text), sizeof(text) - strlen(text));
        gfxPrint(x, y + 11 + row++ * 10, text);
      }
      break;
    }
#endif
    default: break;
  }
}

FLASHMEM
bool AppQuadrants::SavePresetPart(PresetPart part, int slot) {
  if (slot < 0 || slot >= QUAD_PRESET_COUNT) return false;
  const uint16_t preset_key = slot << 11;
  switch (part) {
    case PRESET_ALL:
      StoreToPreset(slot); // also writes the file and makes it the current preset
      return true;
    case PRESET_CV: // the same, the slot keeps its audio
      return store_to_preset(slot, false);
    case PRESET_CLOCK:
      PhzConfig::setValue(preset_key | CLOCK_DATA_KEY, ClockSetup_instance.OnDataRequest());
      PhzConfig::setValue(preset_key | GLOBALS_KEY, ClockSetup_instance.GetGlobals());
      break;
    case PRESET_APPLETS: {
      uint64_t ids = 0;
      for (size_t h = 0; h < APPLET_SLOTS; ++h) {
        const int index = active_applet_index[h];
        Pack(ids, PackLocation{h * 8, 8}, HS::appletIds[index]);
        applet_data[h] = StoreApplet(h, PresetBlobs(slot, h));
        PhzConfig::setValue(preset_key | (APPLET_L1_DATA_KEY + h), applet_data[h]);
      }
      PhzConfig::setValue(preset_key | APPLET_METADATA_KEY, ids);
      break;
    }
    case PRESET_AUDIO:
      audio_app.SavePreset(slot);
      break;
    case PRESET_AUDIO_L:
    case PRESET_AUDIO_R: // from this channel
      audio_app.SaveChain(slot, part == PRESET_AUDIO_L ? LEFT_HEMISPHERE : RIGHT_HEMISPHERE);
      break;
#ifdef ENABLE_MIDI_LEARN
    case PRESET_MIDI_LEARN:
      StoreMidiLearn(slot);
      break;
#endif
    case PRESET_APPLET_A:
    case PRESET_APPLET_B:
    case PRESET_APPLET_X:
    case PRESET_APPLET_Y: { // from this position
      const int pos = LibraryPosition(part);
      const int index = active_applet_index[pos];
      uint64_t outputs = 0;
      ForEachChannel(ch) { // the same values Paste copies
        const int c = ch + pos * 2;
        const size_t o = ch * 32;
        Pack(outputs, PackLocation{o + 0, 8}, static_cast<uint8_t>(HS::frame.output_slew[c]));
        Pack(outputs, PackLocation{o + 8, 8}, static_cast<uint8_t>(HS::frame.output_atten[c]));
        Pack(outputs, PackLocation{o + 16, 8}, HS::frame.clockoutskip[c]);
        Pack(outputs, PackLocation{o + 24, 8}, HS::frame.clockinskip[c]);
      }
      PhzConfig::setValue(preset_key | LIBRARY_APPLET_KEY, HS::appletIds[index]);
      PhzConfig::setValue(preset_key | LIBRARY_DATA_KEY, StoreApplet(pos, LibraryBlobs(slot)));
      PhzConfig::setValue(preset_key | LIBRARY_OUTPUTS_KEY, outputs);
      break;
    }
    default:
      return false;
  }
  // a partial save keeps the current preset number
  return SDcard_Ready ? PhzConfig::save_config(bank_filename, SD)
                      : PhzConfig::save_config(bank_filename);
}

FLASHMEM
void AppQuadrants::LoadPresetPart(PresetPart part, int slot) {
  if (slot < 0 || slot >= QUAD_PRESET_COUNT) return;
  const uint16_t preset_key = slot << 11;
  uint64_t data = 0;
  switch (part) {
    case PRESET_ALL:
      // CV and audio, in time with the clock like the preset list
      QueuePresetLoad(slot + AUDIO_MAGIC_OFFSET * 2);
      break;
    case PRESET_CV:
      QueuePresetLoad(slot);
      break;
    case PRESET_CLOCK:
      // partial loads keep the current preset number, so auto-save stays put
      if (PhzConfig::getValue(preset_key | CLOCK_DATA_KEY, data))
        ClockSetup_instance.OnDataReceive(data);
      if (PhzConfig::getValue(preset_key | GLOBALS_KEY, data))
        ClockSetup_instance.SetGlobals(data);
      break;
    case PRESET_APPLETS: {
      if (!PhzConfig::getValue(preset_key | APPLET_METADATA_KEY, data) || !data) return;
      for (size_t h = 0; h < APPLET_SLOTS; ++h) {
        const int index = HS::get_applet_index_by_id(Unpack(data, PackLocation{h * 8, 8}));
        PhzConfig::getValue(preset_key | (APPLET_L1_DATA_KEY + h), applet_data[h]);
        SetApplet(HEM_SIDE(h), index);
        RecallApplet(h, applet_data[h], PresetBlobs(slot, h));
      }
      break;
    }
    case PRESET_AUDIO:
      QueuePresetLoad(slot + AUDIO_MAGIC_OFFSET); // in time with the clock
      break;
    case PRESET_AUDIO_L:
    case PRESET_AUDIO_R: // into this channel
      audio_app.LoadChain(slot, part == PRESET_AUDIO_L ? LEFT_HEMISPHERE : RIGHT_HEMISPHERE);
      break;
#ifdef ENABLE_MIDI_LEARN
    case PRESET_MIDI_LEARN:
      LoadMidiLearn(slot);
      break;
#endif
    case PRESET_APPLET_A:
    case PRESET_APPLET_B:
    case PRESET_APPLET_X:
    case PRESET_APPLET_Y: {
      // into this position; may swap the applet there, like Paste
      const int pos = LibraryPosition(part);
      uint64_t id = 0, settings = 0, outputs = 0;
      if (!PhzConfig::getValue(preset_key | LIBRARY_APPLET_KEY, id)) return;
      PhzConfig::getValue(preset_key | LIBRARY_DATA_KEY, settings);
      const bool has_outputs = PhzConfig::getValue(preset_key | LIBRARY_OUTPUTS_KEY, outputs);
      const int index = HS::get_applet_index_by_id(id);
      SetApplet(HEM_SIDE(pos), index);
      RecallApplet(pos, settings, LibraryBlobs(slot));
      if (has_outputs) {
        ForEachChannel(ch) {
          const int c = ch + pos * 2;
          const size_t o = ch * 32;
          HS::frame.output_slew[c]  = Unpack(outputs, PackLocation{o + 0, 8});
          HS::frame.output_atten[c] = Unpack(outputs, PackLocation{o + 8, 8});
          HS::frame.clockoutskip[c] = Unpack(outputs, PackLocation{o + 16, 8});
          HS::frame.clockinskip[c]  = Unpack(outputs, PackLocation{o + 24, 8});
        }
      }
      break;
    }
    default: break;
  }
}

////////////////////////////////////////////////////////////////////////////////
//// O_C App Functions
////////////////////////////////////////////////////////////////////////////////

// App stubs
FLASHMEM void AppQuadrants::Init() {
    BaseStart();
}

size_t AppQuadrants::SaveAppData(util::StreamBufferWriter &stream_buffer) const {
  return 0;
}
size_t AppQuadrants::RestoreAppData(util::StreamBufferReader &stream_buffer) {
  return 0;
}

void AppQuadrants::Process(OC::IOFrame *ioframe) {
  BaseController(ioframe);
}
void AppQuadrants::GetIOConfig(OC::IOConfig &ioconfig) const
{
  using namespace OC;
  ioconfig.digital_inputs[DIGITAL_INPUT_1].set("TR1");
  ioconfig.digital_inputs[DIGITAL_INPUT_2].set("TR2");
  ioconfig.digital_inputs[DIGITAL_INPUT_3].set("TR3");
  ioconfig.digital_inputs[DIGITAL_INPUT_4].set("TR4");

  ioconfig.cv[0].set("CV1");
  ioconfig.cv[1].set("CV2");
  ioconfig.cv[2].set("CV3");
  ioconfig.cv[3].set("CV4");
  ioconfig.cv[4].set("CV5");
  ioconfig.cv[5].set("CV6");
  ioconfig.cv[6].set("CV7");
  ioconfig.cv[7].set("CV8");

  ioconfig.outputs[0].set("Out A", OUTPUT_MODE_PITCH);
  ioconfig.outputs[1].set("Out B", OUTPUT_MODE_PITCH);
  ioconfig.outputs[2].set("Out C", OUTPUT_MODE_PITCH);
  ioconfig.outputs[3].set("Out D", OUTPUT_MODE_PITCH);
  ioconfig.outputs[4].set("Out E", OUTPUT_MODE_PITCH);
  ioconfig.outputs[5].set("Out F", OUTPUT_MODE_PITCH);
  ioconfig.outputs[6].set("Out G", OUTPUT_MODE_PITCH);
  ioconfig.outputs[7].set("Out H", OUTPUT_MODE_PITCH);
}

FLASHMEM void AppQuadrants::HandleAppEvent(OC::AppEvent event) {
    switch (event) {
    case OC::APP_EVENT_RESUME:
        for (size_t h = 0; h < APPLET_SLOTS; ++h)
          HemisphereApplet::live[h] = active_applet[h] && IsLive(active_applet_index[h]);
        Resume();
        break;

    case OC::APP_EVENT_SCREENSAVER_ON:
        Suspend();
        break;
    case OC::APP_EVENT_SUSPEND:
        Suspend();
        for (auto &live : HemisphereApplet::live) live = false; // other apps use the applets too
        break;

    default: break;
    }
}

void AppQuadrants::Loop() {
    audio_app.mainloop();
#ifdef ENABLE_MIDI_LEARN
    if (load_midi_learn >= 0) {
      const int slot = load_midi_learn;
      load_midi_learn = -1;
      LoadMidiLearn(slot);
    }
#endif
}

FLASHMEM void AppQuadrants::DrawMenu() const {
    View();
}

void AppQuadrants::DrawScreensaver() const {
    switch (HS::screensaver_mode) {
    case SCREEN_ZIPS:
    case SCREEN_STARS:
    case SCREEN_ZAPS:
        ZapScreensaver(screensaver_mode - SCREEN_ZAPS);
        break;
    case SCREEN_SCOPE: // output scope
        OC::scope_render();
        break;
    case SCREEN_METERS:
        BaseScreensaver(true); // show note names
        break;
    case SCREEN_BEATS:
        BeatCounterScreensaver();
        break;
    default: break; // blank screen
    }
}
void AppQuadrants::DrawDebugInfo() const {
  if (HS::error_text) {
    gfxPrint(0, 10, HS::error_text);
  }
}

FLASHMEM
void AppQuadrants::HandleButtonEvent(const UI::Event &event) {
    last_mask = mask;
    mask = event.mask;
    /*SERIAL_PRINTLN(*/
    /*  "mask=%d type=%d value=%d control=%d last_mask=%d",*/
    /*  event.mask, event.type, event.value, event.control,*/
    /*  last_mask*/
    /*);*/

    if (AUDIO_SETUP == view_state && !clock_overlay && !preset_cursor && !config_page) {
      // --- a few combos also work in Audio view...
      if (CheckButtonCombos(event)) {
        audio_app.CloseMenu();
        isEditing = false;
        ClearEditInputMap();
        OC::ui.SetButtonIgnoreMask(event.mask); // ignore release and long-press
        return;
      }

      // the options of a stage take every button; Z comes in CloseAppPage()
      if (audio_app.MenuOpen() && event.control != OC::CONTROL_BUTTON_Z) {
        int stage;
        {
          BlobRedirect blobs(BLOBS_SCRATCH);
          stage = audio_app.HandleMenuButton(event);
        }
        if (stage >= 0) OpenAudioSwitcher(stage);
        return;
      }

      // pass thru "normal" buttons to audio subapp
      if ((event.control == OC::CONTROL_BUTTON_L
           || event.control == OC::CONTROL_BUTTON_R)) {
        const int stage = audio_app.HandleEncoderButtonEvent(event);
        if (stage >= 0) OpenAudioSwitcher(stage);
        return;
      }
      if (event.control == OC::CONTROL_BUTTON_X
          || event.control == OC::CONTROL_BUTTON_Y
          || event.control == OC::CONTROL_BUTTON_A
          || event.control == OC::CONTROL_BUTTON_B) {
        // this one can return true to exit audio view
        if (audio_app.HandleButtonEvent(event))
          view_state = APPLETS;
        return;
      }
    }

    if (CheckButtonCombo(OC::CONTROL_BUTTON_A | OC::CONTROL_BUTTON_Y) ||
        CheckButtonCombo(OC::CONTROL_BUTTON_X | OC::CONTROL_BUTTON_B)) {
      view_state = OVERVIEW;
      OC::ui.SetButtonIgnoreMask(event.mask);
      return;
    }

    switch (event.type) {
    case UI::EVENT_MISC:
        if (event.control == UI::MISC_PRESET_LOAD) {
          // external events like MIDI ProgChange load both CV and Audio
          QueuePresetLoad(event.value + AUDIO_MAGIC_OFFSET*2);
        }
        if (event.control == UI::MISC_PRESET_SAVE) StoreToPreset(event.value);
        break;

    case UI::EVENT_BUTTON_DOWN:

      // Quantizer popup editor intercepts everything on-press
      if (HS::q_edit) {
        if (event.control == OC::CONTROL_BUTTON_B)
          HS::NudgeOctave(HS::qview, 1);
        else if (event.control == OC::CONTROL_BUTTON_A)
          HS::NudgeOctave(HS::qview, -1);
        else {
          HS::q_edit = 0;
          HS::popup_tick = 0;
        }

        OC::ui.SetButtonIgnoreMask(event.mask);
        break;
      }
      if (HS::midi_edit) {
        if (event.control == OC::CONTROL_BUTTON_A) {
          mview = constrain(mview - 1, 0, MIDIMAP_MAX-1);
          config_cursor = MIDIMAP1 + mview;
        } else if (event.control == OC::CONTROL_BUTTON_B) {
          mview = constrain(mview + 1, 0, MIDIMAP_MAX-1);
          config_cursor = MIDIMAP1 + mview;
        } else if (event.control == OC::CONTROL_BUTTON_Z) {
          frame.MIDIState.mapping[mview].AutoLearn();
          frame.MIDIState.UpdateMidiChannelFilter();
        } else {
          HS::midi_edit = 0;
          HS::popup_tick = 0;
        }
        OC::ui.SetButtonIgnoreMask(event.mask);
        break;
      }

      if (event.control == OC::CONTROL_BUTTON_L ||
          event.control == OC::CONTROL_BUTTON_R)
      {
          if (clock_overlay) {
            ClockSetup_instance.OnButtonPress();
          } else
            DelegateEncoderPush(event);
          // ignore long-press to prevent Main Menu >:)
          //OC::ui.SetButtonIgnoreMask();
      } else if (
        event.control == OC::CONTROL_BUTTON_A ||
        event.control == OC::CONTROL_BUTTON_B ||
        event.control == OC::CONTROL_BUTTON_X ||
        event.control == OC::CONTROL_BUTTON_Y)
      {
          if (CheckButtonCombos(event)) {
            isEditing = false;
            ClearEditInputMap();
            OC::ui.SetButtonIgnoreMask(event.mask); // ignore release and long-press
          } else {
            const HEM_SIDE slot = ButtonToSlot(event);
            // cancel other view layers
            if (view_state != APPLETS && view_state != APPLET_FULLSCREEN
                && view_state != OVERVIEW) {
              view_state = APPLETS;
              OC::ui.SetButtonIgnoreMask(event.mask);
              break;
            }
            // A/B/X/Y buttons becomes aux button while editing a param
            if (SlotIsVisible(slot) && active_applet[slot]->EditMode()) {
              active_applet[slot]->AuxButton();
              OC::ui.SetButtonIgnoreMask(event.mask);
              break;
            }

            if (HS::get_tick() - click_tick < HEMISPHERE_DOUBLE_CLICK_TIME
                && (slot == first_click))
            {
                // This is a double-click on one button.
                SetAppletConfig(slot);
                click_tick = 0;
                OC::ui.SetButtonIgnoreMask(event.mask); // ignore button release
                return;
            }

            // -- Single click
            // If a help screen is already selected, and the button is for
            // the opposite one, go to the other help screen
            if (view_state == APPLET_CONFIG) {
                if (zoom_slot != slot) SetAppletConfig(slot);
                else ExitFullScreen(); // Exit if same button is clicked
                OC::ui.SetButtonIgnoreMask(event.mask); // ignore release
            }
            if (view_state == OVERVIEW) {
              // TODO: what do A/B/X/Y do in the Overview? modifiers?
            }

            // mark this single click
            click_tick = HS::get_tick();
            first_click = slot;
          }
      }

      break;

    case UI::EVENT_BUTTON_PRESS:
      // A/B/X/Y switch to corresponding applet on release
      if (event.control == OC::CONTROL_BUTTON_A ||
          event.control == OC::CONTROL_BUTTON_B ||
          event.control == OC::CONTROL_BUTTON_X ||
          event.control == OC::CONTROL_BUTTON_Y)
      {
        HEM_SIDE slot = ButtonToSlot(event);
        if (slot == zoom_slot && (view_state == APPLET_FULLSCREEN || view_state == APPLET_CONFIG))
          view_state = APPLETS;

        if (view_state == OVERVIEW) {
          // jump to applet view on release
          SetFullScreen(slot);
        } else
          SwitchToSlot(slot);
      }
      // Z-button acts on release, either short or long
      if (event.control == OC::CONTROL_BUTTON_Z) {
        ToggleClockRun();
      }
      break;
    case UI::EVENT_BUTTON_LONG_RELEASE:
      // Z-button acts on release, either short or long
      if (event.control == OC::CONTROL_BUTTON_Z) {
        ToggleClockRun();
      }

      // long-press corner button to enter applet full-screen
      if (event.control == OC::CONTROL_BUTTON_A ||
          event.control == OC::CONTROL_BUTTON_B ||
          event.control == OC::CONTROL_BUTTON_X ||
          event.control == OC::CONTROL_BUTTON_Y)
      {
        HEM_SIDE slot = ButtonToSlot(event);
        if (view_state == APPLET_FULLSCREEN && slot == zoom_slot)
          view_state = APPLETS;
        else {
          SetFullScreen(slot);
        }
      }
      // ignore all other button release events
      break;

    case UI::EVENT_BUTTON_LONG_PRESS:
      if (event.control == OC::CONTROL_BUTTON_Z) {
        // TODO: show a menu when Z is held long enough
        // - encoder can change selected Z action
      }
      break;

    default: break;
    }
}

FLASHMEM
void AppQuadrants::HandleEncoderEvent(const UI::Event &event) {
    DelegateEncoderMovement(event);
}

FLASHMEM
void AppQuadrants::StoreToPreset(int id) {
  if (id < 0 || id >= QUAD_PRESET_COUNT) return;
  store_to_preset(id);
}
FLASHMEM
void AppQuadrants::LoadFromPreset(int id) {
  if (id >= AUDIO_MAGIC_OFFSET * 2 && id - AUDIO_MAGIC_OFFSET * 2 < QUAD_PRESET_COUNT) {
    // load both, and MIDI Learn; at power-on it stays as it was left
    if (preset_id >= 0) load_midi_learn = id - AUDIO_MAGIC_OFFSET * 2;
    load_audio(id - AUDIO_MAGIC_OFFSET * 2);
    load_from_preset(id - AUDIO_MAGIC_OFFSET * 2);
    return;
  }
  if (id >= AUDIO_MAGIC_OFFSET && id - AUDIO_MAGIC_OFFSET < QUAD_PRESET_COUNT) {
    // audio only
    load_audio(id - AUDIO_MAGIC_OFFSET);
    return;
  }
  if (id < 0 || id >= QUAD_PRESET_COUNT) return;
  // CV only
  load_from_preset(id);
}
