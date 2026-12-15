# OTTer 🦦

*Over The Top, and then some.* A 3-band upward/downward compressor in the OTT
spirit, with the stuff OTT never gave you.

![OTTer](docs/screenshot.png)

## Controls

Drag the cyan and orange edges to adjust upward and downward thresholds. Drag between them to move both. Hold Shift for finer adjustment or double-click to reset the band. The bar shows detector level. A cyan tick holds detector peaks and the white marker shows the band output peak before solo and mute. Hover inside the meter for separate gain peaks. Drag the dB field at left for band trim and click H, M or L to solo.

## Nerd Zone

Choose a page from the menu below the latency and gain readouts.

- **Crossover & bands** adjusts split frequencies, branch strength, attack and release.
- **Protection** limits upward gain, fades it near a noise floor and optionally relaxes downward compression on attacks. These features default off.
- **Routing & gain** contains Mix, Phase-Matched Dry, Auto Gain modes, Freeze, bypass, Legacy Delta, Stereo Link and clip oversampling. Enable Auto Gain on the main panel, select Learn during playback and select Learned to hold the result. For 2x, 4x or 8x clipping, select the rate while stopped and enable Clip. Higher rates add 32 samples even with Clip off.
- **Thresholds** edits each threshold and the gap in dB. Gap writes the two existing threshold parameters.
- **Band controls** adjusts band depth. DYN bypasses dynamics and makeup while retaining band trim. UP and DOWN bypass individual branches. Mute silences the band even when soloed.

![Nerd Zone](docs/screenshot-nerd.png)

See [signal flow](docs/SIGNAL_FLOW.md), [callback review](docs/REALTIME.md) and [measured results](docs/ROADMAP.md).

## Building
```
build.bat              :: everything (VST3, Standalone, tests)
build\OTTerTests_artefacts\Release\OTTerTests.exe   :: DSP checks
build\OTTerTests_artefacts\Release\OTTerTests.exe --shot docs\screenshot.png [--nerd]   :: UI screenshot
```
The VST3 ends up in `build\OTTer_artefacts\Release\VST3\OTTer.vst3`.
