// Host unit tests for OctopusEngine.h
// Build & run:  ./run_tests.sh   (from this directory)

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstdint>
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

static void test_precomputed_tables() {
  // base frequencies = 10 Hz * 2^-(sum of gaps)
  double oct = 0.0;
  for (int i = 0; i < kNumLfos; ++i) {
    if (i > 0) oct += kGapOctaves[i - 1];
    const double expected = 10.0 * std::exp2(-oct);
    CHECK(near_rel(kBaseFreqHz[i], expected, 1e-6), "kBaseFreqHz[%d] = %.9g, expected %.9g", i, kBaseFreqHz[i], expected);
  }
  // fraction table = 2^(k/16)
  for (int k = 0; k < kRateStepsPerOctave; ++k) {
    const double expected = std::exp2(k / 16.0);
    CHECK(near_rel(kRateFraction[k], expected, 1e-15), "kRateFraction[%d] = %.17g, expected %.17g", k, kRateFraction[k], expected);
  }
  // start phases = frac((i+1) * golden ratio) * 2^32
  for (int i = 0; i < kNumLfos; ++i) {
    const uint32_t expected = static_cast<uint32_t>(std::fmod((i + 1) * 0.6180339887498949, 1.0) * 4294967296.0);
    CHECK(kStartPhase[i] == expected, "kStartPhase[%d] = 0x%08X, expected 0x%08X", i, kStartPhase[i], expected);
  }
  // rate multiplier = 2^(rate/16) for every step in range (and beyond, unclamped)
  for (int r = kRateMin - 20; r <= kRateMax + 20; ++r) {
    const double expected = std::exp2(r / 16.0);
    CHECK(near_rel(Engine::RateMultiplier(r), expected, 1e-14), "RateMultiplier(%d) = %.17g, expected %.17g", r, Engine::RateMultiplier(r), expected);
  }
}

static void test_frequencies() {
  Engine e; e.Init(kSR);
  CHECK(near_rel(e.Frequency(0, 0), 10.0, 1e-6), "LFO1 @0 = %f", e.Frequency(0, 0));
  const double f8 = 10.0 * std::exp2(-9.87);
  CHECK(near_rel(e.Frequency(7, 0), f8, 1e-5), "LFO8 @0 = %f, expected %f", e.Frequency(7, 0), f8);

  // strictly decreasing, no integer ratios between neighbours
  for (int i = 1; i < kNumLfos; ++i) {
    const double r = e.Frequency(i - 1, 0) / e.Frequency(i, 0);
    CHECK(r > 2.0 && r < 3.0, "ratio %d/%d = %f", i, i + 1, r);
    CHECK(std::fabs(r - std::round(r)) > 0.2, "ratio %d/%d too close to integer: %f", i, i + 1, r);
  }

  // extremes: ~160 Hz top, ~25 min bottom
  CHECK(near_rel(e.Frequency(0, kRateMax), 160.0, 1e-5), "LFO1 @max = %f", e.Frequency(0, kRateMax));
  const double period8 = 1.0 / e.Frequency(7, kRateMin);
  CHECK(period8 > 24.0 * 60 && period8 < 26.0 * 60, "LFO8 @min period = %f s", period8);

  // clamping
  CHECK(Engine::ClampRate(kRateMax + 50) == kRateMax, "clamp max");
  CHECK(Engine::ClampRate(kRateMin - 50) == kRateMin, "clamp min");
  CHECK(e.Frequency(0, 1000) == e.Frequency(0, kRateMax), "Frequency clamps");
}

static void test_triangle_shape() {
  Engine e; e.Init(kSR);
  e.SetRate(kRateMax); // fast, to cover full cycles quickly
  int32_t prev = e.Bipolar(0);
  int32_t mn = INT32_MAX, mx = INT32_MIN;
  int64_t max_step = 0;
  const int n = static_cast<int>(kSR); // 1 s = 160 cycles of LFO1
  for (int s = 0; s < n; ++s) {
    e.Process();
    const int32_t v = e.Bipolar(0);
    const int64_t step = std::llabs(static_cast<int64_t>(v) - prev);
    if (step > max_step) max_step = step;
    if (v < mn) mn = v;
    if (v > mx) mx = v;
    prev = v;
  }
  // expected step per sample: 2 * 2^32 * f / SR
  const double expected_step = 2.0 * 4294967296.0 * 160.0 / kSR;
  CHECK(max_step <= expected_step * 1.01, "max step %lld > expected %f (discontinuity?)", (long long)max_step, expected_step);
  CHECK(mn < INT32_MIN / 100 * 99 && mx > INT32_MAX / 100 * 99, "range min %d max %d", mn, mx);
}

static void test_bipolar_mapping() {
  // phase 0 -> minimum, phase 1/2 -> maximum, phase 1/4 and 3/4 -> zero
  CHECK(Engine::Triangle(0) == INT32_MIN, "phase 0 -> %d", Engine::Triangle(0));
  CHECK(Engine::Triangle(0x7FFFFFFFu) >= INT32_MAX - 2, "phase ~1/2 -> %d", Engine::Triangle(0x7FFFFFFFu));
  CHECK(Engine::Triangle(0x80000000u) == INT32_MAX, "phase 1/2 -> %d", Engine::Triangle(0x80000000u));
  CHECK(std::abs(Engine::Triangle(0x40000000u)) <= 1, "phase 1/4 -> %d", Engine::Triangle(0x40000000u));
  CHECK(std::abs(Engine::Triangle(0xC0000000u)) <= 1, "phase 3/4 -> %d", Engine::Triangle(0xC0000000u));
  CHECK(Engine::Triangle(0xFFFFFFFFu) <= INT32_MIN + 2, "phase ~1 -> %d", Engine::Triangle(0xFFFFFFFFu));
}

static void test_measured_period() {
  // Count samples between phase wraps of LFO1 at rate 0 (10 Hz -> 1666.6 samples)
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
  // LFO8 at min rate: one full cycle should take ~25 min. Simulate it exactly.
  Engine e; e.Init(kSR);
  e.SetRate(kRateMin);
  const double f = e.Frequency(7, kRateMin);
  const long samples = static_cast<long>(std::llround(kSR / f)); // one period
  const uint32_t start = e.Phase(7);
  for (long s = 0; s < samples; ++s) e.Process();
  const uint32_t end = e.Phase(7);
  const int64_t diff = static_cast<int64_t>(static_cast<int32_t>(end - start));
  // after exactly one period the phase must be back where it started (tolerance: 1e-5 of a cycle)
  CHECK(std::llabs(diff) < static_cast<int64_t>(4294967296.0 * 1e-5), "phase drift after one cycle: %lld", (long long)diff);
  std::printf("  LFO8 @min: %.1f s period, %ld samples simulated\n", 1.0 / f, samples);
}

static void test_rate_change_keeps_phase() {
  // Changing the rate must not jump the phase (only the speed changes).
  Engine e; e.Init(kSR);
  for (int s = 0; s < 1000; ++s) e.Process();
  uint32_t before[kNumLfos];
  for (int i = 0; i < kNumLfos; ++i) before[i] = e.Phase(i);
  e.SetRate(37);
  for (int i = 0; i < kNumLfos; ++i) CHECK(e.Phase(i) == before[i], "phase %d jumped on rate change", i);
}

int main() {
  test_precomputed_tables();
  test_frequencies();
  test_bipolar_mapping();
  test_triangle_shape();
  test_measured_period();
  test_slowest_long_run();
  test_rate_change_keeps_phase();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
