# Phatz: design notes

## What it recreates

CamelPhat 3 (Camel Audio, discontinued 2015), the big brother of CamelCrusher. Sources, read 2026-12-12:

- The CamelPhat 3.50 manual (Scribd copy), read in full: modules, controls, signal order, BR MIX, P switches, RANDOMIZE.
- The user's screenshot of the panel, `briefs/Phatz-ref/photo_front.png` (reference only, never shipped).
- The factory patches: downloaded with the user's OK inside the official demo archive and read as data only. Nothing in it was
  run; only preset numbers and names were taken, no code and no artwork; the archive and everything in it were deleted.
- Not checked: TONE3000 for captures.

The manual gives few ranges and no curves. **Unless it says "original" below, a number is our reading, not a measurement.**
The original was never run or heard for this.

## The factory patches

Each preset is 53 floats (0..1) in panel order. What each one is was worked out from the manual, the preset names and the
statistics over every preset in the archive:

| Fields | Meaning | How sure |
|---|---|---|
| 0-6 BP filter, 7-12 distortion, 13-19 MM filter, 20-22 flanger, 23-25 EQ, 26-28 compressor, 29-31 master, 32-43 LFOs, 44-45 pad | panel order | the screenshot's patch (BigBadBeat) decodes to the filter type, LFO target and shape the screenshot shows |
| 14 filter type / 100 | list index | type 3 = the screenshot's "LowPass Fat" |
| 37, 43 LFO rate when synced | `round(rate * 32)`: 33 steps, 32 bars dotted to 1/32 triplet | preset names that state their rate (1D - 4, 1 - 8T, 4D - 16 ...) agree |
| 46 = compressor P, 47 = EQ P | the two P switches | **statistics only** (32 cases to 3); could be the other way round |
| 48-52 | unused | always the same |

`tools/make_factory.py` turns the numbers into `src/phatz_factory.h`. Thirteen patches have a new name because the original's
holds an artist's, product's or character's name, or repeats another patch's (the list is `RENAME` in that script). Only
LEVEL, which is ours, was set per patch.

## Engine (src/phatz_engine.h)

In order: INPUT > BP filter > Distortion > MM filter > Flanger > Magic EQ > Compressor > + BR MIX > WIDTH > VOLUME > MIX >
LEVEL > soft ceiling. This order, and BR MIX going round everything, are the original's.

- **BP filter**: 2-pole high-pass and low-pass, 20 Hz to 20 kHz, Q 0.5 to 8. What it rejects is kept for BR MIX.
- **Distortion**: TUBE and MECH at 4x (49-tap filter, 12 samples round trip), CRUSH 16 down to 3 bits (at 100 % it would
  otherwise silence quiet material), EXCITE adds harmonics above 3 kHz. LOW KEEP (ours) takes the lows round TUBE and MECH.
- **MM filter**: 33 types. Low-, band- and high-pass in eight flavours (Clean, Fat, SVF, K, X, M, 4-pole X, 4-pole M), peak,
  notch, formant, comb + and -, ring, and three distortions driven by CUTOFF and RES. The names are the original's groups;
  how the flavours differ (where they saturate, how far they resonate) is ours. Own envelope follower, 1..500 ms attack,
  10 ms..2 s release.
- **Flanger** 0.1..11 Hz. **Magic EQ**: one low band at 30..270 Hz and a little air. **Compressor**: pushes into a fixed
  ceiling, so quiet parts come up. P on either: more low end; the compressor also gets faster.
- **LFOs**: ten shapes, 23 targets; at DEPTH 100 % the target sweeps its whole range. Synced to the MPC's bar.
- CRUSHER's and the LFO's pow / sin / tan run once per 16 samples.

## Levels

The 403 patches were made for another engine, so each got a LEVEL trim (`tools/fit_levels.py`, -12..+12 dB) that puts it in
the house window against bypass. The results are in the README. RANDOMIZE turns VOLUME down by the drive, resonance and
compression it rolled.

## Patch window, pick-lists, pad

- Patch applies once it has stood still for a moment, so turning the knob does not flicker through every patch; then every
  parameter is reported to the host once (`src/gc_preset_report.h`). State loads never reapply a patch.
- The MPC shows its own menu overlay blank to third-party plugins, so the lists are drawn by the skin and "Open List" says
  which one is up. It is not automatable and always loads closed.
- LINK moves HIGH with LOW and back, keeping the distance. The pad moves the knob each axis points at.

## The face

| The original | Phatz |
|---|---|
| Gold body, navy slanted modules, gold faders, bead rings | kept, drawn as rack hardware: brushed gold, anodised plates let into it, machined knobs |
| Wordmark and camel line drawing | "Greasy Phatz"; the line draws a crate of records |
| Value readout, X/Y controller, L/R output meter | patch name and pad kept; the meter's bars show VOLUME and MIX (a plugin has no cheap way to draw a live meter) |
| Arrows beside lists | a tap opens the list |
| LFO 1 and 2 tabs, P switches, ON keys | kept |

The face's knobs cannot make columns of four, so the Q-Links live on the deck at its right, and on MOD, RACK and PATCH.

## BENT (REV GC-73, heather, a hippo carrying a crate)

See the header of `tools/bent_spec.py` for each bend and where it sits on the board.
