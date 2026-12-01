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
 * OctopusEngine.h
 *
 * Eight free-running triangle LFOs sharing one global rate.
 * LFO 1 is the fastest, LFO 8 the slowest. The spacing between neighbours is
 * irregular and not an integer ratio, so the pattern practically never repeats.
 *
 * No hardware dependencies: this header compiles on the host for unit tests.
 * It deliberately avoids libm (exp2, fmod, ...): on Teensy 4 any newly linked
 * library code lands in RAM1, which is nearly full. All constants are
 * precomputed; the host tests verify them against the defining formulas.
 *
 * Process() and SetRate() are meant to be called from the same context (the ISR).
 */

#pragma once

#include <stdint.h>

namespace octopus {

static constexpr int kNumLfos = 8;

// Rate is set in steps of 1/16 octave, +-4 octaves around the base frequencies.
static constexpr int kRateStepsPerOctave = 16;
static constexpr int kRateRangeOctaves = 4;
static constexpr int kRateMin = -kRateRangeOctaves * kRateStepsPerOctave;
static constexpr int kRateMax = kRateRangeOctaves * kRateStepsPerOctave;

// Spacing between neighbouring LFOs in octaves (sum = 9.87 octaves).
// With the +-4 octave rate range this spans ~160 Hz (LFO 1, max rate)
// down to a ~25 minute cycle (LFO 8, min rate).
static constexpr float kGapOctaves[kNumLfos - 1] = {
  1.37f, 1.46f, 1.39f, 1.43f, 1.41f, 1.44f, 1.37f
};

// Base frequencies at rate 0: 10 Hz * 2^-(sum of gaps above). Precomputed.
static constexpr float kBaseFreqHz[kNumLfos] = {
  1.000000000e+01f, 3.868912484e+00f, 1.406323106e+00f, 5.366033978e-01f,
  1.991500980e-01f, 7.494250932e-02f, 2.762135864e-02f, 1.068646193e-02f
};

// 2^(k/16) for k = 0..15. Precomputed.
static constexpr double kRateFraction[kRateStepsPerOctave] = {
  1.0, 1.0442737824274138, 1.0905077326652577, 1.1387886347566916,
  1.189207115002721, 1.241857812073484, 1.2968395546510096, 1.3542555469368927,
  1.4142135623730951, 1.4768261459394993, 1.5422108254079407, 1.6104903319492543,
  1.681792830507429, 1.7562521603732995, 1.8340080864093424, 1.9152065613971474
};

// Decorrelated start phases: frac((i+1) * golden ratio) * 2^32. Precomputed.
static constexpr uint32_t kStartPhase[kNumLfos] = {
  0x9E3779B9u, 0x3C6EF372u, 0xDAA66D2Cu, 0x78DDE6E5u,
  0x1715609Fu, 0xB54CDA58u, 0x53845412u, 0xF1BBCDCBu
};

class Engine {
public:
  void Init(float sample_rate_hz) {
    sample_rate_ = sample_rate_hz;
    for (int i = 0; i < kNumLfos; ++i) {
      phase_[i] = static_cast<uint64_t>(kStartPhase[i]) << 32;
    }
    applied_rate_ = kRateMax + 1; // force recalculation
    SetRate(0);
  }

  // Rate in 1/16 octave steps, clamped to [kRateMin, kRateMax].
  void SetRate(int rate) {
    rate = ClampRate(rate);
    if (rate == applied_rate_) return;
    applied_rate_ = rate;

    const double samples_to_phase = kPhaseScale / sample_rate_;
    const double multiplier = RateMultiplier(rate);
    for (int i = 0; i < kNumLfos; ++i) {
      inc_[i] = static_cast<uint64_t>(kBaseFreqHz[i] * multiplier * samples_to_phase);
    }
  }

  // Advance all LFOs by one sample.
  void Process() {
    for (int i = 0; i < kNumLfos; ++i) phase_[i] += inc_[i];
  }

  // Triangle output, full scale int32 (-2^31 .. 2^31-1).
  int32_t Bipolar(int i) const {
    return Triangle(static_cast<uint32_t>(phase_[i] >> 32));
  }

  uint32_t Phase(int i) const { return static_cast<uint32_t>(phase_[i] >> 32); }

  // Frequency of LFO i at the given rate (for display and tests).
  static float Frequency(int i, int rate) {
    return static_cast<float>(kBaseFreqHz[i] * RateMultiplier(ClampRate(rate)));
  }

  // Phase 0 -> minimum, 1/4 -> zero, 1/2 -> maximum, 3/4 -> zero.
  static int32_t Triangle(uint32_t p) {
    // rising half: 0 -> max, falling half: max -> 0
    const uint32_t u = (p & 0x80000000u) ? ~(p << 1) : (p << 1);
    return static_cast<int32_t>(u ^ 0x80000000u);
  }

  static int ClampRate(int rate) {
    return rate < kRateMin ? kRateMin : (rate > kRateMax ? kRateMax : rate);
  }

  // 2^(rate/16), exact for every step, without libm.
  static double RateMultiplier(int rate) {
    // floor division by 16, also for negative values
    const int octave = (rate >= 0) ? (rate / kRateStepsPerOctave)
                                   : -((-rate + kRateStepsPerOctave - 1) / kRateStepsPerOctave);
    const int step = rate - octave * kRateStepsPerOctave; // 0..15
    double m = kRateFraction[step];
    for (int o = 0; o < octave; ++o) m *= 2.0;
    for (int o = 0; o > octave; --o) m *= 0.5;
    return m;
  }

private:
  static constexpr double kPhaseScale = 18446744073709551616.0; // 2^64

  float sample_rate_ = 16666.0f;
  uint64_t phase_[kNumLfos] = {};
  uint64_t inc_[kNumLfos] = {};
  int applied_rate_ = 0;
};

} // namespace octopus
