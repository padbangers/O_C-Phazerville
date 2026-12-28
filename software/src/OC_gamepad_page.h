// Game Controller page of the Z menu (Device Configs), part of OC_app_base.cpp.
// Edits the 32 global controller maps, the "Joystick" sources of the input
// mappings. They are saved with the next preset, like the MIDI Maps.
//
// Right encoder: map, left encoder: what it does, B: learn the input.
namespace gamepad {

static int8_t cursor = 0;
static bool learning = false;
static int16_t rest_axis[16];   // positions when learning began
static uint32_t rest_buttons = 0;

static const char functions[][5] PROGMEM = { "None", "CV", "Gate", "Trig" };

static int first() { return constrain(cursor - 1, 0, HS::GAMEPAD_MAP_MAX - 4); }

FLASHMEM __attribute__((noinline)) static void Turn(bool left, int value) {
  if (learning) return;
  if (!left) {
    cursor = constrain(cursor + value, 0, HS::GAMEPAD_MAP_MAX - 1);
    return;
  }
  auto &m = HS::frame.GamepadState.mapping[cursor];
  const int old = m.function >= GP_LEARN ? int(GP_NOOP) : int(m.function);
  m.function = constrain(old + (value > 0 ? 1 : -1), int(GP_NOOP), int(GP_TRIG));
  m.output = 0;
}

FLASHMEM __attribute__((noinline)) static void ToggleLearn() {
  const auto &gs = HS::frame.GamepadState;
  learning = !learning;
  if (!learning) return;
  for (int i = 0; i < 16; ++i) rest_axis[i] = gs.axis[i];
  rest_buttons = gs.button_mask;
}

// Takes a button that goes down, or an axis moved by a third of its way; the
// jitter of a stick at rest is not enough. A trigger that is both a button and
// an axis is taken as the axis if that moves first.
FLASHMEM __attribute__((noinline)) static void PollLearn() {
  if (!learning) return;
  auto &gs = HS::frame.GamepadState;
  const int buttons = gs.gamepad->button_count;
  int found = -1;
  for (int i = 0; i < min(gs.gamepad->axis_count, 16) && found < 0; ++i)
    if (abs(gs.axis[i] - rest_axis[i]) > HEMISPHERE_MAX_CV / 3) found = buttons + i;
  for (int i = 0; i < min(buttons, 32) && found < 0; ++i)
    if (((gs.button_mask & ~rest_buttons) >> i) & 1) found = i;
  rest_buttons &= gs.button_mask; // let go meanwhile: counts when pressed again
  if (found < 0) return;

  auto &m = gs.mapping[cursor];
  const bool axis = found >= buttons;
  if (axis) m.function = GP_CV;
  else if (m.function != GP_TRIG) m.function = GP_GATE; // keeps Trig
  m.gamepad_input = found;
  m.output = 0;
  learning = false;
}

FLASHMEM __attribute__((noinline)) static const char *Hint() {
  if (learning) return FL("Move/push");
  const auto &gs = HS::frame.GamepadState;
  return gs.connected ? gs.gamepad->type_name : FL("Not connected");
}

FLASHMEM __attribute__((noinline)) static void DrawMaps() {
  const auto &gs = HS::frame.GamepadState;
  char line[24];
  for (int r = 0; r < 4; ++r) {
    const int i = first() + r, y = 11 + r * 10;
    const auto &m = gs.mapping[i];
    snprintf(line, sizeof(line), FL("J%d"), i + 1);
    gfxPrint(1, y + 1, line);
    if (i != cursor) graphics.invertRect(0, y, 20, 10);
    if (i == cursor && learning) {
      gfxPrint(33, y + 1, FL("Learn..."));
      continue;
    }
    gfxPrint(33, y + 1, functions[m.function > GP_TRIG ? 0 : m.function]);
    if (i == cursor) { // the left encoder changes it
      gfxIcon(23, y + 1, LEFT_ICON);
      gfxIcon(58, y + 1, RIGHT_ICON);
    }
    if (m.function == GP_NOOP) continue;
    gfxPrint(69, y + 1, gs.input_name(m.gamepad_input));
    // its value: from the middle for CV, full for an open gate
    const int w = constrain(m.output * 10 / HEMISPHERE_MAX_CV, -10, 10);
    graphics.drawVLine(112, y + 2, 6);
    if (w > 0) graphics.drawRect(113, y + 3, w, 4);
    if (w < 0) graphics.drawRect(112 + w, y + 3, -w, 4);
  }
}

} // namespace gamepad
