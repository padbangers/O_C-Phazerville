// The audio applets for the Audio Switcher of the Z menu: their categories and
// what they do, in a sentence or two. Short versions of docs/_audio_applets.
//
// In the order shown there: by name. Every audio applet needs a line, and the
// text must fit into 4 lines of 21 characters: both are checked when compiling.
#pragma once

#include "../applets/_about.h"

namespace HS {

// alphabetical, with their names below. An applet can be in more than one.
enum AudioCategory : uint8_t {
  AUDIO_DELAY      = (1 << 0),
  AUDIO_DISTORTION = (1 << 1),
  AUDIO_DYNAMIC    = (1 << 2),
  AUDIO_FILTER     = (1 << 3),
  AUDIO_OSC        = (1 << 4),
  AUDIO_REVERB     = (1 << 5),
  AUDIO_ROUTING    = (1 << 6),
  AUDIO_SAMPLER    = (1 << 7),
};
constexpr int AUDIO_CATEGORY_COUNT = 8;
// 0 = All, then the bits above. More than 7 characters do not fit beside the stage
static constexpr char audio_category_names[AUDIO_CATEGORY_COUNT + 1][8] PROGMEM = {
  "All", "Delay", "Distort", "Dynamic", "Filter", "OSC", "Reverb", "Routing", "Sampler"
};

struct AudioAppletAbout {
  char name[12]; // as in the registry
  uint8_t categories;
  char text[ABOUT_LINES * (ABOUT_WIDTH + 1) + 1];
};

static constexpr AudioAppletAbout audio_applet_about[] PROGMEM = {
  { " - ", 0, "No effect, the audio passes through. Load it to clear a stage." },
  { "3-Bandz", AUDIO_DYNAMIC, "Dynamics in three bands: gate, compressor, gain and limiter for each." },
  { "Abyss", AUDIO_REVERB, "Huge reverb with a modulated tank. Negative gravity makes it swell." },
  { "Braids", AUDIO_OSC, "The Mutable Instruments Braids voice, played by CV or MIDI." },
  { "Bungverb", AUDIO_REVERB, "Reverb with a filter behind it." },
  { "Cloudverb", AUDIO_REVERB, "Lush reverb from Mutable Instruments Clouds, up to endless decay." },
  { "Crosspan", AUDIO_ROUTING, "Crossfades the left and right channel: they pan to the other side." },
  { "Delay", AUDIO_DELAY, "Up to 8 taps and 12 seconds, set in ms, in Hz or by clock." },
  { "Ducker", AUDIO_DYNAMIC, "Turns the signal down while another input, the other channel or a trigger plays." },
  { "Dynamics", AUDIO_DYNAMIC, "Gate, compressor, gain and limiter in one chain." },
  { "FMDrum", AUDIO_OSC, "FM drum voice with noise. The input is mixed in." },
  { "Fold/MMF", AUDIO_DISTORTION | AUDIO_FILTER, "Wavefolder with an optional multimode filter behind it." },
  { "Glitch", AUDIO_DELAY | AUDIO_DISTORTION, "Stutters and loops slices of the live input while a gate is on." },
  { "Grit", AUDIO_DISTORTION, "Clipping, saturation, bit crushing or a lower sample rate." },
  { "HandSaw", AUDIO_OSC, "Swarm of 12 detuned oscillators in 4 voices." },
  { "HarmOsc", AUDIO_OSC, "Additive synthesis: mixes sine partials." },
  { "Input", AUDIO_ROUTING, "Brings in the audio inputs. In stereo, Dual keeps left and right apart." },
  { "KrpsStrng", AUDIO_OSC, "Plucked strings and basses by Karplus-Strong synthesis." },
  { "LadderLPF", AUDIO_FILTER, "Ladder low-pass filter." },
  { "Limiter", AUDIO_DYNAMIC, "Brickwall limiter. Catches every peak and tames feedback." },
  { "Looper", AUDIO_DELAY | AUDIO_SAMPLER, "Records a loop, with overdub, reverse, speed and clock sync." },
  { "Mid/Side", AUDIO_ROUTING, "Turns left and right into mid and side. A second one turns them back." },
  { "Misty", AUDIO_DELAY, "Clouds of small grains made from the live input." },
  { "ModalRes", AUDIO_FILTER, "Bank of 12 resonators. The incoming audio strikes them." },
  { "OneShot", AUDIO_SAMPLER, "Plays samples from the oneshot folders on the SD card." },
  { "Osc", AUDIO_OSC, "Sine, triangle or pulse oscillator with FM, waveshaping and VCA." },
  { "Phazer", AUDIO_FILTER, "Phaser with feedback." },
  { "Splitter", AUDIO_ROUTING, "Sends one signal into the left and right chain, each with its level." },
  { "Summer", AUDIO_ROUTING, "Mixes the left and right chain into one signal for both." },
  { "TuneTrk", AUDIO_ROUTING, "Follows the pitch of the input and turns it into a CV." },
  { "Upsampled", AUDIO_ROUTING, "Takes CV signals into the audio chain, e.g. from BugCrack or DrLoFi." },
  { "VCA", AUDIO_DYNAMIC, "VCA with level, offset, response and optional rectifier." },
  { "WavPlay", AUDIO_SAMPLER, "Plays WAV files from the SD card, in sync with the clock." },
  { "WavRec", AUDIO_SAMPLER, "Records the audio to a WAV file on the SD card." },
  { "WTVCO", AUDIO_OSC, "Wavetable oscillator. CV blends between three waves." },
};
constexpr int AUDIO_ABOUT_COUNT = sizeof(audio_applet_about) / sizeof(audio_applet_about[0]);

constexpr bool same_name(const char *a, const char *b) {
  for (; *a && *a == *b; ++a) ++b;
  return *a == *b;
}
constexpr bool all_audio_about_fit() {
  for (const auto &a : audio_applet_about)
    if (!about_fits(a.text)) return false;
  return true;
}
template <size_t N>
constexpr bool all_have_audio_about(const std::array<const char *, N> &names) {
  for (size_t i = 0; i < N; ++i) {
    int found = 0;
    for (const auto &a : audio_applet_about) found += same_name(a.name, names[i]);
    if (found != 1) return false;
  }
  return true;
}
static_assert(all_audio_about_fit(), "the text of an audio applet needs more than 4 lines of 21 characters");

} // namespace HS
