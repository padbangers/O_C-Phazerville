// Copyright (c) 2026, padbangers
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

// BeatCount: bar:beat:quarter counter with pulsing beat circles, for Quadrants.
// Counts Clock(0): the clock input (trigger 1 by default) at the PPQN set in
// Clock Setup, or the internal clock when Clock Setup has a multiplier on this
// channel. Reset on trigger 2 by default; Reset() (e.g. internal clock start),
// a reset input and a clock timeout all go back to 1:1:1.
// Out A: the beat, divided or multiplied (/16 ... x8, ClkDivMult as in Clock
// Divider; default x1). Out B: one trigger every 1..32 bars, on the downbeat
// (default every 4 bars).
// Page 1 (cursor on the time signature): the counter. Page 2 (cursor further
// right): Out A, Out B and the count mode (endless, or phrase: 1..32 bars, then
// 1 again).
//
// The counter and drawing code below is constexpr where it can be, and checked
// at compile time by the static_asserts at the end of the beatcount namespace.

#pragma once
#include <stdint.h>

// The drawing helpers are forced inline so they end up in the caller (the
// applet's View(), which the firmware keeps in flash). Section attributes on
// template instances get lost with LTO.
#define BEATCOUNT_UI constexpr inline __attribute__((always_inline))

namespace beatcount {

// Note values for the time signature denominator
static constexpr uint8_t kNote[] = { 2, 4, 8, 16 };
static constexpr int kNoteCount = sizeof(kNote) / sizeof(kNote[0]);

static constexpr int kMaxBeats = 16;
static constexpr int kPhraseBars = 8;     // one phrase indicator per 8 bars
static constexpr int kPhrases = 4;        // 4 phrases = 32 bars, then it starts over
static constexpr int kMaxBars = 992;      // endless count wraps to 1 after this (fits 3 digits)
static constexpr int kPhraseCycleBars = kPhraseBars * kPhrases;  // phrase count: 1..32, then 1 again
static constexpr uint32_t kResetWindow = 83;  // ticks (~5 ms): a reset this late still counts the last clock as the downbeat
static constexpr uint32_t kPulseTicks = 1700; // ~100 ms flash of the current beat
// No clock for this long counts as a stop: back to 1:1. At least 2 s, or four
// times the last clock interval for slow clocks.
static constexpr uint32_t kMinStopTicks = 33333;

static_assert(kMaxBars % kPhraseCycleBars == 0, "endless count must wrap on a phrase boundary");
static_assert(kMaxBars <= 999, "bar field has 3 digits");

// Pulses per quarter note that Clock(0) delivers: the tocks of the running
// clock when Clock Setup has a multiplier on the channel (xN = N per quarter;
// a division counts each tock as one pulse), else the clock input at the
// Clock Setup PPQN.
constexpr int ClockPPQN(bool running, int multiply, int ppqn) {
  if (running && multiply != 0) return multiply > 0 ? multiply : 1;
  return ppqn > 0 ? ppqn : 1;
}

// Clock pulses per counted beat. A beat is one note of the denominator;
// the clock is counted in pulses per quarter. Coarse clocks (e.g. 1 PPQN in x/8)
// count every pulse as one beat.
constexpr int PulsesPerBeat(int ppqn, int note) {
  const int ppb = (ppqn * 4) / note;
  return ppb < 1 ? 1 : ppb;
}

enum Event : uint8_t {
  EVENT_NONE = 0,
  EVENT_BEAT = 1,
  EVENT_BAR = 2,
};

// Out A rate as a position: 0 = x1, -1 .. -15 = /2 .. /16, 1 .. 7 = x2 .. x8,
// so turning right goes faster. ClkDivMult steps: > 0 divide, < 0 multiply.
static constexpr int kRateMin = -15, kRateMax = 7;
constexpr int RateSteps(int pos) { return pos <= 0 ? 1 - pos : -(pos + 1); }
constexpr int StepRate(int pos, int dir) {
  pos += dir;
  return pos < kRateMin ? kRateMin : (pos > kRateMax ? kRateMax : pos);
}
// Stored in 5 bits, two's complement, so 0 (an earlier preset) loads x1
constexpr int SaveRate(int pos) { return pos & 0x1F; }
constexpr int LoadRate(int stored) {
  const int pos = stored >= 16 ? stored - 32 : stored;
  return pos < kRateMin || pos > kRateMax ? 0 : pos;
}

// Out B: a trigger on the downbeat of every Nth bar since the count started
static constexpr uint8_t kBars[] = { 1, 2, 4, 8, 16, 32 };
static constexpr int kBarsCount = sizeof(kBars) / sizeof(kBars[0]);
static constexpr int kBarsDefault = 2;  // every 4 bars
static_assert(kBars[kBarsDefault] == 4, "default: every 4 bars");
// Stored in 3 bits so that 0 (a preset of an earlier version) loads the default
constexpr int SaveBars(int idx) { return idx ^ kBarsDefault; }
constexpr int LoadBars(int stored) {
  const int idx = stored ^ kBarsDefault;
  return idx < kBarsCount ? idx : kBarsDefault;
}

struct Counter {
  int beats = 4;          // numerator
  int pulses_per_beat = 1;
  int max_bars = kMaxBars; // kMaxBars (endless) or kPhraseCycleBars

  int bar = 0;            // 0-based
  int beat = 0;           // 0-based
  int sub = 0;            // pulse within the beat
  bool started = false;   // has seen a clock since the last reset
  bool armed = true;      // next clock is the downbeat
  uint32_t ticks_since_clock = 0xFFFFFFFF;
  uint32_t pulse = 0;     // flash countdown for the current beat
  uint32_t interval = 0;  // ticks between the last two clocks

  constexpr void Arm() { armed = true; }

  // Transport stopped: show 1:1 again, the next clock is the downbeat.
  constexpr void Stop() {
    bar = beat = sub = 0;
    started = false;
    armed = true;
    pulse = 0;
    interval = 0;
    ticks_since_clock = 0xFFFFFFFF;
  }

  // quarter of the current beat, 0..3 (the third field, as on the Temps Utile),
  // from the pulses within the beat
  constexpr int Quarter() const { return sub * 4 / pulses_per_beat; }

  constexpr uint32_t StopTicks() const {
    const uint32_t slow = interval * 4;
    return slow > kMinStopTicks ? slow : kMinStopTicks;
  }

  constexpr void SetBeats(int n) {
    beats = n < 1 ? 1 : (n > kMaxBeats ? kMaxBeats : n);
    if (beat >= beats) beat = beats - 1;
  }
  constexpr void SetPulsesPerBeat(int ppb) {
    pulses_per_beat = ppb < 1 ? 1 : ppb;
    if (sub >= pulses_per_beat) sub = 0;
  }

  // One ISR tick. Returns a combination of Event flags.
  constexpr uint8_t Tick(bool clock, bool reset) {
    uint8_t events = EVENT_NONE;
    if (ticks_since_clock != 0xFFFFFFFF) ++ticks_since_clock;
    if (pulse) --pulse;
    // only once the tempo is known; after a single clock we are still at 1:1 anyway
    if (started && interval && !clock && ticks_since_clock > StopTicks()) Stop();

    if (reset) {
      if (!clock && started && ticks_since_clock <= kResetWindow) {
        // the reset arrived just after the clock: that clock was the downbeat
        const bool already = bar == 0 && beat == 0 && sub == 0;
        Downbeat();
        if (!already) events |= EVENT_BAR | EVENT_BEAT;
      } else {
        armed = true;
      }
    }

    if (clock) {
      if (started && ticks_since_clock != 0xFFFFFFFF) interval = ticks_since_clock;
      ticks_since_clock = 0;
      if (armed || !started) {
        Downbeat();
        events |= EVENT_BAR | EVENT_BEAT;
      } else if (++sub >= pulses_per_beat) {
        sub = 0;
        events |= EVENT_BEAT;
        pulse = kPulseTicks;
        if (++beat >= beats) {
          beat = 0;
          events |= EVENT_BAR;
          if (++bar >= max_bars) bar = 0;
        }
      }
    }
    return events;
  }

private:
  constexpr void Downbeat() {
    armed = false;
    started = true;
    bar = beat = sub = 0;
    pulse = kPulseTicks;
  }
};

// Out B fires on the downbeat of bars 1, 1 + n, 1 + 2n ... of the count
constexpr bool BarsOut(const Counter &c, uint8_t events, int n) {
  return (events & EVENT_BAR) && c.bar % n == 0;
}
static_assert([] {
  for (int n : kBars) if (kMaxBars % n || kPhraseCycleBars % n) return false;
  return true;
}(), "Out B keeps its rhythm when the count wraps");

// ---------------------------------------------------------------------------
// Drawing. G needs Rect(x, y, w, h), in applet coordinates (64 px wide).

template <typename G>
BEATCOUNT_UI void FillCircle(G &g, int cx, int cy, int r) {
  for (int dy = -r; dy <= r; ++dy) {
    int dx = 0;
    while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r) ++dx;
    g.Rect(cx - dx, cy + dy, 2 * dx + 1, 1);
  }
}

template <typename G>
BEATCOUNT_UI void RingCircle(G &g, int cx, int cy, int r) {
  // outline only: rows of the disc minus the inner disc
  for (int dy = -r; dy <= r; ++dy) {
    int dx = 0;
    while ((dx + 1) * (dx + 1) + dy * dy <= r * r + r) ++dx;
    int ix = -1;
    const int ri = r - 1;
    if (dy * dy <= ri * ri + ri) {
      ix = 0;
      while ((ix + 1) * (ix + 1) + dy * dy <= ri * ri + ri) ++ix;
    }
    if (ix < 0) {
      g.Rect(cx - dx, cy + dy, 2 * dx + 1, 1);
    } else {
      g.Rect(cx - dx, cy + dy, dx - ix, 1);
      g.Rect(cx + ix + 1, cy + dy, dx - ix, 1);
    }
  }
}

// Beat circles: one per beat of the bar. The current beat is filled and flashes
// a bit bigger right after it starts; beat 1 carries a dot when it isn't current.
// Up to 8 beats sit in one row; more are split evenly over two rows whose
// columns line up (12 = 6 + 6, 13 = 7 + 6, 16 = 8 + 8). The circle size follows
// the row length. Area: y = top .. top + 18
struct BeatLayout {
  int per_row, rows, pitch, r;
  constexpr BeatLayout(int beats)
    : per_row(0), rows(beats > 8 ? 2 : 1), pitch(8), r(3) {
    per_row = (beats + rows - 1) / rows;
    if (rows == 1 && per_row <= 4) { pitch = 16; r = 5; }
    else if (rows == 1 && per_row <= 6) { pitch = 10; r = 4; }
    else if (per_row <= 6) pitch = 10;
  }
  constexpr int x0() const { return (64 - per_row * pitch) / 2 + pitch / 2; }
};

template <typename G>
BEATCOUNT_UI void DrawBeats(G &g, int top, int beats, int current, bool pulse) {
  const BeatLayout l(beats);
  for (int i = 0; i < beats; ++i) {
    const int row = i / l.per_row;
    const int cx = l.x0() + (i % l.per_row) * l.pitch;
    const int cy = l.rows == 1 ? top + 8 : top + 4 + row * 10;

    if (i == current) {
      FillCircle(g, cx, cy, pulse ? l.r + 1 : l.r);
    } else {
      RingCircle(g, cx, cy, l.r);
      if (i == 0) {
        if (l.r >= 5) g.Rect(cx - 1, cy - 1, 3, 3);
        else g.Rect(cx, cy, 1, 1);
      }
    }
  }
}

// Phrase indicator for phrase mixing: one small box per 8 bars, 32 bars in
// all. Finished phrases are filled, the current one blinks, later ones are
// empty. Area: x .. x + 26, y .. y + 6
static constexpr int kPhraseBoxW = 6, kPhraseBoxH = 7;

template <typename G>
BEATCOUNT_UI void DrawPhrases(G &g, int x, int y, int bar, bool started, bool blink_on) {
  const int w = kPhraseBoxW, h = kPhraseBoxH, gap = 1;
  const int current = started ? (bar / kPhraseBars) % kPhrases : -1;
  for (int i = 0; i < kPhrases; ++i, x += w + gap) {
    if (i < current || (i == current && blink_on)) {
      g.Rect(x, y, w, h);
    } else {
      g.Rect(x, y, w, 1);
      g.Rect(x, y + h - 1, w, 1);
      g.Rect(x, y + 1, 1, h - 2);
      g.Rect(x + w - 1, y + 1, 1, h - 2);
    }
  }
}

// One 7-segment digit, w x h, stroke t. The 1 has a flag and a foot so that
// every digit fills the same cell.
static constexpr uint8_t kSegments[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };

template <typename G>
BEATCOUNT_UI void DrawDigit(G &g, int x, int y, int w, int h, int t, int d) {
  const int mid = (h - t) / 2;
  if (d == 1) {
    const int sx = x + (w - t) / 2;
    g.Rect(sx, y, t, h);
    g.Rect(x + 1, y, sx - x - 1, t);
    g.Rect(x, y + h - t, w, t);
    return;
  }
  const uint8_t s = kSegments[d % 10];
  if (s & 0x01) g.Rect(x, y, w, t);                       // a
  if (s & 0x02) g.Rect(x + w - t, y, t, mid + t);         // b
  if (s & 0x04) g.Rect(x + w - t, y + mid, t, h - mid);   // c
  if (s & 0x08) g.Rect(x, y + h - t, w, t);               // d
  if (s & 0x10) g.Rect(x, y + mid, t, h - mid);           // e
  if (s & 0x20) g.Rect(x, y, t, mid + t);                 // f
  if (s & 0x40) g.Rect(x, y + mid, w, t);                 // g
}

// "bar:beat:quarter" in fixed fields: 3 bar digits (right-aligned), 1 or 2
// beat digits depending on the time signature and 1 quarter digit, so the
// counter only changes width with the time signature. Area: y = top .. top + 18
struct CounterLayout {
  static constexpr int h = 19, t = 2, gap = 2, colon = 2;
  int beat_digits, w, width;
  constexpr CounterLayout(int beats)
    : beat_digits(beats > 9 ? 2 : 1), w(beats > 9 ? 7 : 9),
      width((4 + beat_digits) * w + (1 + beat_digits) * gap + 2 * (gap + colon + gap)) {}
};

template <typename G>
BEATCOUNT_UI void DrawCounter(G &g, int top, int bar, int beat, int quarter, int beats) {
  const CounterLayout l(beats);
  const int w = l.w, h = l.h, t = l.t, gap = l.gap, colon = l.colon;
  int x = (64 - l.width) / 2;

  // bar field
  const int digits[3] = { bar / 100 % 10, bar / 10 % 10, bar % 10 };
  const int first = bar >= 100 ? 0 : (bar >= 10 ? 1 : 2);
  for (int i = 0; i < 3; ++i, x += w + gap)
    if (i >= first) DrawDigit(g, x, top, w, h, t, digits[i]);

  for (int field = 0; field < 2; ++field) {
    // colon
    g.Rect(x, top + 4, colon, colon);
    g.Rect(x, top + h - 4 - colon, colon, colon);
    x += colon + gap;
    if (field == 0) {
      // beat field
      if (l.beat_digits == 2) {
        if (beat >= 10) DrawDigit(g, x, top, w, h, t, beat / 10);
        x += w + gap;
      }
      DrawDigit(g, x, top, w, h, t, beat % 10);
      x += w + gap;
    } else {
      DrawDigit(g, x, top, w, h, t, quarter);
    }
  }
}

// ---------------------------------------------------------------------------
// Compile-time checks. Each one runs the counter (or a drawing routine) at
// compile time; the firmware doesn't build if one of them fails.
namespace check {

constexpr Counter Make(int beats, int ppb = 1, int max_bars = kMaxBars) {
  Counter c;
  c.SetBeats(beats);
  c.SetPulsesPerBeat(ppb);
  c.max_bars = max_bars;
  return c;
}
constexpr Counter Idle(Counter c, int ticks) {
  while (ticks-- > 0) c.Tick(false, false);
  return c;
}
// n clocks, `gap` idle ticks after each
constexpr Counter Clocks(Counter c, int n, int gap = 200) {
  while (n-- > 0) { c.Tick(true, false); c = Idle(c, gap); }
  return c;
}
// events of the next clock (or reset)
constexpr uint8_t NextClock(Counter c) { return c.Tick(true, false); }
constexpr Counter Reset(Counter c) { c.Tick(false, true); return c; }
constexpr uint8_t ResetEvents(Counter c) { return c.Tick(false, true); }
constexpr Counter ShrinkBeats(Counter c, int beats) { c.SetBeats(beats); return c; }
constexpr Counter Stopped(Counter c) { c.Stop(); return c; }
constexpr bool At(const Counter &c, int bar, int beat) { return c.started && c.bar == bar && c.beat == beat; }
// Out B triggers over `clocks` clocks, every `n` bars
constexpr int BarsFires(Counter c, int n, int clocks) {
  int fired = 0;
  while (clocks-- > 0) { if (BarsOut(c, c.Tick(true, false), n)) ++fired; }
  return fired;
}
// one Tick around the stop timeout: `before` ticks before it runs out
constexpr Counter NearStop(Counter c, int before) {
  c.ticks_since_clock = c.StopTicks() - before;
  c.Tick(false, false);
  return c;
}

constexpr Counter k44 = Make(4);

// counting
static_assert(!k44.started && k44.armed, "starts waiting for the first clock");
static_assert(NextClock(k44) == (EVENT_BAR | EVENT_BEAT), "first clock is the downbeat");
static_assert(At(Clocks(k44, 1), 0, 0), "first clock: 1:1");
static_assert(NextClock(Clocks(k44, 1)) == EVENT_BEAT, "second clock: next beat");
static_assert(At(Clocks(k44, 4), 0, 3), "fourth clock: 1:4");
static_assert(NextClock(Clocks(k44, 4)) == (EVENT_BAR | EVENT_BEAT), "fifth clock: next bar");
static_assert(At(Clocks(k44, 5), 1, 0), "fifth clock: 2:1");

// pulses per beat
static_assert(PulsesPerBeat(24, 4) == 24 && PulsesPerBeat(24, 8) == 12 && PulsesPerBeat(96, 16) == 24, "PPQN per note value");
static_assert(PulsesPerBeat(1, 8) == 1, "too coarse a clock: every pulse is a beat");
static_assert(PulsesPerBeat(1, 2) == 2, "half notes at 1 PPQN: 2 pulses");
// 5/8 with a 4 PPQN clock: 2 pulses per eighth
constexpr Counter k58 = Make(5, PulsesPerBeat(4, 8));
static_assert(NextClock(Clocks(k58, 1)) == EVENT_NONE, "5/8: second pulse of beat 1");
static_assert(At(Clocks(k58, 3), 0, 1), "5/8: third pulse is beat 2");
static_assert(At(Clocks(k58, 10), 0, 4) && Clocks(k58, 10).sub == 1, "5/8: last pulse of the bar");
static_assert(At(Clocks(k58, 11), 1, 0), "5/8: then the next bar");

// reset
static_assert(At(Clocks(Idle(Reset(Clocks(Make(3), 2)), 500), 1), 0, 0), "a late reset makes the next clock the downbeat");
static_assert(At(Idle(Reset(Clocks(Make(3), 2)), 500), 0, 1), "... and changes nothing before it");
static_assert([] { Counter c = Clocks(k44, 3); return c.Tick(true, true); }() == (EVENT_BAR | EVENT_BEAT),
              "reset and clock together: that clock is the downbeat");
// reset ~2.4 ms after the clock of 1:3: that clock was the downbeat
constexpr Counter kLate = Idle(Clocks(k44, 3, 0), 40);
static_assert(ResetEvents(kLate) == (EVENT_BAR | EVENT_BEAT) && At(Reset(kLate), 0, 0), "reset just after a clock moves it to 1:1");
static_assert(At(Clocks(Reset(kLate), 1), 0, 1), "... and counts on from there");
static_assert(ResetEvents(Idle(Clocks(k44, 1, 0), 10)) == EVENT_NONE, "late reset on the downbeat: no second trigger");
static_assert(ResetEvents(Idle(Clocks(k44, 3, 0), kResetWindow + 1)) == EVENT_NONE, "too late a reset waits for the next clock");

// bar wrap and count modes
static_assert(At(Clocks(Make(1), kMaxBars + 1, 0), 0, 0), "endless count wraps to 1 after kMaxBars");
static_assert(At(Clocks(Make(4, 1, kPhraseCycleBars), 32 * 4, 0), 31, 3), "phrase count: 32:4 ...");
static_assert(At(Clocks(Make(4, 1, kPhraseCycleBars), 32 * 4 + 1, 0), 0, 0), "... then 1:1 again");

// time signature changes
static_assert(ShrinkBeats(Clocks(Make(7), 7), 3).beat == 2, "shorter bar: clamp to its last beat");
static_assert(At(Clocks(ShrinkBeats(Clocks(Make(7), 7), 3), 1), 1, 0), "... and the next clock starts the next bar");
// clock resolution: Clock Setup PPQN, or the multiplier of the running clock
static_assert(ClockPPQN(false, 0, 24) == 24 && ClockPPQN(true, 0, 24) == 24, "clock input: Clock Setup PPQN");
static_assert(ClockPPQN(false, 4, 24) == 24, "stopped clock: the input, whatever the multiplier");
static_assert(ClockPPQN(true, 4, 24) == 4 && ClockPPQN(true, -3, 24) == 1, "running clock with multiplier: its tocks");
static_assert(ClockPPQN(false, 0, 0) == 1, "PPQN 0: every pulse a quarter");
constexpr Counter WithPulsesPerBeat(Counter c, int ppb) { c.SetPulsesPerBeat(ppb); return c; }
static_assert(WithPulsesPerBeat(Clocks(Make(4, 24), 19, 0), 4).sub == 0, "coarser clock mid-beat: start the beat's pulses again");
static_assert(WithPulsesPerBeat(Clocks(Make(4, 24), 3, 0), 4).sub == 2, "... unless the pulse still fits");

// stop
static_assert(At(NearStop(Clocks(k44, 3), 1), 0, 2), "no stop before the timeout");
static_assert(!NearStop(Clocks(k44, 3), 0).started && At(Clocks(NearStop(Clocks(k44, 3), 0), 1), 0, 0),
              "stop after the timeout, then the next clock is the downbeat");
static_assert(Clocks(k44, 3).StopTicks() == kMinStopTicks, "fast clock: the minimum timeout");
static_assert(Clocks(k44, 2, 999).interval == 1000, "the clock interval is measured");
// 1 PPQN at 20 BPM: 3 s (50000 ticks) between clocks must not count as a stop
constexpr Counter WithInterval(Counter c, uint32_t interval) { c.interval = interval; return c; }
static_assert(WithInterval(k44, 50000).StopTicks() == 200000, "slow clock: four clock intervals");
static_assert(At(NearStop(WithInterval(Clocks(k44, 3), 50000), 1), 0, 2), "3 s between clocks is no stop");
static_assert(!NearStop(WithInterval(Clocks(k44, 3), 50000), 0).started, "... 4 x 3 s is");
static_assert(Clocks(k44, 1, 50000).started, "a single clock never times out (tempo unknown)");
static_assert(Stopped(Clocks(Make(3), 2)).armed && !Stopped(Clocks(Make(3), 2)).started, "explicit stop: back to 1:1, armed");

// quarters
static_assert(k44.Quarter() == 0, "stopped: quarter 1");
static_assert(Clocks(Make(4, 24), 1, 0).Quarter() == 0, "24 PPQN, pulse 1: quarter 1");
static_assert(Clocks(Make(4, 24), 7, 0).Quarter() == 1, "24 PPQN, pulse 7: quarter 2");
static_assert(Clocks(Make(4, 24), 19, 0).Quarter() == 3, "24 PPQN, pulse 19: quarter 4");
static_assert(Clocks(Make(4, 2), 2, 0).Quarter() == 2, "2 pulses per beat: quarters 1 and 3");
static_assert(Clocks(Make(4), 2, 999).Quarter() == 0, "1 pulse per beat: always quarter 1");

// Out A: every beat
static_assert(NextClock(Clocks(Make(4, 24), 1)) == EVENT_NONE && NextClock(Clocks(Make(4, 24), 24)) == EVENT_BEAT,
              "24 PPQN: a beat every 24 pulses");

// Out B: every n bars, on the downbeat (4/4, 1 PPQN)
static_assert(BarsFires(k44, 1, 4 * 8) == 8, "every bar");
static_assert(BarsFires(k44, 4, 4 * 8) == 2, "every 4 bars: bars 1 and 5");
static_assert(BarsFires(k44, 4, 4 * 4 + 1) == 2 && BarsFires(k44, 4, 4 * 4) == 1, "... the second on the downbeat of bar 5");
static_assert(BarsFires(Make(4, 1, kPhraseCycleBars), 32, 4 * 64) == 2, "every 32 bars, also across the phrase wrap");
static_assert(BarsFires(Clocks(k44, 6), 4, 1) == 0 && BarsFires(Idle(Reset(Clocks(k44, 6)), 500), 4, 1) == 1,
              "a reset starts the bars again: trigger on the next downbeat");
static_assert(BarsOut(Reset(Idle(Clocks(k44, 6, 0), 40)), ResetEvents(Idle(Clocks(k44, 6, 0), 40)), 4),
              "reset just after a clock: trigger right away");
static_assert(NextClock(NearStop(Clocks(k44, 6), 0)) == (EVENT_BAR | EVENT_BEAT), "after a stop: the next clock is a downbeat");
static_assert([] {
  for (int i = 0; i < kBarsCount; ++i) if (LoadBars(SaveBars(i)) != i || SaveBars(i) > 7) return false;
  return true;
}(), "Out B is saved and loaded in 3 bits");
static_assert(LoadBars(0) == kBarsDefault, "a preset of an earlier version: every 4 bars");
static_assert(LoadBars(SaveBars(kBarsCount)) == kBarsDefault, "an invalid stored value: the default");

// Out A rate
static_assert(RateSteps(0) == 1 && RateSteps(-1) == 2 && RateSteps(kRateMin) == 16, "x1, /2 ... /16");
static_assert(RateSteps(1) == -2 && RateSteps(kRateMax) == -8, "x2 ... x8 (never -1: that is x1 again)");
static_assert(StepRate(0, 1) == 1 && StepRate(0, -1) == -1, "turning right goes faster");
static_assert(StepRate(kRateMin, -1) == kRateMin && StepRate(kRateMax, 1) == kRateMax, "ends stop");
static_assert([] {
  for (int pos = kRateMin; pos <= kRateMax; ++pos) if (LoadRate(SaveRate(pos)) != pos) return false;
  return true;
}(), "Out A is saved and loaded in 5 bits");
static_assert(LoadRate(0) == 0 && LoadRate(SaveRate(kRateMax + 1)) == 0, "an earlier preset or an invalid value: x1");

// phrase boxes: count the filled ones
struct Recorder {
  int filled = 0;
  constexpr void Rect(int, int, int w, int h) { if (w == kPhraseBoxW && h == kPhraseBoxH) ++filled; }
};
constexpr int FilledPhrases(int bar, bool started, bool blink_on) {
  Recorder r;
  DrawPhrases(r, 0, 0, bar, started, blink_on);
  return r.filled;
}
static_assert(FilledPhrases(0, true, false) == 0 && FilledPhrases(0, true, true) == 1, "bar 1: first box blinks");
static_assert(FilledPhrases(8, true, false) == 1, "bar 9: first box done");
static_assert(FilledPhrases(31, true, false) == 3, "bar 32: three done, fourth blinks");
static_assert(FilledPhrases(32, true, false) == 0, "bar 33: starts over");
static_assert(FilledPhrases(5, false, true) == 0, "stopped: all empty");

// layout: everything fits the 64 px applet
constexpr bool LayoutFits() {
  for (int beats = 1; beats <= kMaxBeats; ++beats) {
    const BeatLayout b(beats);
    if (b.per_row * b.rows < beats || b.per_row * b.pitch > 64 || b.rows * 10 > 20) return false;
    const CounterLayout c(beats);
    if (c.width > 64) return false;
  }
  return true;
}
static_assert(LayoutFits(), "beat circles and counter fit 64 px for every time signature");
static_assert(BeatLayout(16).per_row == 8 && BeatLayout(13).per_row == 7 && BeatLayout(12).per_row == 6, "two rows line up");

} // namespace check
} // namespace beatcount

#ifndef BEATCOUNT_CORE_ONLY  // the desktop preview (test/beatcount) uses only the code above

#include "../util/clkdivmult.h"

class BeatCount : public HemisphereApplet {
public:
  enum Cursor {
    BEATS,      // page 1: time signature
    NOTE,
    OUT_A,      // page 2: Out A rate
    OUT_B,      //         Out B every n bars
    COUNT_MODE, //         endless or phrase count
    CURSOR_LAST = COUNT_MODE
  };

  const char* applet_name() {
    return "BeatCount";
  }
  const uint8_t* applet_icon() {
    return kIcon;
  }

  void Start();
  void Reset() { counter.Arm(); }

  // runs in the ISR; in flash like BitBeat/EnvSeq, RAM1 is full
  void Controller();

  void View();
  void AuxButton();
  void OnEncoderMove(int direction);
  uint64_t OnDataRequest();
  void OnDataReceive(uint64_t data);

protected:
  void SetHelp();

private:
  static constexpr uint8_t kIcon[8] = { 0xE7, 0xA7, 0xE7, 0x00, 0x00, 0xE7, 0xA5, 0xE7 };

  int cursor = 0;
  int beats = 4;
  int note_idx = 1;
  int rate = 0;          // Out A: beatcount::RateSteps(rate), x1 by default
  ClkDivMult out_a;
  int bars_idx = beatcount::kBarsDefault;  // Out B: every kBars[bars_idx] bars
  bool phrase = false;   // count 1..32 bars, then 1 again
  beatcount::Counter counter;

  struct Painter {
    const BeatCount *a;
    __attribute__((always_inline)) void Rect(int x, int y, int w, int h) { if (w > 0 && h > 0) a->gfxRect(x, y, w, h); }
  };

  void DrawSettings();
  void ApplySettings();
};

FLASHMEM void BeatCount::Start() {
  beats = 4;
  note_idx = 1;   // x/4
  rate = 0;
  bars_idx = beatcount::kBarsDefault;
  phrase = false;
  counter = beatcount::Counter();
  ApplySettings();
}

FLASHMEM void BeatCount::Controller() {
  // Clock Setup (PPQN, multiplier, running) can change at any time, also when
  // a preset's clock data loads after the applets: follow it here
  const int ppqn = beatcount::ClockPPQN(HS::clock_m.IsRunning(), HS::clock_m.GetMultiply(io_offset),
                                        HS::clock_m.GetClockPPQN());
  counter.SetPulsesPerBeat(beatcount::PulsesPerBeat(ppqn, beatcount::kNote[note_idx]));

  const uint8_t events = counter.Tick(Clock(0), Clock(1));
  const bool beat = events & beatcount::EVENT_BEAT;
  // dividing counts beats from bar 1, so /n fires on the downbeat
  if (beat && counter.bar == 0 && counter.beat == 0) out_a.Reset();
  if (out_a.Tick(beat)) ClockOut(0);
  if (beatcount::BarsOut(counter, events, beatcount::kBars[bars_idx])) ClockOut(1);
}

FLASHMEM void BeatCount::View() {
  // top row: the time signature
  gfxPos(1, 13);
  gfxStartCursor();
  gfxPrint(beats);
  gfxEndCursor(cursor == BEATS);
  gfxPrint("/");
  gfxStartCursor();
  gfxPrint(beatcount::kNote[note_idx]);
  gfxEndCursor(cursor == NOTE);

  Painter p{this};
  // phrase boxes, right of the time signature; the current one blinks
  beatcount::DrawPhrases(p, 36, 13, counter.bar, counter.started, CursorBlink());

  if (cursor >= OUT_A) {
    DrawSettings();
    return;
  }
  SetLabel(cursor == BEATS ? "Beats/bar" : "Note value");
  beatcount::DrawBeats(p, 23, counter.beats, counter.started ? counter.beat : -1, counter.pulse > 0);
  beatcount::DrawCounter(p, 43, counter.bar + 1, counter.beat + 1, counter.Quarter() + 1, counter.beats);
}

// Page 2: the outputs and the count mode, with the running count as text below
FLASHMEM void BeatCount::DrawSettings() {
  gfxPrint(1, 24, "Out A");
  gfxPos(43, 24);
  gfxStartCursor();
  const int steps = beatcount::RateSteps(rate);
  gfxPrint(steps > 1 ? "/" : "x");
  gfxPrint(steps > 0 ? steps : -steps);
  gfxEndCursor(cursor == OUT_A);

  gfxPrint(1, 34, "Out B");
  gfxPos(43, 34);
  gfxStartCursor();
  gfxPrint("/");
  gfxPrint(beatcount::kBars[bars_idx]);
  gfxEndCursor(cursor == OUT_B);

  gfxPrint(1, 44, "Count");
  gfxPos(43, 44);
  gfxStartCursor();
  gfxPrint(phrase ? "Phr" : "End");
  gfxEndCursor(cursor == COUNT_MODE);
  SetLabel(cursor == OUT_A ? "Beat rate" : (cursor == OUT_B ? "Bars/trig" : "End/32 bar"));

  gfxPos(1, 55);
  gfxPrint(counter.bar + 1);
  gfxPrint(":");
  gfxPrint(counter.beat + 1);
  gfxPrint(":");
  gfxPrint(counter.Quarter() + 1);
}

// Aux button: restart the count on the next clock
FLASHMEM void BeatCount::AuxButton() {
  counter.Arm();
  CancelEdit();
}

FLASHMEM void BeatCount::OnEncoderMove(int direction) {
  if (!EditMode()) {
    MoveCursor(cursor, direction, CURSOR_LAST);
    return;
  }
  switch (cursor) {
    case BEATS:
      beats = constrain(beats + direction, 1, beatcount::kMaxBeats);
      break;
    case NOTE:
      note_idx = constrain(note_idx + direction, 0, beatcount::kNoteCount - 1);
      break;
    case OUT_A:
      rate = beatcount::StepRate(rate, direction);
      break;
    case OUT_B:
      bars_idx = constrain(bars_idx + direction, 0, beatcount::kBarsCount - 1);
      break;
    case COUNT_MODE:
      phrase = direction > 0;
      break;
  }
  ApplySettings();
}

FLASHMEM uint64_t BeatCount::OnDataRequest() {
  uint64_t data = 0;
  Pack(data, PackLocation {0, 4}, beats - 1);
  Pack(data, PackLocation {4, 2}, note_idx);
  // bits 9..12 and 14..17 held the output settings of earlier versions
  Pack(data, PackLocation {13, 1}, phrase);
  Pack(data, PackLocation {18, 3}, beatcount::SaveBars(bars_idx));
  Pack(data, PackLocation {21, 5}, beatcount::SaveRate(rate));
  return data;
}

FLASHMEM void BeatCount::OnDataReceive(uint64_t data) {
  beats = Unpack(data, PackLocation {0, 4}) + 1;
  note_idx = constrain((int)Unpack(data, PackLocation {4, 2}), 0, beatcount::kNoteCount - 1);
  phrase = Unpack(data, PackLocation {13, 1});
  bars_idx = beatcount::LoadBars(Unpack(data, PackLocation {18, 3}));
  rate = beatcount::LoadRate(Unpack(data, PackLocation {21, 5}));
  counter.Arm();
  ApplySettings();
}

FLASHMEM void BeatCount::SetHelp() {
  //                    "-------" <-- Label size guide
  help[HELP_DIGITAL1] = "Clock";
  help[HELP_DIGITAL2] = "Reset";
  help[HELP_CV1]      = "";
  help[HELP_CV2]      = "";
  help[HELP_OUT1]     = "Beat";  // divided / multiplied
  help[HELP_OUT2]     = "Bars";
  help[HELP_EXTRA1]   = "Aux: restart count";
  help[HELP_EXTRA2]   = "Page 2: outs, count";
  //                    "---------------------" <-- Extra text size guide
}

FLASHMEM void BeatCount::ApplySettings() {
  out_a.Set(beatcount::RateSteps(rate));
  counter.SetBeats(beats);
  counter.max_bars = phrase ? beatcount::kPhraseCycleBars : beatcount::kMaxBars;
  if (counter.bar >= counter.max_bars) counter.bar %= counter.max_bars;
}

#endif // BEATCOUNT_CORE_ONLY
