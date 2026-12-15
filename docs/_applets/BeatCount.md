---
layout: default
---
# BeatCount

![BeatCount counting 4/4 from bar 7 to bar 9](images/BeatCount.gif)

**BeatCount** is a bar counter for **Quadrants** (Teensy 4.1 / O.R.N.8). It shows where you are in the track as `bar : beat : quarter`, with one circle per beat and four phrase boxes for 32 bars, so you can see when the next 8-bar phrase starts. Out A sends the beat, divided or multiplied (/16 … x8), Out B a trigger every 1 to 32 bars.

*Padbangers addition. Full manual: [English](https://github.com/padbangers/O_C-Phazerville/blob/octopus/manual/beatcount/Padbangers-Beat-Counter-1.0-Manual-EN.pdf) · [Deutsch](https://github.com/padbangers/O_C-Phazerville/blob/octopus/manual/beatcount/Padbangers-Beat-Counter-1.0-Handbuch.pdf)*

### Display
![BeatCount in 7/8, 12/8 and 13/16](images/BeatCount-signatures.png)

* **Time signature** (top left): beats per bar 1–16 / note value 2, 4, 8, 16.
* **Phrase boxes** (top right): one box per 8 bars, 32 bars in all. Finished phrases are filled, the current one blinks, the rest are empty. All four are empty while the counter waits for the first clock.
* **Beat circles:** the current beat is filled and flashes as it starts; beat 1 carries a dot. Up to 8 beats sit in one row, more are split over two rows (12 = 6 + 6, 13 = 7 + 6, 16 = 8 + 8).
* **Counter:** `bar : beat : quarter` in fixed-width digits. The quarter field (1–4) counts the clock pulses within the beat, so it needs at least 4 pulses per beat to show every quarter.

### Counting
![Waiting for the first clock at 1:1:1](images/BeatCount-waiting.png) ![Bar 25: three phrases done](images/BeatCount-phrases.png)

* **Clock:** pulses at the clock input (T1 by default) are counted at the **PPQN set in Clock Setup** (A + B buttons; the number after the slash, factory default 4). The PPQN always refers to quarter notes, so in x/8 at 24 PPQN one beat is 12 pulses.
* **Internal clock:** set a multiplier for the clock input in Clock Setup (x1 = one pulse per quarter, x4 = sixteenths) and BeatCount counts the internal clock while it runs.
* **Downbeat:** the first clock after power-up, a reset, a stop or the start of the internal clock is 1:1:1.
* **Reset:** the next clock is the downbeat. A reset up to 5 ms after a clock makes that clock the downbeat.
* **Stop:** no clock for four times the last pulse interval (at least 2 s) goes back to 1:1:1.
* **Count mode:** *End* counts bars up to 992 and wraps; *Phr* (phrase) counts 1–32 and starts over.

### I/O

|        | 1/3 | 2/4 |
| ------ | :-: | :-: |
| TRIG   | Clock | Reset |
| CV INs | N/A | N/A |
| OUTs   | Beat /16 … x8 (default: x1) | Every n bars (default: 4) |

### UI Controls
* Rotate Encoder: move the cursor: beats per bar, note value, then on to page 2 (Out A, Out B, count mode)
* Push Encoder: edit the value
* Slot button while editing: restart the count (next clock is the downbeat)

### Page 2: settings
![BeatCount settings page](images/BeatCount-settings.png)

Move the cursor past the note value. The time signature and phrase boxes stay on top; the count goes on running and is shown as text at the bottom.

| Setting | Default | |
| --- | --- | --- |
| Out A | x1 | `/16 … /2 x1 x2 … x8`, turning right goes faster: the counted beat (the note value) divided or multiplied. Dividing counts beats from bar 1, across bar lines. Multiplying spreads the pulses over the measured time between two beats, as in Clock Divider. |
| Out B | /4 | `/1 /2 /4 /8 /16 /32`: a trigger on the downbeat of every nth bar, starting with bar 1 (also right after a reset or a stop), e.g. to reset a sequencer every 4-bar phrase. |
| Count | End | `End` = endless, `Phr` = phrase (bars 1–32) |

All settings, including the Clock Setup PPQN, are saved with the Quadrants preset.
