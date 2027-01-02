#pragma once

// Mixes the left and the right chain into one signal, which goes to both
// outputs. The default levels undo a Splitter.

#include "../Audio/AudioVCA_F32.h"
#include "../Audio/AudioMixerF32.h"
#include "../Audio/InterpolatingStreamF32.h"

class SummerApplet : public HemisphereAudioAppletF32 {
public:
  const char* applet_name() {
    return "Summer";
  }

  void Start() override {
    ForEachChannel(ch) {
      level_streams[ch].Method(INTERPOLATION_LINEAR);
      level_streams[ch].Acquire();
      vcas[ch].bias(0.0f);
      vcas[ch].rectify(true);
      PatchCableF32(InputF32(), ch, vcas[ch], 0);
      PatchCableF32(level_streams[ch], 0, vcas[ch], 1);
      PatchCableF32(vcas[ch], 0, sum, ch);
      PatchCableF32(sum, 0, OutputF32(), ch);
      sum.gain(ch, 1.0f);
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
      case LEVEL_L: level[0] += direction; break;
      case LEVEL_L_CV: level_cv[0].ChangeSource(direction); break;
      case LEVEL_R: level[1] += direction; break;
      case LEVEL_R_CV: level_cv[1].ChangeSource(direction); break;
    }
    SetParams();
  }

  uint64_t OnDataRequest() override {
    return PackPackables(level[0], level[1], level_cv[0], level_cv[1]);
  }

  void OnDataReceive(uint64_t data) override {
    UnpackPackables(data, level[0], level[1], level_cv[0], level_cv[1]);
    SetParams();
  }

protected:
  void SetHelp() override {}

private:
  static constexpr int MAX_LEVEL = 12; // dB

  enum Cursor {
    LEVEL_L, LEVEL_L_CV, LEVEL_R, LEVEL_R_CV,
    MAX_CURSOR = LEVEL_R_CV
  };
  int8_t cursor = 0;

  int8_t level[2] = {-6, -6}; // dB
  CVInputMap level_cv[2];

  // in the order of the signal: objects update in construction order
  std::array<InterpolatingStreamF32<>, 2> level_streams;
  std::array<AudioVCA_F32, 2> vcas;
  AudioMixerF32<2> sum;

  void SetParams();
};

FLASHMEM void SummerApplet::SetParams() {
  ForEachChannel(ch) {
    level[ch] = constrain(level[ch], LVL_MIN_DB - 1, MAX_LEVEL);
    vcas[ch].level(level[ch] < LVL_MIN_DB ? 0.0f : level[ch] ? dbToScalar(level[ch]) : 1.0f);
  }
}

FLASHMEM void SummerApplet::View() {
  ForEachChannel(ch) {
    const int y = 15 + 10 * ch;
    gfxPrint(1, y, ch ? "R" : "L");
    gfxStartCursor(13, y);
    gfxPrintDb(level[ch]);
    gfxEndCursor(cursor == LEVEL_L + 2 * ch);
    gfxStartCursor(50, y);
    gfxPrint(level_cv[ch]);
    gfxEndCursor(cursor == LEVEL_L_CV + 2 * ch, false, level_cv[ch].InputName());
  }

  // two lines become one
  gfxLine(15, 37, 15, 45);
  gfxLine(47, 37, 47, 45);
  gfxLine(15, 45, 47, 45);
  gfxLine(31, 45, 31, 52);
  static constexpr char both[] PROGMEM = "L+R";
  gfxPrint(22, 55, both);

  gfxDisplayInputMapEditor();
}
