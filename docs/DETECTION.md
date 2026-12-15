# Detection

Nerd Zone **Detection** applies to the **OTT Model** engine with any crossover mode. Each band defaults to **Model**, and **Adaptive Release** defaults to **0%**. The Legacy engine continues to use its original detector and timing.

| Detector | Input to the existing attack and release envelope |
|---|---|
| Model | Instantaneous channel power. Fully linked stereo uses the mean of left and right power. |
| Peak | Instantaneous power peak with 4 ms exponential decay in the power domain. Fully linked stereo uses the larger channel power. |
| RMS | 18 ms exponential mean square. Fully linked stereo uses the mean channel power before smoothing. |
| Hybrid | 35% peak power and 65% mean square, with both time constants as above. |

Partial Stereo Link still blends the independent and shared envelopes. M/S uses independent envelopes. Detector ramps take 20 ms. The RMS averaging period and peak decay remain fixed as **Time** changes. Attack and nominal Release keep their existing interpretation. Punch Protect continues to track the band's input power independently.

Adaptive Release classifies energy history using 12 ms and 180 ms power averages. Classification updates while the detector is rising on a non-silent input, then carries through a falling edge. During release it interpolates between coefficients for 0.55× and 2.60× the nominal duration. Adaptive Release Amount interpolates between the fixed and adaptive coefficients. It leaves the nominal release calculation and attack unchanged. Steady levels and the effective timing of different selections can differ.

The normal test suite reports envelope decay after a synthetic short and sustained event, gain ripple under a steady 35 Hz sine and MID output with all four detector choices. It also checks saved-state migration and Legacy independence.

The optional [OTT 1.37 static fit](measurements/ott-1.37-fit.md) changes the calibration of the OTT Model's static gain curve. It is off by default.

## Measured in Windows Release

- adaptive release reaches -20 dB sooner after a burst and later after sustained power  (48000 Hz, fixed 142.31 ms, 15 ms event 78.27 ms, 700 ms event 369.98 ms)
- adaptive release reaches -20 dB sooner after a burst and later after sustained power  (96000 Hz, fixed 142.30 ms, 15 ms event 78.27 ms, 700 ms event 369.96 ms)
- adaptive release reduces steady 35 Hz gain ripple  (0.802 / 0.337 dB peak to peak (fixed / adaptive))
- Peak, Hybrid and RMS produce ordered gains on a steady MID sine  (Model -27.452, Peak -28.497, RMS -25.767, Hybrid -26.923 dBFS)
