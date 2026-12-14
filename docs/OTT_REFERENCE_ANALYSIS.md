# OTT reference analysis

## 1. Reference
| | |
|---|---|
| Model | `co.xfer_ott` (Faust libraries), a model of Xfer OTT 1.3.1 fitted to measurements of the plug-in binary |
| Repository | https://github.com/grame-cncm/faustlibraries |
| Pinned revision | `c0af057525166fea01a83c8b86e2079a450edee2` (committed 2026-12-09); `compressors.lib` declares library version 1.7.3 |
| Function | `compressors.lib`, section "Multiband Compressors", `xfer_ott` (about lines 1655–1900 at that revision) |
| Demo | `demos.lib`, `xfer_ott_demo` (line 536 onward): a UI wrapper with `ba.bypass2` and no extra DSP |
| Dependencies | `fi.crossover3LR4`, `fi.svf` (`filters.lib`); `ba.bpf`, `ba.db2linear` (`basics.lib`); `ma.expm1` (`maths.lib`) |

### How to get the sources locally
The `third_party/reference/` folder is git-ignored. To fetch the pinned files into it:
```
mkdir -p third_party/reference
for f in compressors.lib demos.lib filters.lib basics.lib maths.lib; do
  curl -sSfL https://raw.githubusercontent.com/grame-cncm/faustlibraries/c0af057525166fea01a83c8b86e2079a450edee2/$f \
       -o third_party/reference/$f
done
```

## 2. What the model does
The model is read from the source, not from the documentation.

### Signal path
`in · ingain` (+ a −600 dB anti-denormal signal) → `crossover3LR4(88.3, 2500)` → per band: gain computer → `· bandgain` → sum of the 3 bands → `· outgain`.
- `crossover3LR4` = LR4 split at f1. The low band then goes through a 2nd-order allpass at f2 (Q = 1/√2), which matches the phase of the LR4 sum at f2. The upper branch is split again with LR4 at f2.
- The three bands sum to an allpass response, not to the input. That allpass is minimum-phase, with phase rotation around both crossovers.

### Detector
- A switching one-pole on the mean square `(L² + R²)/2`. The channels are linked through the power sum, not through max(|L|,|R|).
- It runs per sample, with coefficient `1 − exp(−1/(τ·sr))` (via `expm1`). The envelope is flushed below 1e−30.
- Attack τ is fixed per band: 6.2 / 6.0 / 9.7 ms (low / mid / high).
- Release τ at Time 0 / 50 / 100 %:

  | Band | 0 % | 50 % | 100 % |
  |---|---|---|---|
  | Low | 10.0 ms | 14.8 ms | 30.9 ms |
  | Mid | 11.8 ms | 17.4 ms | 30.9 ms |
  | High | 7.0 ms | 7.0 ms | 10.4 ms |

  - The release is piecewise linear up to 100 %, then proportional to Time (up to 1000 %).
  - **Time scales only the release, in seconds**, so it does not depend on the sample rate. The real OTT counts part of its release in samples; see section 5.

### Gain computer (dB), with E = 10·log10(env)
```
gdb = mks(depth)·mk + min(cu, depth·upward·su·soft(wu, tu + shift − E))
                    − min(1, dns(depth)·fdstr(downward))·soft(wd, E − td − shift)
gain = 10^(max(gmin, gdb)/20)
soft(w, z) = max(z, 0) + w·log(1 + exp(−|z|/w))      (softplus knee)
```

| Constant | Low | Mid | High |
|---|---|---|---|
| tu: upward threshold (dB MS) | −46.02 | −46.59 | −47.44 |
| su: upward slope (≈ 4:1) | 0.748 | 0.756 | 0.747 |
| wu: upward knee | 0.055 | 0.451 | 0.034 |
| td: downward threshold (dB MS) | −38.94 | −34.82 | −41.69 |
| wd: downward knee | 0.5 | 0.53 | 0.5 |
| mk: makeup at depth 1 (dB) | 14.03 | 9.05 | 14.06 |
| cu: upward cap (dB) | 35.90 | 36.29 | 35.87 |
| gmin: total gain floor (dB) | −26.26 | −31.70 | −25.95 |
| threshold shift per unit (dB) | 23.0 | 23.7 | 24.0 |

Notes on the gain computer:
- **Downward** has slope 1 above td, so the ratio is infinite: the band's level is held at a ceiling. `downward` > 1 cannot steepen it further at depth 1; it can at lower depth.
- **Depth** is not dry/wet. It scales the upward slope linearly, the downward strength through a cubic, and the makeup through another cubic (1 at depth 1).
- **Depth 0** gives exactly 0 dB in every band.
- **Upward 0 and Downward 0** at depth 1 still apply the makeup of +14/+9/+14 dB.
- **Threshold** (0–2) moves both knees of a band together, by ±23–24 dB.

### Published accuracy (from the source comments, not measured here)
- **Static curves:** 0.03–0.04 dB median, at most 1 dB.
- **50 ms envelope on stereo program material** (median / p95):

  | Setting | Envelope error | Level |
  |---|---|---|
  | Default | 0.1 / 0.8–1.0 dB | within 0.1 dB |
  | Depth 50 % | 0.1 / 0.6–0.7 dB | |
  | Time 280 % | 0.4–0.5 / 1.3–1.4 dB | |
  | Time 640 % | 0.7–0.9 / 1.9–2.1 dB | model up to 0.9 dB quieter |

### Known limitations (from the source)
- **Clean XOV.** OTT's "Clean XOV" crossover is not modelled.
- **Time vs. steady gain.** OTT's steady-state gain barely depends on Time (within 0.7 dB); the model's moves by up to 1.7 dB.
- **Low and high band knees.** The downward knees of these bands sit at the lower bound of the fit, so OTT's knees may be harder still.
- **Upward branch fit.** It was fitted with one band active at a time; crossover leakage makes measurements with all bands active differ.
- **Sample rate.** OTT itself releases faster at 96 kHz than at 48 kHz. The model behaves like OTT at 48 kHz at every rate.

## 3. OTTer 1.0 compared with the reference (code audit)
| Aspect | OTTer 1.0 (`Legacy (v1.0)` engine) | Reference |
|---|---|---|
| Crossover (Classic mode) | LR4 at f1, low band allpass at f2, LR4 at f2: **same topology** | `crossover3LR4(88.3, 2500)` |
| Default low crossover | 88 Hz | 88.3 Hz |
| Detector | peak follower on max(\|L\|,\|R\|) | mean square, power-linked |
| Attack / release | per band 15/8/3 ms and 180/120/80 ms | 6.2/6.0/9.7 ms; release 30.9/30.9/10.4 ms at Time 100 % |
| Time | scales attack **and** release, 0.1×…10× | scales release only, with a fitted law, in seconds |
| Upward | 3:1, cap +30 dB, plus a hidden noise-floor fade at −80…−100 dB | ≈ 4:1 (slope 0.75) with soft knee, cap ≈ +36 dB, no fade |
| Downward | 30:1, hard knee | infinite ratio, soft knee |
| Makeup | none; band gains default +3/+2/+3 dB | depth-dependent, +14/+9/+14 dB at depth 1 |
| Gain floor | none | −26/−32/−26 dB |
| Depth | dry/wet crossfade after the bands | scales the up/down/makeup laws inside the gain computer |
| Gain smoothing | hidden: drops instantly, rises at release speed | none; gain follows the envelope directly |
| Branch bypass | not available (per-band up/down amounts instead) | per band, upward and downward |

## 4. What OTTer does now: the "OTT Model" engine
`Source/dsp/OttModel.h`; parameter `engine` = "OTT Model" by default.

### Implementation
- Independent C++ with the model's constants and laws (MIT, see `THIRD_PARTY_NOTICES.md`).
- No Faust code is compiled into OTTer.

### Parameter mapping
- The parameter IDs are unchanged (they are frozen).
- **Depth, Upward, Downward** map to 0–1 of the model. OTTer's Upward/Downward stop at 100 %; OTT's 101–200 % is not reachable yet.
- **Band up/down amounts** (Nerd Zone) multiply the global Upward/Downward. This is an OTTer extension; at 100 % it is the model.
- **Thresholds.** Per-band `thrup`/`thrdown` are the absolute knee positions in dB of the band's mean square. Their defaults are the model's tu/td. OTT's single threshold knob corresponds to moving both together, which the band meter does when you drag the neutral zone. The ranges (−80…0 and −60…0 dB) cover OTT's 0–200 % except the lowest few dB of the high band (td − 24 = −65.7 dB).
- **Attack, release.** Per-band attack and release default to the model's attack and its release at Time 100 %. Time then scales the release with the model's law (`releaseFactor`).
- **Time** (0–100, default 50) is shown as OTT's Time %. The lower half is linear 0–100 %; the upper half is exponential 100–1000 %. On the upper half this equals the 1.0 multiplier, so Legacy and Model agree there.
- **Band gain** defaults to 0 dB, because the model has its own makeup.
- **Smoothing.** Parameters are smoothed (20 ms) and applied in 32-sample steps. The envelope and gain run per sample.
- **M/S.** M and S each get their own envelope on x². Otherwise L/R are power-linked, as in the model.

### Migration
States from OTTer 1.0 carry no `stateVersion`, and they load with `Legacy (v1.0)`. New states are written with `stateVersion = 2`.

## 5. Validation
### Done (automated; `tests/OTTerTests.cpp`, `modelChecks()`)
| Check | Result | Status |
|---|---|---|
| Port fidelity: `OttModel.h` vs an independent double-precision transcription of the Faust code. 4 settings (depth/time/upward/downward/threshold) × 3 bands × 44.1 and 96 kHz, per sample, on level steps from −100 to 0 dBFS | max error < 0.01 dB in all 24 cases | tested |
| Static curve through the whole plugin. Classic crossover, band soloed, sines at 30 Hz / 470 Hz / 9 kHz, −90…−3 dBFS, depth 100 and 50 %, compared with the transcription | worst 0.12 dB (low band, −40 dBFS, depth 50 %: 9.18 vs 9.30 dB; LR4 ripple at 30 Hz) | measured |
| No hidden noise floor: −100 dBFS tone in the mid band | +45.32 dB (expected cap + makeup = 45.34) | measured |
| Release vs sample rate: recovery after a 40 dB drop | 296.3 ms @ 44.1 kHz, 296.5 ms @ 96 kHz | measured |
| 1.0 state → Legacy engine; v2 state → Model | passes | tested |

### OTTer vs. the real OTT (measured)
- **Harness.** `OTTerTests --vs-ott <OTT.vst3> <dir>` hosts Xfer OTT (version 1.37 here, reporting 2 samples of latency) next to OTTer: OTT Model engine, Classic crossover. Full results: `measurements/vs-ott-1.37.md`.
- **Static curves.** One band active, 19 levels, 7 settings: median 0.26, p95 0.94, max 1.97 dB. The maximum is at Time 640 %, the model's known weak spot.
- **Envelopes.** 50 ms windows, all bands, burst test at default: median 0.20, p95 0.59 dB, level +0.18 dB.
- **What this supports.** These are measurements, not a claim of parity. The errors are systematic (upward slope; mid band downward ratio), and OTT 1.37 differs from the 1.3.1 the model was fitted on.

### Not done yet
- **Listening (auditioned):** none yet.
- **More sample rates against OTT.** OTT's own release is sample-rate dependent.

## 6. Proposed next corrections
1. **Refit to OTT 1.37** with the harness (upward slope, mid downward ratio, long-Time release).
2. **Upward/Downward above 100 %.** Add new parameters for OTT's 0–200 % range, or a scale switch, without changing the existing IDs.
3. **Branch bypass per band** (`bypUp*`, `bypDn*`), and mute versus dynamics bypass (brief phase 9).
4. **Crossover default.** Linear Phase HQ is still the default mode. For an OTT-like default the Classic crossover may be the better choice (0 latency, the model's topology). This is to be decided after measurement.
5. **Noise Guard, max upward gain, Punch Protect.** These go in as switchable layers on top of the model. They are off by default, so the model stays the baseline.
