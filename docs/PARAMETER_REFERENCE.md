# Parameter reference

The groupings below describe the controls in the default project. Host automation uses the case-sensitive IDs. Per-band IDs start with low_, mid_ or high_. Missing keys in older projects are filled from their defaults. Existing projects keep their stored values. The pre-v2 engine and pre-v3 Delta migrations retain the earlier behavior.

## Main controls

| Control | Automation ID | Range and default | Effect |
|---|---|---|---|
| Depth | `depth` | 0–100%, 100% | OTT Model dynamics and makeup amount. Legacy uses a dry-to-processed blend. |
| Time | `time` | 0–1000% displayed, 100% | Controls release in OTT Model. Legacy also scales attack. The underlying automation scale is 0–100. |
| Upward | `upward` | 0–100%, 100% | Overall upward branch strength. |
| Downward | `downward` | 0–100%, 100% | Overall downward branch strength. |
| In Gain | `in` | −24 to +24 dB, 0 dB | Main input trim before band processing. |
| Out Gain | `out` | −24 to +24 dB, 0 dB | Processed trim before Clip and Mix. |

## Engine and crossover

| Control | Automation ID | Range and default | Effect |
|---|---|---|---|
| Dynamics Engine | `engine` | OTT Model or Legacy (v1.0), OTT Model | Selects the detector and gain law. |
| Crossover Mode | `mode` | Linear Phase HQ, Linear Phase Lite or Classic, HQ | Chooses band filters and crossover latency. |
| Crossover Low | `xlow` | 20–1000 Hz, 88.3 Hz | Requested low edge. The processor keeps it at or below two-thirds of the high edge. |
| Crossover High | `xhigh` | 300–16000 Hz, 2500 Hz | Requested upper edge, capped by the active sample rate. |
| FIR Transition | `firSlope` | Original, Narrow or Wide, Original | Changes the window and transition width of HQ and Lite at the same tap count and delay. |
| Clean Split | `cleanSplit` | Off/On, Off | Uses the complementary first-order split within Classic. FIR modes keep their selected profile. |
| Instances | `instances` | 1–20, 1 | Repeats the active band dynamics in series with itself. Nerd Zone Instances page. |

## Routing and output

| Control | Automation ID | Range and default | Effect |
|---|---|---|---|
| Mid/Side | `ms` | Off/On, Off | Uses independent Mid/Side dynamics in stereo. |
| Stereo Link | `stereolink` | 0–100%, 100% | Blends independent and shared L/R behavior. |
| Mid Trim | `midtrim` | −12 to +12 dB, 0 dB | Wet Mid trim before stereo decoding. |
| Side Trim | `sidetrim` | −12 to +12 dB, 0 dB | Wet Side trim before stereo decoding. |
| Mix | `mix` | 0–100%, 100% | Linearly blends processed and dry signals. |
| Phase-Matched Dry | `phasematch` | Off/On, Off | Uses the crossover's neutral phase response for the dry contribution. |
| Internal Bypass | `bypass` | Off/On, Off | Fades to latency-aligned original audio. |
| Delta | `delta` | Off/On, Off | Auditions the difference from the configured reference. |
| Legacy Delta Reference | `legacydelta` | Off/On, Off on new projects | Preserves earlier reference and gain order. |
| Auto Gain | `autogain` | Off/On, Off | Applies the selected RMS compensation mode. |
| Auto Gain Mode | `automode` | Adaptive, Learn or Learned, Adaptive | Selects running, accumulating or recalled compensation. |
| Freeze Auto Gain | `autofreeze` | Off/On, Off | Pauses measurement and holds the target. |
| Clip | `clip` | Off/On, Off | Enables output waveshaping before Mix. |
| Clip Oversampling | `clipRate` | 1×, 2×, 4× or 8×, 1× | Rates above 1× reserve 32 samples even when Clip is off. |
| Clip Curve | `clipCurve` | Soft, Hard or Saturation, Soft | Chooses the active Clip transfer curve. |
| Output Limiter | `outputLimitMode` | Off, Instant or 3 ms Lookahead, Off | Stereo-linked sample peak ceiling. Lookahead adds latency. |
| Limiter Ceiling | `outputLimitCeiling` | −12 to 0 dBFS, −1 dBFS | Peak ceiling when the output limiter is enabled. |

## Detection and protection

| Control | Automation ID | Range and default | Effect |
|---|---|---|---|
| Adaptive Release | `adaptiveRelease` | 0–100%, 0% | Program-dependent release depth in OTT Model. |
| External Sidechain | `externalSidechain` | Off/On, Off | Uses the optional aux key instead of self-detection in OTT Model. |
| Noise Guard | `guard` | Off/On, Off | Fades upward gain near the detector noise floor. |
| Noise Floor | `noiseFloor` | −120 to −30 dB, −80 dB | Manual floor reference. |
| Noise Transition | `noiseRange` | 1–36 dB, 12 dB | Range over which upward boost returns. |
| Adaptive Noise Floor | `adaptiveGuard` | Off/On, Off | Allows Noise Guard to follow quiet sustained input above the manual floor. |
| Limit Upward Gain | `limitUp` | Off/On, Off | Applies the independent upward branch cap. |
| Maximum Upward Gain | `maxUp` | 0–60 dB, 18 dB | Cap amount when enabled. |
| Punch Protect | `punch` | 0–100%, 0% | Relaxes downward reduction during attacks. |
| Onset Threshold | `onset` | 3–18 dB, 8 dB | Transient detector sensitivity. |
| Recovery | `recovery` | 5–250 ms, 35 ms | Transient protection recovery. |
| Sub Protect | `subamount` | 0–100%, 0% | Applies a frequency-selective correction inside LOW. |
| Sub Frequency | `subfrequency` | 20–100 Hz, 55 Hz | Sets its transition frequency. |

## Per band

| Control | Automation ID | Range and default | Effect |
|---|---|---|---|
| Upward threshold | `(low/mid/high)_thrup` | −80 to 0 dB, −46.0/−46.6/−47.4 dB | Threshold centres in LOW/MID/HIGH order. |
| Downward threshold | `(low/mid/high)_thrdown` | −60 to 0 dB, −38.9/−34.8/−41.7 dB | Threshold centres in LOW/MID/HIGH order. |
| Upward amount | `(low/mid/high)_upamt` | 0–100%, 100% | Multiplies global Upward. |
| Downward amount | `(low/mid/high)_downamt` | 0–100%, 100% | Multiplies global Downward. |
| Attack | `(low/mid/high)_att` | 0.1–200 ms, 6.2/6.0/9.7 ms | Envelope attack in LOW/MID/HIGH order. |
| Release | `(low/mid/high)_rel` | 5–2000 ms, 30.9/30.9/10.4 ms | Nominal envelope release in LOW/MID/HIGH order. |
| Trim | `(low/mid/high)_gain` | −24 to +24 dB, 0 dB | Band gain after dynamics. |
| Solo | `(low/mid/high)_solo` | Off/On, Off | Auditions the selected band. |
| Mute | `(low/mid/high)_mute` | Off/On, Off | Removes the band, including when soloed. |
| Band Depth | `(low/mid/high)_banddepth` | 0–100%, 100% | Scales model depth or Legacy branch strengths. |
| Dynamics Bypass | `(low/mid/high)_dynbypass` | Off/On, Off | Bypasses dynamics and model makeup and keeps trim. |
| Up Bypass | `(low/mid/high)_upbypass` | Off/On, Off | Disables upward compression. |
| Down Bypass | `(low/mid/high)_downbypass` | Off/On, Off | Disables downward compression. |
| Detector | `(low/mid/high)_detector` | Model, Peak, RMS or Hybrid, Model | Selects the detector input for OTT Model. |
| Upward Knee | `(low/mid/high)_upknee` | 0–18 dB, 0 (Engine) | Custom width is limited by Threshold Gap. |
| Downward Knee | `(low/mid/high)_downknee` | 0–18 dB, 0 (Engine) | Custom width is limited by Threshold Gap. |
| Max Reduction | `(low/mid/high)_maxreduction` | 0–60 dB, 0 (Off) | Limits downward reduction before Punch Protect. |

Threshold Gap adjusts the existing upward and downward threshold IDs. Characters and presets write the existing controls. The Compare slots, editor Undo/Redo, UI scale and Lab readouts are editor or project state.

Additional automation IDs are defined by the processor layout. `dynamicsLookahead`, `staticFit137`.

## Reference calibration

- **OTT 1.37 Static Fit** (staticFit137, default Off) selects optional static gain calibration in the OTT Model. The Legacy engine ignores it. The comparison and held-set results are in [OTT 1.37 static fit](measurements/ott-1.37-fit.md).
