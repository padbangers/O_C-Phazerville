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

int main() {
  test_precomputed_tables();
  test_pitch_multiplier();
  test_frequencies();
  test_triangle_mapping();
  test_triangle_shape();
  test_measured_period();
  test_slowest_long_run();
  test_pitch_change_keeps_phase();
  test_freeze();
  test_drift();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
