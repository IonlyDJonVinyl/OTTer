# OTTer: design (2026-12-14)

"Over The Top, and then some." A 3-band upward + downward compressor in the
spirit of OTT, as a JUCE 8 VST3 + Standalone, with the options OTT lacks.

## Signal flow

```
in -> IN gain -> (dry copy -> delay D) ------------------------------+
            \-> [M/S encode] -> crossover -> 3x band comp -> sum -> [M/S decode] -> DEPTH mix -> (delta) -> auto gain -> OUT gain -> clipper -> out
```

## Crossover modes (`mode`)

| Mode           | Filters                                   | Latency @48k |
|----------------|-------------------------------------------|--------------|
| Linear Phase HQ   | 4095-tap Kaiser FIR, JUCE zero-latency conv | 2047 smp (~43 ms) |
| Linear Phase Lite | 1023-tap FIR                               | 511 smp (~11 ms) |
| Classic           | Linkwitz-Riley 4th order + allpass align   | 0 |

Tap counts scale with sample rate. In the linear modes only LOW and HIGH are
convolved; MID = delayed input - LOW - HIGH, so the bands always sum back to
the (delayed) input exactly. Latency is reported to the host.

FIR kernels are designed on the message thread (timer, 20 Hz, only when the
crossover or sample rate changed) and handed to `juce::dsp::Convolution`,
which swaps them in on its background thread with a crossfade.

## Band compressor

Peak envelope follower (attack/release) -> static curve in dB:
- above `thrDown`: downward, ratio 30:1, scaled by band DOWN% x global DOWNWARD%
- below `thrUp`:   upward, ratio 3:1 (max +30 dB), scaled by band UP% x global UPWARD%
- Gain smoothing: gain drops instantly, rises at release speed (no onset spike after silence).
- Noise-floor guard: upward boost fades out between -80 and -100 dB.
- TIME (0-100 %) multiplies every attack/release by 0.1x .. 10x (50 % = 1x).
Stereo mode links L/R detection; M/S mode processes Mid and Side separately.

## Extras over OTT
Presets + Certified Otter Mode (snapshot/restore), adjustable crossovers, per-band up/down depth and attack/release, auto gain
match (1 s RMS, +-24 dB), band solo, delta listen, Mid/Side, soft clipper
(knee at -1 dBFS, ceiling 0 dBFS).

## UI (`Source/ui/`)

| File | What |
|------|------|
| `Theme.h/.cpp` | colour tokens (charcoal + cyan for values, orange accent), type (Bahnschrift UI, Segoe UI Black Italic wordmark) |
| `Layout.h` | one grid for main panel + Nerd Zone, so band rows line up across both |
| `OtterLookAndFeel` | graphite knobs (bezel, cap, pointer, value arc), combo boxes, tooltips |
| `Widgets` | `LabeledKnob`, `ToggleChip`, `OtterSwitch`, `DragValue` (band gain / crossover pill), `BandLabel` (solo) |
| `BandMeter` | up zone / neutral / down zone, draggable threshold edges, level bar with peak hold + output marker |
| `Header` | mascot `assets/OTTer-mascot.svg` (supplied artwork, embedded via BinaryData and drawn unmodified; a second clipped pass lets the paw hang over the edge), glyph-path wordmark |
| `NerdZone` | engine readouts, crossover knobs, band x (up, down, attack, release) matrix |

The editor only lays these out and binds them to APVTS; no DSP lives in the UI.
Nerd Zone widens the window to the right, the main panel keeps its size.
`OTTerTests --shot out.png [--nerd]` renders the editor offscreen; with
`OTTER_ASSET_DIR` set, the tests build reads the SVGs from disk (no rebuild).

## Tests (`OTTerTests` console app)
1. Neutral settings (no compression): output == input delayed by latency (linear modes).
2. DEPTH 0: output == delayed dry.
3. Linear crossover really splits: 50 Hz lives in LOW, 10 kHz in HIGH.
4. Classic with neutral settings keeps noise level within 0.2 dB.
5. Auto gain: output RMS within 1.5 dB of input RMS.
6. Default settings on noise: no NaN/inf.
