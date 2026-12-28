// MIDI Learn pages of the Z menu (Device Configs), part of OC_app_base.cpp.
// Each of the 32 slots is a command: a control and what it moves.
// View: left encoder: slot, right encoder: scrolls, pushed: edit the slot.
// Edit: right encoder: field, left encoder: its value, B: learn.
namespace midilearn {

enum Field : uint8_t {
  F_DEVICE, F_GROUP, F_TARGET, F_SOURCE, F_MODE, F_MIN, F_MAX, F_INVERT, F_PICKUP, F_CHANNEL, F_DELETE, F_COUNT
};
constexpr int ROWS = 4;

static int8_t slot = 0;
static int8_t field = 0;  // index into the shown fields
static int8_t first = 0;  // the field in the first row
// A free slot gets a target when it is opened. Left as it was, it is free again
static bool is_new = false;
static MidiLearn::Map fresh;

static const char device_names[MidiLearn::D_COUNT][11] PROGMEM = {
  "Any", "USB-C", "USB Host 1", "USB Host 2", "TRS-MIDI"
};
static const char mode_names[MidiLearn::M_COUNT][11] PROGMEM = {
  "Knob", "Relative 1", "Relative 2", "Toggle", "Push"
};

// Only what matters for this target and mode
FLASHMEM __attribute__((noinline)) static int fields(uint8_t *ids) {
  if (!MidiLearn::used(slot)) return 0;
  const auto &m = MidiLearn::map(slot);
  const auto kind = MidiLearn::kind(m);
  const bool value = kind == MidiLearn::K_VALUE, trigger = kind == MidiLearn::K_TRIGGER;
  int n = 0;
  for (int f = 0; f < F_COUNT; ++f) {
    if (trigger && f >= F_MODE && f <= F_PICKUP) continue;
    if (f == F_MIN && !value) continue;
    if (f == F_MAX && !value && m.mode != MidiLearn::M_KNOB) continue; // steps per turn
    if (f == F_INVERT && m.mode == MidiLearn::M_TOGGLE) continue;
    if (f == F_PICKUP && (!value || m.mode != MidiLearn::M_KNOB || m.group == MidiLearn::G_PRESETS)) continue;
    ids[n++] = f;
  }
  return n;
}

FLASHMEM __attribute__((noinline)) static void ToggleLearn() {
  if (MidiLearn::learning() >= 0) MidiLearn::StopLearn();
  else MidiLearn::StartLearn(slot);
}

FLASHMEM __attribute__((noinline)) static void TurnView(bool left, int value) {
  uint8_t ids[F_COUNT];
  if (left) {
    slot = constrain(slot + value, 0, MidiLearn::kMaps - 1);
    first = 0;
  } else {
    first = constrain(first + value, 0, max(fields(ids) - ROWS, 0));
  }
}

FLASHMEM __attribute__((noinline)) static void OpenEdit() {
  is_new = !MidiLearn::used(slot);
  if (is_new) {
    MidiLearn::SetTarget(slot, MidiLearn::G_CLOCK, 0);
    fresh = MidiLearn::map(slot);
    first = 0;
  }
  field = first;
}
FLASHMEM __attribute__((noinline)) static void CloseEdit() {
  if (is_new && !memcmp(&fresh, &MidiLearn::map(slot), sizeof(fresh))) MidiLearn::Clear(slot);
  is_new = false;
  first = 0;
}

// Skips groups with nothing to control
FLASHMEM __attribute__((noinline)) static void StepGroup(int dir) {
  uint8_t indices[MidiLearn::kMaxTargets];
  for (int g = MidiLearn::page_group(MidiLearn::map(slot)) + dir; g >= 0 && g < MidiLearn::kPageGroups; g += dir)
    if (MidiLearn::targets(g, indices)) return MidiLearn::SetTarget(slot, g, indices[0]);
}
FLASHMEM __attribute__((noinline)) static void StepTarget(int steps) {
  uint8_t indices[MidiLearn::kMaxTargets];
  const auto &m = MidiLearn::map(slot);
  const int group = MidiLearn::page_group(m), index = MidiLearn::page_index(m);
  const int n = MidiLearn::targets(group, indices);
  if (!n) return;
  int at = 0; // another applet may be loaded by now: from the next one it has
  while (at < n - 1 && indices[at] < index) ++at;
  at = constrain(at + steps, 0, n - 1);
  if (indices[at] != index) MidiLearn::SetTarget(slot, group, indices[at]);
}

FLASHMEM __attribute__((noinline)) static void TurnEdit(bool left, int value) {
  if (MidiLearn::learning() >= 0 || !value) return;
  uint8_t ids[F_COUNT];
  const int n = fields(ids);
  if (!n) return;
  const int dir = value > 0 ? 1 : -1;
  field = constrain(field + (left ? 0 : dir), 0, n - 1);
  if (!left) return;
  auto m = MidiLearn::map(slot);
  int low, high;
  MidiLearn::limits(m, low, high);
  switch (ids[field]) {
    case F_DEVICE: {
      const int device = constrain(MidiLearn::device(m) + dir, 0, MidiLearn::D_COUNT - 1);
      m.flags = m.flags % MidiLearn::F_DEVICE + device * MidiLearn::F_DEVICE;
      break;
    }
    case F_GROUP: StepGroup(dir); return;
    case F_TARGET: StepTarget(value); return;
    case F_SOURCE:
      if (m.number == MidiLearn::NOT_LEARNED) m.number = 0;
      else m.number = constrain(m.number + value, 0, m.flags & MidiLearn::F_NOTE ? 127 : 119);
      break;
    case F_CHANNEL: m.channel = constrain(m.channel + dir, 0, 16); break;
    case F_MODE: {
      int mode = m.mode + dir;
      while (mode >= 0 && mode < MidiLearn::M_COUNT && !MidiLearn::mode_fits(m, mode)) mode += dir;
      if (!MidiLearn::mode_fits(m, mode)) return;
      m.mode = mode;
      break;
    }
    case F_MIN: m.min = constrain(m.min + value, low, high); break;
    case F_MAX: m.max = constrain(m.max + value, low, high); break;
    case F_INVERT: m.flags ^= MidiLearn::F_INVERT; break;
    case F_PICKUP: m.flags ^= MidiLearn::F_PICKUP; break;
    default: return;
  }
  MidiLearn::Change(slot, m);
}

// Right encoder pushed; true = the slot is free now
FLASHMEM __attribute__((noinline)) static bool PushEdit() {
  uint8_t ids[F_COUNT];
  const int n = fields(ids);
  if (MidiLearn::learning() >= 0 || field >= n || ids[field] != F_DELETE) return false;
  MidiLearn::Clear(slot);
  return true;
}

FLASHMEM __attribute__((noinline)) static void Draw(bool edit) {
  const auto &m = MidiLearn::map(slot);
  const bool learn = MidiLearn::learning() >= 0;
  char text[24];
  gfxPrint(1, 1, FL("MIDI Learn"));
  snprintf(text, sizeof(text), FL("%d"), slot + 1);
  gfxPrint(edit ? 67 : 77, 1, text);
  if (!edit) { // the left encoder turns through the slots
    gfxIcon(67, 1, LEFT_ICON);
    gfxIcon(79 + int(strlen(text)) * 6, 1, RIGHT_ICON);
  }

  uint8_t ids[F_COUNT];
  const int n = fields(ids);
  if (!n) { // free, or a preset with another list was loaded while editing
    DrawFrame(nullptr, FL("Z: Back"), FL("R: Edit"));
    gfxPrint(2, 27, FL("(free)"));
    return;
  }
  if (edit) {
    field = constrain(field, 0, n - 1);
    first = constrain(first, max(field - ROWS + 1, 0), field);
    DrawFrame(learn ? FL("B:Cancel") : FL("B:Learn"), learn ? FL("Z: Cancel") : FL("Z: Back"),
              learn ? FL("Move/push") : ids[field] == F_DELETE ? FL("R: Delete") : FL("L: Change"));
  } else {
    DrawFrame(nullptr, FL("Z: Back"), FL("R: Edit"));
  }
  first = constrain(first, 0, max(n - ROWS, 0));

  for (int r = 0; r < ROWS && first + r < n; ++r) {
    const int y = 11 + r * 10;
    const char *label = "";
    text[0] = 0;
    switch (ids[first + r]) {
      case F_DEVICE: label = FL("Device:"); snprintf(text, sizeof(text), FL("%s"), device_names[MidiLearn::device(m)]); break;
      case F_GROUP: label = FL("Group:"); MidiLearn::group_name(MidiLearn::page_group(m), text, sizeof(text)); break;
      case F_TARGET:
        label = FL("Target:");
        MidiLearn::target_name(MidiLearn::page_group(m), MidiLearn::page_index(m), text, sizeof(text));
        break;
      case F_SOURCE: {
        label = FL("Control:");
        if (learn) { snprintf(text, sizeof(text), FL("...")); break; }
        MidiLearn::source(m, text, sizeof(text));
        const int v = MidiLearn::last_value(slot);
        if (v >= 0) snprintf(text + strlen(text), sizeof(text) - strlen(text), FL(" = %d"), v);
        break;
      }
      case F_CHANNEL:
        label = FL("Channel:");
        if (m.channel) snprintf(text, sizeof(text), FL("%d"), m.channel);
        else snprintf(text, sizeof(text), FL("All"));
        break;
      case F_MODE: label = FL("Mode:"); snprintf(text, sizeof(text), FL("%s"), mode_names[m.mode]); break;
      case F_MIN: label = FL("Min:"); MidiLearn::format(m, m.min, text, sizeof(text)); break;
      case F_MAX:
        label = MidiLearn::kind(m) == MidiLearn::K_STEPS ? FL("Steps/turn:") : FL("Max:");
        MidiLearn::format(m, m.max, text, sizeof(text));
        break;
      case F_INVERT: label = FL("Invert:"); snprintf(text, sizeof(text), m.flags & MidiLearn::F_INVERT ? FL("On") : FL("Off")); break;
      case F_PICKUP: label = FL("Pickup:"); snprintf(text, sizeof(text), m.flags & MidiLearn::F_PICKUP ? FL("On") : FL("Off")); break;
      default: label = FL("Delete"); break;
    }
    gfxPrint(2, y + 1, label);
    gfxPrint(123 - int(strlen(text)) * 6, y + 1, text);
    if (edit && first + r == field) graphics.invertRect(0, y, 124, 10);
  }
  if (n > ROWS) DrawScrollbar(first, n - ROWS);
}

} // namespace midilearn
