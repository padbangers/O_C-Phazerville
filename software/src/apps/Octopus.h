// Copyright (c) 2026, Octopus contributors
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

/*
 * Octopus - eight free-running triangle LFOs on one global rate.
 *
 * Main page:
 *   Left encoder:       rate (1/16 octave steps, +-4 octaves)
 *   Left encoder push:  drift on/off ("Drift" box at the bottom)
 *   Right encoder push: setup page
 *   Outputs A-H:        LFO 1 (fastest) .. LFO 8 (slowest), +-5V
 *
 * Setup page (left encoder: select, right encoder: change, right push: back):
 *   CV In      rate CV input (1V = 1 octave), Off / CV1..CV8
 *   CV Atten   attenuverter for the rate CV, -100..+100 %
 *   Hold below LFOs stop while the attenuated CV is below this voltage
 *   Drift      fixed detune + slow random walk, 0..100 %
 *
 * Outputs are written straight to the hardware frame at the end of Process(),
 * so the shared Hemisphere output attenuation/slew settings don't apply here,
 * and Octopus never modifies any shared Hemisphere/Quadrants state.
 *
 * Memory: on T4.1 RAM1 (code) is nearly full. Only the ISR path (Process,
 * Controller) stays in RAM; everything else is FLASHMEM.
 */

#include "OctopusEngine.h"

OC_APP_CLASS(AppOctopus, TWOCCS("OP"), "Octopus", "8x LFO"),
  public HSApplication {
public:
  // 16 bytes, versioned, with room for later settings (see SaveAppData)
  OC_APP_INTERFACE_DECLARE(AppOctopus, 16);

  // encoder rate: 1/16 octave steps, +-4 octaves
  static constexpr int kRateStepsPerOctave = 16;
  static constexpr int kRateMin = -4 * kRateStepsPerOctave;
  static constexpr int kRateMax = 4 * kRateStepsPerOctave;
  static constexpr int kPitchPerRateStep = octopus::kPitchPerOctave / kRateStepsPerOctave;

  // +-5V peak
  static constexpr int kOutputAmplitude = 5 * ONE_OCTAVE;

  // hold threshold in 0.5V steps (1..12 -> -0.5V..-6.0V), 0 = off
  static constexpr int kHoldMax = 12;
  static constexpr int kHoldStep = ONE_OCTAVE / 2;
  static constexpr int kHoldHysteresis = ONE_OCTAVE / 20; // 50 mV

  // defaults
  static constexpr int kDefaultCvInput = 1;  // CV1
  static constexpr int kDefaultAtten = 100;  // %
  static constexpr int kDefaultHold = 8;     // -4.0V
  static constexpr int kDefaultDrift = 25;   // %

  static constexpr uint8_t kStorageVersion = 1;

  // bar display geometry
  static constexpr int kBarTop = 12;
  static constexpr int kBarHalfHeight = 19;
  static constexpr int kBarCenterY = kBarTop + kBarHalfHeight;
  static constexpr int kBarPitch = 16;
  static constexpr int kBarWidth = 10;

  enum SetupItem { SETUP_CV_INPUT, SETUP_CV_ATTEN, SETUP_HOLD, SETUP_DRIFT, SETUP_ITEM_COUNT };

  void Start();
  void Resume() { }

  // ISR context
  void Controller() {
    int32_t cv = 0;
    const int in = cv_input_;
    if (in > 0 && in <= ADC_CHANNEL_COUNT) {
      cv = frame.In(in - 1) * cv_atten_ / 100;
    }
    cv_value_ = cv;

    const int hold = hold_;
    if (hold > 0) {
      const int32_t threshold = -hold * kHoldStep;
      if (!holding_ && cv <= threshold) holding_ = true;
      else if (holding_ && cv > threshold + kHoldHysteresis) holding_ = false;
    } else {
      holding_ = false;
    }

    engine_.SetFrozen(holding_);
    engine_.SetDrift(drift_enabled_ ? drift_ : 0);
    engine_.SetPitch(rate_ * kPitchPerRateStep + cv);
    engine_.Process();
    for (int i = 0; i < octopus::kNumLfos; ++i) {
      out_values_[i] = ScaleToOutput(engine_.Bipolar(i));
    }
  }

  void View() const;

private:
  octopus::Engine engine_;

  // settings (written by UI, read by ISR; all word-sized)
  int rate_ = 0;
  int cv_input_ = kDefaultCvInput;
  int cv_atten_ = kDefaultAtten;
  int hold_ = kDefaultHold;
  int drift_ = kDefaultDrift;
  bool drift_enabled_ = true;

  // UI state
  bool setup_page_ = false;
  int setup_cursor_ = 0;

  // ISR state
  bool holding_ = false;
  int32_t cv_value_ = 0;
  int32_t out_values_[octopus::kNumLfos] = {};

  static int32_t ScaleToOutput(int32_t bipolar) {
    const int32_t v = static_cast<int32_t>(
        (static_cast<int64_t>(bipolar) * kOutputAmplitude) >> 31);
    return constrain(v, HEMISPHERE_MIN_CV, HEMISPHERE_MAX_CV);
  }

  void SetDefaults();
  void DrawMainPage() const;
  void DrawSetupPage() const;
  void DrawBars() const;
  void DrawRateInfo() const;
  void ChangeSetting(int item, int direction);
  static int FormatRate(char *buf, float hz);
};

FLASHMEM void AppOctopus::SetDefaults() {
  rate_ = 0;
  cv_input_ = kDefaultCvInput;
  cv_atten_ = kDefaultAtten;
  hold_ = kDefaultHold;
  drift_ = kDefaultDrift;
  drift_enabled_ = true;
}

FLASHMEM void AppOctopus::Start() {
  SetDefaults();
  holding_ = false;
  cv_value_ = 0;
  setup_page_ = false;
  setup_cursor_ = 0;
  for (int i = 0; i < octopus::kNumLfos; ++i) out_values_[i] = 0;
  engine_.Init(OC_CORE_ISR_FREQ);
}

FLASHMEM void AppOctopus::Init() {
  BaseStart();
}

// Layout (16 bytes): version, rate (int16), cv input, cv atten (int8),
// hold, drift, drift disabled (0 = drift on), 8 reserved bytes (zero).
FLASHMEM size_t AppOctopus::SaveAppData(util::StreamBufferWriter &stream_buffer) const {
  stream_buffer.Write(kStorageVersion);
  stream_buffer.Write(static_cast<int16_t>(rate_));
  stream_buffer.Write(static_cast<uint8_t>(cv_input_));
  stream_buffer.Write(static_cast<int8_t>(cv_atten_));
  stream_buffer.Write(static_cast<uint8_t>(hold_));
  stream_buffer.Write(static_cast<uint8_t>(drift_));
  stream_buffer.Write(static_cast<uint8_t>(drift_enabled_ ? 0 : 1));
  const uint8_t reserved = 0;
  for (int i = 0; i < 8; ++i) stream_buffer.Write(reserved);
  return stream_buffer.written();
}

FLASHMEM size_t AppOctopus::RestoreAppData(util::StreamBufferReader &stream_buffer) {
  uint8_t version = 0;
  int16_t rate = 0;
  uint8_t cv_input = 0;
  int8_t cv_atten = 0;
  uint8_t hold = 0;
  uint8_t drift = 0;
  uint8_t drift_disabled = 0;
  uint8_t reserved = 0;
  stream_buffer.Read(version);
  stream_buffer.Read(rate);
  stream_buffer.Read(cv_input);
  stream_buffer.Read(cv_atten);
  stream_buffer.Read(hold);
  stream_buffer.Read(drift);
  stream_buffer.Read(drift_disabled);
  for (int i = 0; i < 8; ++i) stream_buffer.Read(reserved);

  if (version == kStorageVersion) {
    rate_ = constrain(static_cast<int>(rate), kRateMin, kRateMax);
    cv_input_ = constrain(static_cast<int>(cv_input), 0, ADC_CHANNEL_COUNT);
    cv_atten_ = constrain(static_cast<int>(cv_atten), -100, 100);
    hold_ = constrain(static_cast<int>(hold), 0, kHoldMax);
    drift_ = constrain(static_cast<int>(drift), 0, 100);
    drift_enabled_ = (drift_disabled == 0);
  } else {
    SetDefaults();
  }
  return stream_buffer.read();
}

// ISR context: run the engine, then write the LFOs straight to the hardware
// frame (after HS::frame.Send, so shared HS atten/slew don't apply).
void AppOctopus::Process(OC::IOFrame *ioframe) {
  BaseController(ioframe);
  for (int ch = 0; ch < DAC_CHANNEL_COUNT && ch < octopus::kNumLfos; ++ch) {
    ioframe->outputs.set_pitch_value(ch, out_values_[ch]);
  }
}

FLASHMEM void AppOctopus::HandleAppEvent(OC::AppEvent event) {
  if (event == OC::APP_EVENT_RESUME) Resume();
}

FLASHMEM void AppOctopus::Loop() { }

FLASHMEM void AppOctopus::GetIOConfig(OC::IOConfig &ioconfig) const {
  static const char * const kNames[octopus::kNumLfos] = {
    "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "LFO 7", "LFO 8"
  };
  for (int ch = 0; ch < DAC_CHANNEL_COUNT && ch < octopus::kNumLfos; ++ch) {
    ioconfig.outputs[ch].set(kNames[ch], OC::OUTPUT_MODE_PITCH);
  }
  if (cv_input_ > 0 && cv_input_ <= ADC_CHANNEL_COUNT) {
    ioconfig.cv[cv_input_ - 1].set("Rate");
  }
}

FLASHMEM void AppOctopus::DrawDebugInfo() const { }

FLASHMEM void AppOctopus::DrawMenu() const { BaseView(); }

FLASHMEM void AppOctopus::View() const {
  if (setup_page_) DrawSetupPage();
  else DrawMainPage();
}

FLASHMEM void AppOctopus::DrawScreensaver() const {
  DrawBars();
}

FLASHMEM void AppOctopus::DrawMainPage() const {
  gfxHeader("Octopus");
  gfxPrint(128 - 6 * 4, 1, holding_ ? "HOLD" : "FREE");
  DrawBars();
  DrawRateInfo();
}

FLASHMEM void AppOctopus::DrawSetupPage() const {
  gfxHeader("Octopus Setup");
  static const char * const kLabels[SETUP_ITEM_COUNT] = {
    "CV In", "CV Atten", "Hold below", "Drift"
  };
  char buf[12];
  for (int item = 0; item < SETUP_ITEM_COUNT; ++item) {
    const int y = 14 + item * 10;
    gfxPrint(1, y, kLabels[item]);

    char *p = buf;
    switch (item) {
      case SETUP_CV_INPUT:
        if (cv_input_ == 0) { *p++ = 'O'; *p++ = 'f'; *p++ = 'f'; }
        else { *p++ = 'C'; *p++ = 'V'; *p++ = static_cast<char>('0' + cv_input_); }
        break;
      case SETUP_CV_ATTEN: {
        const int a = cv_atten_;
        *p++ = (a < 0) ? '-' : '+';
        const int abs_a = (a < 0) ? -a : a;
        if (abs_a >= 100) *p++ = static_cast<char>('0' + abs_a / 100);
        if (abs_a >= 10) *p++ = static_cast<char>('0' + (abs_a / 10) % 10);
        *p++ = static_cast<char>('0' + abs_a % 10);
        *p++ = '%';
        break;
      }
      case SETUP_HOLD:
        if (hold_ == 0) { *p++ = 'O'; *p++ = 'f'; *p++ = 'f'; }
        else {
          // hold_ * 0.5V -> "-X.YV"
          *p++ = '-';
          *p++ = static_cast<char>('0' + hold_ / 2);
          *p++ = '.';
          *p++ = (hold_ & 1) ? '5' : '0';
          *p++ = 'V';
        }
        break;
      case SETUP_DRIFT: {
        const int d = drift_;
        if (d >= 100) *p++ = '1';
        if (d >= 10) *p++ = static_cast<char>('0' + (d / 10) % 10);
        *p++ = static_cast<char>('0' + d % 10);
        *p++ = '%';
        break;
      }
      default: break;
    }
    *p = '\0';
    gfxPrint(127 - 6 * static_cast<int>(p - buf), y, buf);

    if (item == setup_cursor_) gfxInvert(0, y - 1, 128, 9);
  }

  // live view of the (attenuated) rate CV
  gfxPrint(1, 55, "CV ");
  gfxPrintVoltage(cv_value_);
  if (holding_) gfxPrint(128 - 6 * 4, 55, "HOLD");
}

FLASHMEM void AppOctopus::DrawBars() const {
  gfxDottedLine(0, kBarCenterY, 127, kBarCenterY, 3);
  for (int i = 0; i < octopus::kNumLfos; ++i) {
    const int x = i * kBarPitch + (kBarPitch - kBarWidth) / 2;
    const int h = static_cast<int>(
        (static_cast<int64_t>(engine_.Bipolar(i)) * kBarHalfHeight) >> 31);
    if (h > 0) gfxRect(x, kBarCenterY - h, kBarWidth, h);
    else if (h < 0) gfxRect(x, kBarCenterY + 1, kBarWidth, -h);
    gfxLine(x, kBarCenterY, x + kBarWidth - 1, kBarCenterY);
  }
}

// fastest LFO frequency on the left, slowest LFO cycle time on the right
// (effective rate incl. CV, without drift), drift state in the middle.
// Widths: rates are at most 6 chars (x 1..37 and 91..127), "Drift" box x 47..80.
FLASHMEM void AppOctopus::DrawRateInfo() const {
  char buf[16];
  const int32_t pitch = engine_.pitch();
  FormatRate(buf, octopus::Engine::Frequency(0, pitch));
  gfxPrint(1, 55, buf);
  const int len = FormatRate(buf, octopus::Engine::Frequency(octopus::kNumLfos - 1, pitch));
  gfxPrint(128 - 6 * len, 55, buf);

  gfxPrint(49, 55, "Drift");
  if (drift_enabled_) gfxInvert(47, 54, 34, 10);
}

// Appends a non-negative integer with at least min_digits digits (zero padded).
FLASHMEM static char *OctopusAppendUint(char *p, int v, int min_digits) {
  char tmp[10];
  int n = 0;
  do { tmp[n++] = static_cast<char>('0' + v % 10); v /= 10; } while (v > 0 && n < 10);
  while (n < min_digits && n < 10) tmp[n++] = '0';
  while (n) *p++ = tmp[--n];
  return p;
}

FLASHMEM static char *OctopusAppendStr(char *p, const char *s) {
  while (*s) *p++ = *s++;
  return p;
}

// Hz from 1 Hz upwards, otherwise cycle time as "1.6s", "42s", "1m34s" or "26h40m".
// Writes at most 9 chars + terminator. Returns the length.
FLASHMEM int AppOctopus::FormatRate(char *buf, float hz) {
  char *p = buf;
  if (hz >= 1.0f) {
    const int tenths = static_cast<int>(hz * 10.0f + 0.5f);
    p = OctopusAppendUint(p, tenths / 10, 1);
    if (tenths < 1000) { *p++ = '.'; p = OctopusAppendUint(p, tenths % 10, 1); }
    p = OctopusAppendStr(p, "Hz");
  } else {
    const float seconds = (hz > 0.0f) ? 1.0f / hz : 0.0f;
    if (seconds < 10.0f) {
      const int tenths = static_cast<int>(seconds * 10.0f + 0.5f);
      p = OctopusAppendUint(p, tenths / 10, 1);
      *p++ = '.';
      p = OctopusAppendUint(p, tenths % 10, 1);
      p = OctopusAppendStr(p, "s");
    } else {
      const int s = static_cast<int>(seconds + 0.5f);
      if (s < 60) {
        p = OctopusAppendUint(p, s, 1);
        p = OctopusAppendStr(p, "s");
      } else if (s < 3600) {
        p = OctopusAppendUint(p, s / 60, 1);
        *p++ = 'm';
        p = OctopusAppendUint(p, s % 60, 2);
        p = OctopusAppendStr(p, "s");
      } else {
        const int m = s / 60;
        p = OctopusAppendUint(p, m / 60, 1);
        *p++ = 'h';
        p = OctopusAppendUint(p, m % 60, 2);
        p = OctopusAppendStr(p, "m");
      }
    }
  }
  *p = '\0';
  return static_cast<int>(p - buf);
}

FLASHMEM void AppOctopus::ChangeSetting(int item, int direction) {
  switch (item) {
    case SETUP_CV_INPUT: cv_input_ = constrain(cv_input_ + direction, 0, ADC_CHANNEL_COUNT); break;
    case SETUP_CV_ATTEN: cv_atten_ = constrain(cv_atten_ + direction, -100, 100); break;
    case SETUP_HOLD:     hold_ = constrain(hold_ + direction, 0, kHoldMax); break;
    case SETUP_DRIFT:    drift_ = constrain(drift_ + direction, 0, 100); break;
    default: break;
  }
}

FLASHMEM void AppOctopus::HandleButtonEvent(const UI::Event &event) {
  if (UI::EVENT_BUTTON_PRESS != event.type) return;
  if (OC::CONTROL_BUTTON_R == event.control) {
    setup_page_ = !setup_page_;
  } else if (OC::CONTROL_BUTTON_L == event.control && !setup_page_) {
    drift_enabled_ = !drift_enabled_;
  }
}

FLASHMEM void AppOctopus::HandleEncoderEvent(const UI::Event &event) {
  if (setup_page_) {
    if (OC::CONTROL_ENCODER_L == event.control) {
      setup_cursor_ = constrain(setup_cursor_ + event.value, 0, SETUP_ITEM_COUNT - 1);
    } else if (OC::CONTROL_ENCODER_R == event.control) {
      ChangeSetting(setup_cursor_, event.value);
    }
  } else {
    if (OC::CONTROL_ENCODER_L == event.control) {
      rate_ = constrain(rate_ + event.value, kRateMin, kRateMax);
    }
  }
}
