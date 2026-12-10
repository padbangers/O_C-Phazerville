// Desktop preview of the BeatCount applet, drawn with the firmware's weegfx
// library and BeatCountCore.h. Top: four single applets (one Quadrants slot
// each, 64x64). Bottom: the applet menu (double press on the slot button).
// Header, signature row, cursor and the menu page mimic HemisphereApplet.
#include <cstdio>
#include <cstring>
#include <vector>
#include "weegfx.h"
#include "BeatCountCore.h"

using namespace beatcount;

struct Painter {
  weegfx::Graphics &g; int ox, oy;
  void Rect(int x, int y, int w, int h) { if (w > 0 && h > 0) g.drawRect(x + ox, y + oy, w, h); }
  void Frame(int x, int y, int w, int h) { g.drawFrame(x + ox, y + oy, w, h); }
  void Pixel(int x, int y) { g.setPixel(x + ox, y + oy); }
};

struct Applet {
  int beats, note;
  int bar, beat, quarter; // 1-based
  bool started, pulse;
  int cursor;             // 0 = beats, 1 = note value, -1 = none
  bool editing;
};

static void Print(weegfx::Graphics &g, int x, int y, const char *s) { g.setPrintPos(x, y); g.print(s); }

// one applet in a 64x64 frame at (ox, 0)
static void DrawApplet(weegfx::Graphics &g, int ox, const Applet &a) {
  Print(g, ox + 1, 2, "BeatCount");
  for (int x = 0; x <= 62; x += 2) g.setPixel(ox + x, 10);

  char b[4], n[4];
  snprintf(b, sizeof b, "%d", a.beats);
  snprintf(n, sizeof n, "%d", a.note);
  const int bw = (int)strlen(b) * 6, nw = (int)strlen(n) * 6;
  Print(g, ox + 1, 13, b); Print(g, ox + 1 + bw, 13, "/"); Print(g, ox + 7 + bw, 13, n);
  if (a.cursor >= 0) {
    const int cx = a.cursor == 0 ? 1 : 7 + bw, cw = a.cursor == 0 ? bw : nw;
    if (a.editing) g.invertRect(ox + cx, 13, cw, 8);
    else { g.drawHLine(ox + cx, 21, cw); g.setPixel(ox + cx, 20); g.setPixel(ox + cx + cw - 1, 20); }
  }

  Painter p{g, ox, 0};
  DrawPhrases(p, 36, 13, a.bar - 1, a.started, true);
  DrawBeats(p, 23, a.beats, a.started ? a.beat - 1 : -1, a.pulse);
  DrawCounter(p, 43, a.bar, a.beat, a.quarter, a.beats);
}

// the applet menu page, as HemisphereApplet::DrawConfigHelp draws it
static void DrawMenu(weegfx::Graphics &g, int selected, bool editing) {
  Print(g, 1, 2, "BeatCount");
  for (int x = 0; x <= 62; x += 2) g.setPixel(x, 10);
  const char *box[8] = { "T 1", "T 2", "C 1", "C 2", "  A", "  B", "x1", "Phr" };
  const char *label[8] = { "Clock", "Reset", "", "", "Beats", "Bar", "Rate", "Count" };
  for (int i = 0; i < 8; ++i) {
    const int x = (i % 2) * 64, y = 14 + (i / 2) * 10;
    Print(g, x, y, box[i]);
    g.invertRect(x, y - 1, 19, 9);
    Print(g, x + 20, y, label[i]);
  }
  if (selected >= 0) {
    const int x = 64 * (selected % 2), y = 13 + 10 * (selected / 2);
    if (editing) { g.invertRect(x, y, 19, 9); g.drawFrame(x, y, 19, 9); }
    else {
      // blinking left arrow next to the box
      static const uint8_t kLeft[8] = { 0x00, 0x18, 0x3c, 0x7e, 0x18, 0x18, 0x18, 0x00 };
      g.drawBitmap8(x + 18 + 1, y + 1, 8, kLeft);
    }
  }
}

int main(int argc, char **argv) {
  const Applet applets[4] = {
    { 4, 4, 12, 3, 1, true, true, 0, false },
    { 7, 8, 3, 5, 3, true, false, 1, true },
    { 12, 8, 27, 8, 2, true, true, -1, false },
    { 13, 16, 1, 1, 1, false, false, -1, false },
  };

  const int S = 4, B = 24;
  const int cell_w = 64 * S + 2 * B, cell_h = 64 * S + 2 * B;
  const int W = 4 * cell_w, H = cell_h + (64 * S + 2 * B);
  std::vector<uint8_t> img(W * H * 3, 0x2a);
  weegfx::Graphics gfx;
  gfx.Init();
  uint8_t frame[weegfx::Graphics::kFrameSize];

  auto Blit = [&](int ox, int oy, int width_px) {
    for (int sy = 0; sy < 64 * S; ++sy)
      for (int sx = 0; sx < width_px * S; ++sx) {
        int lx = sx / S, ly = sy / S;
        bool on = frame[((ly >> 3) << 7) + lx] & (1 << (ly & 7));
        bool gapline = (sx % S == S - 1) || (sy % S == S - 1);
        uint8_t *d = &img[((oy + B + sy) * W + ox + B + sx) * 3];
        if (on && !gapline) { d[0] = 0xE8; d[1] = 0xF4; d[2] = 0xFF; }
        else if (on) { d[0] = 0x70; d[1] = 0x78; d[2] = 0x80; }
        else { d[0] = 0x05; d[1] = 0x06; d[2] = 0x08; }
      }
  };

  for (int c = 0; c < 4; ++c) {
    gfx.Begin(frame, true);
    DrawApplet(gfx, 0, applets[c]);
    gfx.End();
    Blit(c * cell_w, 0, 64);
  }
  // menu pages: one browsing, one editing the beat clock ratio
  gfx.Begin(frame, true);
  DrawMenu(gfx, 6, false);
  gfx.End();
  Blit(0, cell_h, 128);
  gfx.Begin(frame, true);
  DrawMenu(gfx, 7, true);
  gfx.End();
  Blit(2 * cell_w, cell_h, 128);

  FILE *f = fopen(argv[1], "wb");
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  fwrite(img.data(), 1, img.size(), f);
  fclose(f);
  return 0;
}
