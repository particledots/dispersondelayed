# Changelog

## 0.1.0 — milestone 1 of 1, finished 2026-12-22

- Tested in Logic by Bryn on 2026-12-22, commit f13a1f0, all passed in one round. M4 Mac mini: all nine test steps. Intel Mac:
  installing, first load, saving and reopening, Total Breakdown at Quality 8x.
- Build: Actions run 51203513677, all jobs green. Engine self-test 168 checks (Linux, Apple Silicon, Intel code), plugin-layer
  check 213 checks, none failed; auval passed (Apple Silicon and Intel code); pluginval strictness 5 passed (AU and VST3).
- First build. AU (`aufx` / `Dsdl` / `Pdot`) and VST3, universal binary (Apple Silicon and Intel), macOS 11 or newer, ad-hoc
  signed. In Logic: Audio Units > particledots > Disperson Delayed.
- Three paths, each a band-pass filter into its own delay with feedback, Level, Pan and an on / off lamp. Filter range, Q and
  the feedback's place follow the module's schematic.
- Normal (clean) and Broken (a model of the one-bit delay chip) for each path, with a shared Damage knob.
- Movement for every Freq and Delay: two LFOs with tempo sync and Spread, and an input follower, all through a slow-light Lag.
- Tempo-synced delays, Feed Sum / Split, F/back into Delay or Filter, Sharpness, Mix, Out, an always-on output limiter,
  Quality 2x / 4x / 8x.
- 13 presets, level matched. They never change Quality.
- The complete control list (54 controls), stored in `check/golden/layout-0.1.0.txt`.
- The panel as approved (draft 2, 2026-12-22), 1000 x 692 units, Zoom 75% to 200%.
