#include <Arduino.h>
#include "OC_midi_learn.h"

#ifdef ENABLE_MIDI_LEARN
#include "OC_apps.h"
#include "OC_app_switcher.h"
#include "OC_scales.h"
#include "AppletParams.h"
#include "OC_strings.h"
#include "HSClockManager.h"
#include "HSIOFrame.h"
#include "PhzConfig.h"
#include "OC_backup.h" // FL()

namespace OC {
namespace MidiLearn {

using PhzConfig::myfs;

static const char * const FILENAME = "MIDILRN.CFG"; // goes into the backup
static const char * const TEMPNAME = "MIDILRN.TMP";
static const char SIGNATURE[4] = { 'P', 'Z', 'M', '2' };

constexpr int kAudioParams = 1 + AppletParams::MAX_PARAMS; // the first one is Dry/Wet
constexpr int kOutputs = 8;
enum ClockTarget : uint8_t { C_TEMPO, C_SWING, C_START_STOP, C_RESET, C_MULT, C_COUNT = C_MULT + 8 };
enum PresetTarget : uint8_t { P_NEXT, P_PREV, P_SLOT, P_LOAD_A, P_COUNT = P_LOAD_A + AppBase::kPresetSlots };
static const uint8_t group_sizes[G_COUNT] = {
  C_COUNT, P_COUNT, 24, 24, 24, 24, HS::QUANT_CHANNEL_COUNT * 2, kOutputs * 2, kAudioStages * 2 * kAudioParams
};
static_assert(kAudioStages * 2 * kAudioParams <= 255, "the index of a target is 8 bits");
static_assert(P_COUNT <= kMaxTargets && kAudioParams <= kMaxTargets, "kMaxTargets is too small");

static DMAMEM Map maps[kMaps];
static DMAMEM int16_t last[kMaps];    // last value received, -1 = none
static DMAMEM int16_t applied[kMaps]; // the value the control has set
static uint32_t caught = 0;           // pickup: the control has reached the value
static int8_t learn = -1;
static bool changed = false;

const Map &map(int i) { return maps[i]; }
bool used(int i) { return maps[i].group < G_COUNT; }
int last_value(int i) { return last[i]; }
int learning() { return learn; }

FLASHMEM __attribute__((noinline)) Kind kind(const Map &m) {
  switch (m.group) {
    case G_CLOCK: return m.index == C_START_STOP || m.index == C_RESET ? K_TRIGGER : K_VALUE;
    case G_PRESETS: return m.index == P_SLOT ? K_VALUE : K_TRIGGER;
    case G_QUANT: case G_OUTPUTS: return K_VALUE;
    default: return K_STEPS;
  }
}
FLASHMEM __attribute__((noinline)) bool mode_fits(const Map &m, int mode) {
  if (mode < 0 || mode >= M_COUNT) return false;
  switch (kind(m)) {
    case K_VALUE: return true;
    case K_STEPS: return mode != M_TOGGLE;
    default: return mode == M_PUSH;
  }
}
// What min and max can be
FLASHMEM __attribute__((noinline)) void limits(const Map &m, int &low, int &high) {
  low = 0; high = 127;
  if (kind(m) == K_STEPS) { low = 1; return; }
  if (m.group == G_CLOCK) {
    if (m.index == C_TEMPO) { low = 10; high = 300; }
    else if (m.index == C_SWING) high = 99;
    else { low = HS::CLOCK_MIN_MULTIPLE; high = HS::CLOCK_MAX_MULTIPLE; }
  } else if (m.group == G_PRESETS) {
    high = AppBase::kPresetSlots - 1;
  } else if (m.group == G_QUANT) {
    high = m.index & 1 ? Scales::NUM_SCALES - 1 : 11;
  } else if (m.group == G_OUTPUTS) {
    if (m.index < kOutputs) low = -127;
    else high = 100;
  }
}
// Range and mode that make sense for a new target
FLASHMEM __attribute__((noinline)) static void defaults(Map &m) {
  int low, high;
  limits(m, low, high);
  m.min = low; m.max = high;
  if (m.group == G_CLOCK && m.index == C_TEMPO) { m.min = 60; m.max = 180; }
  if (m.group == G_CLOCK && m.index >= C_MULT) { m.min = 1; m.max = 8; }
  if (m.group == G_OUTPUTS && m.index < kOutputs) { m.min = 0; m.max = 60; } // 100%
  if (kind(m) == K_STEPS) { m.min = 0; m.max = 32; }
}

// --- Parameters of the applets ---
// As the applet that is loaded there names them; nullptr = unknown
FLASHMEM __attribute__((noinline)) static const char *names_of(int group, int index) {
  const AppBase *app = app_switcher.current_app();
  if (!app) return nullptr;
  return app->parameter_names(group == G_AUDIO ? 4 + index / kAudioParams : group - G_APPLET_A);
}
static bool is_dry_wet(const char *name) {
  constexpr int length = sizeof(AppletParams::DRY_WET) - 1;
  return name && AppletParams::length(name) == length && !memcmp(name, AppletParams::DRY_WET, length);
}
// Where the cursor of the applet has to be; -1 = the applet has no such parameter
FLASHMEM __attribute__((noinline)) static int position_of(int group, int index) {
  const char *names = names_of(group, index);
  if (group == G_AUDIO) {
    index %= kAudioParams;
    if (!index) {
      for (int n = 0; names && n < AppletParams::MAX_PARAMS; ++n)
        if (is_dry_wet(AppletParams::param(names, n))) return n;
      return -1;
    }
    --index;
  }
  return !names || AppletParams::param(names, index) ? index : -1;
}
// Is it worth offering now?
FLASHMEM __attribute__((noinline)) static bool exists(int group, int index) {
  if (group != G_AUDIO && (group < G_APPLET_A || group > G_APPLET_Y)) return true;
  const char *names = names_of(group, index);
  if (!names) return true;
  const int n = position_of(group, index);
  if (n < 0) return false;
  return group != G_AUDIO || !(index % kAudioParams) || !is_dry_wet(AppletParams::param(names, n));
}
// "A Attack", "L1 Dry/Wet"; not full: "Attack", "Dry/Wet"
FLASHMEM __attribute__((noinline)) static void parameter_name(const Map &m, char *text, size_t size, bool full) {
  int n = m.index;
  text[0] = 0;
  if (m.group == G_AUDIO) {
    const int stage = n / kAudioParams;
    if (full) snprintf(text, size, FL("%c%d "), stage & 1 ? 'R' : 'L', stage / 2 + 1);
    n = n % kAudioParams - 1;
  } else if (full) {
    snprintf(text, size, FL("%c "), FL("ABXY")[m.group - G_APPLET_A]);
  }
  const size_t used = strlen(text);
  text += used;
  size -= used;
  if (n < 0) {
    snprintf(text, size, FL("%s"), AppletParams::DRY_WET);
    return;
  }
  const char *names = names_of(m.group, m.index);
  const char *name = names ? AppletParams::param(names, n) : nullptr;
  if (name) snprintf(text, size, FL("%.*s"), AppletParams::length(name), name);
  else snprintf(text, size, FL("Param %d"), n + 1);
}

FLASHMEM __attribute__((noinline)) static void print_name(const Map &m, char *text, size_t size, bool full) {
  const int i = m.index;
  switch (m.group) {
    case G_CLOCK:
      if (i >= C_MULT) snprintf(text, size, FL("Clock Mult %d"), i - C_MULT + 1);
      else snprintf(text, size, FL("%s"), i == C_TEMPO ? FL("Tempo") : i == C_SWING ? FL("Swing")
                                    : i == C_RESET ? FL("Clock Reset") : FL("Start / Stop"));
      break;
    case G_PRESETS:
      if (i >= P_LOAD_A) snprintf(text, size, FL("Load %s"), Strings::capital_letters[i - P_LOAD_A]);
      else snprintf(text, size, FL("%s"), i == P_NEXT ? FL("Next Preset") : i == P_PREV ? FL("Prev Preset") : FL("Preset A-..."));
      break;
    case G_APPLET_A: case G_APPLET_B: case G_APPLET_X: case G_APPLET_Y: case G_AUDIO:
      parameter_name(m, text, size, full);
      break;
    case G_QUANT:
      snprintf(text, size, i & 1 ? FL("Q%d Scale") : FL("Q%d Root"), i / 2 + 1);
      break;
    case G_OUTPUTS:
      snprintf(text, size, FL("%s %c"), i < kOutputs ? FL("Level") : FL("Slew"), 'A' + i % kOutputs);
      break;
    default:
      snprintf(text, size, FL("(free)"));
      break;
  }
}
FLASHMEM __attribute__((noinline)) void name(const Map &m, char *text, size_t size) { print_name(m, text, size, true); }

FLASHMEM __attribute__((noinline)) void source(const Map &m, char *text, size_t size) {
  if (m.number == NOT_LEARNED) snprintf(text, size, FL("--"));
  else snprintf(text, size, m.flags & F_NOTE ? FL("N%d") : FL("CC%d"), m.number);
}
FLASHMEM __attribute__((noinline)) void format(const Map &m, int value, char *text, size_t size) {
  if (m.group == G_PRESETS) snprintf(text, size, FL("%s"), Strings::capital_letters[value]);
  else if (m.group == G_QUANT) snprintf(text, size, FL("%s"), m.index & 1 ? scale_names_short[value] : Strings::note_names_unpadded[value]);
  else if (m.group == G_OUTPUTS && m.index < kOutputs) snprintf(text, size, FL("%d%%"), value * 100 / 60);
  else if (m.group == G_CLOCK && m.index >= C_MULT && value < 0) snprintf(text, size, FL("/%d"), 1 - value);
  else snprintf(text, size, FL("%d"), value);
}

// --- Editing ---
FLASHMEM __attribute__((noinline)) static void forget(int i) { // where the control stands
  last[i] = -1;
  applied[i] = INT16_MIN;
  caught &= ~(1u << i);
}
static constexpr Map FREE = { G_NONE, 0, NOT_LEARNED, 0, M_KNOB, 0, 0, 0 };

FLASHMEM __attribute__((noinline)) static bool valid(const Map &m) {
  if (m.group >= G_COUNT || m.index >= group_sizes[m.group]) return false;
  if (m.number > 127 && m.number != NOT_LEARNED) return false;
  if (m.channel > 16 || device(m) >= D_COUNT || !mode_fits(m, m.mode)) return false;
  int low, high;
  limits(m, low, high);
  if (kind(m) != K_STEPS && (m.min < low || m.min > high)) return false;
  return m.max >= low && m.max <= high;
}
// A knob, unless a key or a trigger wants pushes
FLASHMEM __attribute__((noinline)) static void set_default_mode(Map &m) {
  m.mode = M_KNOB;
  if ((m.flags & F_NOTE) || kind(m) == K_TRIGGER) m.mode = mode_fits(m, M_TOGGLE) ? M_TOGGLE : M_PUSH;
}

// --- What the page shows ---
// Page groups and their indices, which start at 0 in each audio stage
FLASHMEM __attribute__((noinline)) static Map target(int page_group, int index) {
  Map m = FREE;
  m.group = min(page_group, int(G_AUDIO));
  m.index = index + (page_group - m.group) * kAudioParams;
  return m;
}
FLASHMEM __attribute__((noinline)) void group_name(int g, char *text, size_t size) {
  if (g >= G_AUDIO) snprintf(text, size, FL("Audio %c%d"), (g - G_AUDIO) & 1 ? 'R' : 'L', (g - G_AUDIO) / 2 + 1);
  else if (g >= G_APPLET_A && g <= G_APPLET_Y) snprintf(text, size, FL("Applet %c"), FL("ABXY")[g - G_APPLET_A]);
  else snprintf(text, size, FL("%s"), g == G_CLOCK ? FL("Clock") : g == G_PRESETS ? FL("Presets")
                                    : g == G_QUANT ? FL("Quantizer") : FL("Outputs"));
}
FLASHMEM __attribute__((noinline)) int targets(int page_group, uint8_t *indices) {
  const int size = page_group >= G_AUDIO ? kAudioParams : group_sizes[page_group];
  int n = 0;
  for (int i = 0; i < size; ++i) {
    const Map m = target(page_group, i);
    if (exists(m.group, m.index)) indices[n++] = i;
  }
  return n;
}
FLASHMEM __attribute__((noinline)) void target_name(int page_group, int index, char *text, size_t size) {
  print_name(target(page_group, index), text, size, false);
}
FLASHMEM __attribute__((noinline)) int page_group(const Map &m) {
  return m.group == G_AUDIO ? G_AUDIO + m.index / kAudioParams : m.group;
}
FLASHMEM __attribute__((noinline)) int page_index(const Map &m) {
  return m.group == G_AUDIO ? m.index % kAudioParams : m.index;
}

// --- Editing ---
FLASHMEM __attribute__((noinline)) void Change(int i, const Map &m) {
  if (!valid(m)) return;
  maps[i] = m;
  forget(i);
  changed = true;
}
FLASHMEM __attribute__((noinline)) void Clear(int i) {
  maps[i] = FREE;
  forget(i);
  changed = true;
}
FLASHMEM __attribute__((noinline)) void SetTarget(int i, int page_group, int index) {
  const Map t = target(page_group, index), old = maps[i];
  Map m = used(i) ? old : FREE;
  m.group = t.group;
  m.index = t.index;
  const bool same_kind = used(i) && kind(m) == kind(old);
  if (!same_kind) set_default_mode(m);
  if (!same_kind || kind(m) != K_STEPS) defaults(m); // among parameters the range stays
  Change(i, m);
}

void StartLearn(int i) { if (used(i)) learn = i; }
void StopLearn() { learn = -1; }

// --- The targets ---
FLASHMEM __attribute__((noinline)) static int get(const AppBase *app, const Map &m) {
  if (m.group == G_CLOCK) {
    if (m.index == C_TEMPO) return HS::clock_m.GetTempo();
    if (m.index == C_SWING) return HS::clock_m.GetShuffle();
    return HS::clock_m.GetMultiply(m.index - C_MULT);
  }
  if (m.group == G_QUANT) {
    const auto &q = HS::q_engine[m.index / 2];
    return m.index & 1 ? q.scale : q.root_note;
  }
  if (m.group == G_OUTPUTS)
    return m.index < kOutputs ? HS::frame.output_atten[m.index] : HS::frame.output_slew[m.index - kOutputs];
  return app->current_preset();
}
FLASHMEM __attribute__((noinline)) static void load_slot(AppBase *app, int slot) {
  if (app->preset_part_filled(AppBase::PRESET_ALL, slot)) app->LoadPresetPart(AppBase::PRESET_ALL, slot);
}
FLASHMEM __attribute__((noinline)) static void set(AppBase *app, const Map &m, int value) {
  if (m.group == G_CLOCK) {
    if (m.index == C_TEMPO) HS::clock_m.SetTempoBPM(value);
    else if (m.index == C_SWING) HS::clock_m.SetShuffle(value);
    else HS::clock_m.SetMultiply(value, m.index - C_MULT);
  } else if (m.group == G_QUANT) {
    auto &q = HS::q_engine[m.index / 2];
    if (m.index & 1) q.Configure(value, 0); // the mask stays
    else q.root_note = value;
  } else if (m.group == G_OUTPUTS) {
    if (m.index < kOutputs) HS::frame.output_atten[m.index] = value;
    else HS::frame.output_slew[m.index - kOutputs] = value;
  } else {
    load_slot(app, value);
  }
}
FLASHMEM __attribute__((noinline)) static void trigger(AppBase *app, const Map &m) {
  if (m.group == G_CLOCK) {
    if (m.index == C_RESET) HS::clock_m.Reset();
    else if (HS::clock_m.IsRunning()) HS::clock_m.Stop();
    else HS::clock_m.Start();
  } else if (m.index >= P_LOAD_A) {
    load_slot(app, m.index - P_LOAD_A);
  } else {
    app->StepPreset(m.index == P_NEXT ? 1 : -1);
  }
}
FLASHMEM __attribute__((noinline)) static void turn(AppBase *app, const Map &m, int steps) {
  const int n = position_of(m.group, m.index);
  if (!steps || n < 0) return;
  if (m.group == G_AUDIO) app->TurnAudioParameter(m.index / kAudioParams, n, steps);
  else app->TurnAppletParameter(m.group - G_APPLET_A, n, steps);
}

// --- MIDI in ---
static int scaled(int v, int min, int max) { // rounded, both ends reached
  const int d = (max - min) * v;
  return min + (d + (d < 0 ? -63 : 63)) / 127;
}

FLASHMEM __attribute__((noinline)) static void apply(AppBase *app, int i, int v) {
  const Map &m = maps[i];
  const int before = last[i];
  last[i] = v;
  const bool invert = m.flags & F_INVERT;
  // Buttons send 127 and 0, or only 127 each time; a knob passes the middle
  const bool push = v >= 64 && (before < 64 || before == v);
  const bool release = v < 64 && before >= 64;

  int delta = 0; // of an endless encoder
  if (m.mode == M_RELATIVE_1) delta = v < 64 ? v : v - 128;
  if (m.mode == M_RELATIVE_2) delta = v - 64;
  if (invert) delta = -delta;
  const bool relative = m.mode == M_RELATIVE_1 || m.mode == M_RELATIVE_2;

  switch (kind(m)) {
    case K_TRIGGER:
      if (push) trigger(app, m);
      return;

    case K_STEPS:
      if (relative) turn(app, m, delta);
      else if (m.mode == M_PUSH) { if (push) turn(app, m, invert ? -1 : 1); }
      else if (before >= 0) { // a knob: only its movement counts
        const int steps = v * m.max / 127 - before * m.max / 127;
        turn(app, m, invert ? -steps : steps);
      }
      return;

    case K_VALUE: break;
  }

  const int now = get(app, m);
  int value;
  if (relative) {
    value = constrain(now + delta, min(m.min, m.max), max(m.min, m.max));
  } else if (m.mode == M_TOGGLE) {
    if (!push) return;
    value = now == m.max ? m.min : m.max;
  } else if (m.mode == M_PUSH) {
    if (!push && !release) return;
    value = push != invert ? m.max : m.min;
  } else {
    value = scaled(invert ? 127 - v : v, m.min, m.max);
    if (before >= 0 && value == scaled(invert ? 127 - before : before, m.min, m.max)) return;
    if (m.flags & F_PICKUP) {
      if (now != applied[i]) caught &= ~(1u << i); // it was changed some other way
      if (!((caught >> i) & 1)) {
        // reached or passed the value?
        const int from = before < 0 ? value : scaled(invert ? 127 - before : before, m.min, m.max);
        if (now < min(from, value) || now > max(from, value)) return;
        caught |= 1u << i;
      }
    }
  }
  // A preset may still wait for the beat, or be from another bank: the number
  // alone only tells that a load is not needed when the control is first used
  if (value != now || (m.group == G_PRESETS && before >= 0)) set(app, m, value);
  applied[i] = get(app, m);
}

FLASHMEM __attribute__((noinline)) void Receive(AppBase *app, const HS::MIDIMessage &msg, int from) {
  const int type = msg.message >> 4;
  const bool note = type == 0x9 || type == 0x8;
  if (type != 0xB && !note) return;
  if (!note && msg.data1 >= 120) return; // All Notes Off etc.
  const bool down = type == 0x9 && msg.data2 > 0;
  const int value = !note ? msg.data2 : down ? 127 : 0;

  if (learn >= 0) {
    const int i = learn;
    Map m = maps[i];
    if (note && !down) return; // the end of an earlier note
    if (device(m) != D_ANY && device(m) != from) return;
    m.number = msg.data1;
    m.channel = msg.channel;
    m.flags = (m.flags & ~F_NOTE) | (note ? F_NOTE : 0);
    if (note && m.mode < M_TOGGLE) set_default_mode(m);
    Change(i, m);
    last[i] = value; // moves the target from the next message on
    learn = -1;
    return;
  }
  for (int i = 0; i < kMaps; ++i) {
    const Map &m = maps[i];
    if (m.group >= G_COUNT || m.number != msg.data1) continue;
    if (bool(m.flags & F_NOTE) != note) continue;
    if (m.channel && m.channel != msg.channel) continue;
    if (device(m) != D_ANY && device(m) != from) continue;
    apply(app, i, value);
  }
}

// --- In the presets ---
struct Field { uint8_t start, bits; };
static constexpr Field P_GROUP = {0, 4}, P_INDEX = {4, 8}, P_NUMBER = {12, 7}, P_CHANNEL = {19, 5},
                       P_MODE = {24, 3}, P_FLAGS = {27, 6}, P_MIN = {33, 10}, P_MAX = {43, 10},
                       P_NO_CONTROL = {53, 1};
constexpr int P_OFFSET = 512; // min and max can be negative
static uint64_t put(Field f, int value) { return uint64_t(value & ((1 << f.bits) - 1)) << f.start; }
static int take(Field f, uint64_t data) { return (data >> f.start) & ((1 << f.bits) - 1); }

FLASHMEM __attribute__((noinline)) static uint64_t pack(const Map &m) {
  return put(P_GROUP, m.group) | put(P_INDEX, m.index) | put(P_NUMBER, m.number) | put(P_CHANNEL, m.channel)
       | put(P_MODE, m.mode) | put(P_FLAGS, m.flags) | put(P_MIN, m.min + P_OFFSET) | put(P_MAX, m.max + P_OFFSET)
       | put(P_NO_CONTROL, m.number == NOT_LEARNED);
}
FLASHMEM __attribute__((noinline)) static Map unpack(uint64_t data) {
  Map m;
  m.group = take(P_GROUP, data);
  m.index = take(P_INDEX, data);
  m.number = take(P_NO_CONTROL, data) ? int(NOT_LEARNED) : take(P_NUMBER, data);
  m.channel = take(P_CHANNEL, data);
  m.mode = take(P_MODE, data);
  m.flags = take(P_FLAGS, data);
  m.min = take(P_MIN, data) - P_OFFSET;
  m.max = take(P_MAX, data) - P_OFFSET;
  return valid(m) ? m : FREE;
}
FLASHMEM __attribute__((noinline)) int Export(uint64_t *data) {
  int n = 0;
  for (int i = 0; i < kMaps; ++i) {
    data[i] = used(i) ? pack(maps[i]) : 0; // never 0 when used: min and max are not
    n += used(i);
  }
  return n;
}
FLASHMEM __attribute__((noinline)) void Import(const uint64_t *data) {
  learn = -1;
  for (int i = 0; i < kMaps; ++i) {
    const Map m = data[i] ? unpack(data[i]) : FREE;
    if (!memcmp(&m, &maps[i], sizeof(Map))) continue; // stays as it is, with its control
    maps[i] = m;
    forget(i);
    changed = true;
  }
}
FLASHMEM __attribute__((noinline)) void describe(uint64_t data, char *text, size_t size) {
  name(unpack(data), text, size);
}

// --- File ---
FLASHMEM __attribute__((noinline)) static bool read_file(FS &fs) {
  File file = fs.open(FILENAME);
  if (!file) return false;
  char signature[4];
  const bool ok = file.size() >= sizeof(signature) + sizeof(maps)
    && file.read((uint8_t *)signature, 4) == 4 && !memcmp(signature, SIGNATURE, 4)
    && size_t(file.read((uint8_t *)maps, sizeof(maps))) == sizeof(maps);
  file.close();
  return ok;
}
FLASHMEM __attribute__((noinline)) void Load() {
  const bool ok = (SDcard_Ready && read_file(SD)) || read_file(myfs);
  for (int i = 0; i < kMaps; ++i) {
    if (!ok || !valid(maps[i])) maps[i] = FREE;
    forget(i);
  }
  learn = -1;
  changed = false;
}
FLASHMEM __attribute__((noinline)) void Save() {
  if (!changed) return;
  changed = false;
  FS *fs = &myfs;
  if (SDcard_Ready) fs = &SD;
  fs->remove(TEMPNAME);
  File file = fs->open(TEMPNAME, FILE_WRITE_BEGIN);
  bool ok = bool(file);
  if (ok) {
    ok = file.write((const uint8_t *)SIGNATURE, 4) == 4
      && file.write((const uint8_t *)maps, sizeof(maps)) == sizeof(maps);
    file.close();
  }
  if (ok && !fs->rename(TEMPNAME, FILENAME)) {
    fs->remove(FILENAME);
    ok = fs->rename(TEMPNAME, FILENAME);
  }
  // quiet if it worked: "saved" would sound like the Save page
  if (!ok) HS::PokePopup(HS::MESSAGE_POPUP, FL("File ERROR !!"));
}

} // namespace MidiLearn
} // namespace OC
#endif // ENABLE_MIDI_LEARN
