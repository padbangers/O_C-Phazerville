// Info pages about one applet in the Z menu, part of OC_app_base.cpp: opened
// with Y from the Applet Switcher and from the applet presets.
// Pushing it again turns the page: what it does, how it looks, its jacks.
namespace info {

enum Page : uint8_t { ABOUT, SCREEN, JACKS, PAGE_COUNT };

static uint8_t page = ABOUT;
static int16_t applet = 0;  // index
static int8_t position = 0; // 0-3 = A B X Y, where it would be loaded
static int8_t library = -1; // the preset slot it comes from, -1 = none
static const uint8_t *screen = nullptr;
static DMAMEM char about[4][22];
static DMAMEM char jacks[8][22];

FLASHMEM __attribute__((noinline)) static void Open(AppBase *app, int index, int pos, int slot) {
  page = ABOUT;
  applet = index;
  position = pos;
  library = slot;
  HS::get_applet_about(index, about);
  screen = app->RenderAppletPreview(index, pos, slot, jacks);
  // e.g. an applet that must not run twice: without its settings
  if (!screen && !HS::get_applet_help(index, pos, jacks)) memset(jacks, 0, sizeof(jacks));
}
static void Turn() { page = (page + 1) % PAGE_COUNT; }

// Triggers, CVs and outputs of both channels, below them the extra lines in turn
FLASHMEM __attribute__((noinline)) static void DrawJacks() {
  for (int r = 0; r < 3; ++r) {
    const int y = 11 + r * 10;
    gfxPrint(2, y + 1, r == 0 ? FL("Trig") : r == 1 ? FL("CV") : FL("Out"));
    graphics.invertRect(0, y, 28, 10);
    gfxPrint(34, y + 1, jacks[r * 2]);
    gfxPrint(82, y + 1, jacks[r * 2 + 1]);
  }
  const bool second = jacks[7][0] && (!jacks[6][0] || (millis() / 2000) % 2);
  gfxPrint(2, 42, jacks[second ? 7 : 6]);
}

// The applet as it looks on its half of the screen, the rest beside it
FLASHMEM __attribute__((noinline)) static void DrawScreen(const char *b, const char *z, const char *into) {
  char line[12];
  for (int p = 0; p < 8; ++p) graphics.drawBitmap8(0, p * 8, 64, screen + p * 128);
  graphics.drawVLinePattern(65, 0, 64, 0x55);
  print_right(1, b);
  graphics.drawHLine(67, 9, 61);
  if (library >= 0) {
    snprintf(line, sizeof(line), FL("Slot %c"), Strings::capital_letters[library][0]);
    gfxPrint(69, 13, line);
  }
  gfxPrint(69, library >= 0 ? 23 : 13, into);
  if (!confirm) gfxPrint(69, 41, FL("Y: I/O"));
  graphics.drawHLine(67, 52, 61);
  gfxPrint(69, 55, z);
}

FLASHMEM __attribute__((noinline)) static void Draw() {
  const char *b = confirm ? FL("B:Yes") : FL("B:Load");
  const char *z = confirm ? FL("Z: Cancel") : FL("Z: Back");
  char into[8];
  snprintf(into, sizeof(into), FL("into %c"), FL("ABXY")[position & 3]);
  if (page == SCREEN && screen) return DrawScreen(b, z, into);

  gfxPrint(1, 1, HS::get_applet_name(applet));
  const char *next = page == ABOUT ? FL("Y: Preview") : page == SCREEN ? FL("Y: I/O") : FL("Y: Info");
  DrawFrame(b, z, confirm ? into : next);
  if (page == JACKS) {
    DrawJacks();
  } else if (page == SCREEN) {
    gfxPrint(2, 27, FL("No preview here"));
  } else {
    for (int r = 0; r < 4; ++r) gfxPrint(1, 12 + r * 10, about[r]);
  }
}

} // namespace info
