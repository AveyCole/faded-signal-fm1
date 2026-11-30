# Faded Signal FM-1

[Support on Ko-fi](https://ko-fi.com/aveycole) | [Buy Me a Coffee](https://buymeacoffee.com/aveycole)

A hazy, tape-worn synth, groovebox and FX box for the **M-VAVE FM-1**: a port of
[Faded Signal](https://github.com/AveyCole/faded-signal) (New 3DS) built on
[Dinghy](https://github.com/zvenson/dinghy). Integer DSP throughout (the FM-1 has no FPU).

- **Synth:** 8 voices, two engines (ANALOG saw/pulse, or FM: two sine pairs, WAVE = ratio, ENV = FM amount; ENGINE on the FILTER page), 34 factory sounds (12 after Legowelt's "magic DX7" cart) plus 8 user slots, scale-locked keys, arpeggiator, tape age / wow / noise.
- **Groovebox:** 7 tracks (KICK, SNARE, METAL, PERC, HEX, CHORD, FM), up to 64 steps (4 pages of 16), 14 drum kits,
  global swing, p-locks on every step, and the Sequence Genie. HEX and CHORD each keep the sound they were recorded with.
- **Mixer:** per-track volumes, live-keys level and swing on the EDIT page.
- **Drop-in FX:** STUTTER, TAPESTOP, REVERSE, LOWPASS, HIGHPASS, RADIO, LO-FI, WARP, VINYL, GATE, DUB, WASH,
  held or latched from the keys.

## Install

**Easiest:** the [web flasher](https://aveycole.github.io/faded-signal-fm1/) (Chrome / Edge, plug the FM-1 in, press two buttons).

Grab `faded-signal.fwsc` from the [Releases](../../releases) page and install it with the
[FM-1 Firmware Hub](https://thefirmwarehub.com) (Chrome / Edge), or:

```sh
python tools/fm1_install.py faded-signal.fwsc --yes
```

**Going back:** Faded Signal keeps Dinghy's update path, so the Firmware Hub can put the official firmware or any
other FM-1 firmware back on at any time. If something ever goes wrong, hold **OCT-** while switching on to get the USB
rescue (updater only). Your Faded Signal patterns and user sounds are stored on the device and may be lost when you
switch to another firmware. Installing firmware is at your own risk.

## Controls

| Control | Does |
| --- | --- |
| PLAY / REC | start / stop the groove; record live steps |
| SEQ | groove page: KNOBs edit the selected track, SEL for VOL / PAN / PAGES / TEMPO, SEL again for the lane's SPEED (2X, 1X, 1/2, 1/4, 1/8), OCT-/+ flip pages, PRESETS changes the kit (HEX / CHORD selected: that track's own sound) |
| EDIT | mixer: KICK SNARE METAL PERC, SEL for HEX CHORD FM LIVE, SEL again for SWING; the knob you turn is named at the bottom |
| FX | FX page (white keys hold FX, SEL hold/latch, KNOB 1/2 = X/Y); press again for TAPE |
| ARP | arpeggiator on/off (on the groove page: hold 0.7 s to clear the track; holding a step: unlock it) |
| Hold a step + turn a knob | p-lock that step: PITCH, DECAY, COLOR, SHAPE (SEL: VOL, PAN). Locked steps show a dot; tap an on step to remove it |
| GLO (on the groove page) | Sequence Genie (the 3DS version's): SELECT picks a row, any knob sets it, ALGORITHM the track, SAVE generates, OCT- undoes, OCT+ cancels a queued one, GLO back |
| SAVE | save the sound to a user slot (on the groove page: save the groove) |

## Build

**Manual:** [aveycole.github.io/faded-signal-fm1/manual.html](https://aveycole.github.io/faded-signal-fm1/manual.html) ([PDF](docs/faded-signal-manual.pdf)).

See [docs/DINGHY.md](docs/DINGHY.md) for the toolchain; `python tools/build.py` makes `build/faded-signal.fwsc`.

GPL-3.0. Built on Dinghy by zvenson. The DX engine (`firmware/src/fs_dx.h`) is a C port of the DX7 core of [MSFA](https://github.com/google/music-synthesizer-for-android), Copyright 2012 Google Inc., Apache License 2.0. The second core's start-up and job hand-off (`firmware/hal/fm1_cpu1.h`) come from [X0X](https://github.com/charlesvestal/fm1-x0x) by Charles Vestal, after [Melodee](https://github.com/keremimo/melodee) by Kerem Kilic, by way of [SLOOP](https://github.com/andrerezemini/sloop-lab) by Andre Rezemini (GPL-3.0).

## Support
<p align="center">
  <img src="assets/cheddar-butt.jpg" width="260" alt="Gray and white cat yawning among dry oak leaves"><br>
  <em>Cheddar Butt</em>
</p>
<p align="center">
  <a href="https://ko-fi.com/aveycole">Support on Ko-fi</a> | <a href="https://buymeacoffee.com/aveycole">Buy Me a Coffee</a>
</p>
