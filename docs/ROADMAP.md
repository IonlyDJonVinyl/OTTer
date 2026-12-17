# OTTer roadmap

The full requirements are in [`BRIEF.md`](BRIEF.md). This file tracks what is done, what is next, and what the code audit found.
Status words:

| Word | Meaning |
|---|---|
| implemented | the code exists |
| compiled | it builds |
| tested | an automated check passes |
| measured | numbers come from a test run |
| auditioned | a human listened to it |

## Maintenance after 1.1.1

- [x] **1.1.2 · FIR High Guard.** Correct excessive HIGH gain in Linear Phase HQ and Lite. Tested state migration, serial processing, live cutoff changes, sidechain and lookahead. [Measured against the installed Xfer OTT 1.37](measurements/fir-high-guard.md) at 44.1, 48 and 96 kHz. Listening acceptance on the reported source remains open.

## Baseline (v1.0, before the DSP overhaul)
- [x] **3-band split, three crossover modes.** Linear Phase HQ (4095 taps @48k), Linear Phase Lite (1023 taps) and Classic (LR4 with allpass alignment). *Tested:* the linear modes null at −156 dB and report latency 2047/511; Classic reports 0 ms latency.
- [x] **Up/down band compressor.** Per-band thresholds, amounts, attack, release, gain and solo.
- [x] **Auto gain.** 1 s RMS, dry vs. processed. *Tested:* within ±0.05 dB on noise.
- [x] **Signal options.** M/S, delta, soft clipper.
- [x] **Presets.** Seven presets plus Certified Otter Mode (snapshot and restore). *Tested.*
- [x] **UI.** Header with the user's mascot SVG, six knobs, three band meters with draggable thresholds, Nerd Zone.
- [x] **Scalable UI.** 60–250 %, fixed aspect ratio, saved in the state. *Tested:* save/restore. Checked in renders at 75 % and 150 %.
- [x] **GitHub-ready.** `.gitignore`, `.gitattributes`, JUCE as a submodule, CI (`.github/workflows/ci.yml`), `AGENTS.md`.

## Historical audit of v1.0 (before the milestones below)
These are findings from reading `Source/dsp/Dsp.h` and `Source/PluginProcessor.cpp`. Each must be confirmed by a test before it is fixed.

1. **Fixed in the OTT Model engine; Legacy keeps the old behaviour. Depth was a dry/wet crossfade** (`dry + depth·(wet − dry)`), but the brief requires Depth ≠ Mix.
   - In Classic mode the dry path is not phase-matched to the LR4/allpass-rotated wet path, so Depth below 100 % comb-filters around the crossovers.
2. **The detector is a peak follower on max(|L|,|R|).** The reference uses stereo-linked mean-square detection.
3. **The curve is fixed at 30:1 down and 3:1 up, with +30 dB maximum boost.** This is not derived from the reference.
4. **Classic has hidden enhancements that cannot be switched off.**
   - A noise-floor fade at −80…−100 dB.
   - Asymmetric gain smoothing: gain drops instantly and only rises at release speed.
   - The brief requires Classic to be the unmodified baseline, with such features switchable.
5. **Time scales attack and release equally** (0.1×…10×). The reference ties Time mainly to release.
6. **Delta is output − original dry.** In Classic mode it therefore contains crossover phase rotation, not just dynamics.
7. **Band solo switches hard** with no smoothing, so it can click. **Mode switches reset the filters**, so they can click.
8. **No true Mix, Noise Guard switch, Punch Protect, Stereo Link amount, branch bypass, mute, true bypass or A/B yet.**

## Next milestones (in order; see BRIEF.md phase 22)
### P0: correctness
- [x] **Phase 1 (source study).** Faust `co.xfer_ott` studied and pinned at `c0af057`; licence MIT (see `THIRD_PARTY_NOTICES.md`). `OTT_REFERENCE_ANALYSIS.md` is written.
- [x] **OTT Model engine** (`Source/dsp/OttModel.h`, parameter `engine`, default).
  - Mean-square stereo-linked detection, the model's knees, cap, floor, Time→release law and depth-dependent makeup. No hidden enhancements.
  - Old 1.0 states migrate to `Legacy (v1.0)`.
  - *Tested:* the port matches an independent transcription of the Faust code within 0.01 dB (24 cases). The static curve through the whole plugin is within 0.12 dB of the model. The release is independent of sample rate (296.3 vs 296.5 ms).
  - *Measured* against the real OTT 1.37: see below.
- [x] **Measure against the real OTT.** `OTTerTests --vs-ott <OTT.vst3> <dir>` hosts the real OTT (1.37 on the dev machine) and compares. Results: `docs/measurements/vs-ott-1.37.md`.
  - *Measured,* static curves: median 0.26, p95 0.94, max 1.97 dB.
  - *Measured,* burst-test envelope at default: median 0.20 dB, level +0.18 dB.
- [x] **Optional OTT 1.37 static fit.** [Measured on the installed VST3](measurements/ott-1.37-fit.md) with held levels and settings. The 1.3.1 calibration remains the default.
- [x] **Reference comparison harness.** Static transfer curves, OTTer vs. a reference implementation, with median, max and p95 error.
  - Measured absolute gain error against the independent Faust transcription at 48 kHz, 42 points across three solo bands and two Depth settings. Median 0.02047 dB, nearest-rank p95 0.06646 dB, maximum 0.11429 dB. The optional 1.37 static fit was measured separately on the owner machine, as linked above.
- [x] **Crossover measurements.** Magnitude, phase, group delay and reconstruction at several sample rates.
  - Measured [54 cases](measurements/crossover.txt) via --crossover. At 48 kHz and default cutoffs, sum group delay is 42.6458 ms HQ, 10.6458 ms Lite and 0.0054 to 6.3322 ms Classic across probes. Classic has zero reported latency but rotates phase.
- [x] **Latency.** Actual vs. reported, for every mode. *Tested:* impulse peak = reported latency at 44.1/48/88.2/96/176.4/192 kHz × HQ/Lite/Classic, block 480, dynamics on (HQ 2047 @48k, 8190 @192k; Lite 511/2046; Classic 0).
- [x] **Meters.** Show real DSP state.
  - Tested both engines through processor meter publication. Detector and output peaks remain distinct. Hover readouts give independent upward and floor-limited reduction peaks. These do not share the detector bar’s origin. Legacy shows its signed smoothed net gain. M/S peaks span both channels and can occur at different times.
- [x] **Real-time safety.** Review `processBlock`.
  - Reviewed [callback and FIR handoff](REALTIME.md). Replaced JUCE convolution in the callback, bounded scratch space and guarded invalid samples. Tested successive cutoff changes and malformed input. Measured worst absolute error 0.0000002634 against direct convolution on the stereo test. See the later performance and Debug CRT checks for measured callback coverage.
### P1
- [x] **Noise Guard** (switchable) and max upward gain.
  - Both engines apply a 0–60 dB cap before smoothstep weighting of upward gain only. Both switches default off. Legacy retains its original fade. Tested a floor sweep, quiet mid-band tone and above-transition recovery.
- [x] **Punch Protect.**
  - Tested rising 470 Hz tone at 0, 50 and 100 percent. At 100 percent the first 2–7 ms rose 4.933 dB and the sustained difference rounded to 0.000 dB. No listening evaluation.
- [x] **True Mix.** Original dry vs. phase-matched dry.
  - Tested exact Original Dry in all modes including input/output trim and clipping, Classic phase matching and a live ramp. Default is 100 percent wet.
- [x] **Auto Gain v2.** Freeze, learned mode, readout.
  - Tested Freeze, Learn, Learned and state recall. Learn integrates active blocks until switched to Learned. Freeze holds the target while the 300 ms ramp finishes.
- [x] **True bypass, correct Delta.**
  - Tested internal and host bypass paths at all three latencies, ramps, Delta null and old Delta recall.
- [x] **Thresholds.** Independent thresholds plus gap.
  - Gap writes both existing automated thresholds around their midpoint, with centre constrained to the legal ranges. Checked bounds, gap math and automation gestures on each affected lane. Shift gives fine dragging. Main meter double-click resets both thresholds.
- [x] **Stereo Link.**
  - Tested full, partial and independent L/R processing. M/S remains independent. Default 100 percent preserves the original linked detectors.
- [x] **Per-band controls.** Dynamics bypass, branch bypass, mute.
  - Dynamics bypass retains trim and removes dynamics and model makeup. Branch bypass keeps makeup. Mute wins over solo. Tested both engines with individual branches, solo, mute and neutral dynamics.
### Phase 13 follow-up
- [x] **Clip oversampling.** See [measurements](measurements/clip-oversampling.md) for aliasing, timing, delay and limits. Select 1x, 2x, 4x or 8x in Routing & gain. Only the clipper oversamples.
### Phase 21 follow-up
- [x] **Whole-processor benchmark.** [Measured](PERFORMANCE_BENCHMARKS.md) at 48 and 96 kHz, three block sizes, all crossover modes, live FIR handoff and all clip rates. Serial profiling covers 1, 4 and 8 instances with default and protected settings. Individual feature timing and Windows process memory were measured in fresh test processes. See [Debug CRT coverage](REALTIME.md) for the separate heap check.
### P2 / P3
- [x] **Sub Protect.** An optional complementary correction inside LOW, with Amount and frequency in Protection. [Measured and tested](measurements/sub-protect.md).
- [x] **A/B and Undo/Redo.** Compare page holds two project-persistent settings slots with directional copy and edit history. Optional RMS matching compares each processed setting to the aligned input.
- [x] **Compression characters and factory presets.** Four documented dynamics starting points in Characters. Added Clean Bus, Punchy Drums and Cooked Parallel after the original preset entries.
- [x] **Nerd Zone Lab.** Live input and output peaks, host block, callback budget, sample rate, latency and Auto Gain. Signal taps are validated against processed audio.
- [x] **Adaptive Release and detector modes.** [OTT Model detection](DETECTION.md) adds per-band Peak, RMS and Hybrid with Model as the default. Tests measured burst and sustained recovery at 48 and 96 kHz and steady 35 Hz gain ripple.
- [x] **Advanced dynamics and M/S.** Per-band upward and downward knees, optional maximum downward reduction, plus independent wet Mid and Side trims.
- [x] **Detector sidechain.** [OTT Model](SIDECHAIN.md) accepts an optional mono or stereo host key. Tested shared alignment, bypass, and a 31.53 dB MID gain difference between MID and LOW key tones.
- [x] **Output limiter.** Opt-in stereo-linked sample peak limiting after Mix, with Instant and 3 ms Lookahead. The test suite checks ceiling, advance gain shaping, project recall, Delta and latency-aligned routes. Limiting uses sample peaks.
- [x] **Clean split.** Optional first-order complementary crossover inside Classic with zero crossover latency, smoothed cutoff and morph, neutral reconstruction and aligned Mix/Delta. See BRIEF.md phase 3.
- [x] **Dynamics lookahead.** Optional 3 ms band delay before gain application. The undelayed internal band taps or aligned external key feed detection. Regression coverage includes both engines, onset response and combined FIR, Clip and output limiter latencies.
- [x] **Adaptive Noise Guard.** A bounded per-band floor estimate tracks sustained quiet input. The manual floor stays as its anchor.
- [x] **Clip and saturation curves.** Soft, Hard and Saturation use the same Clip switch and oversampling settings.
- [x] **Grouped Nerd Zone pages.** Dynamics, protection and routing, and audition and diagnostics group the advanced controls.
- [x] **Instances.** The Nerd Zone Instances page stacks the band dynamics in series, 1 to 20 copies, for both engines. Tested serial upward gain on quiet input, stability on loud input, state save/recall, Init reset and the page entry.
Measured FIR widths, stop probes and live bank replacement are in [FIR transitions](measurements/fir-transitions.txt).
- [x] **Engineering handoff and Windows verification.** [DSP architecture](DSP_ARCHITECTURE.md), [parameter reference](PARAMETER_REFERENCE.md), [DSP validation](DSP_VALIDATION.md) and [known limitations](KNOWN_LIMITATIONS.md) are current. The shipping VST3 passed additional offline-render, Mix automation and host-bypass checks in the JUCE host.
- [ ] **Phase 20 host acceptance.** Verify playback, sidechain routing, automation, save/reopen, offline export and editor behavior in FL Studio and record any other DAWs actually tested.
- [ ] **Phase 24 listening acceptance.** Audition the Classic baseline against the real OTT and assess opt-in processing on music. Level-matched fixtures are covered in [DSP validation](DSP_VALIDATION.md).
See BRIEF.md phase 22.
