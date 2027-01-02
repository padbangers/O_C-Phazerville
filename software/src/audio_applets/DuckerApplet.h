#pragma once

// Turns the signal down while another one plays. The key is an audio input,
// the other channel of a stereo stage, or a trigger. Key detection and the
// envelope run per sample in the audio engine.

#include <arm_math.h>
#include "extern/f32/AudioStream_F32.h"

namespace ducker {

// 0 = open, 1 = fully ducked. Once started, the attack always completes, so a
// trigger of any length gives the full depth. A new key during the release
// goes down again from where it is.
struct Envelope {
  float level = 0.0f;
  uint32_t hold = 0;
  bool rising = false;

  constexpr void Tick(bool key, float up, uint32_t hold_samples, float down) {
    if (key) {
      rising = level < 1.0f;
      hold = hold_samples;
    }
    if (rising) {
      level += up;
      if (level >= 1.0f) {
        level = 1.0f;
        rising = false;
      }
    } else if (key) {
      // stay down
    } else if (hold) {
      --hold;
    } else if (level > 0.0f) {
      level -= down;
      if (level < 0.0f) level = 0.0f;
    }
  }
};

enum Source : uint8_t { IN_L, IN_R, TRIGGER, CHAIN_L, CHAIN_R, SOURCE_COUNT };

// A channel that is the key itself stays as it is
constexpr bool Ducks(uint8_t source, int channel) {
  return !(source == CHAIN_L && channel == 0) && !(source == CHAIN_R && channel == 1);
}

// attack 4, hold 3, release 2 samples
constexpr Envelope Run(Envelope e, int keyed, int idle, int hold = 3) {
  for (int i = 0; i < keyed; ++i) e.Tick(true, 0.25f, hold, 0.5f);
  for (int i = 0; i < idle; ++i) e.Tick(false, 0.25f, hold, 0.5f);
  return e;
}
static_assert(Run({}, 0, 9).level == 0.0f, "no key, no ducking");
static_assert(Run({}, 1, 0).level == 0.25f && Run({}, 1, 3).level == 1.0f, "a single trigger must complete the attack");
static_assert(Run({}, 1, 6).level == 1.0f && Run({}, 1, 7).level == 0.5f, "release starts after the hold");
static_assert(Run({}, 1, 8).level == 0.0f && Run({}, 1, 99).level == 0.0f, "release ends at zero");
static_assert(Run({}, 50, 3).level == 1.0f && Run({}, 50, 4).level == 0.5f, "stays down as long as the key plays");
static_assert(Run({}, 50, 0, 0).level == 1.0f && Run({}, 51, 0, 0).level == 1.0f, "also without a hold");
static_assert(Run(Run({}, 1, 7), 1, 0).level == 0.75f, "a new key goes on from the current level");
static_assert(Ducks(IN_L, 0) && Ducks(TRIGGER, 1) && !Ducks(CHAIN_L, 0) && Ducks(CHAIN_L, 1) && Ducks(CHAIN_R, 0) && !Ducks(CHAIN_R, 1));

// Inputs: 0, 1 = signal, 2, 3 = audio inputs
class Engine : public AudioStream_F32 {
public:
  Engine() : AudioStream_F32(4, inputQueueArray) {}

  // written by the applet
  volatile uint8_t source = IN_L;
  volatile float threshold = 1.0f, depth_db = 0.0f;
  volatile float up = 1.0f, down = 1.0f; // per sample
  volatile uint32_t hold = 0;
  volatile bool triggered = false;

  float reduction_db() const { return reduction; }

  void update(void) override;

private:
  static constexpr int STEP = 16; // samples between two exact gains
  static_assert(AUDIO_BLOCK_SAMPLES % STEP == 0);

  audio_block_f32_t* inputQueueArray[4];
  Envelope env;
  float peak = 0.0f;
  float gain = 1.0f;
  volatile float reduction = 0.0f;
};

FLASHMEM void Engine::update() {
  audio_block_f32_t* signal[2] = { receiveWritable_f32(0), receiveWritable_f32(1) };
  audio_block_f32_t* input[2] = { receiveReadOnly_f32(2), receiveReadOnly_f32(3) };

  const uint8_t src = source;
  const audio_block_f32_t* key = nullptr;
  switch (src) {
    case IN_L: key = input[0]; break;
    case IN_R: key = input[1]; break;
    case CHAIN_L: key = signal[0]; break;
    case CHAIN_R: key = signal[1]; break;
  }
  bool trig = false;
  if (triggered) {
    triggered = false;
    trig = src == TRIGGER;
  }

  // falls by 1/e in 10 ms, to bridge the gaps between the waves of a low note
  constexpr float fall = 1.0f - 100.0f / AUDIO_SAMPLE_RATE_EXACT;
  const float thr = threshold, u = up, d = down, depth = depth_db;
  const uint32_t h = hold;

  for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i += STEP) {
    for (int k = i; k < i + STEP; ++k) {
      peak *= fall;
      const float x = key ? fabsf(key->data[k]) : 0.0f;
      if (x > peak) peak = x;
      env.Tick(trig || (key && peak > thr), u, h, d);
      trig = false;
    }
    const float target = env.level > 0.0f ? powf(10.0f, -0.05f * depth * env.level) : 1.0f;
    const float slope = (target - gain) / STEP;
    for (int ch = 0; ch < 2; ++ch) {
      if (!signal[ch] || !Ducks(src, ch)) continue;
      for (int k = 0; k < STEP; ++k) signal[ch]->data[i + k] *= gain + slope * (k + 1);
    }
    gain = target;
  }
  reduction = depth * env.level;

  for (int ch = 0; ch < 2; ++ch) {
    if (signal[ch]) {
      AudioStream_F32::transmit(signal[ch], ch);
      AudioStream_F32::release(signal[ch]);
    }
    if (input[ch]) AudioStream_F32::release(input[ch]);
  }
}

} // namespace ducker

class DuckerApplet : public HemisphereAudioAppletF32 {
public:
  const char* applet_name() {
    return "Ducker";
  }

  void Start() override {
    for (int ch = 0; ch < Channels(); ++ch) {
      PatchCableF32(InputF32(), ch, engine, ch);
      PatchCableF32(engine, ch, OutputF32(), ch);
    }
    ForEachChannel(ch) PatchCableF32(OC::AudioIO::InputStream(), ch, engine, 2 + ch);
    SetParams();
  }

  void Unload() override {
    AllowRestart();
  }

  void Controller() override {
    if (trigger.Clock()) engine.triggered = true;
    engine.depth_db = constrain(amount + amount_cv.InF() * MAX_AMOUNT, 0.0f, float(MAX_AMOUNT));
  }

  void View() final;

  void OnButtonPress() override {
    if (CheckEditInputMapPress(
          cursor,
          IndexedInput(KEY_TRIGGER, trigger),
          IndexedInput(AMOUNT_CV, amount_cv)
        ))
      return;
    CursorToggle();
  }

  void OnEncoderMove(int direction) override {
    if (!EditMode()) {
      MoveCursor(cursor, direction, MAX_CURSOR);
      return;
    }
    if (EditSelectedInputMap(direction)) return;
    switch (cursor) {
      case KEY: source = constrain(source + direction, 0, 255); break;
      case KEY_TRIGGER: trigger.ChangeSource(direction); break;
      case THRESHOLD: threshold += direction; break;
      case AMOUNT: amount += direction; break;
      case AMOUNT_CV: amount_cv.ChangeSource(direction); break;
      case ATTACK: attack += direction; break;
      case HOLD: hold += direction * 5; break;
      case RELEASE: release += direction * (release + (direction > 0) > 200 ? 50 : 10); break;
    }
    SetParams();
  }

  void OnDataRequest(std::array<uint64_t, CONFIG_SIZE>& data) override {
    uint16_t trig = trigger.Pack();
    data[0] = PackPackables(source, threshold, amount, attack, hold);
    data[1] = PackPackables(trig, amount_cv, release);
  }

  void OnDataReceive(const std::array<uint64_t, CONFIG_SIZE>& data) override {
    uint16_t trig = 0;
    UnpackPackables(data[0], source, threshold, amount, attack, hold);
    UnpackPackables(data[1], trig, amount_cv, release);
    trigger.Unpack(trig);
    SetParams();
  }

protected:
  void SetHelp() override {}

private:
  static constexpr int MAX_AMOUNT = 60; // dB

  enum Cursor {
    KEY, KEY_TRIGGER, THRESHOLD, AMOUNT, AMOUNT_CV, ATTACK, HOLD, RELEASE,
    MAX_CURSOR = RELEASE
  };
  int8_t cursor = 0;

  uint8_t source = ducker::IN_L;
  int8_t threshold = -24; // dB
  int8_t amount = 18;     // dB
  int16_t attack = 5;     // ms
  int16_t hold = 20;      // ms
  int16_t release = 200;  // ms
  DigitalInputMap trigger;
  CVInputMap amount_cv;

  ducker::Engine engine;

  void SetParams();
};

FLASHMEM void DuckerApplet::SetParams() {
  // a mono stage does not see the other channel
  source = constrain(source, 0, Channels() == STEREO ? ducker::SOURCE_COUNT - 1 : ducker::TRIGGER);
  threshold = constrain(threshold, -60, 0);
  amount = constrain(amount, 0, MAX_AMOUNT);
  attack = constrain(attack, 1, 100);
  hold = constrain(hold, 0, 500);
  release = constrain(release, 10, 2000);

  constexpr float ms = 0.001f * AUDIO_SAMPLE_RATE_EXACT;
  engine.source = source;
  engine.threshold = dbToScalar(threshold);
  engine.up = 1.0f / (attack * ms);
  engine.hold = hold * ms;
  engine.down = 1.0f / (release * ms);
}

FLASHMEM void DuckerApplet::View() {
  static constexpr char names[][5] PROGMEM = { "In L", "In R", "Trig", "Ch L", "Ch R" };
  static constexpr char labels[][4] PROGMEM = { "Key", "Thr", "Amt", "A", "H", "Rel" };

  gfxPrint(1, 15, labels[0]);
  gfxStartCursor(24, 15);
  gfxPrint(names[source]);
  gfxEndCursor(cursor == KEY);
  gfxStartCursor(52, 15);
  gfxPrint(trigger);
  gfxEndCursor(cursor == KEY_TRIGGER, false, trigger.InputName());

  gfxPrint(1, 25, labels[1]);
  gfxStartCursor(24, 25);
  graphics.printf("%3d", threshold);
  gfxEndCursor(cursor == THRESHOLD);

  gfxPrint(1, 35, labels[2]);
  gfxStartCursor(24, 35);
  graphics.printf("%3d", -amount);
  gfxEndCursor(cursor == AMOUNT);
  gfxStartCursor(52, 35);
  gfxPrint(amount_cv);
  gfxEndCursor(cursor == AMOUNT_CV, false, amount_cv.InputName());

  gfxPrint(1, 45, labels[3]);
  gfxStartCursor(7, 45);
  graphics.printf("%3d", attack);
  gfxEndCursor(cursor == ATTACK);
  gfxPrint(32, 45, labels[4]);
  gfxStartCursor(38, 45);
  graphics.printf("%3d", hold);
  gfxEndCursor(cursor == HOLD);

  gfxPrint(1, 55, labels[5]);
  gfxStartCursor(24, 55);
  graphics.printf("%4d", release);
  gfxEndCursor(cursor == RELEASE);

  // how far it is turned down, from the top
  const int h = engine.reduction_db() * 50 / MAX_AMOUNT;
  if (h > 0) gfxRect(61, 14, 2, h);

  gfxDisplayInputMapEditor();
}
