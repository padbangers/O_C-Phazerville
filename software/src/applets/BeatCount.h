// Copyright (c) 2026, padbangers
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

// BeatCount: bar:beat:quarter counter with pulsing beat circles, for Quadrants.
// Pulses on the clock input (trigger 1 by default) are counted directly, at the
// clock PPQN set in Clock Setup. Without them, the counter follows the internal
// clock while it runs (24 PPQN). Start/stop of the internal clock, the first
// pulse after a pause and a clock timeout all go back to 1:1:1.
// Reset on trigger 2 by default.
// The inputs, the beat clock rate and the count mode (endless, or phrase:
// 1..32 bars, then 1 again) are set on the applet's config page
// (double press on the slot button); the applet's own row only sets the time
// signature. Out A: beat clock, multiplied or divided (x8 ... /16, default x1),
// independent of the time signature. Out B: trigger on every downbeat.

#include "BeatCountCore.h"

class BeatCount : public HemisphereApplet {
public:
  enum Cursor {
    BEATS,
    NOTE,
    CURSOR_LAST = NOTE
  };
  // settings on the config page
  enum ConfigItem {
    CONFIG_OUT_A,   // left column, under output A
    CONFIG_PHRASE,  // right column: endless or phrase count
    CONFIG_COUNT
  };

  const char* applet_name() {
    return "BeatCount";
  }
  const uint8_t* applet_icon() {
    return kIcon;
  }

  void Start();
  void Reset() { counter.Arm(); }

  // runs in the ISR; in flash like BitBeat/EnvSeq, RAM1 is full
  void Controller();

  void View();
  void AuxButton();
  void OnEncoderMove(int direction);
  uint64_t OnDataRequest();
  void OnDataReceive(uint64_t data);

  const ConfigItems* GetConfigItems() const { return &kConfigItems; }

protected:
  void SetHelp();

private:
  static constexpr uint8_t kIcon[8] = { 0xE7, 0xA7, 0xE7, 0x00, 0x00, 0xE7, 0xA5, 0xE7 };

  int cursor = 0;
  int beats = 4;
  int note_idx = 1;
  int out_ratio = beatcount::kOutRatioX1;
  bool phrase = false;   // count 1..32 bars, then 1 again
  // clock resolution and beat clock rule for external clock [0] and internal clock [1]
  struct Timing { int ppb = 1; beatcount::OutRule rule; };
  Timing timing[2];
  uint8_t last_state = 0;
  bool last_gate = false;
  uint32_t ext_idle = beatcount::kMinStopTicks + 1;
  beatcount::Counter counter;

  struct Painter {
    const BeatCount *a;
    __attribute__((always_inline)) void Rect(int x, int y, int w, int h) { if (w > 0 && h > 0) a->gfxRect(x, y, w, h); }
    void Frame(int x, int y, int w, int h) { a->gfxFrame(x, y, w, h); }
    void Pixel(int x, int y) { a->gfxPixel(x, y); }
  };

  void ApplySettings();
  const char* OutName() const;

  // config page
  static const char* ConfigName(const HemisphereApplet *applet, int item);
  static const char* ConfigValue(const HemisphereApplet *applet, int item);
  static void ConfigChange(HemisphereApplet *applet, int item, int direction);
  static constexpr ConfigItems kConfigItems = { CONFIG_COUNT, ConfigName, ConfigValue, ConfigChange };
};

FLASHMEM void BeatCount::Start() {
  beats = 4;
  note_idx = 1;   // x/4
  // default inputs: trigger 1 = clock, trigger 2 = reset (changeable on the config page)
  HS::trigmap[io_offset].SetGateInput(0);
  HS::trigmap[io_offset + 1].SetGateInput(1);
  out_ratio = beatcount::kOutRatioX1;
  phrase = false;
  counter = beatcount::Counter();
  ApplySettings();
}

FLASHMEM void BeatCount::Controller() {
  // pulses on the clock input win; the internal clock only counts when they
  // have been missing for a while (edge detected here, so a clock multiplier
  // on the channel can't hide the input)
  const bool gate = HS::trigmap[io_offset].Gate();
  const bool ext = gate && !last_gate;
  last_gate = gate;
  if (ext) ext_idle = 0;
  else if (ext_idle <= beatcount::kMinStopTicks) ++ext_idle;
  const bool running = HS::clock_m.IsRunning();
  const bool internal = running && ext_idle > beatcount::kMinStopTicks;

  // internal clock started/stopped or switched source: back to 1:1:1,
  // the next clock is the downbeat
  const uint8_t state = running | (internal << 1);
  if (state != last_state) {
    last_state = state;
    counter.Stop();
  }
  const Timing &t = timing[internal];
  if (counter.pulses_per_beat != t.ppb) counter.SetPulsesPerBeat(t.ppb);

  const bool clock = internal ? HS::clock_m.Tock(ClockManager::MIDI_CLOCK) : ext;
  const uint8_t events = counter.Tick(clock, Clock(1));
  if (events) {
    if (t.rule.Fire(counter, events)) ClockOut(0);
    if (events & beatcount::EVENT_BAR) ClockOut(1);
  }
}

FLASHMEM void BeatCount::View() {
  ApplySettings(); // follows changes of the clock PPQN in Clock Setup

  // top row: the time signature only
  gfxPos(1, 13);
  gfxStartCursor();
  gfxPrint(beats);
  gfxEndCursor(cursor == BEATS);
  gfxPrint("/");
  gfxStartCursor();
  gfxPrint(beatcount::kNote[note_idx]);
  gfxEndCursor(cursor == NOTE);
  SetLabel(cursor == BEATS ? "Beats/bar" : "Note value");

  Painter p{this};
  // phrase boxes, right of the time signature; the current one blinks at ~2 Hz
  const bool blink_on = (HS::get_tick() / (HEMISPHERE_CLOCK_TICKS * 250)) & 1;
  beatcount::DrawPhrases(p, 36, 13, counter.bar, counter.started, blink_on);

  beatcount::DrawBeats(p, 23, counter.beats, counter.started ? counter.beat : -1, counter.pulse > 0);
  beatcount::DrawCounter(p, 43, counter.bar + 1, counter.beat + 1, counter.Quarter() + 1, counter.beats);
}

// Aux button: restart the count on the next clock
FLASHMEM void BeatCount::AuxButton() {
  counter.Arm();
  CancelEdit();
}

FLASHMEM void BeatCount::OnEncoderMove(int direction) {
  if (!EditMode()) {
    MoveCursor(cursor, direction, CURSOR_LAST);
    return;
  }
  if (cursor == BEATS)
    beats = constrain(beats + direction, 1, beatcount::kMaxBeats);
  else
    note_idx = constrain(note_idx + direction, 0, beatcount::kNoteCount - 1);
  ApplySettings();
}

FLASHMEM const char* BeatCount::ConfigName(const HemisphereApplet *, int item) {
  static const char* const kNames[CONFIG_COUNT] = { "Rate", "Count" };
  return (item >= 0 && item < CONFIG_COUNT) ? kNames[item] : "";
}

FLASHMEM const char* BeatCount::ConfigValue(const HemisphereApplet *applet, int item) {
  const BeatCount *self = static_cast<const BeatCount*>(applet);
  if (item == CONFIG_PHRASE) return self->phrase ? "Phr" : "End";
  return item == CONFIG_OUT_A ? self->OutName() : "";
}

FLASHMEM void BeatCount::ConfigChange(HemisphereApplet *applet, int item, int direction) {
  BeatCount *self = static_cast<BeatCount*>(applet);
  switch (item) {
    case CONFIG_OUT_A:
      // turning right = faster
      self->out_ratio = constrain(self->out_ratio - direction, 0, beatcount::kOutRatioCount - 1);
      break;
    case CONFIG_PHRASE:
      self->phrase = direction > 0;
      break;
  }
  self->ApplySettings();
}

FLASHMEM uint64_t BeatCount::OnDataRequest() {
  uint64_t data = 0;
  Pack(data, PackLocation {0, 4}, beats - 1);
  Pack(data, PackLocation {4, 2}, note_idx);
  Pack(data, PackLocation {9, 4}, out_ratio);
  Pack(data, PackLocation {13, 1}, phrase);
  return data;
}

FLASHMEM void BeatCount::OnDataReceive(uint64_t data) {
  beats = Unpack(data, PackLocation {0, 4}) + 1;
  note_idx = constrain((int)Unpack(data, PackLocation {4, 2}), 0, beatcount::kNoteCount - 1);
  out_ratio = constrain((int)Unpack(data, PackLocation {9, 4}), 0, beatcount::kOutRatioCount - 1);
  phrase = Unpack(data, PackLocation {13, 1});
  counter.Arm();
  ApplySettings();
}

FLASHMEM void BeatCount::SetHelp() {
  //                    "-------" <-- Label size guide
  help[HELP_DIGITAL1] = "Clock";
  help[HELP_DIGITAL2] = "Reset";
  help[HELP_CV1]      = "";
  help[HELP_CV2]      = "";
  help[HELP_OUT1]     = "Beats";
  help[HELP_OUT2]     = "Bar";
  help[HELP_EXTRA1]   = "";
  help[HELP_EXTRA2]   = "";
  //                    "---------------------" <-- Extra text size guide
}

// Clock resolution: the clock PPQN set in Clock Setup for the clock input,
// 24 PPQN for the internal clock.
FLASHMEM void BeatCount::ApplySettings() {
  const int note = beatcount::kNote[note_idx];
  const int ext_ppqn = HS::clock_m.GetClockPPQN();
  const int ppb[2] = {
    beatcount::PulsesPerBeat(ext_ppqn > 0 ? ext_ppqn : 1, note),
    beatcount::PulsesPerBeat(MIDI_OUT_PPQN, note),
  };
  for (int i = 0; i < 2; ++i) {
    const beatcount::OutRule rule = beatcount::OutRule::From(out_ratio, ppb[i]);
    if (timing[i].ppb != ppb[i] || timing[i].rule.kind != rule.kind || timing[i].rule.n != rule.n) {
      timing[i].rule = rule;
      timing[i].ppb = ppb[i];
    }
  }
  counter.SetBeats(beats);
  counter.max_bars = phrase ? beatcount::kPhraseCycleBars : beatcount::kMaxBars;
  if (counter.bar >= counter.max_bars) counter.bar %= counter.max_bars;
}

// 3-character name for the config page box: "x4", "x1", "/16" ...
FLASHMEM const char* BeatCount::OutName() const {
  static char name[4];
  const int ratio = beatcount::kOutRatio[out_ratio];
  snprintf(name, sizeof(name), "%c%d", ratio > 0 ? 'x' : '/', ratio > 0 ? ratio : -ratio);
  return name;
}
