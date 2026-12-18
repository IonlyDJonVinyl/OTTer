# Changelog

## 1.1.3 (2026-12-18)
- Renamed the plug-in to **PEPPY OTTer** under the PEPPY vendor name so it groups with the other PEPPY plug-ins in DAW plug-in lists. The plug-in ID and all parameter IDs are unchanged.
- New instances open at 76% of the design size (505 x 470) instead of 664 x 618. A window scale stored in a project is kept when it is loaded.

## 1.1.2 (2026-12-17) (2026-12-17)
- Fixed excessive treble lift in Linear Phase HQ and Lite when a quiet high band sits above strong upper mids. **Nerd Zone â†’ Detection â†’ FIR High Guard** is on by default for new OTT Model instances and factory presets. The detector follows each serial stage without changing the FIR audio filters or latency.
- Projects saved through 1.1.1 and their A/B slots reopen with the guard off. Switch it on to try the correction. Classic and Legacy retain their original behavior. All previous parameter IDs and indices are preserved.
- Added a [51-case comparison with Xfer OTT 1.37](measurements/fir-high-guard.md) and regression tests for automation, sidechain, lookahead and project recall.

## 1.1.1 (2026-12-17)
- Enlarged and centred the Instances knob in the Nerd Zone page.

## 1.1.0 (2026-12-17)
- Added **Instances** in the Nerd Zone: one 1-20 knob that repeats the active band dynamics in series, so the signal passes through up to twenty copies of the current OTTer dynamics, gain law and protection state. Both engines, mono/stereo and Mid/Side are supported. Saved states recall it and Init resets it to one.

## 1.0.1 (2026-12-17)
- The plugin is now listed under the PEPPY vendor name instead of Otter Collective.

## Unreleased
- Added a GitHub release check. The OTTer version button in the header queries the public releases feed and shows an in-editor notice with a release link when a newer stable release exists.
- Added CI packaging for Windows x64 and universal macOS (arm64 + Intel) VST3 and standalone builds.
- Added isolated feature timing and Windows process memory measurements. Expanded the VST3 smoke test and added local RMS-matched renders for OTT 1.37 listening comparisons.
- Added optional serial multi-instance benchmarking and a Windows Debug CRT callback heap check. Published local benchmark results and heap coverage.
- Added an optional Xfer OTT 1.37 static fit, measured against the installed VST3. The 1.3.1 model remains the default.
- Added bounded Adaptive Noise Guard, Hard and Saturation output curves, and grouped Nerd Zone pages.
- Added opt-in 3 ms dynamics lookahead. It advances band detection relative to audio and tracks latency in Mix, Delta and bypass.
- Added an optional Clean split for Classic. It uses two complementary first-order filters and morphs both the wet crossover and its dry reference over 50 ms without changing crossover latency.
- Added an optional stereo-linked output limiter with a sample ceiling and Instant or 3 ms Lookahead. The limiter defaults to Off and preserves aligned Mix 0%, host bypass and internal bypass.
- Added an optional mono or stereo detector sidechain to the OTT Model. The host aux bus defaults disabled, and unconnected or disabled buses preserve the internal detector.
- Added live host and signal diagnostics to the Nerd Zone Lab.
- Added Classic, Clean, Punchy and Absolutely Cooked dynamics starting points plus three factory presets. Characters preserve crossover, Mix and output routing.
- Added persistent A/B settings, copy, parameter Undo/Redo and optional RMS matching. Comparison and preset changes ramp through aligned dry audio. Stop playback for changes that affect latency.
- Added custom upward/downward knees, maximum branch reduction and Mid and Side trim. The custom span stays within Threshold Gap. Zero keeps native processing.
- Added an OTT Model Detection page with per-band Model, Peak, RMS and Hybrid selection and optional program-dependent Adaptive Release. The Time control still determines the nominal release. Legacy (v1.0) retains its own detector and timing.
- Added Sub Protect in the Nerd Zone. Apply less dynamics and makeup to the lowest part of LOW, with at most 9 dB of steady downward-gain restoration and no added latency. Defaults to 0%.
- Added opt-in --bench for whole-processor callback timing and separate FIR control rebuild timing. Hardware timing stays outside CI pass criteria.
- Optional 2x, 4x and 8x output clipping with aligned Mix, Delta and bypass. The 1x default preserves the original soft clipper and latency. Higher rates reserve 32 samples even when Clip is off.
- Individual threshold edits notify only their own host automation lane. Auto Gain ignores muted wet output while still measuring heavy attenuation.
- Replaced gain trails with labelled peak values on hover. The white marker is the band output peak before solo or mute. The detector hold marker appears after a 1 dB fall.
- New per-band Depth and bypass controls, with 20 ms dynamics ramps and 2 ms solo/mute fades. Legacy branch changes still follow its combined gain release.
- Added a smoothed Stereo Link control to Routing & gain. The OTT Model uses shared mean-square detection at full link and Legacy retains its peak link.
- Added editable per-band Up, Down and Gap controls and linked dragging between meter edges. The display follows the clamped threshold order used by the detector.
- Bypass ramps to the original delayed signal. Delta subtracts the crossover-matched raw reference from wet after gain and clipping, scaled by Mix. Legacy Depth interpolates the reference too. States before v3 retain the original Delta order.
- Added adaptive and learned RMS gain matching, a freeze switch and applied compensation readout. The dry reference follows input trim. Measurement precedes compensation, manual output trim, clipping and Mix.
- Independent 20 ms Mix and dry-source ramps. Original Dry is latency-aligned pre-trim input. Phase-Matched Dry follows the two Classic allpasses. Wet includes gain compensation, output trim and clipping.
- Punch Protect compares fast and slow per-band power. It temporarily relaxes up to half of downward reduction, capped at 6 dB. Amount defaults to zero. Onset threshold and recovery are adjustable.
- Added Noise Guard, floor, transition and independent lift limit to the Nerd Zone. Version 3 restores absent parameters to defaults on older project recall.
- Prepared paired FIR banks off the audio thread, with atomic handoff, history warmup, a 50 ms fade and a private partitioned convolution engine. Repeated the crossover matrix.
- Replaced the detector-to-output estimate with measured dynamics gain. Editor captures use processed audio and opening an editor discards stale peaks.
- Added impulse, band and sum response tests at six rates and three cutoff pairs. Prepare installs initial FIRs before processing so offline renders start with the correct split.
- Added median, p95 and maximum gain error to the static Classic vs Faust regression. Classic warm-up still processes all 60 blocks without waiting for unused FIRs.
- **Scalable window.**
  - Drag the corner, or let the host resize it, from 60 % to 250 %. The aspect ratio is fixed and follows the Nerd Zone.
  - The whole UI is scaled as vector graphics, so it stays sharp at any size.
  - The scale is saved with the project.
  - Code: `OTTerView` (design size) inside `OTTerEditor` (scaling).
- **Measured against the real OTT 1.37.** Hosted VST3 harness: `OTTerTests --vs-ott`. Results in `docs/measurements/`.
- **New default dynamics engine: "OTT Model".** An independent C++ implementation of the measured OTT 1.3.1 model from the Faust libraries (MIT).
  - Changes in behaviour:
    - mean-square stereo-linked detection, with the model's soft knees, upward cap and gain floor
    - Depth scales the compression and its makeup instead of acting as dry/wet
    - Time follows OTT's release law and shows as 0-1000 % (100 % default)
  - **New parameter `engine`.**
    - Projects saved with 1.0 load with `Legacy (v1.0)` and sound as before.
    - New band defaults match the model: thresholds, attack, release, 0 dB band gains; the low crossover is 88.3 Hz.
  - **Presets.** "Subtle Otter" and "Hi-hat Sizzle" got lower output gain to stay below 0 dBFS with the model's makeup.
  - **New checks:** port fidelity, static curve through the plugin, no hidden noise-floor fade, release vs sample rate, state migration, Time text.
- **Repo is GitHub-ready.**
  - Added `.gitignore` and `.gitattributes`; the mascot SVG is kept byte-identical.
  - JUCE 8.0.4 is now a submodule.
  - Added a CI workflow (Windows: build, DSP checks, VST3 artefact).
  - `build.bat` now finds Visual Studio by itself.
- **Agent handoff.** Added `AGENTS.md` and `CLAUDE.md`, `docs/BRIEF.md` (the full product brief) and `docs/ROADMAP.md`, which includes a code audit.
- **Header.** Removed the subtitle; the wordmark is centred in the free space next to the mascot.

## 1.0.0 (2026-12-14)
- **First build.**
  - 3-band up/down compressor.
  - Linear Phase HQ/Lite and Classic crossovers.
  - Auto gain, M/S, delta, clipper, presets, Certified Otter Mode.
  - Nerd Zone.
