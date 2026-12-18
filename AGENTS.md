# AGENTS.md: working on OTTer

Instructions for any coding agent (Codex, Claude Code, â€¦) picking up this repo.
Read this file, then `docs/ROADMAP.md` (what is done and what is next), then `docs/BRIEF.md` (the full product brief).

## What this is
OTTer is a JUCE 8 (C++17) VST3 + Standalone plugin: a 3-band upward/downward multiband compressor in the spirit of Xfer OTT.
Its motto: "Over The Top. Under Control." The product goal and all requirements are in `docs/BRIEF.md`.

## Build
- JUCE 8.0.4 is a git submodule at `JUCE/`. After cloning, run `git submodule update --init --recursive`.
- **Windows (local):** run `build.bat` for everything, or `build.bat OTTerTests` for the tests only. It needs Visual Studio with C++ tools, CMake â‰¥ 3.22 and Ninja. Output goes to `build/`.
- **Any platform:**
  ```
  cmake -B build -DCMAKE_BUILD_TYPE=Release
  cmake --build build --config Release
  ```
- **Artefacts:** `build/OTTer_artefacts/Release/VST3/PEPPY OTTer.vst3` and `.../Standalone/PEPPY OTTer.exe`.
- **CI:** `.github/workflows/ci.yml` builds on windows-latest, runs the DSP checks and uploads the VST3.

## Test (always, before committing)
- `build/OTTerTests_artefacts/Release/OTTerTests.exe` runs the DSP checks. It exits non-zero on failure and the last line must read `ALL PASSED`.
- `OTTerTests --shot docs/screenshot.png [--nerd]` renders the editor offscreen. Look at the PNG after every UI change.
- `OTTerTests --shot out.png --scale 0.75` renders the window resized, the way a user would resize it.
- `OTTerTests --svg out.png <width> file.svg` previews an SVG with the JUCE renderer.
- `OTTerTests --vs-ott "C:/Program Files/Common Files/VST3/OTT.vst3" dev/vs-ott` measures against the real OTT, if it is installed. This is local only; CI has no OTT.
- Add a check to `tests/OTTerTests.cpp` for every DSP change. Never weaken an existing check to make it pass.

## Layout
| Path | What |
|---|---|
| `Source/PluginProcessor.*` | parameters (APVTS), presets, signal flow, latency, meters |
| `Source/dsp/Dsp.h` | FIR design, delay, band compressor, soft clipper |
| `Source/PluginEditor.*` | lays out the UI components |
| `Source/ui/` | Theme (colour/type tokens), Layout grid, LookAndFeel, Widgets, BandMeter, Header, NerdZone |
| `assets/OTTer-mascot.svg` | the mascot (embedded via BinaryData) |
| `tests/OTTerTests.cpp` | headless DSP checks + screenshot/SVG tools |
| `docs/` | brief, roadmap, design + engineering docs |

## Hard rules
1. **Parameter IDs are frozen** (`otter::pid` in `PluginProcessor.h`). Never rename or remove one; it would break automation, presets and saved projects. Add new parameters with new IDs. If a meaning changes, migrate it in `setStateInformation`.
2. **Real-time safety in `processBlock`:** no allocations, locks, file IO, logging or FIR design. Prepare everything in `prepareToPlay` or on the message thread and hand it over atomically.
3. **The mascot is finished artwork owned by the user.**
   - Never redraw, recolour or edit `assets/OTTer-mascot.svg`; it must stay byte-identical (`.gitattributes` disables line-ending conversion).
   - The header hides the `orange-emphasis` group at load time, at the user's request.
4. **Branding:**
   - Dark charcoal UI, cyan only for signal/value information, orange for brand, interaction and accents (never lime/green).
   - No filler slogans or taglines in the UI.
   - All UI text is English.
5. **Honesty:**
   - Never claim parity with OTT, or any measurement, that a test did not produce.
   - Say which of these each thing reached: implemented, compiled, tested, measured or auditioned.
6. Keep the main UI as simple as OTT: six knobs and three band meters. Advanced features go in the Nerd Zone.
7. Work in small, tested milestones. Commit after each one with a clear message, and update `docs/ROADMAP.md` and `docs/CHANGELOG.md`.

## Current state (keep this short; details in docs/ROADMAP.md)
- **Working and tested:**
  - linear-phase FIR crossovers (HQ 4095 taps, Lite 1023) with exact reconstruction (MID = delayed input âˆ’ LOW âˆ’ HIGH)
  - LR4 "Classic" mode
  - up/down band compressor, auto gain (1 s RMS), M/S, delta, soft clipper, presets, Certified Otter Mode
  - **"OTT Model" dynamics engine** (default; `Source/dsp/OttModel.h`): an independent C++ port of Faust `co.xfer_ott` (MIT). 1.0 projects migrate to "Legacy (v1.0)".
  - Measured against the real OTT 1.37 via `OTTerTests --vs-ott` (`docs/measurements/`).
  - Scalable window (60â€“250 %).
  - 57 checks
- **Not yet done:** everything in `docs/BRIEF.md` phases 1â€“23 beyond that. Start at the first unchecked item in `docs/ROADMAP.md`.
