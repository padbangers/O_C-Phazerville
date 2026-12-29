// Applet Switcher page of the Z menu, part of OC_app_base.cpp.
// The left encoder picks the category, the right one the applet, sorted by name.
// Pushing the right one opens the slots A B X Y at the right, where it picks one;
// pushed again, it is back in the list. Y opens the info pages about the applet.
// B loads, and asks first.
namespace applets {

constexpr int SLOTS = 4;
constexpr int ROWS = 4;

static int16_t cursor = 0; // applet index
static int8_t slot = 0;
static bool show_info = false;
static bool pick_slot = false; // the slots are open

// The filter, turned with the left encoder: 0 = All, then the bits of
// HS::AppletCategory
static int8_t category = 0;
static int16_t picked = 0; // the last applet scrolled to: comes back with its category

// All in the category but those hidden in Show / Hide Applets, unless they are in use
FLASHMEM __attribute__((noinline)) static bool shown(const AppBase *app, int index) {
  if (category && !((HS::get_applet_categories(index) >> (category - 1)) & 1)) return false;
  if (!HS::applet_is_hidden(index) || index == cursor) return true;
  for (int s = 0; s < SLOTS; ++s)
    if (index == app->applet_in_slot(s)) return true;
  return false;
}
// The next one shown from a position of the sorted list on, or -1
FLASHMEM __attribute__((noinline)) static int find(const AppBase *app, int position, int dir) {
  for (int i = position; i >= 0 && i < HS::get_applet_count(); i += dir)
    if (shown(app, HS::get_applet_by_name(i))) return i;
  return -1;
}
FLASHMEM __attribute__((noinline)) static int cursor_position() {
  int i = HS::get_applet_count() - 1;
  while (i > 0 && HS::get_applet_by_name(i) != cursor) --i;
  return i;
}

FLASHMEM __attribute__((noinline)) static void Scroll(const AppBase *app, int steps) {
  const int dir = steps > 0 ? 1 : -1;
  int at = cursor_position();
  for (int i = abs(steps); i > 0; --i) {
    const int to = find(app, at + dir, dir);
    if (to < 0) break;
    at = to;
  }
  cursor = picked = HS::get_applet_by_name(at);
}
// Skips categories with nothing to show. On the picked applet, or else the first.
FLASHMEM __attribute__((noinline)) static void TurnCategory(const AppBase *app, int dir) {
  const int old = category;
  for (category += dir; category >= 0 && category <= HS::get_category_count(); category += dir) {
    const int first = find(app, 0, 1);
    if (first < 0) continue;
    cursor = picked;
    if (!shown(app, cursor)) cursor = HS::get_applet_by_name(first);
    return;
  }
  category = old;
}
static void TurnSlot(int steps) { slot = constrain(slot + steps, 0, SLOTS - 1); }

FLASHMEM __attribute__((noinline)) static void Open(const AppBase *app, int s) {
  slot = constrain(s, 0, SLOTS - 1);
  cursor = picked = app->applet_in_slot(slot);
  category = 0;
  show_info = pick_slot = false;
  confirm = false;
}

FLASHMEM __attribute__((noinline)) static void DrawPage(const AppBase *app) {
  if (show_info) return info::Draw();
  if (confirm) {
    char title[13];
    snprintf(title, sizeof(title), FL("Load into %c?"), FL("ABXY")[slot]);
    gfxPrint(1, 1, title);
    DrawFrame(FL("B:Yes"), FL("Z: Cancel"));
  } else {
    DrawModeHeader(HS::get_category_name(category));
    DrawFrame(FL("B:Load"), direct && !pick_slot ? FL("Z: Exit") : FL("Z: Back"),
              pick_slot ? FL("R: List") : FL("R:Slot Y:Info"));
  }

  int count = 0, before = 0;
  const int at = cursor_position();
  for (int i = find(app, 0, 1); i >= 0; i = find(app, i + 1, 1)) {
    if (i < at) ++before;
    ++count;
  }
  const int first = count > ROWS ? constrain(before - 1, 0, count - ROWS) : 0;
  const int row = before - first; // of the selected applet
  int i = at;
  for (int back = row; back > 0; --back) i = find(app, i - 1, -1);

  for (int r = 0; r < ROWS && i >= 0; ++r, i = find(app, i + 1, 1))
    gfxPrint(5, 12 + r * 10, HS::get_applet_name(HS::get_applet_by_name(i)));
  // White is what the right encoder turns: with the slots open the applet
  // only keeps a frame
  if (!pick_slot) {
    graphics.invertRect(0, 11 + row * 10, 124, 10);
  } else {
    graphics.drawFrame(0, 11 + row * 10, 108, 10);
    static_assert(ROWS == SLOTS, "every slot has its row");
    char text[2] = "";
    for (int s = 0; s < SLOTS; ++s) {
      text[0] = FL("ABXY")[s];
      gfxPrint(114, 12 + s * 10, text);
      if (s == slot) graphics.invertRect(110, 11 + s * 10, 14, 10);
    }
  }
  if (count > ROWS) DrawScrollbar(first, count - ROWS);
}

} // namespace applets
