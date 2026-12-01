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
 * Milestone 1: FREE mode only.
 *   Left encoder:  rate (1/16 octave steps, +-4 octaves)
 *   Outputs A-H:   LFO 1 (fastest) .. LFO 8 (slowest), +-5V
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
  OC_APP_INTERFACE_DECLARE(AppOctopus, sizeof(int16_t));

  // +-5V peak
  static constexpr int kOutputAmplitude = 5 * ONE_OCTAVE;

  // bar display geometry
  static constexpr int kBarTop = 12;
  static constexpr int kBarHalfHeight = 19;
  static constexpr int kBarCenterY = kBarTop + kBarHalfHeight;
  static constexpr int kBarPitch = 16;
  static constexpr int kBarWidth = 10;

  void Start();
  void Resume() { }

  // ISR context
  void Controller() {
    engine_.SetRate(rate_);
    engine_.Process();
    for (int i = 0; i < octopus::kNumLfos; ++i) {
      out_values_[i] = ScaleToOutput(engine_.Bipolar(i));
    }
  }

  void View() const;

private:
  octopus::Engine engine_;
  int rate_ = 0;
  int32_t out_values_[octopus::kNumLfos] = {};

  static int32_t ScaleToOutput(int32_t bipolar) {
    const int32_t v = static_cast<int32_t>(
        (static_cast<int64_t>(bipolar) * kOutputAmplitude) >> 31);
    return constrain(v, HEMISPHERE_MIN_CV, HEMISPHERE_MAX_CV);
  }

  void DrawBars() const;
  void DrawRateInfo() const;
  static int FormatRate(char *buf, float hz);
};

FLASHMEM void AppOctopus::Start() {
  engine_.Init(OC_CORE_ISR_FREQ);
  rate_ = 0;
  for (int i = 0; i < octopus::kNumLfos; ++i) out_values_[i] = 0;
}

FLASHMEM void AppOctopus::Init() {
  BaseStart();
}

FLASHMEM size_t AppOctopus::SaveAppData(util::StreamBufferWriter &stream_buffer) const {
  const int16_t r = static_cast<int16_t>(rate_);
  stream_buffer.Write(r);
  return stream_buffer.written();
}

FLASHMEM size_t AppOctopus::RestoreAppData(util::StreamBufferReader &stream_buffer) {
  int16_t r = 0;
  stream_buffer.Read(r);
  rate_ = octopus::Engine::ClampRate(r);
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
}

FLASHMEM void AppOctopus::DrawDebugInfo() const { }

FLASHMEM void AppOctopus::DrawMenu() const { BaseView(); }

FLASHMEM void AppOctopus::View() const {
  gfxHeader("Octopus");
  gfxPrint(128 - 6 * 4, 1, "FREE");
  DrawBars();
  DrawRateInfo();
}

FLASHMEM void AppOctopus::DrawScreensaver() const {
  DrawBars();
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
FLASHMEM void AppOctopus::DrawRateInfo() const {
  char buf[16];
  FormatRate(buf, octopus::Engine::Frequency(0, rate_));
  gfxPrint(1, 55, buf);
  const int len = FormatRate(buf, octopus::Engine::Frequency(octopus::kNumLfos - 1, rate_));
  gfxPrint(128 - 6 * len, 55, buf);
}

// Hz from 1 Hz upwards, otherwise cycle time as "1.6s", "42s" or "1m34s".
// Writes at most 9 chars + terminator. Returns the length.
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
    } else {
      const int s = static_cast<int>(seconds + 0.5f);
      if (s < 60) {
        p = OctopusAppendUint(p, s, 1);
      } else {
        p = OctopusAppendUint(p, s / 60, 1);
        *p++ = 'm';
        p = OctopusAppendUint(p, s % 60, 2);
      }
    }
    p = OctopusAppendStr(p, "s");
  }
  *p = '\0';
  return static_cast<int>(p - buf);
}

FLASHMEM void AppOctopus::HandleButtonEvent(const UI::Event &) { }

FLASHMEM void AppOctopus::HandleEncoderEvent(const UI::Event &event) {
  if (OC::CONTROL_ENCODER_L == event.control) {
    rate_ = octopus::Engine::ClampRate(rate_ + event.value);
  }
}
