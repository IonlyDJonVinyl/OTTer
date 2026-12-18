# OTTer ðŸ¦¦

*Over The Top, and then some.* A 3-band upward/downward compressor in the OTT
spirit, with the stuff OTT never gave you.

![OTTer](docs/screenshot.png)

## Controls

Drag the cyan and orange edges to adjust upward and downward thresholds. Drag between them to move both. Hold Shift for finer adjustment or double-click to reset the band. The bar shows detector level. A cyan tick holds detector peaks and the white marker shows the band output peak before solo and mute. Hover inside the meter for separate gain peaks. Drag the dB field at left for band trim and click H, M or L to solo.

## Nerd Zone

Choose a page from the menu below the latency and gain readouts.

- **Crossover & bands** sets crossover frequencies and FIR transition profiles. **Clean crossover** offers a first-order complementary split when the main crossover is set to Classic.
- **Protection** holds Noise Guard, the upward cap, Punch Protect and Sub Protect. **Advanced dynamics** adds custom knees, maximum branch reduction and wet Mid and Side trim.
- **Detection** chooses the OTT Model detector per band. It also exposes Adaptive Release, the external detector sidechain, dynamics lookahead and the optional OTT 1.37 static fit.
- **FIR High Guard** on the Detection page reduces excess HIGH gain in Linear Phase HQ and Lite when the upper mids are strong. It is on for new instances and factory presets. Projects saved through v1.1.1 retain their original sound. Enable it there to try the fix. [Measurements against Xfer OTT 1.37](docs/measurements/fir-high-guard.md).
- **Instances** stacks the current dynamics in series with itself, from 1 to 20 copies.
- **Routing & gain** handles Mix, Phase-Matched Dry, Auto Gain, bypass, Legacy Delta and Stereo Link. **Output** holds clip curve, oversampling and the output limiter. Choose latency-changing settings while stopped.
- **Thresholds** and **Band controls** edit the three individual bands. **Compare** holds the two A/B slots, gain match, Undo and Redo.
- **Characters** applies editable dynamics starting points. **Lab** shows live I/O peaks, latency, host block size, callback budget and Auto Gain.


![Nerd Zone](docs/screenshot-nerd.png)

See [signal flow](docs/SIGNAL_FLOW.md), [callback review](docs/REALTIME.md) and [measured results](docs/ROADMAP.md).

## Building
```
build.bat              :: everything (VST3, Standalone, tests)
build\OTTerTests_artefacts\Release\OTTerTests.exe   :: DSP checks
build\OTTerTests_artefacts\Release\OTTerTests.exe --shot docs\screenshot.png [--nerd]   :: UI screenshot
```
The VST3 ends up in `build\OTTer_artefacts\Release\VST3\PEPPY OTTer.vst3`.
