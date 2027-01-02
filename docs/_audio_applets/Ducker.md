---
layout: default
---
# Ducker (mono/stereo)

![Ducker screenshot](images/Ducker.png)

Turns the signal down while another one plays, such as a bass that makes room for the kick.

When the key gets louder than the threshold, or a trigger arrives, the level goes down by the full amount, stays there for the hold time after the key has ended, and comes back. The bar on the right shows how far the signal is turned down.

### Parameters
* Key: What turns the signal down.
    * In L / In R: The left or right audio input of the module. It does not have to be part of the chain.
    * Trig: The trigger source next to it. The threshold is not used.
    * Ch L / Ch R (stereo only): The left or right channel of this stage, for instance a drum voice made in the rack. Only the other channel is ducked.
* Thr: Level in dB above which the key counts as playing.
* Amt: How far to turn down, up to 60dB. CVable.
* A: Attack in ms. A short trigger also gets the full attack.
* H: Hold in ms.
* Rel: Release in ms.

### Tips
* Kick into the left input, bass into the right: in the right chain, load Input and Ducker, and set Key to In L.
* With a trigger, the kick itself does not need to come into the module.
