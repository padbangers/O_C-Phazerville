// Host unit tests for OctopusEngine.h
// Build & run:  ./run_tests.sh   (from this directory)

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include "OctopusEngine.h"

using namespace octopus;

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...) do { \
  ++checks; \
  if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static bool near_rel(double a, double b, double rel) {
  return std::fabs(a - b) <= std::fabs(b) * rel;
}

static constexpr float kSR = 16666.0f;
static constexpr int kOct = kPitchPerOctave;

static uint32_t phase_dist(uint32_t a, uint32_t b); // defined with the SyncClock tests

static void test_precomputed_tables() {
  // base frequencies = 10 Hz * 2^-(sum of gaps)
  double oct = 0.0;
  for (int i = 0; i < kNumLfos; ++i) {
    if (i > 0) oct += kGapOctaves[i - 1];
    const double expected = 10.0 * std::exp2(-oct);
    CHECK(near_rel(kBaseFreqHz[i], expected, 1e-6), "kBaseFreqHz[%d] = %.9g, expected %.9g", i, kBaseFreqHz[i], expected);
  }
  // start phases = frac((i+1) * golden ratio) * 2^32
  for (int i = 0; i < kNumLfos; ++i) {
    const uint32_t expected = static_cast<uint32_t>(std::fmod((i + 1) * 0.6180339887498949, 1.0) * 4294967296.0);
    CHECK(kStartPhase[i] == expected, "kStartPhase[%d] = 0x%08X, expected 0x%08X", i, kStartPhase[i], expected);
  }
  // static detune pattern within [-1, 1]
  for (int i = 0; i < kNumLfos; ++i) {
    CHECK(kStaticDetune[i] >= -1.0f && kStaticDetune[i] <= 1.0f, "kStaticDetune[%d] = %f", i, kStaticDetune[i]);
  }
}

static void test_pitch_multiplier() {
  // every single pitch value in range (and beyond) against exp2
  double worst = 0.0;
  for (int32_t p = kPitchMin - 2000; p <= kPitchMax + 2000; ++p) {
    const double expected = std::exp2(static_cast<double>(p) / kOct);
    const double got = Engine::PitchMultiplier(p);
    const double rel = std::fabs(got - expected) / expected;
    if (rel > worst) worst = rel;
    if (rel > 1e-9) { CHECK(false, "PitchMultiplier(%d) = %.17g, expected %.17g", p, got, expected); break; }
  }
  ++checks;
  std::printf("  PitchMultiplier worst relative error: %.3g\n", worst);
}

static void test_frequencies() {
  CHECK(near_rel(Engine::Frequency(0, 0), 10.0, 1e-6), "LFO1 @0 = %f", Engine::Frequency(0, 0));
  const double f8 = 10.0 * std::exp2(-9.87);
  CHECK(near_rel(Engine::Frequency(7, 0), f8, 1e-5), "LFO8 @0 = %f, expected %f", Engine::Frequency(7, 0), f8);

  // strictly decreasing, no integer ratios between neighbours
  for (int i = 1; i < kNumLfos; ++i) {
    const double r = Engine::Frequency(i - 1, 0) / Engine::Frequency(i, 0);
    CHECK(r > 2.0 && r < 3.0, "ratio %d/%d = %f", i, i + 1, r);
    CHECK(std::fabs(r - std::round(r)) > 0.2, "ratio %d/%d too close to integer: %f", i, i + 1, r);
  }

  // encoder range +-4 octaves: ~160 Hz top, ~25 min bottom
  CHECK(near_rel(Engine::Frequency(0, 4 * kOct), 160.0, 1e-5), "LFO1 @+4oct = %f", Engine::Frequency(0, 4 * kOct));
  const double period8 = 1.0 / Engine::Frequency(7, -4 * kOct);
  CHECK(period8 > 24.0 * 60 && period8 < 26.0 * 60, "LFO8 @-4oct period = %f s", period8);

  // overall limits incl. CV: +5 / -10 octaves
  CHECK(near_rel(Engine::Frequency(0, kPitchMax), 320.0, 1e-5), "LFO1 @max = %f", Engine::Frequency(0, kPitchMax));
  CHECK(Engine::Frequency(0, kPitchMax + 5000) == Engine::Frequency(0, kPitchMax), "Frequency clamps high");
  CHECK(Engine::Frequency(7, kPitchMin - 5000) == Engine::Frequency(7, kPitchMin), "Frequency clamps low");
  CHECK(Engine::ClampPitch(kPitchMax + 1) == kPitchMax && Engine::ClampPitch(kPitchMin - 1) == kPitchMin, "ClampPitch");

  // the engine's real increments match the nominal frequency (no drift)
  Engine e; e.Init(kSR);
  for (int32_t p : {kPitchMin, -4 * kOct, -777, 0, 1234, 4 * kOct, kPitchMax}) {
    e.SetPitch(p); e.Process();
    for (int i = 0; i < kNumLfos; ++i) {
      CHECK(near_rel(e.ActualFrequency(i), Engine::Frequency(i, p), 1e-6),
            "pitch %d LFO%d actual %.9g nominal %.9g", p, i + 1, e.ActualFrequency(i), Engine::Frequency(i, p));
    }
  }
}

static void test_triangle_mapping() {
  CHECK(Engine::Triangle(0) == INT32_MIN, "phase 0 -> %d", Engine::Triangle(0));
  CHECK(Engine::Triangle(0x7FFFFFFFu) >= INT32_MAX - 2, "phase ~1/2 -> %d", Engine::Triangle(0x7FFFFFFFu));
  CHECK(Engine::Triangle(0x80000000u) == INT32_MAX, "phase 1/2 -> %d", Engine::Triangle(0x80000000u));
  CHECK(std::abs(Engine::Triangle(0x40000000u)) <= 1, "phase 1/4 -> %d", Engine::Triangle(0x40000000u));
  CHECK(std::abs(Engine::Triangle(0xC0000000u)) <= 1, "phase 3/4 -> %d", Engine::Triangle(0xC0000000u));
  CHECK(Engine::Triangle(0xFFFFFFFFu) <= INT32_MIN + 2, "phase ~1 -> %d", Engine::Triangle(0xFFFFFFFFu));
}

static void test_triangle_shape() {
  Engine e; e.Init(kSR);
  e.SetPitch(4 * kOct); // 160 Hz
  e.Process();
  int32_t prev = e.Bipolar(0);
  int32_t mn = INT32_MAX, mx = INT32_MIN;
  int64_t max_step = 0;
  for (int s = 0; s < static_cast<int>(kSR); ++s) {
    e.Process();
    const int32_t v = e.Bipolar(0);
    const int64_t step = std::llabs(static_cast<int64_t>(v) - prev);
    if (step > max_step) max_step = step;
    if (v < mn) mn = v;
    if (v > mx) mx = v;
    prev = v;
  }
  const double expected_step = 2.0 * 4294967296.0 * 160.0 / kSR;
  CHECK(max_step <= expected_step * 1.01, "max step %lld > expected %f (discontinuity?)", (long long)max_step, expected_step);
  CHECK(mn < INT32_MIN / 100 * 99 && mx > INT32_MAX / 100 * 99, "range min %d max %d", mn, mx);
}

static void test_measured_period() {
  Engine e; e.Init(kSR);
  uint32_t prev = e.Phase(0);
  int wraps = 0; long first = -1, last = -1;
  for (long s = 0; s < static_cast<long>(kSR) * 3; ++s) {
    e.Process();
    const uint32_t p = e.Phase(0);
    if (p < prev) { if (first < 0) first = s; last = s; ++wraps; }
    prev = p;
  }
  CHECK(wraps >= 29, "wraps %d", wraps);
  const double period = static_cast<double>(last - first) / (wraps - 1);
  CHECK(near_rel(period, kSR / 10.0, 1e-3), "measured period %f samples, expected %f", period, kSR / 10.0);
}

static void test_slowest_long_run() {
  // LFO8 at -4 octaves: one full cycle takes ~25 min. Simulate it exactly.
  Engine e; e.Init(kSR);
  e.SetPitch(-4 * kOct);
  e.Process();
  const double f = e.ActualFrequency(7);
  const long samples = static_cast<long>(std::llround(kSR / f));
  const uint32_t start = e.Phase(7);
  for (long s = 0; s < samples; ++s) e.Process();
  const int64_t diff = static_cast<int64_t>(static_cast<int32_t>(e.Phase(7) - start));
  CHECK(std::llabs(diff) < static_cast<int64_t>(4294967296.0 * 1e-5), "phase drift after one cycle: %lld", (long long)diff);
  std::printf("  LFO8 @-4oct: %.1f s period, %ld samples simulated\n", 1.0 / f, samples);
}

static void test_pitch_change_keeps_phase() {
  Engine e; e.Init(kSR);
  for (int s = 0; s < 1000; ++s) e.Process();
  uint32_t before[kNumLfos];
  for (int i = 0; i < kNumLfos; ++i) before[i] = e.Phase(i);
  e.SetPitch(37 * 96);
  // the new increment applies from this Process() on; phase continues from where it was
  e.Process();
  for (int i = 0; i < kNumLfos; ++i) {
    const uint32_t step = e.Phase(i) - before[i];
    const double expected = Engine::Frequency(i, 37 * 96) / kSR * 4294967296.0;
    CHECK(std::fabs(step - expected) <= 2.0, "LFO%d step after pitch change %u, expected %.1f", i + 1, step, expected);
  }
}

static void test_freeze() {
  Engine e; e.Init(kSR);
  for (int s = 0; s < 500; ++s) e.Process();
  int32_t held[kNumLfos];
  for (int i = 0; i < kNumLfos; ++i) held[i] = e.Bipolar(i);
  e.SetFrozen(true);
  e.SetPitch(3 * kOct); // pitch changes while frozen must not move anything
  for (int s = 0; s < 20000; ++s) e.Process();
  for (int i = 0; i < kNumLfos; ++i) CHECK(e.Bipolar(i) == held[i], "LFO%d moved while frozen", i + 1);
  e.SetFrozen(false);
  e.Process();
  CHECK(e.Bipolar(0) != held[0], "LFO1 did not resume after unfreeze");
}

static void test_slots() {
  // slot 3 takes the speed of LFO 0, slot 5 runs one octave higher than the rest
  Engine e; e.Init(kSR);
  e.SetPitch(0);
  e.SetSlot(3, 0, 0);
  e.SetSlot(5, 5, kOct);
  e.Process();
  CHECK(e.src(3) == 0 && e.src(5) == 5, "src not stored");
  CHECK(near_rel(e.ActualFrequency(3), Engine::Frequency(0, 0), 1e-6), "slot 3 freq %.9g, expected LFO1 %.9g", e.ActualFrequency(3), Engine::Frequency(0, 0));
  CHECK(near_rel(e.ActualFrequency(5), Engine::Frequency(5, kOct), 1e-6), "slot 5 freq %.9g", e.ActualFrequency(5));
  for (int i : {0, 1, 2, 4, 6, 7}) {
    CHECK(near_rel(e.ActualFrequency(i), Engine::Frequency(i, 0), 1e-6), "slot %d changed: %.9g", i, e.ActualFrequency(i));
  }
  // own phase: slot 3 keeps its own start phase, it is not a copy of slot 0
  CHECK(e.Phase(3) != e.Phase(0), "slot 3 is a copy of slot 0");
  // same speed: after many samples the phase difference stays constant (no drift set)
  const uint32_t d0 = e.Phase(3) - e.Phase(0);
  for (int s = 0; s < 100000; ++s) e.Process();
  const uint32_t d1 = e.Phase(3) - e.Phase(0);
  CHECK(phase_dist(d0, d1) < 1000, "slot 3 runs at a different speed than slot 0 (%u vs %u)", d0, d1);
  // with drift, slot 3 has its own detune and slowly moves against slot 0
  e.SetDrift(100);
  e.Process();
  CHECK(!near_rel(e.ActualFrequency(3), e.ActualFrequency(0), 1e-4), "slot 3 has no own drift");
  // SetPitch keeps the sources
  e.SetPitch(-kOct);
  e.Process();
  CHECK(e.src(3) == 0, "SetPitch reset the source");
  // out of range source is clamped
  e.SetSlot(2, 99, 0);
  CHECK(e.src(2) == kNumLfos - 1, "src clamp");
}

static void test_divisions() {
  // strictly slowest -> fastest
  for (int i = 1; i < kNumDivisions; ++i) {
    const double a = static_cast<double>(kDivisions[i - 1].num) / kDivisions[i - 1].den;
    const double b = static_cast<double>(kDivisions[i].num) / kDivisions[i].den;
    CHECK(b > a, "kDivisions not sorted at %d", i);
  }
  // every grid ratio is in the list
  for (int g = 0; g < GRID_COUNT; ++g) {
    for (int i = 0; i < kNumLfos; ++i) {
      CHECK(DivisionIndex(kGrids[g][i]) >= 0, "grid %d LFO%d ratio %u/%u missing in kDivisions", g, i + 1, kGrids[g][i].num, kGrids[g][i].den);
    }
  }
  CHECK(DivisionIndex({5, 7}) == -1, "unknown ratio found");
}

static void test_reset_phases() {
  Engine e; e.Init(kSR);
  e.SetPitch(2 * kOct);
  for (int s = 0; s < 12345; ++s) e.Process();
  e.ResetPhases();
  for (int i = 0; i < kNumLfos; ++i) CHECK(e.Phase(i) == kStartPhase[i], "LFO%d not at start phase after reset", i + 1);
  // rate is kept
  e.Process();
  const uint32_t step = e.Phase(0) - kStartPhase[0];
  const double expected = Engine::Frequency(0, 2 * kOct) / kSR * 4294967296.0;
  CHECK(std::fabs(step - expected) <= 2.0, "rate lost after reset: step %u, expected %.1f", step, expected);
}

static void test_drift() {
  // 0% drift: exactly nominal
  {
    Engine e; e.Init(kSR);
    e.SetDrift(0);
    for (int s = 0; s < 5000; ++s) e.Process();
    for (int i = 0; i < kNumLfos; ++i) CHECK(e.DriftFactor(i) == 1.0f, "LFO%d drift factor %f at 0%%", i + 1, e.DriftFactor(i));
  }
  // 100% drift over 30 simulated minutes: bounds, order, movement
  Engine e; e.Init(kSR);
  e.SetDrift(100);
  const long total = static_cast<long>(kSR) * 60 * 30;
  double sum[kNumLfos] = {}, sumsq[kNumLfos] = {};
  long n = 0;
  float min_f = 2.0f, max_f = 0.0f;
  bool order_ok = true, walk_ok = true;
  for (long s = 0; s < total; ++s) {
    e.Process();
    if (s % kDriftInterval == 0) {
      for (int i = 0; i < kNumLfos; ++i) {
        const float d = e.DriftFactor(i);
        if (d < min_f) min_f = d;
        if (d > max_f) max_f = d;
        const float w = e.walk(i);
        if (w < -1.0f || w > 1.0f) walk_ok = false;
        sum[i] += w; sumsq[i] += static_cast<double>(w) * w;
        if (i > 0 && !(e.ActualFrequency(i) < e.ActualFrequency(i - 1))) order_ok = false;
      }
      ++n;
    }
  }
  CHECK(min_f >= 1.0f - 0.0701f && max_f <= 1.0f + 0.0701f, "drift factor range %f .. %f exceeds +-7%%", min_f, max_f);
  CHECK(walk_ok, "random walk left [-1, 1]");
  CHECK(order_ok, "LFO order changed under drift");
  for (int i = 0; i < kNumLfos; ++i) {
    const double mean = sum[i] / n;
    const double sd = std::sqrt(sumsq[i] / n - mean * mean);
    CHECK(sd > 0.15 && sd < 0.9, "LFO%d walk std %f out of expected range", i + 1, sd);
    CHECK(std::fabs(mean) < 0.5, "LFO%d walk mean %f too far from 0", i + 1, mean);
  }
  std::printf("  drift 100%%: factor range %.4f .. %.4f over 30 min\n", min_f, max_f);

  // determinism: two engines with identical inputs produce identical outputs
  Engine a; a.Init(kSR); a.SetDrift(70);
  Engine b; b.Init(kSR); b.SetDrift(70);
  bool same = true;
  for (int s = 0; s < 200000; ++s) {
    a.Process(); b.Process();
    for (int i = 0; i < kNumLfos; ++i) if (a.Bipolar(i) != b.Bipolar(i)) same = false;
  }
  CHECK(same, "engine not deterministic");
}

// ---------------------------------------------------------------------------
// SyncClock

// distance between two phases on the circle
static uint32_t phase_dist(uint32_t a, uint32_t b) {
  const uint32_t d = a - b;
  return d > 0x80000000u ? (0u - d) : d;
}

// Feed `beats` beats of a steady clock (period ticks per pulse) into s.
static void run_clock(SyncClock &s, int pulses, uint32_t period, uint32_t hint = 0) {
  for (int p = 0; p < pulses; ++p) {
    for (uint32_t t = 0; t + 1 < period; ++t) s.Tick(false, false, hint);
    s.Tick(true, false, hint);
  }
}

static void test_sync_grids_sane() {
  for (int g = 0; g < GRID_COUNT; ++g) {
    double prev = 1e9;
    for (int i = 0; i < kNumLfos; ++i) {
      const Ratio r = kGrids[g][i];
      CHECK(r.num > 0 && r.den > 0, "grid %d LFO%d zero ratio", g, i + 1);
      const double cycles_per_beat = static_cast<double>(r.num) / r.den;
      CHECK(cycles_per_beat < prev, "grid %d LFO%d not slower than LFO%d", g, i + 1, i);
      prev = cycles_per_beat;
    }
  }
}

static void test_sync_beat_alignment() {
  SyncClock s; s.Init(); s.SetPpqn(1);
  const uint32_t period = 1000;
  s.Tick(true, true, 0); // reset + downbeat
  run_clock(s, 2, period); // two pulses to learn the period
  // now at the start of beat 2
  CHECK(s.pulses() == 2, "pulses %llu", (unsigned long long)s.pulses());
  CHECK(s.period() == period, "period %u", s.period());
  const Ratio one = {1, 1}, half = {1, 2}, x4 = {4, 1}, div32 = {1, 32};
  CHECK(s.Phase(one, 0) == 0, "1:1 at beat boundary = %u", s.Phase(one, 0));
  CHECK(s.Phase(half, 0) == 0, "/2 at beat 2 = %u", s.Phase(half, 0));
  run_clock(s, 1, period); // beat 3
  CHECK(s.Phase(half, 0) == 0x80000000u, "/2 at beat 3 = %u", s.Phase(half, 0));
  // halfway through the beat
  for (uint32_t t = 0; t < period / 2; ++t) s.Tick(false, false, 0);
  CHECK(phase_dist(s.Phase(one, 0), 0x80000000u) < 70000, "1:1 at half beat = %u", s.Phase(one, 0));
  // x4 at a quarter beat after a boundary is back at 0
  SyncClock q; q.Init(); q.Tick(true, true, 0); run_clock(q, 2, period);
  for (uint32_t t = 0; t < period / 4; ++t) q.Tick(false, false, 0);
  CHECK(phase_dist(q.Phase(x4, 0), 0) < 70000 * 4, "x4 at quarter beat = %u", q.Phase(x4, 0));
  // /32 after 16 beats is exactly half
  SyncClock d; d.Init(); d.Tick(true, true, 0); run_clock(d, 16, period);
  CHECK(d.Phase(div32, 0) == 0x80000000u, "/32 after 16 beats = %u", d.Phase(div32, 0));
}

static void test_sync_no_drift_long_run() {
  // 10,016 beats at a slightly odd period: on every common downbeat (multiple of 32
  // beats for BIN) all LFOs must be exactly at phase 0.
  SyncClock s; s.Init(); s.SetPpqn(1);
  s.Tick(true, true, 0);
  run_clock(s, 10016, 997);
  for (int i = 0; i < kNumLfos; ++i) {
    CHECK(s.Phase(kGrids[GRID_BIN][i], 0) == 0, "BIN LFO%d not at 0 after 10016 beats: %u", i + 1, s.Phase(kGrids[GRID_BIN][i], 0));
  }
  // ODD: common period is lcm(1,3,5,7,11,13,16) = 240240 beats; check LFOs individually
  for (int i = 0; i < kNumLfos; ++i) {
    const Ratio r = kGrids[GRID_ODD][i];
    const uint64_t pos_mod = s.pulses() % r.den;
    const uint32_t expected = static_cast<uint32_t>(static_cast<double>((pos_mod * r.num) % r.den) / r.den * 4294967296.0);
    CHECK(s.Phase(r, 0) == expected, "ODD LFO%d phase %u, expected %u", i + 1, s.Phase(r, 0), expected);
  }
}

static void test_sync_ppqn() {
  SyncClock s; s.Init(); s.SetPpqn(4);
  s.Tick(true, true, 0);
  run_clock(s, 4 * 3, 250); // 3 beats at 4 ppqn
  CHECK(s.Phase({1, 1}, 0) == 0, "1:1 at 4ppqn beat boundary = %u", s.Phase({1, 1}, 0));
  CHECK(s.Phase({1, 2}, 0) == 0x80000000u, "/2 after 3 beats = %u", s.Phase({1, 2}, 0));
  run_clock(s, 2, 250); // half a beat more
  CHECK(s.Phase({1, 1}, 0) == 0x80000000u, "1:1 after 3.5 beats = %u", s.Phase({1, 1}, 0));
  CHECK(near_rel(s.Bpm(), 1000000.0 / (250 * 4), 1e-6), "bpm %f", s.Bpm());
  s.SetPpqn(0); CHECK(s.ppqn() == 1, "ppqn clamp low");
  s.SetPpqn(99); CHECK(s.ppqn() == kMaxPpqn, "ppqn clamp high");
}

static void test_sync_clock_stops() {
  SyncClock s; s.Init();
  s.Tick(true, true, 0);
  run_clock(s, 3, 1000);
  CHECK(s.running(), "should be running");
  // clock stops: phase must approach but never pass the next beat boundary
  uint32_t last = 0;
  for (int t = 0; t < 10000; ++t) {
    s.Tick(false, false, 0);
    const uint32_t p = s.Phase({1, 1}, 0);
    CHECK(p >= last, "phase went backwards while waiting");
    last = p;
    if (p < last) break;
  }
  CHECK(last >= 0xFFFF0000u, "should wait just below the boundary, got %u", last);
  CHECK(!s.running(), "should be stopped after 10 missing pulses");
  // clock resumes: next pulse is the boundary
  s.Tick(true, false, 0);
  CHECK(s.Phase({1, 1}, 0) == 0, "after resume at boundary = %u", s.Phase({1, 1}, 0));
}

static void test_sync_reset() {
  // reset and pulse on the same tick: position 0
  {
    SyncClock s; s.Init(); s.Tick(true, false, 0); run_clock(s, 5, 500);
    s.Tick(true, true, 0);
    CHECK(s.pulses() == 0 && s.Phase({1, 1}, 0) == 0, "reset+pulse same tick: pulses %llu", (unsigned long long)s.pulses());
  }
  // reset mid-beat, then pulse 10 ticks later: that pulse is the downbeat, position 0
  {
    SyncClock s; s.Init(); s.Tick(true, false, 0); run_clock(s, 5, 500);
    for (int t = 0; t < 240; ++t) s.Tick(false, false, 0);
    s.Tick(false, true, 0);
    for (int t = 0; t < 9; ++t) s.Tick(false, false, 0);
    s.Tick(true, false, 0);
    CHECK(s.pulses() == 0, "pulse inside reset window advanced: %llu", (unsigned long long)s.pulses());
  }
  // reset mid-beat (A button): the LFOs wait at 0, the next pulse is the downbeat
  {
    SyncClock s; s.Init(); s.Tick(true, false, 0); run_clock(s, 5, 500);
    for (int t = 0; t < 250; ++t) s.Tick(false, false, 0);
    s.Tick(false, true, 0);
    CHECK(s.waiting_for_downbeat(), "should wait for the downbeat after a mid-beat reset");
    bool stayed = true;
    for (int t = 0; t < 248; ++t) { s.Tick(false, false, 0); if (s.Phase({4, 1}, 0) != 0) stayed = false; }
    CHECK(stayed, "LFOs moved while waiting for the downbeat");
    s.Tick(true, false, 0);
    CHECK(s.pulses() == 0 && !s.waiting_for_downbeat(), "next pulse should be the downbeat: %llu", (unsigned long long)s.pulses());
    // and from there they run normally, without a jump
    for (int t = 0; t < 125; ++t) s.Tick(false, false, 0);
    CHECK(phase_dist(s.Phase({1, 1}, 0), 0x40000000u) < 20000000, "quarter pulse after downbeat = %u", s.Phase({1, 1}, 0));
  }
  // reset shortly after a pulse (inside the window): that pulse was the downbeat, no jump
  {
    SyncClock s; s.Init(); s.Tick(true, false, 0); run_clock(s, 5, 500);
    for (int t = 0; t < 9; ++t) s.Tick(false, false, 0);
    s.Tick(false, true, 0);
    CHECK(s.pulses() == 0 && !s.waiting_for_downbeat(), "late reset: pulses %llu", (unsigned long long)s.pulses());
    const uint32_t expected = static_cast<uint32_t>(10.0 / 500.0 * 4294967296.0);
    CHECK(phase_dist(s.Phase({1, 1}, 0), expected) < 2000000, "late reset phase %u, expected ~%u", s.Phase({1, 1}, 0), expected);
  }
}

static void test_sync_pause_and_tempo_drop() {
  // clock stops for a while and restarts at the same tempo: the period is kept
  SyncClock s; s.Init();
  s.Tick(true, true, 0);
  run_clock(s, 6, 1000);
  for (int t = 0; t < 20000; ++t) s.Tick(false, false, 0);
  CHECK(!s.running(), "should be stopped during the pause");
  s.Tick(true, false, 0);
  CHECK(s.period() == 1000, "period after pause %u, expected 1000", s.period());
  run_clock(s, 1, 1000);
  CHECK(s.period() == 1000, "period one pulse after pause %u", s.period());
  // tempo drops by 5x: the first long interval looks like a pause, the next one is taken
  run_clock(s, 2, 1000);
  run_clock(s, 1, 5000);
  CHECK(s.period() == 1000, "first long interval should be discarded, period %u", s.period());
  run_clock(s, 1, 5000);
  CHECK(s.period() == 5000, "second long interval should be taken, period %u", s.period());
  run_clock(s, 1, 5000);
  CHECK(s.period() == 5000, "period after tempo drop %u", s.period());
}

static void test_sync_swing_smooth() {
  // swung 2-ppqn clock (60/40): the 1:1 LFO (one cycle per beat = 2 pulses)
  // must move evenly, without stalls or jumps
  SyncClock s; s.Init(); s.SetPpqn(2);
  s.Tick(true, true, 0);
  for (int p = 0; p < 4; ++p) run_clock(s, 1, (p & 1) ? 800 : 1200); // learn the pair period
  uint32_t prev = s.Phase({1, 1}, 0);
  uint32_t max_step = 0, min_step = 0xFFFFFFFFu;
  for (int p = 0; p < 20; ++p) {
    const uint32_t len = (p & 1) ? 800 : 1200;
    for (uint32_t t = 0; t < len; ++t) {
      s.Tick(t + 1 == len, false, 0);
      const uint32_t ph = s.Phase({1, 1}, 0);
      const uint32_t step = ph - prev;
      if (step > max_step) max_step = step;
      if (step < min_step) min_step = step;
      prev = ph;
    }
  }
  const double expected = 4294967296.0 / 2000.0;
  CHECK(max_step <= expected * 1.02 && min_step >= expected * 0.98,
        "swing steps %u..%u, expected ~%.0f", min_step, max_step, expected);
}

static void test_sync_shift_and_hint() {
  SyncClock s; s.Init();
  s.Tick(true, true, 0);
  run_clock(s, 3, 800);
  for (int t = 0; t < 200; ++t) s.Tick(false, false, 0); // quarter beat
  // 1:1 shifted +1 = x2 -> at quarter beat: half cycle
  CHECK(phase_dist(s.Phase({1, 1}, 1), 0x80000000u) < 600000, "shift +1 at quarter beat = %u", s.Phase({1, 1}, 1));
  // /2 shifted -1 = /4 equals {1,4}
  CHECK(s.Phase({1, 2}, -1) == s.Phase({1, 4}, 0), "shift -1 mismatch");
  // shift is clamped to +-kMaxShift
  CHECK(s.Phase({1, 1}, 99) == s.Phase({1, 1}, kMaxShift), "shift clamp high");
  CHECK(s.Phase({1, 1}, -99) == s.Phase({1, 1}, -kMaxShift), "shift clamp low");

  // period hint (internal clock) overrides the measurement immediately
  SyncClock h; h.Init();
  h.Tick(true, true, 1234);
  CHECK(h.period() == 1234 && h.running(), "hint period %u", h.period());
  for (int t = 0; t < 617; ++t) h.Tick(false, false, 1234);
  CHECK(phase_dist(h.Phase({1, 1}, 0), 0x80000000u) < 4000000, "hint half beat = %u", h.Phase({1, 1}, 0));
}

static void test_sync_continuity() {
  // At a steady clock the 1:1 LFO advances smoothly, also across pulse boundaries.
  SyncClock s; s.Init();
  s.Tick(true, true, 0);
  run_clock(s, 2, 1000);
  uint32_t prev = s.Phase({1, 1}, 0);
  uint32_t max_step = 0;
  for (int p = 0; p < 20; ++p) {
    for (int t = 0; t < 1000; ++t) {
      s.Tick(t == 999, false, 0);
      const uint32_t ph = s.Phase({1, 1}, 0);
      const uint32_t step = ph - prev; // modular forward step
      if (step > max_step) max_step = step;
      prev = ph;
    }
  }
  const double expected = 4294967296.0 / 1000.0;
  CHECK(max_step <= expected * 1.1, "max phase step %u > expected %.0f", max_step, expected);
}

// ---------------------------------------------------------------------------
// Derived signals

static void test_rectify() {
  CHECK(Rectify(0) == INT32_MIN, "Rectify(0) = %d", Rectify(0));
  CHECK(Rectify(INT32_MAX) >= INT32_MAX - 2, "Rectify(max) = %d", Rectify(INT32_MAX));
  CHECK(Rectify(INT32_MIN) == INT32_MAX, "Rectify(min) = %d", Rectify(INT32_MIN));
  CHECK(Rectify(1000) == Rectify(-1000), "Rectify not symmetric");
  // over one triangle cycle the rectified signal has two full cycles and stays continuous
  int32_t prev = Rectify(Engine::Triangle(0));
  int64_t max_step = 0;
  int minima = 0;
  bool falling = false;
  for (uint64_t p = 0; p <= 0xFFFFFFFFull; p += 4096) {
    const int32_t v = Rectify(Engine::Triangle(static_cast<uint32_t>(p)));
    const int64_t step = std::llabs(static_cast<int64_t>(v) - prev);
    if (step > max_step) max_step = step;
    if (v < prev) falling = true;
    if (v > prev && falling) { ++minima; falling = false; }
    prev = v;
  }
  CHECK(max_step <= 4096 * 4 + 4, "Rectify discontinuity, step %lld", (long long)max_step);
  CHECK(minima == 2, "Rectify should have 2 minima per triangle cycle inside the sweep, got %d", minima);
}

static void test_min_max() {
  CHECK(MinOf(-5, 7) == -5 && MaxOf(-5, 7) == 7, "min/max basic");
  CHECK(MinOf(INT32_MIN, INT32_MAX) == INT32_MIN && MaxOf(INT32_MIN, INT32_MAX) == INT32_MAX, "min/max extremes");
}

static void test_random4() {
  // 16 distinct, evenly spaced levels covering the full range
  int32_t prev = 0;
  for (int n = 0; n < 16; ++n) {
    const int32_t v = Random4(n & 8, n & 4, n & 2, n & 1);
    if (n == 0) CHECK(v == INT32_MIN, "Random4(0) = %d", v);
    if (n == 15) CHECK(v == INT32_MAX, "Random4(15) = %d", v);
    if (n > 0) CHECK(v - static_cast<int64_t>(prev) == 286331153LL, "Random4 step %d -> %d uneven", n - 1, n);
    prev = v;
  }
}

static void test_cascade_trigger() {
  CHECK(CascadeTrigger(-10, 5, 100), "should fire on rising zero crossing with positive neighbour");
  CHECK(!CascadeTrigger(-10, 5, -100), "must not fire with negative neighbour");
  CHECK(!CascadeTrigger(10, 5, 100), "must not fire without zero crossing");
  CHECK(!CascadeTrigger(5, -10, 100), "must not fire on falling crossing");
  // with real LFOs: fires sometimes, but not on every cycle
  Engine e; e.Init(kSR);
  e.SetPitch(4 * kOct);
  int32_t prev = e.Bipolar(1);
  int fired = 0, cycles = 0;
  for (int s = 0; s < static_cast<int>(kSR) * 20; ++s) {
    e.Process();
    const int32_t cur = e.Bipolar(1);
    if (prev < 0 && cur >= 0) ++cycles;
    if (CascadeTrigger(prev, cur, e.Bipolar(0))) ++fired;
    prev = cur;
  }
  CHECK(fired > 0 && fired < cycles, "cascade fired %d of %d cycles", fired, cycles);
  std::printf("  cascade trigger: %d of %d cycles\n", fired, cycles);
}

static void test_sync_swing_average() {
  // swung clock: alternating 600 / 1400 ticks. The averaged period is 1000,
  // and the LFOs stay exactly aligned on every pulse.
  SyncClock s; s.Init(); s.SetPpqn(2);
  s.Tick(true, true, 0);
  for (int p = 0; p < 40; ++p) {
    const uint32_t len = (p & 1) ? 1400 : 600;
    for (uint32_t t = 0; t + 1 < len; ++t) s.Tick(false, false, 0);
    s.Tick(true, false, 0);
  }
  CHECK(s.period() == 1000, "swing period %u, expected 1000", s.period());
  // 40 pulses at 2 ppqn = 20 beats: 1:1 at 0, /8 at 20/8 = 2.5 cycles -> half
  CHECK(s.Phase({1, 1}, 0) == 0, "swing 1:1 at pulse = %u", s.Phase({1, 1}, 0));
  CHECK(s.Phase({1, 8}, 0) == 0x80000000u, "swing /8 after 20 beats = %u", s.Phase({1, 8}, 0));
}

int main() {
  test_rectify();
  test_min_max();
  test_random4();
  test_cascade_trigger();
  test_sync_swing_average();
  test_sync_pause_and_tempo_drop();
  test_sync_swing_smooth();
  test_sync_grids_sane();
  test_sync_beat_alignment();
  test_sync_no_drift_long_run();
  test_sync_ppqn();
  test_sync_clock_stops();
  test_sync_reset();
  test_sync_shift_and_hint();
  test_sync_continuity();
  test_precomputed_tables();
  test_pitch_multiplier();
  test_frequencies();
  test_triangle_mapping();
  test_triangle_shape();
  test_measured_period();
  test_slowest_long_run();
  test_pitch_change_keeps_phase();
  test_freeze();
  test_slots();
  test_divisions();
  test_reset_phases();
  test_drift();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
