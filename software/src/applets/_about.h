// What each applet does, in a sentence or two, for the info page of the Z menu.
// Short versions of the manual pages in docs/_applets.
//
// They must fit into 4 lines of 21 characters, wrapped at the spaces, and every
// applet in the registry needs one: both are checked when compiling.
#pragma once

#include <stdint.h>
#include <array>

namespace HS {

constexpr int ABOUT_LINES = 4;
constexpr int ABOUT_WIDTH = 21;

struct AppletAbout {
  uint8_t id; // as in the registry
  char text[ABOUT_LINES * (ABOUT_WIDTH + 1) + 1];
};

static constexpr AppletAbout applet_about[] PROGMEM = {
  {   8, "Two ADSR envelopes. Each one needs a real gate to hold its sustain." },
  {  34, "Attack/decay envelope, forward or reversed. Sends a trigger at its end." },
  {  47, "Shift register: passes a CV along on each clock, for canons and echoes." },
  {  56, "Two attenuverters, -200% to +200%, each with its own offset. Can mix both inputs." },
  {  41, "Reads four gates as a binary number. Outputs its value and how many are high." },
  {   2, "Counts bars, beats and quarters. Shows when the next phrase starts." },
  {  79, "Two bytebeat sound generators: noisy tunes made from simple formulas." },
  {  55, "Simple bass and snare drum with stereo audio outputs." },
  {   4, "Bernoulli gate: sends each trigger to one of two outputs, by chance." },
  {  51, "Two drums: a boomy kick and a versatile snare or percussion sound." },
  {  31, "Turns one trigger into a burst of pulses. Good for ratchets and rolls." },
  {  65, "Two buttons on the screen: each sends a trigger or latches a gate." },
  {  12, "Two math functions for CVs: min, max, sum, difference, mean, S&H, random." },
  {  88, "Corrects the 1V/oct tracking of two oscillators, with scale and offset." },
  {  32, "Arpeggiator on a 4x4 grid. X and Y pick the note from one of 55 chords." },
  {  64, "Quantizer for chords: gives you the root and a second note of its scale." },
  {   6, "Two clock dividers and multipliers, each with two stages for odd ratios." },
  {  78, "Turns clocks into gates of variable length, with two channels." },
  {  28, "Drops some clock pulses by chance. Set the probability per channel." },
  {  82, "Two small mixers, each adds up three CV inputs. A trigger holds the value." },
  {  30, "Tells if a CV is above or below a level. The two gates are opposites." },
  {   5, "8-bit math on every trigger. Its bits make gates that change over time." },
  {  24, "Records two CVs, up to 384 steps, and plays them back smoothed." },
  {  92, "Two CV sequencers that share 32 values. Every step has its own length." },
  {  68, "Two rhythms, each made from a chain of 5 clock dividers." },
  {  80, "One rhythm made from a chain of 10 clock dividers." },
  {  16, "Crunchy delay for CV or audio, with bit crushing and rate reduction." },
  {  57, "Drum patterns like in Grids: move over a map of rhythms, set the density." },
  {   9, "Two quantizers: turn CVs into notes of a scale. A trigger holds the note." },
  {  90, "Two quantizers. Each one scales its CV into a range of two octaves." },
  {  63, "Microtonal quantizer for two notes. Divides the octave as you like." },
  {   7, "LFO, looping envelope or oscillator like Tides, with shape, slope and fold." },
  {  45, "Plays the shift registers (Turing Machines) saved in the Enigma app." },
  {  35, "For the 4ms Ensemble Oscillator: a CV that sets the scale for each chord." },
  {  42, "Follows the volume of a signal as a CV, or ducks when it gets loud." },
  {  91, "Envelope sequencer: each step has its own shape, level, chance and length." },
  {  83, "Euclidean rhythm with up to 16 steps, shown as a ring." },
  {  15, "Two Euclidean rhythms with up to 32 steps, rotation and padding." },
  {  95, "Frogger as a sequencer: cars that hit the frog change the melody." },
  {  66, "Turns the sticks and buttons of a USB game controller into CVs and gates." },
  {  22, "Conway's Game of Life as a source of slowly changing CVs." },
  {  29, "Delays two gates or triggers by up to 2 seconds." },
  {  17, "CV-controlled volume. A gate opens output 1 and another mutes output 2." },
  {  10, "Combines two gates: AND, OR, XOR, NAND, NOR or XNOR. One per output." },
  {  21, "Chaotic, smooth CVs from a particle on its orbit (Lorenz attractor)." },
  {  93, "Melodies by Markov chain: each note depends on the one before it." },
  {  94, "Drum rhythms by Markov chain: rests, hits, accents, flams and ratchets." },
  {  50, "Sets the tempo of the internal clock and sends it out multiplied." },
  {  81, "Catches the MIDI notes you just played and loops them as pitch and gate." },
  {  97, "Small arpeggiator: 14 chords, 3 scales, 2 intervals, up to 4 octaves." },
  { 150, "Turns MIDI from USB or DIN into CVs and gates." },
  {  27, "Turns pitch CV and gate into MIDI notes, for USB and DIN." },
  {  73, "Quantizer with four scales of your own. Triggers step through them." },
  {  20, "Accent sequencer: triggers paint a pattern, the other steps fade out." },
  { 100, "Moves one CV between two outputs. Gates send it hard left or right." },
  {  71, "Two melodies built from number series, like Fibonacci, in a scale." },
  {   1, "Two envelopes with their own trigger, curve, delay, loop and CV input." },
  {  72, "Four clock dividers at once. Pick which of them go to each output." },
  {  99, "A bouncing ball that beeps and sends a trigger on every bounce." },
  {  59, "Random rhythms: set how likely each clock division is." },
  {  62, "Random melodies: set how likely each note of the scale is." },
  {  89, "Three LFOs that modulate each other, for CVs and gates that almost repeat." },
  {  70, "Gives a reset to sequencers without one, by sending very fast clocks." },
  {  69, "Two CVs that wander at random, one step per clock. Set range and step size." },
  { 101, "Random voltages and triggers like Marbles. Deja Vu makes them repeat." },
  {  44, "Chaotic stepped CV from a shift register, after Rob Hordijk's rungler." },
  {  26, "Quantizer with two scales of your own. A gate switches between them." },
  {  40, "Turns two CVs into clean gates, with a high and a low threshold." },
  {  23, "Shows a CV as a curve or X-Y picture. Also a voltmeter and BPM counter." },
  {  75, "32-step note sequencer with 8 patterns, accents, mutes and glide." },
  {  76, "Playlist for Seq32: 7 steps, each plays a pattern as often as you like." },
  {  86, "Quantizer with a chord progression: triggers bring up the next scale." },
  {  14, "Simple 8-step note sequencer in semitones, with random notes by CV." },
  {  96, "Arpeggiator for notes you play in: loops the last 3 to 16, in 10 modes." },
  {  48, "Two random gate patterns from shift registers. They loop or slowly change." },
  {  58, "Two CV sequences of 16 steps on a grid. Shred them for new random values." },
  {  36, "Adds swing: delays every first or second clock by 0 to 99%." },
  {  19, "Smooths two CVs, with rise and fall time. One is linear, one exponential." },
  {  46, "Quantizer with two transposed outputs, good for harmonies." },
  {  61, "Staircase from 0V to 5V, one step per clock. Goes up, down, or both." },
  {  74, "Strums chords: up to 6 fast notes with triggers. Good with Rings." },
  {   3, "Switches between two CVs: one output takes turns, the other follows a gate." },
  {  38, "Four Seq32 patterns run at once. CV switches between them." },
  {  60, "Makes acid lines like a TB-303, with slides and accents, from a random seed." },
  {  98, "Two random trigger lines with the rhythm rules of TB-3PO. Good for fills." },
  {  13, "Logic with three inputs: add their weights, above the threshold it fires." },
  {  37, "Detects if a CV is rising, falling, moving or steady. Two channels." },
  {  11, "Two trigger patterns of 8 steps each, on one clock." },
  {  25, "One trigger pattern of 16 steps. The empty steps go to the second output." },
  {  85, "Rhythms from logic: steps through a truth table of 4 bits, 5 ways to bracket." },
  {  84, "Rhythms from logic: steps through a truth table of 5 bits, 14 ways to bracket." },
  {  39, "Chromatic tuner for an oscillator, with adjustable A4." },
  {  18, "Two Turing Machines: random loops that repeat or slowly change." },
  {  52, "Two envelopes with shapes from a library, or drawn in Waveform Editor." },
  {  49, "Two LFOs with shapes from a library, or drawn in Waveform Editor." },
  {  54, "A CV scans through a waveform, for your own response curves." },
  {  43, "Two fixed voltages. Gates switch them on or off." },
  {  33, "Fades between two CVs. The second output is the opposite mix." },
};

// Where the line that starts at `from` ends; the next one starts after the space
constexpr int about_line_end(const char *text, int from) {
  int end = from;
  for (int i = from; ; ++i) {
    if (text[i] && text[i] != ' ') continue;
    if (i - from > ABOUT_WIDTH) return end;
    end = i;
    if (!text[i]) return end;
  }
}
constexpr bool about_fits(const char *text) {
  int from = 0;
  for (int line = 0; line < ABOUT_LINES; ++line) {
    const int end = about_line_end(text, from);
    if (end == from) return false; // no text, or a word too long
    if (!text[end]) return true;
    from = end + 1;
  }
  return false;
}
constexpr bool all_about_fit() {
  for (const auto &a : applet_about)
    if (!about_fits(a.text)) return false;
  return true;
}
template <typename ID, size_t N>
constexpr bool all_have_about(const std::array<ID, N> &ids) {
  for (size_t i = 0; i < N; ++i) {
    int found = 0;
    for (const auto &a : applet_about) found += a.id == ids[i];
    if (found != 1) return false;
  }
  return true;
}
static_assert(all_about_fit(), "the text of an applet needs more than 4 lines of 21 characters");

} // namespace HS
