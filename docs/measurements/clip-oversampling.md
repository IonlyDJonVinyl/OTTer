# Output clipper measurements

Windows Release, 48 kHz. Each input is a coherent sine of peak amplitude 1.2. The production clipper processes two periods of 8192 samples. The FFT uses the second period without a window. The table shows energy outside the fundamental and expected in-band odd harmonics, relative to fundamental energy. More negative is better. The metric includes numerical and filter errors and cannot separate aliases coinciding with wanted harmonics.

| Rate | 1001.95 Hz | 4998.05 Hz | 10001.95 Hz | ns per stereo frame | Added delay |
|---|---:|---:|---:|---:|---:|
| 1x | -68.07 dBc | -30.13 dBc | -22.81 dBc | 12.8 | 0 samples |
| 2x | -83.35 dBc | -38.56 dBc | -28.17 dBc | 202.0 | 32 samples |
| 4x | -83.39 dBc | -38.58 dBc | -28.41 dBc | 336.7 | 32 samples |
| 8x | -83.39 dBc | -38.58 dBc | -28.41 dBc | 708.6 | 32 samples |

Timing is one local wall-clock run over 262144 stereo frames at 1 kHz, measuring the clipper loop only. Host load, hardware and compiler affect these numbers. The 8x setting gave no extra improvement over 4x at the precision shown. No listening comparison was performed.

The higher rates interpolate with a polyphase Kaiser FIR and filter the nonlinear difference back to base rate. Unity passes through a matched delay. A final sample clamp catches reconstruction overshoot and can generate additional harmonics. This is a sample ceiling, not true-peak limiting. Clip off keeps the selected delay so toggling Clip does not change host compensation. Switch rates while stopped because crossing the 1x boundary changes latency and resets clip history. The control timer publishes rate changes after updating latency.

Run the normal OTTerTests suite to repeat the FFT, timing and impulse measurements. The original 1x path is the default.
