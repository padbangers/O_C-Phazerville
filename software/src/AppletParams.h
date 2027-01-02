// Names of the parameters of all applets, for MIDI Learn.
//
// One line per applet:   key:Name|Name||Name\n
// The names are in the order of the cursor. An empty one is not offered: the
// encoder does nothing there (only the button), it picks a CV source, or the
// applet has another place for it. CV applets have their id from the registry
// as key, audio applets their name.
//
// Names have up to 10 characters; every applet in the registries needs a line,
// even if it is empty: both are checked when compiling.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <array>

namespace AppletParams {

constexpr int NAME_LENGTH = 10;
constexpr int MAX_PARAMS = 24;
// The balance of effect and input has this name everywhere; as a target of its
// own it can be found in whatever effect is loaded.
static constexpr char DRY_WET[] PROGMEM = "Dry/Wet";

static constexpr char cv_applets[] PROGMEM =
  "8:A Attack|A Decay|A Sustain|A Release|B Attack|B Decay|B Sustain|B Release\n" // ADSR EG
  "34:Attack|Decay\n" // AD EG
  "47:Index\n" // ASR
  "56:Offset 1|Level 1|Offset 2|Level 2\n" // AttenOff
  "41:\n" // Binary
  "2:Beats|Note|Out A|Out B|Phrase|Count\n" // BeatCount
  "79:Equation|Speed|Pitch|Step Mode|Param 1|Param 2|Param 3|Loop Mode|Loop Start|Loop End\n" // BitBeat
  "55:BD Tone|BD Decay|SD Tone|SD Decay|Blend\n" // BootsNCat
  "4:Prob\n" // Brancher
  "51:Kick Tone|Kick Decay|Punch|Punch Drop|Kick Level|Kick CV|Snare Tone|SnareDecay|Snap|Blend|SnareLevel|Snare CV\n" // BugCrack
  "31:Clock Thru|Skip %|Count|Retrig||ClkDiv|Spacing|Accel|Jitter\n" // Burst
  "65:Ch/Mode\n" // Button
  "12:Function 1|Function 2\n" // Calculate
  "88:Scale 1|Transp 1|Offset 1|Scale 2|Transp 2|Offset 2\n" // Calibr8
  "32:Chord|Transpose|Shuffle|Note\n" // Carpeggio
  "64:Scale|Root\n" // Chordinator
  "6:Ch1 Div 1|Ch1 Div 2|Ch2 Div 1|Ch2 Div 2\n" // Clk Div
  "78:Width 1|Range 1|Skip 1|Width 2|Range 2|Skip 2\n" // Clk2Gate
  "28:Prob 1|Prob 2\n" // Clk Skip
  "82:Mode 1|||Mode 2\n" // Combin8
  "30:Level\n" // Compare
  "5:Operation|Out 1|Out 2|Constant\n" // Cumulus
  "24:Start|End|Smooth|Mode\n" // CVRec
  "92:In2 Mode|Out2 Mode|Q-engine|||||||Value #|Value CV|Value Note||||Channel|Steps|Step|Step Value||Clocks\n" // CVSeq
  "68:A Step 1|A Step 2|A Step 3|A Step 4|A Step 5|B Step 1|B Step 2|B Step 3|B Step 4|B Step 5|"
     "A Mute 1|A Mute 2|A Mute 3|A Mute 4|A Mute 5|B Mute 1|B Mute 2|B Mute 3|B Mute 4|B Mute 5\n" // DivSeq
  "80:Step 1|Step 2|Step 3|Step 4|Step 5|Step 6|Step 7|Step 8|Step 9|Step 10|"
     "Mute 1|Mute 2|Mute 3|Mute 4|Mute 5|Mute 6|Mute 7|Mute 8|Mute 9|Mute 10\n" // DivSeq10
  "16:Time|Feedback|Rate|Bitcrush\n" // Dr. LoFi
  "57:Mode 1|Mode 2|Fill 1|Fill 2|X|Y|Chaos|CV Mode\n" // DrumMap
  "9:Scale 1|Root 1|Scale 2|Root 2\n" // DualQuant
  "90:Range\n" // OffQuant
  "63:TET|Interval A|Interval B|Scale Len|Offset|B Plus A|B Plus|B Upper|B Lower|A Upper|A Lower\n" // DuoTET
  "7:Level|Frequency||Slope|Shape|Fold|Outputs|Inputs|Oneshot\n" // Ebb&LFO
  "45:Register|Prob|Out 1|Out 2\n" // Enigma Jr
  "35:Root|Scale|Octave|Maj Volt|Min Volt|Dim Volt|N/A Volt\n" // EnsOscKey
  "42:Mode 1|Mode 2|Gain 1|Gain 2|Speed\n" // EnvFollow
  "91:CV1 Dest||CV2 Dest|Out2 Mode|||Steps|||Step#|Shape|Step Param|Step Value\n" // EnvSeq
  "83:Fills|Rotation|Length\n" // EuclidO
  "15:Length 1|Beats 1|Offset 1|Padding 1|Length 2|Beats 2|Offset 2|Padding 2|CV Dest 1|CV Dest 2|Gate Mode\n" // EuclidX
  "95:Frog/Note1|Note 2|Note 3|Note 4|Note 5|Note 6|Note 7|Note 8|Note 9|Note 10|Note 11|Note 12|"
     "Note 13|Note 14|Note 15|Note 16|Note 17|Note 18|Note 19|Note 20|Note 21|Note 22|Note 23|Note 24\n" // FrogSeq
  "66:Out 1|Out 2|Map|Function|Input\n" // JoyStyx
  "22:Weight\n" // Game/Life
  "29:Time 1|Time 2\n" // GateDelay
  "17:Offset\n" // Gated VCA
  "10:Operator 1|Operator 2\n" // Logic
  "21:Freq|Rho\n" // LowerRenz
  "93:Matrix|Q-engine|Chaos|Seed\n" // MarkoV
  "94:Style|Chaos|Seed\n" // MarkovPrc
  "50:Tempo|Multiply\n" // Metronome
  "81:Bars|Quantize|MIDI In|MIDI Out|Mode|Priority|Capture|Clear|Mute\n" // MidiCap
  "97:Root|Chord|Mode|Octave|Gate Len\n" // MiniArp
  "150:A Map|A MIDI Ch|A Function|A Voice|A Low|A High|B Map|B MIDI Ch|B Function|B Voice|B Low|B High|Poly Mode|PC Channel\n" // MIDIIn
  "27:Channel|Transpose|CV2 Func\n" // MIDIOut
  "73:Scale|||||||||||||Source|MIDI Ch|Rec Scale|Live|Gen Root|Gen Scale|Gen Style|Color|Part|Rarity|Anchor\n" // MultiScale
  "20:Compose|Decompose|Length\n" // Palimpsest
  "100:Position\n" // Panner
  "71:A Value 1|A Value 2|A Modulo|A Q-engine|B Value 1|B Value 2|B Modulo|B Q-engine\n" // Pigeons
  "1:|Length|Type|Loop Mode|Attack|Decay|Sustain|Release|Att Shape|Dec Shape|Rel Shape|Delay Mode|Delay|EOC|CV Map|Level|Invert\n" // Piquet
  "72:Div 1|Div 2|Div 3|Div 4|A Div 1|A Div 2|A Div 3|A Div 4|B Div 1|B Div 2|B Div 3|B Div 4\n" // PolyDiv
  "99:\n" // Ponglet
  "59:Weight /1|Weight /2|Weight /4|Weight /8|Loop Len\n" // ProbDiv
  "62:Lower|Upper|C|C#|D|D#|E|F|F#|G|G#|A|A#|B|Rotate|CV Mode\n" // ProbMeloD
  "89:Freq 1|Phase 1|Freq 2|Phase 2|Freq 3|Phase 3|Out A|Out B|Thresh 1|Thresh 2|Thresh 3|Thresh 4\n" // Relabi
  "70:Length|Offset|Spacing|Position\n" // ResetClk
  "69:Range|Step|Smooth|Y Trig|Y Clk Div|CV Range\n" // RndWalk
  "101:Spread|Bias|Steps|DejaVu|Length|T Prob|Range|X Clock|Scale|Root\n" // Pebbles
  "44:Threshold\n" // RunglBook
  "26:\n" // ScaleDuet
  "40:|Low|High\n" // SchmittTr
  "23:Rate|Mode\n" // Scope
  "75:Pattern|Length|Transpose|Scale|Accent|Write|Note 1|Note 2|Note 3|Note 4|Note 5|Note 6|Note 7|Note 8|"
     "Note 9|Note 10|Note 11|Note 12|Note 13|Note 14|Note 15|Note 16|Note 17|Note 18\n" // Seq32
  "76:Pattern 1|Pattern 2|Pattern 3|Pattern 4|Pattern 5|Pattern 6|Pattern 7\n" // SeqPlay7
  "86:Scales|Root 1|Scale 1|Root 2|Scale 2\n" // SeQuant: what follows moves with the number of scales
  "14:Step 1|Step 2|Step 3|Step 4|Step 5|Step 6|Step 7|Step 8|Mute 1|Mute 2|Mute 3|Mute 4|Mute 5|Mute 6|Mute 7|Mute 8\n" // Seq8
  "96:Length||Mode|||Gate Len\n" // ShiftArp
  "48:Length 1|Trg/Gate 1|Length 2|Trg/Gate 2\n" // ShiftGate
  "77:Length|Prob|Scale|Range|Out 2\n" // ShiftReg
  "58:Range 1|Range 2|Quantize\n" // Shredder
  "36:Delay 1|Delay 2\n" // Shuffle
  "19:Rise|Fall\n" // Slew
  "46:Shift 1|Shift 2|Wrap 1|Wrap 2|Scale|Root\n" // Squanch
  "61:Steps|Direction|Random\n" // Stairs
  "74:Q-engine|Spacing|Length|Interval 1|Interval 2|Interval 3|Interval 4|Interval 5|Interval 6\n" // Strum
  "3:\n" // Switch
  "38:Mode 1|Mode 2\n" // SwitchSeq
  "60:Lock Seed|Seed 1|Seed 2|Seed 3|Seed 4|Density|Q-engine||Length\n" // TB-3PO
  "98:Lock Seed|Seed 1|Seed 2|Seed 3|Seed 4|Density A|Density B|Length A|Length B|Ties|Roll A|Roll B|Digital 2|Fill Amt\n" // 3PO Drums
  "13:Weight 1|Weight 2|Weight 3|Threshold\n" // TL Neuron
  "37:Mode 1|Mode 2|Sensitiv.\n" // Trending
  "11:Ch1 1-4|Ch1 5-8|Ch1 End|Ch2 1-4|Ch2 5-8|Ch2 End\n" // Trig8x2
  "25:Steps 1-4|Steps 5-8|Steps 9-12|Steps13-16|End\n" // Trig16
  "85:Operator|Steps|Tree|Trg Input|Output 2\n" // TruthCat3
  "84:Operator|Steps|Tree|Trg Input|Output 2\n" // TruthCat4
  "39:A4 Hz\n" // Tuner
  "18:Length|Prob|Q-engine 1|Q-engine 2|||Range|Slew|In Mode 1|In Mode 2|OutMode 1|OutMode 2\n" // TwoRings
  "52:Freq 1|Waveform 1|Freq 2|Waveform 2\n" // VectorEG
  "49:Freq 1|Waveform 1|Freq 2|Waveform 2\n" // VectorLFO
  "53:Freq 1|Waveform 1|Freq 2|Waveform 2\n" // VectorMod
  "54:Phase 1|Waveform 1|Phase 2|Waveform 2\n" // VectMorph
  "43:Voltage 1|Gate 1|Voltage 2|Gate 2\n" // Voltage
  "67:Blend|Wave A|Wave B|Wave C|Pitch|Pitch 2||Osc2 Dir|Volume|SqDuty|SR.Div|CV Dest 1|CV Dest 2\n" // WTVCO
  "33:Balance\n" // Xfader
;

static constexpr char audio_applets[] PROGMEM =
  " - :\n"
  "Input:Mode|Level\n"
  "Upsampled:|Interp|Level\n"
  "Crosspan:Crosspan||Fade Shape\n"
  "Mid/Side:Side Gain\n"
  "Braids:Model|||Semitone|Fine Tune|||Timbre|||Color|||Decay|||Attack|||Poly|MIDI Ch||Level|Input\n"
  "Cloudverb:Decay|||Damp|||Diffusion|||Gain|||Dry/Wet\n"
  "Looper:|Feedback|||Dry/Wet|||Speed|||Sync\n"
  "Osc:Waveform|PW||Octave|Pitch||Mod Type|Mod Depth||Level||Dry/Wet\n"
  "HandSaw:Pitch 1|Pitch 2|Pitch 3|Pitch 4|||||Waveform|Detune||Phase||Level\n"
  "HarmOsc:Octave|Pitch||Level||Dry/Wet||Partial 1|Partial 2|Partial 3|Partial 4|Partial 5|Partial 6|Partial 7|"
    "Partial 8|Partial 9|Partial 10|Partial 11|Partial 12|Partial 13|Partial 14|Partial 15|Partial 16\n"
  "FMDrum:|Type|Pitch||Decay||Sweep||Ratio||FM Index||FM Decay||Noise||NoiseDecay||Level\n"
  "WavPlay:File|||||Filter||Level||Rate||Start Beat||Loop Beats\n"
  "OneShot:Folder|Sample||Rate||Level|||Trg/Gate|Attack|Release\n"
  "VCA:Level||Offset|Exp||Rectify|Invert\n"
  "LadderLPF:Cutoff|||Resonance|||Drive|||PB Gain\n"
  "Fold/MMF:Fold||Filt Type|Cutoff|||Resonance||Level\n"
  "Delay:|Time|Time Unit||Feedback||Dry/Wet||Taps|Time Mod\n"
  "Abyss:Dry/Wet||Gravity||Size||Predelay|Mod Depth||Mod Rate|Lo-Cut|Hi Damp\n"
  "Phazer:Depth||Feedback||Rate||Dry/Wet\n"
  "Bungverb:Decay||Damp||Cutoff||Dry/Wet\n"
  "Dynamics:Gate|Compressor|MakeUp|Limiter\n"
  "3-Bandz:Lo Gate|Lo Comp|Lo Gain|Lo Limit|Split Lo|Mid Gate|Mid Comp|Mid Gain|Mid Limit|Split Hi|Hi Gate|Hi Comp|Hi Gain|Hi Limit\n"
  "Ducker:Key||Threshold|Amount||Attack|Hold|Release\n"
  "Splitter:Source|Level L||Level R\n"
  "Summer:Level L||Level R\n"
  "Limiter:Threshold|||Drive|||Release|||Knee|Bypass\n"
  "TuneTrk:\n"
  "Glitch:|Division|||Mode||Ratchet||Bits||Sample Red||Offset||Dry/Wet\n"
  "Grit:Mode|Drive||Amount||Tone||Dry/Wet\n"
  "Misty:Position||Density||Size||Spray||Pan Spread||Pitch||Feedback||Texture||Dry/Wet\n"
  "KrpsStrng:Pitch|Fine Tune|||Decay||Brightness||Body||Dry/Wet\n"
  "WTVCO:Blend|Wave A|Wave B|Wave C|Octave|Pitch|||Blend||Duty||Level||Dry/Wet\n"
  "ModalRes:Freq|Fine Tune||Inharmonic||Brightness||Damp||Position||Dry/Wet|||Velocity\n"
  "WavRec:\n"
;

// The names of an applet: they end with \n. nullptr = not in the table
constexpr const char *find(const char *table, const char *key) {
  for (const char *line = table; *line; ) {
    const char *c = line, *k = key;
    while (*k && *c == *k) { ++c; ++k; }
    if (!*k && *c == ':') return c + 1;
    while (*c != '\n') ++c;
    line = c + 1;
  }
  return nullptr;
}
// Where name n starts, or nullptr if there is none or it is empty
constexpr const char *param(const char *names, int n) {
  for (; n > 0; ++names) {
    if (*names == '\n') return nullptr;
    if (*names == '|') --n;
  }
  return *names == '|' || *names == '\n' ? nullptr : names;
}
constexpr int length(const char *name) {
  int n = 0;
  while (name[n] != '|' && name[n] != '\n') ++n;
  return n;
}

struct Key { char text[6]; };
constexpr Key key_of(unsigned id) { // CV applets
  Key key{};
  int digits = id > 99 ? 3 : id > 9 ? 2 : 1;
  for (int i = digits; i--; id /= 10) key.text[i] = '0' + id % 10;
  return key;
}

// --- Checks when compiling ---
constexpr bool names_fit(const char *table) {
  int chars = 0, params = 1;
  bool in_key = true;
  for (const char *c = table; *c; ++c) {
    if (in_key) { in_key = *c != ':'; continue; }
    if (*c == '|' || *c == '\n') {
      chars = 0;
      if (*c == '|') { if (++params > MAX_PARAMS) return false; }
      else { params = 1; in_key = true; }
    } else if (++chars > NAME_LENGTH) return false;
  }
  return in_key; // the last line ended
}
template <typename ID, size_t N>
constexpr bool has_all_ids(const std::array<ID, N> &ids) {
  for (size_t i = 0; i < N; ++i)
    if (!find(cv_applets, key_of(ids[i]).text)) return false;
  return true;
}
template <size_t N>
constexpr bool has_all_names(const std::array<const char *, N> &names) {
  for (size_t i = 0; i < N; ++i)
    if (!find(audio_applets, names[i])) return false;
  return true;
}
static_assert(names_fit(cv_applets) && names_fit(audio_applets),
              "a parameter name has more than 10 characters, or an applet more than 24");

} // namespace AppletParams
