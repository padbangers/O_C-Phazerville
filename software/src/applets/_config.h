#pragma once

#include "../HemisphereApplet.h"
#include "tiny_dsp.h"

static int cmpfunc(const void * a, const void * b) { return ( *(int16_t*)a - *(int16_t*)b ); }

using namespace HS;

// hacks to effectively rewrite part of the applet boilerplate,
// making names and icons static
#define applet_name applet_name() const final { return applet_name_(); } \
  static constexpr const char* applet_name_

#define applet_icon applet_icon() const final { return applet_icon_(); } \
  static constexpr const uint8_t* applet_icon_

#define void __attribute__((section(".flashmem"), externally_visible)) void

#include "ADSREG.h"
#include "ADEG.h"
#include "ASR.h"
#include "AttenuateOffset.h"
#include "Binary.h"
#include "BootsNCat.h"
#include "Brancher.h"
#include "BugCrack.h"
#include "Burst.h"
#include "Button.h"
#include "BitBeat.h"
#include "BeatCount.h"
#include "Cumulus.h"
#include "CVRecV2.h"
#include "Calculate.h"
#include "TruthCat3.h"
#include "TruthCat4.h"
#include "Calibr8.h"
#include "Carpeggio.h"
#include "Chordinator.h"
#include "ClockDivider.h"
#include "ClkToGate.h"
#include "ClockSkip.h"
#include "Combin8.h"
#include "FrogSeq.h"
#include "Compare.h"
#include "CVSeq.h"
#include "DivSeq.h"
#include "DivSeq10.h"
#include "DrumMap.h"
#include "DualQuant.h"
#include "SeQuant.h"
#include "OffsetQuant.h"
#include "TwoRings.h"
#include "DuoTET.h"
#include "EbbAndLfo.h"
#ifdef ENABLE_APP_ENIGMA
#include "EnigmaJr.h"
#endif
#include "EnsOscKey.h"
#include "EnvFollow.h"
#include "EnvSeq.h"
#include "EuclidO.h"
#include "EuclidX.h"
#include "GameOfLife.h"
#include "GateDelay.h"
#include "GatedVCA.h"
#ifdef USB_GAMEPAD
#include "JoyStyx.h"
#endif
#include "DrLoFi.h"
#include "Logic.h"
#include "LowerRenz.h"
#include "Metronome.h"
#include "MiniArp.h"
#include "MidiCapture.h"
#include "MultiScale.h"
#include "Palimpsest.h"
#include "Panner.h"
#include "Pigeons.h"
#include "Piquet.h"
#include "PolyDiv.h"
#include "Ponglet.h"
#include "ProbabilityDivider.h"
#include "ProbabilityMelody.h"
#include "Relabi.h"
#include "ResetClock.h"
#include "RndWalk.h"
#include "Pebbles.h"
#include "RunglBook.h"
#include "ScaleDuet.h"
#include "Schmitt.h"
#include "Scope.h"
#include "SequenceX.h"
#include "Seq32.h"
#include "SeqPlay7.h"
#include "ShiftArp.h"
#include "ShiftGate.h"
#ifdef PEWPEWPEW
#include "ShiftReg.h"
#endif
#include "Shredder.h"
#include "Shuffle.h"
#include "Slew.h"
#include "Squanch.h"
#include "Stairs.h"
#include "Strum.h"
#include "Switch.h"
#include "SwitchSeq.h"
#include "TB3PO.h"
#include "TB3PODrums.h"
#include "TLNeuron.h"
#include "Trending.h"
#include "TrigSeq.h"
#include "TrigSeq16.h"
#include "Tuner.h"
#include "VectorEG.h"
#include "VectorLFO.h"
#include "VectorMod.h"
#include "VectorMorph.h"
#include "Voltage.h"
#include "MarkoV.h"
#include "MarkovPerc.h"
#ifdef PEWPEWPEW
#include "WTVCO.h"
#endif
#include "Xfader.h"
#include "hMIDIIn.h"
#include "hMIDIOut.h"

#undef applet_name
#undef applet_icon
#undef void

#include "../AppletRegistry.h"
#include "_about.h"
#include "../AppletParams.h"

constexpr Registry reg = Registry<HemisphereApplet, HS::APPLET_SLOTS  // unused ID's: 87 (update this list if you use one)
    , DeclareApplet<ADSREG, 8, CAT_ENVELOPE>
    , DeclareApplet<ADEG, 34, CAT_ENVELOPE>
    , DeclareApplet<MiniASR, 47, CAT_QUANTIZER>
    , DeclareApplet<AttenuateOffset, 56, CAT_MIXER | CAT_UTILITY>
    , DeclareApplet<Binary, 41, CAT_LOGIC>
    , DeclareApplet<BeatCount, 2, CAT_CLOCK | CAT_UTILITY>
    , DeclareApplet<BitBeat, 79, CAT_SOUND>
    , DeclareApplet<BootsNCat, 55, CAT_SOUND>
    , DeclareApplet<Brancher, 4, CAT_CLOCK | CAT_RANDOM>
    , DeclareApplet<BugCrack, 51, CAT_SOUND>
    , DeclareApplet<Burst, 31, CAT_CLOCK | CAT_RHYTHM>
    , DeclareApplet<Button, 65, CAT_MIDI>
    , DeclareApplet<Calculate, 12, CAT_LOGIC | CAT_MIXER | CAT_RANDOM>
    , DeclareApplet<Calibr8, 88, CAT_QUANTIZER | CAT_UTILITY>
    , DeclareApplet<Carpeggio, 32, CAT_ARP>
    , DeclareApplet<Chordinator, 64, CAT_ARP | CAT_QUANTIZER>
    , DeclareApplet<ClockDivider, 6, CAT_CLOCK>
    , DeclareApplet<ClkToGate, 78, CAT_CLOCK>
    , DeclareApplet<ClockSkip, 28, CAT_CLOCK | CAT_RANDOM>
    , DeclareApplet<Combin8, 82, CAT_MIXER>
    , DeclareApplet<Compare, 30, CAT_LOGIC>
    , DeclareApplet<Cumulus, 5, CAT_LOGIC>
    , DeclareApplet<CVRecV2, 24, CAT_SEQUENCER>
    , DeclareApplet<CVSeq, 92, CAT_SEQUENCER>
    , DeclareApplet<DivSeq, 68, CAT_CLOCK | CAT_RHYTHM>
    , DeclareApplet<DivSeq10, 80, CAT_CLOCK | CAT_RHYTHM>
    , DeclareApplet<DrLoFi, 16, CAT_SOUND>
    , DeclareApplet<DrumMap, 57, CAT_RHYTHM>
    , DeclareApplet<DualQuant, 9, CAT_QUANTIZER>
    , DeclareApplet<OffsetQuant, 90, CAT_QUANTIZER>
    , DeclareApplet<DuoTET, 63, CAT_QUANTIZER>
    , DeclareApplet<EbbAndLfo, 7, CAT_ENVELOPE | CAT_LFO | CAT_SOUND>
#ifdef ENABLE_APP_ENIGMA
    , DeclareApplet<EnigmaJr, 45, CAT_SEQUENCER>
#endif
    , DeclareApplet<EnsOscKey, 35, CAT_ARP | CAT_QUANTIZER>
    , DeclareApplet<EnvFollow, 42, CAT_ENVELOPE>
    , DeclareApplet<EnvSeq, 91, CAT_ENVELOPE | CAT_SEQUENCER>
    , DeclareApplet<EuclidO, 83, CAT_RHYTHM>
    , DeclareApplet<EuclidX, 15, CAT_RHYTHM>
    , DeclareApplet<FrogSeq, 95, CAT_SEQUENCER>
#ifdef USB_GAMEPAD
    , DeclareApplet<JoyStyx, 66, CAT_MIDI>
#endif
    , DeclareApplet<GameOfLife, 22, CAT_RANDOM>
    , DeclareApplet<GateDelay, 29, CAT_CLOCK>
    , DeclareApplet<GatedVCA, 17, CAT_MIXER>
    , DeclareApplet<Logic, 10, CAT_LOGIC>
    , DeclareApplet<LowerRenz, 21, CAT_LFO | CAT_RANDOM>
    , DeclareApplet<MarkoV, 93, CAT_RANDOM | CAT_SEQUENCER>
    , DeclareApplet<MarkovPerc, 94, CAT_RANDOM | CAT_RHYTHM>
    , DeclareApplet<Metronome, 50, CAT_CLOCK>
    , DeclareApplet<MidiCapture, 81, CAT_MIDI>
    , DeclareApplet<MiniArp, 97, CAT_ARP>
    , DeclareApplet<hMIDIIn, 150, CAT_MIDI>
    , DeclareApplet<hMIDIOut, 27, CAT_MIDI>
    , DeclareApplet<MultiScale, 73, CAT_QUANTIZER>
    , DeclareApplet<Palimpsest, 20, CAT_RHYTHM>
    , DeclareApplet<Panner, 100, CAT_MIXER>
    , DeclareApplet<Pigeons, 71, CAT_SEQUENCER>
    , DeclareApplet<Piquet, 1, CAT_ENVELOPE>
    , DeclareApplet<PolyDiv, 72, CAT_CLOCK | CAT_RHYTHM>
    , DeclareApplet<Ponglet, 99, CAT_SOUND>
    , DeclareApplet<ProbabilityDivider, 59, CAT_CLOCK | CAT_RANDOM | CAT_RHYTHM>
    , DeclareApplet<ProbabilityMelody, 62, CAT_RANDOM | CAT_SEQUENCER>
    , DeclareApplet<Relabi, 89, CAT_LFO | CAT_RANDOM>
    , DeclareApplet<ResetClock, 70, CAT_CLOCK>
    , DeclareApplet<RndWalk, 69, CAT_RANDOM>
    , DeclareApplet<Pebbles, 101, CAT_RANDOM | CAT_SEQUENCER>
    , DeclareApplet<RunglBook, 44, CAT_RANDOM>
    , DeclareApplet<ScaleDuet, 26, CAT_QUANTIZER>
    , DeclareApplet<Schmitt, 40, CAT_LOGIC>
    , DeclareApplet<Scope, 23, CAT_UTILITY>
    , DeclareApplet<Seq32, 75, CAT_SEQUENCER>
    , DeclareApplet<SeqPlay7, 76, CAT_SEQUENCER>
    , DeclareApplet<SeQuant, 86, CAT_ARP | CAT_QUANTIZER>
    , DeclareApplet<SequenceX, 14, CAT_SEQUENCER>
    , DeclareApplet<ShiftArp, 96, CAT_ARP>
    , DeclareApplet<ShiftGate, 48, CAT_RANDOM | CAT_RHYTHM>
    // , DeclareApplet<ShiftReg, 77, CAT_RANDOM | CAT_RHYTHM>
    , DeclareApplet<Shredder, 58, CAT_RANDOM | CAT_SEQUENCER>
    , DeclareApplet<Shuffle, 36, CAT_CLOCK>
    , DeclareApplet<Slew, 19, CAT_UTILITY>
    , DeclareApplet<Squanch, 46, CAT_QUANTIZER>
    , DeclareApplet<Stairs, 61, CAT_SEQUENCER>
    , DeclareApplet<Strum, 74, CAT_ARP>
    , DeclareApplet<Switch, 3, CAT_MIXER | CAT_UTILITY>
    , DeclareApplet<SwitchSeq, 38, CAT_SEQUENCER>
    , DeclareApplet<TB_3PO, 60, CAT_RANDOM | CAT_SEQUENCER>
    , DeclareApplet<TB3PODrums, 98, CAT_RANDOM | CAT_RHYTHM>
    , DeclareApplet<TLNeuron, 13, CAT_LOGIC>
    , DeclareApplet<Trending, 37, CAT_LOGIC>
    , DeclareApplet<TrigSeq, 11, CAT_RHYTHM>
    , DeclareApplet<TrigSeq16, 25, CAT_RHYTHM>
    , DeclareApplet<TruthCat3, 85, CAT_LOGIC | CAT_RHYTHM>
    , DeclareApplet<TruthCat4, 84, CAT_LOGIC | CAT_RHYTHM>
    , DeclareApplet<Tuner, 39, CAT_UTILITY>
    , DeclareApplet<TwoRings, 18, CAT_RANDOM | CAT_SEQUENCER>
    , DeclareApplet<VectorEG, 52, CAT_ENVELOPE>
    , DeclareApplet<VectorLFO, 49, CAT_LFO>
    // , DeclareApplet<VectorMod, 53, CAT_LFO | CAT_ENVELOPE> // awkward middle child
    , DeclareApplet<VectorMorph, 54, CAT_LFO>
    , DeclareApplet<Voltage, 43, CAT_MIDI | CAT_UTILITY>
    // , DeclareApplet<WTVCO, 67, CAT_SOUND>
    , DeclareApplet<Xfader, 33, CAT_MIXER>
>{};


namespace HS {
  static constexpr auto appletIds = reg.getIds();
  constexpr int HEMISPHERE_AVAILABLE_APPLETS = appletIds.size();
  static_assert(all_have_about(appletIds), "every applet needs one text in applets/_about.h");
  static_assert(AppletParams::has_all_ids(appletIds), "every applet needs a line in AppletParams.h");

  uint64_t hidden_applets[2] = { 0, 0 };
  bool applet_is_hidden(const int& index) {
    return (hidden_applets[index/64] >> (index%64)) & 1;
  }
  void showhide_applet(const int& index) {
    const int seg = index/64;
    hidden_applets[seg] = hidden_applets[seg] ^ (uint64_t(1) << (index%64));
  }

  HemisphereApplet * get_applet(const int index, HEM_SIDE slot = LEFT_HEMISPHERE) {
    return reg.get(appletIds[index], slot);
  }

  int get_applet_count() { return HEMISPHERE_AVAILABLE_APPLETS; }

  // 0 = All, then the bits of AppletCategory
  static const char category_names[CATEGORY_COUNT + 1][10] PROGMEM = {
    "All", "Arp/Chord", "Clock", "Envelope", "LFO", "Logic", "MIDI/Ctrl", "Mixer/VCA",
    "Quantizer", "Random", "Rhythm", "Sequencer", "Sound/FX", "Utility"
  };
  int get_category_count() { return CATEGORY_COUNT; }
  const char * get_category_name(const int category) { return category_names[category]; }
  uint16_t get_applet_categories(const int index) { return reg.getCategories()[index]; }

  // Applets by name, for lists: ignores case and signs, so "A"SR is under A
  constexpr char sort_char(const char *&s) {
    for (; *s; ++s) {
      const char c = *s;
      if (c >= 'A' && c <= 'Z') { ++s; return c - 'A' + 'a'; }
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { ++s; return c; }
    }
    return 0;
  }
  constexpr bool name_before(const char *a, const char *b) {
    while (true) {
      const char ca = sort_char(a), cb = sort_char(b);
      if (ca != cb) return ca < cb;
      if (!ca) return false;
    }
  }
  constexpr std::array<uint8_t, HEMISPHERE_AVAILABLE_APPLETS> sort_applets() {
    constexpr auto names = reg.getNames();
    std::array<uint8_t, HEMISPHERE_AVAILABLE_APPLETS> order{};
    for (int i = 0; i < HEMISPHERE_AVAILABLE_APPLETS; ++i) {
      int at = i;
      for (; at > 0 && name_before(names[i], names[order[at - 1]]); --at) order[at] = order[at - 1];
      order[at] = i;
    }
    return order;
  }
  static constexpr auto sorted_applets PROGMEM = sort_applets();
  // the applet (index in the registry) at a position of the sorted list
  int get_applet_by_name(const int position) { return sorted_applets[position]; }

  // Copies the help texts of an applet: triggers, CVs, outputs (2 each, max. 7
  // characters) and 2 extra lines.
  FLASHMEM void copy_applet_help(const HemisphereApplet *applet, char (*text)[22]) {
    applet->FetchHelp();
    static constexpr uint8_t order[8] = {
      HELP_DIGITAL1, HELP_DIGITAL2, HELP_CV1, HELP_CV2, HELP_OUT1, HELP_OUT2, HELP_EXTRA1, HELP_EXTRA2
    };
    for (int i = 0; i < 8; ++i) {
      const char *help = HemisphereApplet::help[order[i]];
      strncpy(text[i], help ? help : "", i < 6 ? 7 : 21);
      text[i][i < 6 ? 7 : 21] = 0;
    }
    for (auto &h : HemisphereApplet::help) h = ""; // may point into the applet
  }
  // If it does not exist yet in that slot, it is made for this only and freed again.
  FLASHMEM bool get_applet_help(const int index, const int slot, char (*text)[22]) {
    HemisphereApplet *applet = reg.instances[slot][index];
    const bool temporary = !applet;
    if (temporary) applet = reg.factories[index]();
    if (!applet) return false;
    copy_applet_help(applet, text);
    if (temporary) extmem_free(applet);
    return true;
  }

  bool applet_exists(const int index, const int slot) { return reg.instances[slot][index]; }
  // Frees an applet that was only made to look at it. It must be unloaded and not
  // in use. CVRec stays: it does not give back its recording memory.
  FLASHMEM void free_applet(const int index, const int slot) {
    if (appletIds[index] == 24) return;
    extmem_free(reg.instances[slot][index]);
    reg.instances[slot][index] = nullptr;
  }

  // What it does, wrapped into lines
  FLASHMEM void get_applet_about(const int index, char (*lines)[22]) {
    for (int i = 0; i < ABOUT_LINES; ++i) lines[i][0] = 0;
    for (const auto &a : applet_about) {
      if (a.id != appletIds[index]) continue;
      for (int i = 0, from = 0; i < ABOUT_LINES; ++i) {
        const int end = about_line_end(a.text, from);
        memcpy(lines[i], a.text + from, end - from);
        lines[i][end - from] = 0;
        if (!a.text[end]) break;
        from = end + 1;
      }
      return;
    }
  }

  const char * get_applet_name(const int index) {
    return reg.getName(index);
  }

  const uint8_t * get_applet_icon(const int index) {
    return reg.getIcon(index);
  }

  constexpr int get_applet_index_by_id(const RegID id) {
    int index = 0;
    for (int i = 0; i < HEMISPHERE_AVAILABLE_APPLETS; i++)
    {
        if (appletIds[i] == id) index = i;
    }
    return index;
  }

  int get_next_applet_index(int index, const int dir) {
    do {
      index += dir;
      if (index >= HEMISPHERE_AVAILABLE_APPLETS) index = 0;
      if (index < 0) index = HEMISPHERE_AVAILABLE_APPLETS - 1;
    } while (applet_is_hidden(index));

    return index;
  }
}
