---
layout: default
nav_order: 4
---
# UI Gestures

Operating **Hemispheres** or **Quadrants** makes use of button combinations to perform various actions. See below for a complete list.

Certain applet (or parameter editing) contexts may override the default behaviours of the buttons and/or encoders. Typically, in split-screen contexts, the left side uses the UP button and LEFT encoder; right side uses DOWN button and RIGHT encoder. In full-screen contexts, the LEFT encoder jumps between pages while the RIGHT encoder moves the cursor and activates selections.

Note for T4.1 hardware, "UP" has been re-labeled as "A" and "DOWN" as "B".

## Global

_Attention!_ As of v2.0, the global UI gestures have changed!

| Action    | Gesture    |   Notes   |
| --------- |:----------:|:---------:|
| **Return to main menu** | Hold 'Z' or 'A' and press RIGHT Encoder | Execution continues in the background. |
| **Open IO Settings** | Hold 'Z' or 'A' and press LEFT Encoder | Used to configure settings for current App.<br>Press 'A' again to invoke screensaver. |
| **Invoke screensaver** | Hold 'Z' and press 'A' button | Unavailable on O_C. Instead, open IO Settings and then press 'A' |
| **[Save Global Settings to EEPROM](Saving-State)** | Long-press RIGHT encoder while on main menu | This includes the currently selected App, user scales, saved sequence patterns, etc. Use [Presets](Hemisphere-Presets) instead to store Applet settings inside Hemispheres or Quadrants |

## Hemispheres

| Action    | Gesture    |   Notes   |
| --------- |:----------:|:---------:|
| **Change left applet**             | Press UP button - a solid border will appear around the applet. Rotate LEFT encoder to scroll through each applet one by one. Press either UP or LEFT encoder to exit selection mode. | Alternatively, double-press UP button to enter help/config screen. Select applet name with RIGHT encoder cursor and press to enter applet selection menu. Scroll menu with RIGHT encoder and press to select. Press UP or DOWN to escape without changing applet. |
| **Change right applet**            | Press DOWN button - a solid border will appear around the applet. Rotate RIGHT encoder to scroll through each applet one by one. Press either DOWN or RIGHT encoder to exit selection mode. | Alternatively, double-press DOWN button to enter help/config screen. Select applet name with RIGHT encoder cursor and press to enter applet selection menu. Scroll menu with RIGHT encoder and press to select. Press UP or DOWN to escape without changing applet. |
| **Open full-screen applet help/config** | Double press UP button for left hemisphere, double press DOWN button for right hemisphere. Press UP or DOWN again to exit. | RIGHT encoder is always used to move cursor and edit params; LEFT encoder swaps between applet config and full-screen view.     |
| **View applet UI in full-screen**   | Open help screen (see above), and rotate LEFT encoder. Then, use RIGHT encoder to interact with the Applet UI. | Applets that make use of full-screen view currently include Scope, EuclidX, and Ebb&LFO. More to come.    |
| **Open [Clock / Trigger Setup](Clock-Setup)**      | Press both UP + DOWN buttons together.  | Adjust internal BPM, swing, external sync, and per-trigger clock mult/div; remap trigger inputs (also available within the [Config menus](Hemisphere-Config) or in applet help/config view); and manually perform triggers.  |
| **Cycle Internal Clock state**     | Long-press LEFT encoder (or press Z on T4.1, or VOR button on Plum Audio units) | Stop -> Arm _(i.e. play on next input trigger)_ -> Start |
| **Open [Hemisphere Config menu](Hemisphere-Config)** | Long-press DOWN button. Scroll pages with LEFT encoder, move cursor with RIGHT encoder | Load/save presets; adjust trigger length; select screensaver and cursor mode; toggle auto-MIDI out; trigger and CV input mapping; quantizer settings; applet filtering |
| **AuxButton**  | _**After pushing encoder to highlight a parameter for editing**_, press the corresponding select button (UP or DOWN) | This gesture is only enabled in certain applets for secondary functions, typically indicated with a dotted cursor line. Use it to mute/unmute steps in DivSeq, SequenceX, Seq32, etc.; re-randomize sequences in Shredder; Toggle additional CV mapping in DuoTET; and directly edit the current [Quantizer engine](Hemisphere-Quantizer-Setup) |

### VOR Gestures
_Variable Output Range compatible hardware only (i.e. Plum Audio 4robots, OCP, and OCP x)_
* **Start / Stop internal clock** (Hemispheres only): press VOR button
* **Cycle VBias offset (-5V, -3V, 0V)** (global): Press LEFT and RIGHT encoders together

## Quadrants

_(T4.1 only)_
This mode, an alternative to Hemispheres, allows 4 applets to be loaded simultaneously. More info on the [**Quadrants**](Quadrants) page.

For reference, the applet slots are regarded as Northwest / Northeast / Southwest / Southeast, oriented in the 4 corners of the screen (NW being the upper left, SE being the lower right), with the corresponding A/B/X/Y buttons as Select (or AuxButton). "Southern" applets display with an inverted header.

Only 2 applets are visible at a given time (although all are active). To swap visibility between NW and SW, press A or X respectively. To swap between NE and SE, press B or Y respectively. The gestures below may first require the target applet to be visible.

| Action    | Gesture    |   Notes   |
| --------- |:----------:|:---------:|
| **Main menu** | Hold Z and turn an encoder. LEFT encoder filters (All, Apps, Presets, Audio, MIDI, Device Config, Screen, Backup), RIGHT encoder picks an entry, press it to open. | Z + X opens it on Presets, where A loads, B saves and X copies settings. |
| **Favorites** | In the main menu, press Y on an entry to mark it, press Y again to remove it | Marked entries have a heart. As long as there are some, they are also listed under Favs, to the LEFT of All, and the menu opens there. |
| **Calibrate, USB Mode, Reflash, Reset, About** | Main menu, Device Config | On Teensy 4.1 these replace the app [Setup / About](Setup-About). Reflash and Reset ask first. |
| **Flip Screen** | Main menu, Screen | Asks first, then turns the screen, the controls and the jacks by 180 degrees and restarts the module. |
| **Applet Switcher** | Hold Z, turn RIGHT encoder to Applet Switcher and press. LEFT encoder picks a category (All, Arp/Chord, Clock, ...), RIGHT encoder the applet. B (or a press on RIGHT encoder) opens the slots: pick A/B/X/Y with RIGHT encoder, press B to load or Z to cancel. | Nothing is loaded before you confirm. Press Y to read what the applet does, press it again for a preview of its screen, and again for its inputs and outputs. The same pages are available for saved applets under Load Preset. |
| **Leave the Z menu** | Hold Z while the menu is open | Closes it from any page, without loading or saving anything. A short press on Z goes back one step. |
| **Audio Rack** | Hold Z, turn RIGHT encoder to Audio Rack and press, or press X+Y | Opens the audio applets; Z goes back to the menu. |
| **Audio Switcher** | In the Audio Rack, pick an empty stage with the encoder of that side and press it, or use Change FX in the options of a stage. LEFT encoder picks a category (All, Delay, Distort, ...), RIGHT encoder the applet. B (or pressing an encoder) loads: press B for Yes or Z to cancel. | On the applet that is already loaded, B opens its settings. A or B in the Audio Rack goes back from the settings to the stages. Press Y to read what the applet does. |
| **Edit an audio applet** | In the Audio Rack, press the encoder on a stage with an applet in it | A or B goes back to the stages. |
| **Options of an audio stage** | In the Audio Rack, hold the encoder on a stage with an applet in it. Turn to Change FX, Copy, Move, Bypass or Delete and press (or press B). For Copy and Move then turn to the other stage and press again. Moving to a stage that is not empty asks: Replace or Swap. A or Z goes a step back. | Settings go along. A mono applet only goes to a mono stage, a stereo one to a stereo stage. Copy replaces what was there. Delete empties the stage without asking. Bypass sends the sound past the applet, whose name is crossed out; it is saved with the preset. |
| **Mono / Stereo audio stage** | In the Audio Rack, move both cursors to the same row and press both encoders together | A stereo stage shows one applet in the middle. For a stereo input, load Input there and set it to Dual. |
| **Quick-change applets** | Hold X or Y and rotate either encoder | Opens the Applet Switcher with the visible slot of that side picked |
| **Change NW applet**  | Double press A button to enter help/config screen. Select applet name with RIGHT Encoder cursor and press to open the Applet Switcher with this slot picked. | Z closes it without changing anything.   |
| **Change NE applet**  | Double press B button to enter help/config screen. Select applet name with RIGHT Encoder cursor and press to open the Applet Switcher with this slot picked. | Z closes it without changing anything.   |
| **Change SW applet**  | Double press X button to enter help/config screen. Select applet name with RIGHT Encoder cursor and press to open the Applet Switcher with this slot picked. | Z closes it without changing anything.    |
| **Change SE applet**  | Double press Y button to enter help/config screen. Select applet name with RIGHT Encoder cursor and press to open the Applet Switcher with this slot picked. | Z closes it without changing anything.    |
| **Open Overview** | Press A + Y or B + X together (diagonal button combos) | Monitor input and output voltages of all 4 quadrants at once |
| **Open full-screen applet help/config** | With applet visible, double-press the corresponding A/B/X/Y button. Press the same button again to exit. Press a different Select button to switch to that applet slot. | RIGHT encoder is always used to move cursor and edit params; LEFT encoder swaps between applet config and full-screen view. |
| **View applet UI in full-screen**   | Open help/config screen (see above), and rotate LEFT encoder. Then, use RIGHT encoder to interact with the Applet. | Applets that make use of full-screen view currently include Scope, EuclidX, and Ebb&LFO. More to come.    |
| **Open [Clock / Trigger Setup](Clock-Setup)**  |  Press both A + B buttons together  |  Adjust internal BPM, swing, external sync, and per-trigger clock mult/div; remap trigger inputs (also available within the [Config menus](Hemisphere-Config) or in applet help/config view).  |
| **Cycle Internal Clock state**  |  Press Z button  | Action happens on button release.<br>Stop -> Arm _(i.e. play on next input trigger)_ -> Start  |
| **Open [Config menu](Hemisphere-Config)** |  Long-press B button, or press B+Y to jump to Input Mapping page. Scroll pages with LEFT encoder, scroll options with RIGHT encoder  |  Load/save presets; adjust trigger length; screensaver and cursor mode; MIDI options; trigger and CV input mapping; quantizer settings; MIDI Maps; applet filtering  |
| **AuxButton**  | _**After pushing encoder to highlight a parameter for editing**_, press the corresponding select button (A/B/X/Y) | This gesture is only enabled in certain applets for secondary functions, typically indicated with a dotted cursor line. Use it to mute/unmute steps in DivSeq, SequenceX, Seq32, etc.; re-randomize sequences in Shredder; Toggle additional CV mapping in DuoTET; and directly edit the current [Quantizer engine](Hemisphere-Quantizer-Setup) |
| **Quick access Load preset slots**  |  Press A + X together to open the Load list. RIGHT encoder selects the slot, LEFT encoder what to load (CV Setup, Full Setup with audio and MIDI Learn, Clock, Applets, ..., MIDI Learn), B loads, Z closes. In Audio Setup the list opens on the audio presets.  |  Saving, banks and deleting are in the Z menu (hold Z) under Presets  |
| **Enter Audio DSP**  |  Press X + Y buttons together. Exit by pressing A or B  |  |
