# DSP validation

The Release target uses the actual processor and editor. Run the full suite from the checkout.

```powershell
.\build.bat OTTerTests
.\build\OTTerTests_artefacts\Release\OTTerTests.exe
```

Require exit code 0 and the final line **ALL PASSED**. GitHub Actions builds Windows and runs the normal suite. Host-dependent timings and the proprietary OTT comparison run separately.

| Test group | Automated scope |
|---|---|
| Crossover | Measured summed and solo impulses, magnitude, phase, latency, reconstruction and FIR handoff. |
| Baseline | Independent Faust transcription, whole-processor static gain, release at different rates and version migration. |
| Signal routes | Mix endpoints, phase-matched dry, Delta, internal and host bypass, clipping and clip oversampling delay. |
| Dynamics | Noise Guard, branch caps, Punch, RMS gain modes, solo and mute, link and M/S, and saved parameters. |
| Robustness | Oversized blocks, malformed input, mono/stereo paths and prepared FIR bank updates. |
| Sub Protect | Disabled and neutral paths, stereo link, cutoff sweeps, routes and state recall. |
| Advanced dynamics | Knee continuity, threshold gap, downward cap, mono and M/S trims, and state recall. |
| FIR profiles | Solo response width, stop probe, symmetry, neutral reconstruction and live bank replacement. |
| Output limiter | Peak ceiling, lookahead action, latency-aligned routes, Delta and recall. |
| Clean crossover | Neutral stereo/M/S reconstruction, band separation, aligned Delta during morph and recall. |
| Clip curves | Transfer curves and the disabled Clip path. |
| Adaptive Noise Guard | Qualified floor tracking, freeze under loud input and return to the manual floor. |

## Saved measurements

- [Crossover magnitude, phase and group delay](measurements/crossover.txt)
- [Prior owner-side OTT 1.37 capture](measurements/vs-ott-1.37.md)
- [Pinned Faust reference and model analysis](OTT_REFERENCE_ANALYSIS.md)
- [Sub Protect comparison and listening fixtures](measurements/sub-protect.md)
- [Original soft clip oversampling capture](measurements/clip-oversampling.md)
- [Adaptive Release measurements](DETECTION.md)
- [Callback and FIR transition timings](PERFORMANCE_BENCHMARKS.md)

Numbers in the linked reports belong to their recorded cases, build, and hardware. Clip and callback timings do not establish DAW deadlines on another system. Listening impressions require a separate audition. The Windows comparison command requires the owner's installed OTT VST3 and stays outside CI.

After editor changes, use `--shot docs/screenshot.png` and `--shot docs/screenshot-nerd.png --nerd`. For the changed Nerd Zone page, add `--page N --scale 0.75` and inspect the rendered PNG.


## Windows Release verification

The suite passed all 294 automated checks. A separate JUCE VST3 host smoke run loaded the shipping binary at 48 and 96 kHz, round-tripped project state, verified original dry at the reported sample delay and enabled the stereo key bus. The normal Windows CI runs the same smoke command against its own VST3 artifact. The expanded check loads a second instance, restores state into that instance in non-realtime mode, verifies that automating Mix changes the output, and checks host bypass against delayed input.

```text
loaded Otter Collective OTTer 1.0.0, latency 2047
48000 Hz: reported latency 2047, Mix 0% peak residual 0, recalled Mix 0
48000 Hz: stereo aux enabled, key leakage into silent main 0
loaded Otter Collective OTTer 1.0.0, latency 4095
96000 Hz: reported latency 4095, Mix 0% peak residual 0, recalled Mix 0
96000 Hz: stereo aux enabled, key leakage into silent main 0
VST3 SMOKE PASSED
```

In the expanded local run, the second-instance offline render and host bypass each had zero peak residual at both rates. The wet signal after automating Mix differed from Mix 0% by peak absolute values of 0.10332 and 0.114933 at 48 and 96 kHz.

The separate [Windows Debug CRT heap check](REALTIME.md) passed 40 checks and observed zero allocator operations in 34 monitored processor callback cases. The owner opened the installed Release VST3 on the FL Studio Master and provided a screenshot of the current editor. Playback, routing, automation, offline export and project recall in FL Studio remain open, as does Release wrapper heap tracing.

A local owner-machine audition export compared the real Xfer OTT 1.37 with the OTTer Classic crossover and default 1.3.1 model. The same four-second 48 kHz drum source was rendered at 100% Depth and Time. The comparison compensated for the reported two samples of Xfer latency. Both exports measured −23.60 dBFS RMS after matching levels and preserving 1 dB of peak headroom. To reproduce, run `OTTerTests --vs-ott <OTT.vst3> <new-directory> --listen <48-kHz-WAV>`. Phase 24 listening acceptance remains open. The smoke harness does not certify third-party host behavior.
