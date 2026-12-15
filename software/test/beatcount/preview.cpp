// Desktop preview of the BeatCount applet, drawn with the firmware's weegfx
// library and the counter/drawing code of src/applets/BeatCount.h.
//   preview out.ppm          overview: four slots (64x64 each) and the settings page
//   preview --site dir       single images and an animation for the website
// Header, signature row and cursor mimic HemisphereApplet.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "weegfx.h"
#define BEATCOUNT_CORE_ONLY
#include "BeatCount.h"

using namespace beatcount;

struct Painter {
  weegfx::Graphics &g; int ox, oy;
  void Rect(int x, int y, int w, int h) { if (w > 0 && h > 0) g.drawRect(x + ox, y + oy, w, h); }
};

struct Applet {
  int beats, note;
  int bar, beat, quarter; // 1-based
  bool started, pulse;
  int cursor;             // 0 = beats, 1 = note value, 2 = Out A, 3 = Out B, 4 = phrase length,
                          // 5 = count mode, -1 = none
  bool editing;
  int rate = 1;           // page 2: Out A (>0: xN, <0: /N)
  int bars = 4;           //         Out B every n bars
  int phrase_bars = 8;    //         bars per phrase box
  bool phrase = false;    //         count mode
};

static void Print(weegfx::Graphics &g, int x, int y, const char *s) { g.setPrintPos(x, y); g.print(s); }

// cursor under (or, while editing, behind) a value, as gfxEndCursor draws it
static void Cursor(weegfx::Graphics &g, int x, int y, int w, bool editing) {
  if (editing) g.invertRect(x, y, w, 8);
  else { g.drawHLine(x, y + 8, w); g.setPixel(x, y + 7); g.setPixel(x + w - 1, y + 7); }
}

// one applet in a 64x64 frame at (ox, 0)
static void DrawApplet(weegfx::Graphics &g, int ox, const Applet &a) {
  Print(g, ox + 1, 2, "BeatCount");
  for (int x = 0; x <= 62; x += 2) g.setPixel(ox + x, 10);

  char b[4], n[4];
  snprintf(b, sizeof b, "%d", a.beats);
  snprintf(n, sizeof n, "%d", a.note);
  const int bw = (int)strlen(b) * 6, nw = (int)strlen(n) * 6;
  Print(g, ox + 1, 13, b); Print(g, ox + 1 + bw, 13, "/"); Print(g, ox + 7 + bw, 13, n);
  if (a.cursor == 0) Cursor(g, ox + 1, 13, bw, a.editing);
  if (a.cursor == 1) Cursor(g, ox + 7 + bw, 13, nw, a.editing);

  Painter p{g, ox, 0};
  DrawPhrases(p, 36, 13, a.bar - 1, a.phrase_bars, a.started, true);

  if (a.cursor >= 2) {
    // page 2: settings
    char r[5];
    snprintf(r, sizeof r, "%c%d", a.rate > 0 ? 'x' : '/', a.rate > 0 ? a.rate : -a.rate);
    Print(g, ox + 1, 24, "Out A"); Print(g, ox + 43, 24, r);
    if (a.cursor == 2) Cursor(g, ox + 43, 24, (int)strlen(r) * 6, a.editing);
    snprintf(r, sizeof r, "/%d", a.bars);
    Print(g, ox + 1, 34, "Out B"); Print(g, ox + 43, 34, r);
    if (a.cursor == 3) Cursor(g, ox + 43, 34, (int)strlen(r) * 6, a.editing);
    snprintf(r, sizeof r, "%d", a.phrase_bars);
    Print(g, ox + 1, 44, "Phrase"); Print(g, ox + 43, 44, r);
    if (a.cursor == 4) Cursor(g, ox + 43, 44, (int)strlen(r) * 6, a.editing);
    Print(g, ox + 1, 54, "Count"); Print(g, ox + 43, 54, a.phrase ? "Phr" : "End");
    if (a.cursor == 5) Cursor(g, ox + 43, 54, 18, a.editing);
    return;
  }
  DrawBeats(p, 23, a.beats, a.started ? a.beat - 1 : -1, a.pulse);
  DrawCounter(p, 43, a.bar, a.beat, a.quarter, a.beats);
}

// --- image output -----------------------------------------------------------

struct Image {
  int w, h;
  std::vector<uint8_t> px;
  Image(int w_, int h_) : w(w_), h(h_), px(w_ * h_ * 3, 0x2a) {}  // module panel grey
  void Write(const char *path) const {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    fwrite(px.data(), 1, px.size(), f);
    fclose(f);
  }
};

// copy width_px x 64 display pixels of the frame buffer into img at (ox, oy),
// scaled by S with a grid line, plus a B-pixel bezel
static void Blit(Image &img, const uint8_t *frame, int ox, int oy, int width_px, int S, int B, int src_x = 0) {
  for (int sy = 0; sy < 64 * S; ++sy)
    for (int sx = 0; sx < width_px * S; ++sx) {
      const int lx = src_x + sx / S, ly = sy / S;
      const bool on = frame[((ly >> 3) << 7) + lx] & (1 << (ly & 7));
      const bool gapline = (sx % S == S - 1) || (sy % S == S - 1);
      uint8_t *d = &img.px[((oy + B + sy) * img.w + ox + B + sx) * 3];
      if (on && !gapline) { d[0] = 0xE8; d[1] = 0xF4; d[2] = 0xFF; }
      else if (on) { d[0] = 0x70; d[1] = 0x78; d[2] = 0x80; }
      else { d[0] = 0x05; d[1] = 0x06; d[2] = 0x08; }
    }
}

// a row of single slots (64x64 each), one image
static void WriteSlots(weegfx::Graphics &gfx, const char *path, const Applet *a, int n, int S) {
  const int B = 20, cell = 64 * S + 2 * B;
  Image img(n * cell, cell);
  uint8_t frame[weegfx::Graphics::kFrameSize * weegfx::Graphics::kNumScreens];
  for (int i = 0; i < n; ++i) {
    gfx.Begin(frame, weegfx::CLEAR_FRAME_ENABLE);
    DrawApplet(gfx, 0, a[i]);
    gfx.End();
    Blit(img, frame, i * cell, 0, 64, S, B);
  }
  img.Write(path);
}

// Overview image for the repo docs: four slots and the settings page
static void WriteOverview(weegfx::Graphics &gfx, const char *path) {
  const Applet applets[4] = {
    { 4, 4, 12, 3, 1, true, true, 0, false },
    { 7, 8, 3, 5, 3, true, false, 1, true },
    { 12, 8, 27, 8, 2, true, true, -1, false },
    { 13, 16, 1, 1, 1, false, false, -1, false },
  };
  const int S = 4, B = 24;
  const int cell = 64 * S + 2 * B;
  Image img(4 * cell, 2 * cell);
  const Applet settings[2] = {
    { 4, 4, 12, 3, 1, true, false, 4, false, 1, 4, 8, false },
    { 4, 4, 12, 3, 1, true, false, 5, true, 1, 4, 8, true },
  };
  uint8_t frame[weegfx::Graphics::kFrameSize * weegfx::Graphics::kNumScreens];
  for (int c = 0; c < 4; ++c) {
    gfx.Begin(frame, weegfx::CLEAR_FRAME_ENABLE);
    DrawApplet(gfx, 0, applets[c]);
    gfx.End();
    Blit(img, frame, c * cell, 0, 64, S, B);
  }
  // page 2: one browsing (phrase length), one editing the count mode
  for (int m = 0; m < 2; ++m) {
    gfx.Begin(frame, weegfx::CLEAR_FRAME_ENABLE);
    DrawApplet(gfx, 0, settings[m]);
    gfx.End();
    Blit(img, frame, m * cell, cell, 64, S, B);
  }
  img.Write(path);
}

// Images for the website, written into dir:
//   hero/NNN.ppm   one slot counting 4/4 at 120 BPM from bar 7 to bar 9,
//                  one frame per 16th (125 ms)
//   phrases.ppm    bar 25: three phrases done
//   signatures.ppm 7/8, 12/8 and 13/16
//   waiting.ppm    waiting for the first clock (1:1:1)
//   settings.ppm   page 2: outputs, phrase length and count mode
static void WriteSite(weegfx::Graphics &gfx, const std::string &dir) {
  const int S = 6;
  uint8_t frame[weegfx::Graphics::kFrameSize * weegfx::Graphics::kNumScreens];

  // animation from the real counter
  Counter c; c.SetBeats(4); c.SetPulsesPerBeat(PulsesPerBeat(4, 4));
  const int kTicks = 2083;  // 125 ms at 16.67 kHz
  auto Pulse = [&]() { c.Tick(true, false); };
  auto Idle = [&](int n) { for (int i = 0; i < n; ++i) c.Tick(false, false); };
  for (int p = 0; p < 6 * 16; ++p) { Pulse(); Idle(kTicks - 1); }  // up to the end of bar 6
  const int B = 20, cell = 64 * S + 2 * B;
  for (int k = 0; k < 3 * 16; ++k) {
    Pulse(); Idle(400);  // ~25 ms in: the beat flash is still on
    const Applet a = { 4, 4, c.bar + 1, c.beat + 1, c.Quarter() + 1, true, c.pulse > 0, -1, false };
    gfx.Begin(frame, weegfx::CLEAR_FRAME_ENABLE);
    Painter p{gfx, 0, 0};
    DrawApplet(gfx, 0, a);
    // phrase boxes again with the blink state of this frame (250 ms on/off)
    gfx.clearRect(36, 13, 27, 7);
    DrawPhrases(p, 36, 13, c.run, kPhraseBarsDefault, true, !((k / 2) & 1));
    gfx.End();
    Image img(cell, cell);
    Blit(img, frame, 0, 0, 64, S, B);
    char num[16];
    snprintf(num, sizeof num, "/hero/%03d.ppm", k);
    img.Write((dir + num).c_str());
    Idle(kTicks - 401);
  }

  const Applet sig[3] = {
    { 7, 8, 3, 5, 2, true, false, -1, false },
    { 12, 8, 14, 8, 1, true, true, -1, false },
    { 13, 16, 2, 11, 3, true, false, -1, false },
  };
  WriteSlots(gfx, (dir + "/signatures.ppm").c_str(), sig, 3, S);

  // bar 25: three phrases done, the last one starts (its box blinking, here off)
  {
    const Applet a = { 4, 4, 25, 1, 1, true, true, -1, false };
    gfx.Begin(frame, weegfx::CLEAR_FRAME_ENABLE);
    DrawApplet(gfx, 0, a);
    gfx.clearRect(36, 13, 27, 7);
    Painter p{gfx, 0, 0};
    DrawPhrases(p, 36, 13, 24, kPhraseBarsDefault, true, false);
    gfx.End();
    Image img(64 * S + 2 * B, 64 * S + 2 * B);
    Blit(img, frame, 0, 0, 64, S, B);
    img.Write((dir + "/phrases.ppm").c_str());
  }

  const Applet wait = { 4, 4, 1, 1, 1, false, false, -1, false };
  WriteSlots(gfx, (dir + "/waiting.ppm").c_str(), &wait, 1, S);

  const Applet settings = { 4, 4, 12, 3, 1, true, false, 4, false, 1, 4, 8, false };
  WriteSlots(gfx, (dir + "/settings.ppm").c_str(), &settings, 1, S);
}

int main(int argc, char **argv) {
  weegfx::Graphics gfx;
  if (argc > 2 && std::string(argv[1]) == "--site") WriteSite(gfx, argv[2]);
  else WriteOverview(gfx, argv[1]);
  return 0;
}
