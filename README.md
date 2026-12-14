# OTTer 🦦

*Over The Top, and then some.* A 3-band upward/downward compressor in the OTT
spirit, with the stuff OTT never gave you.

![OTTer](docs/screenshot.png)

## What OTT is missing and OTTer has
- **Crossover mode**: Linear Phase HQ (~43 ms latency), Linear Phase Lite (~11 ms), Classic (0 latency)
- **Adjustable crossovers** (drag the Hz values between the bands)
- **Per band** upward/downward depth + attack/release (NERD ZONE)
- **Auto gain**, **Delta** (hear only what OTTer changes), **M/S**, **soft clipper**
- **Noise-floor guard**: upward boost fades out below -80 dB, so silence stays silent
- Presets + **Certified Otter Mode** (on = Absolutely Cooked, off = your previous settings come back)

## Controls
- Band meter: cyan edge = upward threshold, orange edge = downward threshold. Drag; double-click = reset.
  The level bar turns from cyan to orange where it crosses into the downward zone.
- dB value left of a band = band gain (drag up/down).
- H / M / L on the right = solo.
- **NERD ZONE** opens a panel on the right with crossover knobs, latency/auto-gain readouts and per-band UP / DOWN / ATTACK / RELEASE.

![Nerd Zone](docs/screenshot-nerd.png)

## Building
```
build.bat              :: everything (VST3, Standalone, tests)
build\OTTerTests_artefacts\Release\OTTerTests.exe   :: DSP checks
build\OTTerTests_artefacts\Release\OTTerTests.exe --shot docs\screenshot.png [--nerd]   :: UI screenshot
```
The VST3 ends up in `build\OTTer_artefacts\Release\VST3\OTTer.vst3`.
