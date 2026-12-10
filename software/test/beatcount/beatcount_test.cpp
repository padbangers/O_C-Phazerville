// Host tests for the BeatCount counter logic (src/applets/BeatCountCore.h).
#include <cstdio>
#include <cstdlib>
#include "BeatCountCore.h"

using namespace beatcount;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

// run n idle ticks
static void Idle(Counter &c, int n) { for (int i = 0; i < n; ++i) c.Tick(false, false); }
// beat/bar events of one clock, without the EVENT_CLOCK flag
static uint8_t Clock(Counter &c) { uint8_t e = c.Tick(true, false) & ~EVENT_CLOCK; Idle(c, 200); return e; }

static void TestFourFour() {
  Counter c; c.SetBeats(4); c.SetPulsesPerBeat(1);
  CHECK(!c.started);
  uint8_t e = Clock(c);
  CHECK(c.started && c.bar == 0 && c.beat == 0);
  CHECK(e == (EVENT_BAR | EVENT_BEAT));
  CHECK(Clock(c) == EVENT_BEAT && c.beat == 1);
  Clock(c); Clock(c);
  CHECK(c.beat == 3 && c.bar == 0);
  e = Clock(c);
  CHECK(e == (EVENT_BAR | EVENT_BEAT) && c.bar == 1 && c.beat == 0);
}

static void TestFiveEightWithPpqn() {
  // 5/8 with a 4 PPQN clock: 2 pulses per eighth
  Counter c; c.SetBeats(5); c.SetPulsesPerBeat(PulsesPerBeat(4, 8));
  CHECK(c.pulses_per_beat == 2);
  Clock(c);                       // 1:1
  CHECK(Clock(c) == EVENT_NONE);  // second pulse of beat 1
  CHECK(Clock(c) == EVENT_BEAT && c.beat == 1);
  for (int i = 0; i < 7; ++i) Clock(c);  // through beat 5
  CHECK(c.beat == 4 && c.sub == 1 && c.bar == 0);
  CHECK(Clock(c) == (EVENT_BAR | EVENT_BEAT) && c.bar == 1 && c.beat == 0);
}

static void TestPulsesPerBeat() {
  CHECK(PulsesPerBeat(24, 4) == 24);
  CHECK(PulsesPerBeat(24, 8) == 12);
  CHECK(PulsesPerBeat(96, 16) == 24);
  CHECK(PulsesPerBeat(1, 8) == 1);   // too coarse: every pulse is a beat
  CHECK(PulsesPerBeat(1, 2) == 2);
}

static void TestResetArmsNextClock() {
  Counter c; c.SetBeats(3);
  Clock(c); Clock(c);
  CHECK(c.beat == 1);
  c.Tick(false, true); Idle(c, 500);   // reset long after the clock
  CHECK(c.beat == 1);                  // nothing happens until the next clock
  CHECK(Clock(c) == (EVENT_BAR | EVENT_BEAT) && c.bar == 0 && c.beat == 0);
}

static void TestResetSameTick() {
  Counter c; c.SetBeats(4);
  Clock(c); Clock(c); Clock(c);
  CHECK(c.beat == 2);
  // reset and clock arrive together: that clock is the downbeat
  uint8_t e = c.Tick(true, true) & ~EVENT_CLOCK;
  CHECK(e == (EVENT_BAR | EVENT_BEAT) && c.bar == 0 && c.beat == 0);
}

static void TestLateReset() {
  Counter c; c.SetBeats(4);
  Clock(c); Clock(c);        // 1:2
  c.Tick(true, false);       // 1:3 ...
  Idle(c, 40);               // ... and a reset 40 ticks (~2.4 ms) later
  uint8_t e = c.Tick(false, true);
  CHECK(c.bar == 0 && c.beat == 0 && e == (EVENT_BAR | EVENT_BEAT));
  CHECK(Clock(c) == EVENT_BEAT && c.beat == 1);   // counts on from the downbeat
}

static void TestLateResetOnDownbeatNoDoubleTrigger() {
  Counter c; c.SetBeats(4);
  c.Tick(true, false); Idle(c, 10);
  CHECK(c.Tick(false, true) == EVENT_NONE);   // already 1:1, no second trigger
}

static void TestBarWrap() {
  Counter c; c.SetBeats(1);
  Clock(c);
  for (int i = 0; i < kMaxBars; ++i) c.Tick(true, false);
  CHECK(c.bar == 0);
}

static void TestShrinkBeats() {
  Counter c; c.SetBeats(7);
  for (int i = 0; i < 7; ++i) Clock(c);
  CHECK(c.beat == 6);
  c.SetBeats(3);
  CHECK(c.beat == 2);
  CHECK(Clock(c) == (EVENT_BAR | EVENT_BEAT) && c.bar == 1);
}

static void TestStopTimeout() {
  Counter c; c.SetBeats(4);
  Clock(c); Clock(c); Clock(c);          // 1:3, clocks 201 ticks apart
  CHECK(c.beat == 2 && c.started);
  Idle(c, kMinStopTicks - 300);
  CHECK(c.started && c.beat == 2);       // not yet
  Idle(c, 400);
  CHECK(!c.started && c.bar == 0 && c.beat == 0);   // stopped: 1:1
  CHECK(Clock(c) == (EVENT_BAR | EVENT_BEAT) && c.beat == 0);
}

static void TestSlowClockIsNoStop() {
  // 1 PPQN at 20 BPM: 3 s between clocks must not count as a stop
  Counter c; c.SetBeats(4);
  const int gap = 50000;
  c.Tick(true, false); Idle(c, gap);
  c.Tick(true, false); Idle(c, gap);
  c.Tick(true, false);
  CHECK(c.started && c.beat == 2);
}

static void TestExplicitStop() {
  Counter c; c.SetBeats(3);
  Clock(c); Clock(c);
  c.Stop();
  CHECK(!c.started && c.bar == 0 && c.beat == 0 && c.armed);
}

static int Index(int ratio) {
  for (int i = 0; i < kOutRatioCount; ++i) if (kOutRatio[i] == ratio) return i;
  return -1;
}

// how often a rule fires over `pulses` clocks
static int Fires(Counter &c, const OutRule &r, int pulses) {
  int n = 0;
  for (int i = 0; i < pulses; ++i) {
    if (r.Fire(c, c.Tick(true, false))) ++n;
    Idle(c, 100);
  }
  return n;
}

static void TestBeatClockMultiply() {
  // 4/4 at 24 PPQN: x4 = sixteenths, x3 = eighth triplets, x1 = quarters
  Counter c; c.SetBeats(4); c.SetPulsesPerBeat(24);
  CHECK(Fires(c, OutRule::From(Index(4), 24), 96) == 16);
  Counter d; d.SetBeats(4); d.SetPulsesPerBeat(24);
  CHECK(Fires(d, OutRule::From(Index(3), 24), 96) == 12);
  Counter e; e.SetBeats(4); e.SetPulsesPerBeat(24);
  CHECK(Fires(e, OutRule::From(kOutRatioX1, 24), 96) == 4);
  // too coarse a clock: x4 on 1 PPQN falls back to every pulse
  Counter f; f.SetBeats(4); f.SetPulsesPerBeat(1);
  CHECK(Fires(f, OutRule::From(Index(4), 1), 8) == 8);
}

static void TestBeatClockDivide() {
  // /3 in 4/4 runs across bar lines: beats 1, 4, 7, 10 of 12
  Counter c; c.SetBeats(4); c.SetPulsesPerBeat(1);
  CHECK(Fires(c, OutRule::From(Index(-3), 1), 12) == 4);
  // a reset starts the division again on the downbeat
  Counter d; d.SetBeats(4); d.SetPulsesPerBeat(2);
  OutRule half = OutRule::From(Index(-2), 2);
  Fires(d, half, 2);                          // beat 1
  d.Tick(false, true); Idle(d, 500);          // reset
  CHECK(half.Fire(d, d.Tick(true, false)));   // the new downbeat fires
}

// phrase boxes: count filled boxes with a recording painter
struct Recorder {
  int filled = 0;
  void Rect(int, int, int w, int h) { if (w == 6 && h == 7) ++filled; }
  void Frame(int, int, int, int) {}
  void Pixel(int, int) {}
};

static int FilledPhrases(int bar, bool started, bool blink_on) {
  Recorder r; DrawPhrases(r, 0, 0, bar, started, blink_on); return r.filled;
}

static void TestPhrases() {
  CHECK(FilledPhrases(0, true, false) == 0);    // bar 1: first box blinking (off)
  CHECK(FilledPhrases(0, true, true) == 1);     // ... (on)
  CHECK(FilledPhrases(8, true, false) == 1);    // bar 9: first box done
  CHECK(FilledPhrases(31, true, false) == 3);   // bar 32: three done, fourth blinking
  CHECK(FilledPhrases(32, true, false) == 0);   // bar 33: starts over
  CHECK(FilledPhrases(5, false, true) == 0);    // stopped: all empty
  CHECK(kMaxBars % (kPhraseBars * kPhrases) == 0);
}

static void TestQuarter() {
  // 24 pulses per beat: quarters from the pulse count
  Counter c; c.SetBeats(4); c.SetPulsesPerBeat(24);
  CHECK(c.Quarter() == 0);                 // stopped: 1:1:1
  c.Tick(true, false);
  CHECK(c.Quarter() == 0);
  for (int i = 0; i < 6; ++i) c.Tick(true, false);
  CHECK(c.Quarter() == 1);
  for (int i = 0; i < 12; ++i) c.Tick(true, false);
  CHECK(c.Quarter() == 3 && c.beat == 0);
  // 1 pulse per beat: interpolated from the clock interval
  Counter d; d.SetBeats(4);
  d.Tick(true, false); Idle(d, 999);
  d.Tick(true, false);                     // interval 1000
  Idle(d, 260);
  CHECK(d.Quarter() == 1);
  Idle(d, 500);
  CHECK(d.Quarter() == 3);
  Idle(d, 5000);                           // late clock: wait on the last quarter
  CHECK(d.Quarter() == 3);
}

static void TestPhraseCount() {
  Counter c; c.SetBeats(4); c.max_bars = kPhraseCycleBars;
  for (int i = 0; i < 32 * 4; ++i) c.Tick(true, false);
  CHECK(c.bar == 31 && c.beat == 3);      // 32:4
  c.Tick(true, false);
  CHECK(c.bar == 0 && c.beat == 0);       // 1:1 again
}

int main() {
  TestPhraseCount();
  TestQuarter();
  TestPhrases();
  TestFourFour();
  TestFiveEightWithPpqn();
  TestPulsesPerBeat();
  TestResetArmsNextClock();
  TestResetSameTick();
  TestLateReset();
  TestLateResetOnDownbeatNoDoubleTrigger();
  TestBarWrap();
  TestShrinkBeats();
  TestStopTimeout();
  TestSlowClockIsNoStop();
  TestExplicitStop();
  TestBeatClockMultiply();
  TestBeatClockDivide();
  if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
  std::printf("all BeatCount tests passed\n");
  return 0;
}
