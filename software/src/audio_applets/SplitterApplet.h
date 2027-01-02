#pragma once

// Sends one signal into the left and the right chain at the same time, each
// with its own level: for two effects in parallel. Summer joins them again.

#include "../Audio/AudioVCA_F32.h"
#include "../Audio/AudioMixerF32.h"
#include "../Audio/InterpolatingStreamF32.h"

class SplitterApplet : public HemisphereAudioAppletF32 {
public:
  const char* applet_name() {
    return "Splitter";
  }

  void Start() override {
    ForEachChannel(ch) {
      level_streams[ch].Method(INTERPOLATION_LINEAR);
      level_streams[ch].Acquire();
      vcas[ch].bias(0.0f);
      vcas[ch].rectify(true);
      PatchCableF32(InputF32(), ch, source_mix, ch);
      PatchCableF32(level_streams[ch], 0, vcas[ch], 1);
      PatchCableF32(source_mix, 0, vcas[ch], 0);
      PatchCableF32(vcas[ch], 0, OutputF32(), ch);
    }
    SetParams();
  }

  void Unload() override {
    ForEachChannel(ch) level_streams[ch].Release();
    AllowRestart();
  }

  void Controller() override {
    ForEachChannel(ch)
      level_streams[ch].Push(constrain(level_cv[ch].InF(1.0f), 0.0f, 1.0f));
  }

  void View() final;

  void OnButtonPress() override {
    if (CheckEditInputMapPress(
          cursor,
          IndexedInput(LEVEL_L_CV, level_cv[0]),
          IndexedInput(LEVEL_R_CV, level_cv[1])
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
      case SOURCE: source = constrain(source + direction, 0, 255); break;
      case LEVEL_L: level[0] += direction; break;
      case LEVEL_L_CV: level_cv[0].ChangeSource(direction); break;
      case LEVEL_R: level[1] += direction; break;
      case LEVEL_R_CV: level_cv[1].ChangeSource(direction); break;
    }
    SetParams();
  }

  uint64_t OnDataRequest() override {
    return PackPackables(source, level[0], level[1], level_cv[0], level_cv[1]);
  }

  void OnDataReceive(uint64_t data) override {
    UnpackPackables(data, source, level[0], level[1], level_cv[0], level_cv[1]);
    SetParams();
  }

protected:
  void SetHelp() override {}

private:
  static constexpr int MAX_LEVEL = 12; // dB

  enum Cursor {
    SOURCE, LEVEL_L, LEVEL_L_CV, LEVEL_R, LEVEL_R_CV,
    MAX_CURSOR = LEVEL_R_CV
  };
  int8_t cursor = 0;

  enum Source : uint8_t { LEFT, RIGHT, BOTH, SOURCE_COUNT };
  uint8_t source = LEFT;
  int8_t level[2] = {0, 0}; // dB
  CVInputMap level_cv[2];

  // in the order of the signal: objects update in construction order
  AudioMixerF32<2> source_mix;
  std::array<InterpolatingStreamF32<>, 2> level_streams;
  std::array<AudioVCA_F32, 2> vcas;

  void SetParams();
};

FLASHMEM void SplitterApplet::SetParams() {
  source = constrain(source, 0, SOURCE_COUNT - 1);
  // both: the average, so that the same signal on both sides keeps its level
  source_mix.gain(0, source == BOTH ? 0.5f : source == LEFT);
  source_mix.gain(1, source == BOTH ? 0.5f : source == RIGHT);
  ForEachChannel(ch) {
    level[ch] = constrain(level[ch], LVL_MIN_DB - 1, MAX_LEVEL);
    vcas[ch].level(level[ch] < LVL_MIN_DB ? 0.0f : level[ch] ? dbToScalar(level[ch]) : 1.0f);
  }
}

FLASHMEM void SplitterApplet::View() {
  static constexpr char names[][6] PROGMEM = { "Left", "Right", "L+R" };
  static constexpr char from[] PROGMEM = "From";
  gfxPrint(1, 15, from);
  gfxStartCursor(31, 15);
  gfxPrint(names[source]);
  gfxEndCursor(cursor == SOURCE);

  ForEachChannel(ch) {
    const int y = 45 + 10 * ch;
    gfxPrint(1, y, ch ? "R" : "L");
    gfxStartCursor(13, y);
    gfxPrintDb(level[ch]);
    gfxEndCursor(cursor == LEVEL_L + 2 * ch);
    gfxStartCursor(50, y);
    gfxPrint(level_cv[ch]);
    gfxEndCursor(cursor == LEVEL_L_CV + 2 * ch, false, level_cv[ch].InputName());
  }

  // one line becomes two
  gfxLine(31, 27, 31, 32);
  gfxLine(15, 32, 47, 32);
  gfxLine(15, 32, 15, 40);
  gfxLine(47, 32, 47, 40);

  gfxDisplayInputMapEditor();
}
