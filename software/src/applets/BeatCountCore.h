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

// BeatCount core: counter logic and drawing, free of any firmware dependencies
// so it can be tested and previewed on a desktop (see test/beatcount).

#pragma once
#include <stdint.h>

// The drawing helpers are forced inline so they end up in the caller (the
// applet's View(), which the firmware keeps in flash). Section attributes on
// template instances get lost with LTO.
#define BEATCOUNT_UI inline __attribute__((always_inline))

namespace beatcount {

// Note values for the time signature denominator
static constexpr uint8_t kNote[] = { 2, 4, 8, 16 };
static constexpr int kNoteCount = sizeof(kNote) / sizeof(kNote[0]);

static constexpr int kMaxBeats = 16;
static constexpr int kPhraseBars = 8;     // one phrase indicator per 8 bars
static constexpr int kPhrases = 4;        // 4 phrases = 32 bars, then it starts over
static constexpr int kMaxBars = 992;      // endless count wraps to 1 after this (a multiple of 32, fits 3 digits)
static constexpr int kPhraseCycleBars = kPhraseBars * kPhrases;  // phrase count: 1..32, then 1 again
static constexpr uint32_t kResetWindow = 83;  // ticks (~5 ms): a reset this late still counts the last clock as the downbeat
static constexpr uint32_t kPulseTicks = 1700; // ~100 ms flash of the current beat
// No clock for this long counts as a stop: back to 1:1. At least 2 s, or four
// times the last clock interval for slow clocks.
static constexpr uint32_t kMinStopTicks = 33333;

// Clock pulses per counted beat. A beat is one note of the denominator;
// the clock is counted in pulses per quarter. Coarse clocks (e.g. 1 PPQN in x/8)
// count every pulse as one beat.
inline int PulsesPerBeat(int ppqn, int note) {
  int ppb = (ppqn * 4) / note;
  return ppb < 1 ? 1 : ppb;
}

enum Event : uint8_t {
  EVENT_NONE = 0,
  EVENT_BEAT = 1,
  EVENT_BAR = 2,
  EVENT_CLOCK = 4,  // every counted clock pulse
};

// Beat clock output: the beat multiplied or divided, independent of the time
// signature shown on the display.
static constexpr int8_t kOutRatio[] = { 8, 6, 4, 3, 2, 1, -2, -3, -4, -6, -8, -16 }; // >0: xN, <0: /N
static constexpr int kOutRatioCount = sizeof(kOutRatio) / sizeof(kOutRatio[0]);
static constexpr int kOutRatioX1 = 5;  // index of x1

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
  uint32_t total_beats = 0; // beats since the last reset/start, for output division

  void Arm() { armed = true; }

  // Transport stopped: show 1:1 again, the next clock is the downbeat.
  void Stop() {
    bar = beat = sub = 0;
    started = false;
    armed = true;
    pulse = 0;
    interval = 0;
    total_beats = 0;
    ticks_since_clock = 0xFFFFFFFF;
  }

  // quarter of the current beat, 0..3 (the third field, as on the Temps Utile).
  // With fewer than 4 clocks per beat it is interpolated from the clock interval.
  int Quarter() const {
    if (!started) return 0;
    uint32_t q4 = sub * 4u;
    if (pulses_per_beat < 4 && interval)  // late clock: wait on the last quarter
      q4 += ticks_since_clock < interval ? ticks_since_clock * 4u / interval : 3;
    const int q = q4 / pulses_per_beat;
    return q > 3 ? 3 : q;
  }

  uint32_t StopTicks() const {
    const uint32_t slow = interval * 4;
    return slow > kMinStopTicks ? slow : kMinStopTicks;
  }

  void SetBeats(int n) {
    beats = n < 1 ? 1 : (n > kMaxBeats ? kMaxBeats : n);
    if (beat >= beats) beat = beats - 1;
  }
  void SetPulsesPerBeat(int ppb) {
    pulses_per_beat = ppb < 1 ? 1 : ppb;
    if (sub >= pulses_per_beat) sub = 0;
  }

  // One ISR tick. Returns a combination of Event flags.
  uint8_t Tick(bool clock, bool reset) {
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
      events |= EVENT_CLOCK;
      if (started && ticks_since_clock != 0xFFFFFFFF) interval = ticks_since_clock;
      ticks_since_clock = 0;
      if (armed || !started) {
        Downbeat();
        events |= EVENT_BAR | EVENT_BEAT;
      } else if (++sub >= pulses_per_beat) {
        sub = 0;
        ++total_beats;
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
  void Downbeat() {
    armed = false;
    started = true;
    bar = beat = sub = 0;
    total_beats = 0;
    pulse = kPulseTicks;
  }
};

// The beat clock setting reduced to one cheap test for the ISR, worked out
// whenever the setting or the clock resolution changes.
// Multiplying counts clock pulses inside the beat, so it needs a clock at least
// as fine as the factor (e.g. x4 needs 4 pulses per beat); a coarser clock gives
// the closest possible rate. Dividing counts beats since the last reset/start.
struct OutRule {
  enum Kind : uint8_t { PULSES, BEATS };
  uint8_t kind = BEATS;
  uint8_t n = 1;

  static OutRule From(int ratio_idx, int pulses_per_beat) {
    OutRule r;
    if (ratio_idx < 0 || ratio_idx >= kOutRatioCount) ratio_idx = kOutRatioX1;
    const int ratio = kOutRatio[ratio_idx];
    if (ratio > 0) {
      int step = pulses_per_beat / ratio;
      r.kind = PULSES;
      r.n = step < 1 ? 1 : (step > 255 ? 255 : step);
    } else {
      r.kind = BEATS;
      r.n = -ratio;
    }
    return r;
  }

  bool Fire(const Counter &c, uint8_t events) const {
    if (kind == PULSES) return (events & EVENT_CLOCK) && c.sub % n == 0;
    return (events & EVENT_BEAT) && c.total_beats % n == 0;
  }
};

// ---------------------------------------------------------------------------
// Drawing. G needs Rect(x, y, w, h), Frame(x, y, w, h) and Pixel(x, y),
// all in applet coordinates (64 px wide).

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
inline void BeatLayout(int beats, int &per_row, int &rows, int &pitch, int &r) {
  rows = beats > 8 ? 2 : 1;
  per_row = (beats + rows - 1) / rows;
  if (rows == 1 && per_row <= 4) { pitch = 16; r = 5; }
  else if (rows == 1 && per_row <= 6) { pitch = 10; r = 4; }
  else { pitch = per_row <= 6 ? 10 : 8; r = 3; }
}

template <typename G>
BEATCOUNT_UI void DrawBeats(G &g, int top, int beats, int current, bool pulse) {
  int per_row, rows, pitch, r;
  BeatLayout(beats, per_row, rows, pitch, r);
  const int x0 = (64 - per_row * pitch) / 2 + pitch / 2;

  for (int i = 0; i < beats; ++i) {
    const int row = i / per_row;
    const int cx = x0 + (i % per_row) * pitch;
    const int cy = rows == 1 ? top + 8 : top + 4 + row * 10;

    if (i == current) {
      FillCircle(g, cx, cy, pulse ? r + 1 : r);
    } else {
      RingCircle(g, cx, cy, r);
      if (i == 0) {
        if (r >= 5) g.Rect(cx - 1, cy - 1, 3, 3);
        else g.Rect(cx, cy, 1, 1);
      }
    }
  }
}

// Phrase indicator for phrase mixing: one small box per 8 bars, 32 bars in
// all. Finished phrases are filled, the current one blinks, later ones are
// empty. Area: x .. x + 26, y .. y + 6
template <typename G>
BEATCOUNT_UI void DrawPhrases(G &g, int x, int y, int bar, bool started, bool blink_on) {
  const int w = 6, h = 7, gap = 1;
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
template <typename G>
BEATCOUNT_UI void DrawDigit(G &g, int x, int y, int w, int h, int t, int d) {
  static const uint8_t kSeg[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
  const int mid = (h - t) / 2;
  if (d == 1) {
    const int sx = x + (w - t) / 2;
    g.Rect(sx, y, t, h);
    g.Rect(x + 1, y, sx - x - 1, t);
    g.Rect(x, y + h - t, w, t);
    return;
  }
  const uint8_t s = kSeg[d % 10];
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
template <typename G>
BEATCOUNT_UI void DrawCounter(G &g, int top, int bar, int beat, int quarter, int beats) {
  const int beat_digits = beats > 9 ? 2 : 1;
  const int w = beat_digits == 2 ? 7 : 9, h = 19, t = 2, gap = 2, colon = 2;
  const int width = (4 + beat_digits) * w + (1 + beat_digits) * gap + 2 * (gap + colon + gap);
  int x = (64 - width) / 2;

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
      if (beat_digits == 2) {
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

} // namespace beatcount
