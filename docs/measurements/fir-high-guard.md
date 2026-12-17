# FIR High Guard in OTTer 1.1.2

In the default linear-phase modes a strong midrange tone could leave HIGH nearly empty. The high band then lifted very quiet content more aggressively than Classic or Xfer OTT. This can make a bright layer stand out. The original source and settings from the listening report were unavailable. The tests below measure gain on existing tones and noise. They do not establish the cause of every audible artifact.

## Detector change

The OTT Model detector now has an optional contribution from the top of MID. Per channel, the internal HIGH detector power is `high² + amount × highpass(mid)²`. The high-pass is fourth-order Linkwitz–Riley at the upper crossover. Adding powers keeps phase cancellation out of the detector. Each serial stage sees its own incoming MID and HIGH. The audio filters, three-band sum, model constants, Classic, Legacy and external key signal are unchanged.

The guard acts on the shared HIGH detector. Strong MID content can engage downward compression even with Upward at zero. This is intentional. In the 2 kHz case below with Upward at zero, Xfer gave +3.65 dB, HQ and Lite gave +4.09 dB with the guard on and +14.06 dB with it off. Restricting the change to upward gain would leave that excess makeup.

## Measured high-tone gain

Local Windows x64 Release build, real installed Xfer Records OTT 1.37 VST3, factory defaults, one instance, static fit off, 256-frame stereo blocks. A 997 Hz or other listed sine at −18 dBFS peak accompanies a 7073 Hz sine at −70 dBFS peak. Identical channels. Numbers are high-tone output minus input in dB at 48 kHz. Columns marked off reproduce the earlier detector.

| Accompanying tone | Xfer | Classic | HQ off | HQ on | Lite off | Lite on |
|---|---:|---:|---:|---:|---:|---:|
| None | 33.50 | 33.52 | 33.13 | 33.13 | 33.13 | 33.13 |
| 650 Hz | 28.45 | 28.47 | 33.13 | 28.59 | 33.13 | 28.59 |
| 997 Hz | 18.28 | 18.36 | 33.13 | 18.46 | 33.13 | 18.46 |
| 1500 Hz | 11.70 | 12.15 | 33.13 | 12.25 | 33.13 | 12.25 |
| 2000 Hz | 3.65 | 4.03 | 33.13 | 4.09 | 33.13 | 4.09 |
| 2300 Hz | 0.51 | 0.86 | 33.13 | 0.90 | 33.13 | 0.89 |

The [raw CSV](fir-high-guard.csv) covers 17 stimuli at each of 44.1, 48 and 96 kHz, including louder highs, different MID levels and 4013 and 11093 Hz probes. A coherent one-second complex projection starts 500 ms after onset. Absolute gain error versus the installed reference over these 51 cases per setting was as follows.

| Setting | Median | p95 | Maximum |
|---|---:|---:|---:|
| Classic | 0.13 | 0.45 | 0.46 |
| HQ off | 6.33 | 32.61 | 32.65 |
| HQ on | 0.24 | 1.16 | 1.21 |
| Lite off | 6.33 | 32.61 | 32.65 |
| Lite on | 0.24 | 1.16 | 1.21 |

The largest remaining error occurred at 96 kHz with the 4013 Hz probe. The separate 399-point Classic static comparison reproduced the [existing CSV](vs-ott-1.37-static.csv) byte for byte.

## Additional VST3 checks at 48 kHz

- With 997 Hz at −18 dBFS peak plus white noise at nominal −70 dBFS RMS (NumPy default_rng seed 413), integrated 8–16 kHz gain was +31.18 dB on the published 1.1.1 HQ build, +18.43 dB in 1.1.2 HQ and Lite and +18.35 dB with Xfer. The steeper FIR split still has a sharper transition. Between 2650 and 2850 Hz the guarded gain was +18.41 dB versus +14.19 dB with Xfer.
- Instances repeats band dynamics after one split. Cascading full Xfer plug-ins splits the audio again on every pass. Two stages on the 997 Hz pair gave +36.98 dB in HQ, +36.96 dB in Lite and +36.02 dB in two Xfer passes. On the 2 kHz pair the same comparison was +14.64, +14.57 and +8.01 dB respectively. Four stages there measured +35.18, +35.13 and +16.74 dB. The single-stage error figures do not extend to stacked processing.
- State from the official Windows 1.1.1 VST3 with Instances 2, Mix 92 and Time 53 reloaded with the guard off in 1.1.2. The three-second 997/7073 Hz renders matched sample for sample in HQ, Lite and Classic at 137 frames per block.
- The neutral processor tests measured −156.5 dB peak residual in both FIR modes. The VST3 host tests passed at 48 and 96 kHz. No new human listening evaluation was performed.

## Reproduce

On the owner's Windows machine with OTT installed, from the checkout root after building Release tests:

```powershell
$tests = ".\build\OTTerTests_artefacts\Release\OTTerTests.exe"
$ott = "C:/Program Files/Common Files/VST3/OTT.vst3"
& $tests --vs-ott $ott build/fir-high --fir-high
& $tests --vs-ott $ott build/classic
```

The first command writes `fir-high.csv`. The second runs the existing Classic benchmark. Routine CI uses deterministic internal regressions and never requires the Xfer plug-in.
