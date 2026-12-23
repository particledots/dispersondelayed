# Disperson Delayed

An original AU / VST3 audio effect for Logic Pro: three band-pass filters side by side, each feeding its own delay,
inspired by the Nonlinearcircuits Dispersion Delay (concept Lucas Abela). It is not a copy, contains no Nonlinearcircuits
artwork, and is not affiliated with Nonlinearcircuits. The module is analogue electronics and delay chips; its published
build guide and schematic were used only to understand how it behaves.

In Logic: **Audio Units > particledots > Disperson Delayed** (an audio effect: put it in an Audio FX slot, mono, mono to
stereo, or stereo). The name is a play on "this person".

Status: **finished. 0.1.0 (milestone 1 of 1) tested in Logic on both Macs on 2026-12-22: works.**
**0.1.1 (Sharpness read-out fix) tested in Logic on the Intel Mac on 2026-12-23: works.**

## Installing

Unzip the `DispersonDelayed-macOS` package and double-click `Install-Unofficial-Plugin.command` (it asks for your Mac
password once and installs the AU). `INSTALL.txt` in the package has the manual steps too. Universal binary (Apple Silicon
and Intel), macOS 11 or newer, ad-hoc signed.

## What it does

```
track ─► Feed ─┬─► filter 1 ─►(+)─► limiter ─► delay 1 ─┬─► Level ─► Pan ─┐
               │              ▲──────── F/back ◄────────┘                 │
               ├─► path 2 (the same)                                      ├─► Mix ─► Out ─► limiter ─► out
               └─► path 3 (the same)                                      │
track ────────────────────────────── dry ─────────────────────────────────┘
```

| Control | What it does |
|---|---|
| Path 1, 2, 3 lamps | Each path on or off. A path switched back on starts with an empty delay. |
| Freq | The band-pass filter, 30 Hz to 16 kHz. |
| Move and its menu (beside Freq) | Moves the filter from LFO 1, LFO 2 or the Follower (the input's loudness), up to 4 octaves each way. |
| Delay | 30 ms to 2 s. With **Sync**, a note of Logic's tempo from 1/32 to 1 bar; one longer than 2 s falls back to the longest that fits. |
| Move and its menu (beside Delay) | Moves the delay time, up to 2 octaves each way (always between 10 ms and 3 s). To the minus side a louder input or a rising LFO shortens it, as on the module. |
| Normal / Broken | **Normal**: a clean delay. **Broken**: a model of the module's delay chip (below). Switching cross-fades. |
| F/back | How much of each repeat comes back. The very top is endless; a limiter in every loop keeps it from running away. |
| Level, Pan | Each path's level (0 dB at about 2:00, +12 dB at full) and place. |
| Feed | **Sum**: every path gets left + right. **Split**: path 1 gets the left, path 2 both, path 3 the right. |
| Sharpness | How narrow the three filters are. 12:00 is the module's own (Q 5). |
| Lag | How slowly the filters and delay times settle: quick up, four times slower down, like the module's light sensors. |
| Damage | How badly the Broken delays break down. 0: the chip works, only grainy. Up from there: its clock slips, it stalls, repeats scraps of its memory and forgets bits. It always recovers. Dimmed while no path is Broken. |
| F/back into | **Delay** (the module's way): each repeat keeps its tone. **Filter**: each repeat passes the filter again and gets narrower. |
| LFO 1, LFO 2 | Rate 0.01 to 20 Hz, or a length from 8 bars to 1/32 with Sync (locked to the bar while Logic plays). Seven shapes. **Spread** sets the paths apart, up to a third of a turn each. The random shapes repeat with the song when synced. |
| Follower | Gain and Speed of the loudness reading. |
| Mix | Dry and paths, both at full in the middle. 0: only the dry sound. 100%: only the paths, as the module. |
| Out | Output level. The last limiter is always on: untouched below -3 dB, never above -0.2 dB. |
| Quality | Oversampling 2x / 4x (default) / 8x, halved at 88.2 and 96 kHz and quartered at 176.4 and 192 kHz. Changing it fades out and in and empties the delays. The latency is the same at every setting. |
| Zoom | Window size 75% to 200% (saved with the project). |

A changing delay time bends the pitch and never plays backwards, because the delay is a fixed memory whose clock changes
speed.

**The Broken delay** follows what the PT2399 chip's data sheet describes: 44,000 one-bit cells with an adaptive delta coder,
read by a clock that slows down as the delay gets longer. So long delays get grainy and dull by themselves (at 2 s the clock
is only 22 kHz). For delays under about 115 ms the clock stops at 384 kHz and fewer cells are used, to save CPU.

### Factory presets

In Logic's preset menu and on the panel. They never change Quality (or Zoom). All except Init are level matched: averaged
over pink noise, a drum loop and a bass line they come out as loud as the dry sound, within 1 dB (checked on every build).

Init, The Module, Three Clean Echoes, Slow Light, Dub Filter, Follow the Hits, Triplet Ladder, Endless Choir, Tape Seasick,
Bad Radio, Stutter Box, Zipper Rain, Total Breakdown.

## The panel

The gold "sections" look of the particledots plugins: colours, fonts and drawing helpers copied unchanged from Anamnesis
0.3.1's `Style.h` under this plugin's own namespace. 1000 x 692 units at 100%.

- Each path reads left to right: the filter's curve as it is now (the gold tick is where Freq points), the sound inside the
  delay (newest on the left; coarse steps in Broken), and the level lights (3 dB each).
- The gold lines are the true signal path. The feedback line runs to the front of the filter when F/back goes there.
- A control that does nothing at the moment is dimmed.
- The fixed artwork is drawn once into a stored picture, and again only when something in it changes. 30 times a second only
  the live parts are redrawn. Nothing is drawn while the window is closed.

## From the module to the plugin

| Module | Plugin |
|---|---|
| in1, in2, in3 | Feed |
| FREQ | Freq |
| CV FREQ and cvF1-3 | Freq's Move and its menu |
| DELAY | Delay |
| cvD1-3 | Delay's Move and its menu |
| F/BACK | F/back |
| out1, out2, out3 | each path's Level, Pan and lamp |
| out all | the three paths together (Mix at 100%) |
| the optional "$" resistors | Normal / Broken and Damage |

**Confirmed from the schematic** (page 4 of the build guide): the filter's range with the suggested light sensors (about
32 Hz to 16 kHz), its Q of 5 and equal peak level at every frequency, feedback joining after the filter and separate for each
path, CV FREQ as a plain amount, positive CV raising the filter and shortening the delay, the chip's second smoothing filter
left unused, no dry sound in the module's mix.

**This version's choices, not the module's**: everything under Movement, Lag's times, Sharpness, F/back into Filter, Damage and
what it does, tempo sync, Split, Level, Pan, Mix, the limiters, clockwise Delay being longer, and Sum on first load (the gold
bars on the module's panel suggest in1 feeds in2 and in3 when they are empty; the schematic does not show the jacks).

Pitch Snap and the scales are not included: the filters are too broad and move too slowly to sound in tune.

## Controls and codes

All 54 controls were fixed in 0.1.0 (ids, order, ranges, menus), so automation and saved projects never break. They are
listed in `check/golden/layout-0.1.0.txt`, which every build checks. Anything new is added at the end.

AU type `aufx`, plugin code `Dsdl` (used by no other particledots plugin), manufacturer `Pdot`, bundle id
`com.particledots.dispersondelayed`, internal name `DispersonDelayed`.

## Later (ideas, not built unless asked)

- A side chain for the Follower or the paths.
- Feedback from one path into another.
- Stereo inside each path.
- Separate outputs to Logic for the three paths.

## How it is built and checked

GitHub Actions builds everything; nothing is compiled on a Mac by hand. Every push runs:

1. **Engine self-test** (`engine/tests`, plain C++; on Linux and on the Mac runner): the filter against the schematic's
   frequency, Q and level at 44.1 to 192 kHz; delay times to a tenth of a sample, free and synced; pitch bend and no clicks
   while a delay moves; feedback into the delay and the filter; endless for a minute; five minutes of full-scale noise with
   everything at full in both modes; the chip's grain, delay time, silence, breakdowns and recovery at five Damage settings;
   Mix 0 as the exact dry sound; Feed, Pan, Level; the LFOs' shapes, Spread and song sync; the Follower and Lag; every switch
   and knob thrown without clicks; block sizes; random automation of everything at seven sample rates; the first-load sound;
   the presets' levels. **CPU, with a hard limit for the heaviest setting at 48 kHz: 2x under 8%, 4x under 12%, 8x under 24%
   of one core.**
2. **Plugin-layer check** (`check/`, `DispersonDelayedCheck`): the control list, saved projects, hosting like Logic, the real
   latency, Logic's tempo and bar, the panel at five zoom sizes (the title in the drawn pixels, every text, every value and
   menu entry, no overlaps, dimming, the flow lines, the stored artwork, the live areas, the drawing cost), the presets,
   heavy automation, and every read-out (no number
   with more than 2 decimals or 4 digits). It also draws the `panel-pictures` download.
3. **macOS build**: AU and VST3, universal, ad-hoc signed; Apple's **auval** (Apple Silicon and Intel) and **pluginval**
   (strictness 5, AU and VST3). Any failure makes the build red. Then the package with the shared installer and INSTALL.txt.

Layout: `engine/` (the sound: plain C++17, no JUCE, reusable), `plugin/` (the AU / VST3 wrapper, controls, panel), `check/`,
`tools/install/` (the shared installer, unchanged).

## Reused code (all from particledots repos)

- **Anamnesis**: the repo layout, README and CHANGELOG style, installer, `Style.h`, the fonts, the cubic delay reading, the
  loop limiter (there from Mimic-Phon).
- **MODUQUAD**: the filter form (state-variable, zero-delay feedback), the oversampling, the LFO shapes and tempo lengths, the
  follower, the preset system with level matching, the panel's knobs, switches and menus, and the check program's structure.
- **Fourarea**: the workflow with auval and pluginval as hard gates.
- **New**: the clocked delay, the one-bit chip and its breakdowns, the slow-light movement with Spread, the three-path routing,
  the presets and the panel layout.

Fonts: Space Grotesk and Marcellus (SIL Open Font License, licences in `plugin/Fonts/`), both built into the plugin.

## Test results

**Milestone 1 (0.1.0), 2026-12-22: works.** Tested by Bryn in one round, commit f13a1f0, Actions run 51203513677 (all jobs
green; auval passed as Apple Silicon and as Intel code; pluginval strictness 5 passed for AU and VST3).

- **M4 Mac mini** (macOS Tahoe, Logic Pro 11.2.2), all nine steps passed: installing, the panel as in the approved draft;
  moving echoes on first load with the panel following; Three Clean Echoes staying on the beat through a tempo change; Freq and
  Delay sweeping smoothly; F/back at full staying under control; The Module with Damage from 0 to 100% ("it totally
  disintegrates - fun"); no preset much louder or quieter than the others; Zoom 75% and 200%; settings and zoom coming back
  after saving and reopening the project.
- **Intel Mac** (macOS 12.7.8, Logic Pro 10.7.8), no issues: installing, the panel, first load, saving and reopening, and Total
  Breakdown at Quality 8x.

**0.1.1, 2026-12-23: works.** Tested by Bryn on the Intel Mac (macOS 12.7.8, Logic Pro 10.7.8) in one round, commit 4bbf6bb,
Actions run 51332827851 (all jobs green). All four steps passed: installing; Endless Choir reading Q 13; one decimal below
Q 10 and whole numbers from Q 10 up, under the knob and in its pop-up; no long number for Sharpness in Logic's Controls view.
