# Phatz

![Phatz](docs/screenshots/phatz.png)

A fattening multi-effect for Akai MPC standalones, recreating the panel, the signal order and the factory patches of a
much-loved one of the 2000s (CamelPhat 3). The big brother of our Crushz. A GreasyCratez recreation: our own code and our own
drawing, no brand, logo or artwork of the original in the plugin, and not connected with its makers.

BP Filter > Distortion > MM Filter > Flanger > Magic EQ > Compressor > Master, with two LFOs, an envelope follower and an
X/Y pad over them.

- uid `Phtz`, version 0.1.1, effect (stereo in / stereo out), BENT rev GC-73 (heather board, a hippo in the copper).
- Needs MPC OS 3.10.1 or later with External Plugin Support on (Preferences > Enhancements (Beta)). On the MPC Sample it
  runs as Knob FX (see below). Effects only: there is no MIDI in or out.

## Controls

- **BP Filter** LOW and HIGH faders, a resonance for each, **LINK** (they move together) and **BR MIX**: what the filter cuts
  off goes round every other module and comes back in here. Distort only the middle, keep the clean lows.
- **Distortion** CRUSHER (16 down to 3 bits), MECH (hard), TUBE (soft), EXCITE (added top end).
- **MM Filter** 33 types (low / band / high-pass in eight flavours, peak, notch, formant, combs, ring, three distortions),
  CUTOFF, RES, an envelope follower (ATT, REL, ENV) and its own MIX.
- **Flanger** AMOUNT, RATE. **Magic EQ** AMOUNT, TUNE (one low band, 30 to 270 Hz). **Compressor** AMOUNT, RELEASE. The small
  **P** keys make the EQ or the compressor fatter.
- **LFO 1 / 2** ten shapes, 23 targets, DEPTH, RATE; synced (32 bars to 1/32 triplet) or free (0.05 to 50 Hz).
- **X/Y pad** each axis turns a knob you pick, LFO depths and rates too.
- **Master** VOLUME, MIX; its ON is the whole box (off = bit-exact dry). Every module has its own **ON** key.
- **RANDOMIZE** rolls the modules that are on and turns VOLUME down when it rolled something loud. The arrows step patches.

Ours, on the RACK page: **INPUT**, **LOW KEEP** (keeps the lows out of TUBE and MECH), **WIDTH**; **LEVEL** is parameter 0.

Lists (filter type, targets, shapes) open on a tap and close when you pick something or tap beside them.

## Pages and Q-Links (MPC Key 61)

Function keys: **PANEL**, **MOD**, **RACK**, **PATCH**, **BENT**. Q-Links are vertical columns of four, read top to bottom:

| Page | Q-Links 13, 9, 5, 1 | 14, 10, 6, 2 | 15, 11, 7, 3 | 16, 12, 8, 4 |
|---|---|---|---|---|
| PANEL | Crush, Mech, Tube, Excite | Cutoff, Res, Env, MMF Mix | EQ Amount, Comp Amount, Volume, Mix | |
| MOD | LFO 1: Target, Shape, Depth, Rate | LFO 2: the same | Attack, Release, Env, Type | X Target, Y Target, Pad X, Pad Y |
| RACK | Low, High, Low Res, High Res | Flg Amount, Flg Rate, EQ Amount, EQ Tune | Comp Amount, Comp Release, EQ Phat, Comp Phat | Input, BR Mix, Low Keep, Width |
| PATCH | Patch, Volume, Mix, Level | | | |
| BENT | Drunk, Stuck, Growl, Regen | Gulp, Droop, Chain, BEND | | |

Program Mode Q-Links: the PANEL columns, plus LFO1 Depth, LFO1 Rate, Pad X, Pad Y.

## Patches (419)

PATCH has every patch as a touch key on 17 shelves; the Patch knob, the arrows and the MPC's own PRESET menu load them too. A
loaded patch moves every knob. Opening a saved project never reloads the patch over your edits.

- **Ours** (16): Init, Flat, Drum Butter, Sub Bloom, Dusty Crate, Breathing Room, Slow Tide, Touch Funk, Vowel Dancer, Late
  Night Radio and six Bent ones.
- **The original's 403**, with the same knob and switch positions: Bass, Drums, Guitar, Mix, Pads, Rhythm, FX, Synth, Vocals.
  Thirteen have a new name, because the original's holds somebody's or some product's name or repeats another patch's.

The knob positions are the original's; what each position does is our reading of the manual. Expect the same recipe and the
same character, not an identical sound. Only LEVEL was set per patch, so they sit at about the same loudness.

## BENT (REV GC-73)

All inert while BEND is down (bit-identical, tested). Drunk: the LFO clock stumbles. Stuck: two data lines soldered high.
Growl: the filter turns its own volume. Regen: the flanger's feedback past its stop, flanger on or off. Gulp: the compressor
hears the past. Droop: loud moments pull the supply down. Chain: Stock, Reverse, EQ 1st.

## MPC Sample (Knob FX)

shortName `PHATZ`. On the MPC Sample there is no screen: these six are the whole plugin; everything else stays at Init.

| Knob | Normal | SHIFT |
|---|---|---|
| 1 | Tube | Mech |
| 2 | EQ | Cutoff |
| 3 | Comp | Mix |

## How it works, and what is measured

See `docs/DESIGN.md`. Measured offline by `tests/dsp_test.cpp` and `tests/patch_test.cpp` (all pass): Master off bit-exact;
Bend off bit-identical; all 33 filter types stable; distortion 4x oversampled, aliases 33 dB down on a 5 kHz tone with TUBE
and MECH full; synced LFOs on the beat; no sound left 5 s after the input stops, even with every bend full up.

Levels (house level check, plucked saw and pad against bypass, mean of the two): Init -0.6 dB; 403 of the 419 patches between -5
and +4 dB, 13 up to +5.9 dB, and three quiet ones (Lo n Deep -13.4, GRAINadd -8.3, Long Sweeper -8.1: their filters leave
little of those two sounds). Peaks at most 0.95.

## CPU and memory

About 1.2 % of one core of this PC for Init, 2.0 % with everything and every bend on; the MPC is slower and has not been
measured. Nothing is allocated, locked, logged or read from disk in `process()`; no threads. The oversampler delays the wet
path by 12 samples (the dry path of MIX is delayed to match; bypass is not delayed).

## Not implemented / our reading

- The original was never run or measured for this: ranges, curves and timings are our reading of its manual.
- Which of the two P switches a factory patch means was worked out from statistics and could be the wrong way round.
- No output level meter: the two bars in the display show VOLUME and MIX.
- No user patch saving inside the plugin (save with your MPC project).

## Status

0.1.0 (2026-12-12): built and tested offline only (`python tools/build_all.py`, desktop build and snapshots on Windows).
Installed on an MPC
Key 61 the same day; **not yet heard or seen there.**
0.1.1 (2026-12-13): logo swap only; built and checked offline, not installed.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez) and [mpcplug.com](https://mpcplug.com).
The plugins are free. [Leave a tip](https://ko-fi.com/greazy).

## Licence

MIT licence. Copyright (c) 2026 GreasyCratez. No third-party DSP code; Barlow Semi Condensed, Montserrat, Archivo Black and
Sedgwick Ave (OFL, licences in `tools/fonts/`) are used for the skin art.

## Changes

* **0.1.1** (2026-12-13): the Greasy.wtf mark replaces the old crate logo: lettered "Greasy" on the name plate, the whole mark on the right plate and in the BENT legend.
* **0.1.0** (2026-12-12): First build.
