#ifndef OC_MIDI_LEARN_H_
#define OC_MIDI_LEARN_H_

#include <stdint.h>
#include <stddef.h>

#if defined(ARDUINO_TEENSY41) && !defined(NO_HEMISPHERE)
#define ENABLE_MIDI_LEARN
#endif

namespace HS { struct MIDIMessage; }

namespace OC {
class AppBase;

// MIDI Learn: controls of a MIDI controller (CC or note) move settings of the
// module. Unlike the MIDI Maps, which make CV and gates out of MIDI.
// The list in use has its own file; presets can hold a copy of it (Save, Load).
namespace MidiLearn {

constexpr int kMaps = 32;
constexpr int kAudioStages = 5; // per channel

// Values are stored in the file: only append
enum Group : uint8_t {
  G_CLOCK, G_PRESETS,
  G_APPLET_A, G_APPLET_B, G_APPLET_X, G_APPLET_Y,
  G_QUANT, G_OUTPUTS, G_AUDIO,
  G_COUNT,
  G_NONE = 0xFF
};
// What the page shows as a group: the ones above, but each audio stage apart
constexpr int kPageGroups = G_AUDIO + kAudioStages * 2;
constexpr int kMaxTargets = 40; // of a page group

// Where the messages come from. Values are stored too
enum Device : uint8_t { D_ANY, D_USB, D_HOST_1, D_HOST_2, D_TRS, D_COUNT };
enum Mode : uint8_t {
  M_KNOB,       // 0-127
  M_RELATIVE_1, // 1 = up, 127 = down (two's complement)
  M_RELATIVE_2, // 65 = up, 63 = down
  M_TOGGLE,     // values: each push swaps min and max
  M_PUSH,       // values: max while held; steps: one step per push
  M_COUNT
};
// What a target takes
enum Kind : uint8_t {
  K_VALUE,   // a number between min and max
  K_STEPS,   // turned like an encoder; max = steps for a full turn of a knob
  K_TRIGGER, // done once per push
};
enum Flags : uint8_t { F_NOTE = 1, F_INVERT = 2, F_PICKUP = 4, F_DEVICE = 8 }; // from F_DEVICE on: the device
constexpr uint8_t NOT_LEARNED = 0xFF;

struct Map { // as in the file
  uint8_t group;
  uint8_t index;   // within the group
  uint8_t number;  // CC or note
  uint8_t channel; // 1-16, 0 = all
  uint8_t mode;
  uint8_t flags;
  int16_t min, max;
};
static_assert(sizeof(Map) == 10, "Map is stored as it is");

const Map &map(int i);
bool used(int i);
inline int device(const Map &m) { return m.flags / F_DEVICE; }
Kind kind(const Map &m);
bool mode_fits(const Map &m, int mode);
void limits(const Map &m, int &low, int &high);
void name(const Map &m, char *text, size_t size);     // max. 13 characters
void source(const Map &m, char *text, size_t size);   // max. 5 characters
void format(const Map &m, int value, char *text, size_t size);

// What the page shows
void group_name(int page_group, char *text, size_t size);
int targets(int page_group, uint8_t *indices); // those that exist now, up to kMaxTargets
void target_name(int page_group, int index, char *text, size_t size); // without the group
int page_group(const Map &m);
int page_index(const Map &m); // of the target within its page group

// Editing the slots. Each one is a command: a control and what it moves
int last_value(int i);           // of its control, -1 = none received yet
void SetTarget(int i, int page_group, int index); // also in a free slot
void Change(int i, const Map &m); // checks it
void Clear(int i);

void StartLearn(int i);
void StopLearn();
int learning(); // the slot, -1 = no

// From the main loop, for each message received
void Receive(AppBase *app, const HS::MIDIMessage &msg, int device);

// The list in use, in its own file
void Load();
void Save(); // only if something changed

// Copies in the presets, one number for each of the kMaps slots, 0 = free
int Export(uint64_t *data); // returns how many are used
void Import(const uint64_t *data); // replaces the list
void describe(uint64_t data, char *text, size_t size); // name of the target

} // namespace MidiLearn
} // namespace OC

#endif // OC_MIDI_LEARN_H_
