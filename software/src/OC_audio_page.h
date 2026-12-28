// Audio Switcher page of the Z menu, part of OC_app_base.cpp: opened from the
// Audio Rack by pushing an encoder on a stage. Like the Applet Switcher: the left
// encoder picks the category, the right one the applet. Y tells what it does.
// B loads it into that stage, and asks first; on the applet already in there it
// goes straight to its settings. Pushing an encoder does the same as B.
namespace audio {

constexpr int ROWS = 4;

static int8_t stage = 0;  // L1 R1 L2 R2 ... = 0 1 2 3 ...
static bool stereo = false;
static bool show_info = false;
static int8_t category = 0; // 0 = All, then the bits of HS::AudioCategory
static int8_t cursor = 0;   // line of HS::audio_applet_about, sorted by name
static int8_t picked = 0;   // the last one scrolled to: comes back with its category
static int8_t loaded = 0;   // in the stage now

// The applet's index in the list for this stage (mono or stereo), -1 = not there
FLASHMEM __attribute__((noinline)) static int index_of(const AppBase *app, int line) {
  const char *name;
  for (int i = 0; (name = app->audio_applet_name(stereo, i)); ++i)
    if (HS::same_name(HS::audio_applet_about[line].name, name)) return i;
  return -1;
}
static bool shown(const AppBase *app, int line) {
  if (category && !((HS::audio_applet_about[line].categories >> (category - 1)) & 1)) return false;
  return index_of(app, line) >= 0;
}
// The next one shown from a line on, or -1
FLASHMEM __attribute__((noinline)) static int find(const AppBase *app, int line, int dir) {
  for (; line >= 0 && line < HS::AUDIO_ABOUT_COUNT; line += dir)
    if (shown(app, line)) return line;
  return -1;
}

FLASHMEM __attribute__((noinline)) static void Open(const AppBase *app, int s) {
  stage = s;
  category = 0;
  show_info = confirm = false;
  const int index = app->audio_applet_in_stage(stage, stereo);
  cursor = 0;
  for (int i = 0; i < HS::AUDIO_ABOUT_COUNT; ++i)
    if (index_of(app, i) == index) cursor = i;
  picked = loaded = cursor;
}
// A preset may be loaded meanwhile: starts again if the stage is another one now
FLASHMEM __attribute__((noinline)) static bool Refresh(const AppBase *app) {
  bool st = false;
  const int index = app->audio_applet_in_stage(stage, st);
  if (st == stereo && index == index_of(app, loaded)) return false;
  Open(app, stage);
  return true;
}
FLASHMEM __attribute__((noinline)) static void Scroll(const AppBase *app, int steps) {
  const int dir = steps > 0 ? 1 : -1;
  for (int i = abs(steps); i > 0; --i) {
    const int to = find(app, cursor + dir, dir);
    if (to < 0) break;
    cursor = to;
  }
  picked = cursor;
}
// Skips categories with nothing to show. On the picked applet, or else the first.
FLASHMEM __attribute__((noinline)) static void TurnCategory(const AppBase *app, int dir) {
  const int old = category;
  for (category += dir; category >= 0 && category <= HS::AUDIO_CATEGORY_COUNT; category += dir) {
    const int first = find(app, 0, 1);
    if (first < 0) continue;
    cursor = shown(app, picked) ? picked : first;
    return;
  }
  category = old;
}

// The stage as the Copy page names it: L2, R2, St2
FLASHMEM __attribute__((noinline)) static void stage_name(char (&text)[4]) {
  snprintf(text, sizeof(text), stereo ? FL("St%d") : (stage & 1) ? FL("R%d") : FL("L%d"), (stage / 2 + 1) % 10);
}
static const char *label(int line) {
  return line ? HS::audio_applet_about[line].name : FL("(none)");
}

// B, or pushing an encoder. True: done, the page closes
FLASHMEM __attribute__((noinline)) static bool Select() {
  if (cursor != loaded) confirm = true;
  return cursor == loaded && loaded; // there is nothing to set without an applet
}
FLASHMEM __attribute__((noinline)) static void Load(AppBase *app) {
  app->SetAudioStage(stage, index_of(app, cursor));
}

FLASHMEM __attribute__((noinline)) static void DrawPage(const AppBase *app) {
  Refresh(app);
  char at[4], line[22];
  stage_name(at);
  if (confirm) {
    snprintf(line, sizeof(line), FL("Load into %s?"), at);
    gfxPrint(1, 1, line);
    DrawFrame(FL("B:Yes"), FL("Z: Cancel"), show_info ? label(cursor) : nullptr);
  } else {
    // L1: < Category >, or in the info L1: Applet
    const char *title = show_info ? label(cursor) : HS::audio_category_names[category];
    snprintf(line, sizeof(line), FL("%s:"), at);
    gfxPrint(1, 1, line);
    int x = 1 + strlen(line) * 6;
    if (!show_info) {
      gfxIcon(x + 1, 1, LEFT_ICON);
      x += 10;
      gfxIcon(x + strlen(title) * 6 + 2, 1, RIGHT_ICON);
    } else {
      x += 6;
    }
    gfxPrint(x, 1, title);
    DrawFrame(cursor != loaded ? FL("B:Load") : loaded ? FL("B:Edit") : nullptr, FL("Z: Back"),
              show_info ? nullptr : FL("Y: Info"));
  }
  if (show_info) {
    const char *text = HS::audio_applet_about[cursor].text;
    for (int r = 0, from = 0; r < HS::ABOUT_LINES; ++r) {
      const int end = HS::about_line_end(text, from);
      memcpy(line, text + from, end - from);
      line[end - from] = 0;
      gfxPrint(1, 12 + r * 10, line);
      if (!text[end]) break;
      from = end + 1;
    }
    return;
  }

  int count = 0, before = 0;
  for (int i = find(app, 0, 1); i >= 0; i = find(app, i + 1, 1)) {
    if (i < cursor) ++before;
    ++count;
  }
  const int first = count > ROWS ? constrain(before - 1, 0, count - ROWS) : 0;
  const int row = before - first;
  int i = cursor;
  for (int back = row; back > 0; --back) i = find(app, i - 1, -1);
  for (int r = 0; r < ROWS && i >= 0; ++r, i = find(app, i + 1, 1))
    gfxPrint(5, 12 + r * 10, label(i));
  graphics.invertRect(0, 11 + row * 10, 124, 10);
  if (count > ROWS) DrawScrollbar(first, count - ROWS);
}

} // namespace audio
